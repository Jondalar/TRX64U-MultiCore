// T53 8.4 P2: the 50T writes of test_flashregion.cc with nothing but the API the flash layer had before the regions: built against this tree and against an earlier revision
// (tests/hostapp/run_flashregion.sh --before REV), the SHA-256 of the whole flash has to be the same.
#include "flashfw.h"
#include "flash.h"
#include "sha256.h"
#include <stdio.h>
#include <string.h>
#include <vector>
typedef std::vector<uint8_t> Bytes;
struct Op { char kind; uint32_t addr; };
class LogFlash : public Flash {
public:
    Bytes mem;
    std::vector<Op> log;
    LogFlash() : mem(0x1000000, 0xFF) { }
    const char *get_type_string(void) { return "Winbond W25Q128"; }
    int get_page_size(void) { return 256; }
    int get_sector_size(int) { return 4096; }
    int page_to_sector(int page) { return page / 16; }
    bool need_erase(void) { return true; }
    bool erase_sector(int s) { log.push_back({ 'E', (uint32_t)s * 4096 }); memset(&mem[(size_t)s * 4096], 0xFF, 4096); return true; }
    bool read_page(int p, void *b) { memcpy(b, &mem[(size_t)p * 256], 256); return true; }
    bool write_page(int p, const void *b)
    {
        log.push_back({ 'P', (uint32_t)p * 256 });
        const uint8_t *s = (const uint8_t *)b;
        for (int i = 0; i < 256; i++) mem[(size_t)p * 256 + i] &= s[i];
        return true;
    }
    // unused here
};

static Bytes pat(size_t n, uint8_t seed) { Bytes b(n); for (size_t i = 0; i < n; i++) b[i] = (uint8_t)(i * 7 + seed + (i >> 8)); return b; }
static Bytes app_of(uint32_t len, uint8_t seed) { Bytes a = pat(12 + len, seed); uint32_t v[3] = { 0x30000, len, 0x30000 }; memcpy(a.data(), v, 12); return a; }

int main()
{
#ifdef HOST_FLASHREGION_H      // the revisions before T53 have no region table: the macros are the 50T
    fw_caps_source_ref() = []() -> uint32_t { return FWR_TYPE_50T << FWR_TYPE_SHIFT; };
#endif
    LogFlash fl;
    FwWriteResult r;
    const char *why = "";
    Bytes bit = pat(0x1A0000, 1), app = app_of(0x150000, 2), rec = app_of(0x20000, 3), fs(FSR_HDR + 64, 0x5A);
    uint32_t magic = FSR_MAGIC;
    memcpy(fs.data(), &magic, 4);
    FwImage img;
    bool ok = fw_image_seal_parts(&img, true, bit.data(), (uint32_t)bit.size(), app.data(), (uint32_t)app.size(), 0, &why);
    ok = ok && fw_write_parts(&fl, img, FW_PART_BIT | FW_PART_APP, 0, 0, &r) && r.ok;
    ok = ok && fw_write_record(&fl, 0x1234, 0x5678, &r) && fw_write_recovery(&fl, rec.data(), (uint32_t)rec.size(), &r) && fw_write_faststart(&fl, fs.data(), (uint32_t)fs.size(), &r);
    sha256_t s;
    uint8_t d[32];
    char hex[65];
    sha256_init(&s);
    sha256_update(&s, fl.mem.data(), fl.mem.size());
    sha256_final(&s, d);
    sha256_hex(d, hex);
    printf("flash50 %s %s\n", ok ? "ok" : "FAILED", hex);
    return ok ? 0 : 1;
}
