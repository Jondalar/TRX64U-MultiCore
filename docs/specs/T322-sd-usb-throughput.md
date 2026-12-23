# T322 — We know how fast SD and USB can be on this board, where today's time goes, and which change gets the most

**Status:** PROPOSED (2026-12-17, Alex). A research task: the analysis comes first, no code. Research written in §5 (2026-12-17); Alex picks from
the ranked list (S4, §5.4).
**Repo:** TRX64U-MultiCore. The host and core app's file access (vendor/gideon software, host/app, coreapp), the gateware of the SD and USB
paths (host/, vendor/gideon VHDL), and the board's schematic facts.
**Number:** T322 (registry: the table in `TODO.md`).
**Origin:** the GameBoy fork: a 16 MiB Game Boy Advance ROM (Minish Cap) takes about 70 s to load, and Alex called that unacceptable. Alex, 2026-12-17
(translated): "please do an analysis of whether, with the hardware we have, we actually get more throughput out of SD and USB. Maybe what we took
over from Gideon is simply bad, and if we find there are more data lines to pull from, or the controller can be driven better, or maybe the
controller is gateware and we can instantiate another controller, we simply get more throughput. That would be a research task we should take
on. Chris Gleisner also brought up USB performance somewhere in the discussions, at the very beginning, when it was about how he could help.
Maybe something is still written there."
**Depends on:** nothing.
**Milestone:** M3.

---

## §1 The problem

- Measured so far: T297 D13 gives about 240 KB/s from the SD card. The GameBoy fork's video of 2026-12-17 shows about 375 KB/s. At those rates a 16 MiB
  ROM takes 45-70 s.
- Unknown: what the hardware allows, and where the time goes. The candidates are the card interface (bus width and clock as wired; SPI or SD
  mode), the controller (gateware or a hard block, Gideon's or ours), the transfer (polled bytes or DMA, block size, single or multi-block
  commands), the file system layer, the RISC-V's copy loop, and the copy into DDR2.
- USB: the same questions for the USB path (PHY, controller, mass-storage driver, transfer size).
- Found by the research (§5, with sources): the SD card runs in SPI mode, one data line each way, at 12.5 MHz SCK in the host and in the GBA
  build (25 MHz only in the A1200 and ZX Next builds, T149). Every 512-byte sector is its own single-block command (CMD17), and the CPU moves every
  byte through an 8-bit I/O register. With a card that answered at once this driver would need about 16-17 s for 16 MiB; the rest of the measured
  45-70 s is spent between each command and its data (inferred from the numbers, the board must measure it). DAT1 and DAT2 do not reach the FPGA
  and the SD pins are 3.3 V only: no 4-bit bus, no UHS mode. USB is DMA with one SCSI read per 32 KiB; its throughput has never been measured.

Parts:
- P1 What the board can do: the SD socket's wiring (data lines, card detect, voltage), the USB PHY and its interface, the clocks available.
- P2 What is built today: the controller(s) in the gateware and how the software drives them, read from the code.
- P3 Where the time goes: a breakdown of one large read (per layer), measured where it can be measured without a board session (ue2emu,
  benches), else estimated from the code with the estimate marked as such.
- P4 What could change: options ranked by gain and cost (driver change, multi-block reads, wider bus, higher clock, DMA, another controller),
  each with what it needs (gateware, software, board risk) and how to prove the gain.
- P5 Earlier input: Chris Gleisner's remarks on USB performance in the project's GitHub discussions or issues.
- P6 USB under load (Alex, 2026-12-17, translated): "USB likes to drop out when flash and USB are under load at the same time." The same
  report started T179 ("USB drops when a lot happens, when flashing for example", 2026-11-04); T179's trace was decided and never built, and
  the drop while flashing was left out of it, so its cause is unknown. A faster USB path is worth nothing while it drops; the board
  measurement (§5 option 1) reads a large file from USB once alone and once while the flash is written, and records any drop.

## §2 Scenarios — what proves it is solved

| # | Solves | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | The board's SD and USB wiring is written down with its source (schematic, XDC, Gideon's constraints) | §5, each fact with its file and line |
| S2 | P2 | The SD and USB paths of today are written down from the code: controller, mode, clock, transfer unit, who copies | §5 with file:line |
| S3 | P3 | One 16 MiB read is broken down per layer, with the measured or estimated time of each and how it was obtained | §5 table |
| S4 | P4 | A ranked list of changes with the expected throughput, the cost and the proof each needs | §5; Alex picks |
| S5 | P5 | Chris Gleisner's remarks are found and quoted with their link, or the search is written down if none are found | §5 |

## §3 Decisions

- D1 (Alex, 2026-12-17): research first; what is built is decided after the analysis.

- D2 (Alex, 2026-12-22 and 23): options 2, 3 and the write side are built (branch `t322-sd-multiblock`). Board, 2026-12-23: 0.8 MB/s for a large read (bug report; before 0.24 to 0.38), 16 MiB written and read back over FTP byte for byte the same,
  a copy to a USB stick and back, no error counted.
- D3 (Alex, 2026-12-23, translated: "But we wanted to build that for SD cards" and "Then go, this is important!"): option 7 is built, a streaming SD block at 25 MHz that moves whole blocks between the card and the DDR2 by itself, with the CRC16 in hardware; it contains
  options 5 and 6. The host first, tested alone on the board; the cores get it together with SDK 0.8.0 (T354 D14), each with its own timing and area check. Conditions: the old register interface stays, so that the boot ROM, the recovery, the installers and applications
  without the new driver work on the new bitstream, and the new driver works on an old bitstream (it asks the hardware what it has).
- D4: option 8 (50 MHz) is not built: it depends on the card and on the lines of the board.

- D5 (Alex, 2026-12-23): the gateware kit offers both, **SD Fast** (the streaming block, about 600 LUT more, no block RAM) and **SD Slow** (the byte block of today). A core picks one; the application is the same, because the driver asks the hardware
  what it has. The host has SD Fast. **In the cores it is the second choice** (Alex, 2026-12-23): a core gets SD Slow, SD Fast only
  where it is worth it. The Amiga 1200 and ZX Next have a byte block at 25 MHz of their own (T149); they take SD Fast or keep theirs, so that they do not get slower.
- First run on the board (2026-12-23, bitstream and application loaded over JTAG, nothing in the flash): 25 MHz, all four sample points work with the owner's card; over FTP 1.28 MB/s read (0.43 with the byte block the same day) and 0.35 written (0.26);
  16 MiB to a USB stick and back the same byte for byte; 285,047 blocks, no fault of any kind.

## §4 Out

- Opening Gideon's UltiSID, Copper, lp_filter or sampler VHDL (clean room). The SD and USB code is not among them.

## §5 Decisions taken while building

### 5.0 The research of 2026-12-17 (branch `t322-research`, base `e25d459eb`)

Method: the code, read at the lines named below; two Mac programs in `tests/sd_meas/` (counts, measured); the time per SPI byte counted from the
VHDL; board numbers only from earlier logs. No board, no runtime session, no Vivado. A comment is never the evidence. (E) marks an estimate.

### 5.1 P1 The board (S1)

| Item | Fact | Source |
|---|---|---|
| SD wires to the FPGA | Five: `SD_SSn` AA18, `SD_CLK` AB18, `SD_MOSI` AA19, `SD_MISO` T20, `SD_CARDDETn` L16. In SD terms SSn = DAT3/CS, MOSI = CMD, MISO = DAT0. DAT1 and DAT2 are not in Gideon's constraints. | `host/c64u.xdc:476-479, 492` (Gideon's XDC, verbatim); `host/pins.xdc:251-259` |
| Write protect | Not wired: `SD_WRPROTn => '1'`. | `host/ultimate_sys.vhd:817` |
| Signal voltage | LVCMOS33 on every SD pin and no voltage-select pin: 3.3 V signalling only, so no UHS-I (1.8 V) mode. | `host/c64u.xdc:151`; `host/pins.xdc:258` |
| Pull-ups | The FPGA's pull-up on `SD_MISO` and `SD_CARDDETn` only. The board's own resistors are unknown (no schematic in any repository). | `host/pins.xdc:259` |
| 4-bit SD bus | Not possible: DAT1 and DAT2 do not reach the FPGA. (The boundary-scan pin map of the tools fork, `~/Development/1541ultimate-tools/docs/c64u-pinmap.md:279`, saw only AA18, AB18 and T20 move during SD downloads; in SPI mode DAT1 and DAT2 never move, so that is no proof of absence. The XDC is the evidence.) | XDC above |
| SD native 1-bit mode | Possible on the same wires in principle: CLK, CMD on the MOSI pin, DAT0 on the MISO pin, DAT3 (SSn pin) high at CMD0. The CMD pin must become bidirectional (an output today) and needs a pull-up for the open-drain phase of the card's start. | XDC above; SD Physical Layer specification |
| USB PHY | ULPI: 8 data lines, DIR, NXT, STP, 1.8 V bank. The PHY drives 60 MHz into `ULPI_CLOCK` (V4); the FPGA gives the PHY and the hub 24 MHz (PLL 50 MHz x 24 / 50, forwarded by ODDR). The PHY's part number is not in any file. | `host/usb_pins.xdc:3-17, 23`; `host/usb_phy.v:59-70` |
| USB hub | USB2513 (I2C 0x58) or USB2503 (0x5A), set up by the application. | `host-app/software/io/usb/usb_hwinit.cc:7-8` |
| USB high speed | The link does the HS chirp; a device that comes up at speed 2 (HS) gets HS pipes. | `vendor/gideon/fpga/io/usb2/vhdl_source/nano_minimal_io.vhd:114-124`; `host-app/software/io/usb/usb_base.cc:311, 413` |
| Clocks | Inputs: 50 MHz from the Ethernet PHY (`RMII_REFCLK`, the root of the CPU clock), the C64 reference of the external PLL (32.8 MHz at most, 30.5 ns constraint), 60 MHz from the ULPI PHY, the HDMI GTP reference. Derived: `cpu_clk` 100 MHz and 200 MHz (MMCM 50 x 20 / 10 and / 5). The SD and flash SPI blocks run on `cpu_clk`: SCK = 100 MHz / (2 (rate + 1)) = 50, 25, 16.7, 12.5 MHz for rate 0-3. A faster SD clock needs no new clock. | `host/top.v:42, 235-238, 697-698`; `host/c64u.xdc:39`; `spi.vhd:72-94` |

### 5.2 P2 What is built today (S2)

**SD gateware.**
- Gideon's `spi_peripheral_io` with `spi` (`vendor/gideon/fpga/io/spi/vhdl_source/`) in the host (`host/ultimate_sys.vhd:805-821`) and in the GBA
  build (Jondalar/TRX64U-MC-GameBoy `blocks/host/ultimate_sys.vhd:805`, commit `4ca0a6ea58`). Only `amiga1200` and `zxnext` swap in T149's `sd_spi`
  (IOB flops) through `cores/amiga1200/sd/sd_mono.tcl`, sourced by their `mono/build_mono.tcl`.
- SPI mode 0, one bit per SCK, polled, one byte per I/O access, no FIFO, no DMA. A read of the data register starts one byte exchange and the
  I/O bus waits until it ends (`spi_peripheral_io.vhd:114-147`). The I/O bus is 8 bits wide: `bus_converter` splits a 32-bit load into four
  byte accesses (`vendor/gideon/fpga/cpu_unit/rvlite/vhdl_source/bus_converter.vhd:56, 159-185`).
- Cycles of `cpu_clk` per byte, counted from the VHDL: `spi` needs 1 + 16 (r + 1) to shift and (r + 1) each for its `done` and `gap` states
  (`spi.vhd:52-116`); with the request and acknowledge stages of `spi_peripheral_io` and `bus_converter` that is 18 (r + 1) + 5 cycles from one
  byte request to the next inside a 32-bit load. Rate 3 (12.5 MHz): 77 cycles = 0.77 us per byte = 1.30 MB/s at most. Rate 1 (25 MHz):
  41 cycles = 2.44 MB/s at most. SCK stands still for 2 (r + 1) + 5 of these cycles: the block never shifts two bytes back to back.
- SSn goes high after every byte (`spi.vhd:54, 100`) unless the software forces it (`force_ss`, `spi.vhd:128-130`, `SDIO_CTRL` bits 0 and 1);
  the driver leaves it to the block after the card's start (`sdio.cc:14-24`).
- The block computes CRC7 for commands only (`spi.vhd:42-47, 134`). The data CRC16 is computed in software (T139).

**SD driver** (`host-app/software/io/sd_card/`; the same source in the host app and in every core app, `host-app/target/u64ii/riscv/coreapp/Makefile:82-83`).
- Rate after the card's start: 3 (12.5 MHz), or 1 (25 MHz) only when `SDIO_CTRL` bit 7 reports T149's block (`sd_card.cc:40-46, 193`;
  `sdio.cc:92-101`). The host and the GBA build have Gideon's block: 12.5 MHz.
- Every sector is its own CMD17 (single-block read): `SdCard::read` calls `read_once` once per sector (`sd_card.cc:251-305`). There is no CMD18
  (multi-block read) in the driver, here or in `vendor/gideon`.
- One sector: 0xFF, six command bytes, R1 (up to 8 polls), the data token polled byte by byte (timeout 240000 polls, `sdio.cc:105-116`), 512
  data bytes (128 32-bit loads for an aligned buffer, else 512 byte loads, `sdio.cc:123-131`), 2 CRC bytes, then CRC16 over the 512 bytes by a
  table loop (`sdio.cc:78-85, 133-140`). Each sector runs inside a critical section (`sd_card.cc:256-262`; `ENTER_SAFE_SECTION`, `system/itu.h:86`).
- Measured (`tests/sd_meas/drv_bench`, the real `sd_card.cc` and `sdio.cc` against a fake card): **523 SPI bytes per sector** when the card
  answers at once; each poll of the card's access time adds one (NAC 1280 polls: 1803 bytes per sector). Aligned or not: the same bytes.

**FAT layer.** FatFs R0.14 (`vendor/gideon/software/chan_fat/ff14`), exFAT on, `FF_FS_TINY 0` (`chan_fat/full/ffconf.h:226, 233`); host app
`FF_USE_FASTSEEK 0`, core app 1 (`coreapp/ffconf/ffconf.h:9`). `f_read` gives whole sectors straight to `disk_read`, up to the end of the
cluster (`ff.c:3930-3935`); `disk_read` passes the count on (`host-app/software/filesystem/diskio.cc:45-57`, `partition.cc` `Partition::read`).
Measured (`tests/sd_meas/fat_bench`, the real `ff.c`, a 16 MiB file read in 32 KiB pieces):

| Volume | `disk_read` calls | Sectors per call | Sectors read beyond the file |
|---|---|---|---|
| FAT32, 32 KiB clusters | 518 | 64 (x512), 1 (x6) | 6 |
| exFAT, 128 KiB clusters, 32 KiB reads | 513 | 64 (x512), 1 (x1) | 1 |
| exFAT, 128 KiB clusters, 128 KiB reads | 129 | 256 (x128), 1 (x1) | 1 |
| FAT32, 4 KiB clusters | 4130 | 8 (x4096), 1 (x34) | 34 |
| FAT32, 32 KiB reads from offset 0x1A3 (a `.cor` part) | 1030 | 63 (x512), 1 (x518) | 6 |

FatFs adds no measurable sectors. It hands the driver 64-256 sectors per call; the driver turns them into single CMD17s.

**Load paths.**
- Host, a large core from the SD card (`legacy_stage`): `FileSource::read` in 32 KiB pieces (`host/app/lib/hostfs.cc:131-145`), the bitstream
  straight into the staging area (`host/app/lib/legacy.cc:460-464`), the application into a 32 KiB buffer and permuted (`legacy.cc:39, 49,
  210-218, 300`). A SHA-256 only for a `verify` start (T297 D14).
- Core app, GBA (GameBoy repository `cores/gba/app/lib/gba.cc`, `4ca0a6ea58`): steps of 128 KiB (`:247, 453`); each 32 KiB `fs->read` into
  `g_buf` (`:107, 314`), then `io->ddr_write` = `memcpy` into the DDR2 window, a fence and a read-back (`:321`; `coreapp/src/hw.cc:48-55`).
  `fs->read` is `FmFile::read`: `f_lseek` and `f_read` of at most 32 KiB (`coreapp/src/fm_fs.cc:66-81`). The open menu's loop runs one step per
  pass and waits 10 ms per pass (`coreapp/src/run.cc:1328`). Until the save type is found, every chunk is scanned and 16 bytes beyond it are read
  (one more single-sector read per chunk, `gba.cc:322-330`).

**USB** (code only; nothing measured).
- Gideon's `usb_host_nano` on the 60 MHz ULPI clock; its DMA is a master on the CPU's memory bus (`host/ultimate_sys.vhd:590-605, 703-726`);
  `usb_memory_ctrl.vhd` writes words pipelined on the request acknowledge.
- Mass storage (bulk-only): one SCSI READ(10) per `disk_read` call with FatFs's count (`usb_scsi.cc:827-848`), so 64 sectors = 32 KiB per
  command for the reads above; command block out, data in, status in (`usb_scsi.cc:368-442`). The data phase is DMA straight into the caller's
  buffer, at most 49152 bytes per hardware command (`usb_base.cc:830-905`, the clamp at `:861`; the same clamp at `:784` in the other transfer function); an unaligned buffer gets a bounce buffer and a
  `memcpy` (`usb_base.cc:841-844, 905-908`). `cache_load` is empty in this build: `DATACACHE` is defined nowhere (`usb_base.cc:25-37`).
- USB has no byte loop on the CPU and no command per sector. Its cost per 32 KiB is the three bulk phases, the stick's command latency and the
  HS transfer.

### 5.3 P3 Where the time goes: one 16 MiB read from the SD card at 12.5 MHz (S3)

Board numbers from earlier logs: host, A1200 bitstream "SD read 6130 ms" (T297 D16, start #624, no hash) for about 1.70 MB (the A1200 0.3.0
`.cor` has `bit_size` 1,697,841; the 0.3.2 file on the board was not checked) = about 0.28 MB/s; T297 D13 about 240 KB/s (3.5 MB, hashed);
the GameBoy video about 375 KB/s (§1). 16 MiB = 16.78 MB.

| Layer | Work for 16 MiB | Time | How obtained |
|---|---|---|---|
| FatFs | 513-518 `disk_read` calls, 32769-32774 sectors | < 0.1 s (E) | counts measured (`fat_bench`); little CPU per call |
| SD commands and data on the wire | 32768 CMD17, 523 SPI bytes each with an instant card | 13.2 s | bytes measured (`drv_bench`) x 0.77 us per byte (VHDL count, 12.5 MHz) |
| CRC16 in software | 16.8 M bytes through the table loop | about 2.7 s (E) | about 12 RV32IM instructions per byte for `sdio.cc:81-83`, about 16 cycles at 100 MHz; no RISC-V compiler on the Mac to confirm |
| Stores and loop of the data path | 4.2 M words | about 0.4 s (E) | a few cycles per word |
| Copy into the DDR2 window (GBA) | 512 x 32 KiB `memcpy` | 0.5-1.5 s (E) | the toolchain's `memcpy` variant not checked |
| Steps (GBA) | 128 steps, 10 ms wait each, plus a render | 1.3 s or more | `run.cc:1328`, `gba.cc:247`; render time not measured |
| Save-type scan (GBA) | 16 bytes past each 32 KiB chunk and a seek back: one more single-sector read per chunk, 512 in all | about 1.6 % more commands (E) | `gba.cc:322-330`; not modelled by `fat_bench` |
| The card's access time per CMD17 (NAC), and anything not modelled | the rest | 25-52 s (inferred) | measured total 45-70 s minus the lines above = 0.8-1.6 ms per CMD17 = 1000-2000 token polls per sector |

The floor of today's driver at 12.5 MHz, with a card that answered at once, is about 16-17 s for 16 MiB (about 1.0 MB/s). The measured
45-70 s mean that two thirds of the time or more is spent between a single-block command and its data token. That is an inference from the
numbers, not a measurement: the board proves it by counting the token polls (`fb_timeout` in `sdio.cc:107-114` counts them already).

### 5.4 P4 Ranked options (S4, Alex picks)

Throughputs are estimates (E) from the cycle counts above and the inferred NAC of about 1 ms per command; 16 MiB times are the driver alone
(the GBA's steps and copy add about 2-3 s today).

| # | Change | Expected (E) | What changes | Risk | Proof of the gain | Vivado |
|---|---|---|---|---|---|---|
| 1 | Measure first: the token polls per CMD17 and the time of one 16 MiB read on the board; the same file from a USB stick | - | a temporary log line in `sd_card.cc`; for USB nothing | none | start log / video | no |
| 2 | Multi-block read: one CMD18 per `disk_read` call, CMD12 at the end, SSn held low for the transfer (`force_ss`); a CRC error stops and reads again from the failed sector | about 1.0 MB/s: 16 MiB in about 17 s (today 45-70 s) | `sd_card.cc`, `sdio.cc` (host app and every core app: one source) | low-medium: CMD12 handling differs between cards; SSn toggling inside a multi-block read (hence `force_ss`); the retry path | timed read and poll count on the board, CRC counters 0; a unit with the fake card | no |
| 3 | Faster CRC16 in software (four tables, or 32 bits per step) | +10-15 % on top of 2 | `sdio.cc` | low | unit against the reference CRC, timed read | no |
| 4 | One CMD18 for a whole contiguous run of clusters (the core app's fast-seek map knows the runs) instead of one per cluster | about 3 % on 32 KiB and 128 KiB clusters; large on 4 KiB clusters (4130 calls become a few) | `fm_fs.cc` / `hostfs.cc` read, or a block-device hook | medium: fragmented files, FatFs internals | `fat_bench` counts, timed read | no |
| 5 | 25 MHz in every build: T149's `sd_spi` (IOB flops, timed MISO) into the host block set | with 2: about 1.6 MB/s, 16 MiB in about 11 s | gateware of every build (`host/ultimate_sys.vhd` `i_sd`, the SDK's `blocks/host`, the cores' `mono/host` copies) | medium: timing of every core; T149 D5 stopped it because of the DFX cores' host/core edge, which 0.4.x removes | `trx_report_sd` in the Vivado reports; board CRC counters 0 | yes, every core |
| 6 | CRC16 in the SPI block, the software CRC dropped | with 2 and 5: about 2.0-2.3 MB/s, 16 MiB in 7-8.5 s | gateware and `sdio.cc` | low-medium | sim; board read with a block damaged on purpose | yes |
| 7 | A streaming SD block: continuous shifting with SSn held, a FIFO read 32 bits at a time or DMA into DDR2 (a fifth master on `i_mem_arb`), CRC16 in hardware | at 25 MHz about 3.0 MB/s (ceiling 3.125), 16 MiB in about 6 s | a new gateware block and driver | medium-high | sim; timed board read | yes |
| 8 | 50 MHz: High Speed (CMD6) in SPI mode where the card takes it, or SD native 1-bit mode on the same wires with a native controller (for example the ZipCPU `sdspi` repository, `rtl/sdio`: GPL-3.0 headers, `NUMIO` 1/4/8, DMA optional; a Wishbone/AXI bridge to Gideon's buses needed) | about 5-6 MB/s (ceiling 6.25), 16 MiB in about 3 s | a new controller and driver; the CMD pin bidirectional with a pull-up; the MISO capture at a 20 ns SCK | high: signal quality at 50 MHz on 3.3 V lines, unknown pull-ups, card differences | board, several cards | yes |
| - | 4-bit bus, UHS-I | not possible on this board | - | - | DAT1/DAT2 not wired, 3.3 V only (5.1) | - |
| U | USB: no CPU byte path to remove (DMA, 32 KiB per command). Larger requests per READ(10) (option 4 for USB) cut the per-command cost | unmeasured; expected well above the SD card (E), because no CPU loop and no per-sector command sit in the path | none / `fm_fs.cc` | low | option 1 | no |

With a faster SD path the GBA's fixed costs grow in share (128 waits of 10 ms and the copy: about 10 % at 1 MB/s, about 40 % at 5 MB/s); a step
of fixed time instead of 128 KiB would keep it small (the GameBoy repository's `gba.cc`, not this repository).

### 5.5 P5 Chris Gleisner's remark (S5)

Searched on 2026-12-17: every discussion of Jondalar/TRX64U-MultiCore (44, with bodies, comments and replies, `gh api graphql`); the
discussions of Jondalar/TRX64-Ultimate (none); issues and comments by `chrisgleissner` in Jondalar's repositories (`gh search issues --author`,
`--involves`, `commenter:`); `commenter:chrisgleissner` in the organisation trx64-mc (0 hits). One remark found, in the opening post of
discussion #216 "Scaling Contributor Collaboration and Agentic Development" (2026-12-03), https://github.com/Jondalar/TRX64U-MultiCore/discussions/216:

> **USB navigation performance:** Investigate and eliminate the noticeable delay when entering USB directories, which appears to be virtually
> instantaneous in upstream 1541ultimate.

Alex's answer (https://github.com/Jondalar/TRX64U-MultiCore/discussions/216#discussioncomment-20101080): "Interesting as I though I built on top of
Gideons .cc classes. Feel free to explore that." No issue was opened for it. The remark is about the delay of a directory listing on USB, not
about the throughput of a large read; T322 does not analyse it.

### 5.6 Not done here

- No board measurement (outside this task): the NAC per CMD17, the USB throughput, the real GBA load time.
- The RISC-V cycle numbers of the CRC loop and the copy are estimates; no RISC-V compiler is installed on the Mac.
- `tests/sd_meas/` is not part of the pipeline; `tests/sd_meas/run.sh` runs it on the Mac in seconds.

### 5.7 Writing (2026-12-22)

Alex asked whether a copy by FTP and one from USB to SD are equally slow. The research above looked at reading only. Read in the code: `SdCard::write` (`sd_card.cc:336`) sends one CMD24 per 512-byte sector and
waits after each until the card is done (`sdio_write_block`, `sdio.cc:148`, up to 600000 polls). There is no CMD25 (multi-block write). Both ways end there, so the SD card limits both. Not measured on the board.
Option 2 of 5.4 therefore covers both directions: CMD18 for reading and CMD25 for writing. It matters more than a card reader's speed suggests: the SD card sits inside the case and nobody takes it out for a copy.
