# T281 — The ColecoVision core lives in this repository with its own SDK app: a game runs with joystick, keypad and sound

**Status:** PROPOSED (2026-12-03).
**Repo:** TRX64U-MultiCore: `cores/coleco` (gateware from PR #209, app in `cores/coleco/app`), tools, CI lists, docs.
**Number:** T281.
**Origin:** Alex, 2026-12-03, translated: "PRs 102, 209 and 210 must come from Rick to us. Look at them, make a plan, a short review, then implement. The
code shall live FIRMLY with us, no longer at Rick's." Issue #207, PR #209 (OldMan2525, draft, gateware only; hardware-tested at host 0.2.0 from his
repository coleco-trx64u v0.2.0, build 36dfab2a).
**Depends on:** T239.3 / T239.5 (SDK app, lanes), T281 does not touch the SDK, the host or the contract.
**Milestone:** M3.

Open (one line, as in the TODO table): PROPOSED 12-03 (#207, #209): gateware merged on core-coleco, app migration and pictures in work; board and order open

---

## §1 The problem

Rick (OldMan2525) ported the ColecoVision (and SG-1000) from MiSTer-devel ColecoVision_MiSTer (084cf4c) to a DFX layer-2 core and tested it on the board
at host 0.2.0. PR #209 brings the gateware (`cores/coleco/**`, LICENSING.md and PROVENANCE.md rows, `host/layers.txt`); it is "additions only". The
application side of 0.2.0 (a C++ descriptor in the shared core app) cannot be merged: 0.3 moved every core into its own SDK app and emptied the shared
table. The old descriptor sits unwired in `cores/coleco/app/lib/`. The code is to live here, not in Rick's repository.

- P1 The gateware must be in the tree, build and route against the current host and contract, and be a lane of the matrix.
- P2 Its simulation benches must run in the pipeline (`ci/sims.*`).
- P3 The application must be an own SDK app: `sdk.toml`, `desc.toml`, `gateware.toml`, tests from TOML; nothing per-core in `coreapp/` or `uicore/` (D24).
- P4 The BIOS (8 KB, never in the repository) must come from the user's stick through the generic ROM path, with its row in the host's ROM table.
- P5 Cartridges (.col .rom .bin up to 64 KB with MegaCart paging, .sg SG-1000) must load, eject and survive the stored mounts.
- P6 Licences and provenance: no ROM or BIOS in the tree or the package; the rows and the NOTICE files are right.
- P7 The menus must look like the other cores' (UX review on ue2emu pictures); the logo and the release notes, CORES.md and the manual have the core.
- P8 A game runs on the board with joystick, keypad and sound (Alex, by hand).

## §2 Scenarios

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P1 | `core.toml` is read by `core_toml.py --check`; `check_layer2_pins.py` passes; Vivado builds and routes `coleco` against the cached host with WNS >= 0 | lint legs; matrix job bitstream (log line `=== core coleco: WNS`) | CI |
| S2 | P2 | the two benches of `cores/coleco/sim` (boot to a VDP picture, pad) pass in the pipeline | `ci/sims.txt` lines `coleco_boot`, `coleco_pad` | CI sims (integration) |
| S3 | P3 | the lane `coleco large|dfx` is listed by `core_toml.py lanes`; the app links from the SDK; the units named by `tests` in `sdk.toml` pass; `check_d24.py` green; `rtl_check` passes against the RTL | matrix steps 1-13, `tools/dev.sh test --branch core-coleco` | CI, local |
| S4 | P4 | the BIOS role is in `desc.toml` with the generic put operation; its row is in `romreq_table.inc` (unit `coleco_romreq`); a wrong-size file is refused | unit tests | local, CI |
| S5 | P5 | a cartridge image through the file action loads, the slot shows it, eject clears it, a stored mount comes back; SG-1000 and MegaCart header rules as in the 0.2.0 code | unit `coleco` against a model of the register block and the aperture | local, CI |
| S6 | P6 | `tools/check_no_roms.sh`, `check_public_tree.py`, `check_no_rom.py` green; PROVENANCE and LICENSING rows present; `.cor` carries no BIOS | lint | CI |
| S7 | P7 | pictures of the menus (Home, F5 Input and Settings, Library, ROM missing, cartridge mounted) from ue2emu, PASS by the `ux-specialist` | `tests/ui` with a coleco profile | local |
| S8 | P8 | a game runs with joystick, keypad and sound | by hand on the board (Alex), the .cor from the matrix | board |

## §3 Decisions (taken as engineer, to be confirmed by Alex where marked)

D1 Import: PR #209's commit is merged into branch `core-coleco`, so Rick's authorship (his repository's commit) stays in the history.
D2 `order`: provisional 22 after the existing cores (Alex decides the boot menu position; Q1).
D3 `experimental = true` stays (Rick's PR gives none the other way).
D4 The app is built like `cores/apple2/app` (a DFX core with a ROM and a file-loaded cartridge, no drive): the descriptor's tables move into `desc.toml`,
the code that stays (init, release, BIOS and cartridge operations, the three mount-slot functions) is `lib/coleco.cc`.

## §4 Out

Nothing deliberately out yet. Open points for Alex are in §5 and in the report.

## §5 Decisions taken while building / build notes

(filled while building)
