# T280 — The TI-99/4A core lives in this repository: Rick's PR #102 is imported with his authorship and migrated to the 0.3 SDK app

**Status:** PROPOSED (2026-12-03).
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

## §4 Out

Not built, decided beforehand: cartridges (.rpk), disks (FDC DSR), tape, p-code card, TIPI, speech (Rick left them out of the build); a
TI-specific hotkey map (Rick's placeholder: the C64 one) beyond what the generic app has (Alex's decision, Q2). Sound and joystick behave as
Mega99 does; they are proven on the board only (S9).

## §5 Decisions taken while building

### 5.1 Build notes
(filled in while building)

### 5.2 Review of Rick's code
(filled in)

### 5.3 Hand-over
(filled in if the context runs out)
