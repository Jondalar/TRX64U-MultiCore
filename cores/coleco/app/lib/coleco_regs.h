// The ColecoVision core's register block as the application uses it. The gateware's block is cores/coleco/rtl/trx/coleco_regs.v (the registers) and coleco_win.v (the ROM aperture).
//
// The registers are named by the driver table of the app (drvtab.h, made from the TOML A: cores/coleco/app/gateware.toml and the blocks of the base that sdk.toml names); the offset the
// core's register interface (RegBind, CoreIo rd/wr) takes is the address in the table minus the address of the block "ident", which sits at the start of the core's window.
//
// The host's ROM aperture is the C64's layout; the core's window takes its BASIC half (+0x0000) and KERNAL half (+0x2000) as ONE contiguous 16 KB aperture (offset = app offset), and BANK
// places it: 0 BIOS (8 KB), 1 VRAM, 2-3 RAM, 4-7 the cartridge (64 KB). The CHAR and colour RAM apertures are not there. The RAM window (dma_rom = 0) is the Z80's view: 0000-1FFF BIOS,
// 2000-7FFF RAM, 8000-FFFF cartridge.
#ifndef COREAPP_COLECO_REGS_H
#define COREAPP_COLECO_REGS_H

#include "drvtab.h"
#define CV_OFS(addr)    ((addr) - DRV_ident_ADDR)

#define CV_CTRL         CV_OFS(DRV_coleco_machine_ctrl_ADDR)           // b0 reset hold, b1 halt (Freeze)
#define CV_RAM_MODE     CV_OFS(DRV_coleco_machine_ram_mode_ADDR)       // b1:0 0 = 1 KB, 1 = 8 KB, 2 = 32 KB (Super Game Module); taken at the next reset
#define CV_JOY_SWAP     CV_OFS(DRV_coleco_machine_joy_swap_ADDR)       // b0 swaps the host's joystick ports (0: C64 port 2 = player 1)
#define CV_SG1000       CV_OFS(DRV_coleco_machine_sg1000_ADDR)         // b0 the machine is a Sega SG-1000; taken at the next reset
#define CV_STATUS       CV_OFS(DRV_coleco_machine_status_ADDR)         // b0 in reset, b1 held (Freeze)
#define CV_ST_HELD      DRV_coleco_machine_status_held_MASK
#define CV_CART_PAGES   CV_OFS(DRV_coleco_machine_cart_pages_ADDR)     // b5:0 (cartridge bytes - 1) >> 14 (3 and up: MegaCart paging)
#define CV_BANK         CV_OFS(DRV_coleco_bank_bank_ADDR)              // b3:0 the 16 KB behind the ROM aperture
#define CV_PAD1         CV_OFS(DRV_coleco_pad_pad1_ADDR)               // 16 bit, low byte first, the high byte commits: the USB pad of player 1 (pad.h); bit n = pad_names[n] of coleco.cc
#define CV_PAD2         CV_OFS(DRV_coleco_pad_pad2_ADDR)
#define CV_FB_LATEST    CV_OFS(DRV_coleco_video_fb_latest_ADDR)        // b7 valid, b1:0 the buffer of the newest complete frame
#define CV_FRAME_SEQ    CV_OFS(DRV_coleco_video_frame_seq_ADDR)
#define CV_FB_BASE      CV_OFS(DRV_coleco_video_fb_base_ADDR)          // 32 bit, DDR2 byte address of buffer 0 (reset value 0x01D00000)
#define CV_FB_STRIDE    CV_OFS(DRV_coleco_video_fb_stride_ADDR)        // 32 bit (reset value 0x00100000)

#define CV_BANK_BIOS    0
#define CV_BANK_VRAM    1
#define CV_BANK_RAM     2
#define CV_BANK_CART    4
#define CV_BANK_BYTES   16384u
#define CV_BIOS_BYTES   8192u
#define CV_CART_MAX     65536u          // the core's cartridge array (CART_AW = 16)
#define CV_SG_MAX       49152u          // an SG-1000 image

// the picture: four buffers of 272 x 236 RGB565 (the VDP's 256 x 192 with 8 / 22 border pixels) at the reset values of FB_BASE / FB_STRIDE
#define CV_FB_W         272
#define CV_FB_H         236
#define CV_FB_ADDR      0x01D00000u
#define CV_FB_STRIDE_BYTES 0x00100000u

#endif
