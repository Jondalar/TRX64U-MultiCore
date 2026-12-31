# T53 — Ultimate 64 Elite II (XC7A100T) build

**Status:** BUILDING: released with 0.4.0 on 2026-12-30, tested by users on XC7A100T boards (#511); open: 4 low findings and the installer's name check (section "Release"). Before: on branch `t53-100t` (Alex, 2026-12-25; a tester with a 100T board and a USB-Blaster is there): section 8 is the work. Before: LIFTED (Alex, 2026-11-20, translated: "T53 is lifted - we are seeing 100T machines at the users right now. REMEMBER: we have to prepare for it! The emulator should build it too. As soon as we can test a 100T bitstream we have to adapt the structures to 50T+100T, universal packages so to speak"). Until then: ue2emu builds the 100T machine (its S46/S47, ordered 2026-11-20); the packages, the updater and the `.txu` stay 50T until a 100T bitstream can be tested. History: placeholder (Alex, 2026-11-01: "that is only a placeholder until we know the 100T geometry ... that only comes with the C77 board, which comes out from February or so"): stage `bit-ue2` stays; no board has a 100T yet. **2026-11-15 sync:** the stage still exists, but in this repository it builds the host, not `designs/c64_basic` (which is not here): `ci/bitstream.sh ue2` (part xc7a100tfgg484-1, `_100t` files, on dispatch with ue2, tag or release/* branch, `ci/children.txt:28`); §1 and §2 describe the old monolith build and are history. Spec body records the task as dropped (Alex 2026-10-04, ADR-0015) and TODO.md has no T53 row. Spec 2026-10-03, branch `t53-ue2` (on top of `t31-ci`). **Task:** TODO.md T53 (M1, RC item).
**Shares with:** T31 (the pipeline stage `bit-ue2`), T49 (the update package carries both bitstreams),
T15 (boot ROM picks the app address by FPGA type), T50 (updater picks the bitstream).
Evidence: Gideon's public constraints (GitHub issue 615, copy in the tools fork `pinmap/c64u_gideon_issue615.xdc`),
the headers of his `external/u64e2_50t.bit` / `u64e2_100t.bit`, Vivado's package data for both parts
(run on the NAS, section 2), `update_u64ii.cc`, `bootloader_u64ii.c`. No UE2 hardware is here; no UE2 VHDL of
Gideon's beyond the files the app repo ships was read. Gideon's UltiSID, Copper and lp_filter sources were not opened.

## 1. Goal

`designs/c64_basic` builds for the XC7A100T-FGG484-1 as a second bitstream, `c64_basic_100t.bit`, by the pipeline's
optional last stage. CI build only: whether it runs on a board is for Mike (has a UE2) and Till (two) to say.

## 2. Is the UE2 wired like the C64U? Evidence

| Evidence | Reading |
|---|---|
| One XDC, titled "C64 Ultimate / U64 Elite II constraints" (issue 615) | Gideon publishes one pin file for both boards |
| Both `u64e2_50t.bit` and `u64e2_100t.bit` carry the design name `/u64_mk2_artix`, Vivado 2024.1, built 2026-09-10 11:00 and 11:05, parts `7a50tfgg484` and `7a100tfgg484` | one source tree and one constraint set, built for two parts |
| **Vivado package data, both parts** (`get_package_pins`, 484 balls each): the same 484 ball names; for every ball our design uses (259 `PACKAGE_PIN` in `pins.xdc`, `gtp_pins.xdc`, `usb_pins.xdc`, `constraints/c64u.xdc`, plus the 49 DDR2 pads of `mig_ddr2.prj`): **identical bank and pin function on both parts, none differs** | the footprint is compatible for everything we constrain |
| The 35 balls whose function differs between the parts are all `NC` on the 50T and bank 13 I/O on the 100T (bank 13 does not exist on the 50T package) | extra I/O the C64U board never uses; whether the UE2 board routes anything to them is not known, and our design does not touch them |

Conclusion: **same pin file, same part package, only the FPGA size differs.** `pins.xdc`, `gtp_pins.xdc`,
`usb_pins.xdc`, `c64_core_ooc.xdc` and the MIG pin map are used unchanged. T49's earlier remark "the UE2 has another FPGA and
pinout" is the FPGA only. An own pin file is not needed. The check is repeatable: `tools/pincheck.tcl`
(section 4).

## 3. What does differ, and what the build has to do

1. **Part**: `xc7a100tfgg484-1` for synthesis, the out-of-context C64 core, the IP cores and the MIG.
2. **MIG project file**: `constraints/mig_ddr2.prj` names `<TargetFPGA>xc7a50t-fgg484/-1</TargetFPGA>`. The build
   writes a copy with the part replaced into the build directory (no second file to keep in step) and hands that
   to the IP.
3. **Capabilities**: bits 29:28 of the capability word are the FPGA type (`CAPAB_FPGA_TYPE`, `itu.h`): 2 = 50T,
   3 = 100T. Ours is `0x25C40222` (type 2). The 100T build sets type 3 (`0x35C40222`). That is how the app
   (`getFpgaType()`) knows the board: the updater (`update_u64ii.cc`: type 2 writes bitstream at 0x000000 and app
   at 0x220000, type 3 the 100T bitstream and the app at **0x3C0000**), the flash driver (`w25q_flash.cc`), the
   `.u2p` handling and **our boot ROM** (`bootrom.c:380`: type 3 loads the app from 0x3C0000, as Gideon's loader).
   A 100T bitstream with type 2 would send the updater and the boot ROM to the wrong address: the type is part of
   this item, not optional.
4. **Caches**: the Vivado IP cache key (`trx_ip`) does not contain the part; for a part other than the 50T it does
   (the 50T keys stay as they are, so the existing cache is not thrown away). The out-of-context checkpoint key
   already contains the part.
5. **Build directory**: `TRX_BUILD` (default `build`) so a 100T build next to a 50T one does not overwrite it.
6. **Flash**: the 100T bitstream is 3.6 MB (device constant, not design dependent), the app slot starts at 0x3C0000
   (3.75 MB): it fits. Nothing here writes a flash.

Not different: DDR2, flash chip, HDMI GTP lanes (quad 216, four lanes on both parts), clocks, USB PHY, Ethernet.
Timing: the same speed grade (-1); a larger device only spreads the placement.

## 4. Build, tools, pipeline

- `designs/c64_basic/build.tcl` reads `TRX_PART` (default `xc7a50tfgg484-1`) and `TRX_BUILD`; the FPGA type
  parameter of `top.v` follows the part (`synth_design -generic`).
- `tools/pincheck.tcl`: the package comparison of section 2 for any two parts plus every ball of our constraint
  files; `tools/pincheck.sh` runs it in `vivado-env` on the NAS.
- Pipeline (`T31-ci-pipeline.md`): stage `bit-ue2` runs `ci/bitstream.sh ue2` **after `package`**, only for a
  `workflow_dispatch` with `ue2: true`, a tag `v*` or a `release/*` branch. Alex, 2026-10-03: development builds the
  50T only; the 100T comes "at the end, when the thing is round"; it never blocks or fails the 50T result. For T53
  itself one dispatched run proves the build and its timing.
- Gate: WNS >= 0, as for the 50T. Utilisation and timing reports are kept as `c64_basic_100t.*.rpt`.

## 5. The update package (T49)

Gideon's `update.ue2` carries `u64e2_50t.swp`, `u64e2_100t.swp` and one `ultimate.app`; the updater picks by
`getFpgaType()`. Ours does the same: the `.cfw` carries `c64_basic.bit` (50T), `c64_basic_100t.bit` (100T) and one
`ultimate.app`, each as a blob in the T49 container; the updater writes only the blob that matches the running
FPGA (type 2: 50T bitstream at 0x000000, app at 0x220000; type 3: 100T bitstream, app at 0x3C0000) and refuses
before writing anything when the package has none for it. The app is one image for both (T31 decision 7). The
package stage's `manifest.json` and `manifest_100t.json` hold the sha256 of each blob. Until a 100T bitstream
exists for the commit, a package carries the 50T one only and a UE2 refuses (T49 decision 4).

## 6. Not done / needs a board

- Whether the bitstream configures and boots on a UE2 (Mike, Till). The type-3 capability and the 0x3C0000 app
  address are the places that would show a mistake first.
- Whether bank 13 balls carry anything on the UE2 board. Not needed for our design.
- UE2-only hardware differences that are not in the FPGA (none known; the UE2 shares the C64U's boards, Gideon's
  one pin file).

## 7. As built

**Dispatched run 362** (branch `t53-ue2`, pipeline with `ue2: true`, 2026-10-04): all six stages green, the 100T stage
35 min 13 s, published as `c64_basic_100t.*` and `manifest_100t.json` into the package `t53-ue2-949cf77d` / `t53-ue2-latest`.

| | XC7A100T (`c64_basic_100t.bit`) | XC7A50T (`c64_basic.bit`, run 357) |
|---|---|---|
| WNS / WHS | **+0.133 ns** / +0.009 ns (0 failing endpoints of 67546) | +0.148 ns |
| Slice LUTs | 26,574 of 63,400 (41.9 %) | 26,511 of 32,600 (81.3 %) |
| LUT as memory | 1,341 of 19,000 (7.1 %) | |
| Slice registers | 27,979 of 126,800 (22.1 %) | 27,981 of 65,200 (42.9 %) |
| Block RAM tiles | 60 of 135 (44.4 %) | 60 of 75 (80.0 %) |
| DSP | 13 of 240 | 13 of 120 |
| Bonded IOB | 178 of 285 (62.5 %) | 178 of 250 (71.2 %) |
| GTP / MMCM | 4 of 4 / 5 of 6 | 4 of 4 / 5 of 5 |
| File | 3,163,142 bytes (fits below 0x3C0000 = 3,932,160) | 1,732,365 bytes |

Same design, the same 178 I/O, so the netlists differ only in the part and the capability word. Vivado steps of the
100T run (elapsed): the C64 core out of context 7:14 and the two IP cores 0:47 and 2:48 (all new for this part, the 50T
ones come from the cache), the top synth 6:59, opt 0:59, place 6:42, phys_opt 0:42, route 3:56, phys_opt 0:38,
bitstream 0:55; about 34 min of the job's 35. Place and route took about as
long as on the 50T (6:42 + 3:56 against 5:46 + 3:30) although the device is twice the size.

The only warnings new for the 100T are the MIG's `Mig7series 79-144` ("Invalid Input Clock Period 200, setting to
200.02"), which the IP generator prints when it is made for the first time for a part; the 50T IP came from the cache.

Gaps this leaves open: no UE2 board test (Mike, Till); the type-3 capability and the app address 0x3C0000 are
checked by reading the code, not on a board; `pincheck` shows the 35 bank-13 balls the 100T has beyond the 50T,
which the design does not use.

Earlier failed 100T runs on the CI branch (353, 355) were not a 100T problem: `t31-ci` did not yet read `TRX_PART`
and `TRX_BUILD`, so Vivado built the 50T design and the stage then found no `build_100t/c64_basic.bit` and failed.

## 8. The first 100T package (2026-12-25)

A tester has an XC7A100T board and a USB-Blaster. Alex (translated): "can we do something to test from a program whether the board has the
same xdc", "then build a 100T version of the host", "make our blaster and recovery scripts work with the 100T too".

### 8.1 Decisions

- **D1 (Alex, 2026-12-25, translated):** "Let us make a test installer. 1) test install (your dry run) 2) install (really writing). Then it
  takes only one pass at his place."
- **D2 (Claude, told to Alex the same day, open to change):** "Install" is offered only after "Test install" passed in the same session and the backup of the
  whole flash on a USB stick or SD card was read back and is right. Before the first run on a real board a USB-Blaster is needed as the way back.

- **D3 (Alex, 2026-12-25, translated):** "our host has to know what it runs on, because the 100T divides the memory differently." One function is the only source of every flash address (`host/app/lib/flashregion.h`, `fw_reg()`, by capability bits 29:28); no caller decides by itself; an unknown part writes nowhere. The host shows the part to the person: F8 System status and one line in `/v1/report` (part, flash chip, the region addresses in use). What else depends on the flash drive's size (it starts at 0x580000 on the 100T and is 10,656 KB instead of 12,192 KB) is listed and shown to take its size from the drive. **Status: built.** The table and the writers (P2); the report line (`Board:` of `/v1/report` and the bug report: part, flash chip, the regions in use, `boardinfo_report_line`, no identifier of a chip); F8 tab 1's Board box shows the part. The drive-size audit: the drive's start and length come from `Flash::get_image_addresses` (Gideon's table, by FPGA type), the bitstream slot of the drive is 935 clusters on the 100T (`fh_board_bit_clusters`, shown in ue2emu as "bitstream 935, app 512, recovery 444", largest free run 697 clusters), the fast-start record and `faststart.cc` take the drive start from `fw_reg().drive_addr`, `CFW_BIT_MAX`/`STAGE_BIT_MAX` (8 MiB) hold the 3,825,788-byte bitstream, and `fh_free_lost`, `fh_compact` and the restore's check counted the bitstream slot as 536 clusters whatever the part: fixed (`fh_default_config`). The largest Application slot setting (1024 clusters) leaves about 133 clusters of the 2,664 of the 100T's drive beside the slots (50T: about 1,000): it fits, the room for files is small.
- **D4 (Alex, 2026-12-25, translated):** "add a box to tab 1 of F8: 50/100T, flash type. And also the fingerprints/keys of the chips." F8 System, tab 1 (Host menu) gets an information box "Board": FPGA (XC7A50T / XC7A100T), FPGA ID (the device DNA, 57 bits, hex; needs a DNA_PORT reader in the host gateware only, with a valid bit, "not available" on an older host), Flash (maker, type, size from the JEDEC ID; an unknown one shows its hex ID), Flash ID (the 64-bit unique ID, command 0x4B). Privacy: both IDs are on this screen only, never in `/v1/report`, the bug report, the log console, any REST/web answer or the installer's text report; the part and the flash type do go into the report. **Status: the gateware is built (`host/dna.v`, region `r_dna` of `host/ultimate_sys.vhd`, bench `host/sim/dna`); the box is built (`boardinfo.h/.cc`, `boardinfo_board.cc`, `hc_board_texts`, `hostui.cc` `build_board_data`): FPGA, FPGA ID, Flash (JEDEC table: W25Q80..W25Q128 and a hex ID for any other), Flash ID; an older host gateware or a chip that does not answer shows "not available". The box is two columns of two lines (left FPGA and FPGA ID, right Flash and Flash ID, little padding, the columns sized from the board's own texts), so it costs tab 1 about 56 px at 540 lines and 46 px at 480p, and only tab 1: its rows take a pitch of their own (22 against 26 at 480p, 26 against 31 at 720p and 1080p, 27 against 29 at 576p, no loss at 800x600), the rows' boxes shrink with it when tab 1 is up; tabs 2-5 keep the pitch they had without the box (their pictures are pixel-equal to origin/integration's at 480p, 720p and 1080p, `tests/hostapp/emu_f8_tabs.sh`; the render bench pins the pitch of tabs 1-4 at the six modes).** Registers of the DNA reader, byte wide, read only, at 0x10060930-0x1006093F (free before; an older host answers 0 there = "not available"): +0 ID 0xD4, +1 version 1, +2 status (b0 VALID), +4..+B the 57-bit DNA as a 64-bit little endian number (0 until VALID). DNA_PORT as UG470 (v1.10, table 5-42) and UG953 describe it: one READ cycle, then 57 SHIFT cycles, DOUT bit 56 first; CLK is the 100 MHz cpu clock, the limit for the -1 grade is FDNACK 100 MHz (DS181 v1.27, table 66). Cost counted from the code: 74 flip-flops and about 40 LUTs, no new clock.
- **D5 (Alex, 2026-12-25, translated: "And then build the host and one core, so that he has a coherent package to test."):** the first package holds the host and
  one core for the 100T. The coordinating session chose the Port Diagnostics core (`cores/diag`): it needs no ROMs and it tests the board itself (ports, picture, sound, LEDs).

- **D6 (Alex, 2026-12-26):** the 100T becomes a fixed part of 0.4.0. Asked "can we build the t100 in for good already?"; which cores first: 1) the maintained ones, the experimental ones after them, or 2) all at once: "Yes, 1. Then the rest." (translated).
  - The pipeline builds the host for both parts at every release; one installer (`.cfw`, `.ue2`) carries both, without the test menu; each part has its update (`.txu`).
  - The registry's `index-t100.json` gets the host and the cores; a core's entry may name both parts.
  - First VIC-20, PET, C16/Plus/4, C128, SuperCPU, Amiga 500 and Amiga 1200; then the experimental cores. `trx64u` for the 100T is TRX64-Ultimate's; until then Commodore's firmware is the C64 there.
  - Built together with the installer's new pages (#488): both change the same pages.

### 8.2 What was measured (Commodore's official 1.2.1 update, `c64u_v1.2.1.ue2`, sha256 62fa562a...)

- It holds two bitstreams of one design (`u64_mk2_artix`, Vivado 2024.1): `7a50tfgg484`, 2,192,012 bytes, and `7a100tfgg484`, 3,825,788 bytes.
- The I/O settings of both, decoded with Project X-Ray: the 250 I/O balls of the 50T have the same settings on the 100T, down to the raw feature
  set of each ball; 248 are used, the same ones. The 35 more balls of the 100T (bank 13) are not used. This does not show which signal a
  ball carries: two swapped balls with equal settings would not be seen. The GTP balls are not in this comparison; section 2 has them.
- Flash map of the 100T, in the flash table of its application (and `0x3C0000` in the updater's code):

| Region | 50T | 100T |
|---|---|---|
| Bitstream | 0x000000, 0x220000 bytes | 0x000000, 0x3C0000 bytes |
| Application | 0x220000, 0x1E0000 bytes | 0x3C0000, 0x1C0000 bytes |
| Flash drive | 0x400000, 0xBE8000 bytes | 0x580000, 0xA68000 bytes |
| Settings | 0xFE8000 | 0xFE8000 |

- Ours on the 100T, by the same distances below the application as `bootrom.c` uses: recovery program 0x380000, guard record 0x3BF000. The host
  bitstream has to end below 0x380000, so it must be compressed (an uncompressed one is 0x3A607C bytes).
- The host application of 0.3.8 is 1,745,752 bytes; the 100T slot takes 1,834,996. 89,244 bytes are left (#497, the packed host application).

### 8.3 Scenarios

| # | Scenario | Proof |
|---|---|---|
| S1 | "Test install" on a 100T under Commodore's firmware shows the FPGA type, flash chip, the installed bitstream's part and whether it is the 100T bitstream of 1.2.1, and writes nothing to the flash. | ue2emu, 100T machine: flash image before = after; board |
| S2 | It writes a backup of all 16 MB to a medium, reads it back and compares it. Without a medium with room it stops and says so. | ue2emu; board |
| S3 | It checks the package (sums, IDCODE of the bitstream, sizes against the slots of this FPGA) and shows each region it would write. | ue2emu with a good and a damaged package |
| S4 | "Install" cannot be chosen before S1-S3 passed in this session. | ue2emu |
| S5 | "Install" writes bitstream, recovery program, record and application to the addresses of the running FPGA, reads them back; the host starts. | ue2emu 100T and 50T; board |
| S6 | A 50T installs exactly as before; a package without a bitstream for the running FPGA writes nothing. | ue2emu 50T; byte comparison of the flash with today's installer |
| S7 | Host and boot ROM on the 100T: start from flash, guard, recovery program, own update by `.txu`, all at the 100T addresses. | `host/sim/flash_boot` type 3; ue2emu 100T; board |
| S8 | Way back: the backup of S2 goes back by the USB-Blaster with one script, which finds the FPGA by its IDCODE and refuses a file for the other one. | dry run without a cable; board |
| S9 | The 100T diag core starts from the host's menu on a 100T, shows its panels, and returns to the host menu; a 50T refuses this `.cor`, a 100T refuses the 50T one. | ue2emu 100T machine (`--board c64u --caps 34000226`) with a synthetic bitstream: the host's checks and the way back; board: the picture, the ports, the sound |

### 8.4 Work

- **P1 Installer** (`update_trx.cc`, `make_update.sh`): region table by FPGA type instead of the fixed macros, the two menu items, the whole-flash backup.
- **P2 Host**: `flashfw.h` regions by FPGA type (update, restore, guard, recovery program, health page), `txu` and `cor_pack` for the second IDCODE,
  size check of the application against the 100T slot; boot ROM: application limit 0x1C0000 - 12 on the 100T, and the stamp search, which stops at
  0x220000 today, over the whole 100T bitstream slot.
- **P2b Stamp walk (coordinator, 2026-12-25):** measured on the 100T diag bitstream: USR_ACCESS is packet 12 (offset 0x48 behind the sync word), DESYNC packet 11,579 at 0x29F8C0; so the walk of before (65,536 packets, up to 0x220000) finds the stamp on a 100T too, and a stampless bitstream ends in `found = 0` at the limit as at DESYNC. The longer walk is out again; the ROM of host and core walk alike. The application limit 0x1C0000 - 12 and the addresses by type stay.
- **P2a Core boot ROM (Alex's host brief, 2026-12-25):** the ROM a large core carries (`TRX_FASTSTART 0`, `host/bootrom_core_pkg.vhd`) stays byte-identical to the one of `integration` (sha256 6fbb8b0b...): a core never boots from flash (IPROG, a stamp that is not the host's, the boot magic), so the 100T-aware stamp walk and application address are the host's ROM only; a core's key and `mono_key` of `diag` and `ddt_mandel` are the same as before (measured with `ci/lib.sh` `mono_key` on both trees).
- **P3 Bitstream**: the host for `xc7a100tfgg484-1` (`ci/bitstream.sh ue2`), type 3, WNS >= 0, file below 0x380000.
- **P4 Cable**: backup, restore and load script for both FPGAs; manual section 14.6 for both.
- **P5 Core**: `cores/diag` for `xc7a100tfgg484-1` (`ci/bitstream_mono.sh --ue2 diag`, child `vivado ue2:diag`: part, type 3, own build directory, own cache entry, `diag_mono_100t.bit`;
  the 50T key does not move), its `.cor` for the 100T IDCODE, its application and SD folder as today.

- **P3a Random generator on the 100T (2026-12-25):** the first 100T host build (from 30093d4b5) put all eight `LOC` lines of `host/trng.xdc` on `SLICE_X26|X27Y120..133`, which do not exist on the XC7A100T (the rows have X0-15 and X28-89): eight CRITICAL WARNINGs "not a valid site name", the rings placed anywhere. The placement is now `host/trng_place.tcl` (one source of the geometry, the slice column by part: X26|X27 on the 50T as before, X28|X29 on the 100T, both CLBLL_R, SLICEL, clock region X0Y2 in rows 120-133, prjxray tilegrids), applied after `synth_design`; it stops the build when a site does not exist, a ring cell is not found or a cell's LOC is not what was asked, and the same read-back runs after `place_design`. The only CRITICAL WARNINGs of the 100T log that the 50T log does not have were those eight (both have the four "found timing loop" of the rings, which are meant).
- **Tester's list (real 100T board):** the random generator's health tests (start-up, repetition count, adaptive proportion) and F8's "Random generator" line are checked on the board; the TLS keys of the registry downloads depend on the generator, so a red health flag there is a finding.

### 8.4a What ue2emu proves of S7 and S9 (2026-12-25, `--board c64u --caps 34000226` and `24E40226`)

`tests/hostapp/emu_s7.sh` (U the .txu update to the end, R the other part's package refused, N the application the update wrote started, G the recovery program on a damaged application, C on the 50T the same flash as origin/integration's host) and `tests/hostapp/emu_s9.sh` (F the File Browser, E the boot menu entry), both parts, all PASS; `tests/hostapp/emu_f8_tabs.sh` pictures the five F8 tabs. What the emulator cannot show: it has no boot ROM (S46 section 5), so the ROM's decision "start the recovery program" is `host/sim/flash_boot`'s, G starts the program by hand; the restart after an update is the ESP32's power cycle (the emulator says "the restart did not happen"), N starts the written slot by hand; the host's repair of the flash after a recovery start needs the ROM's verdict register, which the emulator does not model. A 100T machine mounts a volume at 0x400000 when only that one holds one (c64roms.rs locate_flash_disk): a kit made without `EMU_CAPS` would run every 100T flow on the 50T drive, so the scripts stop on that (`tests/updater/kitcheck.py`). The two 100T failures of the first runs were the test kit's: the picture flow's fixed 8 s for A on a 100T .cor (a third bigger than the 50T one: its check takes longer) and the repair flow's .txu packed for the 50T (the host refused it: the other part's package).

### 8.5 Not in this step

- Cores for the 100T: each needs a build of its own. The first package holds the host and one core, diag (D5); every other core waits; a 50T core is refused on a 100T (T239.4.4 S10).
- No release: a test package for named testers.

### 8.6 As built: P1 (installer) and P4 (cable)

- **Region table:** `tools/trx_pkg.py PART_MAP` is the one table (50T and 100T: bitstream slot, application, application slot, recovery program, record, flash below the drive); `trx_pkg.py header` writes it into `trx_manifest.h` as `trx_parts[]`, `update_trx.cc` selects a row by `getFpgaType()` (`rg`) and its old fixed macros are the row's fields. An unknown type shows `Unknown FPGA type. Nothing written.` The numbers are those of `host/app/lib/flashregion.h` on branch `t53-100t-host`; `tools/test_trx_pkg.py` compares the two when that file is in the tree.
- **Manifest:** `TRXPKG02` (172 bytes) is unchanged and is still what every 50T package is (its blob bytes are identical to the old packer's: measured with `old50.cfw` against `plain50.cfw`). `TRXPKG03` (200 bytes) is TRXPKG02 plus `bit_part` (the IDCODE of the first bitstream, the silicon version masked) and a second bitstream `bit2_*` at the end of the image; the part of each bitstream is its own IDCODE, found by the packer. The installer writes the bitstream whose part is the running FPGA, and nothing when there is none (`No bitstream for this FPGA in this package. Nothing written.`). The packer refuses two bitstreams of one part and checks each against the slot of its part. A package for both parts is limited by the updater's RAM image (`_trx_image_limit`, 6 MiB with the updater's 322 KB code): the 100T bitstream (up to 0x380000) plus the application (1.75 MB) leaves no room for a second, 2.2 MB bitstream, so the packer builds it for small bitstreams only and `trx_pkg_check.py` flags an image that reaches 0x03600000.
- **Test menu:** `--test-menu` (flag 16, TRXPKG03 only) opens the updater with the buttons Test install, Install and Quit (cursor and Return, no letter keys; Quit is a third button the spec did not name). Install before a passed Test install shows `Test install has not passed yet.` and does nothing.
- **Test install:** steps 1 FPGA, 2 flash chip and size (16 MiB), 3 installed bitstream (part by IDCODE, `.bit` header design and date, stamp, SHA-256 of the first 0x3A607C bytes against Commodore's 1.2.1 100T), 4 package (already checked: sums, IDCODE of the bitstream against the running FPGA, sizes against the slots), 5 the regions Install would write (they must fit their slots), 6 the backup of the whole 16 MiB as `TRXFL_<date>_nnn.BIN` on a stick or card with room, read back from the medium and compared. `PASS`, or `FAILED at step n`; a `.TXT` report beside the backup (no settings, names, serial numbers or addresses). No flash write: `flash_ro` makes `prog_page` and `erase_sector_of` (the only write calls of the file) refuse and count, and `mount_flash_disk` return false (boot.cfg, registry.u2a, the settings pointer are reached only through it).
- **100T limits of this step:** no restore bundle (`.CFW`) and no `.cor` of the old firmware on the XC7A100T (`not yet for the XC7A100T`; the raw `TRXBAK` backup is written and the Test install's 16 MiB file is the way back); a `.cor` beside the update file whose manifest `idcode` is the other part's is not copied (`<name> is for the XC7A50T, not for the XC7A100T. Not copied.`).
- **Cable:** `tools/board_cable.sh` (detect, load, backup, restore; `--dry-run --part`), test `tests/cable/test_board_cable.sh`. Manual 14.6, 2.4.10 and 2.4.11, `docs/board-tooling.md`.
- **Proof:** `tests/updater/emu_t53_100t.sh` (ue2emu, Commodore 1.2.1 on `--caps 34E40226` and `24E40226`), `tests/updater/emu_t53_check.py`, `tools/test_trx_pkg.py`.

### 8.7 Review findings of the first package (2026-12-25)

Five findings, each checked against the code before it was fixed. The proofs are `tests/updater/emu_t53_100t.sh` (the cases named below), `tools/test_trx_pkg.py`, `tests/updater/test_w25q_protected.sh` and `tests/hostapp/run_flashregion.sh`.

- **F1 test menu for the 100T.** The installer refuses a package with a 100T bitstream and no `TRX_FLAG_TESTMENU` before it checks the package (`This package for the XC7A100T has no test menu. Nothing written.`, popup `No test menu in this package.`); `trx_pkg.py` refuses to build it and `trx_pkg_check.py` refuses to accept it, also when the 100T bitstream is the second one. Emulator case `f1_nomenu`.
- **F2 write protection.** The W25Q128's SR1 (SEC, TB, BP2:0) and SR2 (CMP) are read through the chip's SPI window; `w25q_protected()` gives the range (datasheet 7.1.8 and 7.1.9, WPS = 0; the same values as the emulator's model). Test install step 2 fails with the range when a region of Install (bitstream, application, and with a recovery program the recovery slot and the guard's record) lies in it; its report has one line, `flash protection: none` or the range. Install checks again before it asks anything (the machine setup writes the flash drive) and right before the first write, and `erase_sector_of` proves with the first erased sector of every `write_range` that the sector reads blank afterwards. A proof that fails with nothing written goes back to the menu (`Nothing was written.`); `stop_failed` says `Do NOT switch off` only when a page was programmed or a sector erased. The 50T runs the same checks and writes the same bytes. Until T406 the installer lifted no protection and refused; since T406 (0.4.1) it lifts one that software can lift right before the first write and refuses only for SRL (`T406-installer-lifts-flash-lock.md`). Not checked: the flash drive's region (boot.cfg and the files a machine setup writes) against a protection at the top of the chip, and the chip's WPS bit (individual block locks). Emulator cases `f2_prot1`, `f2_prot1_50`, `f2_prot2`, `f2_prot2_50`, `f2_prot4` (locked, installed), `f2_prot3` (checks and lift left out: the first erase finds it) and `t406_s2`-`t406_s7`; the emulated chip models the BP/TB/SEC/CMP and SRL bits but powers up unprotected, so the `--emu-test` updater sets the registers itself (`TRX_PROT_SEAM` 1-7, as `TRX_RO_MUTANT` does).
- **F3 the stamp walk.** The boot ROM looks for the stamp up to 0x220000 on both parts (`bootrom.c` `flash_axss`). `BOOTROM_STAMP_LIMIT` (`tools/trx_pkg.py`, `TRX_STAMP_LIMIT` in `trx_manifest.h`) is the one constant of the packer, the package check and the installer's `walk_axss`; `tools/test_trx_pkg.py` reads the ROM's limit from `bootrom.c` and checks that a stamp behind it is found by no walk of ours.
- **F4 no part, no write.** `fw_host_caps()` gives 0 when no capability source is set; `fw_reg()` is then the all-zero table and every writer refuses. The host application sets its source before anything else (`hostapp.cc`), the recovery program at its start; the tests name their part (`tests/hostapp/fw_part.h`).
- **F5 bitstream length.** `check_manifest` takes `bit_max` as the limit on both parts, as the packer does. A restore bundle keeps the slot as its limit: the installer's own bundle of a stock firmware holds Commodore's 50T bitstream (0x217D8C bytes, more than `bit_max` 0x1E0000). Every package our packer makes is at most `bit_max` already (`_part_checks`). Emulator cases `f5_big` (refused) and `f5_restore` (the restore bundle the installer made of the stock firmware passes the check).
- **The way back.** The `TRXFL_<date>_nnn.BIN` of Test install is the way back by cable and must be kept; the `TRXBK` files of Install are not for the cable. Said on the Test install's result screen, in the test menu, under Install's backup line, in manual 2.4.10 and 14.3, 14.6.3.

### 8.8 As built: 0.4.0 (D6)

The XC7A100T is a fixed part of every build. Branch `t53-040`, 2026-12-26. Not pushed, no pipeline run yet, so no 100T bitstream of these keys exists yet.

**One descriptor field.** `parts = ["t50", "t100"]` in `cores/<id>/mono/core.toml` (`tools/core_toml.py`; without the line a core is t50 only). Of the pipeline cores of this
repository only `diag` has it. The other cores live in repositories of their own.

**Pipeline.**
- Entries: the XC7A50T names are as before (`host-<H>`, `aux-<A>`, `mono-<id>-<K>`). New: `mono-host_100t-<H>`, `mono-<id>_100t-<K>` (`ci/keys.sh`). They have the shape of a
  large core's entry, so the builder repository needs no change: each is a lane `large:<name>` and a red one names itself.
- The matrix has the job `bits-t100`, one leg per 100T bitstream. A core lane waits for it and packs `<id>.cor` and `<id>_100T.cor` from the same application.
- `ci/bitstream.sh ue2` is the lane `host_100t`, `ci/bitstream_mono.sh --lane <id>_100t` a core's. The question `ci/select.sh ue2` and the by-hand input are gone.
- The host bitstream has to end below the recovery program (0x380000). A larger one is red and is not cached.
- Package: `c64_basic_100t.bit`, `<id>_100T.cor`, `trx64host_update_<file id>_50T.txu` and `..._100T.txu`. `tools/check_bundle.py` checks both, and that a name and the part inside agree.

**Release, from 0.4.0 on** (Alex, 2026-12-30, translated: "We wanted to switch to the website for the download. So link the download page in the readme. Here only: ue2, cfw, u2as, diag core in the bundle. One 50T, one 100T, zip or? The updater should be called something like TRX64-MC-Install-0.4.0.ue2 or?" - "Rebuild it like that."). `tools/release_files.py` makes it from the tag's pre-release:
`TRX64-MC-<version>-50T.zip` and `-100T.zip` (the installer, the `.u2a`, `hostrecovery.bin`, INSTALL.md, the diag core of that FPGA with `SD.zip`), and loose the installer `TRX64-MC-Install-<version>.ue2`/`.cfw` (one for both FPGAs, the bytes of
`trx64host_update_<version>.*`), the two `.txu` under their old names (the registry's host entry names them), and what trx64.org/mc builds its ZIP from. No core lies in it. The installer knows its own `.cfw` by its content (`is_this_package`), which `emu_t351.sh --only s14_release` proves with the
real archive. Open for the next installer: `is_update_name` in `update_trx.cc` should know `TRX64-MC-Install` too, so that the `.cfw` installer of another version in the folder is not copied as a firmware.

**Pre-release (and releases before 0.4.0).** The flat files, plus two archives, `trx64mc-<version>-50T.zip` and `-100T.zip` (`tools/release_zips.py`). An archive holds the installer, INSTALL.md, SHA256SUMS and the `.txu` and
cores of one FPGA, each core as `<id>.cor`. `tools/check_release_flash.py` compares the installer's bitstream of each part with the `.txu` of that part. Promotion (`tools/promote_package.py`,
`tools/release_promote.py`) stamps the files of both.

**Installer.**
- One package for both FPGAs, without the test menu: F1 of 8.7 is lifted in `update_trx.cc`, `tools/trx_pkg.py` and `tools/trx_pkg_check.py`. `--test-menu` stays for packages to named testers. The write protection, size, IDCODE and read-back checks are the same on both. The blobs of a package with the 50T bitstream alone are byte-identical to the old packer's.
- **Size.** Both bitstreams at 0x380000 and 0x1E0000, the application 0x1C0000, the recovery slot 0x3F000 and the manifest are 0x75F0C8 bytes; the updater's code is 0x50440. The data area moved from 0x03600000 to 0x03800000 (`linker.x`, `IMAGE_LIMIT`; `tools/test_trx_pkg.py` compares them), which leaves 0xA0F38 bytes for the code. The largest package built ends at 0x037AF508. Evidence that this place is free: Run Update (`filetype_u2p.cc`) reads the record straight to 0x03000000 with no limit, the firmware's linker script keeps 0x03000000-0x03BFFFFF for it, and Commodore's own 1.2.1 update ends at 0x0386FAB8. `.data` and `.bss` end at 0x0381A5B8; the rest up to 0x04000000 is heap and stack.
- **Way back.** The XC7A100T now gets what the XC7A50T gets: the raw backup, the restore bundle `.CFW` (there a TRXPKG03 that names the part; on the 50T still a TRXPKG02) and the `.cor` of the old firmware (`"fpga":"xc7a100t"`, application at 0x3C0000). The line under the backup says how to use it: `Way back: run the .CFW beside it with Run Update (not by cable).`
- **Cores beside the update file** (`bundle_sort`): a `.cor` for the other FPGA is not copied and is named once in one list, no popup; the last line counts them, red only when one of them has no file for this FPGA. `<id>_100T.cor` and `<id>_50T.cor` go to the card as `<id>.cor` when the `.cor`'s own IDCODE agrees. The core folder, the boot menu entry and the source record follow that name (`<id>_100T.source` before `<id>.source`). Two files for one name: the one that names the FPGA is taken. The updater takes 256 files (128 before).
- **Commodore 1.2.1 on the 100T** (#528): the SHA-256 is taken over the data behind the `.bit` header, whatever its length, or from 0 without one. The value measured on the tester's board (1b3201ee...) is the hash of the first 0x3A607C bytes of the same `.bit` file with its header, so that board now gets `yes`.
- **Proof** (ue2emu, 2026-12-26 and 12-27, `tests/updater/emu_t53_100t.sh`, packages from `tests/updater/mk_t53_pkgs.sh`, every part at its largest): fresh install over 1.2.1 on both FPGAs and over 1.1.0 on the 50T, 53 cores for both parts beside it, update over MultiCore on both, the restore bundle back on the 100T, a write-protected flash, 1.2.1 with and without its header. No real board has run this package.
- **Open:** Commodore's 1.1.0 offers no Run Update for a `.cfw` on the 50T, only for a `.ue2`; the restore bundle is a `.CFW`, so it cannot be started from 1.1.0 as it is. This was so before T53.

**Repairs.** A firmware packaged on the board (**P**) named `xc7a50t` in its manifest whatever its FPGA was; it now names the FPGA of its bitstream (#528, `host/app/lib/fwconvert.cc`).
`tools/pack_large_cor.sh` has `--fpga`; without it the packer refuses a 100T bitstream.

**The XC7A50T keys did not move** (`ci/keys.sh` over commit 7dd61948c and over this branch, in the build image, 2026-12-26):

| Entry | 7dd61948c | this branch |
|---|---|---|
| host | `d579cbe162d0e20b` | the same |
| aux | `55902f2232fca83c` | the same |
| mono-diag | `806f3e499c042e19` | the same |
| mono-host_100t | - | `13e0e0663186e003` |
| mono-diag_100t | - | `c26e5fa10d5141bc` |

**What a push builds** (`ci/dispatch.py`, `ci/test_orchestrate.py`):

| Push | Bitstream targets |
|---|---|
| no gateware and no application | none |
| a core without t100 | `large:<id>` |
| `diag` | `large:diag`, `large:diag_100t` |
| host gateware | `host`, `large:host_100t`, and both of `diag`, whose lane runs |

Targets whose entry exists already come from the builds repository; only a missing one is built.

| # | Scenario of D6 | Proof |
|---|---|---|
| S10 | The 50T gateware is not built again because of this change | the key table above |
| S11 | A push builds the bitstreams of the FPGAs it needs and no other | `ci/test_orchestrate.py`, `ci/test_order.py`, `ci/test_host_flow.sh`, `ci/test_large_flow.sh` (with a stand-in for Vivado) |
| S12 | A package and a release hold the files of both FPGAs; an archive holds those of one | `tools/test_release_zips.py`, `tools/test_make_release_mc.py`, `tools/check_bundle.py selftest` |
| S13 | The installer is the flash of both `.txu` | `tools/test_check_release_flash.py`; on real files: the first package run, **open** |
| S14 | A tag stamps the files of both FPGAs and changes nothing else | `tools/test_promote_package.py`, `tools/release_promote.py selftest` |
| S15 | A firmware for the XC7A100T packaged on the board names that FPGA | `tests/hostapp/run_fwconvert.sh` |
| S16 | The 100T bitstreams of these keys close timing and fit | the first pipeline run, **open** |
| S17 | A release installs on a real 100T board | board, **passed** 2026-12-29 (#511, dabbler77, a C64C board, 0.4.0-rc1 from the stock 1.2.1 it had just restored) |

**Before the first run.** The builder computes the entry names it allows with the key code of its trusted ref, `integration`. Until this change is there, a run of the branch is refused
("key drift"): the ref is set to the branch for that run, or the key code goes to `integration` first.

**Before the next SDK.** `cor_pack.PARTS` is not in `trx64-mc/sdk-foundation` main yet. It has to go there first: the registry uses it (`tools/test_registry_contract.py`).

**Registry.** An update that brings the file of one FPGA only keeps the table of the other one.

**Release gate (before the tag v0.4.0): the registry pin to the merge commit of the registry's `t53-100t`.** `.github/workflows/registry.yml` pins the registry at a commit that cannot read a `.txu`
for the 100T. The pin can move only after that branch is merged on GitHub. The job `settings` of that workflow reads the pin from its own file and fails first, before anything is published,
with the reason, when the pinned `tools/publish_entry.py` has no `kept_parts` (the part tables of one entry); so a tag run with the old pin stops in seconds. The same for the pin of
`trx64-mc/core-example` (`.github/workflows/pipeline.yml`, its `ci/bits.py`), which a core repository takes from there.

**Review repairs (2026-12-27).**
- Release notes (`tools/release_notes_mc.py`): one sentence, "on host 0.3.8 and older use the update with `_50T` in its name" (an older host does not know the 100T and refuses `_100T`). Section 2.1.1b of the manual and the notes
  no longer send people to look at the chip: start the installer, read **Detected FPGA Type**, answer **No**; nothing is written.
- Restore (`update_trx.cc`, patch 0008): a restore bundle holds no guard record and writes none. `guard_decide` (`host/bootrom/bootrom.c`) reads the record below the application and compares its length with the application's
  header: a record of a newer MultiCore left behind calls the restored older application foreign and starts the recovery program. The record sector is now erased once the restored application is verified, as for an update.
  Proof: `tests/updater/emu_t53_100t.sh`, `D6 way back` on both parts (`emu_t53_check.py restored` reads the record sector).
- `tools/check_bundle.py`: the host key of the 100T bitstream is in `manifest.json` (`layers.host100`, written by `ci/bitstream.sh` ue2 and `ci/package.sh`) and compared with the AXSS of `c64_basic_100t.bit`; every `.cor` is
  checked against its name (`<id>_100T.cor` the XC7A100T, `<id>.cor` the XC7A50T), also in `ci/package.sh` (`check_bundle.py cors`).
- The by-hand Gitea pipeline (`.gitea/workflows/`) has no job for the 100T bitstreams and does not build 0.4.0; it says so in `pipeline.yml`.
- `ci/test_orchestrate.py`: a base package that has `diag.cor` but not `diag_100T.cor` (the first run after the merge) starts the lane of diag; one that has both takes it from the base. Not covered by a flow test: the 100T half of
  `ci/lane.sh` and `ci/package.sh` (no flow test of these two scripts exists; the 100T pack runs for the first time in the first pipeline run).

#### Open (Alex)

1. The form of the release. Built: two archives, `trx64mc-<version>-50T.zip` and `-100T.zip`, beside the flat files. Proposal: keep it.
2. No `trx64u` for the XC7A100T until TRX64-Ultimate makes one; until then Commodore's firmware is the C64 there. Proposal: 0.4.0 goes out without it.
3. A core for the XC7A100T only (`parts = ["t100"]`) is refused today. Proposal: keep.
4. A red 100T build also stops the 50T release of that commit. Proposal: keep, both come from one commit. To ship the 50T alone, take the `parts` line of the core out.

## Status and history

The TODO.md table is an overview only; the row detail lives here (convention at the top of TODO.md). Decisions of Alex that apply project-wide are in docs/adr/.

T53: UE2 build (XC7A100T) as a second CI bitstream

Milestone M2, status 📝 (building since 2026-12-25; lifted 2026-11-20; was ✖, dropped). Open (one line, as in the TODO table): 0.4.0 released 2026-12-30 (#511 passed); open: 4 low findings, `is_update_name` (next installer)

Decisions: [ADR-0015 No 100T and no public release; T53 dropped](../adr/0015-no-100t-no-public-release.md); [ADR-0004 M1 release candidate for TREX-internal testers](../adr/0004-m1-release-candidate-internal-testers.md).

Moved from the TODO.md row on 2026-10-07, wording unchanged. Dated entries, newest first; undated text stays attached to the entry before it.

- **2026-12-26, first real 100T board (#511, a C64C with stock firmware 1.2.1, test package 24e9aa47):** Test install and Install passed at the first try. The host starts; HDMI, keyboard, USB, SD, network, WiFi, random generator, joystick and Port Diagnostics (the 100T `.cor`: start and return) are fine. First start of the core 27.5 s (18.4 s of it the copy into the flash). Not tried: A/V picture. Next: the tester starts Commodore's 1.2.1 from the host and packages it with `P`.

- **Stays dropped (Alex 2026-10-06): no 100T in the tester package; the only 100T machine is Commodore's C77 (2027), Till's UE2 is a 50T and takes the C64U bitstream.** UE2 build (Ultimate 64 Elite II, XC7A100T): our design for the 100T as a second CI job/bitstream; check whether the UE2 board is wired like the C64U apart from the FPGA (else its own pin file; Gideon's issue-615 XDC); the T49 package then carries both bitstreams (like Gideon's u64e2_50t/u64e2_100t + one ultimate.app) and the updater picks by FPGA size T+R+X unlock for the classic keyboard (T50 Q5): test with Alex's real C64 keyboard on the C64U's P7 header Test hardware: Mike has a UE2, Till two (both also have C64Us, so the RC stays C64U-only) Spec docs/specs/T53-ue2-build.md (branch t53-ue2, 2026-10-03): the pins are the C64U's (Vivado package data: identical bank/function for all 259 constrained balls + 49 DDR2 pads; `tools/pincheck.sh`), so no own pin file; the build sets capability FPGA type 3 (boot ROM and updater then use app address 0x3C0000); `build.tcl` takes `TRX_PART`; the 100T is the optional last CI stage (dispatch `ue2: true`, tag, release/*), never on normal pushes (Alex)
- **Till's UE2, 2026-10-05:** the board is an XC7A50T (IDCODE 0x0362C093), not a 100T; our 50T c64_basic main-latest + app ran from SRAM (REST up, board C64U). Classic keyboard on P7: 64/64 matrix keys, I2C 0 NACKs (REST probe, 30 ms). HDMI on Till's Eyoyo 4:3 monitor: whole picture green (Gideon's firmware also unsatisfying there); suspect the fixed HDMI 1080p50 output vs Gideon's EDID/DDC choice (configure_hdmi_output), not checked. Gideon's update.ue2 run on our SRAM core flashed nothing (the T44 gate blocks below 0x400000, as designed); flash backup (one read, not verified by a second) ~/trx64-till/backup-2026-10-05-till-ue2-50t/flash1.bin sha256 331249f8.
- **Done 2026-10-04 on t53-ue2 (on top of t31-ci):** dispatched run 362 built the 100T bitstream green: WNS +0.133 ns, 26,574 LUTs (41.9 % of 63,400), 60 BRAM, bitstream 3.16 MB; board test at Mike's/Till's still open Found 2026-10-04: the T44 flash gate protects only below 0x400000, but the 100T app slot runs 0x3C0000-0x580000 (our app ends near 0x545000): the gate must cover the 100T layout; boot ROM app size limit on the 100T is 0x1C0000. Alex 2026-10-04 (late): no 100T package build for the session at Till's on 2026-10-05.
- **Dropped (Alex, 2026-10-04): there will be no 100T.**

**Pre-release 0.4.0-rc1 (2026-12-29, Alex: "build the pre-release, and write something in 511. No announcement please", translated).** Host build da63bdac (source: the tag), installer for both FPGAs, 24 test builds of cores for the
XC7A100T, `trx64mc-0.4.0-rc1-cable.zip`. `trx_pkg_check.py` PASS, `emu_t53_100t.sh` PASS on 2026-12-28 with the installer before the last change of its folder list; not run on a real 100T with this installer.
- **`board_cable.sh restore` did not work from the first test package:** `trx_pkg.py`, which it reads the IDCODE with, was not beside it (`ModuleNotFoundError`). The cable archive holds both; dry runs of backup and restore pass from
  a folder of their own. Open: the archive as a file of the 0.4.0 release.
- **First restore on a real 100T (#511, dabbler77, 2026-12-29, host da63bdac): passed.** Commodore's `update_1.2.1.ue2`, F3, **R**: "Now restored to 1.2.1 stock from within host menu". The update by `_100T.txu` with **U** passed as well.
  Two defects came out of it, both fixed for 0.4.0: the `.cfw` of the same release was refused (only the `.ue2` was on the list of official firmware; now 1.2.1, 3.15a and 3.16 are listed with both files), and a `.cor` of an older
  converter showed `xc7a50t` over a 100T bitstream (the page now names the bitstream's own part). A converted `.cor` still offers no **R** (T137 Q5). Proof: `tests/hostapp/run_fwconvert.sh`.
- **First whole installation of 0.4.0-rc1 on a real 100T (#511, dabbler77, 2026-12-29): passed.** From the restored stock 1.2.1: the new pages, the MultiCore folder on the SD card, the rainbow; "All working fine, no problems so
  far!". Only the `.cfw` ran there, not the `.ue2` (cause not looked into).
- **Review of the installer's writes (2026-12-29, reading only): nothing that bricks a board or takes the other FPGA's image.** Open, low: a `TRXBK .BIN` that did not read back stays on the medium (`backup_to`); an older `.cor`
  of the same version is lost when writing it again fails (`segs_to`); a medium without a serial number is preselected with a folder the pointer does not name (`plan_setup`, `write_boot_cfg`); one text on cancel can be wrong.
