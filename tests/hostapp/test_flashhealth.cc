// Host test of the flash drive's health (T327 S1-S6, S8): host/app/lib/flashhealth.cc, fatwalk.cc (the walk) and guard.cc (the recovery copy) over the REAL FatFS
// (vendor/gideon chan_fat ff.c, f_expand on) on a RAM disk with the geometry of the flash drive (4096-byte clusters, FAT12). The judge reads files with FatFS itself
// (CRC-32 per file), not with the code under test.
//   S1 slots present, free space split below the slots' size: both files are written in place, no cluster is allocated; the same drive without slots is refused
//   S2 ten starts of alternating cores: no slot is deleted or moved
//   S3 the update writes the recovery copy into its slot: the largest free run is the same before and after (a cut leaves a copy the recovery program refuses)
//   S4 the check: the numbers (largest run, sum, lost, slots, applications over the setting)
//   S5 compaction with each backup place; a stopped write leaves every file restorable
//   S6 freeing lost clusters frees exactly the orphan chains
//   S8 the first boot of the new host on a drive without slots
#include "flashhealth.h"
#include "fileops.h"
#include "guard.h"
#include "guardimg.h"
#include "ff.h"
#include "diskio.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include <map>

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static const uint32_t SS = 512, NSECT = 25600;                  // 12.5 MiB
static const uint32_t CL = 4096;
static std::vector<uint8_t> disk;
static bool power_dead;                                         // from here on no write reaches the disk (a cut)
static int64_t writes_left = -1;                                // sector writes still taking effect (-1: all)

extern "C" {
DSTATUS disk_initialize(uint8_t) { return 0; }
DSTATUS disk_status(uint8_t) { return 0; }
DRESULT disk_read(uint8_t, uint8_t *b, uint32_t s, uint32_t n) { memcpy(b, &disk[(size_t)s * SS], (size_t)n * SS); return RES_OK; }
DRESULT disk_write(uint8_t, const uint8_t *b, uint32_t s, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) {
        if (power_dead) return RES_OK;
        if (writes_left == 0) { power_dead = true; return RES_OK; }
        if (writes_left > 0) writes_left--;
        memcpy(&disk[(size_t)(s + i) * SS], b + (size_t)i * SS, SS);
    }
    return RES_OK;
}
DRESULT disk_ioctl(uint8_t, uint8_t cmd, void *b)
{
    switch (cmd) {
    case CTRL_SYNC: return RES_OK;
    case GET_SECTOR_COUNT: *(uint32_t *)b = NSECT; return RES_OK;
    case GET_SECTOR_SIZE: *(uint16_t *)b = SS; return RES_OK;
    case GET_BLOCK_SIZE: *(uint32_t *)b = 8; return RES_OK;
    }
    return RES_PARERR;
}
DWORD get_fattime(void) { return (46UL << 25) | (10UL << 21) | (24UL << 16); }
}

static FATFS fs;
static void mount()
{
    f_mount(NULL, "0:", 0);
    memset(&fs, 0, sizeof(fs));
    CHECK(f_mount(&fs, "0:", 1) == FR_OK);
}
static void fresh()
{
    disk.assign((size_t)NSECT * SS, 0);
    power_dead = false;
    writes_left = -1;
    MKFS_PARM p = { FM_FAT | FM_SFD, 1, 0, 512, CL };
    static BYTE work[4096];
    CHECK(f_mkfs("0:", &p, work, sizeof(work)) == FR_OK);
    mount();
}
static bool rd(void *, uint32_t off, void *buf, uint32_t n)
{
    if ((uint64_t)off + n > disk.size()) return false;
    memcpy(buf, &disk[off], n);
    return true;
}

static std::string P(const char *vp) { return std::string("0:") + vp; }

// ---- FhFs over FatFS --------------------------------------------------------------------------------------------------------------------------------
static int fault_after = -1;                                    // write() calls that still work; then every operation fails (-1: never)
static bool fault_tick()
{
    if (fault_after < 0) return true;
    if (fault_after == 0) return false;
    fault_after--;
    return true;
}

static int removes;                                             // remove() calls of the code under test
struct FfFs : FhFs {
    bool mkdir(const char *p) { FRESULT r = f_mkdir(P(p).c_str()); return r == FR_OK || r == FR_EXIST; }
    bool remove(const char *p) { removes++; return f_unlink(P(p).c_str()) == FR_OK; }
    void *open_read(const char *p) { FIL *f = new FIL; if (f_open(f, P(p).c_str(), FA_READ) != FR_OK) { delete f; return 0; } return f; }
    int read(void *h, void *buf, uint32_t n) { UINT br = 0; return f_read((FIL *)h, buf, n, &br) == FR_OK ? (int)br : -1; }
    void *create(const char *p, uint32_t reserve, bool *no_run)
    {
        *no_run = false;
        FIL *f = new FIL;
        if (f_open(f, P(p).c_str(), FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) { delete f; return 0; }
        if (reserve) {
            FRESULT r = f_expand(f, reserve, 1);
            if (r != FR_OK) { f_close(f); f_unlink(P(p).c_str()); delete f; *no_run = r == FR_DENIED; return 0; }
        }
        return f;
    }
    void *open_inplace(const char *p) { FIL *f = new FIL; if (f_open(f, P(p).c_str(), FA_WRITE | FA_OPEN_EXISTING) != FR_OK) { delete f; return 0; } return f; }
    bool write(void *h, const void *buf, uint32_t n)
    {
        if (!fault_tick()) return false;
        UINT bw = 0;
        return f_write((FIL *)h, buf, n, &bw) == FR_OK && bw == n;
    }
    bool close(void *h) { bool ok = f_close((FIL *)h) == FR_OK; delete (FIL *)h; return ok; }
    bool free_chain(uint32_t first)
    {
        // a file object that owns the orphan chain, truncated to nothing: FatFS gives the clusters back
        FIL f;
        if (f_open(&f, "0:/.fhtmp", FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return false;
        f.obj.sclust = first;
        f.obj.objsize = 0x7FFFFFFF;
        f.fptr = 0;
        f.flag |= 0x40;                               // FA_MODIFIED (internal to ff.c)
        FRESULT r = f_truncate(&f);
        f_close(&f);
        f_unlink("0:/.fhtmp");
        return r == FR_OK;
    }
    void bottom() { fs.last_clst = 0xFFFFFFFF; }
};

static FfFs ff_fs;
static FhIo io() { FhIo i = { rd, 0, &ff_fs }; return i; }
static FhConfig cfg0() { FhConfig c = FH_DEFAULT_CONFIG; return c; }

// ---- FoFs over FatFS (the guard) and over a map (the medium) --------------------------------------------------------------------------------------------
struct FfFo : FoFs {
    static std::string pp(const char *p) { return P(strncmp(p, "/Flash", 6) ? p : p + 6); }
    bool stat(const char *path, FoStat *st)
    {
        FILINFO fi;
        if (f_stat(pp(path).c_str(), &fi) != FR_OK) return false;
        st->dir = (fi.fattrib & AM_DIR) != 0;
        st->size = fi.fsize;
        return true;
    }
    int dir_entries(const char *) { return 0; }
    bool free_bytes(const char *, uint64_t *b) { DWORD n; FATFS *f; if (f_getfree("0:", &n, &f) != FR_OK) return false; *b = (uint64_t)n * CL; return true; }
    bool same_volume(const char *, const char *) { return true; }
    void *open_read(const char *p) { FIL *f = new FIL; if (f_open(f, pp(p).c_str(), FA_READ) != FR_OK) { delete f; return 0; } return f; }
    void *open_write(const char *p) { FIL *f = new FIL; if (f_open(f, pp(p).c_str(), FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) { delete f; return 0; } return f; }
    int read(void *h, void *buf, uint32_t n) { UINT br = 0; return f_read((FIL *)h, buf, n, &br) == FR_OK ? (int)br : -1; }
    bool write(void *h, const void *buf, uint32_t n)
    {
        if (!fault_tick()) return false;
        UINT bw = 0;
        return f_write((FIL *)h, buf, n, &bw) == FR_OK && bw == n;
    }
    bool close(void *h) { bool ok = f_close((FIL *)h) == FR_OK; delete (FIL *)h; return ok; }
    bool remove(const char *p) { return f_unlink(pp(p).c_str()) == FR_OK; }
    bool rename(const char *a, const char *b) { return f_rename(pp(a).c_str(), pp(b).c_str()) == FR_OK; }
    bool make_dir(const char *p) { FRESULT r = f_mkdir(pp(p).c_str()); return r == FR_OK || r == FR_EXIST; }
    void *open_slot(const char *p, uint32_t len, uint32_t at)
    {
        FIL *f = new FIL;
        if (f_open(f, pp(p).c_str(), FA_WRITE | FA_OPEN_EXISTING) != FR_OK) { delete f; return 0; }
        if (len && len != f_size(f)) {
            bool shrink = len < f_size(f);
            if (f_lseek(f, len) != FR_OK || (shrink && f_truncate(f) != FR_OK) || f_size(f) != len) { f_close(f); delete f; return 0; }
        }
        f_lseek(f, at);
        return f;
    }
};

struct MapFo : FoFs {
    std::map<std::string, std::vector<uint8_t>> files;
    struct H { std::string p; size_t pos; bool w; };
    bool stat(const char *p, FoStat *st) { auto i = files.find(p); if (i == files.end()) return false; st->dir = false; st->size = i->second.size(); return true; }
    int dir_entries(const char *) { return 0; }
    bool free_bytes(const char *, uint64_t *b) { *b = 64u << 20; return true; }
    bool same_volume(const char *, const char *) { return true; }
    void *open_read(const char *p) { if (!files.count(p)) return 0; return new H{ p, 0, false }; }
    void *open_write(const char *p) { files[p].clear(); return new H{ p, 0, true }; }
    int read(void *h, void *buf, uint32_t n)
    {
        H *x = (H *)h;
        auto &b = files[x->p];
        size_t k = b.size() - x->pos < n ? b.size() - x->pos : n;
        memcpy(buf, b.data() + x->pos, k);
        x->pos += k;
        return (int)k;
    }
    bool write(void *h, const void *buf, uint32_t n)
    {
        H *x = (H *)h;
        auto &b = files[x->p];
        b.insert(b.end(), (const uint8_t *)buf, (const uint8_t *)buf + n);
        return true;
    }
    bool close(void *h) { delete (H *)h; return true; }
    bool remove(const char *p) { return files.erase(p) > 0; }
    bool rename(const char *, const char *) { return false; }
};

// ---- the judge ---------------------------------------------------------------------------------------------------------------------------------------
static uint32_t crc32(uint32_t crc, const uint8_t *p, uint32_t n)
{
    crc = ~crc;
    while (n--) { crc ^= *p++; for (int k = 0; k < 8; k++) crc = (crc & 1) ? (crc >> 1) ^ 0xEDB88320u : crc >> 1; }
    return ~crc;
}
static std::vector<uint8_t> pattern(uint32_t n, uint32_t seed)
{
    std::vector<uint8_t> d(n);
    uint32_t x = seed * 2654435761u + 1;
    for (uint32_t i = 0; i < n; i++) { x = x * 1664525u + 1013904223u; d[i] = (uint8_t)(x >> 24); }
    return d;
}
// a file with `size` bytes of the pattern; reserve: one run first (f_expand). Returns false when it does not fit.
static bool put(const char *vp, uint32_t size, uint32_t seed, bool reserve)
{
    FIL f;
    if (f_open(&f, P(vp).c_str(), FA_WRITE | FA_CREATE_ALWAYS) != FR_OK) return false;
    if (reserve && size && f_expand(&f, size, 1) != FR_OK) { f_close(&f); f_unlink(P(vp).c_str()); return false; }
    std::vector<uint8_t> d = pattern(size, seed);
    UINT bw;
    bool ok = f_write(&f, d.data(), size, &bw) == FR_OK && bw == size;
    f_close(&f);
    if (!ok) f_unlink(P(vp).c_str());
    return ok;
}
// CRC-32 and size of a file, read with FatFS
static bool fcrc(const char *vp, uint32_t *crc, uint32_t *size)
{
    FIL f;
    if (f_open(&f, P(vp).c_str(), FA_READ) != FR_OK) return false;
    std::vector<uint8_t> b(65536);
    uint32_t c = 0, t = 0;
    for (;;) {
        UINT br = 0;
        if (f_read(&f, b.data(), b.size(), &br) != FR_OK || br == 0) break;
        c = crc32(c, b.data(), br);
        t += br;
    }
    f_close(&f);
    *crc = c;
    *size = t;
    return true;
}
struct Snap { std::map<std::string, std::pair<uint32_t, uint32_t>> files; std::vector<std::string> dirs; };
static void snap_dir(const std::string &vp, Snap &s)
{
    DIR d;
    FILINFO fi;
    if (f_opendir(&d, P(vp.c_str()).c_str()) != FR_OK) return;
    std::vector<std::pair<std::string, bool>> list;
    while (f_readdir(&d, &fi) == FR_OK && fi.fname[0]) list.push_back({ fi.fname, (fi.fattrib & AM_DIR) != 0 });
    f_closedir(&d);
    for (auto &e : list) {
        std::string p = vp + "/" + e.first;
        if (e.second) { s.dirs.push_back(p); snap_dir(p, s); }
        else { uint32_t c, n; CHECK(fcrc(p.c_str(), &c, &n)); s.files[p] = { c, n }; }
    }
}
static Snap snap() { Snap s; snap_dir("", s); return s; }
static bool same(const Snap &a, const Snap &b)
{
    if (a.files.size() != b.files.size()) return false;
    for (auto &kv : a.files) {
        auto i = b.files.find(kv.first);
        if (i == b.files.end() || i->second != kv.second) return false;
    }
    return true;
}

static FhHealth chk(const FhConfig &c = cfg0(), const FhCoreApp *cores = 0, int n = 0)
{
    FhHealth h;
    FhIo i = io();
    CHECK(fh_check(i, c, cores, n, &h));
    return h;
}
static uint32_t fat_bytes_crc()
{
    FatGeo g;
    CHECK(fat_geometry(rd, 0, &g) == FAT_OK);
    return crc32(0, &disk[g.fat_off], g.data_off - g.fat_off > 0 ? 3000 : 0);
}

// a drive full of blockers of `n` clusters, every second one deleted: free runs of about n clusters, the sum large
static void fill_blockers(uint32_t n, int keep_every)
{
    std::vector<std::string> names;
    for (int i = 0;; i++) {
        char nm[48];
        snprintf(nm, sizeof(nm), "/blk/b%03d.bin", i);
        if (i == 0) f_mkdir("0:/blk");
        if (!put(nm, n * CL, 100 + i, true)) break;
        names.push_back(nm);
    }
    for (size_t i = 0; i < names.size(); i++) {
        if ((int)(i % keep_every) != 0) f_unlink(P(names[i].c_str()).c_str());
    }
    mount();                                                  // a start of the host: the allocation hint is gone
}

// the content of the slots' files a start would write: lengths of the real cores
static const uint32_t BITLEN_A = 536 * CL - 3000, BITLEN_B = 530 * CL + 17;
static const uint32_t APPLEN_A = 300 * CL + 12, APPLEN_B = 500 * CL - 77;

// ---- S1, S2 -------------------------------------------------------------------------------------------------------------------------------------------
static bool start_core(const FhIo &i, int which, uint32_t bit_len, uint32_t app_len, bool *no_run)
{
    std::vector<uint8_t> b = pattern(bit_len, 10 + which), a = pattern(app_len, 20 + which);
    const char *why = "";
    FhConfig c = cfg0();
    return fh_write_slot(i, FH_PATH_BIT, c.bit_clusters * CL, b.data(), bit_len, 0, 0, no_run, &why) &&
           fh_write_slot(i, FH_PATH_APP, c.app_clusters * CL, a.data(), app_len, 0, 0, no_run, &why);
}

static void s1_s2()
{
    printf("-- S1/S2\n");
    // a drive WITH slots, then its free space split into runs of 100 clusters
    fresh();
    FhResult r;
    CHECK(fh_ensure(io(), cfg0(), 0, 0, 0, &r));
    FhHealth h = chk();
    CHECK(h.slots_ok);
    uint32_t first[FH_SLOTS];
    for (int q = 0; q < FH_SLOTS; q++) first[q] = h.slot[q].first;
    fh_release(&h);
    fill_blockers(100, 2);
    h = chk();
    CHECK(h.largest_free < 536 && h.largest_free < h.free_sum && h.free_sum > 536);
    fh_release(&h);
    uint32_t fat_before = fat_bytes_crc();
    bool no_run = false;
    CHECK(start_core(io(), 0, BITLEN_A, APPLEN_A, &no_run));
    CHECK(!no_run);
    CHECK(fat_bytes_crc() == fat_before);                       // no cluster was allocated or freed
    {
        FIL f;
        CHECK(f_open(&f, P(FH_PATH_BIT).c_str(), FA_READ) == FR_OK);
        std::vector<uint8_t> want = pattern(BITLEN_A, 10), got(BITLEN_A);
        UINT br;
        CHECK(f_read(&f, got.data(), BITLEN_A, &br) == FR_OK && br == BITLEN_A && got == want);
        f_close(&f);
    }
    // S2: ten starts, the cores alternate; no slot is deleted, none moves
    removes = 0;
    for (int k = 0; k < 10; k++) {
        bool even = (k & 1) == 0;
        CHECK(start_core(io(), k, even ? BITLEN_A : BITLEN_B, even ? APPLEN_A : APPLEN_B, &no_run));
        mount();                                                // a start of the host
        h = chk();
        CHECK(h.slots_ok);
        for (int q = 0; q < FH_SLOTS; q++) CHECK(h.slot[q].exists && h.slot[q].first == first[q]);
        fh_release(&h);
    }
    CHECK(removes == 0);                                        // a start deletes nothing
    CHECK(fat_bytes_crc() == fat_before);
    // the control of S1: the same kind of drive without slots - the start is refused for want of a run of the size
    fresh();
    fill_blockers(100, 2);
    h = chk();
    CHECK(h.largest_free < 536);
    fh_release(&h);
    no_run = false;
    CHECK(!start_core(io(), 0, BITLEN_A, APPLEN_A, &no_run));
    CHECK(no_run);
    printf("PASS S1 S2: slots in place on a split drive, 10 starts, first clusters unchanged; control: no slots -> no run\n");
}

// ---- S4 -----------------------------------------------------------------------------------------------------------------------------------------------
// an orphan chain: a file whose directory entry is marked deleted on the disk without its clusters being freed
static void orphan_raw(uint32_t first_cluster_hint)
{
    // find the root entry whose first cluster is `first_cluster_hint` and mark it deleted, on the disk itself (the volume is unmounted around it)
    FatGeo g;
    CHECK(fat_geometry(rd, 0, &g) == FAT_OK);
    f_mount(NULL, "0:", 0);
    bool done = false;
    for (uint32_t k = 0; k < g.root_ents && !done; k++) {
        uint8_t *e = &disk[g.root_off + k * 32];
        if (e[0] == 0) break;
        uint32_t fc = e[26] | (e[27] << 8);
        if (fc == first_cluster_hint && e[0] != 0xE5) {
            // also its long-name parts, in front of it
            e[0] = 0xE5;
            for (uint32_t j = k; j > 0 && (disk[g.root_off + (j - 1) * 32 + 11] & 0x3F) == 0x0F; j--) disk[g.root_off + (j - 1) * 32] = 0xE5;
            done = true;
        }
    }
    CHECK(done);
    mount();
}

static void s4()
{
    printf("-- S4\n");
    fresh();
    FhResult r;
    CHECK(fh_ensure(io(), cfg0(), 0, 0, 0, &r));
    FhHealth h = chk();
    CHECK(h.slots_ok && h.lost == 0 && h.lost_chains == 0);
    CHECK(h.largest_free == h.free_sum);                        // a clean drive: one free run
    uint32_t total = h.total;
    CHECK(h.slot[FH_SLOT_BIT].clusters == 536 && h.slot[FH_SLOT_APP].clusters == 512 && h.slot[FH_SLOT_REC].clusters == 444);
    CHECK(h.slot_clusters == 536 + 512 + 444);
    CHECK(h.free_sum == total - h.used);
    fh_release(&h);
    // a file, an orphan of 7 clusters, a core whose application is larger than the setting
    CHECK(put("/data.bin", 5 * CL, 3, true));
    FIL f;
    CHECK(f_open(&f, "0:/orph.bin", FA_WRITE | FA_CREATE_ALWAYS) == FR_OK);
    CHECK(f_expand(&f, 7 * CL, 1) == FR_OK);
    uint32_t orphan_first = f.obj.sclust;
    f_close(&f);
    orphan_raw(orphan_first);
    FhCoreApp cores[3] = { { "Small", 300 }, { "BigApp", 700 }, { "Edge", 512 } };
    h = chk(cfg0(), cores, 3);
    CHECK(h.lost == 7 && h.lost_chains == 1 && h.lost_freeable == 7);
    CHECK(h.over_n == 1 && !strcmp(h.over[0].name, "BigApp") && h.over_max == 700);
    CHECK(h.slots_ok && h.slot[0].one_run && h.slot[1].one_run && h.slot[2].one_run);
    CHECK(h.used == 536 + 512 + 444 + 1 + 5 + 7 + h.dirs + 0 || h.used == 536 + 512 + 444 + 5 + 7 + h.dirs);
    // the map
    uint32_t nbit = 0, nlost = 0, nfree = 0;
    for (uint32_t k = 0; k < h.total; k++) { nbit += h.map[k] == FH_C_BIT; nlost += h.map[k] == FH_C_LOST; nfree += h.map[k] == FH_C_FREE; }
    CHECK(nbit == 536 && nlost == 7 && nfree == h.free_sum);
    fh_release(&h);
    // a slot that is split: the check says so
    CHECK(f_unlink(P(FH_PATH_APP).c_str()) == FR_OK);
    fill_blockers(30, 2);
    h = chk();
    CHECK(!h.slot[FH_SLOT_APP].exists && !h.slots_ok);
    fh_release(&h);
    printf("PASS S4: largest run %s, free sum, lost 7 in 1 chain, slots, over-setting core named, map classes\n", "exact");
}

// ---- S6 -----------------------------------------------------------------------------------------------------------------------------------------------
static void s6()
{
    printf("-- S6\n");
    fresh();
    f_mkdir("0:/docs");
    CHECK(put("/docs/a.txt", 3 * CL + 5, 1, false));
    CHECK(put("/b.bin", 9 * CL, 2, true));
    uint32_t c0[3];
    for (int i = 0; i < 3; i++) {
        char nm[32];
        snprintf(nm, sizeof(nm), "/o%d.bin", i);
        FIL f;
        CHECK(f_open(&f, P(nm).c_str(), FA_WRITE | FA_CREATE_ALWAYS) == FR_OK);
        CHECK(f_expand(&f, (2 + i * 3) * CL, 1) == FR_OK);       // 2, 5, 8 clusters
        c0[i] = f.obj.sclust;
        f_close(&f);
    }
    CHECK(put("/z.bin", 4 * CL, 9, false));
    for (int i = 0; i < 3; i++) orphan_raw(c0[i]);
    Snap before = snap();
    FhHealth h = chk();
    CHECK(h.lost == 15 && h.lost_chains == 3 && h.lost_freeable == 15);
    uint32_t used_before = h.used, free_before = h.free_sum;
    fh_release(&h);
    FhResult r;
    CHECK(fh_free_lost(io(), &r) && r.ok && r.freed == 15);
    h = chk();
    CHECK(h.lost == 0 && h.free_sum == free_before + 15 && h.used == used_before - 15);
    fh_release(&h);
    Snap after = snap();
    CHECK(same(before, after));                                 // every file unchanged
    // the second call finds nothing
    CHECK(fh_free_lost(io(), &r) && r.freed == 0);
    // the FAT is consistent for FatFS: a new file lands in the freed clusters and every old file still reads
    CHECK(put("/new.bin", 15 * CL, 77, true));
    Snap withnew = snap();
    for (auto &kv : before.files) CHECK(withnew.files.count(kv.first) && withnew.files[kv.first] == kv.second);
    printf("PASS S6: 3 orphan chains (15 clusters) freed, every file unchanged, nothing else touched\n");
}

// ---- a drive with a life: folders, long names, fragments, the three slots in a start-time state ---------------------------------------------------------------
static void messy()
{
    fresh();
    FhResult r;
    CHECK(fh_ensure(io(), cfg0(), 0, 0, 0, &r));
    bool nr;
    CHECK(start_core(io(), 0, BITLEN_A, APPLEN_A, &nr));
    f_mkdir("0:/cores");
    f_mkdir("0:/cores/deep");
    f_mkdir("0:/empty");
    CHECK(put("/cores/Long File Name Alpha.cor", 150 * CL + 3, 31, false));
    CHECK(put("/cores/deep/b.cfg", 100, 32, false));
    CHECK(put("/cores/deep/another long name.txt", 5000, 33, false));
    CHECK(put("/readme.txt", 1, 34, false));
    fill_blockers(60, 3);                                       // the rest of the drive: pieces
    CHECK(put("/after.bin", 70 * CL + 1, 35, false));
    CHECK(put("/hostrecovery.dat", 0, 36, false));
    // the recovery copy gets a real length
    std::vector<uint8_t> d = pattern(444 * CL - 100, 40);
    FIL f;
    CHECK(f_open(&f, P(FH_PATH_REC).c_str(), FA_WRITE | FA_OPEN_EXISTING) == FR_OK);
    UINT bw;
    CHECK(f_write(&f, d.data(), 444 * CL - 100, &bw) == FR_OK);
    f_close(&f);
}

static int stop_progress(void *ctx, int, const char *) { return *(int *)ctx; }

static void s5_one(FhSink &sink, const char *name, bool stop_mid)
{
    messy();
    Snap before = snap();
    FhHealth h = chk();
    CHECK(h.largest_free < h.free_sum && h.compactable);
    uint32_t fsum = h.free_sum;
    fh_release(&h);
    FhResult r;
    if (!stop_mid) {
        CHECK(fh_compact(io(), sink, 0, 0, &r) && r.ok && r.compacted);
        Snap after = snap();
        CHECK(same(before, after));                             // every file byte-identical (CRC-32 and size)
        CHECK(before.dirs.size() == after.dirs.size());
        h = chk();
        CHECK(h.largest_free == h.free_sum);                    // the free space is one run
        CHECK(h.free_sum <= fsum + 1 && h.free_sum + 8 >= fsum);
        for (int q = 0; q < FH_SLOTS; q++) CHECK(h.slot[q].exists && h.slot[q].one_run);
        fh_release(&h);
        CHECK(!fh_backup_pending(sink));                        // the backup is gone after a whole compaction
    } else {
        // the write-back stops after a number of writes (a cut: the disk takes nothing more), the backup stays
        fault_after = 40;
        CHECK(!fh_compact(io(), sink, 0, 0, &r));
        fault_after = -1;
        CHECK(fh_backup_pending(sink));
        mount();
        CHECK(!same(before, snap()));                           // the drive is half written
        CHECK(fh_restore(io(), sink, 0, 0, &r) && r.ok && r.restored);
        Snap after = snap();
        CHECK(same(before, after));
        h = chk();
        CHECK(h.largest_free == h.free_sum);
        fh_release(&h);
        CHECK(!fh_backup_pending(sink));
    }
    printf("  ok %s%s\n", name, stop_mid ? " (stopped, restored from the backup)" : "");
}

static void s5()
{
    printf("-- S5\n");
    static uint8_t *ram = (uint8_t *)malloc(14u << 20);
    FhRamSink rs(ram, 14u << 20);
    s5_one(rs, "backup in DDR2", false);
    FhRamSink rs2(ram, 14u << 20);
    s5_one(rs2, "backup in DDR2", true);
    MapFo medium;
    FhSink *ms = fh_file_sink(&medium, "/SD/flash.bak", "SD card");
    s5_one(*ms, "backup on the medium", false);
    CHECK(medium.files.count("/SD/flash.bak") == 0);
    s5_one(*ms, "backup on the medium", true);
    delete ms;
    // a drive that is tidy is left alone
    fresh();
    FhResult r;
    CHECK(fh_ensure(io(), cfg0(), 0, 0, 0, &r));
    MapFo m2;
    FhSink *s2 = fh_file_sink(&m2, "/SD/flash.bak", "SD card");
    CHECK(fh_compact(io(), *s2, 0, 0, &r) && r.ok && !r.compacted && m2.files.empty());
    delete s2;
    // a stop before the drive is emptied leaves it as it was
    messy();
    Snap before = snap();
    int stop = 1;
    MapFo m3;
    FhSink *s3 = fh_file_sink(&m3, "/SD/flash.bak", "SD card");
    CHECK(!fh_compact(io(), *s3, stop_progress, &stop, &r));
    CHECK(same(before, snap()) && m3.files.empty());
    delete s3;
    printf("PASS S5: compaction with the backup in DDR2 and on the medium: every file byte-identical, the free space one run, stopped write restored\n");
}

// ---- S3: the update writes the recovery copy into its slot ------------------------------------------------------------------------------------------------
struct Mem : CorSource {
    std::vector<uint8_t> d;
    uint32_t size() { return (uint32_t)d.size(); }
    bool read(uint32_t off, void *buf, uint32_t len) { if ((uint64_t)off + len > d.size()) return false; memcpy(buf, d.data() + off, len); return true; }
};
static Mem host_image(uint32_t total, uint32_t seed)
{
    // a host application as the recovery program takes it: 12-byte header (dest, len, run) and `len` bytes
    Mem m;
    uint32_t len = total - 12;
    m.d = pattern(total, seed);
    uint32_t dest = 0x220000, run = 0x220010;
    memcpy(&m.d[0], &dest, 4);
    memcpy(&m.d[4], &len, 4);
    memcpy(&m.d[8], &run, 4);
    return m;
}

static void s3()
{
    printf("-- S3\n");
    fresh();
    FhResult r;
    CHECK(fh_ensure(io(), cfg0(), 0, 0, 0, &r));
    fill_blockers(90, 2);                                       // the free space: pieces; the recovery copy has its slot
    static FfFo fo;
    guard_install_fs(&fo);
    CHECK(put("/trx/hostrecovery.stm", 20, 5, false));          // the provisioning of a boot has written it
    mount();
    FhHealth h = chk();
    uint32_t big0 = h.largest_free, sum0 = h.free_sum, first = h.slot[FH_SLOT_REC].first;
    fh_release(&h);
    const char *why = "";
    bool room = false;
    // the first copy: the slot holds 444 clusters; the image has 1,817,592 bytes (443.75 clusters)
    Mem a = host_image(1817592, 51);
    uint32_t ca = fw_crc32(a.d.data(), (uint32_t)a.d.size());
    CHECK(guard_copy_write(a, (uint32_t)a.d.size(), ca, &why, &room));
    mount();
    h = chk();
    CHECK(h.largest_free == big0 && h.free_sum == sum0);        // the largest free run is the same before and after
    CHECK(h.slot[FH_SLOT_REC].first == first && h.slot[FH_SLOT_REC].one_run && h.slot[FH_SLOT_REC].size == a.d.size());
    fh_release(&h);
    CHECK(guard_copy_current((uint32_t)a.d.size(), ca));
    {
        uint32_t tot;
        uint8_t hd[12];
        FIL f;
        CHECK(f_open(&f, P(FH_PATH_REC).c_str(), FA_READ) == FR_OK);
        UINT br;
        f_read(&f, hd, 12, &br);
        CHECK(guardimg_ok(hd, f_size(&f), &tot) && tot == a.d.size());
        f_close(&f);
    }
    // the next update, another image of the same size, and a larger one that crosses a cluster edge
    Mem b = host_image(1817592, 52);
    uint32_t cb = fw_crc32(b.d.data(), (uint32_t)b.d.size());
    CHECK(guard_copy_write(b, (uint32_t)b.d.size(), cb, &why, &room));
    mount();
    h = chk();
    CHECK(h.largest_free == big0 && h.free_sum == sum0 && h.slot[FH_SLOT_REC].first == first);
    fh_release(&h);
    CHECK(guard_copy_current((uint32_t)b.d.size(), cb));
    // a cut during the write of the body: the header is zero, the recovery program refuses the file
    Mem c = host_image(1817592, 53);
    uint32_t cc = fw_crc32(c.d.data(), (uint32_t)c.d.size());
    fault_after = 3;
    CHECK(!guard_copy_write(c, (uint32_t)c.d.size(), cc, &why, &room));
    fault_after = -1;
    {
        uint32_t tot;
        uint8_t hd[12];
        FIL f;
        mount();
        CHECK(f_open(&f, P(FH_PATH_REC).c_str(), FA_READ) == FR_OK);
        UINT br;
        f_read(&f, hd, 12, &br);
        CHECK(!guardimg_ok(hd, f_size(&f), &tot));
        f_close(&f);
    }
    printf("PASS S3: the recovery copy is written into its slot (largest free run %u before and after, first cluster unchanged); a cut leaves a file the recovery program refuses\n", (unsigned)big0);
}

// ---- S8 ------------------------------------------------------------------------------------------------------------------------------------------------
// a drive of 0.3.4: the three files exactly as long as their content, no reservation
static void old_drive()
{
    fresh();
    f_mkdir("0:/legacy");
    f_mkdir("0:/trx");
    CHECK(put("/legacy/fullcore.bit", 536 * CL - 3000, 1, false));
    CHECK(put("/legacy/fullcore.app", 317 * CL - 50, 2, false));
    CHECK(put("/legacy/fullcore.stm", 60, 3, false));
    CHECK(put("/trx/hostrecovery.app", 1817592, 4, false));
    CHECK(put("/trx/hostrecovery.stm", 20, 5, false));
}

static void s8()
{
    printf("-- S8\n");
    // (a) a free run holds the slots: they are made, the old exact-size copies become slots
    old_drive();
    FhResult r;
    FhHealth h = chk();
    CHECK(!h.slots_ok || h.slot[FH_SLOT_APP].small);
    fh_release(&h);
    CHECK(fh_ensure(io(), cfg0(), 0, 0, 0, &r) && r.ok && !r.deleted_copy && !r.compacted);
    h = chk();
    CHECK(h.slots_ok && h.slot[FH_SLOT_BIT].clusters >= 536 && h.slot[FH_SLOT_APP].clusters == 512);
    uint32_t c, n;
    CHECK(fcrc("/trx/hostrecovery.app", &c, &n) && n == 1817592);   // the recovery copy was not touched
    fh_release(&h);
    // (b) the files are slots already: a drive with split free space is left alone
    old_drive();
    fill_blockers(60, 2);
    Snap b0 = snap();
    CHECK(fh_ensure(io(), cfg0(), 0, 0, 0, &r) && r.ok && !r.deleted_copy && !r.compacted);
    CHECK(same(b0, snap()));
    // (c) no sink, no run: the boot says why not
    {
        old_drive();
        f_unlink("0:/legacy/fullcore.bit");
        f_unlink("0:/legacy/fullcore.app");
        f_unlink("0:/legacy/fullcore.stm");
        fill_blockers(60, 2);
        // the copy is gone already, the pieces are 60 clusters: only a rewrite helps
        FhResult r2;
        CHECK(!fh_ensure(io(), cfg0(), 0, 0, 0, &r2));
        CHECK(r2.why && r2.why[0] && r2.deleted_copy);
        printf("  no sink: %s\n", r2.why);
        // with the backup place: the drive is rewritten, the slots are made, every file is as it was
        Snap before = snap();
        MapFo medium;
        FhSink *ms = fh_file_sink(&medium, "/SD/flash.bak", "SD card");
        CHECK(fh_ensure(io(), cfg0(), ms, 0, 0, &r2) && r2.ok && r2.compacted);
        h = chk();
        CHECK(h.slots_ok);
        fh_release(&h);
        Snap after = snap();
        for (auto &kv : before.files) CHECK(after.files.count(kv.first) && after.files[kv.first] == kv.second);
        CHECK(medium.files.empty());
        // (d) a rewrite cut in the middle: the next boot completes it from the backup before it checks anything
        old_drive();
        f_unlink("0:/legacy/fullcore.bit");
        f_unlink("0:/legacy/fullcore.app");
        f_unlink("0:/legacy/fullcore.stm");
        fill_blockers(60, 2);
        Snap b2 = snap();
        fault_after = 30;
        CHECK(!fh_ensure(io(), cfg0(), ms, 0, 0, &r2));
        fault_after = -1;
        mount();
        CHECK(fh_backup_pending(*ms));
        CHECK(fh_ensure(io(), cfg0(), ms, 0, 0, &r2) && r2.ok && r2.restored);
        Snap a2 = snap();
        for (auto &kv : b2.files) CHECK(a2.files.count(kv.first) && a2.files[kv.first] == kv.second);
        h = chk();
        CHECK(h.slots_ok);
        fh_release(&h);
        delete ms;
    }
    printf("PASS S8: slots made on a drive without them; room made (core copy, then a rewrite with the backup); a cut rewrite is completed at the next boot; no sink: the text says why\n");
}

int main()
{
    s1_s2();
    s4();
    s6();
    s5();
    s3();
    s8();
    printf("%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
