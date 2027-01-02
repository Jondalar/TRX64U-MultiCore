# T375 — MultiCore with large cores on the old Ultimate 64 (Cyclone V): what fits, how a core starts, how it is built

**Status:** PROPOSED (2026-12-28), analysis on paper only: nothing built, no synthesis run.
**Repo:** TRX64U-MultiCore (host, SDK, tools, CI); every core repository would get a second target.
**Number:** T375.
**Origin:** Alex, 2026-12-28 (translated): "I mean MultiCore with large cores. And yes, some things may not work. Make a new analysis. No building! FPGA size and parts, how could it work instead of IPROG, how would we build it, it needs other runners."
**Depends on:** nothing. Base: T27 and T70 of TRX64-Ultimate (trial syntheses of the C64 core, 2026-10-08).
**Milestone:** none.

---

## §1 The chip

5CEBA4F23C8 (header of Gideon's `u64.sof`), one hardware revision examined so far: 1.2 (T27).

| | 5CEBA4 | XC7A50T | Remark |
|---|---|---|---|
| Logic | 18,480 ALM | 32,600 LUT6 | 1 LUT6 of our designs = 0.73 to 0.83 ALM (T27: 26,019 LUT gave 21,477 ALM, about 19,000 after the RAM rewrites), so the chip is worth about 24,000 LUT |
| Registers | 73,920 (Device Overview; T27 counts 36,960) | 65,200 | no limit |
| Block RAM | 308 M10K, 3,080 Kb | 75 tiles, 2,700 Kb | one tile takes up to 4 M10K |
| DSP | 66 blocks, 132 multipliers 18x18 | 120 | enough |
| PLL | 4 | 5 MMCM, 5 PLL | all 4 are used (T70) |
| Memory controller | 1 hard one | none | usable only when the board wires the DDR2 to its pins: unknown |
| Transceivers | none | 4 | HDMI 480p/576p only (T27) |

## §2 Which core fits (estimate, +/- 10 %)

**Superseded by section 9 (same day): this table counts the DDR2 controller twice and blocks the U64 does not need.**

LUT and block RAM of the released 0.9.0-SDK builds (whole bitstream, host part included), ALM = LUT x 0.75 + 1,700 for a DDR2 controller in logic, M10K = tiles x 4 + 14.
T70 closed at 85 % without the DDR2 controller and expected 95 % with it as the end of what works.

| Core | LUT | tiles | ALM est. | of 18,480 | M10K est. of 308 | |
|---|---:|---:|---:|---:|---:|---|
| Host alone (share of a core build, about 11,800 LUT) | 11,800 | 17 | 10,600 | 57 % | 82 | fits |
| DDT No VIC | 14,665 | 26.5 | 12,700 | 69 % | 120 | fits |
| Apple IIe | 16,978 | 61 | 14,400 | 78 % | 258 | fits |
| ZX Spectrum | 16,997 | 67.5 | 14,400 | 78 % | 284 | fits |
| VIC-20 | 19,035 | 46.5 | 16,000 | 86 % | 200 | likely |
| Atari 800 XL | 19,070 | 54 | 16,000 | 87 % | 230 | likely |
| Game Boy | 19,173 | 49 | 16,100 | 87 % | 210 | likely |
| C264 | 19,722 | 72 | 16,500 | 89 % | 302 | tight, block RAM too |
| Amstrad CPC | 19,747 | 72 | 16,500 | 89 % | 302 | tight, block RAM too |
| NES | 20,525 | 33.5 | 17,100 | 92 % | 148 | tight |
| ZX Next | 23,211 | 55.5 | 19,100 | 103 % | 236 | no, unless cut |
| PET, C64 SuperCPU, SNES | 24,300-24,600 | 70-77 | 19,900-20,100 | 108-109 % | 294-322 | no |
| Neo Geo, MSX, MSX2, Amiga, Amiga 1200, C128, GBA | 25,700-27,800 | 36-75 | 21,000-22,600 | 113-122 % | | no |

Not counted in favour: what the old board does not need (1080p scaler, four transceivers, keyboard unit, Bling board). Not counted against: the app CPU runs at 66 instead of 100 MHz and
the slow speed grade; every core needs its own timing check. The C64 itself: the T70 scope (2 SIDs, no turbo, no REU) at about 95 %.

## §3 Starting a core

- **Partial bitstreams: no.** Intel offers partial reconfiguration on Cyclone V only for parts with the suffix "SC" (Device Overview 683694) and only with the paid Quartus Standard edition;
  the U64 has the normal part. They would not make a core smaller either: host and core lie in the chip together in both ways.
- **Large cores: yes, with the remote update block** (`altera_remote_update`), Altera's counterpart to IPROG with WBSTAR: the running design writes a flash address and the chip loads itself
  from there. Address 0 is the factory image = our host. A core goes back by starting the factory image. A failed load should go back to address 0, too; Altera documents errata where it does
  not (blank or half-written image, wrong address), so the host must read the copy back before every start, as it does today. Gideon's tree holds a register interface for the
  block for his Cyclone boards (`fpga/altera/update_io.vhd`).
- **Flow, as on the C64U:** copy the bitstream from USB to one flash slot when it differs, put the app and the hand-over into the DDR2, trigger, the core takes the hand-over.
- **Load time:** 2,632,640 bytes uncompressed; 53 ms with four data lines at 100 MHz, about 210 ms with one.
- **Open:** does the DDR2 keep its contents while the chip loads? On the C64U it does (T115, measured). Here it is unknown; if not, the core's app needs a place in the flash.
- **Flash, 8 MB:** host bitstream 2.63 MB, core slot 2.63 MB, host app about 1.2 MB: about 1.5 MB is left for settings, ROMs and the flash drive. One core slot, not more. Gideon's app at
  0x290000 has to go; the way back is his updater or the cable.

## §4 Building

- **Quartus Prime Lite** builds this chip, no paid licence; T27 and T70 ran with it. The public image `raetro/quartus:pocket` (18.1.1, about 6 GB) is made for exactly 5CEBA4F23C8, which the
  Analogue Pocket uses too. No licence server, no builder and no Hetzner needed in principle: a normal GitHub runner should do; run time and memory there are not measured.
- We do not publish an image of our own with Quartus in it (Intel's terms); the job pulls the public one, or installs Quartus from Intel's download.
- A third part beside `t50` and `t100` in `core.toml`, own keys and files (`<core>_U64.cor`), own registry index. It is not a third Vivado part: own project script, pin and clock constraints,
  sv2v for the SystemVerilog, own wrappers for clocks, RAM, I/O and flash (list in T27 section 5).
- App: the same RISC-V compiler, a new board variant (no SD, PLD instead of the port expanders, other video, sound and keyboard registers).

## §5 What has to be known first

1. The pins: no pin list and no schematic is public. The way we took on the C64U (boundary scan over JTAG) needs Alex's board and cable.
2. DDR2: part, width, pins; decides about the hard memory controller (it would give back most of the 1,700 ALM).
3. The HDMI stage and the differences of the revisions 1.1 to 1.4 and 2.5.
4. The remote update block and the DDR2 contents over a reload, on the board.

## §6 Recommendation (Claude, not decided)

Feasible for about nine of the 20 cores beside the C64, with a new host port as the price. Cheapest first step, without a board: one trial synthesis of host plus VIC-20 on a GitHub runner; it
replaces the estimate of section 2 by a number. First step on the board: pins and DDR2.

## §7 What Gideon's source tree says about the board (2026-12-28)

Read in our clone of `GideonZ/1541ultimate` (upstream fetched the same day). Asked by Alex (translated): "look what can be learned there about the board. I would assume that Gideon developed his U64
design into the U64E2 and that it is nearly the same."

| Topic | Finding | Where |
|---|---|---|
| Boards | 1.1, 1.2, 1.3 (Elite), 1.4 (standard or Elite), 2.0 to 2.2 (Elite), 2.5 (TI HDMI); five revision pins | `software/system/product.cc` |
| Firmware core | One source tree for both, `U64 == 1` and `U64 == 2`; the register map of the C64 part is the same | `software/system/u64.h` |
| CPU | Nios II is what ships; a RISC-V target of the firmware and of the boot loader for this board is in the tree (from 2022, still touched by build changes) | `target/u64/riscv/` |
| DDR2 | CL3, burst 4, DQSn off; read clock found by stepping a PLL phase, 72 steps per turn; same register set as the Ultimate-II+, whose controller is open and has 8 data lines (`ddr2_ctrl_fast.vhd`, `mem_io.vhd`, Cyclone IV). So the U64 very likely has 8 lines too; not proven | `software/portable/*/ddr2_calibrator_u64.c` |
| Flash | 8 MB; bitstream to 0x290000, app to 0x400000, flash drive to 0x7E8000, settings to 0x800000 | `software/io/flash/w25q_flash.cc` |
| Configuration | Active Serial, one data line, EPCS64: the mode the remote update block needs; a full image takes about 0.2 s at 100 MHz | `target/u64/nios2/updater/u64.cof` |
| Keyboard, joysticks, user port, SID sockets | Behind a Xilinx PLD with a byte bus; the source of an early version is there (2017) | `extender_u64.vhd`, `C64_PLD_*` in `u64.h` |
| WiFi | ESP32 on a UART; no JTAG lines to the FPGA in its pin list (the U64E2's controller has them) | `software/wifi/raw_u64/main/pinout.h` |
| Power off | A register of the FPGA (the U64E2 asks its ESP32) | `update_common.h` |
| Video | 576p/480p; the HDMI clock is made in the FPGA (the U64E2 has a clock chip and does 1080p) | `hdmi_scan.cc`, `fpll.cc` |
| Pins | None: no project file, constraints or top level for this FPGA, on any upstream branch looked at. `external/u64.sof` holds the finished design only | |

- **Same family, not the same board.** Firmware, register map and most blocks are shared; FPGA, memory interface, video, clocks, PLD and flash size differ. The app port gets smaller, the gateware port does not.
- **The DDR2 controller may cost much less than section 2 assumes**: Gideon's own one for the sister board is a small state machine without Intel's sequencer. At 500 instead of 1,700 ALM (a guess, not
  measured) every row of section 2 falls by about 6 points: NES 86 %, C264 and CPC 83 %, VIC-20 80 %, ZX Next 97 %.
- Our Apple container `u64-build-env` holds Quartus 18.1 without the Cyclone V device files (T27): it builds the firmware, not a bitstream for this chip.

## §8 Compared with the Analogue Pocket

| | Analogue Pocket | Ultimate 64 |
|---|---|---|
| FPGA for the core | Cyclone V, 49K LE, 3.4 Mbit | the same part |
| Second FPGA | Cyclone 10, 15K LE: system, menu | none |
| Memory | 64 MB SDRAM (16 bit), 2 x 16 MB cellular RAM (16 bit each), 256 KB SRAM (16 bit), all separate | one DDR2, 64 MB used, probably 8 bit, shared by app, video and core |
| Host in the core's FPGA | nearly nothing | CPU, USB, network, flash, menu, HDMI: about 10,600 of 18,480 ALM |

A Pocket core's source is a good start, its bitstream does not run here. Cores that read ROM or RAM at random need the Pocket's separate low-latency chips replaced by caches.
Sources: Analogue developer FAQ and openFPGA overview.

## §9 The common part cut to the minimum (2026-12-28, on paper)

**Disproved (2027-01-02):** the built C264 has a common part of 9,811 ALM, not 5,100. The tables of this section are too low by about 4,000 ALM or more. New numbers: [T417](T417-u64-third-target.md) §3.10.

Asked by Alex (translated): "Do that. Gideon's small DDR2, no HDMI, and so on. Redux to the max." This section replaces the numbers of section 2.

**Correction:** section 2 added 1,700 ALM for a DDR2 controller although our own one (782 LUT) is already in every core build. It also counted blocks the U64 has no use for.

Common part of a large core today, from the routed C128 build (`cores/c128/mono/reports/b_r6/utilization_hier.rpt`): **11,463 LUT**. Biggest blocks: CPU 2,561, Ethernet 1,367, WiFi 1,129, DDR2 782, USB 737,
JTAG debugger 686, HDMI encoder 623, picture and menu layer 537, transceivers 316, C64U keyboard 298.

| Step | What goes | LUT left | ALM (x 0.75) | of the chip |
|---|---|---:|---:|---:|
| today | | 11,463 | 8,600 | 47 % |
| A | C64U-only blocks (transceivers, clock chip, Bling board, keyboard unit, case LEDs, SD), debug blocks, flash gate; Gideon's DDR2 controller; HDMI 480p/576p without the 1080p part, HDMI sound kept simple; buffers and CPU cache from logic into block RAM | 6,800 | 5,100 | 27 % |
| B | A, and no WiFi, no C64 text layer | 5,900 | 4,400 | 24 % |
| C | B, and no Ethernet: USB stick only | 5,200 | 3,900 | 21 % |
| D | C, and no HDMI: analogue RGB only | 4,600 | 3,500 | 19 % |

The blocks that are rewritten (DDR2, HDMI, picture layer, keyboard over the PLD) are guesses, the others are measured sizes. Cross-check with a measurement: the same part of T70's Quartus run (15,758 ALM without
C64 core, drive, Timewarp engine, monitor and streams) is about 5,500 ALM with network, WiFi and the full HDMI block, without DDR2. Step A may therefore end nearer 30 % than 27 %.

| Core | A | B | C | D | M10K of 308 |
|---|---:|---:|---:|---:|---:|
| DDT No VIC | 40 | 37 | 34 | 32 | 114 |
| Apple IIe, ZX Spectrum | 50 | 46 | 43 | 41 | 252, 278 |
| VIC-20, Atari 800, Game Boy | 58-59 | 55 | 52 | 50 | 194-224 |
| C264, CPC | 61 | 58 | 55 | 52 | 296 |
| NES | 64 | 61 | 58 | 56 | 142 |
| ZX Next | 75 | 72 | 69 | 67 | 230 |
| PET | 80 | 76 | 73 | 71 | 316: too many |
| C64 SuperCPU | 80 | 77 | 74 | 72 | 288 |
| SNES | 81 | 77 | 74 | 72 | 308: full |
| Neo Geo | 85 | 82 | 79 | 77 | 308: full |
| MSX | 86 | 82 | 79 | 77 | 152 |
| Amiga, GBA | 89 | 85 | 82 | 80 | 286, 270 |
| C128 | 89 | 86 | 83 | 81 | 308: full |
| Amiga 1200, MSX2 | 93-94 | 89-90 | 86-87 | 84-85 | 284, 258 |

(percent of the logic, +/- 10 % of the value)

- **The practical limit is about 80 to 85 %**: T70 sat at 85 % of the ALMs and had 97 % of the LABs in use.
- Not checked: the timing. The chip is slower than the XC7A50T, and the big cores are at the edge there already. Memory: one DDR2, probably 8 bit, about 266 MB/s at the most.
- **HDMI is the wrong place to save**: step D gives 2 points and costs a second menu layout for 15 kHz RGB, since the menu needs at least 480 lines. Whether the analogue output can be driven at all needs the pins.
- Recommendation (Claude, not decided): step A. It keeps HDMI, Ethernet, WiFi and USB, and gives ten cores room for the timing. B or C only for a core that needs it.

## §10 The search for the pins (2026-12-28)

- Gideon's whole Git history was searched for project, pin and constraint files: none for the U64. There are project files with pins for the Ultimate-II+ (Cyclone IV) and, from 2016 (`target/fpga/u2c5`),
  a trial with a Cyclone V 5CEBA2U15: another chip package and another board.
- Our own notes of March 2026 (`doc/JTAG_Recovery.md` in our clone, from the rescue of two boards of revision 1.2) hold what a measurement needs: a JTAG header with 2 x 5 pins near the FPGA, detected with a
  USB-Blaster (idcode 0x2b050dd), configuration into SRAM works, the flash is a Spansion S25FL064K. So a design of our own can be tried from SRAM without touching the flash.
- The finished bitstream (`external/u64.sof`) should name the used pins with direction and I/O standard; the open project Mistral (Ravenslofty/mistral, BSD-3-Clause) reads Cyclone V bitstreams of this
  chip. Only the pin settings are read, not the logic. Done the same day (Alex: "Ja darfst du"); the list is in the
  private repository. What it says:
  - **The DDR2 is 8 bit wide** (as good as certain): one group of 8 data pins at 1.8 V, 24 outputs (14 address, 3 bank, 6 control, 1 mask) and 3 for clock and strobe, exactly the signal set of
    Gideon's open controller for the Ultimate-II+. About 266 MB/s at the most, if it runs at 133 MHz as assumed in section 9.
  - **HDMI** very likely sits on four pin pairs driven by the FPGA itself (SSTL, 1.8 V).
  - 209 pins carry a setting, at 1.8 V and at 3.3 V. The bitstream has no names: DDR2 and HDMI are recognised as groups, the order inside a group and all the other signals have to be measured on the board.
  - The hard memory controller of section 1 is not available in the F23 package (Mistral's device table), so the controller in logic is the only way.

## §11 First measurement on the board (2027-01-01)

Alex connected a U64 (firmware 3.16) with the USB Blaster and allowed writing its flash ("we can always recover the board over JTAG", translated). So far only reading: JTAG SAMPLE while the
normal firmware runs, about 250 samples a second; the board ran on undisturbed. The pin list: [u64-pins.md](../u64-pins.md) (public since 2027-01-02).

- **Measured:** the address bus A0-A15, the data bus D0-D7, IO1, IO2, cassette motor and write, IEC ATN and CLK (in and out), two user port lines, both LEDs, speaker enable.
- **Concluded:** R/W, SID select, bus buffer enable, Ethernet transmit enable, the HDMI pairs, the USB chip (ULPI, eight data lines at 1.8 V), the analogue video DAC (1.8 V, about 30 lines).
  The analogue output therefore seems drivable by our own design; not tried.
- **Confirmed:** the groups of section 10. The 25 pins of one I/O standard are exactly A0-A15, D0-D7 and, by elimination, R/W.
- **Open:** IEC DATA, the other cartridge lines, the byte bus to the PLD, sound, the ESP32 line, and the order inside DDR2, HDMI, USB and video DAC.
- **Core start from the DDR2 (Alex asked): no.** The chip loads itself only from the flash; while it loads, its logic is gone, so nothing could read the DDR2. An outside helper does not exist
  on this board (the ESP32 has no JTAG lines, section 7).
- **Two core slots fit by size (corrects section 3).** Cyclone V loads compressed bitstreams. Quartus 18.1.1 on Gideon's finished U64 bitstream: 2,632,660 bytes plain, 1,902,852 compressed;
  an almost empty design 764,564. With two slots of 1.9 MB, a host bitstream of at most the same size and an application of 1.5 MB that is 7.2 of 8.4 MB (10^6 bytes). Our own host and cores are not built for this chip yet.
- **The DDR2 keeps its contents while the FPGA loads from the flash.** 64 KB pseudo random pattern in the REU (DDR2 at 0x1100000), its inverse written and read first as a check, then JTAG
  PULSE_NCONFIG: the network was back after 6.7 s, the REU setting back at its stored value, and 0 of 65,536 bytes differed. One run. So the hand-over in the DDR2 can work as on the C64 Ultimate (T115).
- **Quartus:** the image `raetro/quartus:pocket` (18.1.1 Lite) is on the builder and builds for 5CEBA4F23C8; a tiny design takes about a minute.
- **A second bitstream starts from the flash, and the way back works.** Two small test images: the first (over JTAG) gives the remote update block the address 0x700000 and triggers it, the second
  (compressed, in the flash) triggers again and the chip loads the original from address 0. The chip's user code showed first, second, original in 3 of 3 runs, and in the 2 runs that waited for it the
  original firmware answered on the network again. The image that gives the address needs the Quartus setting `STRATIXIII_UPDATE_MODE REMOTE`. The test area is erased again. Not tested: a hand-over in the
  DDR2 together with this jump, and a real host or core.
- **The firmware write-protects the lower 4 MB of the flash.** An installer has to lift that for the host bitstream, as on the C64 Ultimate (T406).
- **Quartus in Docker needs `--ulimit nofile=1024:4096` and a memory limit.** With Docker's default of about 10^9 open files it asks for 48 GB; two builds blocked the builder for 15 minutes.
- **Cartridge port and serial bus:** with a cartridge in the port ROML, ROMH, GAME, EXROM, IRQ, NMI and the serial DATA line are measured too. Open there: BA, DMA, PHI2, dot clock, reset.
- **Compared with the C64 Ultimate** (Alex: "I cannot imagine that Gideon redesigned everything completely", translated): he did not. The signals and their groups match Gideon's published C64 Ultimate
  constraints, the pins differ because the FPGA is another one. Real differences: joysticks, keyboard and most of CIA 2 go through a PLD (its source is public in 1541ultimate), HDMI comes from ordinary
  pins instead of a transceiver, and the DDR2 has 8 data lines instead of 16.
- **DDR2 lines:** address and command lines are solved from the running firmware without a bitstream of our own: 14 of 14 test addresses fit exactly one bit per line. The data strobe, the mask and the clock pair are
  concluded; which of five constant lines is clock enable, termination or an unused address line is open. The pins: [u64-pins.md](../u64-pins.md).
- **Picture tests need nobody at the screen:** the capture device takes the board's HDMI picture (720x576, 50 Hz).
- **Own bitstreams run (2027-01-01):** a test picture (720x576, 50 Hz) over HDMI, seen with the capture device with correct colours; and a DDR2 controller of our own at 125 MHz. The board has **128 MB**, not 32:
  all of it written and read twice, 0 wrong of 33,554,432 words (control with another seed: all wrong). The constant lines are settled by it: clock enable, third bank line, highest address line. Board clock 50 MHz.
  Only the DVI part of HDMI is shown, no sound yet.
- **USB and network chips answer our own test designs (2027-01-01):** USB chip (Microchip USB331x) identified, 500 register values written and read without an error; Ethernet chip (KSZ8081) identified, its loopback
  works and 12 of 12 frames from the cable were read. No USB device was driven yet and no frame was sent out on the cable. So picture, memory, USB, network and the start from the flash are proven one by one, each
  with a small design of its own, not together.
- **Sound chip (2027-01-01):** an SGTL5000, all its lines found: it is identified, gives its clocks as master and sends input data back. No tone was played yet. A second control bus has two more chips (USB hub and clock
  chip, concluded from their addresses). One line switches the board off; the tools refuse it now.
- **Port expander (2027-01-01):** found and working: it shares the cartridge port's data and address lines and is addressed like the two CIAs, with a read and a write strobe of its own. Values written come back, the
  keyboard columns are seen on the pins; a pressed key was not tested yet.
- **Board revisions (2027-01-01):** Gideon's update file for this board carries one FPGA image for all revisions (V1.1 to V1.4, standard and Elite), so the pins must be the same on all of them (concluded, measured on V1.2
  only); the firmware tells the revisions apart at run time. One bitstream per core is enough here too.
- **Keys, joysticks, SID socket (2027-01-01, Alex at the board):** four keys and fire on both joystick ports arrive through the port expander (directions: no change recorded), RESTORE, the HDMI cable
  detection and the power button have lines of their own. An ARMSID in socket 1 plays under our own test bitstream: its registers read back and the sound chip's input hears the tone (about 16,000 against 2,000 peak to peak).
- **Next:** a tone on the A/V socket, the analogue video converter, DMA and reset of the cartridge port; then decide whether a first host for this board is built (Alex).

## §12 Menu, room and a first core (2027-01-01, on paper)

Asked by Alex (translated): "Does the UI run 1:1 on the U64 (in 576p)? How much room do we have for a core? Can we do a PoC with the Kawari core and maybe Amiga 500 or C264?"

- **Menu:** the compact layout for 576p (720 x 540) and 480p (640 x 480) exists in the host and in the core menus (manual 4.10, 11.1.11), so no new design is needed. What the board lacks goes away: the SD card, the modes
  above 576p, the Bling board. Not known: the lines on which the screen names its modes (EDID); without them PAL or NTSC is chosen by hand.
- **Room:** 80 to 85 % of 18,480 ALM can be used (T70), the common part of step A takes about 5,100: about 9,700 to 10,600 ALM are left, worth about 13,000 to 14,000 LUT. Of 308 block RAMs the host alone uses about 82.

| Candidate | LUT today | tiles | on the U64 (estimate, +/- 10 %) | |
|---|---:|---:|---|---|
| C264 | 17,945 (0.5.0) | 68.5 | 54 % of the logic (61 % in section 9 from an older build), about 282 of 308 block RAMs | fits, block RAM is tight |
| Amiga 500 | see section 9 | | 89 % | over the practical limit, has to be cut |
| Kawari | 28,752 | 73 | 98 %: (28,752 - 4,660) x 0.75; block RAM about 300 of 308 | does not fit as it is; the full Kawari VIC alone costs 3,300 LUT more than a plain one |

- **Recommendation (Claude, not decided):** C264 first. The estimate becomes a number with one Quartus run of common part plus core, without the board.

### Scope of a proof of concept (Alex, 2027-01-01, translated)
"Basically like 0.4.0 today. The host is in the flash. I can start 3.16, start C264." No second slot and no wear levelling (T400). So: power-on starts our host from address 0, one slot takes the chosen bitstream, either the
original firmware 3.16 or the C264.

- The original as a core works as every other one (Alex, translated: "his app has to be loaded together with the .cor"): the host puts the app into the DDR2 and the bitstream into the slot. His boot code (`u64_boot.c`) reads
  three words at flash address 0x290000: where to, how long, where to start. With length 0 it jumps straight to the app that is already in the DDR2, so 12 bytes in the flash are enough; read in the source, not tried.
  His settings (0x7E8000) and his flash drive (from 0x400000) stay where his firmware looks for them; the slot has to come out of the space of the app and the drive.
- To be tried first: his bitstream from another address than 0; his drive with a smaller size. His bitstream is not ours to publish: the host would take it from the user's own `update.u64`.

### Source and pipeline, features per target (Alex, 2027-01-01, translated)
"Everything together in MultiCore and the cores would be best, so the code together and simply a third target." "I expect that we can offer the same core for the U64 with a subset of the gateware, as it will happen with the 50T and the
100T for other cores in the medium term. We need a generic solution for that."

**Decided in outline (Alex, 2027-01-01), now a spec of its own: [T410](T410-one-core-fewer-blocks-per-board.md), release 0.5.0.** PoC and tests until then on a branch. The first proposal, for the record:

- `core.toml`, beside `parts`: `[target.u64]` with `without = ["<block>", ...]`; no entry = everything. The list enters the bitstream key of that target only. Lint checks the names against `gateware.toml`.
- One app for all targets, as today (`same_app()` in the core tools stops on a difference). The list goes into each `.cor` as data.
- At the start the app strikes the named capabilities where it already strikes what the hardware does not answer for (`board_effective_caps()`, `coreapp/src/board.cc`, seven fixed names today). Rows and libraries hide by capability
  already. `descrec_has_block()` needs the list too: it says yes when the record or the linked table has the block.
- A block says in `gateware.toml` which capability goes with it (block `c64cart`, capability `cartridge`): the two lists of names are separate today.
- New in the build: switches per target (`defs` is one value for all parts), and `rtl_check.py` with the list of the target.
- Settings of a missing block must be kept. Today a normal save writes only the keys the app knows (`Settings::build()`, `coreapp/src/settings.cc`), so the setting has to stay registered while its row is hidden.
- It changes SDK, core template and packer: a spec of its own and the architect first, not in 0.4.1.

### One tree, three columns: override, not only exclusion (Alex, 2027-01-01, translated)

"I meant something else ... U64 | Shared | Artix7. It has to be possible like that. So not only exclusion but override as well." And before that: "What matters is that both still build, so all variants."

So a board can leave a block out (`without`, [T410](T410-one-core-fewer-blocks-per-board.md)) or put its own version in the place of the shared one. The PoC is built that way: the shared sources stay as they are, a U64 file with the same
module name takes the place of the shared one in the U64's file list only.

### First results of the PoC (2027-01-01)

- **The original starts from a core slot with its application from the DDR2.** The start program reads the application's address from the flash; a start record of ours sends it to a stub in the DDR2, which copies the application to its place.
  Measured: version 3.16 with a marked application ("PoC1" in `/v1/info`), FPGA 125, BASIC "READY.", 5.1 s from the jump, one run. The flash was put back afterwards and compared, no difference.
- **The C264 with the whole common part goes through Quartus 18.1.1.** Estimate after synthesis: 15,946 of 18,480 ALMs (86 %), 21,902 registers, 32 of 66 DSP blocks. Placement and timing are not done yet; the block RAM count is open.
  Seven PLLs are used, the chip has four, so the clocks have to be put together.
- What Quartus needs written differently: unions, real-number functions for tables, Xilinx' names of memory styles (`distributed` became registers: 254 % before, 86 % after), a RAM with two writing ports.

### C264 runs on the board (2027-01-01)

The whole C264 core with the unchanged application of its package (0.6.0-dev+1efe2e97), loaded over JTAG into SRAM and DDR2, nothing in the flash. The shared sources are unchanged; the U64 files take the place of shared ones in a staged copy.

| Checked | Result |
|---|---|
| Size | 14,956 of 18,480 ALM (81 %), 285 of 308 M10K (93 %), 26 of 66 DSP, 4 of 4 PLL (build before the USB recorder and the hub clock went in) |
| Timing | that build met all clocks, worst setup slack +1.46 ns. Later builds have rules for the USB pins added and miss them by 2.8 ns; path not analysed yet |
| DDR2 controller alone | 3 passes over 128 MB with random byte masks, 25,165,824 line operations, 0 errors |
| Start | ROMs found on the USB stick, "Commodore 264 released" 2.8 s after the application starts; BASIC 3.5 "READY." captured from HDMI at 576p50 |
| USB | hub and stick at high speed |
| Network | DHCP, time, REST, FTP |
| Not checked | keyboard, joysticks, menu, sound, disk drive, 480p |
| Not connected | WiFi, SD, IEC, cassette, cartridge port, flash |
| 50T and 100T | not built with this; no shared source changed |

What is different for the application (input for [T410](T410-one-core-fewer-blocks-per-board.md)):

- Processor clock 60 MHz instead of 100: the application has 100 MHz compiled in, so everything it derives from it runs at 0.6 of the speed (its "2.8 s" is about 4.7 s). It must read the clock from the bitstream.
- Only 576p50 and 480p60 exist. The application asks for 1080p as its default, is refused and keeps 576p; it still names 1080p in its log.
- Another sound chip; the set-up of the C64U's chip goes unanswered. No clock chip: its set-up goes unanswered too.
- The keyboard comes through the board's PLD, presented as the C64U's serial keyboard. One button instead of three.
- No HDMI hot plug and no EDID yet.

### The proof of concept works (2027-01-01, evening)

The host is in the flash and starts the C264 and the original 3.16 from its boot menu, as 0.4.0 does on the C64U. One board (V1.2).

| Checked | Result |
|---|---|
| Host from the flash | boot menu, USB, network, REST, PIN; image 1.49 MB |
| C264 from the menu | copied into the core slot, started; six restarts from the flash in a row, the core stays each time; BASIC about 17 s after the restart |
| C264: disk, sound | program loaded and run from a .d64, sound in the HDMI capture |
| C264: picture | 576p50 and 480p60, full width |
| Back to the host | `machine.to_host`: menu there again |
| Original 3.16 from the menu | C64 BASIC, `/v1/info` answers 3.16, FPGA 125; its application comes out of its `.cor` |
| Keyboard | A, RETURN, SPACE in a test circuit with the same scanner; Alex in the host's menu: "keys work, R too" (translated) |
| Joystick | fire in port 2 arrives in the C264 (Alex) |
| Size and timing of the C264 | 15,048 ALM (81 %), 285 of 308 M10K (93 %); all clocks met, the USB rules included |
| Not checked | analogue sound, joystick directions, serial port with a real drive, every key, WiFi |
| Not connected | cassette, cartridge port, SID sockets, WiFi. The board has no SD card slot (Alex) |
| 50T and 100T | both build with the shared changes, see below |

What the board needed and the C64U does not:

- **Load clock 50 MHz.** Quartus takes 100 MHz by default; with that the C264 broke off while loading in some starts and the chip fell back to the host. The application of the core then ran on the host's bitstream and said "This core cannot be started".
- **The board's reset line has to be driven high by the bitstream.** Open, the keyboard chip can stay in reset: it still reads the joystick, but takes no column, so no key arrives.
- **A start of another bitstream** goes through the chip's remote update block. A small unit takes the words of the 7-series start, so the applications are unchanged there.

**The board type comes from the bitstream** (input for [T410](T410-one-core-fewer-blocks-per-board.md) D5): one byte in the ITU, offset 0x2A, 0 = C64 Ultimate and Elite II, 1 = Ultimate 64. A bitstream without the register reads 0.
Everything else is one table in the SDK (`board_info.h`): processor clock, picture modes, width of 480p, name, which parts are missing. Where it is read and where the table lives is open until the architect has read it.

Code: SDK branch `feat/board-from-bitstream`, C264 branch `poc/u64-cyclone`; host branch and board files are not public. Nothing of it is merged.

### Known faults of the proof of concept (2027-01-01)

| Fault | Known so far |
|---|---|
| The demo "Plus/4 XL" (two .d64 sides) does not start in the C264 on the Ultimate 64 | It works on the C64 Ultimate (Alex), so the fault is in what differs on this board. Not analysed. Only a small test program of our own was loaded from a disk image before |

Every core has to be tested again on this board (Alex asked, 2027-01-01: "Do we have to test every core again from scratch? I think so", translated). Proposal (Claude, not decided): the machine's source is the same, so per core a fixed list of programs that work on the
C64 Ultimate; what fails only here is a fault of this board's parts. First suspects: memories written differently for Quartus (the drive's among them), clocks put together on four PLLs, the slower DDR2, the 60 MHz processor, the rewritten parts of the SID.

### Where the Ultimate 64 is built (Alex, 2027-01-01, translated)

"Then we build locally on the builder for now." So no GitHub pipeline for Quartus yet. The pin list is public since 2027-01-02 ([u64-pins.md](../u64-pins.md)).

The C264 of branch `poc/u64-cyclone` (b3783ba) was also built for the C64 Ultimate: both meet their timing (worst setup slack 50T 0.034 ns, 100T 0.199 ns), the emulator test passed (run 53180337300 in `trx64-mc/c264`, SDK 0.11.0 without the changes of `feat/board-from-bitstream`). Not run on a board.

What has to change to make this a target of MultiCore: [T417](T417-u64-third-target.md) (draft).
