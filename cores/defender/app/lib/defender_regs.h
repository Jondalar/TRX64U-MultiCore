// The Defender core's registers as the application uses them: constants in one header, a register change is one reviewed diff. The gateware's block is cores/defender/rtl/trx/def_regs.vhd.
// The registers are named by the driver table of the app (drvtab.h, made from the TOML A: cores/defender/app/gateware.toml and the blocks of the base that sdk.toml names); the offset the core's
// register interface (RegBind, CoreIo rd/wr) takes is the address in the table minus the address of the block "ident", which sits at the start of the core's window.
#ifndef COREAPP_DEFENDER_REGS_H
#define COREAPP_DEFENDER_REGS_H

#include "drvtab.h"
#define DEF_OFS(addr)   ((addr) - DRV_ident_ADDR)

#define DEF_CTRL        DEF_OFS(DRV_def_machine_ctrl_ADDR)             // b0 reset hold, b1 halt (Freeze)
#define DEF_CTRL_HOLD   DRV_def_machine_ctrl_reset_hold_MASK
#define DEF_CFG         DEF_OFS(DRV_def_machine_cfg_ADDR)              // b0 flip the picture (the machine's cocktail input)
#define DEF_WBADD       DEF_OFS(DRV_def_machine_wbadd_ADDR)            // added to the download address bits 15:8 (the image goes through the 8 KB BASIC block)
#define DEF_STATUS      DEF_OFS(DRV_def_machine_status_ADDR)           // b0 in reset, b1 held (Freeze)
#define DEF_ST_HELD     DRV_def_machine_status_held_MASK
#define DEF_PAD1        DEF_OFS(DRV_def_pads_pad1_ADDR)                // 16 bit: the USB pad of player 1; bit n = pad_names[n] of defender.cc
#define DEF_PAD2        DEF_OFS(DRV_def_pads_pad2_ADDR)
#define DEF_FB_LATEST   DEF_OFS(DRV_def_video_fb_latest_ADDR)
#define DEF_FRAME_SEQ   DEF_OFS(DRV_def_video_frame_seq_ADDR)
#define DEF_FB_BASE     DEF_OFS(DRV_def_video_fb_base_ADDR)
#define DEF_FB_STRIDE   DEF_OFS(DRV_def_video_fb_stride_ADDR)

#define DEF_FB_ADDR          0x01D00000u   // FB_BASE reset value (the host's REU block)
#define DEF_FB_STRIDE_BYTES  0x00100000u   // FB_STRIDE reset value

// The ROM image: the MiSTer MRA layout of Defender (Red Label), 36864 bytes (dn_addr of defender.vhd):
//   0x0000-0x6FFF program ROMs, 0x7000 decoder.2 (512), 0x7200 decoder.3 (512), 0x7400 CMOS RAM defaults (256, 4 bit), 0x7500-0x7FFF zero,
//   0x8000-0x8FFF sound ROM (2 KB, twice)
#define DEF_ROM_BYTES   36864u
#define DEF_CHUNK       8192u
#define DEF_CMOS_LO     0x7400u
#define DEF_CMOS_HI     0x7500u

#endif
