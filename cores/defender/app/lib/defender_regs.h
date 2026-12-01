// The register block of the Defender partial core "DEFN" (cores/defender/rtl/trx/def_regs.vhd): offsets in the core window.
#ifndef COREAPP_DEFENDER_REGS_H
#define COREAPP_DEFENDER_REGS_H

#define DEF_CTRL        0x0A0          // b0 reset hold, b1 halt (Freeze)
#define DEF_CTRL_HOLD   0x01
#define DEF_CFG         0x0A1          // b0 flip the picture (the machine's cocktail input)
#define DEF_WBADD       0x0A2          // added to the download address bits 15:8 (the image goes through the 8 KB BASIC block)
#define DEF_STATUS      0x0A4          // b0 in reset, b1 held (Freeze)
#define DEF_ST_HELD     0x02
#define DEF_FRAMES      0x0A8          // 16 bit
#define DEF_PAD1        0x0F8          // 16 bit, low byte first: the USB pad of player 1 (def_inputs: b0 fire, b1 thrust, b2 smart bomb, b3 hyperspace,
#define DEF_PAD2        0x0FA          //   b4 reverse, b5 up, b6 down, b7 left, b8 right, b9 start 1, b10 start 2, b11 coin)
#define DEF_FB_LATEST   0x0C0
#define DEF_FRAME_SEQ   0x0C1
#define DEF_FB_BASE     0x0C4
#define DEF_FB_STRIDE   0x0C8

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
