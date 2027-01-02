# T417 — The Ultimate 64 is a third target of MultiCore: host, cores, SDK, building blocks, tools, pipeline, registry and manual

**Status:** PROPOSED, draft (2027-01-02). Written from the code of the proof of concept so that the main session can carry it on.
**Repo:** sdk-foundation (application, blocks, tools, pipeline files), TRX64U-MultiCore (host, packer, installer, manual), the core repositories, registry, website.
**Number:** T417 (table in `TODO.md`).
**Origin:** Alex, 2027-01-02, translated: what has to be adapted in "host and core app -> SDK; gateware -> building blocks, SDK and CLI tool; CI/CD -> GitHub and runner, registry; documentation?"; "a draft would be good so that the MC session has everything to carry it on".
**Depends on:** [T410](T410-one-core-fewer-blocks-per-board.md) (leave out and override per board, 0.5.0). Measurements and results: [T375](T375-u64-cyclone.md).
**Milestone:** open.
**Architecture:** open. No code goes to `integration` before the PASS.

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
| S2 | P1 | On a board without a card slot no row, chip, text or wait names the SD card | emulator pictures with the board type set; board |
| S3 | P2 | Every shared file builds unpatched with Vivado and with Quartus | both builds from the same commit |
| S4 | P2 | The bitstreams of 50T and 100T are unchanged by the U64's column: same keys when only its files change | `ci/keys.py` before and after |
| S5 | P3 | One command builds and packs a core for the Ultimate 64 in a fresh checkout | a run in a fresh checkout |
| S6 | P4 | A change of a shared file that breaks the Ultimate 64 makes a run red | a pipeline run |
| S7 | P5 | A host on the Ultimate 64 offers only files for its chip; a wrong file is refused before anything is written | emulator, unit test of the reader, registry dry run |
| S8 | P6 | A user with the original firmware installs the host without JTAG and can go back; an interrupted write leaves a board that starts | board; negative control, because it writes the flash |
| S9 | P7 | The manual says for each feature whether it exists on the Ultimate 64 | review |
| S11 | P9 | A core for the Ultimate 64 that cannot be placed or routed, or misses its timing, makes its build red; the report names logic, block memory and slack. There is no limit in per cent (D3) | a build with a clock set too fast |
| S12 | P2, P9 | What a core leaves out on the Ultimate 64 is still in its 50T and 100T files | keys and hierarchy reports of all three |
| S13 | P8 | The analogue picture shows machine and menu (D1) | board, after the lines are identified |
| S10 | P8 | The core's fixed list of programs that work on the C64 Ultimate works here too; the first entry is "Plus/4 XL" | board |

## §3 What has to change

### 3.1 Application of host and cores (SDK)

PoC, sdk-foundation branch `feat/board-from-bitstream` (d52cc7f7, e722faf1; pipeline green for both):

- The board type is one byte in the ITU, offset 0x2A: 0 = C64 Ultimate and Elite II, also for a bitstream without the register; 1 = Ultimate 64. Alex on T410 D5, translated: "Derive it from the board type."
- One table, `host-app/software/system/board_info.h`: processor clock, picture rows, width of 480p, missing or different parts, name. It is used by timer, UART, SD speed line, drive bit timer, picture menu, sound chip set-up, name.
- The sound chip's set-up (`sgtl5000.cc`), and the flash addresses for FPGA type 1 (`w25q_flash.cc`).

Needed:

- Marks in the table for: no SD slot (T410 §6; [T415](T415-sd-only-when-a-card-is-in.md) may already cover the chip in the top bar), one power button instead of three, no clock chip with its set-up, no EDID yet.
- The places that still ask for the clock while compiling: `sd_card.cc` (`#if CLOCK_FREQ > 50000000`, the SD divider), `esp32.cc` and `wifi_cmd.cc` (`#if CLOCK_FREQ == 66666667`). The define `-DCLOCK_FREQ=100000000` (`app/lib/appflags.mk`) can go only
  after them, because a missing define counts as 0 in an `#if` and nobody notices. Then lint refuses the name.
- A test that runs the units once with board type 1. Today the Mac build always says type 0, so the new branches of the code are not tested there.
- Patches, apps and add-ons (`.txp`, apps): whether any of them assumes 100 MHz or a flash address was not looked at.

### 3.2 Host

PoC, branch `poc/u64-host` of this repository:

- Flash map for 8 MB (`flashregion.h`), no recovery program and no second application copy (`guard_board.cc`, `flashhealth_board.cc`), the original's settings stay where they are (`cfgseesaw_board.cc`).
- The `.cor` reader knows the chip: `cfw.cc` recognises an Altera image by its first words, because it has no IDCODE in the clear. `cor_pack.py --fpga 5ceba4` packs it.
- The boot program (`bootrom.c`) has a third row of addresses. It skips the comparison of the build stamps, because an Altera image has none.
- The original firmware as a core: its application comes out of its `.cor`, a small start program puts it in place.
- The branch also holds copies of the SDK files of 3.1. They go away when the SDK is released and taken over.

Needed:

- A decision about the protection of the host: the C64 Ultimate has a recovery program and compares stamps, here there is neither. What a broken application does at power-on was not tried.
- A stamp that the host can read from an Altera image. The PoC passes it from outside (`COR_STAMP`).
- One slot only today. Two slots fit by size on paper (T375); [T400](T400-two-core-slots.md) is the spec for that.
- Update of host and cores on this board: `.txu` packer and host reader know two parts.

### 3.3 Gateware: shared blocks

PoC, already parameters with the C64 Ultimate as default (branches `poc/u64-cyclone` of `trx64-mc/c264`, `feat/board-from-bitstream` and `poc/u64-host`): `CPU_MHZ`, `BOARD_TYPE`, `PIC_ROW` in `top.v`, clock and board type in `ultimate_sys.vhd`, the
register in `itu.vhd`. The C264 builds with them for 50T (worst setup slack +0.034 ns) and 100T (+0.199 ns).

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

Needed, all from sdk-foundation (`platform/repo/...`, handed to every core repository):

- `tools/trx64cfg.py`: a third entry in `PARTS` (`u64`, 5CEBA4, IDCODE 0x02B050DD, type 1). `parts` accepts only `["t50"]` or `["t50", "t100"]` today; `same_app()` takes two files.
- `ci/keys.py`, `ci/bits.py`: a third kind of target beside `<id>` and `<id>_100t`. The key must hold the Quartus version, the project settings and the board's column, and not the Vivado files.
- `core.toml`: `[target.u64]` with `without` and the override (T410). The PoC replaces by module name in the file list. Only a core with this table gets a file for the Ultimate 64; all others stay as they are.
- `without` must reach the common part too, not only the core: the cuts of §3.10 that lie there are `jtag`, `wifi`, `tone`, `c64text`, `smooth`, `follow` (names: proposal). `SMOOTH` and `FOLLOW` are parameters already, `NO_JTAG_DBG` and
  `NO_C64VIDEO` are defines; WiFi and tone have no switch today. `core.toml` has `features` and `defs` for the same purpose, so the new table maps to them and adds no third way.
- After the build a check is red when placing or routing failed or a slack is negative, and prints logic and block memory (S11, D3).
- A Quartus build script beside `build_core.tcl`, with a check that fails on a negative slack: Quartus ends without an error then.
- `tools/build_core.sh`, `build_local.sh`, `pack_core.sh`, `release.py`: third file `<id>_U64.cor` (name: proposal).
- `trx64mc`: `platform/trx64mc/updates.py` names `t100` where it says what a change costs; no other place in its Python files names a part.
- A Quartus image of our own. The PoC uses a public image of a third party (Quartus 18.1.1 Lite). The licence terms for an image of ours have to be read first.

### 3.6 Pipeline and runner

- Alex, 2027-01-01, translated: "Then we build locally on the builder for now." So there was no GitHub run for Quartus in the proof of concept.
- Alex, 2027-01-02, translated: "The cores build at Hetzner! That was only an exception for the proof of concept!" So the builder is no part of the product: the lane for the Ultimate 64 goes where the other cores' lanes go, and S5 and S6 are proven there.
- Measured there: a complete C264 takes about 8 minutes with 4 cores and an 8 GB limit.
- For later: the lanes come from `ci/dispatch.py` and the order of the builder from `ci/order.py`. A lane `bits:<id>_u64` needs a runner with Quartus.
- One lane more, and only in repositories whose core has `[target.u64]`. With the first step of §3.10 these are three.
- The rented server is taken, kept and deleted by `ci/ephemeral/vivado_server.py` and bound to Vivado by name and image. It needs the tool as a parameter, not a second script. A Quartus run needs a small server (4 cores, 8 GB).
- The plan step (`ci/dispatch.py`) sets one waiting time for all when a 100T file is missing. With a third kind of target the time belongs to the target.
- Emulator: whether ue2emu can show this board (board type 1, 60 MHz, 576p and 480p, no card) was not asked. Without it S2 and S7 have no emulator proof. The peer session of ue2emu owns that.

### 3.7 Registry, website, download in the host

- Registry: `tools/common.py` (`PARTS`), `corcheck.py`, `indexgen.py`, `buildindex.py`, `publish_entry.py`, `firmware.py`, `txpcheck.py`, `vendor/txu_pack.py` and `publish.yml` know `t50` and `t100`. Needed: `[u64]` in an entry and `index-u64.json`.
- A Cyclone file cannot name its chip by an IDCODE inside the image, so the check takes the `.cor` manifest and the first words of the image.
- The host picks its index by chip (`host/app/lib/regclient.h`). An old host must not stumble over the new table; proposal: it never sees it, because it reads its own index only.
- Entry and website say what is missing on this board (T410 S6).
- Website: `tools/prepare-mc-downloads.py`, `content/multicore.md`, `content/mc-architecture.md`.
- Alex decides whether the Ultimate 64 is listed in public at all, and from when.

### 3.8 Installation, missing connections, faults

- **Installer:** none. On the C64 Ultimate the installer is an update file that the original firmware starts. Here the original takes an `.u64` file, and the lower half of the flash is write protected by the chip, which an installer has to lift and set
  again, as [T406](done/T406-installer-lifts-flash-lock.md) does on the other board. Not tried.
- **Way back:** the PoC restores a backup over JTAG. A user needs a way without it.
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

Uncertainty of C1 and C2: about 300 ALM. The estimate of T375 section 9 (5,100 ALM) is disproved by the built C264.

**Commodore and Amiga** (core without the common part; range of the ALM about -8 % / +12 %):

| Core | Out | Core ALM | M10K | with 10,100 | with C1 | with C2 | Still usable? |
|---|---|---:|---:|---:|---:|---:|---|
| C264 | nothing | 5,240 (measured) | 191 | 83 % | 79 % | 73 % | yes, complete |
| VC-20 | nothing | 4,700 | 76 | 80 % | 76 % | 71 % | yes, complete |
| PET | 6809, so no SuperPET; one DOS ROM set instead of two | 5,100 | 171 | 82 % | 78 % | 73 % | yes, every 40 and 80 column PET |
| Amiga 500 | hard disks, clock chip, shared folder; sprites and bitplanes at OCS width | 8,300 | 110 | 100 % | 95 % | 90 % | yes, with floppies only |
| C64 SuperCPU | `.crt` emulation, cartridge port, socket sound, turbo page | 9,100 | 159 | 104 % | 100 % | 94 % | partly |
| C128 | Z80, REU, cartridge port, bus trace, socket sound, turbo page; VDC with 16 KB | 9,300 | 155 | 105 % | 101 % | 96 % | no CP/M, so not a complete C128 |
| Amiga 1200 | as Amiga 500; frame buffer with 16 bit | 9,450 | 107 | 106 % | 101 % | 96 % | floppy games only |

- C128 and SuperCPU have an analogue block of their own outside the machine, about 300 ALM, which is not in their row.
- **PET:** with SuperPET and both ROM sets it needs 210 M10K and does not fit. Three chips of the drive keep their RAM in registers, because a reset clears it (`M6532.sv:86`); without that line about 700 ALM less, nothing lost.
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
| shared, first | one two-port memory block for all; `drive_mem` smaller (200 LUT became 407 ALM); memory attributes for both makers; debug and WiFi switchable | C264 again |
| C264 | `[target.u64]`, the "Plus/4 XL" fault, analogue picture | program list of S10 |
| VC-20 | needs the real-time DDR2 port `c_*` for cartridges, which the C264 does not use; then as C264 | cartridge image, drive, both picture rates |
| PET | RIOT RAMs, `superpet` in `without`, one ROM set by choice at the start | 40 and 80 columns, IEEE drive, tape |

## §4 Order (proposal)

1. Architect reads T410 and this spec together; they share the notation in `core.toml`.
2. Application and table (3.1) with the missing marks. It changes nothing on the C64 Ultimate and can be released alone.
3. Shared sources that both tools read (3.3), block by block, each with a build for 50T and 100T.
4. Board column and tools (3.4, 3.5), with the lane at Hetzner. From here the hand-made scripts are gone.
5. The cores in the order of §3.10: C264 with its "Plus/4 XL" fault, VC-20, PET. The analogue picture (D1) comes with the C264: the lines are measured on the board first.
6. Host: protection, update, installer (3.2, 3.8).
7. Registry, website, pipeline, manual.

## §5 Questions for Alex, one at a time

- Q1 Does this become a product for users, or stay a proof of concept for us? **Answered (Alex, 2027-01-02, translated): "It shall become (1) [a product for users], possibly in a 'light' variant, because we do not know yet how we do that with
  the cores."** So steps 6 and 7 are needed. What "light" contains is open and hangs on Q3 and on T410.
- Q2 May the pin list be published? **Answered (Alex, 2027-01-02, translated): "Public."** [u64-pins.md](../u64-pins.md).
- Q3 Which cores are offered on it first? Proposal: C264, VC-20, PET (§3.10).
- Q4 Does the cartridge port belong to the first version?
- Q5 May the PET leave out the SuperPET model on this board? Without that it does not fit.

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
