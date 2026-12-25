// T297 S2/S5: "is the core in the flash drive already" (legacyhave.cc lh_decide) over a fake flash drive made like the board's (fatwalk.cc over a FAT12 image: the real cluster
// walk), with the same glue corecopy.cc has. T297 D14, T358 D1: the record, the lengths and one run each decide; of the files' data only the first sector of each is read (the CRCs
// of the record). A missing or shorter file, an older host's stamp file, a fragmented file: never "in flash". Nothing here has an SD card: lh_decide has no source to read the core from.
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
    bool has_stamp;                                    // fullcore.stm of an older host
    uint32_t size[2], first[2];
    bool has_file[2];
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
    d.has_stamp = false;
    memset(d.has_file, 0, sizeof(d.has_file));
    return d;
}

static const char *IDENT = "cor4o|amiga|10000|abcd|a1\n";

static FatGeo geo_of(Drive &d) { FatGeo g; CHECK(fat_geometry(rd, &d, &g) == FAT_OK); return g; }
static uint32_t slot_bytes(Drive &d, int w) { return (d.size[w] + CS - 1) / CS * CS; }
static uint32_t off_of(Drive &d, int w) { return geo_of(d).data_off + (d.first[w] - 2) * CS; }
// the record of the bitstream slot: the identity, the application's length, the places and the CRC of the first sectors as they are in the image now
static void setrec(Drive &d, const char *ident, uint32_t app_len, int dbit = 0, int dapp = 0)
{
    uint32_t bc = lh_crc32_update(0, &d.img[off_of(d, 0)], BIT_LEN < LH_REC_SAMPLE ? BIT_LEN : LH_REC_SAMPLE);
    uint32_t ac = app_len ? lh_crc32_update(0, &d.img[off_of(d, 1)], app_len < LH_REC_SAMPLE ? app_len : LH_REC_SAMPLE) : 0;
    uint8_t rec[LH_REC_AREA];
    CHECK(lh_rec_build(ident, app_len, off_of(d, 0) + dbit, app_len ? off_of(d, 1) + dapp : 0, bc, ac, rec, sizeof(rec)) > 0);
    memcpy(&d.img[off_of(d, 0) + slot_bytes(d, 0) - LH_REC_AREA], rec, LH_REC_AREA);
}

// the drive with the core in it: both files in one run, the record with the application length
static Drive full(void)
{
    Drive d = make();
    FatGeo g = geo_of(d);
    uint32_t first[2] = { BIT_FIRST, APP_FIRST }, len[2] = { BIT_LEN, APP_LEN };
    for (int w = 0; w < 2; w++) {
        chain(d, first[w], (len[w] + CS - 1) / CS);
        for (uint32_t i = 0; i < len[w]; i++) d.img[g.data_off + (first[w] - 2) * CS + i] = (uint8_t)(i * 7 + w * 31 + 1);
        d.size[w] = len[w]; d.first[w] = first[w]; d.has_file[w] = true;
        memset(&d.img[g.data_off + (first[w] - 2) * CS + len[w]], 0xFF, (len[w] + CS - 1) / CS * CS - len[w]);     // the slot's rest is blank
    }
    setrec(d, IDENT, APP_LEN);
    return d;
}

static bool g_old_stamp(void *c) { return ((Drive *)c)->has_stamp; }
static bool g_raw(void *c, uint32_t addr, void *buf, uint32_t n)
{
    Drive *d = (Drive *)c;
    if ((uint64_t)addr + n > d->img.size()) return false;
    memcpy(buf, d->img.data() + addr, n);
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
static LhResult decide(Drive &d, const char *ident = IDENT, uint32_t stage_len = APP_LEN, LhFound *f = 0)
{
    Glue gl = { &d, geo_of(d) };
    g_glue = &gl;
    LhIo io = { &d, g_old_stamp, g_file_info, g_contig, g_raw, CS };
    return lh_decide(io, ident, BIT_LEN, stage_len, f);
}

int main()
{
    // S2: in the flash: the record names the core, both files have their lengths and lie in one run; the addresses come from the cluster chain
    {
        Drive d = full();
        LhFound f;
        CHECK(decide(d, IDENT, APP_LEN, &f) == LH_HAVE);
        FatGeo g = geo_of(d);
        CHECK(f.bit_addr == g.data_off + (BIT_FIRST - 2) * CS && f.app_addr == g.data_off + (APP_FIRST - 2) * CS);
        CHECK(!strcmp(lh_result_str(LH_HAVE), "in flash"));
        // D14: nothing of the files' data is compared but the first sector of each (the record's two CRCs): a byte behind it does not matter, one in it does
        d.img[g.data_off + (BIT_FIRST - 2) * CS + LH_REC_SAMPLE + 5] ^= 0xFF;
        CHECK(decide(d) == LH_HAVE);
        d.img[g.data_off + (BIT_FIRST - 2) * CS + 64] ^= 0xFF;
        CHECK(decide(d) == LH_SLOT_CHANGED);                      // the bitstream's first sector is not the one the record saw
        d = full(); d.img[g.data_off + (APP_FIRST - 2) * CS + 64] ^= 0xFF;
        CHECK(decide(d) == LH_SLOT_CHANGED);                      // the application's
    }
    // S5: the application file missing, shorter (longer is a slot, T327 D1); the bitstream file missing or another length
    {
        Drive d = full(); d.has_file[1] = false;
        CHECK(decide(d) == LH_NO_APP);
        d = full(); d.size[1] = APP_LEN - 128;
        CHECK(decide(d) == LH_NO_APP);
        d = full(); d.size[1] = APP_LEN + 128;                    // T327 D1: a slot is longer than the core in it (the same clusters)
        CHECK(decide(d) == LH_HAVE);
        d = full(); d.has_file[0] = false;
        CHECK(decide(d) == LH_NO_BIT);
        d = full(); d.size[0] = BIT_LEN + 1;                      // the same three clusters: the record's place is the same
        CHECK(decide(d) == LH_HAVE);
        d = full(); d.size[0] = BIT_LEN - 1;                      // a file shorter than the bitstream is another file
        CHECK(decide(d) == LH_NO_BIT);
    }
    // the record: none, another identity or format, another core, another application length (a patch), a record of another place (the slot moved)
    {
        Drive d = full(); memset(&d.img[off_of(d, 0) + slot_bytes(d, 0) - LH_REC_AREA], 0xFF, LH_REC_AREA);
        CHECK(decide(d) == LH_NO_STAMP);
        d = full(); d.img[off_of(d, 0) + slot_bytes(d, 0) - LH_REC_AREA + 30] ^= 1;      // a bit of the text: the record's CRC is wrong (a torn program)
        CHECK(decide(d) == LH_NO_STAMP);
        d = full(); setrec(d, "cor3|amiga|10000|abcd|a1\n", APP_LEN);
        CHECK(decide(d) == LH_STAMP_OTHER);                       // another format
        d = full(); setrec(d, (std::string(IDENT) + "crc 00000000\n").c_str(), APP_LEN);     // the 0.3.1 shape: another format
        CHECK(decide(d) == LH_STAMP_OTHER);
        d = full();
        CHECK(decide(d, "cor4o|amiga|10001|abcd|a1\n") == LH_STAMP_OTHER);
        CHECK(decide(d, "cor4o|amiga|10000|abcd|a1\npatch|ff\n") == LH_STAMP_OTHER);
        CHECK(decide(d, "cor4o|amiga|10000|abcd|a2\n") == LH_STAMP_OTHER);       // B1: the same bitstream, another application (a promote): not in flash
        d.size[1] = APP_LEN + 256;                                // a slot that holds a longer application: the record still names the length it was written with
        CHECK(decide(d, IDENT, APP_LEN + 128) == LH_STAMP_OTHER);
        d = full(); setrec(d, IDENT, APP_LEN, 4096);
        CHECK(decide(d) == LH_STAMP_OTHER);                       // the record names another place of the bitstream slot: the slot moved or was made again
        d = full(); setrec(d, IDENT, APP_LEN, 0, 4096);
        CHECK(decide(d) == LH_STAMP_OTHER);                       // ... or of the application slot
    }
    // T358 D1: an older host's fullcore.stm on the drive: the record is not believed, whatever it says
    {
        Drive d = full(); d.has_stamp = true;
        CHECK(decide(d) == LH_OLD_STAMP);
        CHECK(!strstr(lh_result_str(LH_OLD_STAMP), "?"));
    }
    // T358 D1: a bitstream that reaches into the record's area leaves no room: no record can be kept, never "in flash"
    {
        FatGeo g;
        Drive d = full();
        g = geo_of(d);
        CHECK(lh_rec_fits(3 * CS, 3 * CS - LH_REC_AREA) && !lh_rec_fits(3 * CS, 3 * CS - LH_REC_AREA + 1) && !lh_rec_fits(100, 0));
        CHECK(lh_rec_fits(536 * CS, 2192012) && lh_rec_fits(935 * CS, 3825788));             // the largest bitstreams of the XC7A50T and the XC7A100T
        CHECK(!lh_rec_fits(536 * CS, 536 * CS - LH_REC_AREA + 1));
        CHECK(g.csize == CS);
        LhIo io = { &d, g_old_stamp, g_file_info, g_contig, g_raw, CS };
        Glue gl = { &d, g };
        g_glue = &gl;
        d.size[0] = 11800;                                        // three clusters, 11,776 bytes of them before the area
        CHECK(lh_decide(io, IDENT, 11776, APP_LEN, 0) == LH_HAVE);                     // fits: the record is looked at, and it is this core's
        CHECK(lh_decide(io, IDENT, 11777, APP_LEN, 0) == LH_NO_ROOM);
    }
    // the record itself: a build parses back; a text that does not fit makes none
    {
        uint8_t r[LH_REC_AREA];
        int n = lh_rec_build(IDENT, 77, 4096, 8192, 0x11223344, 0x55667788, r, sizeof(r));
        uint32_t al = 0, bc = 0, ac = 0;
        CHECK(n > 0 && (uint32_t)n <= LH_REC_AREA && r[LH_REC_AREA - 1] == 0xFF && lh_rec_has_magic(r, sizeof(r)));
        CHECK(lh_rec_parse(r, sizeof(r), IDENT, 4096, 8192, &al, &bc, &ac) == LHR_OK && al == 77 && bc == 0x11223344 && ac == 0x55667788);
        CHECK(lh_rec_parse(r, (uint32_t)n - 1, IDENT, 4096, 8192, 0, 0, 0) == LHR_NONE);      // cut short
        r[0] = 0;                                                                              // the destroy: zeros over the magic
        CHECK(!lh_rec_has_magic(r, sizeof(r)) && lh_rec_parse(r, sizeof(r), IDENT, 4096, 8192, 0, 0, 0) == LHR_NONE);
        std::string big(600, 'x');
        CHECK(lh_rec_build(big.c_str(), 1, 0, 0, 0, 0, r, sizeof(r)) == -1);
    }
    // T297 D16 (S10): the application from the SD card: a record with "app len 0" looks at the bitstream file alone (the application file may be missing or old);
    // a record that names the application in the flash is not taken for it, nor the other way round
    {
        const char *bid = "cor4b|amiga|10000|abcd\n";
        Drive d = full(); setrec(d, bid, 0); d.has_file[1] = false;
        LhFound f;
        CHECK(decide(d, bid, 0, &f) == LH_HAVE && f.app_addr == 0);
        d.has_file[0] = false;
        CHECK(decide(d, bid, 0) == LH_NO_BIT);
        d = full();
        CHECK(decide(d, bid, 0) == LH_STAMP_OTHER);                     // the flash way's record: copied once
        d = full(); setrec(d, bid, 0);
        CHECK(decide(d) == LH_STAMP_OTHER);                             // and back: the flash way copies both files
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
    // a read error of the drive is no "in flash"
    {
        // a drive whose read fails in the cluster walk: the decision says so
        Glue gl = { 0, {} };
        Drive e = full();
        gl.g = geo_of(e);
        g_glue = &gl;
        LhIo io = { &e, g_old_stamp, g_file_info, [](void *, uint32_t, uint32_t, uint32_t *) { return -1; }, g_raw, CS };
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
