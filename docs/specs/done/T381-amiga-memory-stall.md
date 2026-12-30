# T381 — The Amiga cores run at full speed in a busy game: the machine waits less for the DDR2

**Status:** DONE (2026-12-30): Amiga 0.10.0, board PASS. The state before the release is in §5.
**Repo:** trx64-mc/amiga (both cores' `amiga_mem`).
**Number:** T381.
**Origin:** Alex, 2026-12-28, board, Pinball Fantasies on the A1200 core: it still stutters and the music wavers at times.
**Depends on:** T370 (Frame follow; same release), T340 (the first repair of this kind).
**Milestone:** Amiga 0.10.0.

## §1 The problem

- **P1** In play the A1200 makes 48.16 to 49.96 frames per second instead of 50.08, with 63 sound underruns in 150 s (T370, board 2026-12-28). `amiga_ce` holds the whole machine while a request waits for the DDR2 and pays back
  at most 10 % of the clocks; the stalls are above that.
- **P2** The chip bus and the CPU's fast RAM port share one cache and one request machine, and one line fill is under way at a time (`amiga_mem.v`: `st`, `fill_inflight`). Which of the two costs the time is not measured.
- **P3** The A500 core has an `amiga_mem` of its own. Not measured.

## §2 Scenarios

| # | Part | Scenario | Proof |
|---|---|---|---|
| S1 | P2 | Under a load like the game's (scrolling, blits, CPU in fast RAM) the stalled clocks are known by cause: chip miss, chip waiting behind the CPU, writes, full queue | simulation |
| S2 | P1 | Under the same load the stalls stay clearly under 10 % of the clocks | simulation |
| S3 | P1 | Every read returns the right data, with both ports, fills, prefetches and writes mixed | `memfuzz`, `memstall`, `wide`, `run_mem.sh` |
| S4 | P3 | The A500 core under its own load: measured, repaired if it is above the limit | simulation |
| S5 | P1 | Pinball Fantasies on the board: 50.08 frames per second, no sound underrun in play | board, Alex; the core's log |
| S6 | P1 | The bitstreams of both cores for both FPGAs meet timing | Vivado reports |

## §3 Decision

- **D1 (Alex, 2026-12-28)** (translated): "Put it in ... I do not want to be releasing all the time." The repair goes into Amiga 0.10.0, and the release waits for it.
- **D2 (coordinator):** measure first (S1). Then the CPU's path is separated from the chip bus; more than one read under way comes after it, or before it when S1 shows that the chipset waits for its own misses. One change at a time, so that its effect is known.
- **D3 (coordinator):** a bitstream is built only when S2 holds in the simulation.

## §4 Out

Nothing yet.

## §5 Built

2026-12-28, branch `memory-stall` of trx64-mc/amiga (bbf95aa the bench, df18e3f the change), pipeline run 52349985267. The RTL diff was read by the coordinator; an independent review is open.

**Change** (`cores/amiga1200/rtl/amiga_mem.v`, A1200 only): the CPU's access starts one or two clocks before the chip bus asks, so the chip request found the cache lookup taken, mostly by an access that hits. It now gets the lookup in the clock it arrives. A CPU read that hits is answered in that clock; a miss or a write steps back once, has done nothing yet, and is taken again. This is D2's first step; a second read under way was not needed, waiting behind a prefetch or fill is under 1 %.

| # | Result |
|---|---|
| S1 | `cores/amiga/sim/stall/run.sh`, line `held`, a program that works like a scrolling game (a model, not Pinball Fantasies), set to the board's range: 10.7 to 13.0 % held before. Load A: 12.92 %, of it 6.14 behind a CPU access that hits or writes, 6.19 the chipset's own misses |
| S2 | the same loads after: 6.6 to 7.4 %, 50.08 fps. Three loads above the board's range went from 15.2 - 19.1 to 9.9 - 12.6 %, so not clearly under 10 % |
| S3 | `memfuzz` 8 runs of 1 M bus cycles, 0 mismatches; `memstall`, `wide`, `fbload`, `run_cpu020` and the A500's data benches PASS. Not covered: the same address from both ports |
| S4 | A500: 5.15 % (slow RAM) and 6.08 % (fast RAM), no repair |
| S5 | board, Alex, 2026-12-28, 19:40, Pinball Fantasies (translated): "it runs much better, not perfect yet; the wavering of the music is gone. I would release the core like this". The core's log, 270 s to 410 s (taken as the game by the time of the note): 49.1 to 49.8 frames per second (before 48.16 to 49.96), sound underruns 0 (before 2 to 65), the sound FIFO never below 415 of 480 (before 13). So no sound gap; the full 50.08 are not reached. Spaceballs on the same core (Alex, translated): "was good before, but now there are no edges in the picture at all any more" |
| S6 | A1200 50T WNS 0.069 ns, all 8150 slices used; 100T 0.202 ns. A500 unchanged, bitstreams reused: 0.418 and 0.397 ns |

**Known:** the A1200 on the 50T has no free slice, the next gateware addition may not fit. What remains are the chipset's own misses at the start of a row; a prefetch for them is not built, S5 decides whether it is needed.

**Room on the 50T (Alex, 2026-12-28, translated: "WiFi could go out, JTAG can go out if it is still in there"):** a trial build of the A1200 without the JTAG debug master (`features = "none"`, amiga branch `slim-1200`, run 52359747447), against
run 52349985267 with the same RTL:

| XC7A50T | with JTAG | without |
|---|---|---|
| Slice LUTs, placed | 27581 (84.6 %) | 26371 (80.9 %) |
| Registers | 28397 | 24899 |
| Block RAM tiles, of 75 | 69 | 66 |
| Slices, of 8150 | 8150 | 8076 |
| WNS | 0.069 ns | 0.248 ns |

A used slice is often not full, so the LUT line says more than the slice line. What goes: reading and stopping the core over the USB Blaster. The text overlay (`overlay.v`, 459 LUT and 3.5 block RAMs at synthesis) is the next candidate: only the host's application
uses it, its functions are not linked into the core application; the video path runs through it and needs a plain replacement; not built. It is in every core's copy of `hdmi_out.v`. WiFi stays in for now (my recommendation, not decided by Alex): the
same line to the ESP32 carries the case buttons, power off and power cycle. Not checked: the slim build on the board.

- **Alex, 2026-12-28** (translated), on taking the JTAG debug master out in 0.10.0: "Yes, sure. Out with the JTAG. I will gladly have a quick look at it, too." In the 0.10.0 branch (`memory-stall`); the slim core is on the board for that look.

**Board, 2026-12-28:** the A1200 without the JTAG block (step `a2_slim`): PASS (Alex, 2026-12-28, Board Test page).
