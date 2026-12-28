# T381 — The Amiga cores run at full speed in a busy game: the machine waits less for the DDR2

**Status:** IN PROGRESS (2026-12-28)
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
