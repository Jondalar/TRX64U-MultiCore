#include "legacyhave.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

uint32_t lh_crc32(uint32_t c, const uint8_t *p, uint32_t n)
{
    static uint32_t table[256];
    if (!table[1]) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t v = i;
            for (int k = 0; k < 8; k++) {
                v = (v & 1) ? (v >> 1) ^ 0xEDB88320u : v >> 1;
            }
            table[i] = v;
        }
    }
    c = ~c;
    while (n--) {
        c = table[(c ^ *p++) & 0xFF] ^ (c >> 8);
    }
    return ~c;
}

int legacy_stamp_text(const CfwInfo &ci, uint32_t file_mtime, char *out, int max, const char *patch_sha)
{
    int n;
    if (ci.from_cor) {
        // T290: a vendor firmware's copy is patched (cor4); an own core's copy is not (cor4o).
        // The application's SHA-256 is part of the identity: a .cor with a new application and the same bitstream (every promote, every core-app-only change) is another core.
        n = snprintf(out, max, "%s|%s|%u|%s|%s\n", cfw_vendor(ci) ? "cor4" : "cor4o", ci.id, (unsigned)ci.bit_len, ci.bit_sha, ci.app_sha);
    } else {
        n = snprintf(out, max, "cfw4|%u|%u|%u|%u\n", (unsigned)ci.file_size, (unsigned)file_mtime, (unsigned)ci.bit_off, (unsigned)ci.bit_len);
    }
    if (n > 0 && n < max && patch_sha && patch_sha[0]) {
        int m = snprintf(out + n, max - n, "patch|%s\n", patch_sha);
        n = m < 0 ? -1 : n + m;
    }
    return (n < 0 || n >= max) ? -1 : n;
}

int lh_stamp_build(const char *ident, uint32_t bit_crc, uint32_t app_crc, uint32_t app_len, char *out, int max)
{
    int n = snprintf(out, max, "%scrc %08x\napp crc %08x len %u\n", ident, (unsigned)bit_crc, (unsigned)app_crc, (unsigned)app_len);
    return (n < 0 || n >= max) ? -1 : n;
}

static bool hex8(const char *p, uint32_t *v)
{
    uint32_t r = 0;
    for (int i = 0; i < 8; i++) {
        char c = p[i];
        uint32_t d = c >= '0' && c <= '9' ? c - '0' : (c >= 'a' && c <= 'f' ? c - 'a' + 10 : 99);
        if (d > 15) {
            return false;
        }
        r = r << 4 | d;
    }
    *v = r;
    return true;
}

bool lh_stamp_parse(const char *text, uint32_t n, const char *ident, uint32_t *bit_crc, uint32_t *app_crc, uint32_t *app_len)
{
    uint32_t il = (uint32_t)strlen(ident);
    // "crc XXXXXXXX\n" (13) + "app crc XXXXXXXX len " (21) + digits + "\n"
    if (n < il + 13 + 21 + 2 || memcmp(text, ident, il) || memcmp(text + il, "crc ", 4) || text[il + 12] != '\n') {
        return false;
    }
    uint32_t bc, ac;
    const char *a = text + il + 13;
    if (!hex8(text + il + 4, &bc) || memcmp(a, "app crc ", 8) || !hex8(a + 8, &ac) || memcmp(a + 16, " len ", 5)) {
        return false;
    }
    const char *d = a + 21;
    uint32_t len = 0, nd = 0;
    while (d < text + n && *d >= '0' && *d <= '9' && nd < 9) {
        len = len * 10 + (uint32_t)(*d - '0');
        d++;
        nd++;
    }
    if (!nd || d != text + n - 1 || *d != '\n') {
        return false;                                          // nothing may follow the application line
    }
    if (bit_crc) {
        *bit_crc = bc;
    }
    if (app_crc) {
        *app_crc = ac;
    }
    if (app_len) {
        *app_len = len;
    }
    return true;
}

const char *lh_result_str(LhResult r)
{
    switch (r) {
    case LH_HAVE: return "in flash";
    case LH_NO_STAMP: return "no stamp";
    case LH_STAMP_OTHER: return "the stamp names another core, an older format or has no application line";
    case LH_NO_BIT: return "the bitstream file is missing or has another length";
    case LH_NO_APP: return "the application file is missing or has another length";
    case LH_BIT_RUN: return "the bitstream file is not one run of clusters";
    case LH_APP_RUN: return "the application file is not one run of clusters";
    case LH_BIT_CRC: return "the bitstream file is damaged (CRC)";
    case LH_APP_CRC: return "the application file is damaged (CRC)";
    case LH_IO: return "cannot read the flash drive";
    case LH_ABORT: return "stopped";
    }
    return "?";
}

// One file: length, one run, the CRC of its bytes read back. pct0..pct1: its share of the progress.
static LhResult file_crc(const LhIo &io, int which, uint32_t len, uint32_t want, int pct0, int pct1, uint32_t *addr, uint32_t *got)
{
    static uint8_t buf[32768];
    uint32_t size = 0, first = 0;
    if (!io.file_info(io.ctx, which, &size, &first) || size != len) {
        return which ? LH_NO_APP : LH_NO_BIT;
    }
    int c = io.contiguous(io.ctx, first, size, addr);
    if (c < 0) {
        return LH_IO;
    }
    if (c > 0) {
        return which ? LH_APP_RUN : LH_BIT_RUN;
    }
    uint32_t crc = 0;
    for (uint32_t done = 0; done < len;) {
        uint32_t n = len - done > sizeof(buf) ? (uint32_t)sizeof(buf) : len - done;
        io.flash_read(io.ctx, *addr + done, buf, n);
        crc = lh_crc32(crc, buf, n);
        done += n;
        if (io.progress && io.progress(io.ctx, pct0 + (int)((uint64_t)done * (pct1 - pct0) / len))) {
            return LH_ABORT;
        }
    }
    *got = crc;
    return crc == want ? LH_HAVE : (which ? LH_APP_CRC : LH_BIT_CRC);
}

LhResult lh_decide(const LhIo &io, const char *ident, uint32_t bit_len, uint32_t stage_len, LhFound *out)
{
    static char txt[512];
    uint32_t n = 0;
    LhFound f;
    memset(&f, 0, sizeof(f));
    if (!io.stamp_read(io.ctx, txt, sizeof(txt), &n)) {
        return LH_NO_STAMP;
    }
    uint32_t bc = 0, ac = 0, al = 0;
    if (!lh_stamp_parse(txt, n, ident, &bc, &ac, &al) || al != stage_len) {
        return LH_STAMP_OTHER;
    }
    LhResult r = file_crc(io, 0, bit_len, bc, 0, 55, &f.bit_addr, &f.bit_crc);
    if (r == LH_HAVE) {
        r = file_crc(io, 1, stage_len, ac, 55, 100, &f.app_addr, &f.app_crc);
    }
    if (out) {
        *out = f;
    }
    return r;
}
