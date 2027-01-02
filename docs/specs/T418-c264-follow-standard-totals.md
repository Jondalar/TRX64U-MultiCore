# T418 — C264: Frame follow with the standard HDMI totals

**Status:** PROPOSED (2027-01-02). **Asked by:** Alex (2027-01-02, translated: "Yes, make a repaired C264 version."), for release 0.4.1, C264 0.9.0.
**Repo:** trx64-mc/c264 (branch `sdk-0.13`), and `tools/hdmi_modes.py` here.
**Depends on:** T380 (Frame follow of the C264), T390 D2 (the Amiga's rows with the standard totals).
**Origin:** GitHub #592 (0x444454): C264 0.8.0 50T, PAL; `Frame follow` on makes a Dell monitor and a capture board lose the picture, and it stays away in the host's menu.

## §1 The problem

- P1 With `Frame follow` on, the C264 runs rows 12 to 14 of `cores/c264/mono/host/hdmi_modes_amiga.vh`. They are the Amiga's rows of T188: 867 x 625, 1978 x 749 and 2638 x 1125 with a clock for the Amiga's 49.92 Hz. The Plus/4 makes
  49.8605 Hz (PAL), so the follower stretches the line to 868.04, 1980.37 and 2641.16 pixels. 720p has 749 lines in place of 750. A device that knows its modes by the totals can refuse that. The Amiga left these rows on 2026-12-30 (T390 D2,
  b0e4eda of trx64-mc/amiga); the C264 did not follow. That this is what the two devices refuse is likely, not proven.
- P2 The switch `Frame follow` changes the HDMI clock without the `Sync pause` of T395, which every other change of the picture has.
- P3 The host's menu stays black afterwards. Read in the source: the host has no Frame follow and programs the HDMI clock itself when it starts, so nothing of the core's timing is left. What is left is a device that lost the signal
  (as in #564). Host 0.4.1 has T390 D1 and `Sync pause`; nothing more is done here.

## §2 Scenarios

| # | Solves | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | PAL, `Frame follow` on, 576p, 720p, 1080p at 50 Hz: the totals are 864 x 625, 1980 x 750, 2640 x 1125, every picture is shown exactly once | `cores/c264/sim/run_follow.sh` |
| S2 | P1 | The follower still holds the monitor: glides, missing and late events, 311 lines, the menu, the worst phase | the same run |
| S3 | P1 | `Frame follow` off is the picture of 0.8.0, clock by clock | the same run (`tb_c264_same`) |
| S4 | P1 | NTSC on the 50 Hz rows still follows or falls back as today | the same run |
| S5 | P1 | Timing met on the XC7A50T and the XC7A100T | pipeline |
| S6 | P1 | The monitor and the capture board of #592 keep the picture | 0x444454 |
| S7 | P1 | A monitor that works today with `Frame follow` keeps its picture | Alex, board |
| S8 | P2 | The switch keeps HDMI off for the time set in `Sync pause` | unit, emulator |

## §3 Decision

Architect 2027-01-02: PASS with notes, taken in here.

- D1 Rows 12 to 14 of the C264 take the porches of rows 0 to 2 and the clock of the Plus/4's PAL frame (28.375 MHz / (312 x 1824) = 49.86048 Hz): N 297 / M 76 for 720p and 1080p, N 135 / M 38 for 576p, error 0. So the settled line is the
  standard one (1080p: 2640, sometimes 2641 or 2639 in a few lines). While the phase settles, 10 to 20 s after the switch or the menu, lines are up to 2 pixels shorter or 1 longer (1080p). The Amiga's "not slower" margin is not used here: an
  exact setting exists, and the next one above costs about 61 longer lines, more than the blanking has.
- D2 The table is made by `tools/hdmi_modes.py c264-gen`, checked by `c264-check`; the machine's frame is a parameter of the Amiga's edition, whose output stays byte for byte.
- D3 Only the table and the words that follow from it (`tools/follow_rom.py build`) change in the gateware. No logic, but a new place and route for both parts.
- D4 `Frame follow` uses the `Sync pause` at the switch: in `video_gw_set_follow_io` (`app/video/videomode.cc`), only when the value really changes, never at a start with the same value. Shared code, so the Amigas would get it too, which T395 §5
  had left out. Open for Alex. It can only come with the next SDK release; C264 0.9.0 goes out without it (Alex, 2027-01-02, translated: "please make the 0.9.0 core including the frame follow fix").

## §4 Out

- NTSC at 60 Hz: the line is 2196.5 in place of 2200 pixels (720p 1647.4 of 1650). 227/58 would give 1080p and 720p within 2.2 ppm, 480p has no good setting; it needs rows of its own and logic in `mode_req.v`, not only numbers. #592 is PAL.
- 310 lines at 576p do not follow any more (the line would be shorter than the follower allows); 311 and 312 do. Rare.

## §5 As built

- 2027-01-02, trx64-mc/c264 4646cdee, run 53282723157: green with the emulator, timing met on both parts. S1 to S4 pass in the simulation (six runs of `tb_c264_follow`, `tb_c264_same` for `Off` in 9 rows, `tb_c264_modereq`). The bench
  failed on 576p before, with the old table too: its check of the vertical sync compared the very first pixel with a start value of the wrong level; repaired. Open: S6 (0x444454), S7 (Alex, board), S8 (next SDK).
- 2027-01-02, board (C264 0.9.0, PAL, Elgato capture through OBS, pictures of its window about 7 per second): a test program changes the colour of the whole picture once per frame. `On`: 1080p 154 pictures, 720p 8 upper points of 89 pictures, none
  torn; 25 s at 1080p without a dark picture; every new lock of the capture at 1080p (4) and 720p (3) sits right. Not seen: whether motion is smooth, a monitor without the capture in between (S7 stays with Alex).
  576p with `On`: the capture often takes the signal for 480p and shows the picture shifted (4 of 7 new locks that showed a moving picture; `Off` 0 of 7). By its code that is our capture driver: it calls a signal 576p only when one measured value is within 10 counts
  of that of 50.00 Hz, anything else 480p (`classifyHdmiSignal`, elgato-gchd). When it takes the signal for 576p, the picture is right. So no fault of the core found.
- trx64-mc/c264 `sdk-0.13`: `hdmi_modes_amiga.vh`, `hdmi_timing.v` (six words), the bench's clocks, README, `FROM`, `PROVENANCE.md`. Here: `tools/hdmi_modes.py`.
