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

## §3 Decision (proposal)

- D1 Rows 12 to 14 of the C264 take the porches of rows 0 to 2 and the clock of the Plus/4's PAL frame (28.375 MHz / (312 x 1824) = 49.86048 Hz). The tool's search gives N 297 / M 76 for 720p and 1080p and N 135 / M 38 for 576p, error 0.0 ppm:
  the line is the standard one without an extra pixel.
- D2 The table is made by `tools/hdmi_modes.py` (an edition for the C264 beside the Amiga's), not by hand.
- D3 Only the table and the program words that follow from it (`tools/follow_rom.py build`) change in the gateware.
- D4 `Frame follow` uses the `Sync pause` at the switch (foundation, `picture.cc`/`follow_apply`). It comes with the next SDK release; no SDK release is made for it.

## §4 Out

- NTSC at 60 Hz: the line is 2196.5 in place of 2200 pixels (720p 1647.4 of 1650). Rows 6 to 8 are the host's rows and serve `Off` too, so NTSC needs rows of its own. To be told to Alex.
