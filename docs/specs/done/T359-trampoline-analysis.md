# T359: is a small fixed part that loads host and cores from DDR2 possible? (analysis)

**Status:** DONE (2026-12-24): analysis finished, not built. Alex: "Yes, do that [the faster erase]. Then we do not do the trampoline", translated.
**Repo:** TRX64U-MultiCore, all core repositories (read only).
**Origin:** Alex's idea of 2026-12-24: the flash holds one bitstream, a very small fixed part ("trampoline") with the host above it as a partial; a core is copied from the card to DDR2 and the
trampoline puts it in the host's place, and the host back again.

## §1 The problem

A core switch writes the bitstream into the flash because a full reconfiguration loads itself only from there (T358 §4). That costs the time of the write and one erase per sector.
The partition of 0.3.x had the whole host as its fixed part; it no longer routed and tied every core to every change of the host (ADR-0065). The fixed part would be much smaller here,
but on the 7 series all pins and clock generators belong to it.

## §2 Questions, each with the number that answers it

| # | Question | Answered by |
|---|---|---|
| Q1 | Do the clock generators suffice? | per core and host: MMCM, PLL, BUFG, their inputs, outputs and settings, what the DRP can switch and what not |
| Q2 | Can one fixed set of pins, IO standards, IO logic and the transceiver serve every core? | the pins, IO cells and GTP settings of every core compared |
| Q3 | What must the fixed part hold, and what does it cost? | LUT, FF, block RAM, area; estimate per block from the reports |
| Q4 | Which cores fit into the rest with room to route? | LUT, block RAM, DSP and WNS of every core against the largest legal partition |
| Q5 | Does the tightest core still close timing? | one Vivado trial; first planned, then decided with Alex |
| Q6 | What does a switch take, against today? | read from the card, load, start; today's times from the same core |
| Q7 | What does it mean for licences, for outside core authors and for the Commodore core? | what must be handed out (checkpoint), what stays on the flash way |

## §3 Decision

- **D1 (Alex, 2026-12-24).** The trampoline is not built. The copy into the flash gets faster instead: erase in blocks of 64 KiB (T358 D17).

## §4 Not in it

No change of host, cores or SDK. SDK 0.8.0 and the releases do not wait for this.

## §5 Findings (2026-12-24, on paper; details in `docs/specs/done/T359/`)

**Feasible with limits.** No rule of the device forbids it; whether the fullest cores still route is open and only a Vivado run answers it.

- **Q1 clocks: yes.** Host and 20 cores use the same four MMCM and two PLL with the same settings. A fifth MMCM, set again at each switch, serves gameboy, gba, msx, msx2 and neogeo. The limit is the number of
  clocks per region: 11 of 12 used (estimated). One is spare, a core with a third clock of its own does not fit. TRX64U was not looked at (no reports).
- **Q2 pins: yes.** The differences are one input of the C128 and four flip-flops at the SD pins of A1200 and ZX Next.
- **Q3 fixed part:** about 1,700 to 2,000 LUT, no block RAM.
- **Q4 room:** 13 of 21 designs fill at most 80 % of the rest. Open are msx2 (89.8 %), amiga1200 (89.2 %), c128 (86.6 %) and gba (85.7 %); snes has 0.016 ns of slack today.
- **Q5 trial:** msx2 with fences only, no change of the gateware, 10 to 14 minutes of Vivado (estimated).
- **Q6 time:** another core in about 2.6 s, without the start of its application. Today, measured on the board: the copy into the flash takes 17 to 22 s for the bitstream and 13 to 20 s more for the program when
  that goes to the flash too. The same core again gains nothing.
- **Q7:** no licence is needed. Authors need our routed checkpoint. A new pin, a third clock or a fix of the DDR2 controller means a new fixed part and every core again; new pins came three times in ten weeks.
  The Commodore core stays on the way through the flash, so that code stays.

**Found on the way:** the copy is slow because the driver erases 4 KiB at a time (about 40 ms per sector, measured: 16.3 s for some 410 sectors). The chip also erases 64 KiB blocks in one command. The bitstream
might then take 7 s in place of 17 (estimated, to be measured), with the same wear and no new structure. That takes away much of what this idea would gain.
