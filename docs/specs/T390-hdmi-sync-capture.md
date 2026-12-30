# T390 — HDMI: VSync starts with HSync, and the Amiga's followed rows have the standard line length

**Status:** PROPOSED (2026-12-30)
**Repo:** this one, branch `hdmi-sync` from `v0.4.0` (host); trx64-mc/amiga, branch `hdmi-sync` from `main` (both Amiga cores).
**Origin:** GitHub #564 (discussion #557: Elgato HD60+, picture black, sound fine) and the comment of 2026-12-30 in #524 (NZXT Signal HD60: black as soon as `Frame follow` is on, fine with it off).
**Asked by:** Alex, 2026-12-30, translated: "I would suggest you build it directly into a host app now, which I test and then Retroluzzer, and also into the Amiga so that rsn8887 can test it too" - "On a branch".

## §1 The problem

- P1 In `host/hdmi_timing.v` the vertical sync follows the line counter alone (`vs <= vc >= vs0 && vc < vs1`), and the line counter steps at the start of the horizontal front porch. The horizontal sync starts
  `hfp` pixels later. So VSync leads HSync by the whole front porch: 528 pixels at 1080p50, 440 at 720p50, 110 at 720p60, 88 at 1080p60, 12 at 576p. CTA-861 lets both begin at the same pixel in every progressive
  format. A device that finds the field by the place of VSync in the line can take the picture for something else. A television does not mind. That this is what blackens the Elgato is a suspicion, not a finding.
- P2 The Amiga's followed rows are 2638 x 1125 (1080p), 1978 x 749 (720p) and 867 x 625 (576p) instead of 2640 x 1125, 1980 x 750 and 864 x 625 (T188 D4, chosen for a clock within 1 ppm). A device that knows its modes by the totals
  can refuse them. MiSTer keeps the standard totals and changes the pixel clock (T370 §1).

## §2 Scenarios

| # | Solves | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | In every mode VSync changes at the same pixel as the leading edge of HSync, is as many whole lines long as the table says, and HSync, the active area and the totals are as before | bench `host/sim/hdmi_timing` (its expected VSync changes with the design) |
| S2 | P1 | The picture and the menu are as before in 1080p50, 1080p60, 720p and 576p | Alex, board |
| S3 | P1 | The Elgato HD60+ shows the host menu | RetroluzzerStudios |
| S4 | P2 | A followed 50 Hz row has the standard totals; a steady PAL screen locks, no frame shown twice or dropped, no line differs by more than one pixel | `cores/amiga/sim/hdmi_timing/run_follow.sh` |
| S5 | P1, P2 | The NZXT card shows the Amiga with `Frame follow` on | rsn8887 |
| S6 | - | A monitor that works today with `Frame follow` keeps its picture | Alex, board |

## §3 Decision

- **D1** VSync starts and ends at the pixel where HSync starts: from line `vs0`, pixel `hs0`, to line `vs1`, pixel `hs0`. One place, `hdmi_timing.v`; the counters, the data enable and the table stay. The app's frame event and the frame
  measurement take the edge of VSync and move by the front porch once, which changes no period.
- **D2** The Amiga's rows 12 to 14 take the porches of rows 0 to 2 (standard totals) and the nearest clock the synthesizer has: 1080p and 720p N 403 / M 103 (13 ppm off), 576p N 313 / M 88 (18 ppm off). The follower takes up the
  rest: about 40 of the 1125 lines are one pixel longer or shorter. The words of `tools/follow_rom.py` are made again from the table.
- **D3** Test builds first, on the two branches. When S3 or S5 say that it helps, or at the latest when nothing is worse, D1 goes into the shared block (sdk-foundation) and every core gets it with its next own bitstream. When neither helps, the
  parts of the stream in #564 are next.

## §4 Out

- The packets of #564 (General Control Packet, InfoFrame flags): not in this build, so that the test has one answer.
- A line length that never differs by a pixel while following: only if S5 fails.

## §5 While building
