# T277 — The diag core shows, per PADDLE_CMP line, when the POT line crosses its threshold while the discharge runs in the SID's rhythm, so we know which comparator is which port pin

**Status:** BUILDING (2026-12-01: D1-D5 decided, Alex: "bau doch mal den Diag Core mit dem Test-set").
**Repo:** TRX64U-MultiCore — the diag core (`cores/diag`: gateware `mono/layer2_diag.v`, `rtl/`, its app `cores/diag/app/`).
**Number:** T277 (TODO.md table).
**Origin:** Alex, 2026-12-01 (translated): "And about the mouse, Elrondo says it does not work, so wouldn't it be good to do something dedicated with the diag core?" - then "Write such a spec, via an agent."
**Depends on:** T175 (the diag core, the probe engine), T260 (tests as TOML on the SD), T269 (POT X/Y in the C= cores), issue #146.
**Milestone:** M3.

---

## §1 The problem

Issue #146: a real 1351 in port 1 of the C128 core gives no POT X/Y. The tester (Elrondo46) reports it on 0.3.0-rc2 (2026-11-30), after T269 built the POT path.

What the code does today (read 2026-12-01):

- The SID cores take the four comparators as X1, Y1, X2, Y2: `cores/c64u/pot_port.v` uses `cmp[0]`, `cmp[1]` for port 1 and `cmp[2]`, `cmp[3]` for port 2, behind the CIA 1 select (`sel1`, `sel2`). The order is an assumption.
- The pins are driven from `POT_PINS` (T269 D2); the first value is the only board datum there was: discharge = `PADDLE_DIS` low + `PADDLE_ADJ` high (T175 board run 2026-11-15, port 2).
- The maintainer's boundary scan of the original gateware (issue #146, SAMPLE only) shows something else: `PADDLE_DIS` is driven in the SID's 512-cycle rhythm, `PADDLE_ADJ` is never driven, and with a CD32 pad in port 2 only `PADDLE_CMP[2]` (N5) moves, so CMP2 = port 2 pin 9.
- The diag core drives `PADDLE_DIS` and `PADDLE_ADJ` only as pins of its probe engine (`mono/top.v` `dg_en[IX_PADDLE_DIS]`, `dg_o[...]`, capability bit `PD_CAP_PADDLE`); `layer2_diag.v` itself ties `paddle_dis_en`, `paddle_adj_en` to 0. A test step list (`sd/tests/paddle.toml`) can set a level, wait microseconds and time a comparator flip, but it cannot hold the SID's 512-cycle rhythm, and `paddle.toml` assumes DIS high discharges and ADJ low, which contradicts the T175 datum and the scan.

Parts:

- **P1 The 1351 in port 1 gives no POT X/Y** in the C128, and the same path is in the c64scpu and VIC-20 cores.
- **P2 Nobody has measured which `PADDLE_CMP` line is which port pin** with the discharge running (port 1 X/Y, port 2 X/Y), nor which `PADDLE_DIS` / `PADDLE_ADJ` levels discharge, nor whether port 1 needs ADJ or another select.
- **P3 The diag core cannot show it:** no cycle-exact discharge rhythm, and no per-line count from the end of the discharge to the threshold crossing.

## §2 Scenarios

Proposed; not yet agreed with Alex.

The measurement the diag core makes: a generator in the diag core's own clock runs the SID's rhythm (PAL 985248 Hz or NTSC 1022727 Hz, selectable: 256 cycles discharge, 256 cycles count). In the count phase it counts, per comparator line, the cycles from the start of the count phase to the first 1 (the same quantity the SID loads into $D419/$D41A), and shows the four counts live. 255 or no crossing = never crossed.

| # | Solves | Scenario | Test (bench / board step) | Where it runs |
|---|---|---|---|---|
| S1 | P3 | The generator toggles the discharge pin 256 cycles on, 256 off, for the PAL and the NTSC count, and the per-line counter reports the exact cycle of a modelled comparator edge (edge at cycle n gives n, no edge gives the no-crossing value), for each of the four lines | bench `cores/diag/sim/pot/run.sh` (iverilog, as `sim/probe`, `sim/pins`) with a modelled 1351: a line that goes high at a time that encodes a position, only if it saw the discharge pulse | `ci/sims.txt` |
| S2 | P3 | The four counts and the phase are readable through the register window and shown live in the app (panel page), refreshed each rhythm | bench S1 (registers) and `tools/menusim/run.sh` / ue2emu picture of the page | bench, ue2emu |
| S3 | P2 | A real 1351 in port 1, moved by hand: the count of exactly the lines of port 1 changes, those of port 2 stay at no-crossing (or at the idle value) | board, tester's picture of the live page at three mouse positions | board session |
| S4 | P2 | A real 1351 in port 2: the same, for the lines of port 2 | board, picture | board session |
| S5 | P2 | Paddles in port 1 and in port 2, turned from left to right: the count of the paddle's line follows the turn | board, picture | board session |
| S6 | P2 | Nothing plugged in either port: the idle value of all four lines, written down | board, picture | board session |
| S7 | P2 | A CD32 pad (idle, blue held; pin 9 grounded) in port 2: CMP2 moves as in the #146 measurement (1 idle, 0 held), the other lines do not | board, picture; compared with the table in #146 | board session |
| S8 | P2 | The discharge levels are a knob: DIS high or low, ADJ released / low / high, six settings, each with a 1351 or a paddle in the port: the page shows which setting makes the count start late (discharge works) | board, picture per setting | board session |
| S9 | P1 | Follow-up, only if Alex puts it into this spec: the C128, c64scpu and VIC-20 POT paths take the mapping and the levels the diag core showed; a 1351 in port 1 gives POT X/Y (`PEEK(54297)`, `PEEK(54298)` change with the mouse) | T269 S1-S6 board steps | board session (see Q2) |

Rule: each board scenario names a tester and a 1351 or paddles; Alex and a tester run them, the results go into §5 with the picture.

## §3 Decision

- **D1 (Alex, 2026-12-01: "Ja, mach das so", to question 4: the measurement is a block of its own in hardware).** A POT measurement
  block drives PADDLE_DIS in the SID's rhythm (256 cycles discharge, 256 count, its own cycle counter at the System Mode's clock) and
  latches, per PADDLE_CMP line, the cycle of the first threshold crossing after the discharge ends: four counters in registers, read by
  the app. Not a step list on the probe engine (it switches pins in steps and cannot time four lines to the cycle).

- **D2 (Alex, 2026-12-01: "Ja", to question 1: PADDLE_ADJ can be switched while the block measures).** A register sets PADDLE_ADJ to
  high, low or open (high-Z) during the measurement, and a panel row shows and changes it, so a tester moving the mouse in port 1 sees at
  once whether ADJ selects the port (S8, the six DIS/ADJ settings).

- **D3 (Alex, 2026-12-01, translated: "Yes please, first measure and know how it works. But ALSO read docs/code/standard! If MiSTer or
  Mega65 support it, we already have our templates").** The fix of the C128, c64scpu and VIC-20 POT paths (S9) is the second part of
  T277, built after the board measurement. Before it, and before the measurement block is designed, the POT path of the 1351 and the
  paddles is read where it is already solved: the SID's POT timing and the 1351's proportional mode (Commodore documentation), the
  MiSTer C64 core and the MEGA65 (their POT / 1351 / paddle handling, what drives the discharge and how the port is selected). What
  they do is written into §5 with file and line, and the design follows it where it fits the C64U's pins.

- **D4 (Alex, 2026-12-01, translated: "No, I don't have one, Elrondo has to test or we find someone else who can").** The board
  scenarios S3-S8 are run by Elrondo46 (the reporter of #146, a 1351) or another tester with a 1351 and paddles; Alex has neither. The
  diag core goes to the tester as a test build with a short test plan (the pictures to send back), as Rick's A/V tests did.

- **D5 (Alex, 2026-12-01: "Ja bitte", to question 5: replace `cores/diag/sd/tests/paddle.toml`).** The old step-list test (it guesses
  that DIS high discharges, against the T175 datum) is replaced by a test on the measurement block: paddles and a 1351 in both ports,
  stepping through the six DIS/ADJ settings, so no level is guessed. The copy in `tests/coreapp/instfiles/sd/tests/` follows.

Where the code lives:

- Gateware: a POT measurement block in `cores/diag/rtl/` (a new register page in `diag_regs.v`, as the A/V knobs got 0x50-0x5F) and its wiring in `mono/layer2_diag.v` and `mono/top.v` next to the probe engine's pin bank. The cores that read `cores/common/` are not touched.
- App: `cores/diag/app/` only (panel page, `desc.toml` registers, `portdiag_regs.h`, a TOML test). No new per-core C in `coreapp/` or `uicore/` (T192 D24, `tools/check_d24.py`).
- Bench: `cores/diag/sim/pot/` with a modelled 1351 (a line that rises at a delay set from the observed discharge).

### Open questions for Alex

1. ~~Is `PADDLE_ADJ` tried as a port select (S8)?~~ Answered: D2 (switchable high / low / open while measuring).
2. ~~Is the fix of the three cores (S9) part of this spec?~~ Answered: D3 (the second part, after the measurement; templates read first).
3. ~~Who tests on the board?~~ Answered: D4 (Elrondo46 or another tester with a 1351 and paddles; Alex has neither).
4. ~~Does the measurement run in a block of its own, or as a step list on the probe engine?~~ Answered: D1 (a block of its own).
5. ~~Is `sd/tests/paddle.toml` corrected?~~ Answered: D5 (replaced by a test on the measurement block).

## §4 Out

Nothing. The second part (S9, the fix of the three cores) waits for the board measurement by D3; it is not left out.

## §5 Decisions taken while building

(empty)
