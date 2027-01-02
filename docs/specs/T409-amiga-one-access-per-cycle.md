# T409 — Amiga (68000): one memory access per CPU cycle (#537, #584, maybe #525)

Status: BUILDING | 2027-01-01 | asked for by Alex | code in trx64-mc/amiga

## 1. Problem

In the Amiga 500 core every CPU cycle on the 68000 path asks the memory twice. `cpu_wrapper.v:341-344` sets `ram_dtack <= ramsel` at `ph2`, the fx68k holds /AS for one more 7 MHz clock, and `ramreq = ramsel & ram_dtack` rises again.

1. **Shared folders (#537), shown in simulation.** The bell of the window at $DD4000 toggles at each write (`amiga_share.v:62`), so one write rings and takes it back 7 clocks later. 11 of 12 requests of the driver were lost; it then waits for ever in the startup file. Any Workbench.
2. **Fast RAM (#584), shown in simulation.** When the cache line is thrown out between the two requests, the second one goes to the DDR2 and its ready arrives in the next fast RAM cycle, which carries no mark of its own (`nanomig.v`, `ram_ready`).
   That cycle ends too early and the CPU takes an old word. A program in fast RAM with random reads and 4 bitplanes: 51 wrong reads of 749,835. Lost writes, the first guess, were not seen.
3. **1 MB in total (#525).** A crash while the HDF is initialised. Another fault, cause open: chip and slow RAM do not take this path, and this repair does not change it.

The A1200 core (TG68K) takes another path. It was missed because the board passes of the shared folder were on the A1200, T388 ran in an emulator that replaces the window, and `tb_share.v` never selects twice.

## 2. Scenarios

| # | Scenario | Proof |
|---|---|---|
| S1 | The driver rings 12 times, the application answers 12 | simulation with fx68k, cpu_wrapper, nanomig, amiga_mem, amiga_share |
| S2 | Each CPU cycle gives one access: read, word write, byte writes, TAS | the same simulation |
| S3 | Fast RAM 2 MB and 4 MB with bitplane and blitter DMA: no wrong word | the same simulation |
| S4 | Workbench 1.3 and 2.04 boot with a shared folder, a file is read and written | board |
| S5 | Workbench 1.3 and 2.04 with 2 MB and 4 MB fast RAM: shell, programs, no guru | board |
| S6 | The A1200 core behaves as before | its path is not changed; board start |

## 3. Decision

- D1 (Alex, 2027-01-01: "Lieber gleich die Gateware fixen, durch die Entkopplung und Hetzner geht das ja recht bequem alles jetzt") The fault is repaired in the gateware, not worked around in the application. New bitstreams of the Amiga core for 50T and 100T, built on Hetzner.
- D2 The simulation is committed to the core's repository.
- D3 Only `cores/amiga/rtl/src/minimig-aga/cpu_wrapper.v` changes: a request needs a data strobe (`~uds_in | ~lds_in`) and is not repeated until both strobes have been high. A write so starts with valid byte enables, TAS gives one read and one write. The A1200 builds a wrapper of its own.

## 5. Result

Branch `t409-one-access` in trx64-mc/amiga (62cb6b8).

| Simulation | Before | After |
|---|---|---|
| S1: 12 bells | 24 toggles, 1 seen, 11 timed out | 12 toggles, 12 answered |
| S2: requests per CPU cycle | 2 or more | 1 in about 394,000 cycles, TAS too |
| S3: program in fast RAM, random reads, 4 bitplanes, 2 MB | 51 wrong of 749,835 | 0 of 885,425 |
| S3: blitter and bitplanes, 2 MB and 4 MB | 0 wrong (does not show the fault) | 0 wrong of 339,571 |

The bench is in the core repository (450c2dc): `cores/amiga/sim/run_cpuport.sh`, no ROM image needed. Run there with both files: the v0.11.0 file fails S1 (0 of 12 answered), S2 (1,795 of 2,816 cycles with two or more requests) and
S3 (45 wrong of 741,597 reads, with 2 MB and with 4 MB); the repaired one passes all (0 wrong of 876,633). The blitter pattern passes with both. The counts differ a little from the table, which is from the first, scratch bench.

The reporter was told in #537 and #584 (01-01, Alex: "ja bitte") and asked in #525 for a run with 512 KB + 512 KB and a fresh 10 MB image without the shared folder driver.

Bitstreams (run 53153667166 in trx64-mc/amiga, green): timing met on both parts, WNS +0.053 ns on the XC7A50T and +0.223 ns on the XC7A100T; only the Amiga 500 was built anew.

Open: the board (S4, S5). Until a release with it, the way around #584 is Fast RAM = None; for #537 there is none on this core.

## Release (Alex, 2027-01-02)

"The Amiga is decoupled" (translated): the Amiga core has a release of its own (0.12.0) and the host's 0.4.1 does not wait for the testers of #525, #537 and #584.
