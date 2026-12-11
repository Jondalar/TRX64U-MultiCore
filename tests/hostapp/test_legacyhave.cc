// T297 S2/S5: "is the core in the flash drive already" (legacyhave.cc lh_decide) over a fake flash drive made like the board's (fatwalk.cc over a FAT12 image: the real cluster
// walk), with the same glue legacy.cc has. The negative control of the flash operation (S5, Alex's flash rule): one flipped byte in either file, a missing or shorter file, an
// old stamp, a fragmented file: never "in flash". Nothing here has an SD card: lh_decide has no source to read the core from.
#include "legacyhave.h"
#include "fatwalk.h"
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

typedef std::vector<uint8_t> Buf;
static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static const uint32_t CS = 4096, FAT_SECTORS = 2, TOTAL = 400;
static const uint32_t BIT_LEN = 10000, APP_LEN = 5120;          // the staged application is a multiple of 128 bytes
static const uint32_t BIT_FIRST = 10, APP_FIRST = 20;

struct Drive {
    Buf img;
    std::string stamp;
    bool has_stamp;
    uint32_t size[2], first[2];
    bool has_file[2];
    int flash_reads, abort_at, calls;
};

static bool rd(void *ctx, uint32_t off, void *buf, uint32_t n)
{
    Drive *d = (Drive *)ctx;
    if ((uint64_t)off + n > d->img.size()) return false;
    memcpy(buf, d->img.data() + off, n);
    return true;
}
static void le16(Buf &b, size_t at, uint32_t v) { b[at] = v; b[at + 1] = v >> 8; }
static void setfat(Drive &d, uint32_t c, uint32_t val)
{
    size_t p = CS + c + c / 2;
    uint32_t w = d.img[p] | (d.img[p + 1] << 8);
    w = (c & 1) ? ((w & 0x000F) | (val << 4)) : ((w & 0xF000) | (val & 0xFFF));
    d.img[p] = w; d.img[p + 1] = w >> 8;
}
static void chain(Drive &d, uint32_t first, uint32_t n)
{
    for (uint32_t k = 0; k < n; k++) setfat(d, first + k, k + 1 < n ? first + k + 1 : 0xFFF);
}

static Drive make(void)
{
    Drive d;
    d.img.assign((size_t)TOTAL * CS, 0);
    Buf &b = d.img;
    le16(b, 11, CS); b[13] = 1; le16(b, 14, 1); b[16] = 1; le16(b, 17, 128); le16(b, 19, TOTAL); b[21] = 0xF8; le16(b, 22, FAT_SECTORS);
    b[510] = 0x55; b[511] = 0xAA;
    setfat(d, 0, 0xFF8); setfat(d, 1, 0xFFF);
    d.has_stamp = false; d.flash_reads = 0; d.abort_at = 0; d.calls = 0;
    memset(d.has_file, 0, sizeof(d.has_file));
    return d;
}

static uint8_t byte_of(int which, uint32_t i) { return (uint8_t)(i * 7 + which * 31 + 1); }
static uint32_t crc_of(int which, uint32_t len)
{
    Buf v(len);
    for (uint32_t i = 0; i < len; i++) v[i] = byte_of(which, i);
    return lh_crc32(0, v.data(), len);
}

static const char *IDENT = "cor4o|amiga|10000|abcd|a1\n";

static FatGeo geo_of(Drive &d) { FatGeo g; CHECK(fat_geometry(rd, &d, &g) == FAT_OK); return g; }

// the drive with the core in it: both files in one run, the stamp with their CRCs
static Drive full(void)
{
    Drive d = make();
    FatGeo g = geo_of(d);
    uint32_t first[2] = { BIT_FIRST, APP_FIRST }, len[2] = { BIT_LEN, APP_LEN };
    for (int w = 0; w < 2; w++) {
        chain(d, first[w], (len[w] + CS - 1) / CS);
        for (uint32_t i = 0; i < len[w]; i++) d.img[g.data_off + (first[w] - 2) * CS + i] = byte_of(w, i);
        d.size[w] = len[w]; d.first[w] = first[w]; d.has_file[w] = true;
    }
    char s[300];
    lh_stamp_build(IDENT, crc_of(0, BIT_LEN), crc_of(1, APP_LEN), APP_LEN, s, sizeof(s));
    d.stamp = s; d.has_stamp = true;
    return d;
}

static bool g_stamp_read(void *c, char *buf, uint32_t max, uint32_t *n)
{
    Drive *d = (Drive *)c;
    if (!d->has_stamp || d->stamp.size() > max) return false;
    memcpy(buf, d->stamp.data(), d->stamp.size());
    *n = (uint32_t)d->stamp.size();
    return true;
}
static bool g_file_info(void *c, int w, uint32_t *size, uint32_t *first)
{
    Drive *d = (Drive *)c;
    if (!d->has_file[w]) return false;
    *size = d->size[w]; *first = d->first[w];
    return true;
}
struct Glue { Drive *d; FatGeo g; };
static Glue *g_glue;
static int g_contig(void *c, uint32_t first, uint32_t size, uint32_t *addr)
{
    Drive *d = (Drive *)c;
    uint32_t off = 0;
    fat_result_t r = fat_contiguous(&g_glue->g, rd, d, first, size, &off);
    if (r == FAT_ERR_IO) return -1;
    if (r != FAT_OK) return 1;
    *addr = off;                                         // the drive's start is address 0 here
    return 0;
}
static void g_flash_read(void *c, uint32_t addr, void *buf, uint32_t n)
{
    Drive *d = (Drive *)c;
    d->flash_reads++;
    memcpy(buf, d->img.data() + addr, n);
}
static int g_progress(void *c, int)
{
    Drive *d = (Drive *)c;
    d->calls++;
    return d->abort_at && d->calls == d->abort_at;
}

static LhResult decide(Drive &d, const char *ident = IDENT, uint32_t stage_len = APP_LEN, LhFound *f = 0)
{
    Glue gl = { &d, geo_of(d) };
    g_glue = &gl;
    LhIo io = { &d, g_stamp_read, g_file_info, g_contig, g_flash_read, g_progress };
    return lh_decide(io, ident, BIT_LEN, stage_len, f);
}

static void flip(Drive &d, int w, uint32_t at)
{
    FatGeo g = geo_of(d);
    d.img[g.data_off + ((w ? APP_FIRST : BIT_FIRST) - 2) * CS + at] ^= 0x01;
}

int main()
{
    // S2: in the flash: the stamp names the core, both files are complete and read back with their CRCs
    {
        Drive d = full();
        LhFound f;
        CHECK(decide(d, IDENT, APP_LEN, &f) == LH_HAVE);
        FatGeo g = geo_of(d);
        CHECK(f.bit_addr == g.data_off + (BIT_FIRST - 2) * CS && f.app_addr == g.data_off + (APP_FIRST - 2) * CS);
        CHECK(f.bit_crc == crc_of(0, BIT_LEN) && f.app_crc == crc_of(1, APP_LEN));
        CHECK(d.flash_reads > 0 && d.calls > 0);                                          // the files were read back from the flash, progress was reported
        CHECK(!strcmp(lh_result_str(LH_HAVE), "in flash"));
    }
    // S5 (negative control): a flipped byte, in the first and the last byte of each file, is found by its CRC and is never "in flash"
    {
        uint32_t pos[2][2] = { { 0, BIT_LEN - 1 }, { 0, APP_LEN - 1 } };
        for (int w = 0; w < 2; w++) {
            for (int k = 0; k < 2; k++) {
                Drive d = full();
                flip(d, w, pos[w][k]);
                CHECK(decide(d) == (w ? LH_APP_CRC : LH_BIT_CRC));
            }
        }
    }
    // S5: the application file missing, shorter, longer; the bitstream file missing or another length
    {
        Drive d = full(); d.has_file[1] = false;
        CHECK(decide(d) == LH_NO_APP);
        d = full(); d.size[1] = APP_LEN - 128;
        CHECK(decide(d) == LH_NO_APP);
        d = full(); d.size[1] = APP_LEN + 128;
        CHECK(decide(d) == LH_NO_APP);
        d = full(); d.has_file[0] = false;
        CHECK(decide(d) == LH_NO_BIT);
        d = full(); d.size[0] = BIT_LEN + 1;
        CHECK(decide(d) == LH_NO_BIT);
    }
    // S5: the stamp: none, an old one (no application line; an older version prefix), another core, another application length (a patch)
    {
        Drive d = full(); d.has_stamp = false;
        CHECK(decide(d) == LH_NO_STAMP);
        d = full(); d.stamp = std::string(IDENT) + "crc 00000000\n";
        CHECK(decide(d) == LH_STAMP_OTHER);
        d = full(); d.stamp.replace(0, 5, "cor3|");
        CHECK(decide(d) == LH_STAMP_OTHER);
        d = full();
        CHECK(decide(d, "cor4o|amiga|10001|abcd|a1\n") == LH_STAMP_OTHER);
        CHECK(decide(d, "cor4o|amiga|10000|abcd|a1\npatch|ff\n") == LH_STAMP_OTHER);
        CHECK(decide(d, "cor4o|amiga|10000|abcd|a2\n") == LH_STAMP_OTHER);       // B1: the same bitstream, another application (a promote): not in flash
        CHECK(decide(d, IDENT, APP_LEN + 128) == LH_STAMP_OTHER);
    }
    // S5: a file that is not one run of clusters
    {
        Drive d = full();
        setfat(d, BIT_FIRST, 30); chain(d, 30, 2);
        CHECK(decide(d) == LH_BIT_RUN);
        d = full();
        setfat(d, APP_FIRST, 40); chain(d, 40, 1);
        CHECK(decide(d) == LH_APP_RUN);
    }
    // a stop request ends it
    {
        Drive d = full(); d.abort_at = 1;
        CHECK(decide(d) == LH_ABORT);
    }
    // a read error of the drive is no "in flash"
    {
        // a drive whose read fails in the cluster walk: the decision says so
        Glue gl = { 0, {} };
        Drive e = full();
        gl.g = geo_of(e);
        g_glue = &gl;
        LhIo io = { &e, g_stamp_read, g_file_info, [](void *, uint32_t, uint32_t, uint32_t *) { return -1; }, g_flash_read, g_progress };
        CHECK(lh_decide(io, IDENT, BIT_LEN, APP_LEN, 0) == LH_IO);
    }
    // the largest free run (the number a file that needs ONE run can use, not the sum)
    {
        Drive d = full();                                         // used: 10-12 (bitstream), 20-21 (application)
        FatGeo g = geo_of(d);
        uint32_t run = 0;
        CHECK(fat_largest_free(&g, rd, &d, &run) == FAT_OK);
        CHECK(run == g.nclust + 2 - 22);                          // clusters 22 ... nclust + 1, the longest hole
        // the sum is bigger than the largest run
        CHECK(run < g.nclust - 5);
        setfat(d, 100, 0xFFF);                                    // one used cluster in the middle of the tail
        CHECK(fat_largest_free(&g, rd, &d, &run) == FAT_OK && run == g.nclust + 1 - 100);
        for (uint32_t c = 22; c < g.nclust + 2; c++) setfat(d, c, 0xFFF);   // nothing free
        CHECK(fat_largest_free(&g, rd, &d, &run) == FAT_OK && run == 8);      // clusters 2..9 are the only free ones
    }
    printf("%d checks, %d failed\n", checks, fails);
    return fails != 0;
}
