// T327: the board's half of the flash drive's health. See flashhealth_board.h.
#include "flashhealth_board.h"
#include "guard.h"
#include "flashfw.h"
#include "hostfs.h"
#include "coreboot.h"
#include "fatwalk.h"
#include "filemanager.h"
#include "filesystem_fat.h"
#include "flash.h"
#include <stdio.h>
#include <string.h>

#define FH_ROOT "/Flash"

namespace {
struct FlashVol {
    Flash *fl;
    uint32_t start;
};
FlashVol g_vol;

bool flash_rd(void *ctx, uint32_t off, void *buf, uint32_t n)
{
    FlashVol *v = (FlashVol *)ctx;
    v->fl->read_linear_addr((int)(v->start + off), (int)n, buf);
    return true;
}

FileManager *fm() { return FileManager :: getFileManager(); }

void full(char *out, int max, const char *vp) { snprintf(out, (size_t)max, FH_ROOT "%s", vp); }

FIL *fil_of(File *f) { return static_cast<FileFAT *>(f)->getFIL(); }   // the flash drive is a FAT volume (fat_geometry accepted it)

// The allocation hint is a field of the volume's FATFS, reached through any open file of it: a temporary empty file.
void set_hint(uint32_t v)
{
    File *f = NULL;
    if (fm()->fopen(FH_ROOT "/.fhtmp", FA_WRITE | FA_CREATE_ALWAYS, &f) == FR_OK && f) {
        fil_of(f)->obj.fs->last_clst = v;
        fm()->fclose(f);
        fm()->delete_file(FH_ROOT "/.fhtmp");
    }
}

class FmFs : public FhFs {
public:
    bool mkdir(const char *p)
    {
        char t[FAT_PATH_MAX + 8];
        full(t, sizeof(t), p);
        FRESULT r = fm()->create_dir(t);
        return r == FR_OK || r == FR_EXIST;
    }
    bool remove(const char *p)
    {
        char t[FAT_PATH_MAX + 8];
        full(t, sizeof(t), p);
        return fm()->delete_file(t) == FR_OK;
    }
    void *open_read(const char *p)
    {
        char t[FAT_PATH_MAX + 8];
        full(t, sizeof(t), p);
        File *f = NULL;
        return fm()->fopen(t, FA_READ, &f) == FR_OK ? f : 0;
    }
    int read(void *h, void *buf, uint32_t n)
    {
        uint32_t got = 0;
        return ((File *)h)->read(buf, n, &got) == FR_OK ? (int)got : -1;
    }
    void *create(const char *p, uint32_t reserve, bool *no_run)
    {
        char t[FAT_PATH_MAX + 8];
        full(t, sizeof(t), p);
        *no_run = false;
        File *f = NULL;
        if (fm()->fopen(t, FA_WRITE | FA_CREATE_ALWAYS, &f) != FR_OK || !f) {
            return 0;
        }
        if (reserve) {
            FRESULT er = f_expand(fil_of(f), reserve, 1);       // one run, or FR_DENIED
            if (er != FR_OK) {
                fm()->fclose(f);
                fm()->delete_file(t);
                *no_run = er == FR_DENIED;
                return 0;
            }
        }
        return f;
    }
    void *open_inplace(const char *p)
    {
        char t[FAT_PATH_MAX + 8];
        full(t, sizeof(t), p);
        File *f = NULL;
        return fm()->fopen(t, FA_WRITE | FA_OPEN_EXISTING, &f) == FR_OK ? f : 0;
    }
    bool write(void *h, const void *buf, uint32_t n)
    {
        uint32_t tr = 0;
        return ((File *)h)->write(buf, n, &tr) == FR_OK && tr == n;
    }
    bool close(void *h)
    {
        bool ok = ((File *)h)->sync() == FR_OK;
        fm()->fclose((File *)h);
        return ok;
    }
    // A file object that owns the lost chain, truncated to nothing: FatFS gives the clusters back (the chain ends in an end mark and touches no file: fat_scan checked).
    bool free_chain(uint32_t first)
    {
        File *f = NULL;
        if (fm()->fopen(FH_ROOT "/.fhtmp", FA_WRITE | FA_CREATE_ALWAYS, &f) != FR_OK || !f) {
            return false;
        }
        FIL *fp = fil_of(f);
        fp->obj.sclust = first;
        fp->obj.objsize = 0x7FFFFFFF;
        fp->fptr = 0;
        fp->flag |= 0x40;                                       // FA_MODIFIED (internal to ff.c): the entry is written when it is closed
        FRESULT r = f_truncate(fp);
        fm()->fclose(f);
        fm()->delete_file(FH_ROOT "/.fhtmp");
        return r == FR_OK;
    }
    void bottom() { set_hint(0xFFFFFFFFu); }
};

FmFs g_fs;
bool g_have;
uint32_t g_app_clusters = 512;
char g_note[160];
bool g_checked;

bool open_vol()
{
    if (g_have) {
        return true;
    }
    Flash *fl = get_flash();
    t_flash_address fa;
    if (!fl) {
        return false;
    }
    memset(&fa, 0, sizeof(fa));
    fl->get_image_addresses(FLASH_ID_FLASHDRIVE, &fa);
    if (fa.id != FLASH_ID_FLASHDRIVE) {
        return false;
    }
    g_vol.fl = fl;
    g_vol.start = (uint32_t)fa.start;
    g_have = true;
    return true;
}

// D7: a backup place in DDR2: the staging area of the application and of the partial bitstream, 12 MiB.
uint8_t *const ddr2_base = (uint8_t *)STAGE_APP_ADDR;
const uint64_t ddr2_cap = (uint64_t)STAGE_APP_MAX + STAGE_PART_MAX;
}

bool fh_board_io(FhIo *io)
{
    if (!open_vol()) {
        return false;
    }
    io->rd = flash_rd;
    io->rctx = &g_vol;
    io->fs = &g_fs;
    return true;
}

FhConfig fh_board_config(void)
{
    FhConfig c = FH_DEFAULT_CONFIG;
    c.app_clusters = g_app_clusters;
    uint32_t len = 0, crc = 0;
    if (get_flash() && fw_flash_app_crc(get_flash(), &len, &crc) && len) {
        c.rec_clusters = (len + 4095) / 4096;                   // the recovery copy is the application in the flash
    }
    return c;
}

void fh_board_set_app_clusters(uint32_t clusters) { g_app_clusters = clusters >= 64 ? clusters : 512; }
uint32_t fh_board_app_clusters(void) { return g_app_clusters; }

FhSink *fh_board_sink_ddr2(void) { return new FhRamSink(ddr2_base, ddr2_cap); }

FhSink *fh_board_sink_medium(char *name, int max)
{
    FoFs *fo = hostfs_fo();
    FoStat st;
    if (fo->stat("/SD", &st) && st.dir) {
        snprintf(name, (size_t)max, "SD card");
        return fh_file_sink(fo, "/SD/flashdrive.bak", "SD card");
    }
    for (int i = 0; i < 4; i++) {
        char p[24], b[40];
        snprintf(p, sizeof(p), "/USB%d", i);
        if (fo->stat(p, &st) && st.dir) {
            snprintf(name, (size_t)max, "USB stick");
            snprintf(b, sizeof(b), "%s/flashdrive.bak", p);
            return fh_file_sink(fo, b, "USB stick");
        }
    }
    return 0;
}

const char *fh_board_note(void) { return g_note; }

static int log_progress(void *, int pct, const char *what)
{
    printf("[host] flash drive: %s %d %s\n", what, pct, "%");
    return 0;
}

void fh_board_boot_check(void)
{
    FhIo io;
    g_note[0] = 0;
    if (!fh_board_io(&io)) {
        return;
    }
    FhConfig cfg = fh_board_config();
    char name[24];
    FhSink *sink = fh_board_sink_medium(name, sizeof(name));
    FhResult r;
    bool ok = fh_ensure(io, cfg, sink, log_progress, 0, &r);
    delete sink;
    FhHealth h;
    char line[240];
    if (fh_check(io, cfg, 0, 0, &h)) {
        fh_summary(h, line, sizeof(line));
        printf("[host] %s\n", line);
        if (!ok) {
            fh_problem(h, g_note, sizeof(g_note));
            if (!g_note[0]) {
                snprintf(g_note, sizeof(g_note), "The flash drive has no room for its slots: %s", r.why);
            }
        }
    }
    fh_release(&h);
    if (r.restored) {
        printf("[host] flash drive: a rewrite that was cut was completed from its backup (%u files)\n", (unsigned)r.files);
    }
    if (r.deleted_copy || r.compacted) {
        printf("[host] flash drive: room made for the slots (core copy deleted %d, drive rewritten %d, largest run %u -> %u clusters)\n", r.deleted_copy, r.compacted,
               (unsigned)r.largest_before, (unsigned)r.largest_after);
    }
    if (!ok) {
        printf("[host] flash drive: %s\n", r.why);
    }
    g_checked = true;
}

bool fh_board_update_room(uint32_t rec_bytes)
{
    FhIo io;
    if (!fh_board_io(&io)) {
        return false;
    }
    FhConfig cfg = fh_board_config();
    if (rec_bytes) {
        cfg.rec_clusters = (rec_bytes + 4095) / 4096;
    }
    char name[24];
    FhSink *sink = fh_board_sink_medium(name, sizeof(name));
    FhResult r;
    bool ok = fh_ensure(io, cfg, sink, log_progress, 0, &r);
    delete sink;
    printf("[host] flash drive: room for the update %s (core copy deleted %d, drive rewritten %d)%s%s\n", ok ? "ok" : "NOT made", r.deleted_copy, r.compacted, ok ? "" : ": ", ok ? "" : r.why);
    return ok;
}

bool fh_board_write_slot(const char *vpath, uint32_t want_bytes, const uint8_t *data, uint32_t len, fh_wprogress_t prog, void *pctx, bool *no_run, const char **why)
{
    FhIo io;
    if (!fh_board_io(&io)) {
        *no_run = false;
        *why = "no flash drive";
        return false;
    }
    return fh_write_slot(io, vpath, want_bytes, data, len, prog, pctx, no_run, why);
}

File *fh_board_open_slot(const char *path, uint32_t len, uint32_t at)
{
    File *f = NULL;
    if (fm()->fopen(path, FA_WRITE | FA_OPEN_EXISTING, &f) != FR_OK || !f) {
        return 0;
    }
    FIL *fp = fil_of(f);
    if (len && len != f_size(fp)) {
        bool shrink = len < f_size(fp);
        if (f_lseek(fp, len) != FR_OK || (shrink && f_truncate(fp) != FR_OK) || f_size(fp) != len) {
            fm()->fclose(f);
            return 0;
        }
    }
    f_lseek(fp, at);
    return f;
}
