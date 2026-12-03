// The Defender descriptor (Williams 1980, Dar's machine from MiSTer Arcade-Defender): one ROM image, three settings, four tasks, two USB pads; the hooks that drive the register
// block of cores/defender/rtl/trx/def_regs.vhd. The data of the menu is cores/defender/app/desc.toml (test defender_descgen proves the record equal to the descriptor below).
#include "hk_defaults.h"
#include "pad.h"
#include "ctx.h"
#include "memops.h"
#include "boot.h"
#include "defender_regs.h"
#include "cores.h"
#include <stdio.h>
#include <string.h>

// ---- the ROM image ---------------------------------------------------------------------------------------------------------
// Written 8 KB at a time through the BASIC block of the ROM aperture (offset 0); WBADD places each piece (slot * 0x20 = slot * 8 KB). Every piece is read back;
// the CMOS RAM is 4 bits wide, so its 256 bytes are compared on the low nibble.
static int def_put_rom(CoreCtx *c, const uint8_t *data, uint32_t size, char *msg, int msglen)
{
    static uint8_t back[DEF_CHUNK];
    if (size != DEF_ROM_BYTES) {
        snprintf(msg, msglen, "Defender: defender.rom must be %u bytes (the MRA image), this one is %u", (unsigned)DEF_ROM_BYTES, (unsigned)size);
        return 2;
    }
    for (uint32_t ofs = 0; ofs < size; ofs += DEF_CHUNK) {
        uint32_t n = size - ofs < DEF_CHUNK ? size - ofs : DEF_CHUNK;
        c->io->wr(DEF_WBADD, (uint8_t)(ofs >> 8));
        if (c->io->rd(DEF_WBADD) != (uint8_t)(ofs >> 8)) {
            snprintf(msg, msglen, "Defender: the core did not take WBADD 0x%02X", (unsigned)(ofs >> 8));
            return 2;
        }
        c->io->rom_write(0, data + ofs, n);
        c->io->rom_read(0, back, n);
        for (uint32_t i = 0; i < n; i++) {
            uint32_t a = ofs + i;
            uint8_t want = data[a], got = back[i];
            if (a >= DEF_CMOS_LO && a < DEF_CMOS_HI) {
                want &= 0x0F;
                got &= 0x0F;
            }
            if (want != got) {
                snprintf(msg, msglen, "Defender: the core did not take the ROM image (0x%04X reads 0x%02X, not 0x%02X)", (unsigned)a, got, want);
                c->io->wr(DEF_WBADD, 0);
                return 2;
            }
        }
    }
    c->io->wr(DEF_WBADD, 0);
    return 0;
}

static int op_put_rom(CoreCtx *c, const OpArgs &a, OpOut &o)
{
    return def_put_rom(c, a.p(0), a.len(0), o.msg, o.msglen) ? OPE_FAILED : OPE_OK;
}
static const ArgSpec rom_arg[] = { ARG_BLOB("data") };

static const RomSpec roms[] = {
    { "Defender", { "defender.rom", 0 }, { DEF_ROM_BYTES, 0 }, true, 0, "defender.put_rom" },
};

// ---- settings --------------------------------------------------------------------------------------------------------------
static const char *const flip_names[] = { "Off", "On" };
static const RegBind flip_bind = { DEF_CFG, 0, 1, 0 };
static const char *const padmap_names[] = { "Default", "Custom" };
static const char *const joy_names[] = { "Normal", "Swapped" };
static const Setting settings[] = {
    { "Flip picture", flip_names, 2, 0, WHEN_LIVE, 0, &flip_bind, 0, "video" },
    { "Joystick ports", joy_names, 2, 0, WHEN_LIVE, "pad.port", 0, 0, "input" },   // T282 Q4: the two pads swap players (pad.cc), as the SNES
    { "Pad map",      padmap_names, 2, 0, WHEN_LIVE, "pad.set_map", 0, 0, "input" },
};

// ---- USB pads (pad.h): two players, a 16 bit word each (DEF_PAD1 / DEF_PAD2), bit n = names[n]. The stick or D-pad's left/right thrust that way, and
// reverse first (in pulses) when the ship faces the other way, as the C64 joystick (def_inputs). Default map: an Xbox-style pad's A fire, B smart bomb,
// Y hyperspace, LB reverse, RB thrust, Start = start 1, Back = coin; start 2 has no default (Map buttons sets it).
static const char *const pad_names[12] = { "Fire", "Thrust", "Smart bomb", "Hyperspace", "Reverse", "Up", "Down", "Left", "Right", "Start 1", "Start 2", "Coin" };
static const uint8_t pad_def[12] = { PAD_D3_BOTTOM, PAD_D3_R, PAD_D3_RIGHT, PAD_D3_TOP, PAD_D3_L, PAD_SRC_UP, PAD_SRC_DOWN, PAD_SRC_LEFT, PAD_SRC_RIGHT,
                                     PAD_D3_START, PAD_SRC_NONE, PAD_D3_SELECT };
static const PadSpec pad_spec = { { DEF_PAD1, DEF_PAD2 }, 12, pad_names, pad_def };

// ---- control ---------------------------------------------------------------------------------------------------------------
static int def_init(CoreCtx *c, char *, int)
{
    c->io->wr(DEF_CTRL, DEF_CTRL_HOLD);
    c->io->mode_reset(true);
    return 0;
}

static int def_release(CoreCtx *c, char *, int)
{
    c->io->wr(DEF_CTRL, 0);
    c->io->mode_reset(false);
    return 0;
}

static const Task tasks[] = {
    { "Reset", "machine.cold_reset", 0, 0, true },
    { "Reload ROM, reset", "machine.reload_roms", 0, 0, true },
    { "Map buttons, pad 1", "menu.pad_map_1", 0, 0, false, 0, 0, false, 0, "input" },
    { "Map buttons, pad 2", "menu.pad_map_2", 0, 0, false, 0, 0, false, 0, "input" },
};

static const char *const caps[] = { "pad" };

static const MemMap def_mem = { 0, 0, false, "Defender's memory is not reachable by the application (only the ROM download port)" };

static void defender_register(OpRegistry &r)
{
    r.contributor("defender");
    MEM_OPS(r, def_mem, 0xFFFF);
    r.add_op("defender.put_rom", rom_arg, 1, op_put_rom);
}

extern const CoreDesc defender_desc;
const CoreDesc defender_desc = {
    { 'D', 'E', 'F', 'N' },
    "Defender",
    "Defender",
    "DEFENDER",
    "defender",
    "Defender Settings",
    1,
    roms, 1,
    settings, 3,
    tasks, 4,
    0, 0,                                      // filetypes
    0, 0,                                      // media
    // 304 x 240 at scale 3 is 912 x 720, centred on 1920 x 1080; the buffers are the reset values of FB_BASE / FB_STRIDE
    { 304, 240, 3, 504, 180, DEF_FB_ADDR, DEF_FB_STRIDE_BYTES, 4, DEF_FB_LATEST, DEF_FRAME_SEQ, DEF_FB_BASE, DEF_FB_STRIDE },
    { DEF_STATUS, DEF_ST_HELD, 200 },
    def_init, def_release, 0, 20,
    "pad.poll", 16, false,                      // service_op, period, poll_when_frozen: the USB pads (pad.h)
    0, 0,                                      // needs_program, program_ext: the machine boots by itself
    defender_register,
    caps, 1,
    false, false, 0, 0, 0, 0, 0, 0, 0,         // board_caps, id_shared, reset_writes, n, romset, window_media, sector_media, mouse, fbwin
    0, 0,                                      // type_op, run_op
    0, 0, 0, 0, 0,                             // cold_ram_bytes, cold_start, id_feat_reg, id_feat_mask, id_feat_val
    0, 0,                                      // menu_rec, menu_rec_n
    0,                                         // core_id
    0, 0,                                      // report_regs, n
    0, false, &pad_spec, 0, false,             // rawkeys, own_volume, pad, live_ms, menu_first
    0, 0,                                      // media_flush, media_pending
    0,                                         // mount_slots
    &hk_console,                               // T181: the game takes letters and digits alone, so every hotkey is CTRL + key (hk_console, hk_defaults.h)
    0, false, 0,                               // alt_video, no_tone, rom_key
    0,                                         // machine_info
};
