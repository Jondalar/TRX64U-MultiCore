// The Microbee descriptor: the ROM bundle boot0.rom (and the 32K IC's optional boot1.rom / boot2.rom) from roms/microbee, the model, display and
// keyboard settings. The register block is cores/microbee/trx/mbee_regs.v; the picture is the core's own frame writer into the DDR2
// (640 x 540, three buffers) which the host's pixel layer shows. The DRAM is in the DDR2 (window offset 0xC00000), cleared by the core.
// Drives A: and B: (.dsk, .ss8, .ds8, written back to the file) and the tape (.tap) are images in the DDR2 window (mbee_disk.cc).
// Written for this project (TREX), modelled on cores/cpc/app/lib/cpc.cc.
#include "hk_defaults.h"
#include "ctx.h"
#include "boot.h"
#include "mbee_regs.h"
#include "mbee_disk.h"
#include "mbee_modem.h"
#include "mbee_talker.h"
#include "cores.h"
#include "mouse_api.h"
#include "mousesink.h"
#include "engines.h"
#include <stdio.h>
#include <string.h>

// ---- the machine's state in the application -----------------------------------------------------------------------------------
struct MbeeState {
    bool hold;
    uint8_t model, basic, ram512;
    uint8_t display, symbolic, joy, serial, par, sn; // serial: 0 nothing, 1 the USB mouse, 2 the modem (the RS232 port); par: 0 nothing, 1 the Microbee joystick, 2 the BeeThoven
    MbeeMedia media;
    uint32_t disk_ms;
};

static MbeeState *mb_state(CoreCtx *c)
{
    if (!c->state) {
        c->state = new MbeeState();
        memset(c->state, 0, sizeof(MbeeState));
        MbeeState *st = (MbeeState *)c->state;
        st->model = 2;
        st->symbolic = 1;
    }
    return (MbeeState *)c->state;
}

static void write_ctrl(CoreCtx *c) { c->io->wr(MB_CTRL, mb_state(c)->hold ? MB_CTRL_HOLD : 0); }
static void write_model(CoreCtx *c)
{
    MbeeState *st = mb_state(c);
    c->io->wr(MB_MODEL, (uint8_t)((st->model & 7) | (st->basic ? 0x08 : 0) | (st->ram512 ? 0x10 : 0)));
}
static void write_display(CoreCtx *c) { c->io->wr(MB_DISPLAY, (uint8_t)(mb_state(c)->display & 3)); }
static void write_kbd(CoreCtx *c)
{
    MbeeState *st = mb_state(c);
    c->io->wr(MB_KBD, (uint8_t)((st->symbolic ? 1 : 0) | (st->joy == 1 ? 2 : 0) | (st->par == 1 ? 16 : 0) | (st->par == 2 ? 32 : 0) | (st->par == 3 ? 64 : 0) | (st->serial == 1 ? 4 : 0) | (st->serial == 2 ? 8 : 0) | (st->sn ? 128 : 0)));
}

// ---- settings ------------------------------------------------------------------------------------------------------------
enum { S_MODEL = 0, S_BASIC, S_RAM512, S_DISPLAY, S_KBD, S_SERIAL, S_DHCP, S_IP, S_MASK, S_GW, S_DNS, S_JOY, S_PAR, S_SN, S_COUNT };

static const char *const model_names[] = { "CIAB Standard", "CIAB Premium", "32K IC", "Premium 128K" };
static const char *const noyes[]       = { "No", "Yes" };
static const char *const disp_names[]  = { "Colour", "Amber", "Green", "White" };
static const char *const kbd_names[]   = { "Symbolic", "Positional" };
static const char *const dhcp_names[]  = { "Disabled", "Enabled" };
static const char *const no_text[]     = { "" };
static const char *const joy_names[]   = { "Off", "Cursor keys + SPACE" };
static const char *const par_names[]   = { "Nothing", "Microbee joystick", "BeeThoven", "BeeTalker" };
static const char *const sn_names[]     = { "Not fitted", "Fitted" };
static const char *const serial_names[] = { "Nothing", "USB mouse", "Modem (telnet)" };

static int op_model(CoreCtx *c, const OpArgs &a, OpOut &) { mb_state(c)->model = (uint8_t)a.i(0); write_model(c); return OPE_OK; }
static int op_basic(CoreCtx *c, const OpArgs &a, OpOut &) { mb_state(c)->basic = (uint8_t)a.i(0); write_model(c); return OPE_OK; }
static int op_ram512(CoreCtx *c, const OpArgs &a, OpOut &) { mb_state(c)->ram512 = (uint8_t)a.i(0); write_model(c); return OPE_OK; }
static int op_display(CoreCtx *c, const OpArgs &a, OpOut &) { mb_state(c)->display = (uint8_t)a.i(0); write_display(c); return OPE_OK; }
static int op_kbd(CoreCtx *c, const OpArgs &a, OpOut &) { mb_state(c)->symbolic = a.i(0) == 0; write_kbd(c); return OPE_OK; }
static int op_serial(CoreCtx *c, const OpArgs &a, OpOut &)
{
    mb_state(c)->serial = (uint8_t)a.i(0);
    write_kbd(c);
    mbm_enable(c, a.i(0) == 2);
    return OPE_OK;
}
static int op_joy(CoreCtx *c, const OpArgs &a, OpOut &) { mb_state(c)->joy = (uint8_t)a.i(0); write_kbd(c); return OPE_OK; }
static int op_par(CoreCtx *c, const OpArgs &a, OpOut &)
{
    mb_state(c)->par = (uint8_t)a.i(0);
    write_kbd(c);
    mbk_enable(c, a.i(0) == 3);
    return OPE_OK;
}
// the SN76489AN in the Premium board's empty socket (ports $10-$13 of the Premium models)
static int op_sn(CoreCtx *c, const OpArgs &a, OpOut &) { mb_state(c)->sn = (uint8_t)a.i(0); write_kbd(c); return OPE_OK; }
// Cold Boot: the core clears the DRAM (and holds the machine in reset meanwhile), then the reset of the framework, which also writes the settings
// that take effect at a reset (model, boot ROM BASIC, 512K)
static int op_cold(CoreCtx *c, const OpArgs &, OpOut &o)
{
    c->io->wr(MB_COLD, 1);
    return boot_cold_reset(c, o.msg, o.msglen) ? OPE_FAILED : OPE_OK;
}
static const ArgSpec model_arg[] = { ARG_INT("value", 0, 3) };
static const ArgSpec disp_arg[]  = { ARG_INT("value", 0, 3) };
static const ArgSpec flag_arg[]  = { ARG_INT("value", 0, 1) };
static const ArgSpec serial_arg[] = { ARG_INT("value", 0, 2) };
static const ArgSpec joy_arg[]    = { ARG_INT("value", 0, 1) };
static const ArgSpec par_arg[]    = { ARG_INT("value", 0, 3) };

static const Setting settings[S_COUNT] = {
    { "Model",                 model_names, 4, 2, WHEN_RESET, "mbee.set_model" },
    { "Boot ROM BASIC",        noyes,       2, 0, WHEN_RESET, "mbee.set_basic" },
    { "512K DRAM (Premium 128K)", noyes,    2, 0, WHEN_RESET, "mbee.set_ram512" },
    { "Display",               disp_names,  4, 0, WHEN_LIVE,  "mbee.set_display" },
    { "Keyboard",              kbd_names,   2, 0, WHEN_LIVE,  "mbee.set_kbd", 0, 0, "input" },
    { "Serial port",           serial_names, 3, 0, WHEN_LIVE, "mbee.set_serial", 0, 0, "input" },
    { "Use DHCP",              dhcp_names,  2, 1, WHEN_LIVE,  "net.fx" },
    { "Static IP", no_text, 1, 0, WHEN_LIVE, "net.fx", 0, 15, 0, 1, "net.static" },
    { "Static Netmask", no_text, 1, 0, WHEN_LIVE, "net.fx", 0, 15, 0, 1, "net.static" },
    { "Static Gateway", no_text, 1, 0, WHEN_LIVE, "net.fx", 0, 15, 0, 1, "net.static" },
    { "Static DNS", no_text, 1, 0, WHEN_LIVE, "net.fx", 0, 15, 0, 1, "net.static" },
    { "Joystick",              joy_names,   2, 0, WHEN_LIVE,  "mbee.set_joy", 0, 0, "input" },
    { "Parallel port",         par_names,   4, 0, WHEN_LIVE,  "mbee.set_par", 0, 0, "input" },
    { "SN76489 sound chip (Premium)", sn_names, 2, 0, WHEN_LIVE, "mbee.set_sn" },
};

// ---- ROMs ----------------------------------------------------------------------------------------------------------------
// The core keeps every image at once (ROM1 banks, character ROM, the 32K IC's upper ROMs), so a file goes straight in when it is found.
static void put_pages(CoreCtx *c, int page, const uint8_t *src, uint32_t n)
{
    while (n) {
        uint32_t k = n < MB_PAGE_BYTES ? n : MB_PAGE_BYTES;
        c->io->wr(MB_WIN_PAGE, (uint8_t)page);
        c->io->rom_write(0, src, k);
        src += k; n -= k; page++;
    }
    c->io->wr(MB_WIN_PAGE, 0);
}
static int op_put_boot0(CoreCtx *c, const OpArgs &a, OpOut &) { put_pages(c, 0, a.p(0), MB_BOOT0_BYTES); return OPE_OK; }
static int op_put_boot1(CoreCtx *c, const OpArgs &a, OpOut &) { put_pages(c, 4, a.p(0), MB_BOOT1_BYTES); return OPE_OK; }
static int op_put_boot2(CoreCtx *c, const OpArgs &a, OpOut &) { put_pages(c, 5, a.p(0), MB_BOOT2_BYTES); return OPE_OK; }
static int op_put_al2(CoreCtx *c, const OpArgs &a, OpOut &) { mbk_set_rom(c, a.p(0), a.len(0)); return OPE_OK; }
static const ArgSpec rom_arg[] = { ARG_BLOB("data") };

static const RomSpec roms[] = {
    { "Microbee ROMs (boot0)", { "boot0.rom", 0 }, { MB_BOOT0_BYTES, 0 }, true,  0, "mbee.put_boot0", 0 },
    { "WordBee (32K IC)",      { "boot1.rom", 0 }, { MB_BOOT1_BYTES, 0 }, false, 0, "mbee.put_boot1", 0 },
    { "Telcom (32K IC)",       { "boot2.rom", 0 }, { MB_BOOT2_BYTES, 0 }, false, 0, "mbee.put_boot2", 0 },
    { "BeeTalker speech (SP0256-AL2)", { "al2.bin", "sp0256_1.bin", "sp0256-al2.bin", 0 }, { 2048, 4096, 0 }, false, 0, "mbee.put_al2", 0 },
};

// ---- control -------------------------------------------------------------------------------------------------------------
static int mb_init(CoreCtx *c, char *, int)
{
    MbeeState *st = mb_state(c);
    mbd_flush_all(c, &st->media);                 // what the FDCs wrote is in the files before the machine starts over
    st->hold = true;
    write_ctrl(c);
    c->io->mode_reset(true);
    return 0;
}

static int mb_release(CoreCtx *c, char *, int)
{
    mb_state(c)->hold = false;
    write_ctrl(c);
    c->io->mode_reset(false);
    return 0;
}

// CoreDesc::media_flush / media_pending
static int mb_media_flush(CoreCtx *c, char *msg, int msglen) { return mbd_flush_all(c, &mb_state(c)->media, msg, msglen) ? 0 : 1; }
static bool mb_media_pending(CoreCtx *c) { return mbd_pending(c, &mb_state(c)->media); }

// ---- disks and tape ------------------------------------------------------------------------------------------------------
// The argument `boot` ends the mount in the framework's reset (with the settings that take effect at a reset: a model chosen in the menu runs, a CIAB
// boots from A:). A mount of A: without it still restarts the machine briefly (the FDC reads the image while the machine waits in reset); B: is only swapped in.
static int op_mount(CoreCtx *c, const OpArgs &a, OpOut &o)
{
    if (mbd_mount(c, &mb_state(c)->media, a.i(1), a.s(0), o.msg, o.msglen)) {
        return OPE_FAILED;
    }
    if (a.i(2) != 0) {
        return boot_cold_reset(c, o.msg, o.msglen) ? OPE_FAILED : OPE_OK;
    }
    return OPE_OK;
}
static int op_eject(CoreCtx *c, const OpArgs &a, OpOut &o) { return mbd_eject(c, &mb_state(c)->media, a.i(0), o.msg, o.msglen) ? OPE_FAILED : OPE_OK; }
static int op_tape_insert(CoreCtx *c, const OpArgs &a, OpOut &o) { return mbt_insert(c, &mb_state(c)->media, a.s(0), o.msg, o.msglen) ? OPE_FAILED : OPE_OK; }
static int op_tape_rewind(CoreCtx *c, const OpArgs &, OpOut &) { mbt_rewind(c, &mb_state(c)->media); return OPE_OK; }
static int op_tape_eject(CoreCtx *c, const OpArgs &, OpOut &) { mbt_eject(c, &mb_state(c)->media); return OPE_OK; }
// the modem and the mouse at every call, the FDCs' dirty marks every 50 ms. engines_of sets the mouse library up for this core (as the ZX Next's
// service): a core with a service of its own paces the mouse itself.
static int op_service(CoreCtx *c, const OpArgs &, OpOut &)
{
    MbeeState *st = mb_state(c);
    engines_of(c);
    mouse_sink_pace(c);
    mbm_poll(c);
    mbk_poll(c);
    uint32_t now = c->io->now_ms();
    if (now - st->disk_ms >= 50) {
        st->disk_ms = now;
        mbd_poll(c, &st->media, false);
    }
    return OPE_OK;
}
static const ArgSpec drive_arg[]  = { ARG_INT("drive", 0, 1) };
static const ArgSpec mount_args[] = { ARG_PATH("path"), ARG_INT("drive", 0, 1), ARG_INT("boot", 0, 1) };
static const ArgSpec tape_args[]  = { ARG_PATH("path") };

static const char *disk_a(CoreCtx *c) { return mbd_name(&mb_state(c)->media, 0); }
static const char *disk_b(CoreCtx *c) { return mbd_name(&mb_state(c)->media, 1); }
static const char *tape_image(CoreCtx *c) { return mbt_name(&mb_state(c)->media); }

// A, B and Tape for the stored mounts and the media sets: the image's path
static const char *const slot_names[] = { "A", "B", "Tape" };
static const char *slot_spec(CoreCtx *c, int i)
{
    MbeeMedia &m = mb_state(c)->media;
    const char *p = i < 2 ? (m.d[i].mounted ? m.d[i].path : "") : (m.tape.loaded ? m.tape.path : "");
    return p[0] ? p : 0;
}
static int slot_mount(CoreCtx *c, int i, const char *spec, char *msg, int msglen)
{
    MbeeMedia *m = &mb_state(c)->media;
    return i < 2 ? mbd_mount(c, m, i, spec, msg, msglen) : mbt_insert(c, m, spec, msg, msglen);
}
static int slot_eject(CoreCtx *c, int i, char *msg, int msglen)
{
    MbeeMedia *m = &mb_state(c)->media;
    if (i < 2) {
        return mbd_eject(c, m, i, msg, msglen);
    }
    mbt_eject(c, m);
    return 0;
}
static const MountSlots mount_slots = { 3, slot_names, slot_spec, slot_mount, slot_eject };

static const OpBind drive0[] = { B_INT("drive", 0) }, drive1[] = { B_INT("drive", 1) };
static const OpBind mount0[] = { B_FILE("path"), B_INT("drive", 0), B_INT("boot", 1) }, mount1[] = { B_FILE("path"), B_INT("drive", 1), B_INT("boot", 0) };
static const OpBind tape_bind[] = { B_FILE("path") };

static const Task tasks[] = {
    { "Reset",                      "machine.cold_reset",   0, 0, true },
    { "Cold Boot (clear memory)",   "mbee.cold",            0, 0, true },
    { "Reload ROMs, reset",         "machine.reload_roms",  0, 0, true },
    { "Tape: Rewind",               "mbee.tape_rewind",     0, 0, false },
    { "Tape: Eject",                "mbee.tape_eject",      0, 0, false },
    { "Eject A:",                   "mbee.eject",           drive0, 1, false },
    { "Eject B:",                   "mbee.eject",           drive1, 1, false },
};

static const FileAction disk_actions[] = {
    { "Mount A: and reset", "mbee.mount", mount0, 3, true },
    { "Mount B:",           "mbee.mount", mount1, 3, false },
};
static const FileAction tape_actions[] = {
    // LOAD in BASIC starts the tape by itself
    { "Insert tape", "mbee.tape_insert", tape_bind, 1, true },
};
static const FileType filetypes[] = {
    { ".dsk", disk_actions, 2 }, { ".ss8", disk_actions, 2 }, { ".ds8", disk_actions, 2 }, { ".tap", tape_actions, 1 },
};

static const MediaSlot media[] = {
    { "A:",   "mbee.a.image",    "mbee.eject",      drive0, 1, 0, ".dsk,.ss8,.ds8", "Mount A: and reset", 0, 0 },
    { "B:",   "mbee.b.image",    "mbee.eject",      drive1, 1, 0, ".dsk,.ss8,.ds8", "Mount B:", 0, 0 },
    { "Tape", "mbee.tape.image", "mbee.tape_eject", 0, 0, 0, ".tap", "Insert tape", 0, "Tape: Rewind" },
};

static const char *const caps[] = { "floppy", "tape", "mouse" };

// the USB mouse into the core (mbee_mouse.v), as the ZX Next's
static const MouseSinkSpec mouse = { MB_MOUSE_DX, MB_MOUSE_DY, MB_MOUSE_BTN, 4000, 127, 2, MOUSE_COUNTERS };

static void mb_register(OpRegistry &r)
{
    r.contributor("microbee");
    r.add_op("mbee.set_model", model_arg, 1, op_model);
    r.add_op("mbee.set_basic", flag_arg, 1, op_basic);
    r.add_op("mbee.set_ram512", flag_arg, 1, op_ram512);
    r.add_op("mbee.set_display", disp_arg, 1, op_display);
    r.add_op("mbee.set_kbd", flag_arg, 1, op_kbd);
    r.add_op("mbee.set_joy", joy_arg, 1, op_joy);
    r.add_op("mbee.set_par", par_arg, 1, op_par);
    r.add_op("mbee.set_serial", serial_arg, 1, op_serial);
    r.add_op("mbee.set_sn", flag_arg, 1, op_sn);
    r.add_op("mbee.cold", 0, 0, op_cold);
    r.add_op("mbee.put_boot0", rom_arg, 1, op_put_boot0);
    r.add_op("mbee.put_boot1", rom_arg, 1, op_put_boot1);
    r.add_op("mbee.put_boot2", rom_arg, 1, op_put_boot2);
    r.add_op("mbee.put_al2", rom_arg, 1, op_put_al2);
    r.add_op("mbee.mount", mount_args, 3, op_mount);
    r.add_op("mbee.eject", drive_arg, 1, op_eject);
    r.add_op("mbee.tape_insert", tape_args, 1, op_tape_insert);
    r.add_op("mbee.tape_rewind", 0, 0, op_tape_rewind);
    r.add_op("mbee.tape_eject", 0, 0, op_tape_eject);
    r.add_op("mbee.service", 0, 0, op_service);
    r.add_state("mbee.a.image", disk_a);
    r.add_state("mbee.b.image", disk_b);
    r.add_state("mbee.tape.image", tape_image);
}

extern const CoreDesc mbee_desc;
const CoreDesc mbee_desc = {
    { 'M', 'B', 'E', 'E' },
    "Microbee",
    "Microbee",
    "Microbee",
    "microbee",
    "Microbee Settings",
    1,
    roms, 4,
    settings, S_COUNT,
    tasks, 7,
    filetypes, 4,
    media, 3,
    // 640 x 540 at scale 2 is 1280 x 1080 on the 1920 x 1080 output; three buffers of 1 MB from the core's reset value of FB_BASE
    { 640, 540, 2, 320, 0, 0x01000000u + MB_W_FB, 0x100000u, 3, MB_FB_LATEST, MB_FRAME_SEQ, MB_FB_BASE, MB_FB_STRIDE },
    { MB_STATUS, MB_ST_HELD, 200 },
    mb_init, mb_release, 0, 10,
    "mbee.service", 10, true,
    0, 0,
    mb_register,
    caps, 3,
    false, false, 0, 0, 0, 0, 0, &mouse, 0,   // board_caps, id_shared, reset_writes, n, romset, window_media, sector_media, mouse, fbwin
    0, 0,                                      // type_op, run_op
    0, 0, 0, 0, 0,                             // cold_ram_bytes, cold_start, id_feat_reg, id_feat_mask, id_feat_val
    0, 0,                                      // menu_rec, menu_rec_n
    0,                                         // core_id
    0, 0,                                      // report_regs, n
    0, false, 0, 0, false,                     // rawkeys, own_volume, pad, live_ms, menu_first
    mb_media_flush, mb_media_pending,          // the FDCs' chunks and the sync
    &mount_slots,                              // A, B, Tape
    &hk_typing,                                // the default hotkey map (hk_defaults.h): C= + CTRL, CTRL is a typing key here
    0, false, 0,                               // alt_video, no_tone, rom_key
    "Model",                                   // machine_info
};
