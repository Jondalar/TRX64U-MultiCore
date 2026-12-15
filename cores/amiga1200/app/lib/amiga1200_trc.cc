// T317 P1 (#232): the application's side of the Amiga 1200 measurement core's IDE trace (debug build only; the branch is never merged as is).
//
// The gateware (cores/amiga1200/rtl/amiga_trc.v) keeps a ring of 72-bit records on register page 2: 2000-2003 "T232", 2004 status (b0 a record is there,
// b1 records were lost since the last clear), 2005 (write) clears that, 2010-2018 the oldest record (byte 0 = bits 71:64, 0 = empty; the read of 2018 takes it), 2020-2023 the microsecond counter (the
// read of 2020 latches), 2030-2033 an event's argument and 2034 its code (the write of the code queues the event, the gateware stamps it as record 32 + code; an event the
// full queue refuses counts as lost).
// This file drains the ring into a heap buffer, adds the application's events and writes the buffer as a1200trc-NNN.trc, the file
// cores/amiga1200/tools/a1200trc.py reads. Without page 2 (every release bitstream) nothing is installed.
#include "amiga1200_trc.h"
#include "amiga1200_regs.h"
#include "io.h"
#include "desc.h"
#include "engines.h"
#include "sectors.h"
#include "fsif.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#if defined(__has_include)
#if __has_include("ff.h")
#include "fastseek_api.h"
#endif
#endif
#if defined(FF_USE_FASTSEEK) && FF_USE_FASTSEEK
#define A12TRC_FS 1
// the base's and the fast seek library's (fastseek_exports.cc, fm_fs.cc): weak, so a link without them installs no wrapper
const FastSeekApi *fastseek_table(void) __attribute__((weak));
void fm_fs_set_fastseek(const FastSeekApi *api) __attribute__((weak));
#else
#define A12TRC_FS 0
#endif
int diag_log_tail(char *out, int max) __attribute__((weak));   // the console's tail (diag.cc)
#if defined(__APPLE__)
// The native builds on the Mac (the render bench, tools/menusim, the units): diag.cc, fm_fs.cc and the fast seek library are not in them, and Mach-O
// links no weak reference that nothing defines. So the weak definitions are here; a strong one (test_a12trc.cc's) wins. The board's build (ELF) keeps
// the weak references above.
__attribute__((weak)) int diag_log_tail(char *, int) { return 0; }
#if A12TRC_FS
__attribute__((weak)) const FastSeekApi *fastseek_table(void) { return 0; }
__attribute__((weak)) void fm_fs_set_fastseek(const FastSeekApi *) { }
#endif
#endif

enum { TRC_ID = 0x2000, TRC_STATUS = 0x2004, TRC_LCLR = 0x2005, TRC_REC = 0x2010, TRC_US = 0x2020, TRC_ARG = 0x2030, TRC_CODE = 0x2034 };
enum { EV_SVC = 1, EV_LBA, EV_STAGED_BE, EV_STAGED_LE, EV_DONE_WR, EV_MOUNT_BEGIN, EV_MOUNT_END, EV_CTRL, EV_LINKMAP, EV_SLOW, EV_ALIVE, EV_FILE, EV_START };
enum { R1_POST = 1, R2_QUIET = 2, R3_TASK = 3, R4_RESET = 4 };
enum { TY_ACC = 1, TY_DSUM = 3, TY_POST = 5, TY_DONE = 6, TY_MACH = 7 };

static const uint32_t CAP = 65536;                 // records in the buffer: 1 MiB
static const uint32_t CAP1 = CAP / 4;              // the first part: kept from the last reset
static const uint32_t CAP2 = CAP - CAP1;           // the circular part
static const uint32_t HDR = 32;
static const uint32_t TEXT = 16384;                // the console's tail at the end of the file
static const uint32_t MACH_RESET = (1u << 7) | (1u << 6) | (1u << 4) | (1u << 3) | (1u << 2);   // Minimig reset, sys_rst, reset_req, keyboard reset, CPU reset out
static const uint32_t MACH_HELD = (1u << 5) | (1u << 1) | (1u << 0);                            // CTRL hold, pause, paused: the machine does not run
static const uint32_t R1_US = 5000000, R2_US = 15000000, R2_WINDOW_US = 180000000, R4_MIN_US = 2000000, SLOW_US = 2000;
static const uint32_t AUTO_MAX = 20;               // R1, R2 and R4 write at most this many files in one run of the app; R3 (the person's task) is not counted
static const uint64_t FREE_FLOOR = 64ull << 20;    // a file is written only when this much stays free on its medium after it

namespace {                                        // the wrapper's class and the state are this file's alone

class A12TrcIo;

struct Trc {
    CoreCtx *c;
    CoreIo *hw;                                    // the io below the wrapper: every page-2 access goes here
    A12TrcIo *wrap;
    uint8_t *mem;                                  // [HDR header][CAP1 first part][CAP2 circular part][TEXT]
    uint32_t nfirst, chead, cn, seq;
    bool in_reset, held;
    uint32_t held_since, held_acc;                 // the time the machine was held, so R1 and R2 count running time only
    uint32_t boot_act, gayle_act, post_act;        // on the running clock
    bool post_open, post_filed, boot_filed, r2_filed, begun;
    uint8_t post_tag;                              // the open POST's tag: only the DONE with this tag closes it (a late DONE of an earlier request does not)
    uint32_t last_alive_ms, start_ms, next_no;
    uint32_t auto_files;                           // the files R1, R2 and R4 wrote in this run (AUTO_MAX)
    bool cap_told;
    bool wclear;                                   // write_in cleared the lost flag (boot_restart after an R4 file)
};

}

static Trc *g_trc;

static void ev(uint8_t code, uint32_t arg)
{
    CoreIo *io = g_trc->hw;
    for (int i = 0; i < 4; i++) {
        io->wr(TRC_ARG + i, (uint8_t)(arg >> (8 * i)));
    }
    io->wr(TRC_CODE, (uint8_t)(code & 31));
}

static uint32_t us_now(void)
{
    CoreIo *io = g_trc->hw;
    uint32_t v = io->rd(TRC_US);                   // latches the other three
    for (int i = 1; i < 4; i++) {
        v |= (uint32_t)io->rd(TRC_US + i) << (8 * i);
    }
    return v;
}

// the trace's data checksum over the 256 words of a sector: rotl1 over 23 bits plus the word, from 0 (amiga_trc.v DSUM); word = byte 2i high or low
static uint32_t ck_words(const uint8_t *b, bool le)
{
    uint32_t ck = 0;
    for (int i = 0; i < 256; i++) {
        uint32_t w = le ? ((uint32_t)b[2 * i + 1] << 8 | b[2 * i]) : ((uint32_t)b[2 * i] << 8 | b[2 * i + 1]);
        ck = ((((ck << 1) | (ck >> 22)) & 0x7FFFFF) + w) & 0x7FFFFF;
    }
    return ck;
}

// ---- the CoreIo wrapper: the mailbox service (sectors.cc serve_one), the mount registers and CTRL, as events ------------------------------------
namespace {
class A12TrcIo : public CoreIo {
public:
    CoreIo *in;
    const SectorMediaSpec *s;
    bool svc_open = false;
    uint8_t svc_st = 0, lba_got = 0;
    uint32_t svc_lba = 0;
    A12TrcIo(CoreIo *inner, const SectorMediaSpec *spec) : in(inner), s(spec) { }

    uint8_t rd(uint32_t reg)
    {
        uint8_t v = in->rd(reg);
        if (!s) {
            return v;
        }
        if (reg == s->mbox_status) {
            if (v & 1) {                           // a pending request: the service starts
                svc_open = true;
                svc_st = v;
                svc_lba = 0;
                lba_got = 0;
                ev(EV_SVC, v);
            }
        } else if (svc_open && reg >= s->mbox_lba && reg < s->mbox_lba + 4u && !(lba_got & (1u << (reg - s->mbox_lba)))) {
            svc_lba |= (uint32_t)v << (8 * (reg - s->mbox_lba));
            lba_got |= (uint8_t)(1u << (reg - s->mbox_lba));
            if (lba_got == 15) {
                ev(EV_LBA, svc_lba);
            }
        }
        return v;
    }
    void wr(uint32_t reg, uint8_t v)
    {
        int mu = -1;
        bool size0 = false;
        if (s) {
            for (int u = 0; u < s->nunits; u++) {
                uint32_t m = s->mount_reg + (uint32_t)s->mount_step * u;
                if (reg == m) {
                    mu = u;
                } else if (reg == m + 4) {
                    mu = u;
                    size0 = true;
                }
            }
        }
        if (mu >= 0 && size0) {
            ev(EV_MOUNT_BEGIN, (uint32_t)mu);
        }
        in->wr(reg, v);
        if (s && reg == s->mbox_done) {
            ev(EV_DONE_WR, (svc_lba & 0xFFFFFF) << 8 | v);
            svc_open = false;
        } else if (mu >= 0 && !size0) {
            ev(EV_MOUNT_END, (uint32_t)mu | (uint32_t)(v & 1) << 8);
        } else if (reg == AM_CTRL) {
            ev(EV_CTRL, v);
        }
    }
    void ddr_write(uint32_t off, const void *p, uint32_t n)
    {
        in->ddr_write(off, p, n);
        if (s && svc_open && !(svc_st & 2) && off == s->stage_off && n == SEC_BYTES) {   // the read's sector is staged
            ev(EV_STAGED_BE, ck_words((const uint8_t *)p, false));
            ev(EV_STAGED_LE, ck_words((const uint8_t *)p, true));
        }
    }
    // everything else goes through unchanged
    void ddr_read(uint32_t off, void *p, uint32_t n) { in->ddr_read(off, p, n); }
    void rom_write(uint32_t off, const void *p, uint32_t n) { in->rom_write(off, p, n); }
    void rom_read(uint32_t off, void *p, uint32_t n) { in->rom_read(off, p, n); }
    void ram_write(uint32_t addr, const void *p, uint32_t n) { in->ram_write(addr, p, n); }
    void ram_read(uint32_t addr, void *p, uint32_t n) { in->ram_read(addr, p, n); }
    void ram_memonly(bool on) { in->ram_memonly(on); }
    uint8_t bling_flags() { return in->bling_flags(); }
    void bling_lock_off(bool on) { in->bling_lock_off(on); }
    void palette(uint8_t i, uint8_t r, uint8_t g, uint8_t b) { in->palette(i, r, g, b); }
    void video_format(uint8_t v) { in->video_format(v); }
    bool drv_present() { return in->drv_present(); }
    uint8_t drv_rd(uint32_t off) { return in->drv_rd(off); }
    void drv_wr(uint32_t off, uint8_t v) { in->drv_wr(off, v); }
    void ddr_abs_write(uint32_t addr, const void *p, uint32_t n) { in->ddr_abs_write(addr, p, n); }
    void ddr_abs_read(uint32_t addr, void *p, uint32_t n) { in->ddr_abs_read(addr, p, n); }
    uint8_t *drv_buffer(uint32_t bytes, uint32_t *phys) { return in->drv_buffer(bytes, phys); }
    uint8_t cart_rd(uint32_t reg) { return in->cart_rd(reg); }
    void cart_wr(uint32_t reg, uint8_t v) { in->cart_wr(reg, v); }
    void bus_wr(uint32_t off, uint8_t v) { in->bus_wr(off, v); }
    uint8_t bus_rd(uint32_t off) { return in->bus_rd(off); }
    void eeprom_read(uint32_t off, void *p, uint32_t n) { in->eeprom_read(off, p, n); }
    void eeprom_write(uint32_t off, const void *p, uint32_t n) { in->eeprom_write(off, p, n); }
    void case_led_select(uint8_t v) { in->case_led_select(v); }
    void master_volume(uint8_t v) { in->master_volume(v); }
    void master_tone(uint8_t v) { in->master_tone(v); }
    void hotkey_regs(const uint8_t r[11]) { in->hotkey_regs(r); }
    void matrix_keys(const uint8_t m[8]) { in->matrix_keys(m); }
    void joy_lines(int port, uint8_t pressed) { in->joy_lines(port, pressed); }
    bool keys_read(uint8_t m[8], bool *restore) { return in->keys_read(m, restore); }
    bool read32(uint32_t addr, uint32_t *v) { return in->read32(addr, v); }
    void stop(bool on) { in->stop(on); }
    void mode_reset(bool on) { in->mode_reset(on); }
    uint32_t now_ms() { return in->now_ms(); }
    void delay_ms(uint32_t ms) { in->delay_ms(ms); }
    void delay_us(uint32_t us) { in->delay_us(us); }
    bool wall_time(uint8_t t[6]) { return in->wall_time(t); }
};
}

// ---- the FastSeek wrapper: a link map built inside an access (LINKMAP) and an access above 2 ms (SLOW) -------------------------------------------
#if A12TRC_FS
static const FastSeekApi *g_fs_in;
static FastSeekApi g_fs_wrap;
static void fsw_access(void *st, FIL *fp, uint64_t off, uint32_t len, bool write, const char *name)
{
    uint32_t live0 = g_fs_in->maps_live(), t0 = us_now();
    g_fs_in->access(st, fp, off, len, write, name);
    uint32_t dt = us_now() - t0;
    if (g_fs_in->maps_live() > live0) {
        ev(EV_LINKMAP, dt);
    }
    if (dt > SLOW_US) {
        ev(EV_SLOW, dt);
    }
}
static void fs_install(void)
{
    if (g_fs_in || !fastseek_table || !fm_fs_set_fastseek || !fastseek_table()) {
        return;
    }
    g_fs_in = fastseek_table();
    g_fs_wrap = *g_fs_in;
    g_fs_wrap.access = fsw_access;
    fm_fs_set_fastseek(&g_fs_wrap);
}
#else
static void fs_install(void) { }
#endif

// ---- the buffer ---------------------------------------------------------------------------------------------------------------------------------
static uint32_t act(uint32_t t)                    // the running clock: the trace's time without the time the machine was held
{
    return g_trc->held ? g_trc->held_since - g_trc->held_acc : t - g_trc->held_acc;
}

static uint8_t *slot(uint32_t i) { return g_trc->mem + HDR + (size_t)i * 16; }

static void put32(uint8_t *p, uint32_t v)
{
    for (int i = 0; i < 4; i++) {
        p[i] = (uint8_t)(v >> (8 * i));
    }
}

static bool hd0_mounted(CoreCtx *c)
{
    return c->eng && c->eng->sec.unit[0].mounted;
}

// The folder of HD0's image (the medium the person can take out), else /SD/debug.
static void trc_dir(CoreCtx *c, char *dir, int n)
{
    const SecUnit *h = c->eng ? &c->eng->sec.unit[0] : 0;
    const char *sl = h && h->mounted && !h->folder ? strrchr(h->spec, '/') : 0;
    if (sl && sl > h->spec && sl - h->spec < n) {
        memcpy(dir, h->spec, (size_t)(sl - h->spec));
        dir[sl - h->spec] = 0;
    } else {
        snprintf(dir, (size_t)n, "/SD/debug");
    }
}

enum { WR_OK, WR_IO, WR_FULL };

static int write_in(const char *dir, int reason, char *path, int pathlen)
{
    Trc &t = *g_trc;
    CoreFs *fs = t.c->fs;
    uint64_t fr, need = HDR + (uint64_t)(t.nfirst + t.cn) * 16 + TEXT;
    if (fs->free_bytes(dir, &fr) && fr < need + FREE_FLOOR) {      // a medium that cannot tell its free space is written
        return WR_FULL;
    }
    uint64_t sz;
    bool isdir;
    for (int k = 0; k < 1000; k++, t.next_no++) {
        snprintf(path, (size_t)pathlen, "%s/a1200trc-%03u.trc", dir, (unsigned)(t.next_no % 1000));
        if (!fs->stat(path, &sz, &isdir)) {
            break;
        }
    }
    uint8_t *h = t.mem;
    memcpy(h, "A12TRC\x01\x00", 8);
    put32(h + 8, HDR);
    put32(h + 12, t.nfirst + t.cn);
    put32(h + 16, (uint32_t)reason);
    put32(h + 20, us_now());
    put32(h + 24, (t.hw->rd(TRC_STATUS) & 2) ? 1 : 0);
    t.hw->wr(TRC_LCLR, 1);                         // the next file says only what was lost after this one's flag was read
    t.wclear = true;
    put32(h + 28, t.nfirst);
    if (!fs->save(path, h, HDR + t.nfirst * 16)) {
        return WR_IO;
    }
    t.next_no++;
    CoreFile *f = fs->open(path, true);
    if (!f) {
        return WR_IO;
    }
    uint64_t off = HDR + (uint64_t)t.nfirst * 16;
    bool ok = true;
    uint32_t old = t.cn < CAP2 ? 0 : t.chead;      // the circular part, oldest first
    uint32_t a = t.cn < CAP2 ? t.cn : CAP2 - t.chead;
    if (a) {
        ok = ok && f->write(off, slot(CAP1 + old), a * 16);
        off += (uint64_t)a * 16;
    }
    if (ok && t.cn == CAP2 && t.chead) {
        ok = f->write(off, slot(CAP1), t.chead * 16);
        off += (uint64_t)t.chead * 16;
    }
    int tn = diag_log_tail ? diag_log_tail((char *)slot(CAP), (int)TEXT) : 0;
    if (ok && tn > 0) {
        ok = f->write(off, slot(CAP), (uint32_t)tn);
    }
    ok = f->sync() && ok;
    fs->close(f);
    return ok ? WR_OK : WR_IO;
}

static bool trc_write(int reason, char *msg, int msglen)
{
    Trc &t = *g_trc;
    CoreCtx *c = t.c;
    char line[200];
    t.boot_filed = true;
    if (reason != R3_TASK && t.auto_files >= AUTO_MAX) {           // files must not pile up on the tester's medium (a reset after each boot)
        snprintf(line, sizeof(line), "IDE trace: %u automatic files saved, no more; Save IDE trace still saves", (unsigned)AUTO_MAX);
        if (!t.cap_told) {
            t.cap_told = true;
            printf("[a1200trc] R%d: %s\n", reason, line);
            snprintf(c->notice, sizeof(c->notice), "%s", line);
            c->notice_pending = true;
        }
        return false;
    }
    ev(EV_FILE, (uint32_t)reason);
    char dir[200], path[FS_PATH_MAX];
    trc_dir(c, dir, sizeof(dir));
    bool fallback = !strcmp(dir, "/SD/debug");
    if (fallback && c->fs) {
        c->fs->mkdir(dir);
    }
    int rc = c->fs ? write_in(dir, reason, path, sizeof(path)) : WR_IO;
    if (rc != WR_OK && c->fs && !fallback) {       // HD0's medium refused the file or is full: the SD card
        c->fs->mkdir("/SD/debug");
        rc = write_in("/SD/debug", reason, path, sizeof(path));
    }
    if (rc == WR_OK && reason != R3_TASK) {
        t.auto_files++;
    }
    if (rc == WR_OK) {
        snprintf(line, sizeof(line), "IDE trace saved: %s", path);
    } else if (rc == WR_FULL) {
        snprintf(line, sizeof(line), "IDE trace: not saved, less than %u MiB would stay free", (unsigned)(FREE_FLOOR >> 20));
    } else {
        snprintf(line, sizeof(line), "IDE trace: the file could not be written");
    }
    printf("[a1200trc] R%d: %s (%u records, %u of them kept from the reset)\n", reason, line, (unsigned)(t.nfirst + t.cn), (unsigned)t.nfirst);
    snprintf(c->notice, sizeof(c->notice), "%s", line);
    c->notice_pending = true;
    if (msg && msglen > 0) {
        snprintf(msg, (size_t)msglen, "%s", line);
    }
    return rc == WR_OK;
}

// A new boot. clear: the gateware's lost flag is an old overflow, not this boot's. Not right after the R4 file: write_in cleared it before the write,
// and what the ring lost while the file was written (1-2 s without a drain) are this boot's first records (the reset's record was taken before).
static void boot_restart(uint32_t at, bool clear)
{
    Trc &t = *g_trc;
    t.nfirst = t.chead = t.cn = 0;
    if (clear) {
        t.hw->wr(TRC_LCLR, 1);
    }
    t.boot_act = t.gayle_act = at;
    t.boot_filed = t.r2_filed = false;
}

// One record of the ring: the boot, the request and the Gayle clocks, R4, then into the buffer.
static void take(const uint8_t b[9])
{
    Trc &t = *g_trc;
    uint32_t ty = b[0] >> 2;
    uint32_t tm = (uint32_t)(b[0] & 3) << 30 | (uint32_t)b[1] << 22 | (uint32_t)b[2] << 14 | (uint32_t)b[3] << 6 | (uint32_t)(b[4] >> 2);
    uint32_t pl = (uint32_t)b[5] << 24 | (uint32_t)b[6] << 16 | (uint32_t)b[7] << 8 | b[8];
    if (ty == TY_MACH) {
        uint32_t m = pl & 0x1FF;
        bool rst = (m & MACH_RESET) != 0, h = (m & MACH_HELD) != 0;
        if (h && !t.held) {
            t.held_since = tm;
            t.held = true;
        } else if (!h && t.held) {
            t.held_acc += tm - t.held_since;
            t.held = false;
        }
        if (rst && !t.in_reset) {                  // a reset: the boot before ends here
            t.wclear = false;
            if (!t.boot_filed && t.nfirst + t.cn > 0 && act(tm) - t.boot_act >= R4_MIN_US) {
                trc_write(R4_RESET, 0, 0);
            }
            boot_restart(act(tm), !t.wclear);
        }
        t.in_reset = rst;
    } else if (ty == TY_POST || ty == TY_DONE) {
        uint8_t tag = (uint8_t)((b[4] & 3) << 2 | b[5] >> 6);   // payload[33:30] in both (amiga_trc.v POST, DONE)
        if (ty == TY_POST) {
            t.post_open = true;
            t.post_filed = false;
            t.post_act = act(tm);
            t.post_tag = tag;
        } else if (tag == t.post_tag) {
            t.post_open = false;
        }
    } else if (ty >= TY_ACC && ty <= TY_DSUM) {
        t.gayle_act = act(tm);
    }
    uint8_t *p;
    if (t.nfirst < CAP1) {
        p = slot(t.nfirst++);
    } else {
        p = slot(CAP1 + t.chead);
        t.chead = (t.chead + 1) % CAP2;
        if (t.cn < CAP2) {
            t.cn++;
        }
    }
    memcpy(p, b, 9);
    p[9] = p[10] = p[11] = 0;
    put32(p + 12, t.seq++);
}

static void trc_drain(void)
{
    CoreIo *io = g_trc->hw;
    for (int n = 0; n < 8192; n++) {               // the ring holds 1024: a bound, so a source that never stops cannot hold the poll
        uint8_t b[9];
        b[0] = io->rd(TRC_REC);
        if (!b[0]) {
            break;
        }
        for (int k = 1; k < 9; k++) {
            b[k] = io->rd(TRC_REC + k);            // the read of 2018 takes the record
        }
        take(b);
    }
}

void a12trc_init(CoreCtx *c)
{
    if (!g_trc) {                                  // page 2 of a bitstream without the trace reads 0 (amiga_regs acknowledges every page)
        char id[4];
        for (int i = 0; i < 4; i++) {
            id[i] = (char)c->io->rd(TRC_ID + i);
        }
        if (memcmp(id, "T232", 4)) {
            return;                                // a bitstream without the trace: nothing is installed
        }
        Trc *t = (Trc *)calloc(1, sizeof(Trc));
        uint8_t *mem = (uint8_t *)malloc(HDR + (size_t)CAP * 16 + TEXT);
        if (!t || !mem) {
            free(t);
            free(mem);
            printf("[a1200trc] no memory for the trace buffer (%u bytes): the trace is off\n", (unsigned)(HDR + CAP * 16 + TEXT));
            return;
        }
        t->mem = mem;
        g_trc = t;
        printf("[a1200trc] the IDE trace is on: %u records (%u kept from a reset), files beside HD0's image\n", (unsigned)CAP, (unsigned)CAP1);
    }
    if (!g_trc) {
        return;
    }
    Trc &t = *g_trc;
    t.c = c;
    if (!t.wrap) {
        t.wrap = new A12TrcIo(c->io, c->desc ? c->desc->sector_media : 0);
    }
    if (c->io != t.wrap) {                         // the io the base gave this context, under the wrapper
        t.wrap->in = c->io;
        t.hw = c->io;
        c->io = t.wrap;
    }
    fs_install();
    if (!t.begun) {                                // the first boot starts here
        t.begun = true;
        t.start_ms = c->io->now_ms();
        t.last_alive_ms = t.start_ms;
        boot_restart(act(us_now()), true);
    }
    ev(EV_START, 0);
}

void a12trc_poll(CoreCtx *c)
{
    if (!g_trc) {
        return;
    }
    Trc &t = *g_trc;
    t.c = c;
    trc_drain();
    uint32_t ms = c->io->now_ms();
    if (ms - t.last_alive_ms >= 1000) {
        t.last_alive_ms += 1000 * ((ms - t.last_alive_ms) / 1000);
        ev(EV_ALIVE, (ms - t.start_ms) / 1000);
    }
    uint32_t now = act(us_now());
    if (t.post_open && !t.post_filed && now - t.post_act >= R1_US) {
        t.post_filed = true;
        trc_write(R1_POST, 0, 0);
    }
    if (!t.r2_filed && hd0_mounted(c) && t.gayle_act - t.boot_act < R2_WINDOW_US && now - t.gayle_act >= R2_US) {
        t.r2_filed = true;
        trc_write(R2_QUIET, 0, 0);
    }
}

static int op_trace_save(CoreCtx *c, const OpArgs &, OpOut &o)
{
    if (!g_trc) {
        snprintf(o.msg, (size_t)o.msglen, "This bitstream has no IDE trace");
        return OPE_FAILED;
    }
    g_trc->c = c;
    trc_drain();
    return trc_write(R3_TASK, o.msg, o.msglen) ? OPE_OK : OPE_FAILED;
}

void a12trc_register(OpRegistry &r)
{
    r.add_op("amiga.trace_save", 0, 0, op_trace_save);
}
