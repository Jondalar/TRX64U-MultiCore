// The Atari 2600 descriptor. No system ROM. A .a26 or .bin is the raw image; a .zip holds one or more of those.
// The image is written into the 32 KiB cart RAM while the machine is held, then the size, then the machine is released.
// The picture is the frame buffer the writer fills (160 x 342 RGB565, four buffers).
#include "hk_defaults.h"
#include "ctx.h"
#include "memops.h"
#include "boot.h"
#include "engines.h"
#include "a2600_regs.h"
#include "a2600_zip.h"
#include "cores.h"
#include "ops_glue.h"
#include "video.h"
#include "videomode.h"
#include "regset.h"
#include "hotkeys.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

struct A2600State {
    char name[56];
    char path[FS_PATH_MAX];
    A2600Member mem[A2600_MEMBERS];
    int nmem;
    char list[A2600_MEMBERS * 64];
};

static A2600State *a2600_state(CoreCtx *c)
{
    if (!c->state) {
        c->state = new A2600State();
        memset(c->state, 0, sizeof(A2600State));
    }
    return (A2600State *)c->state;
}

static int a2600_init(CoreCtx *c, char *, int)
{
    c->io->wr(A2600_CTRL, A2600_CTRL_HOLD);
    c->io->mode_reset(true);
    return 0;
}

static int a2600_release(CoreCtx *c, char *, int)
{
    c->io->wr(A2600_CTRL, 0);
    c->io->mode_reset(false);
    return 0;
}

static bool ext_is(const char *path, const char *ext)
{
    const char *base = strrchr(path, '/');
    base = base ? base + 1 : path;
    const char *dot = strrchr(base, '.');
    return dot && !strcasecmp(dot, ext);
}

static const char *base_name(const char *path)
{
    const char *s = strrchr(path, '/');
    return s ? s + 1 : path;
}

// Writes an image that is already known to fit. The machine is held first, so a failed read never reaches it.
static int load_image(CoreCtx *c, const uint8_t *image, uint32_t n, const char *shown, const char *path, char *msg, int msglen)
{
    A2600State *st = a2600_state(c);
    a2600_init(c, msg, msglen);
    c->program_loaded = false;
    st->path[0] = 0;
    st->nmem = 0;
    c->io->delay_ms(2);
    c->io->wr(A2600_CART_ADDR, 0);
    c->io->wr(A2600_CART_ADDR + 1, 0);
    for (uint32_t i = 0; i < n; i++) c->io->wr(A2600_CART_DATA, image[i]);
    c->io->wr(A2600_CART_SIZE, (uint8_t)n);
    c->io->wr(A2600_CART_SIZE + 1, (uint8_t)(n >> 8));
    c->io->wr(A2600_CART_SIZE + 2, (uint8_t)(n >> 16));
    fs_short_name(st->name, sizeof(st->name), shown);
    snprintf(st->path, sizeof(st->path), "%s", path);
    c->program_loaded = true;
    mount_notify(c, 0);
    printf("[a2600] %s: %u bytes\n", st->name, (unsigned)n);
    return boot_finish(c, msg, msglen);
}

static int load_bytes(CoreCtx *c, const uint8_t *image, uint32_t n, const char *shown, const char *path, char *msg, int msglen)
{
    if (n == 0 || n > A2600_CART_MAX) {
        snprintf(msg, msglen, "the image is empty or larger than 32 KiB");
        return 1;
    }
    return load_image(c, image, n, shown, path, msg, msglen);
}

static int load_member(CoreCtx *c, CoreFile *f, const A2600Member *m, const char *path, char *msg, int msglen)
{
    uint8_t *image = new uint8_t[m->raw ? m->raw : 1];
    uint32_t got = 0;
    int rc = a2600_zip_load(f, m, image, &got, msg, msglen);
    if (!rc) rc = load_bytes(c, image, got, m->name, path, msg, msglen);
    delete[] image;
    return rc;
}

static int a2600_run(CoreCtx *c, const char *path, char *msg, int msglen)
{
    A2600State *st = a2600_state(c);
    MediaLoading loading(c);
    CoreFile *f = c->fs->open(path, false);
    if (!f) {
        snprintf(msg, msglen, "cannot open %s", path);
        return 1;
    }
    if (ext_is(path, ".zip")) {
        int n = 0;
        int rc = a2600_zip_list(f, st->mem, &n, msg, msglen);
        if (rc) { c->fs->close(f); return 1; }
        st->nmem = n;
        if (n == 0) {
            c->fs->close(f);
            snprintf(msg, msglen, "the zip has no .a26 or .bin image");
            return 1;
        }
        if (n == 1) {
            rc = load_member(c, f, &st->mem[0], path, msg, msglen);
            c->fs->close(f);
            return rc;
        }
        c->fs->close(f);
        snprintf(st->path, sizeof(st->path), "%s", path);
        ops_ask_list(c, "a2600.pick", 1, "Cartridge", "a2600.zip.members");
        return 0;
    }
    uint64_t sz = f->size();
    if (sz == 0 || sz > A2600_CART_MAX) {
        c->fs->close(f);
        snprintf(msg, msglen, "the image is empty or larger than 32 KiB");
        return 1;
    }
    uint32_t n = (uint32_t)sz;
    uint8_t *image = new uint8_t[n];
    bool ok = f->read(0, image, n);
    c->fs->close(f);
    int rc = 1;
    if (!ok) snprintf(msg, msglen, "cannot read %s", path);
    else rc = load_bytes(c, image, n, base_name(path), path, msg, msglen);
    delete[] image;
    return rc;
}

static int a2600_pick(CoreCtx *c, const char *answer, char *msg, int msglen)
{
    A2600State *st = a2600_state(c);
    char *end = 0;
    long idx = answer ? strtol(answer, &end, 10) : -1;
    if (!answer || end == answer || *end || idx < 0 || idx >= st->nmem || !st->path[0]) {
        snprintf(msg, msglen, "that is not one of the cartridges in the zip");
        return 1;
    }
    MediaLoading loading(c);
    CoreFile *f = c->fs->open(st->path, false);
    if (!f) {
        snprintf(msg, msglen, "cannot open %s", st->path);
        return 1;
    }
    A2600Member chosen = st->mem[idx];
    int rc = load_member(c, f, &chosen, st->path, msg, msglen);
    c->fs->close(f);
    return rc;
}

static int op_run(CoreCtx *c, const OpArgs &a, OpOut &o) { return a2600_run(c, a.s(0), o.msg, o.msglen) ? OPE_FAILED : OPE_OK; }
static const ArgSpec run_args[] = { ARG_PATH("path") };
static int op_pick(CoreCtx *c, const OpArgs &a, OpOut &o) { return a2600_pick(c, a.s(1), o.msg, o.msglen) ? OPE_FAILED : OPE_OK; }
static const ArgSpec pick_args[] = { ARG_INT("phase", 0, 9), ARG_STRING("answer", 8) };

// Color and the two difficulty switches stay where they are put. Reset and Select are the
// console's momentary switches: the task writes a request and closes the menu, and the
// gateware holds the switch down for 200 ms once the machine clock runs again.
static const char *const color_names[] = { "Color", "Black and white" };
static const char *const diff_names[] = { "A", "B" };
static const uint8_t sw_hi[] = { 1, 0 };
static const RegBind b_color = { A2600_SW_TOGGLES, 0, 0x01, sw_hi };
static const RegBind b_diffl = { A2600_SW_TOGGLES, 1, 0x01, sw_hi };
static const RegBind b_diffr = { A2600_SW_TOGGLES, 2, 0x01, sw_hi };
static const char *const joy_names[] = { "Normal", "Swapped" };
static const RegBind b_joy = { A2600_JOY_SWAP, 0, 0x01, 0 };
static const char *const ctl_names[] = { "Joystick", "Paddles" };
static const RegBind b_ctl = { A2600_PADDLE, 0, 0x01, 0 };
static const Setting settings[] = {
    { "Color", color_names, 2, 0, WHEN_LIVE, 0, &b_color },
    { "Left difficulty", diff_names, 2, 0, WHEN_LIVE, 0, &b_diffl },
    { "Right difficulty", diff_names, 2, 0, WHEN_LIVE, 0, &b_diffr },
    { "Joystick ports", joy_names, 2, 0, WHEN_LIVE, 0, &b_joy, 0, "input" },
    { "Controllers", ctl_names, 2, 0, WHEN_LIVE, 0, &b_ctl },
};

static int op_console_reset(CoreCtx *c, const OpArgs &, OpOut &)
{
    if (c->io) c->io->wr(A2600_SW_PULSE, 0x01);
    return OPE_OK;
}
static int op_console_select(CoreCtx *c, const OpArgs &, OpOut &)
{
    if (c->io) c->io->wr(A2600_SW_PULSE, 0x02);
    return OPE_OK;
}

// A key during play flips a toggle and keeps the menu's value in step, so the next change of another
// switch does not write the old position back.
static int flip_setting(CoreCtx *c, const char *key, OpOut &o)
{
    int i = c->settings ? c->settings->find(key) : -1;
    if (i < 0 || !c->io) {
        snprintf(o.msg, o.msglen, "No %s switch", key);
        return OPE_FAILED;
    }
    int n = c->desc->settings[i].nvalues;
    int v = n > 0 ? (c->settings->value(i) + 1) % n : 0;
    c->settings->set(i, v);
    regset_apply_setting(c, i);
    snprintf(o.msg, o.msglen, "%s: %s", key, c->desc->settings[i].values[v]);
    printf("[a2600] %s\n", o.msg);
    return OPE_OK;
}
static int op_toggle_color(CoreCtx *c, const OpArgs &, OpOut &o) { return flip_setting(c, "Color", o); }
static int op_toggle_left(CoreCtx *c, const OpArgs &, OpOut &o) { return flip_setting(c, "Left difficulty", o); }
static int op_toggle_right(CoreCtx *c, const OpArgs &, OpOut &o) { return flip_setting(c, "Right difficulty", o); }

// Home. "Reset" is the cold restart (Ctrl+R). Game reset and Game select are the console switches.
static const Task tasks[] = {
    { "Game reset", "a2600.console_reset", 0, 0, true },
    { "Game select", "a2600.console_select", 0, 0, true },
    { "Reset", "machine.cold_reset", 0, 0, true },
};

static const OpBind run_bind[] = { B_FILE("path") };
static const FileAction actions[] = { { "Run", "a2600.run", run_bind, 1, true } };
static const FileType filetypes[] = { { ".a26", actions, 1 }, { ".bin", actions, 1 }, { ".zip", actions, 1 } };

static const char *cart_name(CoreCtx *c)
{
    A2600State *st = a2600_state(c);
    return c->program_loaded ? st->name : 0;
}
static const MediaSlot media[] = { { "Cartridge", "a2600.cartridge.image", 0, 0, 0, 0, ".a26,.bin,.zip", "Run", 0, 0 } };

static const char *const slot_names[] = { "Cartridge" };
static const char *slot_spec(CoreCtx *c, int)
{
    A2600State *st = a2600_state(c);
    return c->program_loaded && st->path[0] ? st->path : 0;
}
static int slot_mount(CoreCtx *c, int, const char *spec, char *msg, int msglen)
{
    return a2600_run(c, spec, msg, msglen);
}
static int slot_eject(CoreCtx *c, int, char *msg, int msglen)
{
    a2600_init(c, msg, msglen);
    c->program_loaded = false;
    a2600_state(c)->path[0] = 0;
    mount_notify(c, 0);
    return 0;
}
static const MountSlots mount_slots = { 1, slot_names, slot_spec, slot_mount, slot_eject };

static const char *zip_members(CoreCtx *c)
{
    A2600State *st = a2600_state(c);
    char *w = st->list;
    int room = (int)sizeof(st->list);
    w[0] = 0;
    for (int i = 0; i < st->nmem && room > 1; i++) {
        int n = snprintf(w, room, "%d\t%s\n", i, st->mem[i].name);
        if (n < 0 || n >= room) break;
        w += n;
        room -= n;
    }
    return st->list;
}

static const MemMap a2600_mem = { 0, 0, false, "The 2600 cartridge RAM is written through the cart window while the machine is held, not read back as machine memory" };

// Matrix index is col * 8 + row (hotkeys.cc). These are the keys alone: no modifier.
// 1 Color, 2 left difficulty, 3 right difficulty, 4 Game select, 5 Game reset.
// W A S D and Space are player 1. The host's joystick is bit 0 up, 1 down, 2 left,
// 3 right, 4 fire, and joy_lines uses that same order.
static const int K_COLOR = 56, K_DIFFL = 59, K_DIFFR = 8, K_SELECT = 11, K_RESET = 16;
static const int K_UP = 9, K_LEFT = 10, K_DOWN = 13, K_RIGHT = 18, K_FIRE = 60;

static void poll_play(CoreCtx *c, OpOut &o)
{
    if (!c->io) {
        return;
    }
    HkKeys now = hk_read_keys(c);
    static uint64_t held = 0;
    uint64_t rose = now.k & ~held;
    held = now.k;
    if (rose & (1ull << K_COLOR)) flip_setting(c, "Color", o);
    if (rose & (1ull << K_DIFFL)) flip_setting(c, "Left difficulty", o);
    if (rose & (1ull << K_DIFFR)) flip_setting(c, "Right difficulty", o);
    if (rose & (1ull << K_SELECT)) {
        c->io->wr(A2600_SW_PULSE, 0x02);
        printf("[a2600] Game select\n");
    }
    if (rose & (1ull << K_RESET)) {
        c->io->wr(A2600_SW_PULSE, 0x01);
        printf("[a2600] Game reset\n");
    }
    uint8_t joy = 0;
    if (now.k & (1ull << K_UP)) joy |= 1u << 0;
    if (now.k & (1ull << K_DOWN)) joy |= 1u << 1;
    if (now.k & (1ull << K_LEFT)) joy |= 1u << 2;
    if (now.k & (1ull << K_RIGHT)) joy |= 1u << 3;
    if (now.k & (1ull << K_FIRE)) joy |= 1u << 4;
    static int joy_seen = 0;
    static uint8_t joy_was = 0xFF;
    if (!joy_seen || joy != joy_was) {
        c->io->joy_lines(0, joy);
        joy_was = joy;
        joy_seen = 1;
    }
}

// The writer stores one row per scanline while stabilize's vblank is low. That window is 240
// NTSC lines (19..259) or 288 PAL, not Atari's 192-line "active" kernel: games draw into the
// extra overscan, and 192 cuts the bottom. A colour clock is still 8:5. A capture that filled
// the 342-line buffer did not see vblank: show the NTSC window, not the pad.
// The same poll reads the console keys. It runs only while the menu is closed, and often
// enough that a short tap is seen. A key that is still down on the next poll does not repeat.
static const uint32_t A2600_NTSC_VISIBLE = 240;
static const uint32_t A2600_PAL_VISIBLE = 288;

static int op_picture(CoreCtx *c, const OpArgs &, OpOut &o)
{
    poll_play(c, o);
    if (!c->video || !c->io) {
        return OPE_OK;
    }
    uint32_t lines = c->io->rd(A2600_FRAME_LINES) | ((uint32_t)c->io->rd(A2600_FRAME_LINES + 1) << 8);
    uint32_t vis;
    if (lines >= 100 && lines <= A2600_PAL_VISIBLE) {
        vis = lines;
    } else if (lines > A2600_PAL_VISIBLE && lines <= 342) {
        vis = A2600_NTSC_VISIBLE;
    } else {
        return OPE_OK;
    }
    static uint32_t hold = 0;
    static int same = 0;
    if (vis == hold) {
        same++;
    } else {
        hold = vis;
        same = 1;
    }
    if (same < 4) {
        return OPE_OK;
    }
    if (c->video->view_h() != vis) {
        c->video->set_rows(vis);
    }
    return OPE_OK;
}

static void a2600_register(OpRegistry &r)
{
    r.contributor("a2600");
    MEM_OPS(r, a2600_mem, 0xFFFF);
    r.add_op("a2600.run", run_args, 1, op_run);
    r.add_op("a2600.pick", pick_args, 2, op_pick);
    r.add_op("a2600.picture", 0, 0, op_picture);
    r.add_op("a2600.console_reset", 0, 0, op_console_reset);
    r.add_op("a2600.console_select", 0, 0, op_console_select);
    r.add_op("a2600.toggle_color", 0, 0, op_toggle_color);
    r.add_op("a2600.toggle_left", 0, 0, op_toggle_left);
    r.add_op("a2600.toggle_right", 0, 0, op_toggle_right);
    r.add_state("a2600.cartridge.image", cart_name);
    r.add_state("a2600.zip.members", zip_members);
}

static const char *const caps[] = { "cartridge" };

static const ReportReg report_regs[] = {
    { "CTRL", A2600_CTRL, 1 },
    { "STATUS", A2600_STATUS, 1 },
    { "FB_LATEST", A2600_FB_LATEST, 1 },
    { "Pot port 1 pin 9", A2600_POT0, 1 },
    { "Pot port 1 pin 5", A2600_POT1, 1 },
    { "Pot port 2 pin 9", A2600_POT2, 1 },
    { "Pot port 2 pin 5", A2600_POT3, 1 },
};

extern const CoreDesc a2600_desc;
const CoreDesc a2600_desc = {
    { '2', '6', '0', '0' },
    "Atari 2600",
    "Atari 2600",
    "2600",
    "a2600",
    "Atari 2600 Settings",
    2,
    0, 0,
    settings, 5,
    tasks, 3,
    filetypes, 3,
    media, 1,
    // 160 x 342 is the buffer. a colour clock is 8:5. a2600.picture shows 240 NTSC rows of it
    // (stabilize's window). x0 560 is 160 x 5 on 1080p; y0 27 is the 342-line buffer centred.
    { 160, 342, 3, 560, 27, A2600_FB_ADDR, A2600_FB_STRIDE_BYTES, 4, A2600_FB_LATEST, A2600_FRAME_SEQ, A2600_FB_BASE, A2600_FB_STRIDE, 0, 0, 0, 8, 5 },
    { A2600_STATUS, A2600_ST_HELD, 200 },
    a2600_init, a2600_release, 0, 20,
    "a2600.picture", 20, false,
    "Choose a cartridge (.a26, .bin or .zip) in Library (F3)", ".a26",
    a2600_register,
    caps, 1,
    false, false, 0, 0, 0, 0, 0, 0, 0,          // board_caps, id_shared, reset_writes .. fbwin
    0, 0, 0, 0, 0, 0, 0,                        // type_op, run_op, cold_ram, cold_start, id_feat_*
    0, 0,                                      // menu_rec, menu_rec_n
    0,                                         // core_id
    report_regs, 7,
    0, false, 0, 0, false,                     // rawkeys, own_volume, pad, live_ms, menu_first
    0, 0,
    &mount_slots,
    &hk_console,
};
