# T390 — HDMI: VSync starts with HSync, and the Amiga's followed rows have the standard line length

**Status:** BUILDING (D1 built in the host and all cores, 2026-12-31; before: PROPOSED) (2026-12-30)
**Repo:** this one, branch `hdmi-sync` from `v0.4.0` (host); trx64-mc/amiga, branch `hdmi-sync` from `main` (both Amiga cores).
**Origin:** GitHub #564 (discussion #557: Elgato HD60+, picture black, sound fine) and the comment of 2026-12-30 in #524 (NZXT Signal HD60: black as soon as `Frame follow` is on, fine with it off).
**Asked by:** Alex, 2026-12-30, translated: "I would suggest you build it directly into a host app now, which I test and then Retroluzzer, and also into the Amiga so that rsn8887 can test it too" - "On a branch".

## §1 The problem

- P1 In `host/hdmi_timing.v` the vertical sync follows the line counter alone (`vs <= vc >= vs0 && vc < vs1`), and the line counter steps at the start of the horizontal front porch. The horizontal sync starts
  `hfp` pixels later. So VSync leads HSync by the whole front porch: 528 pixels at 1080p50, 440 at 720p50, 110 at 720p60, 88 at 1080p60, 12 at 576p. CTA-861 lets both begin at the same pixel in every progressive
  format. A device that finds the field by the place of VSync in the line can take the picture for something else. A television does not mind. That this is what blackens the Elgato is a suspicion, not a finding. The NZXT card shows the picture with `Frame follow` off, where VSync leads in the same way.
- P2 The Amiga's followed rows are 2638 x 1125 (1080p), 1978 x 749 (720p) and 867 x 625 (576p) instead of 2640 x 1125, 1980 x 750 and 864 x 625 (T188 D4, chosen for a clock within 1 ppm). A device that knows its modes by the totals
  can refuse them. MiSTer keeps the standard totals and changes the pixel clock (T370 §1).

## §2 Scenarios

| # | Solves | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | In every mode VSync changes at the same pixel as the leading edge of HSync, is as many whole lines long as the table says, and HSync, the active area and the totals are as before | benches `host/sim/hdmi_timing` and `host/sim/hdmi_out` (its frame anchor is the VSync edge), and `cores/amiga/sim/hdmi_timing/run.sh`; `tb_follow.cpp` also checks that VSync changes only at the pixel where HSync starts and lasts 5 lines, the long frame included |
| S2 | P1 | The picture and the menu are as before in 1080p50, 1080p60, 720p and 576p | Alex, board |
| S3 | P1 | The Elgato HD60+ shows the host menu | RetroluzzerStudios |
| S4 | P2 | A followed PAL screen of 313 lines, not interlaced, has the standard totals; it locks, no frame is shown twice or dropped, no line differs by more than one pixel, and once settled the longer lines all lie in the vertical blanking | `cores/amiga/sim/hdmi_timing/run_follow.sh` |
| S5 | P2 | The NZXT card shows the Amiga with `Frame follow` on (1080p, a PAL screen that is not interlaced) | rsn8887 |
| S6 | - | A monitor that works today with `Frame follow` keeps its picture | Alex, board |

## §3 Decision

- **D1** VSync starts and ends at the pixel where HSync starts: from line `vs0`, pixel `hs0`, to line `vs1`, pixel `hs0`. One place, `hdmi_timing.v`: a register takes the state "in the sync lines" at the pixel where HSync starts; align and
  reset clear it. It is not a compare of the line counter, because the Amiga's follower repeats the first back porch line in a long frame and VSync would come on again. The counters, the data enable and the table stay. The app's frame
  event and the page flip come from the counters and do not move; only the frame measurement takes the edge of VSync, and its period stays.
- **D2** The Amiga's rows 12 to 14 take the porches of rows 0 to 2 (standard totals) and the nearest clock that is not slower than the exact one: 1080p and 720p N 403 / M 103 (+13 ppm), 576p N 281 / M 79 (+23 ppm). The follower makes
  the first lines of the frame one pixel longer: about 39 of 1125, 20 of 750, 12 of 625, all in the vertical blanking, so all active lines are equally long. This holds for a PAL screen of 313 lines; interlace, 312 lines and NTSC keep
  other line lengths. In `tools/hdmi_modes.py` (this repository, branch `hdmi-sync`): `AMIGA_RAW` without changed porches, `amiga_nm` takes the smallest error that is not negative, `AMIGA_TOL` 25 ppm, and `amiga-gen` writes to a path
  given to it (trx64-mc/amiga `host/hdmi_modes_amiga.vh`). Then `tools/follow_rom.py build`, and the rows in the two Amiga benches.
- **D3** Test builds first, on the two branches; neither is merged as it is. The host build shows D1 in the host's menu only: cores started from it keep the old timing. The Amiga build with `Frame follow` off shows D1 alone, with it on D1
  and D2, so RetroluzzerStudios gets both builds. S3 decides about D1: when it helps, or at the latest when nothing is worse, D1 goes into the shared block (sdk-foundation) and every core gets it with its next own bitstream. S5 decides
  about D2, which stays in the Amiga. When neither helps, the parts of the stream in #564 are next.

## §4 Out

- The packets of #564 (General Control Packet, InfoFrame flags): not in this build, so that the test has one answer.
- Equal lines on interlaced, 312-line and NTSC screens while following: only if S5 fails.

## §5 While building

- 2026-12-30, architect: PASS with notes, all taken over above. Nothing in host or Amiga depends on the old place of VSync. CTA-861-G (figures 2 and 14) draws both VSync edges on the leading edge of HSync; the VESA rows were not checked.
- Known, not changed: 576p with a 312-line screen can fall back to the table row for about 36 frames (0.7 s) after the menu or a reset (1 of 7 phases in the architect's model, not in the bench); it heals itself.
- 2026-12-30, board, Alex, Amiga test build d64b9c7 through an old Elgato Game Capture HD (USB ID `004e`): with `Frame follow` on the screen went black once for a moment, not in the recording, then it stayed stable. S5 stays open for
  rsn8887's NZXT card, S6 (a monitor without a capture device) is not tested yet.
- After `Frame follow` is switched on the follower needs about 1300 frames (26 s) until the longer lines lie in the blanking: judge the picture after about 30 s.
- 2026-12-30, the same Elgato, measured with its driver: the host test build and the Commodore firmware 1.2.1 at 1080p50 give the same readings of the device's format registers (`b6d7 bb72`) and both are recorded. The device does not tell
  them apart, so it says nothing about the black picture of the HD60+ (S3).
- 2026-12-30, MiSTer's `vsync_adjust`, read in `video.cpp` and `sys/pll_hdmi_adj.vhd`: 1 computes the pixel clock from the measured frame time, totals unchanged; 2 also keeps one buffer and trims the fractional PLL while it runs. D2 is close
  to 1; what is left is the single longer pixel in the blanking. If rsn8887's card still refuses that, the next step is trimming the clock.
- 2026-12-30, Alex: yes to the testers. Pre-release `0.4.1-hdmi-test1` (host 50T with D1 and T395, both Amiga cores 50T and 100T), asked in discussion #557 (S3) and in #524 (S5).
- 2026-12-31, **S3 PASS**: RetroluzzerStudios sent two photos through Alex: with the host test build the Elgato HD60+ shows the host menu in OBS, Picture `1920 x 1080`, `Sync pause` `0.6 s` (the default of the test build). So the longer
  pause of 2 s was not needed. The photos do not say whether the picture was there right after power-on. The cores have the old timing until they get their own new bitstream. Open: the Amiga test build on the same device, S5, S6.
- 2026-12-31, D1 is in the shared host block of the foundation (`large-core-host` and its variants), so each core gets it with its next bitstream. The timing bench passes for the block and three variants (9 modes); the Amiga cores take their own
  version from the branch `hdmi-sync`. The host of this repository does not have it yet: Alex decides.
- 2026-12-31, RetroluzzerStudios through Alex, two photos and "Läuft!" ("It runs!"): both Amiga test cores show their start screens (Kickstart 1.3 and 3.1) through the Elgato HD60+. Alex to the tester, translated: "I will build the fixes in
  permanently and then there will be new cores in the course of the next days." So D1 goes into host 0.4.1 (`host/hdmi_timing.v` and the diag core) and into every core with its next bitstream. The photos do not say whether `Frame follow` was on
  (S5). Open: S5 with the other tester (#524), S6.
