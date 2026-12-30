# T401: load a core's bitstream from DDR2, without a flash write (research)

**Status:** PROPOSED (2026-12-30, Alex: "And then this too for the spec on sparing the flash ... we try that out", translated). Research, feasibility unknown.
**Epic:** [T401/epic.md](T401/epic.md), Alex's text unchanged; its SPEC 01 to 05 and its decision gate hold here.
**Beside:** [T400](T400-two-core-slots.md) (#573), the two slots in the flash. T400 does not wait for this and is not changed by it.
**Architecture:** open; the assessment of step 1 goes to the architect before anything is built.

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
| S4 | P3 | A complete image, placed on its own, starts from DDR2 with no flash write and nothing of the trampoline left. | board; the epic's "full success" |
| S5 | P3 | After every failed attempt the board comes back with the host: power off and on by Alex. | board |

## §3 Decision

- **D1 Order:** first the facts and a plan on paper (S1), then the architect, then Alex's word, and only then RTL. The epic asks for this order.
- **D2 Separate:** an experiment in a folder of its own. No change to host, SDK, cores, ESP32 firmware, registry or flash layout.
- **D3 No flash at all in the experiments (proposed):** the trampoline and the test images are loaded by JTAG into the FPGA's own memory. A trampoline in the flash is only needed when S3 has shown that it can work.
- **D4 A no is a result.** When the last-frames question has a proven no, the work stops with the report. A load that needs a fixed region in every core is "partial success" and gets no build without a new decision: the project gave up its fixed partition on purpose (ADR-0065).

## §4 Out (from the epic)

ESP32 firmware, a return to a fixed partition, any use in a release.

## §5 Built, measured

(empty)

## §6 Questions for Alex

(after step 1)
