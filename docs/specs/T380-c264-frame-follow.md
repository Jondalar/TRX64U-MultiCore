# T380 — C264: Frame follow

**Status:** IN PROGRESS (2026-12-28, #426, for C264 0.6.0): built, pipeline green, on the board for the test. Alex, 2026-12-28, translated: "Frame follow in as well, yes, in 0.6.0 for the C264".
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

### Built (2026-12-28)

Branch `frame-follow` of trx64-mc/c264 (63143e4, 1efe2e9, 45b6a2e). The timing generator, the mode request and the tool come from trx64-mc/amiga c16bc59 (T370, with the glide). The row comes from the SDK base when the mode request reports version 4: no code for this core in the app.

| # | Proof |
|---|---|
| S1, S2 | `cores/c264/sim/run_follow.sh`, one run, PASS: On and settled, 0 pictures twice and 0 left out, PAL 49.8605 Hz and NTSC 59.9228 Hz. Board and real monitor: PASS (Alex, 2026-12-28) |
| S3 | the same run: no line changes by more than 1 px from one frame to the next, front porch at least 13 px; one long frame only at the first rate and at a change between PAL and NTSC |
| S4 | the same run: Off is the timing of before in 9 rows, 0 clocks differ |
| S5 | pipeline run 52351767909, bitstreams of run 52335037758: 50T WNS 0.241 ns, 7525 slices (92.3 %); 100T WNS 0.363 ns, 8701 slices |

The pipeline's emulator is older than 0.8.0 and does not show the row; the picture (row there, Off) is from ue2emu 0.8.2. Not checked: the row switched to On in the emulator, 480p pictures, a review of the diff.
