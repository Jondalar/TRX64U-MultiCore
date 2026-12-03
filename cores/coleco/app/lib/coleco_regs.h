// The ColecoVision core's register block as the application uses it. Source: cores/coleco/rtl/trx/coleco_regs.v (the register process) and
// coleco_win.v for the ROM aperture.
//
// The host's ROM aperture is the C64's layout; the core's window takes its BASIC half (+0x0000) and KERNAL half (+0x2000) as ONE contiguous
// 16 KB aperture (offset = app offset), and BANK places it: 0 BIOS (8 KB), 1 VRAM, 2-3 RAM, 4-7 the cartridge (64 KB). The CHAR and colour
// RAM apertures are not there. The RAM window (dma_rom = 0) is the Z80's view: 0000-1FFF BIOS, 2000-7FFF RAM, 8000-FFFF cartridge.
#ifndef COREAPP_COLECO_REGS_H
#define COREAPP_COLECO_REGS_H

#define CV_ID0          0x000          // "COLV"
#define CV_CTRL         0x0A0          // b0 reset hold, b1 halt
#define CV_RAM_MODE     0x0A1          // b1:0 0 = 1 KB, 1 = 8 KB, 2 = 32 KB (Super Game Module); taken at the next reset
#define CV_JOY_SWAP     0x0A2          // b0 swaps the host's joystick ports (0: C64 port 2 = player 1)
#define CV_SG1000       0x0A3          // b0 the machine is a Sega SG-1000; taken at the next reset
#define CV_STATUS       0x0A4          // b0 in reset, b1 held (Freeze)
#define CV_ST_HELD      0x02
#define CV_CART_PAGES   0x0A5          // b5:0 (cartridge bytes - 1) >> 14 (3 and up: MegaCart paging)
#define CV_FRAMES       0x0A8          // 16 bit
#define CV_BANK         0x0B0          // b3:0 the 16 KB behind the ROM aperture
#define CV_PAD1         0x0F4          // 16 bit, low byte first, the high byte commits: the USB pad of player 1 (pad.h); bit n = coleco.cc pad_names[n]
#define CV_PAD2         0x0F6
#define CV_FB_LATEST    0x0C0          // b7 valid, b1:0 the buffer of the newest complete frame
#define CV_FRAME_SEQ    0x0C1
#define CV_FB_BASE      0x0C4          // 32 bit, DDR2 byte address of buffer 0 (reset value 0x01D00000)
#define CV_FB_STRIDE    0x0C8          // 32 bit (reset value 0x00100000)

#define CV_BANK_BIOS    0
#define CV_BANK_VRAM    1
#define CV_BANK_RAM     2
#define CV_BANK_CART    4
#define CV_BANK_BYTES   16384u
#define CV_BIOS_BYTES   8192u
#define CV_CART_MAX     65536u          // the core's cartridge array (CART_AW = 16)

// the picture: four buffers of 272 x 236 RGB565 (the VDP's 256 x 192 with 8 / 22 border pixels) at the reset values of FB_BASE / FB_STRIDE
#define CV_FB_W         272
#define CV_FB_H         236
#define CV_FB_ADDR      0x01D00000u
#define CV_FB_STRIDE_BYTES 0x00100000u

#endif
