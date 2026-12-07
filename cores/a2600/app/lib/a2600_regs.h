// The register block of the Atari 2600 as the application uses it. Source: cores/a2600/trx/a2600_regs.v
// (cores/a2600/app/gateware.toml). The USB pad words are not in that block, so this header does not name them.
#ifndef COREAPP_A2600_REGS_H
#define COREAPP_A2600_REGS_H

// The registers are named by the driver table of the app (drvtab.h, made from the TOML A and the
// blocks of the base that sdk.toml names); the offset the core's register interface (RegBind,
// CoreIo rd/wr) takes is the address in the table minus the address of the block "ident".
#include "drvtab.h"
#define A2600_OFS(addr)  ((addr) - DRV_ident_ADDR)

#define A2600_CTRL        A2600_OFS(DRV_machine_ctrl_ADDR)             // b0 reset hold
#define A2600_CTRL_HOLD   DRV_machine_ctrl_reset_hold_MASK
#define A2600_STATUS      A2600_OFS(DRV_machine_status_ADDR)           // b0 held
#define A2600_ST_HELD     DRV_machine_status_held_MASK
#define A2600_CART_ADDR   A2600_OFS(DRV_cart_addr_ADDR)                // 15 bit byte address, low byte first
#define A2600_CART_DATA   A2600_OFS(DRV_cart_data_ADDR)                // write one byte; the address adds 1 while held
#define A2600_CART_SIZE   A2600_OFS(DRV_cart_size_ADDR)                // 17 bits, little endian
#define A2600_FRAME_LINES A2600_OFS(DRV_geom_frame_lines_ADDR)         // lines stored in the newest frame
#define A2600_FB_LATEST   A2600_OFS(DRV_video_fb_latest_ADDR)
#define A2600_FRAME_SEQ   A2600_OFS(DRV_video_frame_seq_ADDR)
#define A2600_FB_BASE     A2600_OFS(DRV_video_fb_base_ADDR)
#define A2600_FB_STRIDE   A2600_OFS(DRV_video_fb_stride_ADDR)
#define A2600_SW_TOGGLES  A2600_OFS(DRV_console_toggles_ADDR)          // b0 color, b1 left difficulty, b2 right
#define A2600_SW_PULSE    A2600_OFS(DRV_console_pulse_ADDR)            // W1S: b0 console reset, b1 select
#define A2600_JOY_SWAP    A2600_OFS(DRV_console_joy_swap_ADDR)          // b0 swaps the two joystick ports
#define A2600_PADDLE      A2600_OFS(DRV_console_paddle_ADDR)            // b0 Controllers: 0 joystick, 1 paddles
#define A2600_POT0        A2600_OFS(DRV_console_pot0_ADDR)              // last position, port 1 pin 9
#define A2600_POT1        A2600_OFS(DRV_console_pot1_ADDR)              // port 1 pin 5
#define A2600_POT2        A2600_OFS(DRV_console_pot2_ADDR)              // port 2 pin 9
#define A2600_POT3        A2600_OFS(DRV_console_pot3_ADDR)              // port 2 pin 5

#define A2600_FB_ADDR          DRV_video_fb_base_reset
#define A2600_FB_STRIDE_BYTES  DRV_video_fb_stride_reset
#define A2600_CART_MAX         32768u

#endif
