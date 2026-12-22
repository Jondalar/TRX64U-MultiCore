# T340 — The picture of a frame-buffer core does not stall every two seconds, and the A1200 runs 50 frames per second under a busy AGA screen

**Status:** DONE (2026-12-22): board passed on the A1200 and the NES; C264 and ZX carry the fix and were not tried (Alex: "we close it, and new faults are new issues", translated).
**Repo:** trx64-mc/sdk-foundation (the core app's token file, #4); TRX64U-MultiCore (the A1200's `amiga_mem`, #475; the SDK sync).
**Number:** T340.
**Origin:** issue #426 (a tester on the Lemon64 thread, 0.3.4): scrolling stutters now and then on the Amiga, C264, NES and ZX cores even with
the right region; C64, C128 and CPC are not affected. Both causes were found and fixed by an outside contributor (Retro-Modern, two pull requests
of 2026-12-21).
**Depends on:** nothing.
**Milestone:** M3.

---

## §1 The problem

- **P1 A two-second stall of every core that shows its picture from frame buffers in memory.** `token_poll()` (`uicore/uic_svc.cc`) reads
  `<core folder>/ui.token` every two seconds on the UI task, which also flips the frame buffers (`Video::poll`). One read on a USB stick takes
  about 130 ms: the picture stands still for six or seven frames every 2.00 s (contributor's HDMI capture, A1200 on 0.3.6). C64, C128 and CPC
  draw their picture differently and do not show it.
- **P2 The A1200 runs slow under a 256 colour screen with blits.** `amiga_mem` holds the whole machine (`amiga_ce`) while a chip request waits for
  the DDR2; `amiga_ce` catches up at most 10 percent. Measured on the board: held 11.4 % of the clocks, 487 frames per 10 s instead of 499 (a real
  PAL A1200), every 37th frame shown twice, about 12 sound underruns per 10 s.

## §2 Scenarios — what proves it is solved

- **S1** (P1) a frame-buffer core's picture captured from HDMI shows no run of four or more identical frames over 40 s with a token file on a USB
  stick. Proof: the contributor's capture (A1200, sdk-foundation #4) and `tests/coreapp` `test_tokenfile` (44 checks) PASS.
- **S2** (P2) the A1200 under the 256 colour blit load shows 499-500 frames per 10 s and no sound underrun. Proof: the contributor's board
  readings (#475), then the board test of the integration package built with our Vivado (2024.1).
- **S3** both changes are in a package: SDK 0.7.2 synced into MultiCore, #475 merged into integration, the A1200 bitstream built by the pipeline.

## §3 Decision

- **D1 (coordinator, 2026-12-21).** sdk-foundation #4 is taken in now (app code only; no bitstream changes; reaches the cores with SDK 0.7.2).
- **D2 (Alex, 2026-12-21, translated): "Yes 1"**: #475 is merged into MultiCore's integration now, not held until the A1200 moves to its own
  repository (T336); the move copies it (T336 D7). Cost accepted: one A1200 Vivado build now, one at the move.
- **D3 (coordinator).** The two benches of #475 (`amiga1200_memstall`, `amiga1200_memfuzz`) stay: two lines of the existing on-demand sim list,
  no new infrastructure.
- Checked in review: the new path of the critical word (`crit`, `ui_clk` registers, straight into the answer registers instead of `crit_q`)
  crosses between clock groups that `pins.xdc` declares asynchronous, as the old one did; the data is stable before `fill_tgl` moves.
- At the move of the A1200 (T336) the foundation's block `reference-machines/amiga-a1200` takes the new `amiga_mem.v`.

## §4 Out

- C264, NES and ZX were not measured by the contributor; they share P1's cause and are checked in the board test of the package.
- The A500 core has its own `amiga_mem`; P2 is not measured there and stays as it is.

## §5 Decisions taken while building

- 2026-12-21, #475: its pull-request run built the A1200 but the builder did not publish it ("ci/ or tools/ differs from integration": the PR
  changes `ci/sims.*`), so its job "Bitstream: amiga1200" was red; merged with that red (Alex, "do 1"). The integration run 50802258406 built
  and published it with Vivado 2024.1: WNS 0.250 ns; lint, the A1200 lane and its emulator tests green. Open: S2's board test of that package.
- 2026-12-21, sdk-foundation #4: its run hung in the unit tests (46 min, then 12 min). Cause: `test_tokenfile` ended, then hung at exit, because
  glibc's `pthread_cond_destroy` of its static condition variable waits for the token task, which waits for good (macOS returns at once, so it
  passed on the Mac). Reproduced in the CI image on the builder with 2 CPUs (the old test to the timeout, the new one PASS, 44 checks); fixed in
  the PR (`9ba6668`): the test's mutexes and condition variable are never destroyed. A first fix on a wrong reading (`f3276fa`, old token tasks
  parked) was dropped: the test starts one task only.
- 2026-12-21, S3: foundation #4 merged (`02719e6`), SDK 0.7.2 (`9db8222`, tag run 50810020742 green), core-example #30 moves its pin; this
  repository synced to `9db82222` with `sdk.pin` sdk-0.7.2 (the token file task, `test_tokenfile`). The foundation's SDK job now ends after
  30 min instead of 120, and its known-red overlay step (#459) no longer puts an error annotation on a green run.
