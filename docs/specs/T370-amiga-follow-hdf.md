# T370 — Frame follow holds the picture's geometry, and the Amigas' hard disks work on Kickstart 1.3 and 2.04

**Status:** IN PROGRESS (2026-12-26). Part A (frame follow, issue #1): built and simulated, no Vivado run, no board. Part B (hard disks, issue #2): built and committed; the boot in the emulator is RED (hand-over 3); no Vivado run, no board.
**Repo:** trx64-mc/amiga, branch `frame-follow-and-hdf` (from 5b9d4f7). Nothing in the SDK or the platform changes.
**Number:** T370.
**Origin:** GitHub issues #524 and #525 (moved here from trx64-mc/amiga #1, rsn8887, and #2, 66dude).
**Depends on:** T188, T234 (Frame follow), T295 (HD2), T362 (driver disk).
**Milestone:** M3.

---

## §1 The problem

**A. Issue #1.** With `Frame follow` On an LG FreeSync monitor goes black every few seconds; on MiSTer (`vsync_adjust` 1 and 2) it does not.

- P1 The number of lines changes from frame to frame. `host/hdmi_timing.v` at 5b9d4f7: at every frame start `fe <= fe_n` (line 193), `pad <= fe_n` repeats 1..16 front porch lines (185), `skip <= -fe_n`
  leaves 1..8 back porch lines out (187); `fe` is a quarter of the phase error in whole lines (142-153). The pixel clock (148.150412 MHz at 1080p) and the pixels per line (2638) never change. T188's own bench
  has `fe=[-1..1]` for a steady 313 line PAL screen and `[-5..-2]` for a 312 line one: 1124, 1125, 1126 lines in turn, i.e. the frame time jumps by 0.09 % and more, for ever. A monitor that
  measures its mode by counting lines takes each change for a new mode.
- P2 Only the three 50 Hz television rows follow; an NTSC machine on a 50 Hz row is far outside -8 .. +16 lines.
- P3 A pause (menu) drops the correction to 0: a change of length again.

MiSTer (Main_MiSTer `video.cpp`, `video_mode_adjust`; `sys/pll_hdmi_adj.vhd`): when the core's frame time changes, the pixel clock is computed as line x lines / frame time and the PLL is set once; the totals stay.
`vsync_adjust=2` also sets bit 15 of the PLL words, and `pll_hdmi_adj` then moves the PLL's fraction in small steps until frequency and phase hold. The totals never change from frame to frame.

**B. Issue #2.** `HD0` to `HD2` are not there on Kickstart 1.3 and 2.04 (A500).

- P4 The A500 core gives the drives through an A600/A1200's Gayle IDE port at `$DA0000` (`cores/amiga/rtl/src/minimig-aga/gary.v` `sel_ide`, `gayle.v`; HD2 on a second port at `$DA1000`). A driver for it is in
  the Kickstarts of the A600 and A1200 (2.05, 3.0, 3.1 for those machines), not in 1.2, 1.3, 2.04 or the A500's 3.1: nothing in the machine ever looks at the port. The core offers no boot ROM: `$F00000` reads 0
  (`minimig_sram_bridge.v`: no bank selected) and the only autoconfig board is the fast RAM (`cpu_wrapper.v`). HDToolBox names the missing `scsi.device`; that is the expected answer.
- P5 Kickstart 1.3 has only the old file system (OFS) in ROM. A partition with the fast file system needs one in the image's RDB (HDToolBox and HDInstTools put it there) or it stays unreadable even with a driver.

## §2 Scenarios

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P1 | A steady PAL screen (313), a cleared LOF (312), interlace: every frame has the row's lines, the lines differ by at most one pixel, no frame twice or dropped once locked | `cores/amiga/sim/hdmi_timing/run_follow.sh` | by hand, Verilator |
| S2 | P1 | sync pulse, back porch, active area are the row's in every line and frame | same | same |
| S3 | P2 | PAL to NTSC and back: one long frame, then the new rate held; a rate the row cannot show: the table's row | same | same |
| S4 | P3 | The core stands (menu): the frame does not change at all | same | same |
| S5 | P1 | `Off` is byte for byte the table's row | `run.sh`, `run_follow.sh` last line | same |
| S6 | P1 | The reporter's monitor keeps the picture for 10 minutes, Shadow of the Beast and Pinball Dreams scroll without a hitch | monitor | board |
| S7 | - | Both cores route, WNS >= 0 | report lines | CI |
| S8 | P4 | A500, Kickstart 1.3 and 2.04: HD0, HD1, HD2 are on the Workbench and boot, no driver disk | FS-UAE, then board | open |
| S9 | P4 | A Kickstart that has its own `scsi.device` starts as today (no second driver) | FS-UAE, unit | open |
| S10 | P5 | `Create blank HDF` on Kickstart 1.3 makes an image 1.3 can use | FS-UAE, unit | open |

## §3 Decision

- **D1** The pixel clock and the lines are the row's; the length of the line carries the rate. 1080p at 50 and at 60 Hz are the same clock and the same 1125 lines and differ only in the front porch (CEA 31 and 16),
  so one row reaches from 47 to 62 Hz without a change of the synthesizer. A new clock per rate, as MiSTer does, lost: the CDCE has only integer N/M and its registers are written by I2C, so every change drops the
  TMDS clock.
- **D2** The core's frame is measured (mean of 32), divided by the lines; the remainder r makes the first r lines of each frame one pixel longer. Phase: every 16 frames, 1/256 of the error, at most two pixels a line.
- **D3** The added pixels stand at `cx` = 1 in the front porch, so nothing behind `hdmi_timing` sees another numbering (the data island starts at `cx` 4, the layers at 8).
- **D4** No core event: the last geometry stays. A rate outside the row's reach (line shorter than an 8 pixel front porch, or longer than 17/16): the table's row, as `Off`.
- **D5** All rows follow. A 60 Hz row therefore follows an NTSC machine and never goes to 50 Hz (a screen that cannot show 50 Hz); a 50 Hz row follows both. `Off` is unchanged and stays the default.
- **D6** The InfoFrame names the 60 Hz code (4, 16) while a 50 Hz television row runs near 60 Hz.

### Part B, the design for the next agent

- **D7** The driver is [lide.device](https://github.com/LIV2/lide.device) (Matthew Harlum, GPL-2.0-only; its mounter by Toni Wilen, Stefan Reinauer and Matthew Harlum, BSD-2-Clause), read at commit `e0f840817f5d3ab1eb0d76f25ae4ca8c5d352941`. It has what is needed: Kickstart 1.3
  with autoboot (`3rdparty/mounter/mounter.c` `AddNode`: a hand-made BootNode for V34), file systems from the RDB, a made-up ConfigDev for a machine without autoconfig (`FAKE_CONFIGDEV`), and a build for a ROM at `$F00000`
  (`Makefile` `AMIGAPCI_ROMBASE`, `romtool build -t ext -e 0xF00000`). exec looks for resident modules in `$F00000`-`$F7FFFF` on 1.3 and on 2.04 (to be proven in the emulator, S8), so no autoconfig board is needed.
- **D8** A build variant of ours in `vendor/lide/` with a patch: `BOARD_BASE 0xDA0000`, `NEXT_REG 4`, `CHANNEL_0 0x0000`, `CHANNEL_1 0x1000`, `ATA_CHANNELS 2`, word transfers, `NO_AUTOCONFIG`; not `TF_IDE` (it writes an
  alternate status register at `+0x1018`, which here is drive/head of the second port). With two channels HD2 needs no IDEFix97.
  To check first against `nanomig.v`: IDENTIFY (`EC`), READ/WRITE (`20`, `30`), SET MULTIPLE (`C6`), READ/WRITE MULTIPLE (`C4`, `C5`) are the commands lide sends; 256 sectors a command (count 0) against the 8 bit `ide_sector_cnt`; whether
  IDENTIFY word 49 offers LBA (the engine computes from CHS; without the bit lide uses CHS by itself, and then its limit is 16 bit cylinders).
- **D9** The ROM is visible at `$F00000`-`$F0FFFF` only (64 KB). Place: DDR2 above the 8 MB of `amiga_mem.v`, one address bit more on the chip port (A500: the tag grows from 9 to 10 bits, about one block RAM more, WNS to watch; the A1200's address is
  wide already), decoded in `gary.v` / `minimig_bankmapper.v` / `minimig_sram_bridge.v` like `sel_kick`. The free place among the application's windows is not yet looked up (`gateware.toml`).
  Alternative: 32 KB of block RAM (8 tiles), no DDR2 change.
- **D10** The application writes the driver there when it loads the Kickstart, and only when that Kickstart has no `scsi.device` of its own (S9); else the place is zeros. The driver is a record of the `.cor`, as the driver disk is.
- **D11** 1.3 and FFS: we ship no file system of Commodore's. An image with FFS in its RDB works. `Create blank HDF` must make OFS when a 1.x Kickstart is loaded; OFS of 1.3 has 25 bitmap blocks and no extension, so a volume ends at
  about 50 MB (25 x 4064 blocks of 512 bytes) - to be measured. `Mount folder` makes FFS and stays for 2.04 and later.

## §4 Out

Part A: nothing. A proposal for the platform: its copy of the same file (`blocks/host-platform/large-core-host/variants/amiga/hdmi_timing.v` and `mode_req.v` in trx64-mc/sdk-foundation) should take this version, so that a new Amiga-like core starts with it.

## §5 Decisions taken while building

- 2026-12-26, first round of `run_follow.sh` (all 6 runs, 32 min): FAIL on three rate checks (21.5, 30.4, 84.6 ppm off, limit 20); no frame twice or dropped, geometry held. Cause: the checks began while the phase still settled
  (300 to 600 frames after a change of rate). Limit unchanged, settling raised to 1500 frames, second round of the two runs concerned: `PASS hdmi_timing follow`. Runs 3 to 6 passed in the first round.
- 1080p, locked: PAL 313 `2967737..2967761 px` (24 px = 8 ppm), LOF cleared `2958249..2958276`, interlace `2963001..2963025`, NTSC 262/263 `2494397..2494419`; changed in about 1 frame of 16; `shown twice 0, not shown 0`; the menu: not one pixel.
- During a change of rate below 1.2 % the frame moves by at most 9869 px in one step (9 px a line, 312 / 313 lines) with the lines kept; between 50 and 60 Hz one long frame.
- `Off`: `PASS hdmi_timing amiga: 10 modes, 3 refused (FOLLOW 1)`, `3 modes, 0 refused (FOLLOW 0)` (iverilog, the files directly, not `run.sh`: it needs the stage). iverilog found `r60` used before its declaration; moved after the Verilator runs, no change of function.
- Size (yosys, `hdmi_timing` alone, FOLLOW 1 against 0): about +470 LC, +510 FF per core. Not compared with 5b9d4f7. Timing at 150 MHz: open, Vivado.
- Not run: `ci/lint.sh core:amiga`, `core:amiga1200` (no SDK in this worktree); `ci/lint.sh tree` was green.

## Part B, second session (2026-12-26): proofs, what is built

**Proofs (from sources, no run)**
- PR1 exec starts a resident at $F00000. Read from the ROM files: the list of address ranges for resident tags is `00FC0000 01000000 00FC0000 01000000 00F00000 00F80000 FFFFFFFF` in 1.2 (33.180) and 1.3 (34.5) at $FC04F4,
  `00F80000 01000000 00F00000 00F80000 FFFFFFFF` in 2.04 (37.175) at $F80310 and $F80414, the same in 2.05 and 3.1. So a plain `$4AFC` tag with RTF_COLDSTART, priority 10, is enough: no autoconfig board, no DiagArea in a ROM.
- PR2 The `$1111` check is there too (`lea $F00000,a1; cmp.w #$1111,(a1); jmp 2(a1)`, 1.3 at $FC00F6, 2.04 at $F80104) and is the WRONG hook: it jumps before the machine is set up. Our ROM begins with 16 zero bytes. A `romtool -t ext` header was not used for that reason.
- PR3 No `scsi.device` string in 1.2, 1.3, 2.04; it is in 2.05 ($F86288), 3.1 A600 and A1200. That string is the test for D10.
- PR4 Autoboot. 1.3: `mounter.c` AddNode enqueues a BootNode by hand whose ln_Name is a ConfigDev with ERTF_DIAGVALID and a DiagArea in RAM (`device.c` CreateFakeConfigDev; its boot code runs `dos.library`'s init, `bootblock.S`). 2.04: AddBootNode. That the 1.3 strap takes it is read
  from the driver's source only: the emulator run has to show it.
- PR5 The IDE engine against lide (nanomig.v, ide.v, ata.c): IDENTIFY EC, SET MULTIPLE C6 (word 47 says 32: 32 sectors = 8192 words, the size of ide.v's buffer), C4, C5 are served. Word 49 has no LBA: lide uses CHS and the engine computes from the same RDB geometry.
  No drive on a port reads $FF: lide leaves the port at once. An absent slave beside a master: the engine answers with the abort error, lide gives it up. No interrupt is used.
  Three things did not fit and are changed in the driver: a count of 256 is sent as 0, which the engine takes as 0 sectors (now at most 128); above 8 GB lide makes up a geometry, wrong with CHS (now not); 32 bit data moves (now words).
  Found on the way, not touched: the engine answers READ SECTORS (20) with a count above 1 as a write from the second sector on (`ide_cmd == 8'hc4` is the only read continuation). lide sends 20 only when SET MULTIPLE failed.

**Built, committed on `frame-follow-and-hdf`, not simulated, not linted**
- `shared-folder` (809a1e3) is merged.
- 7957939 gateware, both cores: `gary.v` `sel_hdrom` (CPU read of $F0xxxx, not while Agnus has the bus), `minimig_sram_bridge.v` `hdrom` -> address bit 23, `minimig.v`, `amiga_core.v`, `amiga_mem.v` (chip port 23 bits, A500's tag 10 bits instead of 9).
  Place: DDR2 byte 0x800000 of the window (application: the same offset as `AM_W_ROM` 0x780000 + 0x80000), 64 KB; 0x800000-0x8FFFFF was free (ADF from 0x900000). Read only for the Amiga.
- e5cde15 `vendor/lide/` with NOTICE, `tools/lide_rom.py build | check`, `vendor/lide/bin/lide.rom` 25,852 bytes, sha256 b72cdbb317443c57..., built twice alike in `liv2/amiga-gcc@sha256:570461426e8e...` (gcc 6.5.0b). PROVENANCE, LICENSING.
- Area estimate, not measured: A500 one to two RAMB18 more (tag 2048 x 10 in two copies) and some ten LUTs; A1200 no block RAM. WNS open: the tag compare of the A500 is one bit wider.

**D11 replaced, proposal:** `Create blank HDF` under a 1.x Kickstart makes one old format partition (DOS\\0). pfs3aio was checked: BSD-4-Clause, its readme says OS 1.x, 68000 and up, builds with the same compiler. It would allow large disks, but the application would have
to write a PFS3 volume itself (Format of 1.3 cannot), and it takes memory on a 512 KB machine. The old format needs nothing in memory, 1.3's own Format can make it again, and every later Kickstart reads it. Its limit is the 25 bitmap blocks of the root (about 49 MB; to be shown).

## Part B, third session (2026-12-26): application, blank image, engine repair, tests

**Decisions**
- D12 The application reads `hd-driver/lide.rom` from record 8 of the .cor (`core_file_from_cor`, SHA-256 checked), not from the core's folder on the stick: an old or edited file there cannot be used. Read once, kept for later resets. Record 8 also carries lide's licence.
- D13 `am_release` is the one place that writes `$F00000` (every start, reload, choice, config and reset ends there). 64 KB always: the driver, or zeros.
- D14 `Create blank HDF` with Kickstart 1.x (header version below 36 in the window): DOS\\0. Limit from the layout: the root block has 25 bitmap pointers, a bitmap block maps 127 x 32 = 4064 blocks, 2 blocks are reserved: 101,602 blocks = 100 whole cylinders of 1008 (51.6 MB).
  Above that more partitions of one size, DH0 to DH3, 197 MB in all; default 50 MB. More than four was left out: every mounted volume costs memory on a 512 KB machine.
- D15 The 0x20 fault is real: `nanomig.v`'s continuation knew only C4 as a read. Proven with the old file in `run_ide.sh` (OLD=): "command 20 of 33 sectors: 1 sectors read, 32 written". Repaired in both cores.
- D16 lide's `ata_wait_ready` waits for "not busy" only: the port has one status for both drives, and after the IDENTIFY of an absent slave it is 01 (ERR, no RDY) until the next command. Without this every read of HD0 with HD1 empty would have ended in a time-out.
- Not repaired, not asked: a sector count of 0 (256) is answered as 1 sector (20, 30) or not at all (C4, C5); lide sends at most 128.

## Hand-over 2 (done, see the third session)

1. **Application** (both apps): `lide.rom` as a record of the `.cor` like the driver disk (`cores/<id>/share_disk_stage.py`, `install_stage` in core.toml; look first whether one stage script may write two records). At every start and cold reset, after the Kickstart is in and before the
   release (`am_release`, amiga.cc:512, or behind the rom_set): look for `scsi.device` in the Kickstart in the window (`AM_W_ROM`, 512 KB); without it write lide.rom and zeros up to 64 KB to 0x800000, with it 64 KB of zeros. The zeros must always be written: DDR2 content is random. No setting.
   If the record is missing: zeros and one console line.
2. **Blank image**: `cores/*/app/lib/newhdf.cc` (`nh_layout`, `nh_begin`, `nh_step`) writes the fast format; add the old one for a loaded Kickstart below 36, default size and refusal text for the limit. `test_newhdf.cc` beside it.
3. **README** "Hard disks": 1.3 and 2.04, no HDToolBox and no driver disk, HD2 needs no IDEFix97 with this driver; images with the fast format need a file system in their RDB on 1.3.
4. Core version of both cores 0.10.0 (still 0.9.0). SDK 0.8.3 was not released at 2026-12-26; stay with 0.8.2 until `gh release view` finds it. `tools/lide_rom.py check` into `ci/lint.sh tree` beside `share_disk.py check`.
5. **One round**: bench of gary + bridge + amiga_mem for $F00000 (hit, miss, neighbour lines of 0x000000 and 0x800000 do not alias, writes ignored, dbr), bench of nanomig's IDE with lide's sequence (EC, C6 32, C4 and C5 with 1, 31, 32, 33, 128, slave absent, second port);
   `cores/amiga/sim/run_mem.sh` (its bench drives a 22 bit `addr`), `run_share.sh`, amiga1200 `memfuzz`, `memstall`, `wide` (the same port); lint for implicit nets; `ci/lint.sh tree`, `core:amiga`, `core:amiga1200`.
   Emulator: the image `share-emu` no longer exists on the builder (`amiga-emu` does; `tests/share/emu/build.sh` needs `.sdk`, which this worktree lacks: `tools/sdk_pin.py --fetch`). FS-UAE model A500 with Gayle at $DA0000, ROM at $F00000 and second port: patch.py, not started.
   Kickstart 1.2, 1.3, 2.04, 2.05 and 3.1 files are in the owner's BIOS backup folder on the Mac's desktop (person's own files, never into git).

| # | State |
|---|---|
| S8 | gateware and driver written, PR1-PR5 read; no run |
| S9 | rule known (PR3); application open |
| S10 | open |



## Hand-over 3 (2026-12-26): stopped after the second round, S8 is RED

Both rounds of the owner's rule are used. Green: decoder, IDE replay (76 commands, both cores), cache fuzz of both cores, `ci/lint.sh tree`, `core:amiga`, `core:amiga1200`, both apps linked. Red: the emulator (tests/hd/emu/run.sh), all three starts.
- What it shows: exec starts the driver at $F00000 on 1.3 and 2.04 (PR1 holds). On 1.3 the pc stays in $F016DA-$F016F4 for 240 s: `ata_read`'s `ata_wait_drq` after a READ command; the drive was identified. Each wait lasts about 40 s of emulated time, then the next read. On 2.04 the
  driver gives up after a while and the machine idles in exec ($F813A8); nothing booted.
- NOT known: whether the driver or the emulator is at fault. A candidate read in FS-UAE, not proven: `gayle_hsync` is `hsync(drive 0) || hsync(drive 2) || ...`; while a drive of the first port has an interrupt nobody took, the second port gets no tick and its drive stays BSY. It would explain HD2 only.
  The replay in tb_ide.sv (real engine, same registers, same order) does not show the fault. It is not the driver's compiled code.
- Never run: the real gateware model with the real Kickstart 1.3 and lide.rom (`run_l2.sh BOOT=1 IDE=1 ... +HDF= +HDROM=`). It stopped at my set-up: ADF= must be a file of even length. This run decides the question above, because no emulator is in it.
- Next: (1) that run; (2) one emulator start with only HD0, then IDE_LOG 2 in ide.cpp, to see the command that hangs.
- Do not merge or give to testers before S8 is green. Kickstart copies, scratch and images on the builder are removed.

| # | State |
|---|---|
| S8 | RED in the emulator, see above |
| S9 | unit PASS (`amiga_hdrom`, `a12_hdrom`): zeros for a Kickstart with scsi.device; not run on a machine |
| S10 | unit PASS (`amiga_newhdf`, `a12_newhdf`: layout read back by an independent checker); no Kickstart has mounted the image yet |

The frame-follow bench was repeated once with its last edit: t370-logs/follow.log.

## Part B, fourth session (2026-12-26): the cause of the red S8

- **The decisive run** (the core's gateware in Verilator, Kickstart 1.3 34.5, lide.rom at $F00000, HD0, HD1 with three partitions, HD2, every IDE access in a trace): the driver reads. IDENTIFY and SET MULTIPLE of three drives and the absent slave at 2.53-2.83 s,
  each READ MULTIPLE is answered with status 48 at the driver's first look and 256 words, status 40 after it. 1.3 mounts all five partitions (5.2, 6.9, 8.4, 9.6, 11.1 s), opens the AmigaDOS window at 13.9 s and loads the program named in HD0's startup-sequence.
  So the driver and the engine are not at fault; the stand-still in `ata_read` exists only in FS-UAE with our patch (its IDE model). Which line of the emulator does it was looked for in the source and NOT found (excluded by reading: the second port's tick, the CHS arithmetic, the splitter,
  the register map, the geometry). The emulator does not have our engine, so it could not have proven S8 either: `tests/hd/emu` is removed.
- **Second fault, in the test itself**: `hdtest.c` could never have passed. The compiler puts its strings in front of the code, the Amiga starts a program at its first byte: "Software error - task held". Repaired with a branch as the first instruction.
- D17 S8 and S9 are proven on the core's own gateware: `tests/hd/run.sh` (about 1 simulated second in 8 to 10 minutes; a case is 14 to 20 s).
- D18 A sector count of 0 is 256 sectors in the engine of both cores (f56bd5e). `run_ide.sh`: `PASS tb_ide: 88 commands, 3272 sectors read, 1614 written`, both cores. lide still sends at most 128. New bitstreams for both cores (they are needed for $F00000 anyway).
