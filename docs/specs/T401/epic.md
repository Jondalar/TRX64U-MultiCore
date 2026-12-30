# Research Epic — DDR2 Configuration Bounce / Trampoline

**Status:** Proposed research spike — feasibility unknown  
**Target:** C64 Ultimate, Artix-7 XC7A50T; XC7A100T as a later comparison  
**Scope:** Isolated experimental gateware; no production architecture changes

## Motivation

MultiCore currently uses complete FPGA images and IPROG from SPI flash. This preserves independent placement and routing for every LargeCore. Existing flash caching avoids rewriting the most recently used image; an A/B cache is a separate production optimization. This research investigates whether a permanent, minimal trampoline image can instead load a complete target configuration from DDR2 without writing SPI flash during a switch.

## Hypothesis and boundaries

The host stages a target image in DDR2, then boots a preinstalled trampoline via IPROG. The trampoline contains only the hardware needed to retrieve the image and feed the configuration engine. DDR2 contents are reported to survive existing warm switches; verify retention and controller reinitialization experimentally. No RISC-V CPU is required in the trampoline. Existing target cores contain RISC-V CPUs but their placement is independent.

The central unknown is whether the final configuration writes and startup can complete after the logic supplying those writes is overwritten. This is not assumed to be a supported full-reconfiguration flow. IPROG/WBSTAR does not provide a DDR2 boot address. Configuration SRAM is not executable CPU memory and address zero is not a program entry point. Do not confuse an external boot medium with internal configuration SRAM.

## Candidate flow

```text
HostMenu / source core
  -> stage target configuration + descriptor in DDR2
  -> quiesce memory traffic and preserve DDR2
  -> WBSTAR / IPROG to preinstalled flash trampoline
  -> initialize or recover DDR2 access without destroying staged data
  -> validate descriptor and target image
  -> DDR2 reader -> FIFO -> word ordering -> ICAPE2
  -> experimental configuration bounce / final handover
  -> target startup and observable heartbeat
```

No flash erase/program is permitted during this sequence. Initial installation of the trampoline is a separate provisioning operation.

## SPEC 01 — Establish the hardware facts

Review AMD/Xilinx UG470 (7 Series Configuration), UG909 (Dynamic Function eXchange), applicable ICAPE2 primitive documentation, board schematics and actual MultiCore DDR2/IPROG implementation. Record exact document revisions and sections. Determine configuration packet semantics, frame addressing and ordering, global commands, CRC, startup, reset behavior, ICAP clocking and buffering, and whether a supported self-reconfiguration mechanism exists. Check whether any independent board-level configuration source can read staged RAM; do not assume one exists. Verify DDR2 refresh, PHY training, memory initialization and reserved address ranges across warm boot.

**Acceptance:** Written evidence matrix distinguishing documented guarantees, observed behavior and hypotheses. Explicitly identify unsupported operations and device-specific limitations before hardware experiments.

## SPEC 02 — Minimal trampoline

Create a separate experimental project using existing DDR2 infrastructure where appropriate. Implement a bounded DDR2 reader, FIFO with backpressure, ICAPE2 adapter, configuration FSM, image validation and observable status. No CPU, menu, networking or machine emulation. Use a reserved DDR2 descriptor containing magic, format version, target part, image offset/length and integrity information. Reject malformed or wrong-device images before configuration. Preserve existing recovery paths.

**Acceptance:** Synthesis and implementation reports for LUT/FF/BRAM, timing and placement; deterministic DDR2 readback after IPROG; verified word ordering and ICAP transaction behavior. Initial tests must not write arbitrary configuration frames.

## SPEC 03 — Configuration frame experiments

Start with tiny synthetic designs (heartbeat A/B), not production cores. Establish a known-good supported partial-reconfiguration control experiment. Inspect implemented placement/routing and configuration frame ownership; identify DDR2 PHY, clocks, ICAP feeder and shared frame dependencies. Compare configuration packets from full and partial images. Investigate whether a staged frame sequence can preserve the feeder until the last required write, including the final frame, CRC and startup commands. Do not assume arbitrary frame reordering or stripping global commands is valid. Test only transformations justified by documented semantics or explicitly marked experimental with recovery available.

**Acceptance:** Reproducible evidence of where a transfer completes or fails; target heartbeat and configuration status checked independently. A partial update that leaves the feeder resident is not proof of complete replacement.

## SPEC 04 — Bounce / handover alternatives

Evaluate in order:

1. A minimal feeder that survives until all required configuration packets have been accepted by an independently operating configuration engine, if documented or experimentally demonstrated.
2. A staged handover between two temporary feeders with disjoint frame dependencies, if feasible. Establish how the second feeder gains clocks, DDR2 access and ICAP ownership; prove how its own final frames and startup are completed. A second feeder alone does not solve the last-feeder problem.
3. An optional identical resident mini-shell as a comparison/control only. This requires compatible physical implementation and partial images and is NOT the desired production architecture.
4. Independent external configuration source as a comparison only; no ESP32 firmware changes in this epic.

**Acceptance:** For each candidate, record required permanent resources, restrictions on target placement, packet/startup limitations and recovery behavior. Reject any claim of arbitrary full-image support if a shared physical region remains required.

## SPEC 05 — Board verification and recovery

Use a dedicated test board or explicitly approved test session. Keep a known-good boot image and existing recovery/JTAG path available; do not overwrite original firmware, recovery regions or production flash layout. Start with simulation and non-destructive readback. Add timeout, bounds checks and externally observable progress; recognize that an internal watchdog may disappear with its own fabric. Verify recovery after malformed descriptor, truncated image, DDR2 read failure, interrupted transfer and configuration error. Test repeated A->B->A switches and cold/warm recovery. Record flash write/erase instrumentation or independent evidence of no writes, target image identity, startup success, DDR2 integrity and elapsed time.

**Acceptance:** Reproducible logs and test scripts, with explicit failure cases and a verified recovery procedure. No production rollout or changes to shared SDK/HostMenu/core contracts without separate approval.

## Success criteria / decision gate

**Full success:** A complete independently placed target image starts from DDR2 after the trampoline boot, without flash writes, permanent shared fabric, external configuration assistance or target-specific placement restrictions. Demonstrate with at least two independently implemented target designs, then representative cores only after approval.

**Partial success:** A constrained configuration bounce works but requires a shared region or special target build. Document it as such; do not silently redefine the goal.

**Negative result:** Identify the specific hardware or configuration protocol constraint that prevents completion. This is a valid research outcome. Stop rather than redesign MultiCore around the experiment.

## Deliverables

- Research report with source references, assumptions and go/no-go decision.
- Isolated trampoline RTL, simulation and build scripts, synthetic test images and board test procedure.
- Resource/timing reports and configuration-frame analysis.
- Evidence for the final-feeder/startup question, including failures.

## Instructions for the coding agent

First inspect the actual repositories, board documentation and existing warm-boot implementation. Produce a short technical feasibility assessment and experimental plan for review before implementing or programming hardware. Keep all work isolated. Do not modify production cores, SDK, ESP32 firmware, registry, host architecture or flash layout. The A/B flash-cache improvement is independent of this spike. No invented configuration guarantees; cite primary documentation and distinguish measured results from estimates.
