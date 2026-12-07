# T288 — The Picture page shows the rate the gateware really runs, and the picture question says when the screen's EDID does not report it

**Status:** PROPOSED (2026-12-07, Alex).
**Repo:** TRX64U-MultiCore — the generic core app's Picture page and picture question (`coreapp/src/picture.cc`, `coreapp/src/picmodes.cc`,
`coreapp/src/ui.cc`, `coreapp/src/uiapp.cc`), shipped to the SDK apps (trx64u, trx64uk) with the next SDK release. No gateware.
**Number:** T288 (registry: the table in `TODO.md`).
**Origin:** discussion #248 (zdooder, 2026-12-06, rc3): black screen at core start on a 60-Hz-only TV; the TV says "1080p HD". Alex, 2026-12-07
(translated): "That is a problem ... our own Samsung's EDID shows 1920x1080x60 too - ALTHOUGH the monitor can do 1080x50!" Then: "What makes sense
for now (0.3.0): we show 50 Hz, not 59 or 60 Hz. A hint 'your EDID does not report 50 Hz, do you see the picture?' in the question whether one
sees something is enough then ... For 0.4.0 an onboarding wizard is planned, there the user should set the behaviour."
**Depends on:** T222 (VIC-locked rows), T259 D12 (Default from EDID), T164 Q7 (the picture question), T170 F3 (no question at reset).
**Milestone:** M2 (0.3.0).

---

## §1 The problem

- **Who.** A person with a PAL machine (System Mode PAL) on a screen whose EDID names no 50 Hz mode; the same with a 60 Hz machine on a
  50-Hz-only screen.
- **What happens.**
  - On the VIC path (`mode_req.v`, T222) the gateware runs the System Mode's 50/60 Hz family on every request: in PAL every resolution is
    a 50 Hz row (1080p = 50.1 Hz), whatever the EDID says (Kawari session, 2026-12-07, read in `designs/c64_kawari/mode_req.v`).
  - The Picture page does not say so. Only the running resolution gets the real rate (`picture_modes`, the `grow` overwrite); the other rows
    show the 60 Hz row `video_modes_resolve(g_mask)` falls back to ("576p 59.8", "720p 59.8"). `native` comes from that 60 Hz row while the
    rate is the 50 Hz row's: "1920 x 1080 native 50.1 Hz" mixes two rows (zdooder's trx64uk page).
  - The EDID does not tell whether a screen takes 50 Hz: zdooder's Dynex names only 60 Hz and shows black at 50 Hz; Alex's Samsung names only
    1080p60 and shows 1080p50 well. So nothing can be decided from the EDID alone.
- **Parts.**
  - **P1** The page lists each row with the rate the gateware runs for it, and `native` from that same row.
  - **P2** The picture question (T164 Q7) adds a hint when the running rate's family is one the EDID does not report.
  - **P3** Every core app and the SDK apps get both (shared code, next SDK release).

## §2 Scenarios

| # | Solves | Scenario | Test (bench / board step) | Where it runs |
|---|---|---|---|---|
| S1 | P1 | VIC path, System Mode PAL, EDID with 60 Hz rows only (zdooder's EDID, #248 report): every resolution row shows ~50 Hz, the defaults too; no row shows 59.8 | unit test of `picture_modes` with that EDID; emulator picture (ux-review) | `tests/coreapp`, ue2emu |
| S2 | P1 | Same, `native`: the 1080p row is marked native only when the row the gateware runs is the native one | unit test | `tests/coreapp` |
| S3 | P1 | A core off the VIC path (it takes the 60 Hz row on a 60-only screen): the page is as before | unit test | `tests/coreapp` |
| S4 | P2 | A change to a 50 Hz mode, EDID without a 50 Hz row: the question says the EDID does not report 50 Hz and asks whether the picture is there; with a 50 Hz row in the EDID the old text | unit test of the question text; emulator picture | `tests/coreapp`, ue2emu |
| S5 | P2 | The same for 60 Hz on an EDID with 50 Hz rows only | unit test | `tests/coreapp` |
| S6 | P2 | Core start from the host (59.8 Hz) into a PAL core on a 60-only EDID: the question comes with the hint | emulator (`--handover`, the EDID of #248); board step on Alex's Samsung (60 Hz only in its EDID) | ue2emu, board |
| S7 | P3 | trx64uk built with the SDK release shows S1 and S4 | board step after the FW/Kawari build | board |
| S8 | P2 | Core start in a mode of the other family than the host's, EDID without that family: the question comes once per screen with the hint; after a key keeps it, the next start on the same screen does not ask; an EDID that names the family: no question at start | unit test of the start path; board step (Alex, C128, Samsung) | `tests/coreapp`, board |
| S9 | P2 | A change the person makes (menu, REST, web) asks as before (Q7), with the hint when it applies | unit test | `tests/coreapp` |

## §3 Decision

- **D1 (Alex, 2026-12-07).** For 0.3.0 the page shows the rate that runs (50 Hz), not 59 or 60 Hz.
- **D2 (Alex, 2026-12-07).** The hint goes into the existing question whether the picture is seen: "Your screen's EDID does not report 50 Hz -
  do you see the picture?" (wording to be checked by the UX review). No automatic switch to PAL-60, no warning elsewhere.
- **D3 (Alex, 2026-12-07).** 0.4.0: the onboarding wizard lets the user set the behaviour.

- **D4 (coordinator, 2026-12-07, from Alex's "a hint ... is enough then").** On the VIC path the question's timeout ("the previous mode comes back")
  cannot leave 50 Hz: the gateware runs the System Mode's family on every request, so a screen that shows black stays black. For 0.3.0 the
  timeout stays as it is; a screen that shows nothing at 50 Hz needs System Mode PAL-60 or NTSC, said in the release notes' known issues and in
  #248. The 0.4.0 wizard (D3) covers the rest.

- **D5 (coordinator, 2026-12-07, from Alex's board report the same morning).** "Keep this picture?" still came on the C128 with the T170 F3 fix in
  (app `0.3.0-dev+5f1d4417`). Cause: Alex's Samsung Smart M90SF names only 60 Hz rows in its EDID (bug report of the core app, 07:34), so the host
  menu runs at the 59.8 Hz fallback row; the PAL core then moves to 50 Hz at every start (`picture_apply`, `changed`) and Q7 asks. F3 only fixed the
  start where the family already matched. Decision, from Alex's "comes at every reset and restart ... wrong too" (2026-12-06) and D2: at a core
  start the question comes only when the EDID names no row of the family that now runs and this screen (EDID checksum) has not confirmed that
  family before; a kept picture stores the confirmation in the core's settings. A change the person makes keeps asking (Q7). Scenarios S8, S9.

## §4 Out

- An automatic PAL-60 switch or a decision from the EDID alone (D2: the EDID is not reliable, Alex's Samsung).
- The onboarding wizard (D3, 0.4.0).

## §5 Built

Nothing.
