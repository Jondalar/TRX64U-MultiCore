# T417 — The Ultimate 64 is a third target of MultiCore: host, cores, SDK, building blocks, tools, pipeline, registry and manual

**Status:** PROPOSED, concept finished, on hold (2027-01-02, D5). Nothing is built until Alex says so.
**Repo:** sdk-foundation (application, blocks, tools, pipeline files), TRX64U-MultiCore (host, packer, installer, manual), the core repositories, registry, website.
**Number:** T417 (table in `TODO.md`).
**Origin:** Alex, 2027-01-02, translated: what has to be adapted in "host and core app -> SDK; gateware -> building blocks, SDK and CLI tool; CI/CD -> GitHub and runner, registry; documentation?"; "a draft would be good so that the MC session has everything to carry it on".
**Depends on:** [T410](T410-one-core-fewer-blocks-per-board.md) (leave out and override per board, 0.5.0). Measurements and results: [T375](T375-u64-cyclone.md).
**Milestone:** open.
**Architecture:** PASS on 2027-01-02, second reading (efdbc9eac; its notes are worked in). It covers T417 only: nothing that reads `[target.u64]` or puts the list into the `.cor` is built before T410 has taken over the notation and has its own PASS.

How to read it: "PoC" = exists on a branch and ran on one board. "Needed" = does not exist. "Proposal" = mine (Claude), not decided. Decisions of Alex are quoted.

---

## §1 The problem

MultiCore is made for one board with two chips (XC7A50T, XC7A100T). The proof of concept shows that host, C264 and the original firmware 3.16 run on the older Ultimate 64 (Cyclone V 5CEBA4). It was put together by hand: shared sources are copied,
patched by scripts for Quartus, built by shell scripts on the builder and written over JTAG. Nobody else can build it, and a change of a shared file can break it unnoticed.

| Part | Today |
|---|---|
| P1 Application (host and core) | 100 MHz, the 1080p default, chips and flash map of the C64 Ultimate were assumed; changed on branches |
| P2 Gateware | Xilinx blocks and spellings in shared files; 9 kinds of patches in the copy that is built |
| P3 Build tools | stage, key, pack and local build know two parts, `t50` and `t100` |
| P4 Pipeline | Vivado only |
| P5 Registry, website, host download | two index files, two tables per entry |
| P6 First installation and update | no installer; the host was written over JTAG |
| P7 Documentation | says C64 Ultimate and Elite II everywhere |
| P8 Faults and missing connections | list in §3.8 |
| P9 Which cores fit | only the C264 is built; the others are calculated in §3.10 |

## §2 Scenarios

| # | Solves | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | The same application file runs on the C64 Ultimate and on the Ultimate 64, each with its own clock, picture modes and parts | `same-app` check of the packer; both boards |
| S2 | P1 | On a board without a card slot there is no row, no chip and no wait for the SD card. Help texts may say "card or stick" (T415 D4; Q6) | emulator pictures with chip type 1; board |
| S3 | P2 | Every shared file builds unpatched with Vivado and with Quartus | both builds from the same commit |
| S4 | P2 | The bitstreams of 50T and 100T are unchanged by the U64's column: same keys when only its files change | `ci/keys.py` before and after |
| S5 | P3 | One command builds and packs a core for the Ultimate 64 in a fresh checkout | a run in a fresh checkout |
| S6 | P4 | A change of a shared file that breaks the Ultimate 64 makes the run of the core red that takes this file over (each core has its own copy) | a pipeline run of the C264 |
| S7 | P5 | A host on the Ultimate 64 offers only files for its chip; a wrong file is refused before anything is written | emulator, unit test of the reader, registry dry run |
| S8 | P6 | A user with the original firmware installs the host without JTAG and can go back. Everything is checked before the first erase, every part is read back, a failed part is written again up to three times; until the power goes off the original stays startable, and the page warns | board; negative control: a write that fails |
| S14 | P6 | Host and core are updated on this board from the registry | emulator, then board |
| S15 | P9 | VC-20 and PET start, show machine and menu, load from a disk image and take keys | board |
| S9 | P7 | The manual says for each feature whether it exists on the Ultimate 64 | review |
| S11 | P9 | A core for the Ultimate 64 that cannot be placed or routed, or misses its timing, makes its build red; the report names logic, block memory and slack. There is no limit in per cent (D3) | a build with a clock set too fast |
| S12 | P2, P9 | What a core leaves out on the Ultimate 64 is still in its 50T and 100T files | keys and hierarchy reports of all three |
| S13 | P8 | The analogue picture shows machine and menu (D1) | board, after the lines are identified |
| S10 | P8 | The core's fixed list of programs that work on the C64 Ultimate works here too; the first entry is "Plus/4 XL" | board |

## §3 What has to change

### 3.1 Application of host and cores (SDK)

PoC, sdk-foundation branch `feat/board-from-bitstream` (d52cc7f7, e722faf1; pipeline green for both):

- The board type is one byte in the ITU, offset 0x2A. **To be removed:** every bitstream already names its chip in the capability word, bits 29:28 (`CAPAB_FPGA_TYPE`, 1 = Ultimate 64), and host, boot program and `w25q_flash.cc` read only that.
  `board_type()` in `board_info.h` reads these bits too; the register, `g_board_type` and `BOARD_TYPE` go away. Alex's T410 D5, translated: "Derive it from the board type", stays fulfilled.
- One table, `host-app/software/system/board_info.h`: processor clock, picture rows, width of 480p, missing or different parts, name. It is used by timer, UART, SD speed line, drive bit timer, picture menu, sound chip set-up, name.
- The sound chip's set-up (`sgtl5000.cc`), and the flash addresses for FPGA type 1 (`w25q_flash.cc`).

Needed:

- Marks in the table for: no SD slot (T410 §6; [T415](T415-sd-only-when-a-card-is-in.md) may already cover the chip in the top bar), one power button instead of three, no clock chip with its set-up, no EDID yet.
- The places that still ask for the clock while compiling: `sd_card.cc` (`#if CLOCK_FREQ > 50000000`, the SD divider), `esp32.cc` and `wifi_cmd.cc` (`#if CLOCK_FREQ == 66666667`). The define `-DCLOCK_FREQ=100000000` (`app/lib/appflags.mk`) can go only
  after them, because a missing define counts as 0 in an `#if` and nobody notices. Then lint refuses the name.
- A test that runs the units once with board type 1. Today the Mac build always says type 0, so the new branches of the code are not tested there.
- Who decides what the application hides: what the board lacks comes from the board table; what the gateware can answer is asked there, as Frame follow is today (`app/video/videomode.cc`); everything else comes from the list in the `.cor` (T410 D2).
- `-DCLOCK_FREQ` stands in two more places: the makefiles of `coreapp` and `hostrecovery` under `host-app/target/u64ii/riscv/`.
- Patches, apps and add-ons (`.txp`, apps): whether any of them assumes 100 MHz or a flash address was not looked at.

### 3.2 Host

PoC, branch `poc/u64-host` of this repository:

- Flash map for 8 MB (`flashregion.h`), no recovery program and no second application copy (`guard_board.cc`, `flashhealth_board.cc`), the original's settings stay where they are (`cfgseesaw_board.cc`).
- The `.cor` reader knows the chip: `cfw.cc` recognises an Altera image by its first words, because it has no IDCODE in the clear. `cor_pack.py --fpga 5ceba4` packs it.
- The boot program (`bootrom.c`) has a third row of addresses. It skips the comparison of the build stamps, because an Altera image has none.
- The original firmware as a core: its application comes out of its `.cor`, a small start program puts it in place.
- The branch also holds copies of the SDK files of 3.1. They go away when the SDK is released and taken over.

Needed:

- **A new flash map, first of all.** The PoC's slot for the application is 0x16FF00 less 12 bytes = 1,507,060 bytes. Today's application is larger: 1,530,928 and 1,536,068 bytes on two branches of 2027-01-01 and 01-02, so 23,868 and 29,008 too many. The
  build does not notice, because its limit is the 100T's slot (`ci/lib.sh`, 0x1BFFF4). Proposal, calculated and not tried:

  | Area | From | Size |
  |---|---|---|
  | host bitstream (today 1,485,056 bytes) | 0x000000 | 0x200000 |
  | recovery program | 0x200000 | up to the record |
  | record of the application | 0x23F000 | one sector |
  | application, same slot size as on the 100T | 0x240000 | 0x1C0000 |
  | drive | 0x400000 | 4,096,000 bytes |

  The original's start record (12 bytes at 0x290000) stays as a hole in the application's area; boot program, installer and update read and write the application in two pieces. The common build limit is then 0x1BFFF4 less the size of the hole. Every update has to write
  the 12 bytes again, because they lie in a sector that the application's erase clears.
- **Protection of the host:** with this map the recovery program of the C64 Ultimate has a place. Without it, what a broken application does at power-on was not tried.
- A stamp that the host can read from an Altera image. The PoC passes it from outside (`COR_STAMP`).
- One core slot. Two do not fit: two images of the C264 are 4,144,640 bytes, the drive has 4,096,000. [T400](T400-two-core-slots.md) does not apply to this board as long as that is so.
- Update of host and cores on this board: `.txu` packer and host reader know two parts.

### 3.3 Gateware: shared blocks

PoC, already parameters with the C64 Ultimate as default (branches `poc/u64-cyclone` of `trx64-mc/c264`, `feat/board-from-bitstream` and `poc/u64-host`): `CPU_MHZ`, `BOARD_TYPE`, `PIC_ROW` in `top.v`, clock and board type in `ultimate_sys.vhd`, the
register in `itu.vhd`. The C264 builds with them for 50T (worst setup slack +0.034 ns) and 100T (+0.199 ns).

`CPU_MHZ` and `PIC_ROW` in `top.v` exist only in the C264 and the host. VC-20 and PET have copies of their own, so the change goes into the foundation block `host-platform/large-core-host` first and reaches the cores from there.

Still patched in the copy that is built. Each line needs a place in the shared source, or a file of the board:

| What | Files in the PoC | Proposal |
|---|---|---|
| Names of memory styles (`block`, `distributed`) mean registers to Quartus | every file with such an attribute | both attributes side by side in the blocks; lint refuses one alone |
| Memory with two writing ports | `c264_mem.v`, and one like it in most cores | one shared block `tdp_ram`, one version per maker |
| Boot memory, single-port memory | `bootrom_8k.vhd`, `spram.vhd` | override per maker |
| FIFO and USB memories | Gideon's own Altera versions from `vendor/gideon` | override per maker |
| `localparam` in a parameter list, enum widths | HDMI encoder, SID | write it so that both read it |
| Unions | `sid_control.sv` | plain struct for both |
| Tables made with real numbers | `sid_filter.sv`, `sid_dac.sv` | table as a generated file for both |
| A byte selected with a calculated range | `drive_mem.vhd` | loop form for both |
| JTAG pins and flash clock as ports | `top.v`, `jtag_dbg.v` | part of the board's frame |
| Flash commands with 4-byte addresses | `flash_gate.vhd`, `ultimate_sys.vhd` | parameter; the checks of erase and program must be proven again |

### 3.4 Gateware: the Ultimate 64's own column

PoC, private tools repository, branch `jtag/u64-sample`, `pinmap/u64/{c264,host,fit}`: frame (`u64_top.v`), pins, timing rules, DDR2 controller, HDMI output, keyboard scanner for the PLD, stand-ins for the Xilinx blocks (`xil_c5.v`), start of another
bitstream (`icap_c5.v`), project writer (`qsf.py`).

- Proposal: a block `host-platform/board-u64` in sdk-foundation, and one frame for host and cores. Today host and C264 have a frame each, nearly the same.
- The pin list is public: [u64-pins.md](../u64-pins.md) and `docs/u64-pins.qsf` (Alex, 2027-01-02). So the block can be complete in a public repository, and other authors can build for this board.
- Rules found on the board that must be kept: load clock 50 MHz and not Quartus' default of 100; the board's reset line driven high; one line that switches the board off must never go low (both in the pin list).
- The stand-ins copy the Xilinx blocks' behaviour only as far as host and C264 use them. Each further core has to be checked for other uses: clock units, delays, DSP blocks.
- The chip has four PLLs. A core with more clocks of its own needs a plan for them first.

### 3.5 Tools (stage, keys, pack, `trx64mc`)

**Notation in `core.toml`** (proposal to T410, whose §6 leaves it open; the main session owns that spec):

- `parts = ["t50", "t100", "u64"]` says what is built. A core without `u64` in it gets no file for this board, and nothing changes for it.
- `[target.u64]` is optional and says only what differs: `without` (blocks), `defs` (switches of the build), `replace` (a list `"<shared file>" = "<board file>"`). No folder whose files win by name. No table = everything, as T410 D1 says.
- C264, VC-20 and PET set their switches in `cores/<id>/build.tcl`, which is in the 50T and 100T keys and is therefore not touched. `build_u64.sh` goes past it: it reads `mono/build_mono.tcl`, which takes `TRX_FEATURES` and `TRX_DEFS` from outside, and
  passes the switches from `[target.u64]` (checked for C264 and PET, not for the VC-20).
- The cuts of §3.10 in the common part (`wifi`, `tone`, `c64text`, `smooth`, `follow`) are `defs`, no blocks: T410 S5 makes a name red that is no block. They are needed for the trial of the Amiga 500 only.
- A cut made with `defs` would be invisible to the application. Point for T410: the list in the `.cor` also takes names that are no gateware block, and lint checks them against a list of known names.
- The list of sources comes from the core's own Tcl files, read with the Vivado commands replaced, as the PoC does (`fit/list.tcl`). No second list.

**The 50T and 100T keys must not move (S4).** `tools/build_core.sh`, `build_core.tcl`, `stage_core.py`, the folder `cores/<id>/` and every file in `stage.toml` are in them. So, as for the 100T with `build_part.py`:

- A script of its own, `tools/build_u64.sh`, is only in the Ultimate 64's key. It is red when placing or routing failed or a slack is negative (Quartus ends without an error then), and prints logic and block memory (S11, D3).
- The core's files for the board lie in `cores/<id>/u64/` with a stage list of their own; the other two keys leave this folder out.
- The key holds the Quartus version, the project settings and the board's column, and not the Vivado files.

**Files to change**, sdk-foundation `platform/repo/...`:

- `tools/trx64cfg.py`: `PARTS` (5CEBA4, IDCODE 0x02B050DD, type 1), `parts`, `split_target()`, `same_app()`, the reserved suffix, and `part_of_bit()`: an Altera image has no IDCODE there.
- `ci/keys.py`, `ci/bits.py`, `ci/lane.sh` (chooses the build, names the file, compares two files), `ci/lint.sh`, `.github/workflows/matrix.yml` (cache key of two entries), `tests/tools/test_parts.py`.
- `tools/build_local.sh`, `pack_core.sh`, `cor_part.py`, `ci/release.py`: third file `<id>_U64.cor` (name: proposal).
- `trx64mc`: `updates.py`, `delivery.py`, `answers.py` name two parts.
- A Quartus image of our own. The PoC uses a public image of a third party (Quartus 18.1.1 Lite). The licence terms for an image of ours have to be read first.

**The host's lane in this repository:** `ci/lib.sh`, `bitstream.sh`, `keys.sh`, `collect.sh`, `package.sh`, `update.sh`, `fetch_bits.py`, `publish_bits.py`, `matrix.yml`; `tools/txu_pack.py`, `release_files.py`, `promote_package.py`, `core_toml.py`.

### 3.6 Pipeline and runner

- Alex, 2027-01-01, translated: "Then we build locally on the builder for now." So there was no GitHub run for Quartus in the proof of concept.
- Alex, 2027-01-02, translated: "The cores build at Hetzner! That was only an exception for the proof of concept!" So the builder is no part of the product: the lane for the Ultimate 64 goes where the other cores' lanes go, and S5 and S6 are proven there.
- Measured on the builder: a complete C264 takes about 8 minutes with 4 cores and an 8 GB limit.
- The Quartus image goes into the same server snapshot as Vivado (`ci/ephemeral/snapshot.sh`). `ci/ephemeral/vivado_build.sh` already builds every missing bitstream on one server, one after the other. So there is no second server, no second server
  script and no waiting time per target: it is about 8 more minutes.
- One bitstream more, and only in repositories whose core names `u64` in `parts`. With the first step of §3.10 these are three.
- Emulator: the scripts already set the capability word that names the chip (`EMU_CAPS` in `tests/hostapp/emu_host.sh`). Whether type 1 alone gives the pictures for S2 and S7 was not tried; else the session of ue2emu is asked.

### 3.7 Registry, website, download in the host

- Registry: `tools/common.py` (`PARTS`), `publish.yml`, `vendor/txu_pack.py`, and the messages of `corcheck.py` and `publish_entry.py`. `indexgen.py`, `buildindex.py` and `firmware.py` run over `PARTS` and need no change. Result: `[u64]` in an entry and `index-u64.json`.
- A Cyclone file cannot name its chip by an IDCODE inside the image, so the check takes the `.cor` manifest and the first words of the image.
- The host picks its index by chip (`host/app/lib/regclient.h`). An old host must not stumble over the new table; proposal: it never sees it, because it reads its own index only.
- Entry and website say what is missing on this board (T410 S6).
- Website: `tools/prepare-mc-downloads.py`, `content/multicore.md`, `content/mc-architecture.md`.
- Alex decides whether the Ultimate 64 is listed in public at all, and from when.

### 3.8 Installation, missing connections, faults

- **Installer:** none. On the C64 Ultimate the installer is an update file that the original firmware starts. Here the original takes an `.u64` file, and the lower half of the flash is write protected by the chip, which an installer has to lift and set
  again, as [T406](done/T406-installer-lifts-flash-lock.md) does on the other board. Not tried.
- **Not promised:** that a board survives a power cut while the host is written. The chip always loads from address 0, and the host lies there. The C64 Ultimate's manual says the same of its installation.
- **Way back:** the PoC restores a backup over JTAG. To be tried first: start the original 3.16 as a core and run the user's own update file from its file browser. That needs no new tool.
- **The original firmware** is not ours to publish. The PoC's `.cor` was made from the user's own update file; a tool for users does not exist.
- **Not connected:** cartridge port, SID sockets, cassette, WiFi, analogue picture. The board has no card slot (Alex).
- **Not tested:** every key, joystick directions, analogue sound and a real drive on the serial port. The pins are the same on every Ultimate 64: the original's one update file serves them all (Alex).
- **Known fault:** "Plus/4 XL" does not start; it works on the C64 Ultimate (T375).
- **Which cores fit:** §3.10.

### 3.9 Documentation

- Manual: 01 (which boards), 02 (installation), 08 (settings), 09 (update, way back), 11 (cores per board), 13 (original firmware), 14 (recovery), 15 (troubleshooting), 17 (glossary).
- sdk-foundation: a page beside `docs/upstream/both-parts.md` for three targets, `build-local.md`, `registry.md`, README of the board block.
- core-example: an example of `[target.u64]`. Registry: README and CONTRIBUTING with the third table.
- `docs/layering-map.md` and the architecture page (website and wiki) with a third column.

### 3.10 The cores: what goes out, and in which order

From 2027-01-02, by two readers: the architect agent (cores) and this session (common part). **Measured** are only the C264, the host and the sizes on the XC7A50T. Everything else is **calculated** from them, nothing of it was built. 81 % of
the logic is proven (14,969 ALM). Above that nothing is excluded by the number alone: what counts is that placing and timing succeed (D3). 308 M10K is a hard end.

**Common part** (everything that is not the machine: processor, USB, network, HDMI, analogue picture, menu layers, DDR2):

| State | ALM | M10K | What is missing for the user |
|---|---:|---:|---|
| as in the built C264 | 9,811 | 94 | analogue picture (D1) |
| with the analogue picture | about 10,100 | 108 | nothing |
| C1: without debug blocks, WiFi, clock chip sequencer, second keyboard unit | about 9,300 | 97 | WiFi, which is not connected on this board today |
| C2: C1 without tone presets, C64 freeze text, smoothing, Frame follow | about 8,350 | 93 | these four; without Frame follow the picture does not run at the machine's own rate |

C264, VC-20 and PET need neither C1 nor C2. These cuts are for the trial of the Amiga 500.

Uncertainty of C1 and C2: about 300 ALM. The estimate of T375 section 9 (5,100 ALM) is disproved by the built C264.

**Commodore and Amiga** (core without the common part; range of the ALM about -8 % / +12 %):

| Core | Out | Core ALM | M10K | with 10,100 | with C1 | with C2 | Still usable? |
|---|---|---:|---:|---:|---:|---:|---|
| C264 | nothing | 5,240 (measured) | 191 | 83 % | 79 % | 73 % | yes, complete |
| VC-20 | nothing | 4,700 | 76 | 80 % | 76 % | 71 % | yes, complete |
| PET | 6809, so no SuperPET; one DOS ROM set instead of two; RAM of three drive chips in block memory (already counted) | 5,100 | 171 | 82 % | 78 % | 73 % | yes, every 40 and 80 column PET |
| Amiga 500 | hard disks, clock chip, shared folder; sprites and bitplanes at OCS width | 8,300 | 110 | 100 % | 95 % | 90 % | yes, with floppies only |
| C64 SuperCPU | `.crt` emulation, cartridge port, socket sound, turbo page | 9,100 | 159 | 104 % | 100 % | 94 % | partly |
| C128 | Z80, REU, cartridge port, bus trace, socket sound, turbo page; VDC with 16 KB | 9,300 | 155 | 105 % | 101 % | 96 % | no CP/M, so not a complete C128 |
| Amiga 1200 | as Amiga 500; frame buffer with 16 bit | 9,450 | 107 | 106 % | 101 % | 96 % | floppy games only |

- C128 and SuperCPU have an analogue block of their own outside the machine, about 300 ALM, which is not in their row.
- **PET:** with SuperPET and both ROM sets it needs 210 M10K and does not fit. With one ROM set it is about 192, so 300 of 308 in all, and about 89 to 93 % of the logic: a trial would decide (D3, Q5). Three chips of the drive keep their RAM in
  registers, because a reset clears it (`M6532.sv:86`); without that line about 700 ALM less, nothing lost. If the SuperPET goes: it is a value of the row Model, not a row. A stored "SuperPET" must run as an 8032 in application and gateware,
  or the machine has no processor.
- **C264:** block memory is the tighter limit, 299 of 308, with an analogue picture that is calculated only. Measure it before the VC-20 starts.
- **C128:** it can start without the Z80 (`c64_bus_arbiter_c128.v`, `z80_first`). The bit that hands over to the Z80 must then be tied off, or a program stops the machine for good (`cpu_rdy` in `c64_top_c128.v`).
- **Amiga:** whether the chipset keeps real time on the 8-bit DDR2 is not known. The core counts its own stalls, so a short board test answers it.
- **SuperCPU:** slack 0.021 ns on the XC7A50T; its timing exceptions are written for Vivado's names.

**Other cores**, from the old table of T375 with the new common part, rougher still and without any cut: Apple IIe and ZX Spectrum about 73 % with C1, Atari 800 and Game Boy 81 %, CPC 84 %, NES 87 % (82 % with C2). ZX Next, SNES, Neo Geo,
MSX, GBA and MSX2 are above 90 % with C2.

**What makes sense (proposal, not decided):**

1. **First step: C264, VC-20, PET.** They fit without touching what the machine is. That is the "light" variant of Q1.
2. **Second step:** 8-bit machines with room: Apple IIe, ZX Spectrum, Atari 800. Their rows are calculated again before any work.
3. **C128 and Amiga 1200: out for now** (D2, decided).
4. **Amiga 500 and SuperCPU: a trial decides, not the percentage** (D3). With C2 they are calculated at 90 % and 94 %. Known so far: the C264 at 81 % already touches 97 % of the LABs, so how much more can be packed is open. The Amiga 500
   comes first; the SuperCPU has the smaller timing margin.

**Port strategy**

| Core | Steps | Board test |
|---|---|---|
| shared, first | one two-port memory block for all; `drive_mem` smaller (200 LUT became 407 ALM); memory attributes for both makers | C264 again |
| C264 | `[target.u64]`, the "Plus/4 XL" fault, analogue picture | program list of S10 |
| VC-20 | needs the real-time DDR2 port `c_*` for cartridges, which the C264 does not use; then as C264 | cartridge image, drive, both picture rates |
| PET | RIOT RAMs, if Q5 says out: a switch in `defs`, and Model without the value SuperPET, one ROM set by choice at the start | 40 and 80 columns, IEEE drive, tape |

## §4 Order (proposal)

Each step ends with something that can be used or released by itself. The architect proposes to make steps 2 to 4 specs of their own; not decided (Q8).

1. **Application and notation:** T410's notation (3.5), board query from the capability word, table with the missing marks (3.1). Changes nothing on the C64 Ultimate.
2. **A core builds for the Ultimate 64:** shared blocks, board column, tools, pipeline (3.3 to 3.6), proven with the C264 at Hetzner, with the analogue picture (its lines are measured on the board first) and the "Plus/4 XL" fault. Then VC-20 and PET.
3. **The host:** flash map, recovery, installer, update, way back (3.2, 3.8).
4. **Registry, website, manual** (3.7, 3.9).
5. Trial of the Amiga 500, then the SuperCPU (3.10). Needs step 2 only.

## §5 Questions for Alex, one at a time

- Q1 Does this become a product for users, or stay a proof of concept for us? **Answered (Alex, 2027-01-02, translated): "It shall become (1) [a product for users], possibly in a 'light' variant, because we do not know yet how we do that with
  the cores."** So steps 3 and 4 of §4 are needed. What "light" contains is open and hangs on Q3 and on T410.
- Q2 May the pin list be published? **Answered (Alex, 2027-01-02, translated): "Public."** [u64-pins.md](../u64-pins.md).
- Q3 Which cores are offered on it first? **Answered (Alex, 2027-01-02): C264, VC-20, PET** (§3.10).
- Q4 Does the cartridge port belong to the first version?
- Q5 PET: leave the SuperPET model out, or try one build with it first?
- Q6 Is it enough that help texts say "card or stick" on this board, while every row, chip and wait for the card is gone?
- Q7 Does the host for this board build at Hetzner too, like the cores?
- Q8 One spec, or steps 2 to 4 as specs of their own?

## §6 Where the proof of concept lies

| What | Where |
|---|---|
| Application | `trx64-mc/sdk-foundation`, branch `feat/board-from-bitstream` |
| C264, shared gateware | `trx64-mc/c264`, branch `poc/u64-cyclone` |
| Host | this repository, branch `poc/u64-host` |
| Board column, pin document, build and flash scripts, measurements | private tools repository, branch `jtag/u64-sample`: `docs/u64-pinmap.md`, `pinmap/u64/`, for the host `pinmap/u64/host/README.md` |
| Results | [T375](T375-u64-cyclone.md) |

## §7 Decisions taken while building

- D1 (Alex, 2027-01-02, translated: "The analogue picture stays!!!") The analogue picture is no candidate for a cut on the Ultimate 64. It has to be connected: the about 30 lines to the
  video converter are not identified yet. The proof of concept's sizes do not contain it, because its outputs led nowhere and Quartus removed most of the block (208 ALM, no block memory left).
  Calculated, not built: about 280 ALM and 14 M10K more in every core.
- D2 (Alex, 2027-01-02, translated: "C128 and Amiga 1200 can go out for now") Neither core is ported to the Ultimate 64 for now. Their rows in §3.10 stay as the reason.
- D3 (Alex, 2027-01-02, translated: "90 % or 97 % are not bad, as long as placement and timing work") A full chip is no reason to refuse a core. The measure is a build that places, routes and meets its timing.
- D4 (Alex, 2027-01-02, "ok" to the explanation and the recommendation) The new flash map of §3.2 is the way, not a stronger packer. The application stays packed with LZ4 as today (2,533,936 bytes unpacked, 1,536,080 packed on 2027-01-02).
- D5 (Alex, 2027-01-02, translated: "1, but it is not built now!!!! You are then finished with the concept and so on for the time being") First cores: C264, VC-20, PET. No building now; the concept is finished for the time being. Q4 to Q8 stay open until
  the work is taken up.
