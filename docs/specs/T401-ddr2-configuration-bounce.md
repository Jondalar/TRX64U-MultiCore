# T401: load a core's bitstream from DDR2, without a flash write (research)

**Status:** PROPOSED, a spec only (2026-12-31): the facts are collected ([T401/step1-facts.md](T401/step1-facts.md)), nothing is built (Alex: "It is only meant to be a spec. Build nothing now", translated). Asked for 2026-12-30 (Alex: "And then this too for the spec on sparing the flash ... we try that out", translated).
**Epic:** [T401/epic.md](T401/epic.md), Alex's text unchanged; its SPEC 01 to 05 and its decision gate hold here.
**Beside:** [T400](T400-two-core-slots.md) (#573), the two slots in the flash. T400 does not wait for this and is not changed by it.
**Architecture:** open: the plan of step 1 needs a reviewer who did not write it, before anything is built.
**Earlier decision:** T359 (Alex, 2026-12-24): no trampoline with a fixed part. Its figures for clocks, pins, room and times hold here too.

## §1 The problem

- **P1** Every core is a full bitstream that starts by IPROG from the flash (ADR-0058, ADR-0065). A core that is in no slot costs an erase and a write of up to 536 sectors (XC7A50T) before it starts.
- **P2** IPROG can only name a flash address. DDR2 holds the bitstream already (the host stages it there), but the configuration logic cannot read it.
- **P3** A small bitstream (the trampoline) could read DDR2 and feed ICAPE2. It lies in the same configuration memory that it overwrites: who sends the last frames, the CRC and the start when its own frames are gone? That is the question of this research.

## §2 Scenarios

| # | For | Scenario | Proof |
|---|---|---|---|
| S1 | P2, P3 | A table of facts: what UG470 and UG909 guarantee, what this board was seen to do, what is only assumed; each row with its source. | document, architect |
| S2 | P2 | The trampoline finds the bytes the host left in DDR2 unchanged after the IPROG, and refuses a descriptor or an image that is not right. | simulation, then the board |
| S3 | P3 | Two small test images (heartbeat A and B): how far a load through ICAPE2 gets, and what stops it. | board, status read by JTAG |
| S4 | P3 | **Excluded on paper (step 1) for an arbitrary image.** A complete image, placed on its own, starts from DDR2 with no flash write and nothing of the trampoline left. | board; the epic's "full success" |
| S5 | P3 | After every failed attempt the board comes back with the host: power off and on by Alex. | board |

## §3 Decision

- **D1 Order:** first the facts and a plan on paper (S1), then the architect, then Alex's word, and only then RTL. The epic asks for this order.
- **D2 Separate:** an experiment in a folder of its own. No change to host, SDK, cores, ESP32 firmware, registry or flash layout.
- **D3 No flash at all in the experiments (proposed):** the trampoline and the test images are loaded by JTAG into the FPGA's own memory. A trampoline in the flash is only needed when S3 has shown that it can work.
- **D4 A no is a result.** When the last-frames question has a proven no, the work stops with the report. A load that needs a fixed region in every core is "partial success" and gets no build without a new decision: the project gave up its fixed partition on purpose (ADR-0065).

## §4 Out (from the epic)

ESP32 firmware, a return to a fixed partition, any use in a release.

## §5 Built, measured

**Step 1, facts on paper (2026-12-31).** The report with its sources is [T401/step1-facts.md](T401/step1-facts.md).

- **The central question (P3): no, for an arbitrary image.** Both ICAPE2 sites take their inputs through the same 12 configuration frames. The first of them that changes cuts the feed. The rest of that column, a pad frame and about 125 words (CRC,
  GRESTORE, START, DESYNC) are still missing then, and the start needs all of them. UG470 names no buffer that holds them. A second feeder uses the same frames.
- **Open:** a target that finishes the load itself, or a small area that is the same in every core. Both put a rule on every core; Commodore's firmware cannot follow it. Both need a load over a running design, which AMD does not support for clocks and I/O.
- **Works by documentation:** JTAG as the master (the ESP32). Out of scope (§4).
- **Gain:** 10 to 13 s at the start of a third core. Against a hit of T400 it is slower, because the bitstream is read from the SD card each time. Wear is no reason: with T400 ten misses a day reach 100,000 erases after about 55 years (calculated).
- **Recommended:** SPEC 02 to 04 of the epic are not built as written. Two small tests over JTAG, without a flash write, could settle what is open (J1: the ICAP column, J2: a complete image over a running one). T400 is the practical answer.

## §6 Questions for Alex

One at a time:

- **Q1** Run the two small tests (J1, J2) some day, although the full goal is excluded? yes / no
- **Q2** Would a partial success be worth anything, with a rule in every core and the stock firmware still through the flash? If no, J2 is not needed.
- **Q3** May the SIDKick stay in its socket during the tests? yes / no
