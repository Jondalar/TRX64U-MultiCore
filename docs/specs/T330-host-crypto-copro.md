# T330 — The host's TLS work runs on a crypto co-processor next to the RISC-V where the measurement shows it pays

**Status:** PROPOSED (2026-12-19).
**Repo:** TRX64U-MultiCore — host gateware (`host/`), host application (the TLS client of T239.4.2), tools for the profile.
**Number:** T330 (registry: the table in `TODO.md`).
**Origin:** Alex, 2026-12-19 (translated): "Idea: we have an FPGA after all ... why not put a CoPro into the host (it becomes a large
core and the partials go away) that does it in hardware, next to the RISC-V?" and, once the three partial cores were in their own
repositories (T329): "Then we can already start the large-core host, with the CoPro in it."
**Depends on:** T284 P1 (the host as one full bitstream without the partition: the area of `pb_l2` becomes free), T239.4.2 (the
host's TLS client), the measurement of S1/S2 for the choice of the block.
**Milestone:** M3.

---

## §1 The problem

The host downloads cores from the registry over HTTPS (T239.4.2): TLS on the RISC-V in software. Measured in ue2emu on 2026-12-19
(an install of Amiga 0.4.0, 3.3 MB, comment in #437):

| Step | Time |
|---|---|
| github.com, full handshake (the session was refused again) | 11.3 s |
| redirect, release-assets resumed | 2.5 s |
| transfer of the 3.3 MB | 84.0 s (about 39 KB/s) |
| from the last byte to "installed" | 24.6 s |
| total | 123.4 s |

Where the CPU time goes inside these steps is not measured: the handshake is most likely ECDHE and the certificate's ECDSA (big-number
arithmetic), but the 84 s can be AES-GCM, lwIP's TCP window or the emulator's network model, and the 24.6 s can be SHA-256 or the
writes to the SD card. Nothing of this was measured on the board.

Parts:
- **P1 Profile.** Where the RISC-V spends its time during a handshake and a download, per function group (big numbers / ECP,
  AES-GCM, SHA-256, TCP/IP, file system and SD writes, the rest), in ue2emu and on the board.
- **P2 Choice.** Which block (or none) pays, from P1's numbers.
- **P3 Gateware.** The chosen block in the host bitstream (after T284 P1): area, timing, the bus to the RISC-V.
- **P4 Driver.** The TLS library uses the block; known-answer results equal the software path.
- **P5 Effect.** Handshake and download time on the board before and after.

## §2 Scenarios — what proves it is solved

| # | Solves | Scenario | Test (bench / board step) | Where it runs |
|---|---|---|---|---|
| S1 | P1 | A profile of the host application over one github.com handshake and one core download gives the share of each function group. | program-counter samples in ue2emu, mapped to functions by the host app's map file; the table goes into §5 with its report line | ue2emu |
| S2 | P1 | The same profile on the board. | program-counter samples over JTAG (`tools/trxdbg.sh`) during an install; table in §5 | board session |
| S3 | P2 | The block (or none) is chosen from S1 and S2 and recorded as a decision with the numbers. | §3 entry with Alex's decision | spec |
| S4 | P3 | The host bitstream with the block routes; WNS not negative; its LUT/DSP/BRAM cost recorded. | Vivado report lines of the host job | CI bitstream |
| S5 | P4 | The driver's results equal the software path for the standard test vectors of the chosen algorithm. | host-app test unit with the vectors, against a model of the block | apptests |
| S6 | P5 | A core install on the board is measured before and after; the step the block serves is faster by the measured amount. | board, timed install, host log | board session |

## §3 Decision

- **D1 (Alex, 2026-12-19).** The CoPro goes into the host, next to the RISC-V; the host becomes a large core (T284), so the block costs
  area only in the host's bitstream, not in every core.
- **D2 (Alex, 2026-12-19, "Yes").** Measure first, then build: S1 and S2 come before any gateware; the block follows from the numbers
  (S3), not the other way round.

- **D3 (Alex, 2026-12-19, "Do 1").** S1 samples the program counter through ue2emu's monitor (`fw` reads the RISC-V registers) about
  20 times a second during a handshake and a core download, and maps the samples to function groups by the host app's symbols; no
  change to the emulator. The sampler is committed as a tool, not kept as scratch.

Open:
- **Q1** Which block, after S1/S2 (candidates: ECC for the handshake, AES-GCM for the transfer, SHA-256 for the check after it).

## §4 Out

Nothing yet.

## §5 Decisions taken while building

(empty)
