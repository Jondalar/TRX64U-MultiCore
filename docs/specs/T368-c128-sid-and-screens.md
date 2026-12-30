# T368 — The C128 sets the digi level of its SIDs, says which chip's picture is shown, and can show both chips on two monitors

**Status:** RELEASED as C128 0.6.0 (2026-12-26), #453 closed. Board (Alex, 7d715591): RUN/STOP + RESTORE brings READY and the cursor on the shown screen, "it works on the HDMI monitor, and that is enough for me" (translated). Open: nobody has heard the digi level (#431) or seen two monitors yet; the reporters are asked.
**Repo:** trx64-mc/c128, branch `sid-fix-and-screens` (gateware, app, tests, README); this repository holds the spec only.
**Number:** T368.
**Origin:** GitHub #431 (a tester on Lemon64, version 0.3.4: a "SID fix" for an 8580 as in trx64u and trx64uk) and #453 (Ezella-Garnie, 0.3.5; T259 D25 withdrawn by Alex, 2026-12-20).
**Depends on:** SDK 0.8.3.
**Milestone:** M3.

---

## §1 The problem

- **P1 (#431)** An 8580 has no voice DC, so 4 bit samples played through `$D418` are nearly silent. trx64u and trx64uk have a row for it per SID, the C128 ties it to the chip model (`sid_api_c128.sv`, `.digi`).
- **P2 (#453 a)** The row "40/80 DISPLAY" is `when = "reset"`: the register D4080 (`$D505` bit 7) takes a new value only at the next reset from the menu. A real key is read by the KERNAL at a reset and at RUN/STOP + RESTORE, and by a program at any time.
- **P3 (#453 b)** The hotkey exists (CTRL + D, "Picture 40 / 80", F7 Hotkeys) and acts at once, but with Auto switch on the picture flips back after the switch time (default 1 s).
- **P4 (#453 c)** "Picture shown" holds the start value. After the hotkey, the monitor key or Auto switch it names the wrong chip, and choosing the value it already names does nothing.
- **P5 (#453 d)** The A/V port follows HDMI (T259 D25). With two monitors a C128 shows both chips.
- **P6** The texts do not say which row does what; a user took "40/80 DISPLAY" for "Picture shown".
- **P7** Area and timing.

## §2 Scenarios

| # | Solves | Scenario | Test |
|---|---|---|---|
| S1 | P1 | SID_DIGI resets to 0x44, reads back, reaches `sid_dg`; a cold start leaves it | `sim/run_regs.sh` |
| S2 | P1 | An 8580 with a constant voice and `$D418` steps: Auto and Off give no step, Low, Medium and High give a quarter, a half and all of the 6581's DC; a 6581 on Auto is unchanged | SID bench (new case) |
| S3 | P1 | The rows "reDIP:SID 1 digi level" and "reDIP:SID 2 digi level", values Auto / Off / Low / Medium / High, default Auto, act at once, both SIDs in one byte | app unit `c128_sid`, goldens |
| S4 | P2 | A change of "40/80 DISPLAY" writes D4080 at once; after a reset the same value is written again; an old `.cfg` loads its value | app units |
| S5 | P2 | F11 or the 40/80 key changes the register: the row follows | app unit |
| S6 | P3 | The hotkey flips the picture; with Auto switch on it stays while the program keeps its chip, and moves when the program changes it | app unit `c128pic` |
| S7 | P4 | The row names the shown chip after the hotkey, the monitor key, Auto switch and a reset; choosing it is never without effect | app unit, goldens |
| S8 | P4 | The start picture of an old `.cfg` keeps its meaning; a picture that Auto switch chose is not written into the `.cfg` | app unit |
| S9 | P5 | A/V "Same as HDMI": as today. "The other chip": HDMI VDC -> A/V the VIC's raster; HDMI VIC -> A/V the VDC; 400 and 480 rows; an open menu is on both | scan-out bench, app unit, board |
| S10 | P6 | README and menu say what each row does | review, menu simulator |
| S12 | D8 | The picture chosen by hand at READY and in the monitor: ESC X goes to the KERNAL once, and what is typed lands on the screen that is seen; in every other state nothing is sent | app unit `c128`, `run_escx.sh` (real KERNAL), board |
| S11 | P7 | Lint without implicit nets; timing met | lint; CI bitstream |
| S13 | P8 | The 40/80 DISPLAY key is changed (row or F11), then RUN/STOP + RESTORE or a reset: BASIC is on the chosen screen and that screen is seen, with Auto switch On and Off; the key alone, and what a program does with Auto switch Off, move nothing | `run_key4080.sh` (real KERNAL), app unit `c128`, board |

## §3 Decision

- **D1** The "SID fix" is trx64u's setting "UltiSID n Digis Level". No option named "SID fix" exists in TRX64-Ultimate, its Kawari fork or this repository (searched in code, docs and releases). It is the only setting there that gives an 8580 of the reDIP block audible digis: `software/trx64u/base/menu.toml` label "reDIP:SID 1 digi level" / "reDIP:SID 2 digi level", list Auto, Off, Low, Medium, High, default 0 (Auto), live; the register takes the index minus 1 and a flag for Auto (`resid8_filter.h`, `sid_multi.sv` `cfg_auto` / `cfg_digi`). "DigiFix (8580)" exists too, but for a real FPGASID in a socket, which this core does not have. The reading stays an inference until the tester confirms it.
- **D2** Register page E, 0E3 SID_DIGI: b1:0 level and b2 Auto of SID 1, b5:4 and b6 of SID 2, reset 0x44 (today's sound).
- **D3** "40/80 DISPLAY" acts at once (label "40/80 DISPLAY key") and keeps its stored key "40/80 DISPLAY (at next reset)". The row follows the key (F11); a key press is not stored, and the key keeps its position over a reset, as the real one. The release writes the register from the row while the machine is held.
- **D4** Rule for Auto switch: it tracks the chip the PROGRAM uses (`used`), apart from the picture shown. `used` changes when the used chip has been quiet for the switch time and the other one was active after it, by more than 150 ms (so one old write does not count for ever, and a program that writes both at the same moment moves nothing). Only time in which the machine runs counts: the clock follows the VIC's frames (ACT_SEQ), at most 100 ms from one frame seen to the next, so an open menu and Pause are no quiet time. Only a change of `used` moves the picture. A choice by hand does not touch `used`, so it stays until the program changes its chip. C64 mode sets `used` to the VIC and shows it once; Z80 mode leaves both. A start and "Auto switch: On" set `used` to the picture shown.
- **D5** The stored key "Picture shown" keeps its meaning (the picture at the start and after a reset). The row shows the picture that is shown: `Settings::override_value` (a value for this run, never written into a file) carries it, `LiveRow` in `c128.cc` keeps the stored value behind it. "Reset to host defaults" gives the default. After "Load settings" and "Discard" the stored value is asked for again (`row_own`: from the `.cfg` while nothing waits for a save, else from `Settings::set` / `take_prior`), as the settings do not show it behind an override. A settings file without the row leaves the picture and the stored value as they are.
- **D6** The A/V port, setting "A/V port picture" (label "Picture on A/V port"): "Same as HDMI" (default), "The other chip". HDMI on the VDC: the app clears 0x4F0A b4, the port sends the VIC's raster (no gateware). HDMI on the VIC: the app sets b4 and page E 025 AV_VDC; `av_rgb.v` scans out the newest VDC buffer (`layer2_c128.v` VDC_AV_O) while the pixel layer's format is 3. An open menu has format 1, so both monitors show the menu, as today.
- **D7** Budget: no new block RAM (the scan-out's line RAMs are in the build since T259 P7), no new clock; the scan-out reads 160 words of 128 bit per 64 us line, as it does today under an open menu.
- **D9** (from Alex's board test, 2026-12-26: with Auto switch Off RUN/STOP + RESTORE "always goes to the 80 column screen only", translated; P8) BASIC was on the 40-column screen, HDMI stayed on the emptied 80-column one. The application now
  recognises the KERNAL's screen set-up by the activity words (VDC and colour RAM filled within 200 ms), reads `$D7` 100 ms later and shows that chip: at every RUN/STOP + RESTORE; at a start and a reset with Auto switch On, with
  Auto switch Off only after a change of the key, else the stored `Picture shown` stays. `ESC X`, `GRAPHIC` and a program that fills one chip move nothing. Application only, no new bitstream.

- **D8** (the owner, 2026-12-26, option 1 of two; translated) "the key that switches the picture (CTRL+D, and choosing the other value in 'Picture shown') switches picture and typing together: the core itself makes the KERNAL do ESC X, so the person types on the screen that is seen." After a choice by hand (hotkey, monitor key, row; not Auto switch, a start, a reset or an operation called over REST) the service writes ESC and X into the KERNAL's keyboard buffer ($034A, count $D0; RAM block 0, the way `cbm_run.cc` types a start), when the KERNAL's active screen ($D7 b7) is the other one and its editor waits for a key. If that is not seen within 500 ms of running time, only the picture changes, and the wish is dropped.
  - **The editor waits** = $9D is $C0 (monitor), or $80 with $7F = 0 and $3C = $FF (BASIC's direct mode); the cursor is on ($0A27 = 0 on the 40-column screen; on the 80-column one the VDC's register 10, read back at page E 10A, is not "no cursor"); $D0, $D1, $D6 and $0A21 are 0; $F0 is not ESC; seen twice with the KERNAL's clock $A2 counted on between. C64 mode, the Z80 and a typed start of the application (Run Disk) end it at once.
  - **What can go wrong:** a program at INPUT or GETKEY: refused ($9D = 0, $7F = $80). A machine program started by SYS or the monitor's G that reads lines with the KERNAL's BASIN looks like direct mode: it gets the ESC X; the editor eats both keys, but the rest of the line is on the other screen. One that polls GETIN has no cursor: refused. Quote and insert mode: the KERNAL takes ESC there too, before the quote test. A half typed line stays on the old screen and is not entered, as with ESC X by hand. A key in the buffer: waited for, up to the 500 ms; a key typed in the few microseconds between the look and the write is lost. The closing menu: the service does not run before it is closed. A moved page 0 ($D507 / $D508) or a program's own interrupt: the block 0 clock stands: refused. FAST (2 MHz) on the 80-column screen: no difference for the keys, but the 40-column picture is blank in FAST, as on the real machine. NO SCROLL held: refused.

## §4 Out

Nothing is left out by decision.

## §5 Decisions taken while building

- The rows' stored keys: "SID 1 Digis Level", "SID 2 Digis Level" (labels and values as trx64u's), "A/V port picture".
- "Auto switch: On" and a start take the shown chip as the program's. In C64 mode a choice by hand stays too (before, the row was undone at once there).
- Budget of the released 0.5.0 (bitstream entry `c128-0befe55bcaef74d4`, the 0.4.0 gateware, unchanged in 0.5.0): 26,860 of 32,600 LUT (82.4 %), 26,985 flip-flops (41.4 %), 73 of 75 block RAM tiles, 35 DSP, 8,135 of 8,150 slices (99.8 %), WNS +0.197 ns. The change adds no block RAM and no DSP; by reading about 100-150 LUT and 170 flip-flops. The slices are nearly all touched already, so the timing of the next Vivado run is the open point.
- The generated constants of `c128_regs.v` are what `toml_a_gen.py` writes (check: no red line).

- `av_rgb.v` is no longer an unchanged copy of `host/av_rgb.v` (`mono/host/FROM`).

## State (2026-12-26)

Branch `sid-fix-and-screens` of trx64-mc/c128, not pushed: SDK 0.8.2 4b97693, gateware 0eae2ca, benches 3b598e9, application bc7c390, goldens and port form 415ef66.

| # | Evidence |
|---|---|
| S1 | `run_regs.sh` PASS |
| S2 | `run_digi.sh` PASS: 8580 step Auto 0, Off 0, Low 45900, Medium 91800, High 183600; 6581 Auto = High = 176760 |
| S3 | unit `c128_sid` (217 checks), goldens |
| S4, S5 | unit `c128` |
| S6, S7, S8 | unit `c128` (not `c128pic`: the rig with the activity words is there) |
| S9 | `run_avalt.sh` PASS, unit `c128`; board open |
| S10 | README, golden, render pictures of the harness; emulator review open |
| S11 | no implicit net, every pin connected; Vivado run open |

Round 1 red in two places, both repaired: the render floor of marked rows (one row less waits for a reset), and `tools/layer2_ports.py` does not read an output with an initial value. Round 2 green: `ci/lint.sh tree`, `ci/lint.sh core:c128`, `run_machine.sh` boot mmu fast c64mode potm1. `run_machine.sh` needs `zx_asm.py`, which this repository lacks (a gap of before; run with MultiCore's `tools/zx_asm.py`).

## Review repairs (2026-12-26)

Commits b2b6b2b (benches) and 6bbe250 (application) on `sid-fix-and-screens`, not pushed. The bitstream key is the same before and after: `c128-48f43b718607fb0a`.

- Units and goldens: `ci/lint.sh core:c128` green, unit `c128` 25220 checks (Auto switch over an open menu and Pause, Load settings, Discard, ESC X), render 47561 checks.
- `run_avword.sh` PASS (addresses of buffers 0-2, valid bit, 480 bit, synchroniser; the block is cut out of `layer2_c128.v`), `run_avalt.sh` PASS with NTSC, PAL-60 and NTSC-50 (2080, 2080, 2016 clocks a line).
- S12: `run_escx.sh` PASS on the real KERNAL, started in 40 and in 80 columns: typed after ESC X, the text is on the other screen, after the next one on the first again, also out of quote mode; at INPUT the state is a program's.
- Start message, measured there: it is on the active screen only (40-column start: the VIC's; 80-column start: the VDC's); the other screen is blank. This is the KERNAL's own behaviour.
- Open, gateware, for the next bitstream: at 50 Hz the A/V picture moves by 20 lines when a VDC program changes between 200 and more lines, as the 480 bit is not held there as on HDMI. Patch `c128-av-hold.patch` (50 pictures, 7 flip-flops) with its bench case: green with it, red without.
- Open: the board (S9, S12, S6), the timing of the running Vivado build (S11).

**Board, 2026-12-26 (Alex, 0.6.0-dev+738c7d47):** PASS: start and use, CTRL + D with the typing, Picture shown from the menu. FAIL: RUN/STOP + RESTORE (D9, repaired since). Two monitors and the digi level are tried by the reporters of #453 and #431.
**Evidence for D9:** `run_key4080.sh` with KERNAL 318020-05, started in 40 and in 80 columns: `$D7`, `READY.` and the cursor follow the key every time; app unit `c128` 37716 checks, 0 failed. The start message is on the active screen only, the other one is blank (`run_escx.sh`).

- 2026-12-30: #431 closed by Alex; the reporter has stopped testing for now. Nobody has listened to the digi level on a board.
