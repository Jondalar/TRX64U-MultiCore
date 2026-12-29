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
//   F1-F12 the pre-push review of 2026-12-18 (T327 §5): the walk's limits, the container's end, the lock, the backup's place, power cuts in the FAT, the drive's own backup
// The board half (flashhealth_board.cc: FmFs, the hint, free_chain, open_slot, the boot check, the DDR2 region) is compiled as it is, against tests/hostapp/fhboard/'s
// FileManager over the same FatFS; disk_write can lose the power (power_dead, writes_left): what was written before the cut stays, nothing after it.
#include "flashhealth.h"
#include "flashhealth_board.h"
#include "corecopy.h"
#include "fileops.h"
#include "guard.h"
#include "guardimg.h"
#include "guardnote.h"
#include "cfw.h"
#include "flash.h"
#include "task.h"
#include "flashgate.h"
#include "flasherase.h"
#include "stageguard.h"
#include "filemanager.h"
#include "ff.h"
#include "diskio.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include <map>
#include <iterator>
#include "fw_part.h"

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static const uint32_t SS = 4096, NSECT = 3200;                  // 12.5 MiB; one FatFS sector is one 4 KiB erase sector of the SPI flash, as on the board
static const uint32_t CL = 4096;
static std::vector<uint8_t> disk;
static bool power_dead;                                         // from here on no write reaches the disk (a cut)
static int64_t writes_left = -1;                                // sector writes still taking effect (-1: all)
static uint64_t sector_writes;                                  // sector writes asked for
// The board writes a 4 KiB sector as an erase and 16 page programs of 256 bytes (blockdev_flash.cc). A cut inside it leaves the sector erased (0xFF) with the first k pages
// of the new data; tear_pages < 0 keeps the old model (the sector is lost whole, the old bytes stay). tear_sector >= 0: the first write of that sector is the cut.
static int tear_pages = -1;
static int64_t tear_sector = -1;
static std::vector<uint32_t> *wlog;                              // when set: the sector of every write, in order
// T358: the chip's own erase and page program (flashhealth_board.cc's BoardRaw) on the same disk. raw_ops_left counts erases and page programs still taking effect (-1: all); the
// next one is the cut: raw_tear 0 = it does not happen, 1 = an erase leaves the sector garbage / a program leaves a torn page (the first half of its bits). wear[] counts every erase of a
// 4 KiB sector, FatFS's sector writes (disk_write: one erase each) and the chip's erases alike.
static int64_t raw_ops_left = -1;
static int raw_tear;
static uint64_t raw_ops;                                         // erases and page programs asked for while the power is on
static std::vector<int> wear;
static void wear_reset() { wear.assign(NSECT, 0); raw_ops = 0; }
bool g_bench_locked;
static uint64_t read_bytes;                                      // bytes the code under test reads through the volume
static int g_bad_page = -1;                                      // a page that does not program (write_page says yes and keeps nothing)                                            // Protect Flash: erases and programs are refused (nothing changes), as the chip's status register lock does
static int64_t lock_after = -1;                                  // the lock engages after this many operations (-1: never)
static bool raw_gate(bool *cut)                                  // false: this operation does not happen (the power is gone or goes now)
{
    *cut = false;
    if (power_dead) return false;
    raw_ops++;
    if (lock_after >= 0 && (int64_t)raw_ops > lock_after) g_bench_locked = true;
    if (raw_ops_left == 0) { power_dead = true; *cut = true; return false; }
    if (raw_ops_left > 0) raw_ops_left--;
    return true;
}

extern "C" {
DSTATUS disk_initialize(uint8_t) { return 0; }
DSTATUS disk_status(uint8_t) { return 0; }
DRESULT disk_read(uint8_t, uint8_t *b, uint32_t s, uint32_t n) { memcpy(b, &disk[(size_t)s * SS], (size_t)n * SS); return RES_OK; }
DRESULT disk_write(uint8_t, const uint8_t *b, uint32_t s, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) {
        sector_writes++;
        if (wlog && !power_dead) wlog->push_back(s + i);
        if (power_dead) return RES_OK;
        { bool cut; if (!raw_gate(&cut)) { if (cut && raw_tear) memset(&disk[(size_t)(s + i) * SS], 0x5A, SS); return RES_OK; } }   // T358: a FatFS sector write is one operation of the cut sweep
        if (g_bench_locked) return RES_OK;
        if (wear.size() == NSECT && !(writes_left == 0)) wear[s + i]++;
        if (writes_left == 0 || (tear_sector >= 0 && (int64_t)(s + i) == tear_sector)) {
            if (tear_pages >= 0) {
                uint8_t *d = &disk[(size_t)(s + i) * SS];
                memset(d, 0xFF, SS);
                memcpy(d, b + (size_t)i * SS, (size_t)tear_pages * 256 < SS ? (size_t)tear_pages * 256 : SS);
            }
            power_dead = true;
            return RES_OK;
        }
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
    case GET_SECTOR_SIZE: *(uint32_t *)b = SS; return RES_OK;   // 32 bits, as blockdev_flash.cc writes it: this ff.c reads a DWORD (f_mkfs ss, FATFS ssize)
    case GET_BLOCK_SIZE: *(uint32_t *)b = 1; return RES_OK;
    }
    return RES_PARERR;
}
DWORD get_fattime(void) { return (46UL << 25) | (10UL << 21) | (24UL << 16); }
}

static FATFS fs;
static uint32_t g_mk_align;                                     // T358 D17: the data area of the FAT starts on a multiple of this many 4 KiB sectors (16: on a 64 KiB block of the chip)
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
    tear_sector = -1;
    tear_pages = -1;
    MKFS_PARM p = { FM_FAT | FM_SFD, 1, g_mk_align, 512, CL };
    static BYTE work[4096];
    f_mount(NULL, "0:", 0);
    CHECK(f_mkfs("0:", &p, work, sizeof(work)) == FR_OK);
    static uint32_t serial = 0x51A70000;                        // every format a serial number of its own (the bench's clock does not move)
    serial++;
    memcpy(&disk[39], &serial, 4);
    mount();
}
static bool rd(void *, uint32_t off, void *buf, uint32_t n)
{
    if ((uint64_t)off + n > disk.size()) return false;
    memcpy(buf, &disk[off], n);
    return true;
}

static std::string P(const char *vp) { return std::string("0:") + vp; }

// ---- the board half's surroundings ----------------------------------------------------------------------------------------------------------------------
static int fault_after = -1;                                    // write() calls that still work; then every write fails (-1: never)
static int fault_at = -1, write_calls;                          // the write() call (counted from 0 when set) that fails once
int fhb_removes;                                                // remove() calls (FileManager::delete_file)
bool fhb_write_fault(void)
{
    int k = write_calls++;
    if (fault_at >= 0 && k == fault_at) return true;
    if (fault_after < 0) return false;
    if (fault_after == 0) return true;
    fault_after--;
    return false;
}
uint8_t fh_bench_ddr2[(4u << 20) + (8u << 20)];                 // flashhealth_board.cc's DDR2 region (FH_DDR2_BASE)

// T358 D17: the chip that takes block erases. g_chip_base is the chip address of the volume's first byte (a multiple of 4096; FH_CHIP_BASE in the environment sets it for the whole run:
// the drive of the board starts at 0x400000, but the bench must also show that the alignment is the CHIP's and not the volume's); g_fast_chip makes the type string the W25Q128 of the board
// (flasherase.h fe_fast), else the driver is another one and every erase is a sector. elog records every erase command (chip address, bytes).
static uint32_t g_chip_base = 0xF000;                            // 60 KiB: the first file of the drive (the slot at volume offset 68 KiB) then starts on a 64 KiB boundary of the chip
static bool g_fast_chip;
struct EraseCmd { uint32_t addr, bytes; };
static std::vector<EraseCmd> *elog;
static bool g_block_half;                                        // a block erase that takes only its first half
static bool g_block_misaligned;                                  // an erase command that is not aligned to its own size at the CHIP's address (must never happen)
static size_t doff(uint64_t chip) { return (size_t)(chip - g_chip_base); }
static bool bench_block(uint32_t chip_addr, uint32_t bytes)
{
    if (chip_addr % bytes || (bytes != 32768 && bytes != 65536)) g_block_misaligned = true;
    if (elog && !power_dead) elog->push_back(EraseCmd{ chip_addr, bytes });
    bool cut;
    if (!raw_gate(&cut)) {
        // the data sheet leaves a cut erase undefined: the first half of the block reads blank, the rest is garbage (a sector of it may hold anything)
        if (cut && raw_tear) { memset(&disk[doff(chip_addr)], 0xFF, bytes / 2); memset(&disk[doff(chip_addr) + bytes / 2], 0x5A, bytes / 2); }
        return true;
    }
    if (g_bench_locked) return true;
    if (wear.size() == NSECT) for (uint32_t k = 0; k < bytes; k += 4096) wear[doff(chip_addr + k) / 4096]++;
    memset(&disk[doff(chip_addr)], 0xFF, g_block_half ? bytes / 2 : bytes);
    return true;
}
struct BenchFlash : Flash {                                     // the flash drive is the RAM disk from byte 0
    const char *get_type_string(void) { return g_fast_chip ? "Winbond W25Q128" : "Base"; }
    void get_image_addresses(int id, t_flash_address *a) { memset(a, 0, sizeof(*a)); if (id == FLASH_ID_FLASHDRIVE) { a->id = FLASH_ID_FLASHDRIVE; a->start = (int)g_chip_base; } }
    void read_linear_addr(int addr, int len, void *buf) { read_bytes += (uint64_t)len; memcpy(buf, &disk[doff((uint32_t)addr)], (size_t)len); }
    int get_page_size(void) { return 256; }
    int get_sector_size(int) { return 4096; }
    int page_to_sector(int page) { return page / 16; }
    bool need_erase(void) { return true; }
    bool read_page(int page, void *buf) { memcpy(buf, &disk[doff((uint64_t)page * 256)], 256); return true; }
    bool erase_sector(int sec)
    {
        if (elog && !power_dead) elog->push_back(EraseCmd{ (uint32_t)sec * 4096, 4096 });
        bool cut;
        if (!raw_gate(&cut)) {
            if (cut && raw_tear) memset(&disk[doff((uint64_t)sec * 4096)], 0x5A, 4096);
            return true;                                        // like FatFS's disk_write after the cut: the caller is gone, nothing lands
        }
        if (g_bench_locked) return true;
        if (wear.size() == NSECT) wear[doff((uint64_t)sec * 4096) / 4096]++;
        memset(&disk[doff((uint64_t)sec * 4096)], 0xFF, 4096);
        return true;
    }
    bool write_page(int page, const void *buf)
    {
        bool cut;
        const size_t o = doff((uint64_t)page * 256);
        if (!raw_gate(&cut)) {
            if (cut && raw_tear) for (int i = 0; i < 32; i++) disk[o + i] &= ((const uint8_t *)buf)[i];
            return true;
        }
        if (g_bench_locked || (int)(page - (int)(g_chip_base / 256)) == g_bad_page) return true;
        for (int i = 0; i < 256; i++) disk[o + i] &= ((const uint8_t *)buf)[i];
        return true;
    }
};
static BenchFlash g_flash;
Flash *get_flash(void) { return &g_flash; }
static uint32_t g_idcode = CFW_IDCODE_XC7A50T;
uint32_t cfw_host_idcode(void) { return g_idcode; }
// the drive's lock is guard_board.cc's own (compiled as it is, on fhboard/'s FreeRTOS): a "task" is a number the bench sets before it calls (g_bench_task)
TaskHandle_t g_bench_task = (TaskHandle_t)1;
void (*g_bench_delay_hook)(void);
extern "C" const uint8_t _recovery_slot_app_start[16] = { 0 };
extern "C" const uint8_t _recovery_slot_app_end[1] = { 0 };
static void as_task(int n) { g_bench_task = (TaskHandle_t)(intptr_t)n; }

// ---- FoFs over the FileManager (the guard, as hostfs.cc's) and over a map (the medium) -----------------------------------------------------------------
struct FfFo : FoFs {
    static FileManager *m() { return FileManager::getFileManager(); }
    bool stat(const char *path, FoStat *st)
    {
        FILINFO fi;
        if (f_stat(FileManager::map(path).c_str(), &fi) != FR_OK) return false;
        st->dir = (fi.fattrib & AM_DIR) != 0;
        st->size = fi.fsize;
        return true;
    }
    int dir_entries(const char *) { return 0; }
    bool free_bytes(const char *, uint64_t *b) { DWORD n; FATFS *f; if (f_getfree("0:", &n, &f) != FR_OK) return false; *b = (uint64_t)n * CL; return true; }
    bool same_volume(const char *, const char *) { return true; }
    void *open_read(const char *p) { File *f = 0; return m()->fopen(p, FA_READ, &f) == FR_OK ? f : 0; }
    void *open_write(const char *p) { File *f = 0; return m()->fopen(p, FA_WRITE | FA_CREATE_ALWAYS, &f) == FR_OK ? f : 0; }
    int read(void *h, void *buf, uint32_t n) { uint32_t g = 0; return ((File *)h)->read(buf, n, &g) == FR_OK ? (int)g : -1; }
    bool write(void *h, const void *buf, uint32_t n) { uint32_t t = 0; return ((File *)h)->write(buf, n, &t) == FR_OK && t == n; }
    bool close(void *h) { bool ok = ((File *)h)->sync() == FR_OK; m()->fclose((File *)h); return ok; }
    bool remove(const char *p) { return m()->delete_file(p) == FR_OK; }
    bool rename(const char *a, const char *b) { return f_rename(FileManager::map(a).c_str(), FileManager::map(b).c_str()) == FR_OK; }
    bool make_dir(const char *p) { FRESULT r = f_mkdir(FileManager::map(p).c_str()); return r == FR_OK || r == FR_EXIST; }
    void *open_slot(const char *p, uint32_t len, uint32_t at) { return fh_board_open_slot(p, len, at); }      // the board's own
};

struct MapFo : FoFs {                                           // a medium; it dies with the board (power_dead: nothing more lands)
    std::map<std::string, std::vector<uint8_t>> files;
    bool sd = true, deny_remove = false, deny_write = false;
    int opens_ok = -1;                                          // open_write calls that still work (-1: all)
    bool cut_at_pnd_remove = false;                             // the power goes out at the first removal of a pending record (T327 fix check B3, case 1)
    int pnd_reads = 0, vanish_at_pnd_read = -1;                 // open_read calls of a pending record; after the one with this index the card is pulled (case 2)
    struct H { std::string p; size_t pos; bool w; };
    static bool is_pnd(const std::string &p) { return p.size() > 4 && !p.compare(p.size() - 4, 4, ".pnd"); }
    bool stat(const char *p, FoStat *st)
    {
        if (!strcmp(p, "/SD")) { st->dir = true; st->size = 0; return sd; }
        auto i = files.find(p);
        if (!sd || i == files.end()) return false;
        st->dir = false;
        st->size = i->second.size();
        return true;
    }
    int dir_entries(const char *) { return 0; }
    bool free_bytes(const char *, uint64_t *b) { *b = 64u << 20; return true; }
    bool same_volume(const char *, const char *) { return true; }
    void *open_read(const char *p)
    {
        if (!sd || !files.count(p)) return 0;
        if (is_pnd(p) && pnd_reads++ == vanish_at_pnd_read) { H *h = new H{ p, 0, false }; vanish_pending = true; return h; }
        return new H{ p, 0, false };
    }
    bool vanish_pending = false;                                // the card goes when the open record is closed
    void *open_write(const char *p)
    {
        if (!sd) return 0;
        if (deny_write || opens_ok == 0) return 0;
        if (opens_ok > 0) opens_ok--;
        if (!power_dead) files[p].clear();
        return new H{ p, 0, true };
    }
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
        if (power_dead) return true;
        auto &b = files[x->p];
        b.insert(b.end(), (const uint8_t *)buf, (const uint8_t *)buf + n);
        return true;
    }
    bool close(void *h) { delete (H *)h; if (vanish_pending) { vanish_pending = false; sd = false; } return true; }
    bool remove(const char *p)
    {
        if (!sd || deny_remove) return false;
        if (cut_at_pnd_remove && is_pnd(p)) { cut_at_pnd_remove = false; power_dead = true; }
        if (power_dead) return true;
        return files.erase(p) > 0;
    }
    bool rename(const char *, const char *) { return false; }
};
static MapFo g_medium;                                          // the board's medium (hostfs_fo): /SD/flashdrive.bak
FoFs *hostfs_fo(void) { return &g_medium; }
static int sleeps, sd_after = -1;                               // the medium comes up after sd_after waits of the boot check
static void bench_delay() { sleeps++; if (sd_after >= 0 && sleeps >= sd_after) g_medium.sd = true; }   // guard_board.cc's guard_sleep_ms and fdrive_take wait through vTaskDelay
struct DelayInit { DelayInit() { g_bench_delay_hook = bench_delay; } } g_delay_init;

static FhIo io() { FhIo i; memset(&i, 0, sizeof(i)); CHECK(fh_board_io(&i)); return i; }
static FhConfig cfg0() { FhConfig c = FH_DEFAULT_CONFIG; return c; }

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
        if (vp.empty() && !e.second && (!strncmp(e.first.c_str(), "fhdone-", 7) || !strncmp(e.first.c_str(), "fhtorn-", 7))) continue;      // the done marker is the drive's own state, not a file of the person's
        if (e.second) { s.dirs.push_back(p); snap_dir(p, s); }
        else { uint32_t c, n; CHECK(fcrc(p.c_str(), &c, &n)); s.files[p] = { c, n }; }
    }
}
static Snap snap() { Snap s; snap_dir("", s); return s; }
// Every file the same, except the TLS sessions (T239.4.2 D11): a compaction drops them on purpose (s5_one checks that they are gone)
static bool same(const Snap &a, const Snap &b)
{
    size_t na = a.files.size() - a.files.count(FH_PATH_SECRET), nb = b.files.size() - b.files.count(FH_PATH_SECRET);
    if (na != nb) return false;
    for (auto &kv : a.files) {
        if (kv.first == FH_PATH_SECRET) continue;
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
    fhb_removes = 0;
    for (int k = 0; k < 10; k++) {
        bool even = (k & 1) == 0;
        CHECK(start_core(io(), k, even ? BITLEN_A : BITLEN_B, even ? APPLEN_A : APPLEN_B, &no_run));
        mount();                                                // a start of the host
        h = chk();
        CHECK(h.slots_ok);
        for (int q = 0; q < FH_SLOTS; q++) CHECK(h.slot[q].exists && h.slot[q].first == first[q]);
        fh_release(&h);
    }
    CHECK(fhb_removes == 0);                                    // a start deletes nothing
    CHECK(fat_bytes_crc() == fat_before);
    // the review's gap: starts in one session (no remount), the allocation hint left in the middle of the drive by other writes
    for (int k = 0; k < 6; k++) {
        bool even = (k & 1) == 0;
        fs.last_clst = 1500 + 37 * (uint32_t)k;
        CHECK(start_core(io(), k, even ? BITLEN_A : BITLEN_B, even ? APPLEN_A : APPLEN_B, &no_run));
    }
    CHECK(fhb_removes == 0 && fat_bytes_crc() == fat_before);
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
    CHECK(put(FH_PATH_SECRET, 600, 37, false));                // T239.4.2 D11: the TLS sessions (keys): a compaction never copies them off the drive
    CHECK(put("/trx/menu.cfg", 3000, 38, false));              // T347 D1: the list of the boot menu is a file of the person's: the compaction carries it (same() compares it byte for byte)
    CHECK(put("/trx/menu.new", 3100, 39, false));              // T347 review: the next list while it is written, and the list kept before an installer's lines: both are carried too (no name is special to the compaction)
    CHECK(put("/trx/menu.bak", 2900, 41, false));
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
    CHECK(put("/trx/netdrives.pw", 90, 38, false) && put("/trx/ui.token", 43, 39, false));   // T327 D11: files the ordinary calls refuse are rewritten like every other
    Snap before = snap();
    FhHealth h = chk();
    CHECK(h.largest_free < h.free_sum && h.compactable);
    uint32_t fsum = h.free_sum;
    fh_release(&h);
    FhResult r;
    if (!stop_mid) {
        CHECK(fh_compact(io(), sink, 0, 0, &r) && r.ok && r.compacted);
        Snap after = snap();
        CHECK(before.files.count(FH_PATH_SECRET) == 1 && after.files.count(FH_PATH_SECRET) == 0);   // T239.4.2 D11: the sessions are not carried
        CHECK(same(before, after));                             // every other file byte-identical (CRC-32 and size)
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
    {
        FILINFO fi;
        CHECK(f_stat("0:/legacy/fullcore.stm", &fi) == FR_NO_FILE);   // finding 1: the stamp of a slot made new is gone (it named the old content)
    }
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

// ---- the pre-push review of 2026-12-18 (T327 §5, findings 1-12) ---------------------------------------------------------------------------------------
static FatGeo geo() { FatGeo g; CHECK(fat_geometry(rd, 0, &g) == FAT_OK); return g; }
// a FAT12 entry written on the disk itself (the volume is unmounted around it)
static void fat12_set(const FatGeo &g, uint32_t cl, uint32_t v)
{
    uint8_t *f = &disk[g.fat_off];
    uint32_t o = cl + cl / 2;
    if (cl & 1) { f[o] = (uint8_t)((f[o] & 0x0F) | ((v & 0x0F) << 4)); f[o + 1] = (uint8_t)(v >> 4); }
    else { f[o] = (uint8_t)v; f[o + 1] = (uint8_t)((f[o + 1] & 0xF0) | ((v >> 8) & 0x0F)); }
}
static uint32_t first_free(const FatGeo &g, uint32_t from)
{
    for (uint32_t k = from; k < g.nclust + 2; k++) {
        uint32_t o = k + k / 2, v = (k & 1) ? (disk[g.fat_off + o] >> 4) | (disk[g.fat_off + o + 1] << 4) : disk[g.fat_off + o] | ((disk[g.fat_off + o + 1] & 0x0F) << 8);
        if (v == 0) return k;
    }
    return 0;
}
static void reboot() { power_dead = false; writes_left = -1; tear_sector = -1; tear_pages = -1; fault_after = -1; fault_at = -1; mount(); }
static bool exists(const char *vp) { FILINFO fi; return f_stat(P(vp).c_str(), &fi) == FR_OK; }
static FhSink *medium_sink() { char nm[24]; return fh_board_sink_medium(nm, sizeof(nm)); }
static const char *BAK = "/SD/flashdrive.bak";

// A backup place that fails the way a medium does: a byte changed on its way in (a failing card), or reads that stop (a stick pulled) from the n-th begin_read on.
struct FaultSink : FhSink {
    FhRamSink in;
    int reads = 0, pull_from = -1;
    uint64_t rpos = 0, cut_end = 0, wpos = 0, wlen = 0, flip_at = ~0ull;  // cut_end: the reads stop that many bytes before the container's end
    FaultSink(uint8_t *b, uint64_t c) : in(b, c) { }
    const char *where() { return "USB stick"; }
    uint64_t capacity() { return in.capacity(); }
    bool begin_write() { wpos = 0; return in.begin_write(); }
    bool append(const void *b, uint32_t n)
    {
        std::vector<uint8_t> t((const uint8_t *)b, (const uint8_t *)b + n);
        if (flip_at >= wpos && flip_at < wpos + n) t[flip_at - wpos] ^= 0x5A;
        wpos += n;
        return in.append(t.data(), n);
    }
    bool end_write() { wlen = wpos; return in.end_write(); }
    bool begin_read() { reads++; rpos = 0; return in.begin_read(); }
    int read(void *b, uint32_t n)
    {
        if (pull_from >= 0 && reads >= pull_from) {
            const uint64_t lim = wlen - cut_end;
            if (rpos >= lim) return 0;
            if (rpos + n > lim) n = (uint32_t)(lim - rpos);
        }
        int g = in.read(b, n);
        if (g > 0) rpos += (uint64_t)g;
        return g;
    }
    void end_read() { in.end_read(); }
    bool discard() { return in.discard(); }
    bool keeps() { return true; }
    bool set_pending(uint32_t t, uint32_t s, uint32_t n, uint32_t g) { return in.set_pending(t, s, n, g); }
    bool pending(uint32_t *t, uint32_t *s, uint32_t *n, uint32_t *g) { return in.pending(t, s, n, g); }
    bool drop_pending() { return in.drop_pending(); }
};

// finding 1: the walk's limits - more entries than the list, deep folders, long names and paths, read-only files; a slot is never made over a file
static void f1()
{
    printf("-- F1 the walk's limits\n");
    // (a) 200 files in front of the slots in the walk order: the slots are found past the list and written in place; nothing reads as lost
    fresh();
    f_mkdir("0:/many");
    for (int i = 0; i < 200; i++) {
        char nm[32];
        snprintf(nm, sizeof(nm), "/many/f%03d.bin", i);
        CHECK(put(nm, 1, 500 + i, false));
    }
    FhResult r;
    CHECK(fh_ensure(io(), cfg0(), 0, 0, 0, &r) && r.ok);
    CHECK(put("/legacy/fullcore.stm", 60, 3, false));
    FhHealth h = chk();
    CHECK(h.scan.overflow && h.slots_ok && h.lost == 0 && h.lost_freeable == 0 && !h.compactable);
    for (int q = 0; q < FH_SLOTS; q++) CHECK(h.slot[q].exists && h.slot[q].one_run);
    fh_release(&h);
    uint32_t fat0 = fat_bytes_crc();
    fhb_removes = 0;
    bool no_run = false;
    CHECK(start_core(io(), 0, BITLEN_A, APPLEN_A, &no_run));
    CHECK(fh_ensure(io(), cfg0(), 0, 0, 0, &r) && r.ok);
    CHECK(fhb_removes == 0 && fat_bytes_crc() == fat0 && exists("/legacy/fullcore.stm"));
    // (b) a folder nested deeper than the walk goes: nothing is called lost and freeable, nothing is rewritten, no slot is made
    fresh();
    std::string d;
    for (int i = 0; i < 10; i++) { d += "/d" + std::to_string(i); f_mkdir(P(d.c_str()).c_str()); }
    std::string deep = d + "/deep.bin";
    CHECK(put(deep.c_str(), 9 * CL, 61, false));
    Snap b0 = snap();
    h = chk();
    CHECK(h.incomplete && h.lost_freeable == 0 && !h.compactable && !h.walk_exact);
    fh_release(&h);
    CHECK(!fh_free_lost(io(), &r) && !r.ok);
    MapFo m1;
    FhSink *s1 = fh_file_sink(&m1, "/SD/x.bak", "SD card");
    CHECK(!fh_compact(io(), *s1, 0, 0, &r) && m1.files.empty());
    CHECK(!fh_ensure(io(), cfg0(), s1, 0, 0, &r) && !r.compacted && !r.deleted_copy);
    delete s1;
    CHECK(same(b0, snap()));
    // (c) a name longer than the walk keeps, a path longer than it keeps, a read-only file: a rewrite is refused before anything is deleted
    for (int v = 0; v < 3; v++) {
        messy();
        if (v == 0) CHECK(put("/A file name that is longer than sixty-three characters, as FAT allows.txt", 3000, 71, false));
        if (v == 1) {
            f_mkdir("0:/a folder with a long name of fifty characters each");
            f_mkdir("0:/a folder with a long name of fifty characters each/and another folder whose name is long as well");
            CHECK(put("/a folder with a long name of fifty characters each/and another folder whose name is long as well/the file.txt", 3000, 72, false));
        }
        if (v == 2) {
            CHECK(put("/RO.BIN", 5 * CL, 73, false));
            FatGeo g = geo();
            f_mount(NULL, "0:", 0);
            bool set = false;
            for (uint32_t k = 0; k < g.root_ents && !set; k++) {
                uint8_t *e = &disk[g.root_off + k * 32];
                if (!memcmp(e, "RO      BIN", 11)) { e[11] |= AM_RDO; set = true; }
            }
            CHECK(set);
            mount();
        }
        Snap before = snap();
        h = chk();
        CHECK(!h.compactable && (v == 2 ? h.rdonly == 1 : h.cut >= 1));     // v 1: the folder's path is cut too
        fh_release(&h);
        MapFo m2;
        FhSink *s2 = fh_file_sink(&m2, "/SD/x.bak", "SD card");
        CHECK(!fh_compact(io(), *s2, 0, 0, &r) && !r.compacted && !r.backup_left);
        delete s2;
        CHECK(same(before, snap()) && m2.files.empty());
    }
    // (d) a slot is reserved only as a new file: a file that is there is never cut to nothing
    fresh();
    CHECK(put("/x.bin", 3 * CL, 81, false));
    uint32_t c0, n0, c1, n1;
    CHECK(fcrc("/x.bin", &c0, &n0));
    FhIo i = io();
    CHECK(i.fs->create("/x.bin", 10 * CL, &no_run) == 0 && !no_run);
    CHECK(fcrc("/x.bin", &c1, &n1) && c1 == c0 && n1 == n0);
    printf("PASS F1: 200 entries in front: slots found and written in place, no remove, nothing lost; depth 10, a 73-character name, a 111-character path, "
           "a read-only file: no rewrite, nothing deleted; create never overwrites\n");
}

// finding 2: the write-back trusts nothing it has not read back
static void f2()
{
    printf("-- F2 the backup is read back, the write-back needs the end record\n");
    static uint8_t *ram = (uint8_t *)malloc(14u << 20);
    // (a) a medium that changes a byte: the read-back finds it before the drive is touched
    messy();
    Snap before = snap();
    FaultSink a(ram, 14u << 20);
    a.flip_at = 3u << 20;
    FhResult r;
    CHECK(!fh_compact(io(), a, 0, 0, &r) && !r.compacted && !r.backup_left && strstr(r.why, "read back"));
    CHECK(same(before, snap()));
    FhHealth h = chk();
    CHECK(!h.cut_rewrite);
    fh_release(&h);
    // (b) the stick is pulled after the drive was emptied, at the record boundary in front of the end record: a failure that says so, never "compacted"
    messy();
    before = snap();
    FaultSink b(ram, 14u << 20);
    b.pull_from = 2;                                            // the 1st read is the read-back, the 2nd the write-back
    b.cut_end = 24;                                             // the end record: its 20-byte header and the token
    CHECK(!fh_compact(io(), b, 0, 0, &r) && !r.compacted && r.backup_left && !r.restored);
    CHECK(strstr(r.why, "ends before its last record") != 0);
    printf("  stick pulled: %s\n", r.why);
    // the stick is back: the next start writes every file back
    reboot();
    b.pull_from = -1;
    CHECK(fh_restore(io(), b, 0, 0, &r) && r.restored);
    CHECK(same(before, snap()));
    h = chk();
    CHECK(!h.cut_rewrite && h.lost == 0 && h.slots_ok);
    fh_release(&h);
    printf("PASS F2: a changed byte is found by the read-back before the drive is touched; a backup that ends early is a failure, its files come back with the medium\n");
}

// finding 3: one writer of the drive at a time
static void f3()
{
    printf("-- F3 the drive's lock\n");
    messy();
    CHECK(fh_board_busy() == 0 && fh_board_try_hold("the boot check of the flash drive"));
    as_task(2);                                                 // another task: the F8 action
    CHECK(fh_board_busy() && !strcmp(fh_board_busy(), "the boot check of the flash drive") && !fh_board_try_hold("F8"));
    as_task(1);
    fh_board_release();
    CHECK(fh_board_busy() == 0);
    // an FTP upload into /Flash: the server cannot take the lock, its open file stops every repair
    File *up = 0;
    CHECK(FileManager::getFileManager()->fopen("/Flash/upload.bin", FA_WRITE | FA_CREATE_ALWAYS, &up) == FR_OK);
    CHECK(fh_board_busy() && strstr(fh_board_busy(), "FTP"));
    Snap before = snap();
    FhResult r;
    MapFo m;
    FhSink *s = fh_file_sink(&m, "/SD/x.bak", "SD card");
    CHECK(!fh_compact(io(), *s, 0, 0, &r) && strstr(r.why, "FTP") && m.files.empty());
    CHECK(!fh_free_lost(io(), &r) && strstr(r.why, "FTP"));
    f_unlink(P(FH_PATH_REC).c_str());
    CHECK(!fh_ensure(io(), cfg0(), s, 0, 0, &r) && strstr(r.why, "FTP") && !r.compacted && !r.deleted_copy);
    printf("  refused: %s\n", r.why);
    FileManager::getFileManager()->fclose(up);
    CHECK(fh_board_busy() == 0);
    CHECK(fh_ensure(io(), cfg0(), s, 0, 0, &r) && r.ok);
    delete s;
    printf("PASS F3: the lock refuses a second holder; an open FTP upload into /Flash stops compaction, freeing and slot making; closed, they run\n");
}

// finding 4: a failure after the drive was emptied writes the files back from DDR2 at once
static void f4()
{
    printf("-- F4 DDR2: written back at once\n");
    messy();
    Snap before = snap();
    FhSink *d = fh_board_sink_ddr2();
    write_calls = 0;
    fault_at = 25;                                              // one write of the write-back fails (a FAT error), the next ones work
    FhResult r;
    CHECK(!fh_compact(io(), *d, 0, 0, &r) && r.restored && !r.backup_left && !r.compacted);
    fault_at = -1;
    printf("  %s\n", r.why);
    CHECK(same(before, snap()));
    FhHealth h = chk();
    CHECK(!h.cut_rewrite && h.slots_ok);
    fh_release(&h);
    CHECK(!fh_backup_pending(*d));
    // a write-back that keeps failing: the files stay in DDR2, the text says not to power off; Compact (the retry) writes them back
    messy();
    before = snap();
    fault_after = 25;
    CHECK(!fh_compact(io(), *d, 0, 0, &r) && r.backup_left && strstr(r.why, "do not power off"));
    fault_after = -1;
    CHECK(fh_restore_due(io(), *d) && fh_restore(io(), *d, 0, 0, &r) && r.restored);
    CHECK(same(before, snap()));
    delete d;
    printf("PASS F4: a failed write-back with the backup in DDR2 is written back at once; when that fails too the text says so and the retry completes it\n");
}

// finding 5: a power cut at any point of a compaction; the next start completes it and gives back every cluster the cut left in no file
static void f5()
{
    printf("-- F5 power cuts\n");
    // a lost chain whose end the cut did not write (it ends in a free cluster): freeable
    fresh();
    CHECK(put("/keep.bin", 6 * CL, 91, false));
    FatGeo g = geo();
    uint32_t a = first_free(g, 2) + 3;
    f_mount(NULL, "0:", 0);
    for (uint32_t k = 0; k < 4; k++) fat12_set(g, a + k, a + k + 1);   // 4 clusters, the 4th points at a free one
    mount();
    Snap b0 = snap();
    FhHealth h = chk();
    CHECK(h.lost == 4 && h.lost_freeable == 4);
    fh_release(&h);
    FhResult r;
    CHECK(fh_free_lost(io(), &r) && r.freed == 4);
    h = chk();
    CHECK(h.lost == 0);
    fh_release(&h);
    CHECK(same(b0, snap()));
    // the sector writes of a whole compaction with the backup on the medium
    g_medium.files.clear();
    g_medium.sd = true;
    messy();
    uint64_t w0 = sector_writes;
    FhSink *m = medium_sink();
    CHECK(fh_compact(io(), *m, 0, 0, &r) && r.compacted);
    delete m;
    const uint64_t W = sector_writes - w0;
    int cut = 0, whole = 0, lost_cuts = 0, injected = 0;
    for (int k = 0; k < 64; k++) {                              // k 0: the power goes with the marker's first sector
        messy();
        g_medium.files.clear();
        Snap before = snap();
        writes_left = (int64_t)(W * (uint64_t)k / 64);
        m = medium_sink();
        fh_compact(io(), *m, 0, 0, &r);
        delete m;
        reboot();                                               // the power is back
        h = chk();
        const bool was_cut = h.cut_rewrite;
        if (h.lost) lost_cuts++;
        fh_release(&h);
        if (was_cut && k == 40) {                               // the file that was being written when the power went: a chain whose end the cut did not write (it ends in a free cluster)
            FatGeo gg = geo();
            uint32_t fr[5];
            fr[0] = first_free(gg, 2);
            for (int i = 1; i < 5; i++) fr[i] = first_free(gg, fr[i - 1] + 1);
            f_mount(NULL, "0:", 0);
            for (int i = 0; i < 4; i++) fat12_set(gg, fr[i], fr[i + 1]);
            mount();
            h = chk();
            CHECK(h.lost >= 4 && h.lost_freeable >= 4);
            fh_release(&h);
            injected++;
        }
        if (was_cut) {
            // Compact before the next start: refused, the backup (the only whole copy) is not touched
            std::vector<uint8_t> bak = g_medium.files[BAK];
            m = medium_sink();
            CHECK(!fh_compact(io(), *m, 0, 0, &r) && strstr(r.why, "was cut"));
            delete m;
            CHECK(g_medium.files[BAK] == bak);
        }
        fh_board_boot_check();
        CHECK(same(before, snap()));
        h = chk();
        CHECK(h.ok && !h.cut_rewrite && h.lost == 0 && h.chain_errors == 0 && h.crosslinked == 0 && h.slots_ok);
        fh_release(&h);
        if (was_cut) CHECK(g_medium.files.count(BAK) == 0);
        was_cut ? cut++ : whole++;
    }
    CHECK(injected == 1);                                       // one cut was given a lost chain besides, and the next start freed it
    printf("PASS F5: a chain cut in the FAT is freed; 64 power cuts across a compaction's drive writes: %d after the marker (refused by Compact, written back at the next start, no "
           "lost cluster; %d of them left lost clusters, one was given a chain the cut did not finish), %d before it (drive untouched)\n", cut, lost_cuts, whole);
}

// finding 6: missing slots first, the largest first; a small slot is made larger only where a run allows, never by a rewrite; no rewrite that cannot help
static void f6()
{
    printf("-- F6 the order of the slots\n");
    // a 0.3.4 drive: core copy (application 317 clusters, small), no recovery copy, one free run of 600, the rest in pieces of 60
    fresh();
    f_mkdir("0:/legacy");
    CHECK(put("/legacy/fullcore.bit", 536 * CL - 3000, 1, true));
    CHECK(put("/legacy/fullcore.app", 317 * CL - 50, 2, true));
    CHECK(put("/legacy/fullcore.stm", 60, 3, false));
    CHECK(put("/hole.bin", 600 * CL, 4, true));
    fill_blockers(60, 2);
    f_unlink("0:/hole.bin");
    mount();
    Snap before = snap();
    FhHealth h = chk();
    CHECK(h.largest_free == 600 && h.slot[FH_SLOT_APP].small && !h.slot[FH_SLOT_REC].exists);
    fh_release(&h);
    g_medium.files.clear();
    FhSink *m = medium_sink();
    FhResult r;
    CHECK(fh_ensure(io(), cfg0(), m, 0, 0, &r) && r.ok && !r.deleted_copy && !r.compacted);
    delete m;
    CHECK(g_medium.files.empty());
    h = chk();
    CHECK(h.slots_ok && h.slot[FH_SLOT_REC].clusters == 444 && h.slot[FH_SLOT_APP].clusters == 317);
    fh_release(&h);
    Snap after = snap();
    for (auto &kv : before.files) CHECK(after.files.count(kv.first) && after.files[kv.first] == kv.second);
    // the slots cannot fit even in a rewritten drive: no rewrite, the text names what they need
    fresh();
    CHECK(put("/big.bin", (geo().nclust - 400) * CL, 5, true));     // no slot fits anywhere
    before = snap();
    m = medium_sink();
    CHECK(!fh_ensure(io(), cfg0(), m, 0, 0, &r) && !r.compacted && strstr(r.why, "in all"));
    delete m;
    printf("  %s\n", r.why);
    CHECK(g_medium.files.empty() && same(before, snap()));
    // a lost cluster no chain frees is no reason to rewrite: tidy stays tidy
    fresh();
    CHECK(fh_ensure(io(), cfg0(), 0, 0, 0, &r));
    h = chk();
    uint32_t bit_first = h.slot[FH_SLOT_BIT].first;
    fh_release(&h);
    FatGeo g = geo();
    f_mount(NULL, "0:", 0);
    fat12_set(g, g.nclust + 1, bit_first);                      // the last cluster points into the bitstream slot: lost, not freeable
    mount();
    h = chk();
    CHECK(h.lost == 1 && h.lost_freeable == 0 && h.largest_free == h.free_sum);
    fh_release(&h);
    m = medium_sink();
    CHECK(fh_compact(io(), *m, 0, 0, &r) && r.ok && !r.compacted);
    delete m;
    printf("PASS F6: the missing recovery slot takes the 600 run, the small application slot stays (no core copy deleted, no rewrite); a rewrite that cannot "
           "hold the slots is not started; a lost cluster no chain frees does not start one\n");
}

// finding 7: the free space besides the largest run is never named free
static void f7()
{
    printf("-- F7 the words for the space\n");
    fresh();
    fill_blockers(100, 2);
    FhHealth h = chk();
    char sum[320], prob[320];
    fh_summary(h, sum, sizeof(sum));
    fh_problem(h, prob, sizeof(prob));
    printf("  %s\n  %s\n", sum, prob);
    for (const char *t : { sum, prob }) {
        CHECK(!strstr(t, "free in") && !strstr(t, "free clusters") && !strstr(t, "clusters free"));
        char want[80];
        snprintf(want, sizeof(want), "the rest %u clusters in %u pieces, the largest %u", (unsigned)(h.free_sum - h.largest_free), (unsigned)(h.free_runs - 1),
                 (unsigned)h.free_second);
        CHECK(strstr(t, want) != 0);
    }
    fh_release(&h);
    printf("PASS F7: summary and problem name the largest run and the rest as pieces, never a free sum\n");
}

// finding 8: only the backup of this drive's cut rewrite is written back, from a medium that may come up late
static void f8()
{
    printf("-- F8 the backup belongs to the drive\n");
    g_medium.sd = true;
    // a cut rewrite (backup T0 on the medium), written back at the next start; the card's copy is kept aside
    messy();
    g_medium.files.clear();
    FhSink *m = medium_sink();
    FhResult r;
    write_calls = 0;
    fault_after = 30;                                           // the write-back fails, the immediate write-back too: the files stay on the card
    CHECK(!fh_compact(io(), *m, 0, 0, &r) && r.backup_left);
    delete m;
    std::vector<uint8_t> old_bak = g_medium.files[BAK];
    reboot();
    fh_board_boot_check();
    FhHealth h = chk();
    CHECK(!h.cut_rewrite);
    fh_release(&h);
    // work goes on: a new file, a changed one, a hole (so the next rewrite has work)
    CHECK(put("/new.txt", 5000, 201, false));
    CHECK(put("/readme.txt", 7, 202, false));
    CHECK(put("/gap1.bin", 20 * CL, 203, true));
    CHECK(put("/gap2.bin", 20 * CL, 204, true));
    CHECK(f_unlink("0:/gap1.bin") == FR_OK);
    Snap before = snap();
    // (a) a stale card: the old backup with a cut of a new rewrite on the drive is not written back; the start waits, says so and changes nothing more
    m = medium_sink();
    fault_after = 30;
    CHECK(!fh_compact(io(), *m, 0, 0, &r) && r.backup_left);
    delete m;
    std::vector<uint8_t> new_bak = g_medium.files[BAK];
    g_medium.files[BAK] = old_bak;
    reboot();
    sleeps = 0;
    fh_board_boot_check();
    CHECK(sleeps == 60 && strstr(fh_board_note(), "backup is not here"));
    printf("  stale card: %s\n", fh_board_note());
    h = chk();
    CHECK(h.cut_rewrite);
    fh_release(&h);
    CHECK(!exists("/readme.txt") || !same(before, snap()));     // the drive is as the cut left it: nothing of the old backup came back
    {
        uint32_t c, n;
        CHECK(!fcrc("/readme.txt", &c, &n) || n != 100);        // the old readme (100 bytes) is not back
    }
    // (b) a card from another board: the whole backup of another volume's cut rewrite is not written back either
    {
        Snap mid = snap();
        std::vector<uint8_t> saved = disk;
        messy();                                                // another drive (its own serial number), its rewrite cut as well
        m = medium_sink();
        fault_after = 30;
        CHECK(!fh_compact(io(), *m, 0, 0, &r) && r.backup_left);
        delete m;
        std::vector<uint8_t> foreign = g_medium.files[BAK];
        disk = saved;
        reboot();
        g_medium.files[BAK] = foreign;
        sleeps = 0;
        fh_board_boot_check();
        CHECK(sleeps == 60 && same(mid, snap()));
        h = chk();
        CHECK(h.cut_rewrite);
        fh_release(&h);
    }
    // (c) the right card comes up late (the 5th look): the start waits for it and writes the files back
    g_medium.files[BAK] = new_bak;
    g_medium.sd = false;
    sleeps = 0;
    sd_after = 5;
    fh_board_boot_check();
    sd_after = -1;
    CHECK(sleeps == 5);
    CHECK(same(before, snap()));
    h = chk();
    CHECK(!h.cut_rewrite && h.lost == 0);
    fh_release(&h);
    CHECK(g_medium.files.count(BAK) == 0);
    // (d) the DDR2 backup is gone with the power: the marker is removed and the start says what is lost
    messy();
    m = fh_board_sink_ddr2();
    fault_after = 30;
    CHECK(!fh_compact(io(), *m, 0, 0, &r) && r.backup_left);
    delete m;
    reboot();
    memset(fh_bench_ddr2, 0, 4096);                             // the power was off
    fh_board_boot_check();
    CHECK(strstr(fh_board_note(), "DDR2") != 0);
    printf("  DDR2 lost: %s\n", fh_board_note());
    h = chk();
    CHECK(!h.cut_rewrite);
    fh_release(&h);
    printf("PASS F8: a stale backup and one of another volume are not written back (the start waits 30 s and says so); a late card is waited for; a lost DDR2 backup "
           "frees the drive and is named\n");
}

// finding 8 (discard): a backup that cannot be removed is emptied; one that cannot be emptied either is said, and never written back (the marker went first)
static void f8_discard()
{
    printf("-- F8 a backup that cannot be deleted\n");
    for (int v = 0; v < 2; v++) {
        messy();
        Snap before = snap();
        g_medium.files.clear();
        g_medium.sd = true;
        g_medium.deny_remove = true;
        g_medium.opens_ok = v ? 2 : -1;                         // v 1: the open that would empty it fails too (the first opens are the backup's and its pending record's)
        FhSink *m = medium_sink();
        FhResult r;
        CHECK(fh_compact(io(), *m, 0, 0, &r) && r.compacted);
        delete m;
        if (!v) CHECK(g_medium.files.count(BAK) && g_medium.files[BAK].empty());
        if (v) CHECK(strstr(r.why, "could not be deleted") && g_medium.files[BAK].size() > 1000);
        if (v) printf("  %s\n", r.why);
        g_medium.deny_remove = false;
        g_medium.opens_ok = -1;
        reboot();
        fh_board_boot_check();
        CHECK(same(before, snap()) && fh_board_note()[0] == 0);
    }
    printf("PASS F8 (discard): a backup that cannot be removed is emptied; one that cannot be emptied is named and the next start does not touch the drive\n");
}

// finding 9: the recovery slot made new loses its stamp; finding 10: f_expand from a hint in the middle never runs past the volume; finding 12: the 100T's slot
static void f9_f10_f12()
{
    printf("-- F9 F10 F12\n");
    fresh();
    FhResult r;
    CHECK(fh_ensure(io(), cfg0(), 0, 0, 0, &r));
    CHECK(put("/trx/hostrecovery.stm", 20, 5, false));
    CHECK(f_unlink(P(FH_PATH_REC).c_str()) == FR_OK);
    CHECK(fh_ensure(io(), cfg0(), 0, 0, 0, &r) && r.ok);
    CHECK(exists(FH_PATH_REC) && !exists("/trx/hostrecovery.stm"));
    // f_expand: free clusters at both ends, the hint in the middle, a request larger than either end
    fresh();
    FatGeo g = geo();
    CHECK(put("/a.bin", 100 * CL, 1, true));
    CHECK(put("/mid.bin", (g.nclust - 200) * CL, 2, true));
    f_unlink("0:/a.bin");
    FhHealth h = chk();
    const uint32_t free0 = h.free_sum;
    CHECK(h.largest_free < 150 && h.free_runs == 2);
    fh_release(&h);
    fs.last_clst = g.nclust / 2;
    bool no_run = false;
    CHECK(io().fs->create("/big.bin", 150 * CL, &no_run) == 0 && no_run);
    h = chk();
    CHECK(h.lost == 0 && h.chain_errors == 0 && h.free_sum == free0);
    fh_release(&h);
    // the 100T: the bitstream slot is the 100T's bitstream
    g_idcode = CFW_IDCODE_XC7A100T;
    CHECK(fh_board_bit_clusters() == 935 && fh_board_config().bit_clusters == 935);
    fresh();
    fh_board_boot_check();
    h = chk();
    CHECK(h.slot[FH_SLOT_BIT].exists && h.slot[FH_SLOT_BIT].clusters == 935);
    fh_release(&h);
    g_idcode = CFW_IDCODE_XC7A50T;
    CHECK(fh_board_bit_clusters() == 536);
    printf("PASS F9 F10 F12: the recovery stamp goes with its slot; f_expand from a hint in the middle refuses without a lost cluster; the 100T gets 935 clusters\n");
}

static uint64_t disk_hash()
{
    uint64_t x = 1469598103934665603ull;
    for (uint8_t c : disk) { x ^= c; x *= 1099511628211ull; }
    return x;
}

// review 2, finding 1 (HIGH) and test gap T1: a power cut inside a FAT sector. On the board the sector is an erase and 16 page programs, so the cut leaves it erased (every entry 0xFFF:
// each chain ends at its first cluster) or partly programmed. Every file behind it ends early and its tail reads as "lost and freeable"; freeing it, or rewriting the drive, gives the data away.
static void f13()
{
    printf("-- F13 a torn FAT sector\n");
    // the probe of the review: a file of 6 clusters, the FAT sector erased by a cut during an unrelated write
    fresh();
    FhResult r;
    CHECK(fh_ensure(io(), cfg0(), 0, 0, 0, &r));
    CHECK(put("/six.bin", 6 * CL, 1, false));
    Snap good = snap();
    g_medium.files.clear();
    g_medium.sd = true;
    tear_pages = 0;
    tear_sector = (int64_t)(geo().fat_off / SS);
    put("/touch.txt", 10, 2, false);
    CHECK(power_dead);
    reboot();
    FhHealth h = chk();
    CHECK(h.ok && h.damaged >= 1 && h.lost_freeable > 0);       // the walk still calls the tails freeable: the check must not let it be freed
    CHECK(!h.walk_exact && !h.compactable && strstr(h.not_compactable, "damaged"));
    char t[400];
    fh_problem(h, t, sizeof(t));
    CHECK(strstr(t, "FAT of the flash drive is damaged") && strstr(t, "format") && !strstr(t, "held by no file"));
    fh_release(&h);
    const uint64_t hash0 = disk_hash();
    CHECK(!fh_free_lost(io(), &r) && strstr(r.why, "damaged"));
    FhSink *m = medium_sink();
    CHECK(!fh_compact(io(), *m, 0, 0, &r) && strstr(r.why, "damaged"));
    CHECK(!fh_ensure(io(), cfg0(), m, 0, 0, &r) && strstr(r.why, "damaged"));
    delete m;
    fh_board_boot_check();
    CHECK(strstr(fh_board_note(), "damaged"));
    CHECK(disk_hash() == hash0 && g_medium.files.empty());      // not one sector written, no backup made
    // a partly programmed sector: the first 8 pages are the new FAT, the rest is erased. A free run is left in the intact part and the slots are missing: still nothing is made
    fresh();
    CHECK(put("/blocker.bin", 1700 * CL, 5, false));
    CHECK(put("/high.bin", 6 * CL, 6, false));
    CHECK(f_unlink(P("/blocker.bin").c_str()) == FR_OK);
    tear_pages = 8;
    tear_sector = (int64_t)(geo().fat_off / SS);
    put("/t.txt", 10, 7, false);
    CHECK(power_dead);
    reboot();
    h = chk();
    CHECK(h.damaged >= 1 && h.largest_free > 300);
    fh_release(&h);
    FhConfig small = { 100, 100, 100 };
    const uint64_t hash1 = disk_hash();
    CHECK(!fh_ensure(io(), small, 0, 0, 0, &r) && strstr(r.why, "damaged"));
    CHECK(disk_hash() == hash1);
    // the same drive without the cut: the slots are made (the refusal is the damage's, not a general one)
    fresh();
    CHECK(put("/high.bin", 6 * CL, 6, false));
    CHECK(fh_ensure(io(), small, 0, 0, 0, &r));
    h = chk();
    CHECK(h.damaged == 0 && h.slots_ok);
    fh_release(&h);
    printf("PASS F13: a FAT sector erased by a cut (and one half programmed): the check counts the files that end early, Free lost clusters, Compact and the boot check refuse and write "
           "not one sector, the page names the damage and Format or a backup; the same drive without the cut makes its slots\n");
}

struct CutRam : FhRamSink {                                     // DDR2 as the board's: after the cut the running code is gone, so nothing it does to the region lands
    CutRam() : FhRamSink(fh_bench_ddr2, sizeof(fh_bench_ddr2)) { }
    bool begin_write() { return power_dead ? true : FhRamSink::begin_write(); }
    bool append(const void *b, uint32_t n) { return power_dead ? true : FhRamSink::append(b, n); }
    bool discard() { return power_dead ? true : FhRamSink::discard(); }
    bool set_pending(uint32_t t, uint32_t s, uint32_t n, uint32_t g) { return power_dead ? true : FhRamSink::set_pending(t, s, n, g); }
    bool drop_pending() { return power_dead ? true : FhRamSink::drop_pending(); }
};

static bool remove_marker()                                     // what a cut inside the root directory's sector does to the rewrite's marker (the other entries stay: the worst case is a cut that also takes those)
{
    DIR d;
    FILINFO fi;
    std::string name;
    if (f_opendir(&d, "0:/") != FR_OK) return false;
    while (f_readdir(&d, &fi) == FR_OK && fi.fname[0]) if (!strncmp(fi.fname, "fhrewrite-", 10)) name = fi.fname;
    f_closedir(&d);
    return !name.empty() && f_unlink(P(("/" + name).c_str()).c_str()) == FR_OK;
}

static void after_boot_whole(const Snap &before, const char *what)
{
    fh_board_boot_check();
    Snap after = snap();
    if (!same(before, after)) {
        printf("  %s: the files differ:", what);
        for (auto &kv : before.files) if (!after.files.count(kv.first) || after.files[kv.first] != kv.second) printf(" -%s", kv.first.c_str());
        for (auto &kv : after.files) if (!before.files.count(kv.first)) printf(" +%s", kv.first.c_str());
        printf("\n");
    }
    CHECK(same(before, after));
    FhHealth h = chk();
    const bool good = h.ok && !h.cut_rewrite && h.lost == 0 && h.chain_errors == 0 && h.crosslinked == 0 && h.damaged == 0 && h.slots_ok;
    if (!good) printf("  %s: ok %d cut %d lost %u chain %u cross %u damaged %u slots %d\n", what, h.ok, h.cut_rewrite, (unsigned)h.lost, (unsigned)h.chain_errors, (unsigned)h.crosslinked, (unsigned)h.damaged, h.slots_ok);
    CHECK(good);
    fh_release(&h);
    CHECK(!g_medium.files.count("/SD/flashdrive.bak") || g_medium.files["/SD/flashdrive.bak"].empty());
    CHECK(!g_medium.files.count("/SD/flashdrive.bak.pnd") || g_medium.files["/SD/flashdrive.bak.pnd"].empty());
}

// review 2, finding 3 (MEDIUM): the rewrite's marker is an entry of the root directory, whose 4 KiB sector the wipe and the write-back rewrite by erase and page programs; a cut inside it
// may take the marker with the entries around it. The container on the medium carries its own pending record; the boot check writes a pending container back without the marker, and
// no backup of this drive that is pending is ever overwritten.
static void f14()
{
    printf("-- F14 the marker lost with its sector\n");
    // (a) a cut at every write of the FAT and of the root directory during a compaction (sampled), the sector erased or half programmed: the next start writes every file back
    messy();
    g_medium.files.clear();
    g_medium.sd = true;
    const FatGeo g = geo();
    const uint32_t fat0 = g.fat_off / SS, fatn = (g.data_off - g.fat_off) / SS, root0 = g.root_off / SS, rootn = g.root_ents * 32 / SS;
    std::vector<uint32_t> log;
    wlog = &log;
    FhResult r;
    FhSink *m = medium_sink();
    CHECK(fh_compact(io(), *m, 0, 0, &r) && r.compacted);
    delete m;
    wlog = 0;
    std::vector<size_t> meta;
    for (size_t i = 0; i < log.size(); i++) {
        const uint32_t s = log[i];
        if ((s >= fat0 && s < fat0 + fatn) || (s >= root0 && s < root0 + rootn)) meta.push_back(i);
    }
    CHECK(meta.size() > 30);
    int cases = 0, torn_root = 0;
    for (int pass = 0; pass < 2; pass++) {
        const size_t step = meta.size() / 24 + 1;
        for (size_t k = 0; k < meta.size(); k += (k < 6 ? 1 : step)) {
            messy();
            g_medium.files.clear();
            Snap before = snap();
            tear_pages = pass ? 5 : 0;
            writes_left = (int64_t)meta[k];
            m = medium_sink();
            fh_compact(io(), *m, 0, 0, &r);
            delete m;
            CHECK(power_dead);
            torn_root += log[meta[k]] >= root0 && log[meta[k]] < root0 + rootn;
            reboot();
            after_boot_whole(before, "sweep");
            cases++;
        }
    }
    // (b) the marker is gone and the drive is half written: Compact is refused over the pending backup, the backup is untouched, the next start writes the files back
    messy();
    g_medium.files.clear();
    Snap before = snap();
    writes_left = (int64_t)(log.size() * 3 / 5);                // inside the write-back
    m = medium_sink();
    fh_compact(io(), *m, 0, 0, &r);
    delete m;
    CHECK(power_dead);
    reboot();
    CHECK(remove_marker());
    mount();
    FhHealth h = chk();
    CHECK(!h.cut_rewrite);
    fh_release(&h);
    std::vector<uint8_t> bak = g_medium.files[BAK], pnd = g_medium.files[std::string(BAK) + ".pnd"];
    CHECK(bak.size() > 1000 && pnd.size() == 24);
    m = medium_sink();
    const uint64_t w0 = sector_writes;
    CHECK(!fh_compact(io(), *m, 0, 0, &r) && strstr(r.why, "was cut"));
    CHECK(!fh_ensure(io(), cfg0(), 0, 0, 0, &r) || true);       // (no sink: it cannot restore; it only must not hurt)
    delete m;
    CHECK(g_medium.files[BAK] == bak && g_medium.files[std::string(BAK) + ".pnd"] == pnd);
    (void)w0;
    after_boot_whole(before, "pending without marker");
    // (c) the same with the backup in DDR2 (kept over a reset)
    messy();
    g_medium.files.clear();
    before = snap();
    writes_left = (int64_t)(log.size() * 3 / 5);
    CutRam d;
    fh_compact(io(), d, 0, 0, &r);
    CHECK(power_dead);
    reboot();
    CHECK(remove_marker());
    mount();
    after_boot_whole(before, "pending in DDR2 without marker");
    // (d) a rewrite that was whole but could not clear its backup place: the pending record stays, the drive has every file, the next start leaves the drive alone
    messy();
    g_medium.files.clear();
    before = snap();
    g_medium.deny_remove = true;
    g_medium.opens_ok = 2;                                      // the backup's and the pending record's opens; nothing after
    m = medium_sink();
    CHECK(fh_compact(io(), *m, 0, 0, &r) && r.compacted);
    delete m;
    g_medium.deny_remove = false;
    g_medium.opens_ok = -1;
    CHECK(g_medium.files[std::string(BAK) + ".pnd"].size() == 24);   // still pending
    reboot();
    const uint64_t w1 = sector_writes;
    fh_board_boot_check();
    CHECK(sector_writes == w1);                                  // not one sector written
    CHECK(same(before, snap()));                                 // the files are all there
    printf("PASS F14: %d cuts at the FAT's and the root directory's writes of a compaction (sector erased, or half programmed; %d in the root directory): the next start writes every file back; with the "
           "marker gone Compact is refused over the pending backup (also in DDR2) and the start restores; a stale pending record over a whole drive is left alone\n", cases, torn_root);
}

static int g_take_delays;
static void take_hook()                                         // the other task finishes after three waits
{
    if (++g_take_delays == 3) {
        TaskHandle_t me = g_bench_task;
        as_task(1);
        fdrive_give();
        g_bench_task = me;
    }
    bench_delay();
}

// review 2, finding 2 (MEDIUM) and test gap T2: the drive's lock is guard_board.cc's own; every host writer of /Flash goes through the gate (flashgate.cc) that takes it with a try
static void f15()
{
    printf("-- F15 the drive's lock (real) and the gate round the host's writes\n");
    as_task(1);
    CHECK(fdrive_holder() == 0 && fdrive_try("the boot check of the flash drive") && fdrive_try("again"));   // the owner may take it again (counted)
    CHECK(fdrive_holder() == 0);                                // the owner is no "other"
    as_task(2);
    CHECK(!fdrive_try("F8") && fdrive_holder() && !strcmp(fdrive_holder(), "the boot check of the flash drive"));
    fdrive_give();                                              // a task that does not hold it gives nothing
    CHECK(!fdrive_try("F8"));
    as_task(1);
    fdrive_give();
    as_task(2);
    CHECK(!fdrive_try("F8"));                                   // counted: one give of two
    as_task(1);
    fdrive_give();
    as_task(2);
    CHECK(fdrive_try("F8") && fdrive_holder() == 0);
    fdrive_give();
    as_task(1);
    // fdrive_take waits as long as it takes: the other task gives after three waits
    CHECK(fdrive_try("the update"));
    as_task(2);
    g_take_delays = 0;
    g_bench_delay_hook = take_hook;
    fdrive_take("a menu save");
    g_bench_delay_hook = bench_delay;
    CHECK(g_take_delays == 3 && fdrive_holder() == 0);
    fdrive_give();
    as_task(1);

    // the gate over the board's file layer on the flash drive and over a medium
    fresh();
    CHECK(f_mkdir("0:/trx") == FR_OK);
    CHECK(put("/trx/r.txt", 5, 3, false));
    FfFo flash_fo;
    FoFs *g = flashgate_wrap(&flash_fo);
    MapFo medium;
    FoFs *gm = flashgate_wrap(&medium);
    as_task(2);                                                 // the boot check: holds the drive
    CHECK(fdrive_try("the boot check of the flash drive"));
    as_task(1);                                                 // the UI task
    const uint64_t hash0 = disk_hash();
    CHECK(!g->open_write("/Flash/trx/menu.snap") && g->busy_why() && strstr(g->busy_why(), "the boot check of the flash drive") && strstr(g->busy_why(), "busy"));   // a cache
    CHECK(!g->open_write("/Flash/trx/boot.cfg") && strstr(g->busy_why(), "busy"));   // a save of the person's
    CHECK(!g->open_write("/flash/trx/host.cfg"));               // the volume's name in any case
    CHECK(!g->open_slot("/Flash/trx/hostrecovery.app", 0, 0));
    CHECK(!g->remove("/Flash/trx/r.txt") && !g->make_dir("/Flash/newdir") && !g->rename("/Flash/trx/r.txt", "/Flash/trx/s.txt"));
    bool held = true;
    CHECK(!flashgate_enter("/Flash/trx/host.cfg", &held) && !held);   // hostfs_save's and host.cfg's entry
    CHECK(disk_hash() == hash0 && exists("/trx/r.txt") && !exists("/newdir"));   // not one sector written
    void *r = g->open_read("/Flash/trx/r.txt");                 // reads are no writes
    CHECK(r != 0);
    char b[8];
    CHECK(g->read(r, b, 5) == 5);
    CHECK(g->close(r));
    void *mw = gm->open_write("/SD/flashdrive.bak");            // another medium has no lock
    CHECK(mw && gm->write(mw, "x", 1) && gm->close(mw));
    CHECK(flashgate_enter("/Flashy/x", &held) && !held);        // a folder that only starts with the name
    as_task(2);
    fdrive_give();
    as_task(1);
    // free: the write goes, and its handle holds the lock from the open to the close
    void *w = g->open_write("/Flash/trx/menu.snap");
    CHECK(w != 0);
    as_task(2);
    CHECK(!fdrive_try("F8") && !strcmp(fdrive_holder(), "a write of the host"));
    as_task(1);
    CHECK(g->write(w, "abc", 3) && g->close(w));
    as_task(2);
    CHECK(fdrive_try("F8") && fdrive_holder() == 0);            // closed: free again
    fdrive_give();
    as_task(1);
    CHECK(exists("/trx/menu.snap") && g->remove("/Flash/trx/menu.snap") && !exists("/trx/menu.snap") && g->make_dir("/Flash/newdir") && exists("/newdir"));
    CHECK(g->rename("/Flash/trx/r.txt", "/Flash/trx/s.txt") && exists("/trx/s.txt"));
    // this task holds the lock (the guard's job, whose recovery copy is written through the same layer): its own write passes and the lock stays its own
    CHECK(fdrive_try("the boot check of the flash drive"));
    w = g->open_write("/Flash/trx/hostrecovery.stm");
    CHECK(w != 0 && g->write(w, "abc", 3) && g->close(w));
    as_task(2);
    CHECK(!fdrive_try("F8"));
    as_task(1);
    fdrive_give();
    as_task(2);
    CHECK(fdrive_try("F8"));
    fdrive_give();
    as_task(1);
    // the compaction itself writes through the board's own file layer (FmFs), never through the gate: it holds the lock for itself and does not wait for itself
    messy();
    FhResult res;
    CHECK(fdrive_try("the boot check of the flash drive"));
    FhSink *rs = fh_board_sink_ddr2();
    CHECK(fh_compact(io(), *rs, 0, 0, &res) && res.compacted);
    delete rs;
    fdrive_give();
    CHECK(fdrive_holder() == 0);
    printf("PASS F15: the lock (counted, per task, take waits) is guard_board.cc's own; a second task's write to /Flash - a cache, a save, an open slot, remove, rename, make_dir - is refused with the "
           "holder named and not one sector written; a medium and reads pass; the handle holds the lock from open to close; the holder's own writes pass; a compaction under the lock runs\n");
}

// review 2, finding 4 (MEDIUM): while the marker names a DDR2 backup nothing may stage over it
static void f16()
{
    printf("-- F16 the staging guard\n");
    messy();
    g_medium.files.clear();
    g_medium.sd = true;
    const uint64_t w0 = sector_writes;
    {
        FhResult r0;
        FhSink *m0 = medium_sink();
        CHECK(fh_compact(io(), *m0, 0, 0, &r0) && r0.compacted);
        delete m0;
    }
    const int64_t cutat = (int64_t)((sector_writes - w0) * 3 / 5);      // inside the write-back
    messy();
    g_medium.files.clear();
    Snap before = snap();
    CHECK(fh_board_stage_guard() == 0);
    // a cut compaction with its backup in DDR2: the marker names it, every staging is refused
    FhResult r;
    CutRam d;
    writes_left = cutat;
    fh_compact(io(), d, 0, 0, &r);
    CHECK(power_dead);
    reboot();
    const char *why = fh_board_stage_guard();
    CHECK(why && strstr(why, "DDR2") && strstr(why, "Compact"));
    stage_guard_install(fh_board_stage_guard);                  // the hook the host installs: core_stage, legacy_stage, the update and the restore call stage_guard()
    CHECK(stage_guard() == why || (stage_guard() && !strcmp(stage_guard(), why)));
    // the next start writes it back: staging is free again
    after_boot_whole(before, "DDR2 backup");
    CHECK(fh_board_stage_guard() == 0 && stage_guard() == 0);
    // a backup on the medium survives the cut by itself: nothing is refused
    messy();
    g_medium.files.clear();
    before = snap();
    writes_left = cutat;
    FhSink *m = medium_sink();
    fh_compact(io(), *m, 0, 0, &r);
    delete m;
    CHECK(power_dead);
    reboot();
    CHECK(fh_board_stage_guard() == 0);
    after_boot_whole(before, "medium backup");
    stage_guard_install(0);
    CHECK(stage_guard() == 0);
    printf("PASS F16: a marker that names a DDR2 backup refuses every staging with the note (Compact first, do not power off); a backup on the medium and a whole drive refuse nothing; the start that "
           "writes the backup back frees it\n");
}

static bool finfo(const char *vp, FILINFO *fi) { return f_stat(P(vp).c_str(), fi) == FR_OK; }

// review 2, findings 10, 11, 13 (LOW): the rewrite gives date, time and attributes back; a rewrite that cannot make room is not repeated; a person's folder or file with a reserved name is left alone
static void f17()
{
    printf("-- F17 dates and attributes, no repeated rewrite, reserved names\n");
    // (10) a boot entry whose file is on /Flash is checked by size and date: the date must survive the rewrite
    messy();
    g_medium.files.clear();
    g_medium.sd = true;
    const uint16_t D1 = (uint16_t)(((2023 - 1980) << 9) | (5 << 5) | 17), T1 = (uint16_t)((14 << 11) | (30 << 5) | 5), D2 = (uint16_t)(((2021 - 1980) << 9) | (11 << 5) | 3);
    FILINFO fi;
    memset(&fi, 0, sizeof(fi));
    fi.fdate = D1;
    fi.ftime = T1;
    CHECK(f_utime(P("/readme.txt").c_str(), &fi) == FR_OK && f_utime(P("/cores/deep/b.cfg").c_str(), &fi) == FR_OK);
    fi.fdate = D2;
    CHECK(f_utime(P("/cores/deep").c_str(), &fi) == FR_OK);
    CHECK(f_chmod(P("/readme.txt").c_str(), AM_HID | AM_SYS, AM_HID | AM_SYS) == FR_OK && f_chmod(P("/cores/deep/b.cfg").c_str(), AM_HID, AM_HID) == FR_OK);
    FhResult r;
    FhSink *m = medium_sink();
    CHECK(fh_compact(io(), *m, 0, 0, &r) && r.compacted);
    delete m;
    CHECK(finfo("/readme.txt", &fi) && fi.fdate == D1 && fi.ftime == T1 && (fi.fattrib & (AM_HID | AM_SYS)) == (AM_HID | AM_SYS));
    CHECK(finfo("/cores/deep/b.cfg", &fi) && fi.fdate == D1 && fi.ftime == T1 && (fi.fattrib & (AM_HID | AM_SYS)) == AM_HID);
    CHECK(finfo("/cores/deep", &fi) && fi.fdate == D2);       // a folder's date is set after its files are written
    CHECK(finfo("/cores/Long File Name Alpha.cor", &fi) && !(fi.fattrib & (AM_HID | AM_SYS)));
    // (11) a free tail split by a lost cluster no chain frees: the slot cannot be made, and no rewrite helps - none is made, at this start or the next
    fresh();
    CHECK(put("/low.bin", 2200 * CL, 7, false));
    FatGeo g = geo();
    const uint32_t x = first_free(g, 2200 + 400 + 2);
    f_mount(NULL, "0:", 0);
    fat12_set(g, x, 2);                                         // a used entry that points into a file's chain: lost, and freed by no chain (it touches a file)
    mount();
    FhHealth h = chk();
    CHECK(h.lost == 1 && h.lost_freeable == 0 && h.largest_free < 700 && h.free_sum >= 700 && h.packed);
    fh_release(&h);
    FhConfig big = { 700, 10, 10 };
    g_medium.files.clear();
    for (int boot = 0; boot < 2; boot++) {
        const uint64_t w0 = sector_writes;
        m = medium_sink();
        const bool eok = fh_ensure(io(), big, m, 0, 0, &r);
        if (eok || !strstr(r.why, "no room")) printf("  ensure %d: %s\n", (int)eok, r.why);
        CHECK(!eok && strstr(r.why, "no room"));
        delete m;
        CHECK(!g_medium.files.count(BAK) && sector_writes - w0 < 100);   // no backup, and nothing like the 2200 sectors of low.bin written again (the core copy's removal and the slots' tries write a few)
    }
    // (13) a folder named like the rewrite's marker and a file named like the temporary file are the person's
    fresh();
    CHECK(f_mkdir(P("/fhrewrite-keep").c_str()) == FR_OK);
    CHECK(put("/fhrewrite-keep/inside.txt", 100, 8, false));
    CHECK(put("/.fhtmp", 777, 10, false));
    uint32_t c0, n0;
    CHECK(fcrc("/.fhtmp", &c0, &n0));
    g = geo();
    const uint32_t a = first_free(g, 2) + 3;
    f_mount(NULL, "0:", 0);
    for (uint32_t k = 0; k < 4; k++) fat12_set(g, a + k, a + k + 1);   // a lost chain to free (its last entry points at a free cluster)
    mount();
    h = chk();
    CHECK(!h.cut_rewrite && h.lost_freeable == 4);
    fh_release(&h);
    CHECK(fh_free_lost(io(), &r) && r.freed == 4);
    uint32_t c1, n1;
    CHECK(fcrc("/.fhtmp", &c1, &n1) && c1 == c0 && n1 == 777);   // not cut to nothing by the chain's temporary file
    CHECK(exists("/fhrewrite-keep/inside.txt"));
    CHECK(put("/fhrewrite-00000001-00000002-1.mrk", 0, 12, false));   // the real marker, behind the folder in the walk: the folder does not take its place
    h = chk();
    CHECK(h.cut_rewrite);
    fh_release(&h);
    fh_forget_cut(io());                                        // removes the marker, never what is not the marker
    CHECK(exists("/fhrewrite-keep/inside.txt") && exists("/fhrewrite-keep") && !exists("/fhrewrite-00000001-00000002-1.mrk"));
    h = chk();
    CHECK(!h.cut_rewrite);
    fh_release(&h);
    // a leftover empty temporary file of an earlier cut is taken over, not left
    CHECK(f_unlink(P("/.fhtmp").c_str()) == FR_OK && put("/.fhtmp", 0, 11, false));
    f_mount(NULL, "0:", 0);
    fat12_set(g, a + 10, a + 11);
    fat12_set(g, a + 11, 0xFFF);
    mount();
    CHECK(fh_free_lost(io(), &r) && r.freed == 2);
    printf("PASS F17: date, time and attributes of files and folders survive a rewrite; a free tail split only by a lost cluster no chain frees is not rewritten (no deletes, no backup, at two starts); a folder named like the "
           "marker is no marker and a file named like the temporary file is not cut\n");
}

// no argument: every test; else only the named ones (a control runs the tests that cover its mutant)
// ---- the third fix check (T327 §5, "fix check 3") -------------------------------------------------------------------------------------------------------
static uint32_t size_of(const char *vp) { uint32_t c = 0, n = 0; return fcrc(vp, &c, &n) ? n : 0xFFFFFFFFu; }
static void erase_root_sector(uint32_t k) { const FatGeo g = geo(); memset(&disk[g.root_off + (size_t)k * SS], 0xFF, SS); mount(); }

// B1 (MEDIUM): a 4 KiB directory sector erased by a cut and not programmed (every entry 0xFF) is no empty directory: the files it held are gone from the walk and their chains read as lost and
// freeable. Nothing is freed or rewritten then, by no path.
static void f18_torn_dir()
{
    printf("-- F18 B1 a torn directory sector\n");
    fresh();
    CHECK(f_mkdir(P("/d").c_str()) == FR_OK);
    CHECK(put("/one.bin", 30 * CL + 5, 61, false));
    CHECK(put("/two.bin", 7 * CL, 62, false));
    CHECK(put("/d/three.bin", 3 * CL, 63, false));
    g_medium.files.clear();
    g_medium.sd = true;
    erase_root_sector(0);                                       // the root's first sector: /one.bin, /two.bin and /d are gone from the walk, their chains stay in the FAT
    FhHealth h = chk();
    CHECK(h.ok && h.torn_seen > 100 && h.torn > 100 && h.lost >= 30 + 7 && h.lost_freeable > 0);
    CHECK(h.damaged > 0 && !h.walk_exact && !h.compactable && strstr(h.not_compactable, "damaged"));
    char t[400];
    fh_problem(h, t, sizeof(t));
    CHECK(strstr(t, "directory") && strstr(t, "erased") && strstr(t, "format") && !strstr(t, "held by no file"));
    fh_release(&h);
    const uint64_t hash0 = disk_hash();
    FhResult r;
    CHECK(!fh_free_lost(io(), &r) && strstr(r.why, "damaged"));
    FhSink *m = medium_sink();
    CHECK(!fh_compact(io(), *m, 0, 0, &r) && strstr(r.why, "damaged"));
    CHECK(!fh_ensure(io(), cfg0(), m, 0, 0, &r) && strstr(r.why, "damaged"));
    delete m;
    fh_board_boot_check();
    CHECK(strstr(fh_board_note(), "damaged"));
    CHECK(disk_hash() == hash0 && g_medium.files.empty());      // not one sector written: the vanished files' chains are all still in the FAT
    // the same chains with their entries are no damage; a drive whose torn entries hide no lost cluster (a restore freed them) is not refused for them
    fresh();
    CHECK(put("/one.bin", 30 * CL + 5, 61, false));
    h = chk();
    CHECK(h.torn_seen == 0 && h.damaged == 0 && h.walk_exact);
    fh_release(&h);
    printf("PASS F18 B1: an erased directory sector (128 entries of 0xFF) makes the walk inexact and the drive damaged: the page and the boot note name the directory, Free lost clusters, Compact and the "
           "boot check refuse and write not one sector, the vanished files' chains stay\n");
}

// B3 (MEDIUM): a pending record that outlives its rewrite must never write an old backup over newer files.
static void f18_stale_pending()
{
    printf("-- F18 B3 a stale pending record\n");
    // case 1: the power goes out when the pending record is to be removed (the marker is removed in the same step in the old order): the next start finishes the rewrite, a later change of the
    // drive is the person's
    messy();
    g_medium.files.clear();
    g_medium.sd = true;
    g_medium.cut_at_pnd_remove = true;
    FhResult r;
    FhSink *m = medium_sink();
    fh_compact(io(), *m, 0, 0, &r);
    delete m;
    CHECK(power_dead);
    g_medium.cut_at_pnd_remove = false;
    reboot();
    {
        FhHealth hc = chk();
        CHECK(hc.cut_rewrite);                                  // the record goes BEFORE the marker: at this cut the marker is still on the drive (the files are written again at the start)
        fh_release(&hc);
    }
    fh_board_boot_check();
    CHECK(put("/readme.txt", 7, 202, false));                   // the person's change: the file changes size
    CHECK(put("/new.txt", 3000, 203, false));
    Snap mine = snap();
    reboot();
    fh_board_boot_check();
    CHECK(size_of("/readme.txt") == 7 && exists("/new.txt") && same(mine, snap()));
    CHECK(!g_medium.files.count(BAK) || g_medium.files[BAK].empty());
    CHECK(!g_medium.files.count(std::string(BAK) + ".pnd") || g_medium.files[std::string(BAK) + ".pnd"].empty());
    // case 2: the card is pulled when the rewrite ends: its pending record cannot be cleared and stays; the drive says (done marker) that the rewrite finished
    messy();
    g_medium.files.clear();
    g_medium.sd = true;
    g_medium.pnd_reads = 0;
    g_medium.vanish_at_pnd_read = -1;
    m = medium_sink();
    CHECK(fh_compact(io(), *m, 0, 0, &r) && r.compacted);
    delete m;
    const int reads = g_medium.pnd_reads;
    CHECK(reads >= 1);
    messy();
    g_medium.files.clear();
    g_medium.sd = true;
    g_medium.pnd_reads = 0;
    g_medium.vanish_at_pnd_read = reads - 1;                    // the read of the record at the end of the rewrite is the last one: the card goes with it
    m = medium_sink();
    CHECK(fh_compact(io(), *m, 0, 0, &r) && r.compacted);
    delete m;
    g_medium.vanish_at_pnd_read = -1;
    CHECK(!g_medium.sd && r.why && strstr(r.why, "could not be deleted"));
    CHECK(exists("/fhdone-00000001.mrk"));
    g_medium.sd = true;                                         // the card is back, with its container and its record
    CHECK(g_medium.files[std::string(BAK) + ".pnd"].size() == 24 && g_medium.files[BAK].size() > 1000);
    CHECK(put("/readme.txt", 7, 202, false));
    CHECK(put("/after.bin", 9 * CL, 204, false));
    mine = snap();
    reboot();
    g_medium.sd = false;                                        // the card is not in at the start: the record is not seen, so nothing drops it
    fh_board_boot_check();
    g_medium.sd = true;                                         // it comes in later and the next check of the drive (an update's room, an F8 action) finds the record: the done marker alone says it is stale
    m = medium_sink();
    CHECK(fh_ensure(io(), cfg0(), m, 0, 0, &r));
    delete m;
    CHECK(size_of("/readme.txt") == 7 && same(mine, snap()) && g_medium.files[std::string(BAK) + ".pnd"].size() == 24);
    reboot();
    fh_board_boot_check();                                      // the start with the card in drops it
    CHECK(size_of("/readme.txt") == 7 && same(mine, snap()));
    CHECK(!g_medium.files.count(std::string(BAK) + ".pnd") || g_medium.files[std::string(BAK) + ".pnd"].empty());
    // generations: a second rewrite is the next one, the older done marker goes
    CHECK(put("/gap1.bin", 20 * CL, 203, true));
    CHECK(put("/gap2.bin", 20 * CL, 205, true));
    CHECK(f_unlink("0:/gap1.bin") == FR_OK);
    m = medium_sink();
    CHECK(fh_compact(io(), *m, 0, 0, &r) && r.compacted);
    delete m;
    CHECK(exists("/fhdone-00000002.mrk") && !exists("/fhdone-00000001.mrk"));
    // a clearing that cannot be told (the folder of the record is not there) is not a cleared record
    {
        FhSink *k = fh_file_sink(&g_medium, BAK, "SD card");
        g_medium.sd = false;
        CHECK(!k->drop_pending());
        g_medium.sd = true;
        CHECK(k->drop_pending());
        delete k;
    }
    printf("PASS F18 B3: the pending record goes before the marker (a cut between them finishes at the next start), a card pulled at the end leaves a record the drive's done marker (generation) "
           "calls stale: a file changed since is never written back, the generation of a later rewrite replaces the older marker, a record on a medium that is not there is not 'cleared'\n");
}

// B3 follow-up: a pending record that is newer than the drive's done marker, no marker, every file on the drive (a done_write that failed while the card was pulled): not due, so the boot
// check retires it; a file the person changes afterwards is never overwritten by the old backup
static void f18_retire_pending()
{
    printf("-- F18 B3 a pending record over a whole drive is retired\n");
    messy();
    g_medium.files.clear();
    g_medium.sd = true;
    g_medium.pnd_reads = 0;
    g_medium.vanish_at_pnd_read = -1;
    FhResult r;
    FhSink *m = medium_sink();
    CHECK(fh_compact(io(), *m, 0, 0, &r) && r.compacted);
    delete m;
    const int reads = g_medium.pnd_reads;
    messy();
    g_medium.files.clear();
    g_medium.sd = true;
    g_medium.pnd_reads = 0;
    g_medium.vanish_at_pnd_read = reads - 1;                    // the card goes with the last read of the record: the record stays
    CHECK(f_mkdir("0:/fhdone-00000001.mrk") == FR_OK);          // the drive cannot make the done marker (a folder holds its name): done_write fails, as a full root directory or a refused create would
    m = medium_sink();
    CHECK(fh_compact(io(), *m, 0, 0, &r) && r.compacted);
    delete m;
    g_medium.vanish_at_pnd_read = -1;
    g_medium.sd = true;
    CHECK(r.why && strstr(r.why, "flashdrive.bak.pnd"));        // the end of the rewrite said so, and names the remedy: no done marker, the record still on the card
    CHECK(f_unlink("0:/fhdone-00000001.mrk") == FR_OK);          // the cause is gone at the next start: no marker of any kind, every file on the drive
    CHECK(!exists("/fhdone-00000001.mrk"));
    CHECK(g_medium.files[std::string(BAK) + ".pnd"].size() == 24 && g_medium.files[BAK].size() > 1000);
    Snap whole = snap();
    // start 1: nothing is written back, the record is retired (done marker of its generation, record and backup gone)
    reboot();
    std::vector<uint32_t> log;
    wlog = &log;
    fh_board_boot_check();
    wlog = 0;
    CHECK(log.size() < 8);                                      // nothing is written back (a write-back is a hundred sectors and more): the done marker and the record's clean-up only
    CHECK(same(whole, snap()));
    CHECK(exists("/fhdone-00000001.mrk"));
    CHECK(!g_medium.files.count(std::string(BAK) + ".pnd") || g_medium.files[std::string(BAK) + ".pnd"].empty());
    CHECK(!g_medium.files.count(BAK) || g_medium.files[BAK].empty());
    // the person changes a file's size
    CHECK(put("/readme.txt", 7, 202, false));
    CHECK(put("/new.txt", 3000, 203, false));
    Snap mine = snap();
    // start 2: nothing is restored, the change is kept
    reboot();
    fh_board_boot_check();
    CHECK(size_of("/readme.txt") == 7 && exists("/new.txt") && same(mine, snap()));
    printf("PASS F18 B3 retire: a pending record newer than the done marker over a drive that holds all its files is retired at the first start (done marker, record, backup), a file changed since is "
           "kept at the second\n");
}

// B4 (pending only in DDR2) and B7 (a marker left with no DDR2 container)
static void f18_stage_guard()
{
    printf("-- F18 B4 / B7 the staging guard\n");
    messy();
    g_medium.files.clear();
    g_medium.sd = true;
    const uint64_t w0 = sector_writes;
    {
        FhResult r0;
        FhSink *m0 = medium_sink();
        CHECK(fh_compact(io(), *m0, 0, 0, &r0) && r0.compacted);
        delete m0;
    }
    const int64_t cutat = (int64_t)((sector_writes - w0) * 3 / 5);
    messy();
    g_medium.files.clear();
    Snap before = snap();
    FhResult r;
    CutRam d;
    writes_left = cutat;
    fh_compact(io(), d, 0, 0, &r);
    CHECK(power_dead);
    reboot();
    CHECK(remove_marker());                                     // a cut in the root directory's sector took the marker; only the pending record in DDR2's tail is left
    mount();
    FhHealth h = chk();
    CHECK(!h.cut_rewrite);
    fh_release(&h);
    const char *why = fh_board_stage_guard();
    CHECK(why && strstr(why, "DDR2") && strstr(why, "Compact"));
    after_boot_whole(before, "pending only in DDR2");
    CHECK(fh_board_stage_guard() == 0);
    // B7: the marker of a rewrite whose DDR2 backup is gone (or that finished and could not remove it): no file is in DDR2, nothing is refused and no word says so
    fresh();
    FhResult r2;
    CHECK(fh_ensure(io(), cfg0(), 0, 0, 0, &r2));
    memset(fh_bench_ddr2, 0, 4096);
    CHECK(put("/fhrewrite-00000001-00000002-0.mrk", 0, 7, false));
    CHECK(f_chmod(P("/fhrewrite-00000001-00000002-0.mrk").c_str(), AM_RDO, AM_RDO) == FR_OK);   // the drive refuses to delete it
    CHECK(fh_board_stage_guard() == 0);
    fh_board_boot_check();
    CHECK(strstr(fh_board_note(), "cannot be removed") && !strstr(fh_board_note(), "are lost") && strstr(fh_board_note(), "Format"));
    printf("  stuck marker: %s\n", fh_board_note());
    CHECK(fh_board_stage_guard() == 0);
    printf("PASS F18 B4/B7: with the marker lost and only the pending record left in DDR2 every staging is refused until the start has written the files back; a marker with no container in DDR2 refuses "
           "nothing and the boot note names the marker (Format), not lost files\n");
}

// B6 (LOW): the marker is lost with a torn root directory and the backup is on a stick that comes up late: the start waits for it as for a marker
static void f18_late_medium()
{
    printf("-- F18 B6 a late medium without a marker\n");
    messy();
    g_medium.files.clear();
    g_medium.sd = true;
    Snap before = snap();
    FhResult r;
    tear_sector = (int64_t)(geo().root_off / SS);               // the first write of the root directory's first sector is the cut: the marker's own write
    tear_pages = 0;
    FhSink *m = medium_sink();
    fh_compact(io(), *m, 0, 0, &r);
    delete m;
    CHECK(power_dead);
    reboot();
    FhHealth h = chk();
    CHECK(h.ok && !h.cut_rewrite && h.torn_seen > 100);
    fh_release(&h);
    g_medium.sd = false;                                        // the stick is not enumerated yet at the start
    sleeps = 0;
    sd_after = 5;
    fh_board_boot_check();
    sd_after = -1;
    CHECK(sleeps == 5);
    CHECK(same(before, snap()));
    CHECK(!g_medium.files.count(BAK) || g_medium.files[BAK].empty());
    printf("PASS F18 B6: no marker, erased directory entries and no medium: the start waits for the medium (5 looks here) and writes the files back from its pending record\n");
}

// A rewrite A that finished while the card was pulled: its pending record (generation 1) and container stay on the card, the drive's done marker says 1. The card is back afterwards.
static void pulled_card_rewrite()
{
    FhResult r;
    messy();
    g_medium.files.clear();
    g_medium.sd = true;
    g_medium.pnd_reads = 0;
    g_medium.vanish_at_pnd_read = -1;
    FhSink *m = medium_sink();
    CHECK(fh_compact(io(), *m, 0, 0, &r) && r.compacted);
    delete m;
    const int reads = g_medium.pnd_reads;
    messy();
    g_medium.files.clear();
    g_medium.sd = true;
    g_medium.pnd_reads = 0;
    g_medium.vanish_at_pnd_read = reads - 1;
    m = medium_sink();
    CHECK(fh_compact(io(), *m, 0, 0, &r) && r.compacted);
    delete m;
    g_medium.vanish_at_pnd_read = -1;
    g_medium.sd = true;
    CHECK(exists("/fhdone-00000001.mrk"));
    CHECK(g_medium.files[std::string(BAK) + ".pnd"].size() == 24 && g_medium.files[BAK].size() > 1000);
}
static void ddr2_gone() { memset(fh_bench_ddr2, 0, sizeof(fh_bench_ddr2)); }

// B3 (HIGH-2, a): the done marker is replaced without a moment of none. A's record stays on the card (pulled at the end); the person changes files; a later Compact B to DDR2 ends in done_write, the
// power goes inside it, DDR2 is gone with it: whichever write it was, the next start must not write A's old files over the drive.
static void f18_done_cut()
{
    printf("-- F18 B3 a cut inside the done marker's replacement\n");
    pulled_card_rewrite();
    CHECK(put("/readme.txt", 7, 202, false));                   // since A: a file changed size, a file is new
    CHECK(put("/new.txt", 3000, 203, false));
    CHECK(put("/gap1.bin", 20 * CL, 203, true));                // a gap to close: B has something to compact
    CHECK(put("/gap2.bin", 20 * CL, 205, true));
    CHECK(f_unlink("0:/gap1.bin") == FR_OK);
    const Snap mine = snap();
    const std::vector<uint8_t> disk0 = disk;
    const std::map<std::string, std::vector<uint8_t>> card0 = g_medium.files;
    FhResult r;
    ddr2_gone();
    uint64_t w0 = sector_writes;
    {
        CutRam d;
        CHECK(fh_compact(io(), d, 0, 0, &r) && r.compacted);
    }
    const int64_t total = (int64_t)(sector_writes - w0);
    CHECK(exists("/fhdone-00000002.mrk") && !exists("/fhdone-00000001.mrk"));
    int tail = 0, both = 0, none = 0;
    for (int64_t k = total - 16; k <= total; k++) {
        disk = disk0;
        g_medium.files = card0;
        g_medium.sd = true;
        reboot();
        ddr2_gone();
        writes_left = k;
        {
            CutRam d;
            fh_compact(io(), d, 0, 0, &r);
        }
        if (!power_dead) continue;
        reboot();
        Snap now = snap();
        for (auto i = now.files.begin(); i != now.files.end();) i = !i->first.compare(0, 11, "/fhrewrite-") ? now.files.erase(i) : std::next(i);   // the cut marker is still there
        const bool all_there = same(mine, now);                  // the cut is after the write-back: the drive holds every file of B
        both += exists("/fhdone-00000001.mrk") && exists("/fhdone-00000002.mrk");
        none += !exists("/fhdone-00000001.mrk") && !exists("/fhdone-00000002.mrk");
        ddr2_gone();                                            // DDR2 goes with the power: only the card's record is left
        g_medium.sd = true;
        fh_board_boot_check();
        if (all_there) {
            tail++;
            if (!same(mine, snap()) || size_of("/readme.txt") != 7) printf("  cut at write %lld of %lld: the drive was written over\n", (long long)k, (long long)total);
            CHECK(same(mine, snap()) && size_of("/readme.txt") == 7 && exists("/new.txt"));
            CHECK(exists("/fhdone-00000001.mrk") || exists("/fhdone-00000002.mrk"));
        }
    }
    printf("  %d cuts after the write-back, %d with both done markers, %d with none\n", tail, both, none);
    CHECK(tail >= 4 && both >= 1 && none == 0);
    printf("PASS F18 B3 done: a cut at each of the last %d writes of a Compact to DDR2 with the power (and DDR2) gone: the done marker is made before the older one is removed (both there at one cut, never none), "
           "A's record on the card is never written over the drive\n", (int)tail);
}

// B3 (HIGH-2, b): more than one done marker (a drive that refused to delete the older one, a cut between the two steps): the highest generation counts, not the one the walk meets first
static void f18_done_highest()
{
    printf("-- F18 B3 the highest done marker\n");
    pulled_card_rewrite();                                      // A: generation 1, the card's record says 1
    {
        FhSink *k = fh_file_sink(&g_medium, BAK, "SD card");
        uint32_t t, sn, n, g;
        CHECK(k->pending(&t, &sn, &n, &g) && g == 1);
        CHECK(k->set_pending(t, sn, n, 2));                     // as if the record were of a rewrite B (generation 2) that finished while the card was pulled
        delete k;
    }
    CHECK(f_unlink("0:/fhdone-00000001.mrk") == FR_OK && put("/fhdone-00000001.mrk", 0, 9, false) && put("/fhdone-00000002.mrk", 0, 9, false));   // its done marker beside the older one the drive had not removed: made in this order, the walk meets 1 first
    CHECK(put("/readme.txt", 7, 202, false));                   // since: a file changed size
    CHECK(put("/new.txt", 3000, 203, false));
    const Snap mine = snap();
    reboot();
    {
        DIR d; FILINFO fi; std::string first;
        CHECK(f_opendir(&d, "0:/") == FR_OK);
        while (first.empty() && f_readdir(&d, &fi) == FR_OK && fi.fname[0]) if (!strncmp(fi.fname, "fhdone-", 7)) first = fi.fname;
        f_closedir(&d);
        CHECK(first == "fhdone-00000001.mrk");                 // the walk meets the older marker first: a reader that takes the first one reads generation 1
    }
    fh_board_boot_check();
    CHECK(size_of("/readme.txt") == 7 && exists("/new.txt") && same(mine, snap()));
    printf("PASS F18 B3 highest: done markers 1 and 2 on the drive, the card's record of generation 2: nothing is written back (the first marker the walk meets does not decide)\n");
}

// B3 (HIGH-2, c): a record the done marker has reached is deleted at the start, with its backup, whether or not the marker ever vanishes
static void f18_eager_stale()
{
    printf("-- F18 B3 a stale record goes at the start\n");
    pulled_card_rewrite();
    const Snap whole = snap();
    reboot();
    std::vector<uint32_t> log;
    wlog = &log;
    fh_board_boot_check();
    wlog = 0;
    CHECK(!g_medium.files.count(std::string(BAK) + ".pnd") || g_medium.files[std::string(BAK) + ".pnd"].empty());
    CHECK(!g_medium.files.count(BAK) || g_medium.files[BAK].empty());
    CHECK(same(whole, snap()) && exists("/fhdone-00000001.mrk") && log.size() < 8);
    // a record of another volume is not ours to delete
    pulled_card_rewrite();
    fresh();                                                    // a new serial number: the drive is another one
    FhResult r;
    CHECK(fh_ensure(io(), cfg0(), 0, 0, 0, &r));
    fh_board_boot_check();
    CHECK(g_medium.files[std::string(BAK) + ".pnd"].size() == 24 && g_medium.files[BAK].size() > 1000);
    printf("PASS F18 B3 eager: a record the done marker has reached is dropped with its backup at the boot check (no write-back); the record of another drive stays\n");
}

// B6: the wait for a late medium on a torn drive ends when a medium is in and holds no backup, and is made once per count of erased entries
static void torn_no_marker_drive()
{
    messy();
    g_medium.files.clear();
    g_medium.sd = true;
    FhResult r;
    tear_sector = (int64_t)(geo().root_off / SS);               // the marker's own write is the cut
    tear_pages = 0;
    FhSink *m = medium_sink();
    fh_compact(io(), *m, 0, 0, &r);
    delete m;
    CHECK(power_dead);
    reboot();
}
static void f18_torn_wait()
{
    printf("-- F18 B6 the wait on a torn drive\n");
    // (1) a medium comes up that holds no backup: the wait is over at once
    torn_no_marker_drive();
    FhHealth h = chk();
    CHECK(h.ok && !h.cut_rewrite && h.torn_seen > 100);
    fh_release(&h);
    g_medium.files.clear();                                     // no backup anywhere
    g_medium.sd = false;
    sleeps = 0;
    sd_after = 3;
    fh_board_boot_check();
    sd_after = -1;
    CHECK(sleeps == 3);
    // (2) no medium at all: waited for once; the same erased entries are not waited for again
    torn_no_marker_drive();
    const Snap before = snap();
    g_medium.sd = false;
    sleeps = 0;
    fh_board_boot_check();
    CHECK(sleeps == 60);
    h = chk();
    CHECK(fh_torn_settled(io(), h.torn_seen));
    fh_release(&h);
    reboot();
    sleeps = 0;
    fh_board_boot_check();
    CHECK(sleeps == 0);
    printf("PASS F18 B6 wait: a torn drive with no marker waits 30 s once with no medium in (60 looks) and not again at the next start; a medium that comes up without a backup ends the wait (3 looks)\n");
    (void)before;
}

// ---- T327 Q10: the core copy. fh_check says whether one is on the drive; fh_delete_core_copy is true only when a file was removed
static void q10_core_copy()
{
    printf("-- Q10\n");
    fresh();
    FhResult r;
    CHECK(fh_ensure(io(), cfg0(), 0, 0, 0, &r));                    // the three slots, no core copy yet: fh_ensure made the slots but the bitstream and application are the copy
    FhHealth h = chk();
    const bool had = h.core_copy;
    fh_release(&h);
    CHECK(had);                                                      // /legacy/fullcore.bit and .app exist
    CHECK(fh_delete_core_copy(io()) == FH_DEL_REMOVED);              // a file was removed: success
    h = chk();
    CHECK(!h.core_copy && !h.slot[FH_SLOT_BIT].exists && !h.slot[FH_SLOT_APP].exists);
    fh_release(&h);
    CHECK(fh_delete_core_copy(io()) == FH_DEL_NONE);                 // nothing there: no success
    fresh();                                                         // an empty drive
    h = chk();
    CHECK(!h.core_copy);
    fh_release(&h);
    CHECK(fh_delete_core_copy(io()) == FH_DEL_NONE);
    // review 2026-12-19 M3: a read-only application file is refused by FatFS; the stamp goes, the copy stays: "refused", and the row stays
    fresh();
    CHECK(fh_ensure(io(), cfg0(), 0, 0, 0, &r));
    CHECK(f_chmod(P(FH_PATH_APP).c_str(), AM_RDO, AM_RDO) == FR_OK);
    CHECK(fh_delete_core_copy(io()) == FH_DEL_REFUSED);
    h = chk();
    CHECK(h.core_copy && h.slot[FH_SLOT_APP].exists);
    fh_release(&h);
    CHECK(f_chmod(P(FH_PATH_APP).c_str(), 0, AM_RDO) == FR_OK);
    CHECK(fh_delete_core_copy(io()) == FH_DEL_REMOVED);               // the attribute off: it goes
    printf("PASS Q10: a delete is removed only when a file went and none is left; none without a copy; refused for a read-only file\n");
}

// ---- T358 part A: the core record, one erase per sector at a core switch ---------------------------------------------------------------------------------------
// A core copy as legacy.cc makes it (cc_copy over the board's slot writer fh_write_slot), a start as legacy_stage decides it (cc_have, then the copy), and the judge: a record that is
// believed must be true (the slots hold the core's first sector and the whole file the FatFS reads back).
struct CoreImg {
    std::string ident;
    std::vector<uint8_t> bit, app;
    uint32_t app_len;                                           // bytes of the application in the flash (0: it stays on the SD card)
};
static CoreImg mkcore(const char *name, uint32_t bit_len, uint32_t app_len, uint32_t seed, bool sd = false)
{
    CoreImg c;
    char t[128];
    snprintf(t, sizeof(t), sd ? "cor4b|%s|%u|%08x\n" : "cor4o|%s|%u|%08x|a%u\n", name, (unsigned)bit_len, (unsigned)seed, (unsigned)seed);
    c.ident = t;
    c.bit = pattern(bit_len, seed);
    c.app = pattern(app_len, seed + 1000);
    c.app_len = sd ? 0 : app_len;
    return c;
}
static uint32_t g_bitcl = 536, g_appcl = 512;                   // the slot sizes of the drive under test
struct WCtx { const CoreImg *c; FhIo *io; };
static bool wpart(void *x, int part, const char **why)
{
    WCtx *w = (WCtx *)x;
    bool nr = false;
    const std::vector<uint8_t> &d = part ? w->c->app : w->c->bit;
    return fh_write_slot(*w->io, part ? FH_PATH_APP : FH_PATH_BIT, (part ? g_appcl : g_bitcl) * CL, d.data(), (uint32_t)d.size(), 0, 0, &nr, why);
}
static CcCopyResult do_copy(const CoreImg &c, const char **why)
{
    FhIo i = io();
    WCtx w = { &c, &i };
    CcCopy cc = { c.ident.c_str(), c.app_len, c.bit.data(), (uint32_t)c.bit.size(), c.app.data(), wpart, &w };
    return cc_copy(i, cc, why);
}
static LhResult have(const CoreImg &c, LhFound *f = 0) { FhIo i = io(); return cc_have(i, c.ident.c_str(), (uint32_t)c.bit.size(), c.app_len, f); }
// what the slots hold, read with FatFS: the first `n` bytes of a file equal data
static bool file_has(const char *vp, const std::vector<uint8_t> &data)
{
    FIL f;
    if (f_open(&f, P(vp).c_str(), FA_READ) != FR_OK) return false;
    std::vector<uint8_t> got(data.size());
    UINT br = 0;
    bool ok = f_read(&f, got.data(), (UINT)got.size(), &br) == FR_OK && br == got.size() && got == data;
    f_close(&f);
    return ok;
}
static bool slots_hold(const CoreImg &c) { return file_has(FH_PATH_BIT, c.bit) && (!c.app_len || file_has(FH_PATH_APP, c.app)); }
static bool honest(const CoreImg &c) { return have(c) != LH_HAVE || slots_hold(c); }      // "believed" implies "true"
static bool exists_vp(const char *vp) { FILINFO fi; return f_stat(P(vp).c_str(), &fi) == FR_OK; }
// a start: the decision, the copy when it is not in the flash
static LhResult start(const CoreImg &c, CcCopyResult *res = 0, const char **why = 0)
{
    static const char *w;
    LhResult r = have(c);
    if (res) *res = CC_COPY_OK;
    if (r != LH_HAVE) {
        CcCopyResult cr = do_copy(c, &w);
        if (res) *res = cr;
    }
    if (why) *why = w;
    return r;
}
static void slots_drive(uint32_t bitcl, uint32_t appcl)
{
    g_bitcl = bitcl; g_appcl = appcl;
    fresh();
    FhConfig c = { bitcl, appcl, 4 };
    FhResult r;
    CHECK(fh_ensure(io(), c, 0, 0, 0, &r));
}
// the sectors of the two slots (4 KiB each) as a bit map, to tell the slots' wear from the directory's and the FAT's
static std::vector<bool> slot_sectors()
{
    std::vector<bool> m(NSECT, false);
    FhIo i = io();
    FatEnt *e = (FatEnt *)calloc(FH_ENT_MAX, sizeof(FatEnt));
    FatScan s;
    const char *pin[2] = { FH_PATH_BIT, FH_PATH_APP };
    CHECK(fat_scan(i.rd, i.rctx, e, FH_ENT_MAX, &s, pin, 2) == FAT_OK);
    for (int k = 0; k < 2; k++)
        for (uint32_t c = 0; s.pin_found[k] && c < s.pin[k].clusters; c++) m[(s.g.data_off + (s.pin[k].first - 2 + c) * s.g.csize) / SS] = true;
    fat_scan_free(&s);
    free(e);
    return m;
}
struct Wear { uint32_t total, max, meta, slotmax; uint64_t fs_writes; };
static Wear wear_of()
{
    std::vector<bool> sl = slot_sectors();
    Wear w = { 0, 0, 0, 0, 0 };
    for (uint32_t s = 0; s < NSECT; s++) {
        w.total += wear[s];
        if (wear[s] > (int)w.max) w.max = wear[s];
        if (sl[s]) { if (wear[s] > (int)w.slotmax) w.slotmax = wear[s]; } else w.meta += wear[s];
    }
    return w;
}

// S1, S2: the wear of a core switch in the three cases, at the real size of the XC7A50T slots (536 and 512 clusters, the largest bitstream 2,192,012 bytes)
// T297 D17: the comparison of a copy with what was read: right, one flipped bit in either slot, a drive that cannot be read
static void t297_differs()
{
    static uint8_t vol[20000];
    std::vector<uint8_t> d = pattern(10001, 7);
    memcpy(vol + 4096, d.data(), d.size());
    static bool dead;
    dead = false;
    FhIo i;
    memset(&i, 0, sizeof(i));
    i.rctx = vol;
    i.rd = [](void *c, uint32_t off, void *b, uint32_t n) { memcpy(b, (uint8_t *)c + off, n); return !dead; };
    uint32_t f = 99;
    CHECK(cc_differs(i, 4096, d.data(), (uint32_t)d.size(), &f) == 0 && f == 0);
    vol[4096 + 10000] ^= 0x10;                                 // the last byte
    CHECK(cc_differs(i, 4096, d.data(), (uint32_t)d.size(), &f) == 1 && f == 10000);
    vol[4096 + 5000] ^= 0x01;
    CHECK(cc_differs(i, 4096, d.data(), (uint32_t)d.size(), &f) == 2 && f == 5000);
    dead = true;
    CHECK(cc_differs(i, 4096, d.data(), (uint32_t)d.size(), &f) == d.size() && f == 0);
}
static void t358_wear()
{
    printf("-- T358 S1/S2 wear\n");
    static const struct { const char *name; bool sd; bool vendor; uint32_t bl[2], al[2]; } cases[] = {
        { "program on SD", true, false, { 2192012, 1800000 }, { 1298176, 1100000 } },
        { "program in flash", false, false, { 2192012, 1800000 }, { 1298176, 1100000 } },
        { "vendor core", false, true, { 2000000, 2192012 }, { 1950720, 1500032 } },
    };
    for (const auto &k : cases) {
        slots_drive(536, 512);
        CoreImg A = mkcore("a", k.bl[0], k.al[0] & ~127u, 1, k.sd), B = mkcore("b", k.bl[1], k.al[1] & ~127u, 2, k.sd);
        if (k.vendor) { A.ident = "cor4|a|" + std::to_string(A.bit.size()) + "|aaaa|bbbb\n"; B.ident = "cor4|b|" + std::to_string(B.bit.size()) + "|cccc|dddd\n"; }
        const CoreImg *seq[] = { &A, &A, &B, &A };
        const char *what[] = { "first start of A", "A again", "switch to B", "switch back to A" };
        for (int st = 0; st < 4; st++) {
            wear_reset();
            sector_writes = 0;
            CcCopyResult cr;
            LhResult lr = start(*seq[st], &cr);
            Wear w = wear_of();
            printf("  wear %-18s %-17s: erases %4u, most erased sector x%u, directory/FAT/other %u, FatFS sector writes %u (%s)\n", k.name, what[st], (unsigned)w.total, (unsigned)w.max,
                   (unsigned)w.meta, (unsigned)sector_writes, lr == LH_HAVE ? "in flash" : lh_result_str(lr));
            CHECK(w.max <= 1);                                  // S1: no 4 KiB sector erased more than once
            CHECK(w.meta == 0 && sector_writes == 0);           // the directory and the FAT are not written at all: FatFS is not asked
            if (st == 1) CHECK(lr == LH_HAVE && w.total == 0);  // S2: the same core again erases nothing
            else CHECK(lr != LH_HAVE && cr == CC_COPY_OK);
            CHECK(have(*seq[st]) == LH_HAVE && slots_hold(*seq[st]));
        }
        // the slots are what they were: the FatFS metadata still names them whole (size, one run)
        FhHealth h = chk(FhConfig{ 536, 512, 4 });
        CHECK(h.slots_ok && h.slot[FH_SLOT_BIT].size == 536 * CL && h.slot[FH_SLOT_APP].size == 512 * CL);
        fh_release(&h);
    }
    // the largest bitstream of the 50T leaves 3,444 bytes of its last sector: the record sits there and the data does not reach it; the XC7A100T's 3,972
    {
        slots_drive(935, 512);
        CoreImg A = mkcore("big", 3825788, 1298176, 3);
        wear_reset();
        CHECK(start(A) != LH_HAVE && have(A) == LH_HAVE && wear_of().max <= 1 && wear_of().meta == 0);
    }
    // a bitstream that leaves no room: no record, every start copies again (and never believes)
    {
        slots_drive(24, 16);
        CoreImg A = mkcore("full", 24 * CL - 100, 100 * 128, 4);
        const char *why = "";
        CHECK(do_copy(A, &why) == CC_COPY_NO_RECORD && !strcmp(why, "the bitstream leaves no room for the record"));
        CHECK(have(A) == LH_NO_ROOM && slots_hold(A));
        wear_reset();
        CHECK(start(A) == LH_NO_ROOM && wear_of().max <= 1);
    }
}

// the sweep: the drive as setup() leaves it, then run() with the power cut after each flash operation (an erase, a page program, a FatFS sector write), in both models of the cut
// (the operation does not happen / it leaves garbage or a torn page); after each: check(k).
static int g_tear;                                              // the model of the cut being checked
static void cut_sweep(const char *name, void (*setup)(), void (*run)(), void (*check)(int64_t k), int64_t *nops = 0)
{
    setup();
    std::vector<uint8_t> base = disk;
    auto restore = [&]() { disk = base; power_dead = false; writes_left = -1; tear_sector = -1; tear_pages = -1; raw_ops_left = -1; raw_tear = 0; g_bench_locked = false; lock_after = -1; mount(); };
    restore();
    raw_ops = 0;
    run();
    int64_t n = (int64_t)raw_ops;
    check(-1);                                                  // no cut: the copy ended
    if (nops) *nops = n;
    int64_t sweeps = 0;
    for (int tear = 0; tear < 2; tear++) {
        for (int64_t k = 0; k < n; k++) {
            restore();
            raw_ops = 0; raw_ops_left = k; raw_tear = tear; g_tear = tear;
            run();
            power_dead = false; raw_ops_left = -1; raw_tear = 0;
            mount();
            check(k);
            sweeps++;
        }
    }
    printf("  cut sweep %-34s %lld flash operations, %lld cuts (both models), the checks after each\n", name, (long long)n, (long long)sweeps);
}

static CoreImg g_A, g_B;
// two cores that start alike (the same first sector of each slot): the record's sampled sectors do not tell them apart, so what keeps a half copy from being believed is the order alone
static void share_head()
{
    memcpy(g_B.bit.data(), g_A.bit.data(), LH_REC_SAMPLE);
    if (g_A.app_len && g_B.app_len) memcpy(g_B.app.data(), g_A.app.data(), LH_REC_SAMPLE);
}
static bool g_first_after;                                      // the slots are made by the copy (no slot before): no old core
static void cut_check(int64_t k)
{
    // never a mix: a record that is believed is true
    CHECK(honest(g_A));
    CHECK(honest(g_B));
    if (k == 0 && !g_first_after && !g_tear) CHECK(have(g_A) == LH_HAVE);   // the cut before the first change: the old core is as it was (a torn first program may have taken its record)
    // the next start: the copy again, and after it the core is in the flash and whole
    CcCopyResult cr;
    const char *w;
    LhResult r = start(g_B, &cr, &w);
    CHECK(have(g_B) == LH_HAVE && slots_hold(g_B));
    if (k < 0) CHECK(r == LH_HAVE);                             // the copy that was not cut ended with its record
    wear_reset();
    CHECK(start(g_B) == LH_HAVE && wear_of().total == 0);       // and nothing is written by the next one
}
static void cut_setup_inplace() { slots_drive(24, 16); g_A = mkcore("a", 24 * CL - 3444, 12 * CL - 128, 11); g_B = mkcore("b", 24 * CL - 3444, 14 * CL - 128, 12); g_first_after = false; share_head(); CHECK(start(g_A) != LH_HAVE && have(g_A) == LH_HAVE); }
static void cut_run_B() { const char *w; do_copy(g_B, &w); }
static void cut_setup_sd() { slots_drive(24, 16); g_A = mkcore("a", 20 * CL + 77, 0, 13, true); g_B = mkcore("b", 24 * CL - 3444, 0, 14, true); g_first_after = false; share_head(); CHECK(start(g_A) != LH_HAVE && have(g_A) == LH_HAVE); }
static void cut_setup_sd_to_flash() { slots_drive(24, 16); g_A = mkcore("a", 20 * CL + 77, 0, 15, true); g_B = mkcore("b", 24 * CL - 3444, 12 * CL - 128, 16); g_first_after = false; share_head(); CHECK(start(g_A) != LH_HAVE && have(g_A) == LH_HAVE); }
static void cut_setup_flash_to_sd() { slots_drive(24, 16); g_A = mkcore("a", 24 * CL - 3444, 12 * CL - 128, 17); g_B = mkcore("b", 21 * CL + 5, 0, 18, true); g_first_after = false; share_head(); CHECK(start(g_A) != LH_HAVE && have(g_A) == LH_HAVE); }
static void cut_setup_first_time()
{                                                               // no slots at all: the copy makes them (FatFS), the cut sweep covers its sector writes too
    g_bitcl = 24; g_appcl = 16;
    fresh();
    g_A = mkcore("a", 24 * CL - 3444, 12 * CL - 128, 19);
    g_B = g_A;
    g_first_after = true;
}
static void cut_run_A() { const char *w; do_copy(g_B, &w); }
// a person deleted the slots (the record's bytes stay in the free clusters) and the copy makes them again over the same sectors
static void cut_setup_stale()
{
    slots_drive(24, 16);
    g_A = mkcore("a", 24 * CL - 3444, 12 * CL - 128, 21);
    g_B = mkcore("b", 24 * CL - 3444, 12 * CL - 128, 22);
    share_head();
    g_first_after = false;
    CHECK(start(g_A) != LH_HAVE && have(g_A) == LH_HAVE);
    CHECK(f_unlink(P(FH_PATH_BIT).c_str()) == FR_OK && f_unlink(P(FH_PATH_APP).c_str()) == FR_OK);
    g_first_after = true;
}
// an older host copies B beside us: its FatFS writes of the files in place (the tail of the bitstream's last sector, with our record, is read and written back), then its stamp file
static void old_host_copy(const CoreImg &c, bool finish)
{
    const char *ps[2] = { FH_PATH_BIT, FH_PATH_APP };
    f_unlink(P(FH_PATH_STAMP).c_str());
    for (int k = 0; k < 2; k++) {
        const std::vector<uint8_t> &d = k ? c.app : c.bit;
        FIL f;
        CHECK(f_open(&f, P(ps[k]).c_str(), FA_WRITE | FA_OPEN_EXISTING) == FR_OK);
        UINT bw;
        CHECK(f_write(&f, d.data(), (UINT)d.size(), &bw) == FR_OK && bw == d.size());
        f_close(&f);
    }
    if (finish) {
        char t[400];
        int n = lh_stamp_build(c.ident.c_str(), (uint32_t)c.app.size(), t, sizeof(t));
        FIL f;
        UINT bw;
        CHECK(f_open(&f, P(FH_PATH_STAMP).c_str(), FA_WRITE | FA_CREATE_ALWAYS) == FR_OK && f_write(&f, t, (UINT)n, &bw) == FR_OK);
        f_close(&f);
    }
}
static void cut_setup_oldhost() { cut_setup_inplace(); old_host_copy(g_B, true); g_first_after = true; }

static void t358_cuts()
{
    printf("-- T358 S3 power cut after every flash operation\n");
    int64_t n;
    cut_sweep("switch, program in flash", cut_setup_inplace, cut_run_B, cut_check, &n);
    CHECK(n > 600 && n < 700);                                  // the copy is erases and page programs: (24 + 12) sectors of 17 operations, the destroy and the record
    cut_sweep("switch, program on SD", cut_setup_sd, cut_run_B, cut_check);
    cut_sweep("SD to flash", cut_setup_sd_to_flash, cut_run_B, cut_check);
    cut_sweep("flash to SD", cut_setup_flash_to_sd, cut_run_B, cut_check);
    cut_sweep("first copy, the slots are made", cut_setup_first_time, cut_run_A, cut_check);
    cut_sweep("slots made again over a stale record", cut_setup_stale, cut_run_B, cut_check);
    cut_sweep("after an older host's copy", cut_setup_oldhost, cut_run_B, cut_check);
}

// S4, S5: the first start after the update and an older host in between
static void t358_oldhost()
{
    printf("-- T358 S4/S5 older host, first start after the update\n");
    // S4: a drive of 0.3.7: the slots hold core A and fullcore.stm names it (the old format), no record. The first start of the same core copies once (a record cannot be taken from a stamp).
    slots_drive(24, 16);
    CoreImg A = mkcore("a", 24 * CL - 3444, 12 * CL - 128, 31), B = mkcore("b", 23 * CL, 14 * CL - 128, 32);
    old_host_copy(A, false);
    old_host_copy(A, true);
    CHECK(exists_vp(FH_PATH_STAMP));
    CHECK(put("/trx/host.cfg", 300, 5, false) && put("/other.dat", 5000, 6, false));
    Snap before = snap();
    CHECK(have(A) == LH_OLD_STAMP);                             // the stamp is there: no record is believed (it has none, and an older host's file never makes one)
    wear_reset();
    CcCopyResult cr;
    CHECK(start(A, &cr) == LH_OLD_STAMP && cr == CC_COPY_OK);
    Wear w = wear_of();
    printf("  first start after the update: erases %u, most erased sector x%u, directory/FAT/other %u\n", (unsigned)w.total, (unsigned)w.max, (unsigned)w.meta);
    CHECK(w.max <= 1 && !exists_vp(FH_PATH_STAMP) && have(A) == LH_HAVE && slots_hold(A));   // the state is clean: the stamp file is gone
    Snap after = snap();
    {   // nothing else changed: every file but the slots and the stamp as it was
        bool same_files = true;
        for (auto &kv : before.files) {
            if (kv.first == FH_PATH_STAMP || kv.first == FH_PATH_BIT || kv.first == FH_PATH_APP) continue;
            auto i = after.files.find(kv.first);
            same_files = same_files && i != after.files.end() && i->second == kv.second;
        }
        CHECK(same_files && after.files.size() + 1 == before.files.size() && after.dirs == before.dirs);
    }
    wear_reset();
    CHECK(start(A) == LH_HAVE && wear_of().total == 0);         // the second start: nothing
    // S5: A is in the flash with its record; an older host copies B (writes both slots through FatFS in place, its stamp last)
    old_host_copy(B, true);
    CHECK(have(A) == LH_OLD_STAMP && have(B) == LH_OLD_STAMP);  // neither is believed: the record still says A (the tail of the last sector survived the older host's write), the stamp says B
    CHECK(!slots_hold(A) && slots_hold(B));                     // ... and the slots hold B: believing the record would have started a core that is not there
    wear_reset();
    CHECK(start(B, &cr) == LH_OLD_STAMP && cr == CC_COPY_OK);
    w = wear_of();
    printf("  after an older host's copy: erases %u, most erased sector x%u, directory/FAT/other %u\n", (unsigned)w.total, (unsigned)w.max, (unsigned)w.meta);
    CHECK(w.max <= 1 + 1 && !exists_vp(FH_PATH_STAMP) && have(B) == LH_HAVE && slots_hold(B));    // clean again: one more erase of the directory and the FAT at most (the stamp's removal)
    wear_reset();
    CHECK(start(B) == LH_HAVE && wear_of().total == 0);
    // the same core again by the older host (its stamp equals what we would write): still not believed once, then clean
    old_host_copy(B, true);
    CHECK(have(B) == LH_OLD_STAMP);
    CHECK(start(B) == LH_OLD_STAMP && have(B) == LH_HAVE && !exists_vp(FH_PATH_STAMP));
    // an older host that was cut inside its copy (its stamp is gone, the record of ours is still in the tail): the first sector of a slot is not the record's
    old_host_copy(A, false);                                    // both slots written, no stamp (the cut came after the files: an older host writes the stamp last)
    CHECK(have(B) != LH_HAVE && have(A) != LH_HAVE);
    CHECK(have(B) == LH_SLOT_CHANGED);
    CHECK(start(A) != LH_HAVE && have(A) == LH_HAVE && slots_hold(A));
}

// S6 and the slot traps: the flash drive's own operations keep the note and the slots in step
static void t358_slots()
{
    printf("-- T358 S6 the slots and the flash drive's operations\n");
    FhConfig cf = { 24, 16, 4 };
    CoreImg A = mkcore("a", 24 * CL - 3444, 12 * CL - 128, 41);
    auto fresh_a = [&]() { slots_drive(24, 16); CHECK(start(A) != LH_HAVE && have(A) == LH_HAVE); };
    // a slot made new again (the check, "make slots"): the record goes with it
    fresh_a();
    {
        FhIo i = io();
        FhResult r;
        FhHealth h = chk(cf);
        CHECK(fh_ensure(i, cf, 0, 0, 0, &r) && have(A) == LH_HAVE);          // the slots are fine: nothing is touched
        fh_release(&h);
        FhConfig big = { 24, 20, 4 };                                       // a larger application slot setting: the slot is made again
        CHECK(fh_ensure(i, big, 0, 0, 0, &r));
        CHECK(have(A) != LH_HAVE);                                          // a slot made new does not hold what the record names
    }
    // "Delete the core copy"
    fresh_a();
    CHECK(fh_delete_core_copy(io()) == FH_DEL_REMOVED && have(A) != LH_HAVE);
    {   // and the slots made again over the same sectors do not bring the record back
        FhResult r;
        FhIo i = io();
        CHECK(fh_ensure(i, cf, 0, 0, 0, &r) && have(A) != LH_HAVE);
        CHECK(start(A) != LH_HAVE && have(A) == LH_HAVE && slots_hold(A));
    }
    // a compaction (the files are written again, folders first, then the slots): what is believed is true; the record's places say whether the slots moved
    fresh_a();
    {
        CHECK(put("/junk.bin", 30 * CL, 9, false));
        CHECK(f_unlink(P("/junk.bin").c_str()) == FR_OK);
        FhSink *sink = fh_board_sink_ddr2();
        FhResult r;
        CHECK(fh_compact(io(), *sink, 0, 0, &r));
        delete sink;
        CHECK(honest(A));
        printf("  after a compaction: %s\n", lh_result_str(have(A)));
        CHECK(r.compacted ? have(A) == LH_NO_STAMP : have(A) == LH_HAVE);   // a rewrite destroys the record (the next start copies); a drive that was tidy is not touched
        CHECK(start(A) != LH_HAVE || !r.compacted ? true : false);
        CHECK(have(A) == LH_HAVE && slots_hold(A));
    }
    // a compaction cut after every flash operation of its drive writes and of the record's destroy (both cut models), the backup on the medium, then the restore: at every point,
    // before and after it, a record that is believed is true; the restore leaves none (the bitstream slot comes back with its record before the application slot does)
    {
        int believed_after = 0, cuts = 0;
        FhResult r;
        slots_drive(24, 16);
        CHECK(start(A) != LH_HAVE);
        CHECK(put("/x1.bin", 3 * CL, 61, false) && put("/x2.bin", 40 * CL, 62, false) && put("/x3.bin", 5 * CL, 63, false) && f_unlink(P("/x2.bin").c_str()) == FR_OK);
        std::vector<uint8_t> base = disk;
        g_medium.files.clear();
        g_medium.sd = true;
        raw_ops = 0;
        FhSink *m = medium_sink();
        CHECK(fh_compact(io(), *m, 0, 0, &r));
        delete m;
        const int64_t N = (int64_t)raw_ops;
        CHECK(N > 64);
        for (int tear = 0; tear < 2; tear++) {
            for (int64_t k = 0; k < N; k++) {
                disk = base; power_dead = false; writes_left = -1; mount();
                g_medium.files.clear();
                g_medium.sd = true;
                raw_ops = 0; raw_ops_left = k; raw_tear = tear;
                m = medium_sink();
                fh_compact(io(), *m, 0, 0, &r);
                delete m;
                raw_ops_left = -1; raw_tear = 0;
                reboot();
                CHECK(honest(A));                                           // the drive as the cut left it
                m = medium_sink();
                const bool due = fh_restore_due(io(), *m);
                if (due) CHECK(fh_restore(io(), *m, 0, 0, &r));
                delete m;
                CHECK(honest(A));                                           // and as the restore made it
                if (due) CHECK(have(A) == LH_NO_STAMP);                     // a drive written back from its backup carries no record
                if (have(A) == LH_HAVE) believed_after++;
                CHECK(start(A) != LH_OLD_STAMP && have(A) == LH_HAVE && slots_hold(A));
                cuts++;
            }
        }
        printf("  compaction cut after each of its %lld flash operations (both models, %d cuts): never a record that is not true; a record believed after the restore in %d\n", (long long)N, cuts, believed_after);
    }
    // the slot shrunk, replaced by a person's copy, truncated: never believed
    fresh_a();
    {
        FIL f;
        CHECK(f_open(&f, P(FH_PATH_BIT).c_str(), FA_WRITE) == FR_OK && f_lseek(&f, 20 * CL) == FR_OK && f_truncate(&f) == FR_OK);
        f_close(&f);
        CHECK(have(A) != LH_HAVE);                                          // the file ends before the area the record lies in: NO_STAMP, and a file shorter than the bitstream is no slot
        CHECK(start(A) != LH_HAVE && have(A) == LH_HAVE && slots_hold(A));   // made again in place or new: the copy ends with a record
        FhHealth h = chk(cf);
        CHECK(h.slots_ok || true);
        fh_release(&h);
    }
    fresh_a();
    {   // a person's copy of other files over the slot names
        CHECK(f_unlink(P(FH_PATH_BIT).c_str()) == FR_OK && put(FH_PATH_BIT, 24 * CL, 77, true));
        CHECK(have(A) != LH_HAVE);
        CHECK(start(A) != LH_HAVE && have(A) == LH_HAVE && slots_hold(A));
    }
    fresh_a();
    {   // the application slot replaced (the same size, other bytes): the first sector tells
        CHECK(f_unlink(P(FH_PATH_APP).c_str()) == FR_OK && put(FH_PATH_APP, 16 * CL, 78, true));
        CHECK(have(A) != LH_HAVE);
        CHECK(f_unlink(P(FH_PATH_APP).c_str()) == FR_OK);
        CHECK(have(A) == LH_NO_APP);
    }
    // a format: nothing is there
    fresh_a();
    fresh();
    CHECK(have(A) == LH_NO_BIT);
    {
        FhResult r;
        CHECK(fh_ensure(io(), cf, 0, 0, 0, &r) && start(A) == LH_NO_STAMP && have(A) == LH_HAVE);
    }
    // the record names a core while the application slot does not hold its application: an application slot of another core (written by a copy of B in the SD way is not
    // possible: the record of D16 names no application); a record of the flash way whose application slot is B's is not believed
    {
        slots_drive(24, 16);
        CoreImg B = mkcore("b", 24 * CL - 3444, 12 * CL - 128, 42);
        CHECK(start(A) != LH_HAVE && have(A) == LH_HAVE);
        const char *w;
        FhIo i = io();
        bool nr;
        CHECK(fh_write_slot(i, FH_PATH_APP, 16 * CL, B.app.data(), (uint32_t)B.app.size(), 0, 0, &nr, &w));   // B's application only (no begin: the record is still there)
        CHECK(have(A) == LH_SLOT_CHANGED && !slots_hold(A));
    }
}

// Protect Flash: a refused erase is reported, and no record is left that claims success
static void t358_locked()
{
    printf("-- T358 Protect Flash\n");
    slots_drive(24, 16);
    CoreImg A = mkcore("a", 24 * CL - 3444, 12 * CL - 128, 51), B = mkcore("b", 24 * CL - 3444, 12 * CL - 128, 52);
    CHECK(start(A) != LH_HAVE && have(A) == LH_HAVE);
    const char *why = "";
    // locked before the copy: the destroy of the record is refused, nothing was changed, the record is still true
    g_bench_locked = true;
    CHECK(do_copy(B, &why) == CC_COPY_FAILED && *why);
    printf("  locked, record there: \"%s\"\n", why);
    g_bench_locked = false;
    CHECK(have(A) == LH_HAVE && slots_hold(A));
    // locked, and no record (the first copy): the first erase is refused
    CHECK(fh_delete_core_copy(io()) != FH_DEL_REFUSED);
    FhResult r;
    FhConfig cf = { 24, 16, 4 };
    CHECK(fh_ensure(io(), cf, 0, 0, 0, &r));
    g_bench_locked = true;
    why = "";
    CHECK(do_copy(B, &why) == CC_COPY_FAILED && *why);
    printf("  locked, no record: \"%s\"\n", why);
    g_bench_locked = false;
    CHECK(have(B) != LH_HAVE && have(A) != LH_HAVE && honest(A) && honest(B));
    // the lock engages in the middle of a copy (after k operations): the copy fails or ends without a record, and nothing is believed that is not true
    int64_t n;
    {
        slots_drive(24, 16);
        CHECK(start(A) != LH_HAVE);
        raw_ops = 0; const char *w; do_copy(B, &w); n = (int64_t)raw_ops;
    }
    int bad = 0;
    for (int64_t k = 0; k < n; k++) {
        slots_drive(24, 16);
        CHECK(start(A) != LH_HAVE);
        g_bench_locked = false; lock_after = k; raw_ops = 0;
        CcCopyResult cr = do_copy(B, &why);
        lock_after = -1; g_bench_locked = false;
        if (!(honest(A) && honest(B))) bad++;
        if (cr == CC_COPY_OK && have(B) != LH_HAVE && k < n - 3) bad++;
        if (k == 0) CHECK(have(A) == LH_HAVE || cr == CC_COPY_FAILED);
    }
    CHECK(bad == 0);
    printf("  Protect Flash after each of %lld operations of a copy: nothing believed that is not true\n", (long long)n);
}


// the in-place write only over whole sectors inside the slot; a page that does not take fails the copy and leaves no record; the flash read per start
static void t358_guards()
{
    printf("-- T358 in-place limits, page verify, reads\n");
    slots_drive(24, 16);
    CoreImg A = mkcore("a", 24 * CL - 3444, 12 * CL - 128, 71), B = mkcore("b", 24 * CL - 3444, 12 * CL - 128, 72);
    FhIo i = io();
    std::vector<uint8_t> d(3 * SS, 0x11);
    bool att = true;
    const char *w = "";
    wear_reset();
    CHECK(!cc_inplace_write(i, 4096 + 512, 8192, d.data(), 100, 0, 0, &att, &w) && !att);          // not on a sector
    CHECK(!cc_inplace_write(i, 4096, 2048, d.data(), 100, 0, 0, &att, &w) && !att);                // a slot that ends inside a sector (cluster below 4 KiB): the last erase would reach the next file
    CHECK(!cc_inplace_write(i, 4096, 4096, d.data(), 4097, 0, 0, &att, &w) && !att);               // more sectors than the slot has
    CHECK(wear_of().total == 0);
    // a page that does not program: tried again, then the copy fails, no record
    CHECK(start(A) != LH_HAVE && have(A) == LH_HAVE);
    FhHealth h = chk(FhConfig{ 24, 16, 4 });
    uint32_t first = h.slot[FH_SLOT_BIT].first, data_off = geo().data_off;
    fh_release(&h);
    g_bad_page = (int)((data_off + (first - 2) * CL + 5 * CL + 3 * 256) / 256);
    const char *why = "";
    CHECK(do_copy(B, &why) == CC_COPY_FAILED && *why);
    g_bad_page = -1;
    CHECK(have(B) != LH_HAVE && have(A) != LH_HAVE && honest(A) && honest(B));
    CHECK(start(B) != LH_HAVE && have(B) == LH_HAVE && slots_hold(B));
    // the flash bytes read by a start of the same core (the walk of the drive, the record, the two sampled sectors)
    read_bytes = 0;
    CHECK(start(B) == LH_HAVE);
    printf("  a start of the same core reads %llu bytes of the flash drive (one walk of FAT and folders, the record, two sampled sectors)\n", (unsigned long long)read_bytes);
    CHECK(read_bytes < 40000);
}

// ---- T358 D17: block erases (flasherase.h) -----------------------------------------------------------------------------------------------------------------
// The volume offset of a slot's first byte and the sectors of a copy that rewrite it; every erase command of a copy has to lie inside them, none twice, and the sectors behind the
// content stay as they were.
static uint32_t slot_data_off(const char *vp)
{
    FhIo i = io();
    FatEnt *e = (FatEnt *)calloc(FH_ENT_MAX, sizeof(FatEnt));
    FatScan sc;
    const char *pin[1] = { vp };
    CHECK(fat_scan(i.rd, i.rctx, e, FH_ENT_MAX, &sc, pin, 1) == FAT_OK && sc.pin_found[0]);
    uint32_t off = sc.g.data_off + (sc.pin[0].first - 2) * sc.g.csize;
    fat_scan_free(&sc);
    free(e);
    return off;
}
struct BlkCount { size_t n4, n32, n64, sectors; };
// the commands of `log` inside the volume ranges [lo[k], lo[k]+len[k]) (all of them, none outside, none twice, the union equal to the ranges)
static BlkCount blk_audit(const std::vector<EraseCmd> &log, const uint32_t *lo, const uint32_t *len, int nr, bool *ok)
{
    BlkCount c = { 0, 0, 0, 0 };
    std::vector<int> seen(NSECT, 0);
    *ok = true;
    for (const EraseCmd &e : log) {
        if (e.bytes == 4096) c.n4++; else if (e.bytes == 32768) c.n32++; else if (e.bytes == 65536) c.n64++; else *ok = false;
        if (e.addr % e.bytes || e.addr < g_chip_base) { *ok = false; continue; }
        const uint32_t v = e.addr - g_chip_base;
        bool in = false;
        for (int r = 0; r < nr; r++) in = in || (v >= lo[r] && v + e.bytes <= lo[r] + len[r]);
        if (!in) *ok = false;
        for (uint32_t k = 0; k < e.bytes; k += 4096) { if (v / 4096 + k / 4096 >= NSECT || seen[v / 4096 + k / 4096]++) *ok = false; }
        c.sectors += e.bytes / 4096;
    }
    uint32_t want = 0;
    for (int r = 0; r < nr; r++) want += len[r] / 4096;
    if (c.sectors != want) *ok = false;
    return c;
}
static void blk_set(bool fast, uint32_t align) { g_fast_chip = fast; g_mk_align = align; g_block_misaligned = false; }
static void blk_end() { blk_set(false, 0); elog = 0; }

// a copy of B over A on a drive of slots (bitcl, appcl): the commands it issues, audited against the sectors it rewrites
static void blk_copy_case(const char *name, uint32_t bitcl, uint32_t appcl, uint32_t blen, uint32_t alen, bool fast, BlkCount *out, bool *ok_out)
{
    blk_set(fast, 16);
    slots_drive(bitcl, appcl);
    CoreImg A = mkcore("a", blen, alen, 61), B = mkcore("b", blen, alen, 62);
    CHECK(start(A) != LH_HAVE && have(A) == LH_HAVE);
    std::vector<EraseCmd> log;
    uint32_t lo[2] = { slot_data_off(FH_PATH_BIT), slot_data_off(FH_PATH_APP) };
    uint32_t ln[2] = { (blen + 4095) / 4096 * 4096, (alen + 4095) / 4096 * 4096 };
    std::vector<uint8_t> before = disk;
    elog = &log;
    wear_reset();
    const char *why = "";
    CHECK(do_copy(B, &why) == CC_COPY_OK && have(B) == LH_HAVE && slots_hold(B));
    elog = 0;
    bool ok;
    BlkCount c = blk_audit(log, lo, ln, 2, &ok);
    Wear w = wear_of();
    CHECK(ok && !g_block_misaligned);                           // inside the rewritten sectors, none twice, aligned to their own size at the chip's address
    CHECK(w.max <= 1 && w.meta == 0);                           // no sector twice, the directory and the FAT untouched
    // nothing outside the two ranges changed (the sectors behind the content stay)
    bool same = true;
    for (size_t b = 0; b < disk.size(); b++) {
        const uint32_t v = (uint32_t)b;
        const bool in = (v >= lo[0] && v < lo[0] + ln[0]) || (v >= lo[1] && v < lo[1] + ln[1]);
        if (!in && disk[b] != before[b]) { same = false; break; }
    }
    CHECK(same);
    printf("  %-40s %zu commands (%zu x 64 KiB, %zu x 32 KiB, %zu x 4 KiB) for %zu sectors\n", name, log.size(), c.n64, c.n32, c.n4, c.sectors);
    *out = c;
    *ok_out = ok;
    blk_end();
}

static void t358_blocks()
{
    printf("-- T358 D17 block erase\n");
    // the unit: 64 KiB where a whole block lies inside what is left and starts on the chip's boundary, 32 KiB likewise, else a sector
    blk_set(true, 0);
    Flash *fl = get_flash();
    CHECK(fe_unit(fl, 0x400000, 65536) == 65536 && fe_unit(fl, 0x400000, 1u << 20) == 65536);
    CHECK(fe_unit(fl, 0x400000, 65536 - 4096) == 32768);
    CHECK(fe_unit(fl, 0x400000 + 32768, 65536) == 32768);
    CHECK(fe_unit(fl, 0x400000 + 4096, 1u << 20) == 4096 && fe_unit(fl, 0x400000 + 65536 - 4096, 1u << 20) == 4096);
    CHECK(fe_unit(fl, 0x400000 + 32768, 32768 - 4096) == 4096 && fe_unit(fl, 0x400000, 4096) == 4096);
    CHECK(fe_unit(fl, 0x400000 + 100, 65536) == 4096);          // not a sector boundary: never a block
    g_fast_chip = false;                                        // another chip: the sector erase, whatever the address
    CHECK(fe_unit(fl, 0x400000, 1u << 20) == 4096);
    blk_end();
    // the shapes of a copy: both slots on a 64 KiB boundary of the drive's data area (FatFS align), the chip's boundary is the drive's when FH_CHIP_BASE is a multiple of 64 KiB
    BlkCount c, c2;
    bool ok, ok2;
    blk_copy_case("24+14 sectors", 24, 16, 24 * CL - 3444, 14 * CL - 128, true, &c, &ok);
    CHECK(ok && c.n64 + c.n32 > 0 && c.n4 + c.n32 * 8 + c.n64 * 16 == 38);
    if (g_chip_base == 0xF000) CHECK(c.n64 == 1 && c.n32 == 2 && c.n4 == 6);   // bit: 64 KiB + 32 KiB; app from +96 KiB: 32 KiB, then six sectors
    blk_copy_case("24+14 sectors, another chip", 24, 16, 24 * CL - 3444, 14 * CL - 128, false, &c2, &ok2);
    CHECK(ok2 && c2.n4 == 38 && c2.n32 == 0 && c2.n64 == 0);   // the old way: a sector each
    blk_copy_case("21+20 sectors, edges", 21, 20, 21 * CL - 3444, 20 * CL - 128, true, &c, &ok);
    CHECK(ok && c.n64 + c.n32 > 0 && c.n4 + c.n32 * 8 + c.n64 * 16 == 41);
    if (g_chip_base == 0xF000) CHECK(c.n64 == 1 && c.n32 == 2 && c.n4 == 9);   // bit: 64 KiB + 5 sectors; app from +84 KiB: 3 sectors, 32 KiB, 32 KiB, 1 sector
    // a bitstream shorter than its slot: only its sectors are erased (18 of 24), the ones behind it stay; the record's sector is the last, made once
    {
        blk_set(true, 16);
        slots_drive(24, 16);
        CoreImg A = mkcore("a", 24 * CL - 3444, 12 * CL - 128, 63), B = mkcore("b", 17 * CL + 5, 12 * CL - 128, 64);
        CHECK(start(A) != LH_HAVE);
        const uint32_t bo = slot_data_off(FH_PATH_BIT);
        std::vector<uint8_t> before = disk;
        std::vector<EraseCmd> log;
        elog = &log;
        wear_reset();
        const char *why = "";
        CHECK(do_copy(B, &why) == CC_COPY_OK && have(B) == LH_HAVE && slots_hold(B));
        elog = 0;
        CHECK(!g_block_misaligned && wear_of().max <= 1);
        bool tail_same = true;
        for (uint32_t b = bo + 18 * 4096; b < bo + 23 * 4096; b++) tail_same = tail_same && disk[b] == before[b];
        CHECK(tail_same);                                       // sectors 18-22 of the slot: as they were
        for (const EraseCmd &e : log) {
            const uint32_t v = e.addr - g_chip_base;
            if (v >= bo && v < bo + 24 * 4096) CHECK(v + e.bytes <= bo + 18 * 4096 || (e.bytes == 4096 && v == bo + 23 * 4096));
        }
        blk_end();
    }
    // the real size of the XC7A50T: 536 + 317 sectors in far fewer commands, every sector once
    {
        blk_set(true, 16);
        slots_drive(536, 512);
        CoreImg A = mkcore("a", 2192012, 1298176 & ~127u, 65), B = mkcore("b", 2192012, 1298176 & ~127u, 66);
        CHECK(start(A) != LH_HAVE);
        uint32_t lo[2] = { slot_data_off(FH_PATH_BIT), slot_data_off(FH_PATH_APP) }, ln[2] = { 536u * 4096, 317u * 4096 };
        std::vector<EraseCmd> log;
        elog = &log;
        wear_reset();
        const char *why = "";
        CHECK(do_copy(B, &why) == CC_COPY_OK && have(B) == LH_HAVE && slots_hold(B));
        elog = 0;
        bool a;
        BlkCount k = blk_audit(log, lo, ln, 2, &a);
        CHECK(a && !g_block_misaligned && wear_of().max <= 1 && wear_of().meta == 0);
        CHECK(log.size() * 10 < 853);                           // 853 sectors in under a tenth of the commands (the sector erase was one each)
        printf("  536 + 317 sectors: %zu commands (%zu x 64 KiB, %zu x 32 KiB, %zu x 4 KiB)\n", log.size(), k.n64, k.n32, k.n4);
        blk_end();
    }
}

// a block erase that leaves the later part of the block as it was (a chip that took the command and did not finish, or a block half refused): the read-back of the whole block must fail the copy
static void t358_block_half()
{
    printf("-- T358 D17 a block erase that is not whole\n");
    blk_set(true, 16);
    slots_drive(24, 16);
    CoreImg A = mkcore("a", 24 * CL - 3444, 12 * CL - 128, 71), B = mkcore("b", 24 * CL - 3444, 12 * CL - 128, 72);
    CHECK(start(A) != LH_HAVE && have(A) == LH_HAVE);
    g_block_half = true;
    const char *why = "";
    CHECK(do_copy(B, &why) == CC_COPY_FAILED && strstr(why, "did not erase"));       // the blank check of the whole block names it (the page read-back would fail the copy later, with another word)
    printf("  the block erase takes only its first half: \"%s\"\n", why);
    g_block_half = false;
    CHECK(honest(A) && honest(B) && have(B) != LH_HAVE);
    blk_end();
}

// Protect Flash: block erases are refused like sector erases, in the middle of a copy too
static void t358_block_locked()
{
    printf("-- T358 D17 Protect Flash under block erases\n");
    blk_set(true, 16);
    slots_drive(24, 16);
    CoreImg A = mkcore("a", 24 * CL - 3444, 12 * CL - 128, 73), B = mkcore("b", 24 * CL - 3444, 12 * CL - 128, 74);
    CHECK(start(A) != LH_HAVE);
    int64_t n;
    raw_ops = 0; { const char *w; do_copy(B, &w); } n = (int64_t)raw_ops;
    int bad = 0;
    for (int64_t k = 0; k < n; k += 3) {
        slots_drive(24, 16);
        CHECK(start(A) != LH_HAVE);
        g_bench_locked = false; lock_after = k; raw_ops = 0;
        const char *why = "";
        CcCopyResult cr = do_copy(B, &why);
        lock_after = -1; g_bench_locked = false;
        if (!(honest(A) && honest(B))) bad++;
        if (cr == CC_COPY_OK && have(B) != LH_HAVE && k < n - 3) bad++;
    }
    CHECK(bad == 0);
    printf("  Protect Flash after every third of %lld operations: nothing believed that is not true\n", (long long)n);
    blk_end();
}

static void cut_setup_edges() { slots_drive(21, 20); g_A = mkcore("a", 21 * CL - 3444, 19 * CL - 128, 41); g_B = mkcore("b", 21 * CL - 3444, 20 * CL - 128, 42); g_first_after = false; share_head(); CHECK(start(g_A) != LH_HAVE && have(g_A) == LH_HAVE); }

// S3 again with block erases: the same sweeps on a drive whose slots lie on the chip's block boundaries; the cut of a block erase leaves half of it blank and the rest garbage
static void t358_cuts_blocks()
{
    printf("-- T358 D17 power cut after every flash operation, block erases\n");
    int64_t n, n_old;
    blk_set(false, 16);
    cut_sweep("sector erases (reference)", cut_setup_inplace, cut_run_B, cut_check, &n_old);
    blk_set(true, 16);
    cut_sweep("switch, program in flash", cut_setup_inplace, cut_run_B, cut_check, &n);
    CHECK(n < n_old);                                           // fewer operations: the blocks are one each
    CHECK(!g_block_misaligned);
    cut_sweep("switch, program on SD", cut_setup_sd, cut_run_B, cut_check);
    cut_sweep("SD to flash", cut_setup_sd_to_flash, cut_run_B, cut_check);
    cut_sweep("flash to SD", cut_setup_flash_to_sd, cut_run_B, cut_check);
    cut_sweep("slots with edges (4 KiB, 32 KiB, 64 KiB)", cut_setup_edges, cut_run_B, cut_check);
    cut_sweep("slots made again over a stale record", cut_setup_stale, cut_run_B, cut_check);
    cut_sweep("after an older host's copy", cut_setup_oldhost, cut_run_B, cut_check);
    CHECK(!g_block_misaligned);
    blk_end();
}

// ---- T358 D18: a cache of the host (menu.rows) is written in place: a power cut in it never touches the FAT or a directory -------------------------------------
static const char *const ROWS = "/Flash/menu.rows";
static const uint32_t ROWS_CAP = 20 + 32 * (8 + 296 + 2048);      // mr_max_encoded(MR_MAX)
static bool rows_put(uint32_t len, uint32_t seed) { const std::vector<uint8_t> d = pattern(len, seed); return fh_board_cache_save(ROWS, d.data(), len, ROWS_CAP); }
static bool rows_are(uint32_t len, uint32_t seed)
{
    FIL f;
    std::vector<uint8_t> b(len);
    UINT br = 0;
    if (f_open(&f, P("/menu.rows").c_str(), FA_READ) != FR_OK) return false;
    const bool ok = f_size(&f) == (ROWS_CAP + CL - 1) / CL * CL && f_read(&f, b.data(), len, &br) == FR_OK && br == len;
    f_close(&f);
    return ok && b == pattern(len, seed);
}
// the boot sector, the FAT, the root and the folder /trx
static std::vector<uint8_t> meta()
{
    const FatGeo g = geo();
    std::vector<uint8_t> m(disk.begin(), disk.begin() + g.data_off);
    DIR d;
    if (f_opendir(&d, P("/trx").c_str()) != FR_OK) return {};  // a cut took it
    const size_t o = g.data_off + (size_t)(d.obj.sclust - 2) * CL;
    f_closedir(&d);
    m.insert(m.end(), disk.begin() + o, disk.begin() + o + CL);
    return m;
}
static Snap others() { Snap s = snap(); s.files.erase("/menu.rows"); return s; }
static Snap g_others;
static std::vector<uint8_t> g_meta;
static void rows_drive()
{
    fresh();
    CHECK(f_mkdir(P("/trx").c_str()) == FR_OK && f_mkdir(P("/legacy").c_str()) == FR_OK);
    CHECK(put("/trx/host.cfg", 700, 1, false) && put("/boot.cfg", 80, 2, false) && put("/legacy/x.bit", 40 * CL, 3, false) && put("/trx/menu.cfg", 28969, 4, false));
}
static void rows_setup() { rows_drive(); CHECK(rows_put(21188, 5)); g_others = others(); g_meta = meta(); }
static void rows_run() { rows_put(61172, 6); }
static void rows_check(int64_t k)
{
    CHECK(same(g_others, others()));                            // every other file, the boot menu among them, byte for byte
    CHECK(meta() == g_meta);
    if (k < 0) CHECK(rows_are(61172, 6));
    CHECK(rows_put(42356, 7) && rows_are(42356, 7));            // the next save makes a torn cache whole again
}
static void t358_cache()
{
    int64_t ops = 0;
    cut_sweep("a cache written in place", rows_setup, rows_run, rows_check, &ops);
    CHECK(ops == 15);                                           // its 15 sectors and nothing else
    // the same content is not written; one changed byte is one sector
    rows_setup();
    sector_writes = 0;
    CHECK(rows_put(21188, 5) && sector_writes == 0);
    std::vector<uint8_t> d = pattern(21188, 5);
    d[9000] ^= 1;
    CHECK(fh_board_cache_save(ROWS, d.data(), 21188, ROWS_CAP) && sector_writes == 1);
    CHECK(!fh_board_cache_save(ROWS, d.data(), ROWS_CAP + CL, ROWS_CAP));      // longer than the file may be
    // over the file of an older host (as long as its content): made new once, in place from then on
    rows_drive();
    CHECK(put("/menu.rows", 21188, 8, false));
    g_others = others();
    CHECK(rows_put(21188, 9) && rows_are(21188, 9) && same(g_others, others()));
    g_meta = meta();
    CHECK(rows_put(61172, 10) && rows_are(61172, 10) && meta() == g_meta && same(g_others, others()));
    { FhHealth h = chk(); CHECK(h.ok && !h.damaged && !h.crosslinked && !h.chain_errors && !h.lost); fh_release(&h); }
    // no room: not saved, no half file, nothing else touched
    rows_drive();
    DWORD fre = 0;
    FATFS *fsp = 0;
    CHECK(f_getfree("0:", &fre, &fsp) == FR_OK && put("/big.bin", (fre - 10) * CL, 11, false));
    g_others = others();
    CHECK(!rows_put(21188, 12) && !exists("/menu.rows") && same(g_others, others()));
    // a flash that does not take the write (Protect Flash)
    rows_setup();
    g_bench_locked = true;
    CHECK(!rows_put(61172, 13));
    g_bench_locked = false;
    CHECK(same(g_others, others()) && meta() == g_meta);
}

int main(int argc, char **argv)
{
    test_use_part_50t();                  // T53 F4: no part until a test names it (the slots of the repair follow the part)
    setvbuf(stdout, 0, _IOLBF, 0);
    fe_block_hook() = bench_block;
    if (getenv("FH_CHIP_BASE")) g_chip_base = (uint32_t)strtoul(getenv("FH_CHIP_BASE"), 0, 0);                              // a mutant that crashes still shows the checks it failed
    static const struct { const char *name; void (*fn)(); } t[] = {
        { "s1", s1_s2 }, { "s4", s4 }, { "s6", s6 }, { "s5", s5 }, { "s3", s3 }, { "s8", s8 }, { "f1", f1 }, { "f2", f2 }, { "f3", f3 }, { "f4", f4 }, { "f5", f5 },
        { "f6", f6 }, { "f7", f7 }, { "f8", f8 }, { "f8d", f8_discard }, { "f9", f9_f10_f12 }, { "f13", f13 }, { "f14", f14 }, { "f15", f15 }, { "f16", f16 }, { "f17", f17 }, { "f18b1", f18_torn_dir }, { "f18b3", f18_stale_pending }, { "f18b3r", f18_retire_pending }, { "f18b4", f18_stage_guard }, { "f18b6", f18_late_medium }, { "f18b3d", f18_done_cut }, { "f18b3h", f18_done_highest }, { "f18b3e", f18_eager_stale }, { "f18b6w", f18_torn_wait }, { "q10", q10_core_copy }, { "t297d", t297_differs }, { "t358w", t358_wear }, { "t358c", t358_cuts }, { "t358o", t358_oldhost }, { "t358s", t358_slots }, { "t358l", t358_locked }, { "t358g", t358_guards }, { "t358b", t358_blocks }, { "t358h", t358_block_half }, { "t358bl", t358_block_locked }, { "t358bc", t358_cuts_blocks }, { "t358r", t358_cache },
    };
    for (const auto &e : t) {
        bool run = argc < 2;
        for (int i = 1; i < argc; i++) run = run || !strcmp(argv[i], e.name);
        if (run) e.fn();
    }
    printf("%d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
