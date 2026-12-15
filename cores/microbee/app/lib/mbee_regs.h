// The Microbee core's register block as the application uses it. The registers are named by the driver table of the app (drvtab.h, made from the TOML A:
// cores/microbee/app/gateware.toml); the offset the core's register interface (CoreIo rd/wr) takes is the address in the table minus the address of the block
// "ident". Source of the layout: cores/microbee/trx/mbee_regs.v and mbee_win.v.
#ifndef COREAPP_MBEE_REGS_H
#define COREAPP_MBEE_REGS_H

#include "drvtab.h"
#define MB_OFS(addr)    ((addr) - DRV_ident_ADDR)

#define MB_CTRL         MB_OFS(DRV_machine_ctrl_ADDR)                 // b0 reset hold, b1 halt (Freeze)
#define MB_CTRL_HOLD    DRV_machine_ctrl_reset_hold_MASK
#define MB_MODEL        MB_OFS(DRV_machine_model_ADDR)                // b2:0 model, b3 ROM BASIC, b4 512K; a change resets the machine
#define MB_DISPLAY      MB_OFS(DRV_machine_display_ADDR)              // b1:0 0 colour, 1 amber, 2 green, 3 white; b2 tape sound
#define MB_KBD          MB_OFS(DRV_machine_kbd_ADDR)                  // b0 symbolic, b1 joysticks as cursor keys, b2 the USB mouse is the Microbee mouse, b3 the modem, b4 the joysticks as the Microbee joystick (PIO port A), b5 the BeeThoven, b6 the BeeTalker on PIO port A, b7 the SN76489 (Premium ports $10-$13)
#define MB_STATUS       MB_OFS(DRV_machine_status_ADDR)               // b0 in reset, b1 held, b2 DRAM clearing, b5:3 model
#define MB_ST_HELD      DRV_machine_status_held_MASK
#define MB_COLD         MB_OFS(DRV_machine_cold_ADDR)                 // any write: Cold Boot
#define MB_WIN_PAGE     MB_OFS(DRV_win_win_page_ADDR)                 // the 16 KB bank of the ROM aperture
#define MB_FB_LATEST    MB_OFS(DRV_video_fb_latest_ADDR)
#define MB_FRAME_SEQ    MB_OFS(DRV_video_frame_seq_ADDR)
#define MB_FB_BASE      MB_OFS(DRV_video_fb_base_ADDR)
#define MB_FB_STRIDE    MB_OFS(DRV_video_fb_stride_ADDR)

// drives A:, B: and the tape (mbee_blk.v): images in the DDR2 window
#define MB_D0_BASE      MB_OFS(DRV_disk_d0_base_ADDR)                 // 32 bit DDR2 byte address and size in bytes of drive A's image
#define MB_D0_SIZE      MB_OFS(DRV_disk_d0_size_ADDR)
#define MB_D1_BASE      MB_OFS(DRV_disk_d1_base_ADDR)
#define MB_D1_SIZE      MB_OFS(DRV_disk_d1_size_ADDR)
#define MB_T_BASE       MB_OFS(DRV_disk_t_base_ADDR)
#define MB_T_SIZE       MB_OFS(DRV_disk_t_size_ADDR)
#define MB_DISK_CTRL    MB_OFS(DRV_disk_ctrl_ADDR)                    // W b0/b1 mount A/B, b2/b3 eject A/B, b4/b5 write protect A/B (levels), b6 mount tape, b7 eject tape
#define MB_DISK_MOUNT(d)  (uint8_t)(1u << (d))
#define MB_DISK_EJECT(d)  (uint8_t)(4u << (d))
#define MB_TAPE_MOUNT   0x40u
#define MB_TAPE_EJECT   0x80u
#define MB_DISK_STATUS  MB_OFS(DRV_disk_status_ADDR)                  // b0 block transfer, b1 beyond an image, b2 FDC busy, b3 tape playing, b4 line lost
#define MB_ST_TAPE_PLAYING 0x08u
#define MB_TAPE_CTRL    MB_OFS(DRV_disk_tape_ctrl_ADDR)               // W b0 rewind
#define MB_D0_DIRTY     MB_OFS(DRV_dirty0_map_ADDR)                   // 8 bytes: one bit per 16 KB of the image the FDC wrote; a write of a byte clears the bits set in it
#define MB_D1_DIRTY     MB_OFS(DRV_dirty1_map_ADDR)
#define MB_DIRTY_CHUNK  16384u

// the USB mouse (mbee_mouse.v): DX, then DY sends the pair; BTN b0 left, b1 right
#define MB_MOUSE_DX     MB_OFS(DRV_mouse_mouse_dx_ADDR)
#define MB_MOUSE_DY     MB_OFS(DRV_mouse_mouse_dy_ADDR)
#define MB_MOUSE_BTN    MB_OFS(DRV_mouse_mouse_btn_ADDR)

// the modem's serial end (mbee_modem.v)
#define MB_MDM_STATUS   MB_OFS(DRV_modem_status_ADDR)                 // b0 rx byte, b1 tx full, b2 autobaud armed, b3 tx all sent, b4 rx overflow, b7:5 speed
#define MB_MDM_RX       MB_OFS(DRV_modem_rx_ADDR)                     // R the next byte from the Microbee, W drops it
#define MB_MDM_TX       MB_OFS(DRV_modem_tx_ADDR)                     // W a byte to the Microbee
#define MB_MDM_CTRL     MB_OFS(DRV_modem_ctrl_ADDR)                   // W b0 arm autobaud, b1 clear rx, b2 clear overflow, b3 clear tx
#define MB_MDM_TXFREE   MB_OFS(DRV_modem_tx_free_ADDR)                // R 11 bits: room in the FIFO to the Microbee

// the BeeTalker's samples and the byte from the Microbee (mbee_talker.v)
#define MB_TK_STATUS    MB_OFS(DRV_talker_status_ADDR)                // b0 a byte waits, b1 busy
#define MB_TK_WAITING   0x01u
#define MB_TK_ALD       MB_OFS(DRV_talker_ald_ADDR)                   // R the byte, W the app has it
#define MB_TK_LO        MB_OFS(DRV_talker_lo_ADDR)                    // W a sample's low byte
#define MB_TK_HI        MB_OFS(DRV_talker_hi_ADDR)                    // W the high byte: pushes the sample
#define MB_TK_MARK      MB_OFS(DRV_talker_mark_ADDR)                  // W the next sample carries LRQ
#define MB_TK_LEVEL     MB_OFS(DRV_talker_level_ADDR)                 // R 10 bits: samples queued

// the ROM aperture's banks (mbee_win.v): boot0.rom is pages 0..2 (36 KB), boot1.rom page 4, boot2.rom page 5
#define MB_PAGE_BYTES   16384u
#define MB_BOOT0_BYTES  36864u
#define MB_BOOT1_BYTES  8192u
#define MB_BOOT2_BYTES  4096u

// the DDR2 window (offsets from 0x01000000): the disk images (1 MB each), the tape image (up to 4 MB), the DRAM (512 KB, mbee_dram.v), the three
// frame buffers (the core resets FB_BASE to it)
#define MB_W_DISK(d)    ((uint32_t)(d) * 0x100000u)
#define MB_DISK_MAX     0x100000u
#define MB_W_TAPE       0x800000u
#define MB_TAPE_MAX     0x400000u
#define MB_W_DRAM       0xC00000u
#define MB_W_FB         0xD00000u

#endif
