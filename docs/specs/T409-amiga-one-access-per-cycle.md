# T409 — Amiga (68000): one memory access per CPU cycle (#537, #584, maybe #525)

Status: PROPOSED | 2027-01-01 | asked for by Alex | code in trx64-mc/amiga

## 1. Problem

In the Amiga 500 core every CPU cycle on the 68000 path asks the memory twice. `cpu_wrapper.v:341-344` sets `ram_dtack <= ramsel` at `ph2`, the fx68k holds /AS for one more 7 MHz clock, and `ramreq = ramsel & ram_dtack` rises again.

1. **Shared folders (#537), shown in simulation.** The bell of the window at $DD4000 toggles at each write (`amiga_share.v:62`), so one write rings and takes it back 7 clocks later. 11 of 12 requests of the driver were lost; it then waits for ever in the startup file. Any Workbench.
2. **Fast RAM (#584), a guess so far.** The byte enables are taken when the request starts, for a 68000 write before UDS/LDS are low. The first access would then write nothing and only the second one stores the data; when the chipset keeps the memory busy, the second can be lost.
   With the display off 0 of 1024 words were wrong. Being simulated with bitplane DMA.
3. **1 MB in total (#525).** A crash while the HDF is initialised; cause open.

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
- The form of the repair follows the second investigation. Known traps: a write waits for UDS/LDS; TAS keeps /AS low between its read and its write.

## 5. Result

Not built yet.
