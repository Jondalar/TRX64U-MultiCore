# T280 — The TI-99/4A core lives in this repository: Rick's PR #102 is imported with his authorship and migrated to the 0.3 SDK app

**Status:** DONE (2026-12-03, merged on Alex's go after the board start).
Superseded (2026-12-19, T315): the core left this tree; it is maintained in OldMan2525/ti99-trx64u.
**Repo:** TRX64U-MultiCore — `cores/ti99/` (gateware, own SDK app in `cores/ti99/app/`), docs rows (manual, licence, provenance, release notes).
**Number:** T280 (TODO.md table).
**Origin:** Alex, 2026-12-03 (translated): "PRs 102, 209 and 210 must come from Rick to us. Look at them, make a plan, a short review, then
implement. The code shall live FIRMLY with us, no longer at Rick's." Issue #207 (move partial cores from the OldMan repos to MultiCore to
reduce dependencies); PR #102 by OldMan2525 (Rick), branch `ti99-core-pr`, built on 0.2.0-era `main` and conflicting.
**Depends on:** T239.3 (SDK app), T239.5 (own lane per core), T274 (core ownership). Parallel: T281 (ColecoVision, #209), T282 (Defender, #210).
**Milestone:** M3.

---

## §1 The problem

Rick built a TI-99/4A core (zeldin/Mega99, LGPL-3.0) on the 0.2.0 tree. It boots to the title screen and TI BASIC on a C64 Ultimate. It
registers itself in the shared core table (`coreapp/cores/ti99.cc`, `table.cc`, `cores.h`, app Makefile, shared test lists), which 0.3.0
emptied: every core now has its own app in `cores/<id>/app` (sdk.toml, gateware.toml, desc.toml, tests from TOML) and its own lane.
A rebase cannot work; the registration has to be replaced by the migration.

- **P1 Gateware:** the core builds and routes against the current host contract.
- **P2 App:** the core's own app on the SDK, in its own lane, D24-clean, with `desc.toml`.
- **P3 ROMs:** the console ROM and three GROMs come from the user's stick; none is in the repository or a package.
- **P4 Licence and provenance:** Mega99 files stay LGPL-3.0 with their notices; our rows are in LICENSING / PROVENANCE.
- **P5 Menus:** the generic menus of the core pass a UX review in ue2emu.
- **P6 Board:** title screen, TI BASIC, keyboard, joystick, sound (Alex).
- **P7 Authorship:** Rick's commits stay in the history.

## §2 Scenarios

| # | Solves | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | The gateware synthesises, places and routes in the matrix (core stage), the `.cor` is packed | matrix run of `core-ti99`, core stage and package log lines; `.cor` sha256 |
| S2 | P1 | Rick's benches pass (`iverilog -g2012`: clkgen, keys, load, pixw, regs, win) | `cores/ti99/sim/run.sh`, one PASS line per bench |
| S3 | P1 | The layer-2 ports and version match the contract | lint stage (`check_layer2`, contract check) |
| S4 | P2 | The app builds from the SDK alone in its own lane; TOML A is checked against the RTL | `tools/core_move.py gates ti99`, matrix steps 1-13, `tools/dev.sh riscv --branch core-ti99` |
| S5 | P2 | Units named by the TOML B (unit, service, ui, api) pass as the core's app; D24 is green | `tools/dev.sh test --branch core-ti99`, `tools/check_d24.py` |
| S6 | P3 | Five ROM rows are requested through the generic ROM path; sizes and read-back are checked; `romreq_table.inc` holds the rows | unit `ti99_romreq`; `check_no_roms` in lint; no ROM in the package |
| S7 | P4 | LICENSING, PROVENANCE, NOTICE, `LICENSE-Mega99.txt`, `mega99-trims.patch` present and consistent; Rick named | lint (public-tree check), `git log` |
| S8 | P5 | Menu pictures of the core (Home, F5 pages) in ue2emu pass the `ux-review` | ue2emu pictures, `ux-specialist` verdict |
| S9 | P6 | Boots to the TI title screen and TI BASIC; keyboard; joystick; sound | board session, by Alex |
| S10 | P7 | `git log` of the branch shows Rick's two commits (author OldMan2525) | `git log --author=OldMan2525` |

## §3 Decision

D1. Import by `git cherry-pick --no-commit` of Rick's two commits; the files of the shared registration (`coreapp/cores/ti99*`,
`table.cc`, `cores.h`, app Makefile, `tests/coreapp/*`, `check_core_id.py`, `trxapps.sh`, `build_coreapp.sh`) are dropped from the
import commit (they are what the migration replaces); his authorship stays on the commit.
D2. The migration is `tools/core_move.py` (plan, apply, gates) on a temporary local registration, then by hand as `core-move` says. The
registration is never committed.
D3. `core.toml`: `experimental = true`, `app = "blueprint"` (as the moved cores have it), `order` provisional (Q1).
D4. Rick's code is reviewed (§5.2); findings that are bugs are fixed in separate commits of ours, not folded into his.

Decided by the coordinating session as architect, 2026-12-03:
D5. Hotkeys: `C= + CTRL` is the modifier (`hk_typing`, as the other keyboard cores), because CTRL is a TI typing key; unit: `ti99_hotkeys` (CTRL alone and C= alone fire nothing, C= + CTRL + R resets).
D6. The Input row is `Joystick ports Normal/Swapped` (T273 wording), not Rick's "Swap joysticks".
D7. The six `rtl/trx` files carry `SPDX-License-Identifier: GPL-3.0-or-later`, which is what LICENSING.md says for the glue of a vendored core (`trx/`); no new licence claim.
D8. The two `tools/rtl_check.py` edits (ascending `[0:n]` widths, `>>>` / `<<<`) are accepted, with fixtures (`tests/rtl_check/mini10`). A bit- or part-select of a vector declared with a literal ascending range is refused with a message (not read as descending); an ascending range whose bounds are parameters is read as descending (not detected).
D9. Boot order 23 stays provisional (Alex decides later).
D10. The generic UX points of the review are not T280's (§5.4, "generic findings for later"); nothing is changed for them here.
D11. Rick's diagnostic PC trap in `ti99_core.v` is measured in the Vivado run; more than a few hundred LUT or tight timing = removed in a separate commit.

## §4 Out

Not built, decided beforehand: cartridges (.rpk), disks (FDC DSR), tape, p-code card, TIPI, speech (Rick left them out of the build); a
TI-specific hotkey map (Rick's placeholder: the C64 one) beyond what the generic app has (Alex's decision, Q2). Sound and joystick behave as
Mega99 does; they are proven on the board only (S9).

## §5 Decisions taken while building

### 5.1 Build notes

Commits (branch `core-ti99`, from `origin/integration`): Rick's two (`9006c39d6`, `3295600f4`, author OldMan2525; the Co-Authored-By and Claude-Session trailers of his
message are dropped, the repository forbids them); the spec; `rtl_check` (two gaps, below); the migration (`tools/core_move.py apply ti99`, then by hand); the sim, CI and
emulator profile; boot order and docs rows; the review fixes.

- **Migration.** The registration was put back locally for `core_move.py` only and never committed. Full scan of the 64 KiB window: about 55 minutes on the Mac (two workers; the
  Mega99 decode is large). The emitted TOML A (6 blocks, 22 registers, 9 unnamed) was named by hand: blocks ident, irq, ddr_cal, machine, probe, video (24 properties, all named);
  `ti99_regs.v` got the generated constants block (`toml_a_gen.py convert`: 63 literals). `toml_a_list`: 49 of 49 bytes agree; `rtl_check`: 6 blocks, 24 properties agree.
- **SDK gaps found by the dry run.** `tools/rtl_check.py` stopped on Mega99's ascending ranges (`wire [0:15] dbg_pc`: width -14, "negative shift count") and on `>>>` (audio
  averaging in `ti99_core.v`). Fixed in the tool: a range `[0:n]` has the same width (whole-vector use is the same value); `>>>` and `<<<` give an unknown result instead of stopping.
  A bit- or part-select of a vector declared with a literal ascending range is refused with a message (D8); fixtures `tests/rtl_check/mini10` (topa: whole-vector use and `>>>` pass; topb: `av[0]` refused). Neither edit touches the RTL of any core.
  `tests/rtl_check/test_rtl_check.py` stops at its first failing case: the vc20 (8 blocks, 33 properties) and c128 (20, 107) expectations were stale since T269 and are updated;
  the c64scpu case is red on integration too (15/67 expected, 16/71 found; the branch does not touch the c64scpu RTL) and is not touched; run to the end with that one expectation patched in a scratch copy: see 5.5.
- **Descriptor.** The data is `desc.toml`; the C file keeps the five ROM operations, init/release and an empty memory map (`machine.read_mem` answers "not reachable", as DDT's).
  Settings: `32K RAM card` (reset, default On), `CPU speed`, and Rick's `Swap joysticks On/Off` became `Joystick ports Normal/Swapped` in the Input tab (T273's rule for every core).
  The report registers are the state block of the bug report (12 entries, by name now). The hotkey map is `hk_typing` (C= + CTRL, D5).
- **Tests** (`cores/ti99/app/tests`, from the DDT set plus a ROM-aperture model): `ti99` (descriptor against the RTL text, start hooks, the five put operations: place in the wishbone
  map, size refusal, read-back refusal), `ti99_memops`, `ti99_desc`, `ti99_descgen`, `ti99_hotkeys`, `ti99_keywalk`, `ti99_uicover`, `ti99_romreq`: `CA_GROUP=ti99 tests/coreapp/run.sh`
  PASS for all 8 programs. Benches: `cores/ti99/sim/run.sh` (new, one sim `ti99` in tier 1, lane `core:ti99`): keys, regs, win, pixw, load PASS, clock enables of the four System
  Modes within 1 % of the TI rates. `tools/dev.sh riscv` builds `ti99.app` (1,364,688 bytes, SDK 0.6.3 link, blocks checked on the link map); `tools/dev.sh test` PASS.
- **Pictures** (`tests/ui/features_cores/ti99_shots.feature`, ue2emu on the app image, blank ROM stand-ins): F1, F5 core/video/audio/input, F8. `ux-specialist`: PASS, five minor
  findings (below). Lint: every leg green except what is red on integration (issue form was mine and is fixed; `slots`, `core_logos` diag, riscv toolchain absent locally).

### 5.2 Review of Rick's code

Verdict: sound as a first port; nothing blocking. Findings (fixed ones marked):
1. NOTICE: all 39 sha256 prefixes match the files; `artix7_hyperphy.v` is vendored although the sentence said board files are not (fixed in NOTICE: unused). `tms5200_crom.v` reads
   `tms5200_chirp_rom.hex`, not in the tree (harmless with `INCLUDE_VSP` 0; would break a build with the speech synthesiser).
2. Licence headers: the Mega99 files carry none (upstream: the repository's LGPL-3.0, kept in `rtl/src/LICENSE-Mega99.txt`); our `rtl/trx` files say "Written for this project" but carry
   no SPDX line. Fixed by D7: the SPDX line GPL-3.0-or-later is in the six files.
3. ROMs: none in the repository; names only; the app checks size and reads every image back. Registration of ROMs at the host (`romreq_table.inc`) was correct.
4. Things that did not fit 0.3: registration in the shared table (replaced), `.v` with ascending ranges and `>>>` (tool, above), no register constants block, hotkey map C64's, setting wording
   (T273). `layer2_ti99.v` is generated by `gen_layer2_ti99.py` from the 0.2.0 `layer2_vc20.v`; the contract check (247 ports) passes today; the generator is not re-run (it would need
   the old vc20 file) and is kept as the record of how the file was made.
5. Leftovers: `ti99_core.v` carries a diagnostic trap (PC leaves the console ROM; latched into the JTAG/frame words) and `ti99_pixw` a `dbgw` port: debugging code of the author's board run, harmless,
   costs LUTs (to be measured in the Vivado run). `sim/stub_mainboard.v` was used by nothing (deleted). `tb_regs.v` covers constants and reads only (no IRQ clear, no FB_BASE write).
6. Audio: `$signed(audio_out)` averaged over 656 clocks with `>>> 2`: whether the TMS9919's 16 bit output is signed or offset is not proven (board only, S9). Joysticks and keymap: untested by us.
7. Stale text fixed: the unreachable-memory message said "write-only"; an unused `must_match` parameter.

UX findings (minor, generic app, not TI-specific; Alex's decisions): the F8 ROMs row lists the five file names left-aligned where other status rows are right-aligned (a "5 of 5" badge?);
`CPU speed` values "Normal (3 MHz)" / "Fast" are unequal; the F3 Library entry exists for a core with no file types and no media (does it show an empty page?); Home repeats the core name and shows "280 x 240, scale 3"; at 480p the F8 ROMs row cuts the five names in the middle ("994a_rom_lb....a_grom1.u501"). Pictures at 480p, 720p and 1080p of F1, F5 (core, video, audio, input) and F8 were opened; nothing else found.

Review of the branch (2026-12-03, one review agent, no blocker): fixed - licence wording of the Mega99 files (no header), manual 11.22.4 and README hotkey text, stale `TRX_CORE` comment, unused stub, the hotkey unit checks every action bit. Left, named: benches do not cover the console ROM path through `ti99_win`, the clkgen `hold` input, IRQ clear / FB_BASE of `tb_regs`; `artix7_hyperphy.v` is read by the `rtl/src/*.v` glob though unused; `ti99_win.v` header text is long; a Verilog range with parameter bounds is read as descending (D8). `tests/rtl_check/test_rtl_check.py` is red on integration at c64scpu (16/71 now) and at the vc20 emit case (5 blocks, 18 properties, identical 16): the pipeline's `rtlchk` lint runs the file because this branch changes it, and went red at c64scpu (three attempts), so both expectations are re-measured in this branch (c64scpu 16/71, vc20 emit 5/18, identical 16); the whole file then passes to its end locally (86 PASS lines). The branch touches neither RTL.

The lane's render step (`RENDER_CORE=ti99`, step 9) went red in the first pipeline run with the floors copied from DDT (value changes 12, not 18) and with the shared hotkey-learn walk taking the section heading "Hotkeys" for the entry (this core's tab starts with it): floors measured, the walk takes the row that has a value (vc20, zx re-run green). `tests/coreapp/render/run.sh` with `RENDER_CORE=ti99`: 12057 checks, 0 failed.

### 5.3 Hand-over
(none: finished in one pass; open: Vivado run and the board, below)

### 5.4 Open for Alex
Q1 boot order (23 provisional, D9). Everything else of the first list is decided in D5-D10 (hotkeys, SPDX, the `rtl_check` edits, the generic UX points).

Generic findings for later (not T280's, nothing changed, D10): the F8 ROMs row lists the five file names left-aligned where other status rows are right-aligned (a "5 of 5" badge?); `CPU speed` values
"Normal (3 MHz)" / "Fast" are unequal; the F3 Library entry exists for a core with no file types and no media; Home repeats the core name and shows "280 x 240, scale 3".

### Board result, 2026-12-03 (Alex)
- Alex, translated: "Coleco and TI99 ok. Merge." The core starts; with the five MAME `ti99_4a` files the TI title screen ("TEXAS INSTRUMENTS HOME COMPUTER / READY-PRESS ANY KEY TO BEGIN / (c)1981") shows with the colour bars (Alex's photo). Pipeline run 47092160147 green.
- NOT checked on the board: TI BASIC, keyboard, joystick, sound sign (S9 partly). Left to the testers by Alex's merge decision (deliver fast); S9 stays open as a tester check.
- The manual section of this core is 11.22 (Coleco took 11.21 on integration first).
