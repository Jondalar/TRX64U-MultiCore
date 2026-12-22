# T346 — The Amiga picture stands in the middle for full and for low screens, and a demo does not make it jump

**Status:** DONE (2026-12-22).
**Repo:** trx64-mc/amiga, both cores.
**Number:** T346.
**Origin:** Alex at the board with Hardwired, 2026-12-22 (translated): "the picture is centred anew often ... that does not look good. We should go at it in general, so that the picture always
stays aligned from the middle, whatever the resolution." Issue #477.
**Depends on:** T97 5.10 (the crop window, replaced here), T316 (NTSC rows), T344 (doubled modes).
**Milestone:** M3.

---

## §1 The problem

- **P1** The A1200 centres its picture on the display window whenever a new one has stood for a second. Each part of a demo has its own, so the picture jumps.
- **P2** The A500's picture has one place. A screen of 256 lines is in the middle, one of 200 lines (NTSC games, the Kickstart 1.3 hand) stands at the top.

## §2 Scenarios

| # | Solves | Scenario | Test |
|---|---|---|---|
| S1 | P1 | Windows that change every two seconds, move sideways or by a few lines: the picture does not move | unit `fbwin`, both cores |
| S2 | P2 | A screen of 200 lines that stands for three seconds is in the middle; one of 256 lines, too | unit `fbwin`, both cores |
| S3 | P1, P2 | NTSC shows 462 rows and a doubled mode 540, whatever the window; back to the place before | unit `fbwin`, the System Mode test |
| S4 | P1, P2 | Board: Hardwired on the A1200; a 200 line game and the Kickstart 1.3 screen on the A500; AmigaVision | board (Alex) |

## §3 Decision

- **D1** The frame writer's window never moves: 720 x 270 lines from line 37 (PAL).
- **D2** In PAL there are two places: all 540 rows, or the top 428 rows for a low screen (the display window ends at line 250 or before). In each the standard screen of its kind has the same
  border above and below.
- **D3** The place changes only when the display window has asked for the other one for three seconds in a row.
- **D4** The A500 gets the read registers DIW_H and DIW_V (0C0-0C7), as the A1200 has them.

Alex first chose one fixed place ("1 yes. That must hold for the Amiga 500, too", translated), then saw that the A500 with its fixed place has the picture at the top edge; D2 is the answer to
both, and he agreed to the A500's gateware change.

## §4 Out

- A demo that really alternates between full and low screens for longer than three seconds each still moves the picture at each change.
- Sideways the picture is fixed: a screen that is not in the middle of its line stays so.

## §5 Built

- 2026-12-22: both apps and the A500's register block; units green, both machines run in simulation (`run_l2.sh`).

**The rule as released (2026-12-22, amiga 0.7.0), replaces D1-D3.** The two places with 540 and 428 rows left black bars above and below a low screen, and the picture still moved in demos whose parts stand
longer than three seconds. Now all 540 rows are always shown. The frame begins at line 12 or at line 37 of the PAL frame (LACE_CFG b2: only the picture's blanking ends earlier, taken once a frame), so what is
around a screen is the Amiga's own border. The place is chosen for the screen that is there after a reset and when the menu closes, as WinUAE's smart centring; after that it changes only when a screen would be cut
off, and never back by itself. Board (Alex): Kickstart screen, Heliobane (#482), Hardwired from start to end without a move. After the Workbench AmigaVision's launcher stands too high until the menu was opened and
closed; MiSTer gets the crop from AmigaVision itself (#485, research).
