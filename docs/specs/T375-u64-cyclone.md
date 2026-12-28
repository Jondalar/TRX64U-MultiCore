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
