# T359: is a small fixed part that loads host and cores from DDR2 possible? (analysis)

**Status:** IN PROGRESS (2026-12-24, Alex: "then an analysis of whether such a circuit can work makes sense after all", translated). Analysis only, nothing is built.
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

After the analysis, with Alex.

## §4 Not in it

No change of host, cores or SDK. SDK 0.8.0 and the releases do not wait for this.

## §5 Findings

Nothing yet.
