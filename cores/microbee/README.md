# Microbee core (experimental)

The Microbee, the Australian Z80 home and school computer of the 1980s (Applied Technology / Microbee Systems), as a community-built
large core, ported by [Mikey351AU](https://github.com/Mikey351AU) with Claude's help from [diegov-au/MicroBee_MiSTer](https://github.com/diegov-au/MicroBee_MiSTer)
(GPL v2 or later) by way of their own MEGA65 port (not published yet). It is **experimental**: no support is promised (see CONTRIBUTING.md). The user's guide is the manual, section 11.24
(`docs/manual/11-cores.md`).

## The machine
- Models (F5 `Model`, at next reset): `CIAB Standard` (64K Computer-in-a-Book), `CIAB Premium` (colour, Alpha Plus video),
  `32K IC` (ROM BASIC, WordBee, Telcom; the default) and `Premium 128K` (optionally with 512K DRAM).
- Z80 at 3.375 MHz, 6545 CRTC, light-pen keyboard, WD2793 floppy controller, Z80 PIO, cassette.
- Floppy drives A: and B:: `.dsk` (CPCEMU, standard and extended), raw `.ss8` (ss80) and `.ds8` (ds80), up to 1 MB, written back
  to the file. Tape: `.tap`.
- Parallel port, one device at a time: the Microbee joystick, the BeeThoven (AY-3-8910 sound card) or the BeeTalker (SP0256-AL2
  speech). Serial port: a USB mouse as the Microbee serial mouse, or a Hayes-style modem that dials telnet over the board's network.
- The SN76489AN for the empty socket of the Premium main board (setting, `Not fitted` by default).

## ROMs (not in the repository)
In `cores/microbee/roms/` beside `microbee.cor`:
- `boot0.rom` (required, 36,864 bytes): `bn54.rom`, `character_4k.rom`, `basic_5.22e.rom` and `bn56.rom` joined in that order
  (Windows `copy /b bn54.rom + character_4k.rom + basic_5.22e.rom + bn56.rom boot0.rom`, Linux / macOS
  `cat bn54.rom character_4k.rom basic_5.22e.rom bn56.rom > boot0.rom`).
- `boot1.rom` (WordBee, 8,192 bytes) and `boot2.rom` (Telcom, 4,096 bytes): optional, for the `32K IC`.
- `al2.bin` (2,048 bytes): optional, the SP0256-AL2's internal ROM, for the BeeTalker.

Where to get them is in the manual, 11.24.2.

## What works (C64 Ultimate, core 0.4.3 on this host copy, HDMI)
- The machine boots (boot ROM, BASIC); disks: boot from A:, swap B:, write-back; the 80x25 status line.
- Keyboard (F1 is ESC, the other missing keys in the manual, 11.24.5).
- Microbee joystick (several games); BeeThoven (its composer, BASIC tunes, a PT3 / MOD / AY player); BeeTalker speech;
  the SN76489 (VGMTRACK, EPSGMOD); the modem (AT commands, telnet to an outside host over DHCP); the USB mouse as the serial mouse.

## Not tested yet / not done
- On the board: the tape (`.tap`) and the A/V port's analogue picture (the frame buffer's scan-out, as the CPC's).
- Raw ds40 images (409,600 bytes, the size of ss80) are read as ss80; ds82 / ds84 and the HD formats are not supported.
- WAV tapes; the hard-disk (HD) variant.
- Writes to the SN76489 do not hold the CPU as the real chip's READY does (neither does ubee512); it cannot be read.

## How it is built
- `rtl/` is the MiSTer core as changed for the MEGA65 port and for this host (`ifdef MBEE_TRX`), with `wd1793.sv` and `tv80`; our own
  `mb_beethoven.v`, `ay8910.v` (written from lvd2's AY-3-8910 model made from die photos, compared with it clock by clock in simulation)
  and `mb_sn76489.v`. Every file's origin and licence: `rtl/NOTICE`.
- `trx/` is ours: `mbee_core.v` (top), `mbee_regs.v` (register map, id `MBEE`), `mbee_win.v` (the app's ROM and disk window),
  `mbee_dram.v` (the Microbee's DRAM, up to 512 KB, in the DDR2 behind a cache), `mbee_pixw.v` (picture into the frame buffer),
  `mbee_keys.v`, `mbee_blk.v` (disk sectors), `mbee_talker.v`, `mbee_modem.v`, `mbee_mouse.v`, `mbee_ce.v`, `mbee_ddr_mux.v`, `mbee_afifo.v`.
  The audio hand-over is `cores/zx/shared/zxcpc_audio.v`, read in place.
- `layer2_microbee.v` is the layer-2 top. `mono/` is the large-core flow and host copy of `cores/cpc/mono` (`mono/host/FROM`);
  `mono/build_mono.tcl` builds it with Vivado 2022.2, `mono/core.toml` describes it.
- `app/` is the core's own SDK app (SDK 0.6.3): `lib/mbee.cc` (ROMs, hooks, settings), `lib/mbee_disk.cc` (disk images),
  `lib/mbee_talker.cc` with `lib/sp0256.cc` (the speech chip, from ubee512), `lib/mbee_modem.cc` (the telnet modem),
  `desc.toml` (menu data), `gateware.toml` (register map), `sdk.toml` (what it is linked from).
