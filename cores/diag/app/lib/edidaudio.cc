#include "edidaudio.h"
#include <stdio.h>
#include <string.h>
#include <stdarg.h>

struct W {
    char *p;
    int cap, n;
};

static void put(W &w, const char *f, ...) __attribute__((format(printf, 2, 3)));
static void put(W &w, const char *f, ...)
{
    if (w.n >= w.cap - 1) {
        return;
    }
    va_list ap;
    va_start(ap, f);
    int k = vsnprintf(w.p + w.n, (size_t)(w.cap - w.n), f, ap);
    va_end(ap);
    w.n += k < w.cap - w.n ? k : w.cap - w.n - 1;
}

static const char *const FORMAT[16] = { "reserved", "LPCM", "AC-3", "MPEG-1", "MP3", "MPEG-2", "AAC LC", "DTS", "ATRAC", "DSD", "E-AC-3", "DTS-HD", "MLP", "DST", "WMA Pro", "extended" };
static const char *const SPK[7] = { "front left/right", "LFE", "front centre", "rear left/right", "rear centre", "front left/right centre", "rear left/right centre" };
static const char *const RATE[7] = { "32", "44.1", "48", "88.2", "96", "176.4", "192" };

static void audio_block(W &w, const uint8_t *d, int n)
{
    for (int i = 0; i + 3 <= n; i += 3) {
        int fmt = (d[i] >> 3) & 15, ch = (d[i] & 7) + 1;
        put(w, "Audio: %s, %d channel%s, ", FORMAT[fmt], ch, ch == 1 ? "" : "s");
        bool any = false;
        for (int r = 0; r < 7; r++) {
            if (d[i + 1] & (1 << r)) {
                put(w, "%s%s", any ? " " : "", RATE[r]);
                any = true;
            }
        }
        put(w, "%s kHz", any ? "" : "no rate");
        if (fmt == 1) {
            put(w, ", sample sizes");
            if (d[i + 2] & 1) put(w, " 16");
            if (d[i + 2] & 2) put(w, " 20");
            if (d[i + 2] & 4) put(w, " 24");
            put(w, " bit");
        } else if (fmt >= 2 && fmt <= 8) {
            put(w, ", max %d kbit/s", d[i + 2] * 8);
        }
        put(w, "\n");
    }
}

int edid_audio_text(const uint8_t *edid, int len, char *out, int cap)
{
    W w = { out, cap, 0 };
    if (cap <= 0) {
        return 0;
    }
    out[0] = 0;
    static const uint8_t hdr[8] = { 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00 };
    if (!edid || len < 128 || memcmp(edid, hdr, 8)) {
        put(w, "No EDID (not an EDID header, or shorter than one block)\n");
        return w.n;
    }
    char name[16] = "";
    for (int q = 54; q <= 108; q += 18) {
        const uint8_t *d = edid + q;
        if (!d[0] && !d[1] && !d[2] && d[3] == 0xFC) {
            int k = 0;
            for (int i = 5; i < 18 && d[i] != 0x0A && k < 14; i++) {
                name[k++] = d[i] >= 32 && d[i] < 127 ? (char)d[i] : '?';
            }
            while (k > 0 && name[k - 1] == ' ') {
                k--;
            }
            name[k] = 0;
        }
    }
    put(w, "Monitor: %s\n", name[0] ? name : "(none named)");
    int blocks = len / 128;
    int ext = edid[126];
    int cea = 0, hdmi = 0, spk = 0, aud = 0;
    for (int b = 1; b < blocks && b <= ext; b++) {
        const uint8_t *e = edid + 128 * b;
        if (e[0] != 0x02) {
            continue;
        }
        cea++;
        int dtd = e[2];
        if (dtd < 4 || dtd > 127) {
            continue;
        }
        for (int i = 4; i < dtd;) {
            int tag = e[i] >> 5, n = e[i] & 31;
            if (i + 1 + n > dtd) {
                put(w, "Data block of tag %d runs past the block collection (damaged)\n", tag);
                break;
            }
            const uint8_t *d = e + i + 1;
            if (tag == 1) {
                audio_block(w, d, n);
                aud += n / 3;
            } else if (tag == 4 && n >= 3) {
                put(w, "Speakers:");
                bool any = false;
                for (int k = 0; k < 7; k++) {
                    if (d[0] & (1 << k)) {
                        put(w, "%s %s", any ? "," : "", SPK[k]);
                        any = true;
                    }
                }
                put(w, "%s\n", any ? "" : " none named");
                spk++;
            } else if (tag == 3 && n >= 5 && d[0] == 0x03 && d[1] == 0x0C && d[2] == 0x00) {
                hdmi++;
                put(w, "HDMI vendor block: physical address %d.%d.%d.%d", d[3] >> 4, d[3] & 15, d[4] >> 4, d[4] & 15);
                if (n >= 6) {
                    put(w, "%s%s%s", (d[5] & 0x80) ? ", supports AI" : "", (d[5] & 0x10) ? ", 30 bit colour" : "", (d[5] & 0x08) ? ", YCbCr 4:4:4 deep colour" : "");
                }
                if (n >= 7 && d[6]) {
                    put(w, ", TMDS limit %d MHz", d[6] * 5);
                }
                put(w, "\n");
            }
            i += 1 + n;
        }
    }
    put(w, "Extension blocks: %d (CEA-861: %d)\n", ext, cea);
    if (!hdmi) {
        put(w, "HDMI vendor block: not present (a DVI screen, or one that names no HDMI source)\n");
    }
    if (!aud) {
        put(w, "Audio: the screen names no short audio descriptor (it declares no audio)\n");
    }
    if (!spk) {
        put(w, "Speakers: no speaker allocation block\n");
    }
    return w.n;
}
