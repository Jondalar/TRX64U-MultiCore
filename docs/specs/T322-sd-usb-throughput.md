# T322 — We know how fast SD and USB can be on this board, where today's time goes, and which change gets the most

**Status:** PROPOSED (2026-12-17, Alex). A research task: the analysis comes first, no code.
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

Parts:
- P1 What the board can do: the SD socket's wiring (data lines, card detect, voltage), the USB PHY and its interface, the clocks available.
- P2 What is built today: the controller(s) in the gateware and how the software drives them, read from the code.
- P3 Where the time goes: a breakdown of one large read (per layer), measured where it can be measured without a board session (ue2emu,
  benches), else estimated from the code with the estimate marked as such.
- P4 What could change: options ranked by gain and cost (driver change, multi-block reads, wider bus, higher clock, DMA, another controller),
  each with what it needs (gateware, software, board risk) and how to prove the gain.
- P5 Earlier input: Chris Gleisner's remarks on USB performance in the project's GitHub discussions or issues.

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

## §4 Out

- Any code change before Alex picks from S4.
- Opening Gideon's UltiSID, Copper, lp_filter or sampler VHDL (clean room). The SD and USB code is not among them.

## §5 Decisions taken while building

(filled in while building)
