# T380 — C264: Frame follow

**Status:** IN PROGRESS (2026-12-28, #426, for C264 0.6.0). Alex, 2026-12-28, translated: "Frame follow in as well, yes, in 0.6.0 for the C264".
**Repo:** trx64-mc/c264.
**Depends on:** T370 (the Amiga's Frame follow that holds the monitor).

## §1 The problem
- **P1** The C264 runs at 49.86 Hz (PAL), the HDMI output at 50.12 Hz: about every four seconds a frame is shown twice and scrolling stutters. There is no setting for it.

## §2 Scenarios
| # | Solves | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | F5 Video, `Frame follow` On, PAL, 720p and 1080p at 50 Hz: every frame of the core is shown exactly once | simulation, board |
| S2 | P1 | The same with NTSC at 60 Hz | simulation |
| S3 | P1 | The line, the sync and the pixel clock stay within what T370 proved for monitors | simulation |
| S4 | P1 | Off (the default) is the picture of today | simulation, the same timing |
| S5 | P1 | Timing met on both FPGA parts | pipeline |

## §3 Decision
- **D1** the Amiga's solution (T370) is taken over, not a new one.
