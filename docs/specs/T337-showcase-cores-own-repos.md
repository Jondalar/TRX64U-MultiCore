# T337 — The showcase cores live in repositories of their own, grouped by family, made from core-example

**Status:** IN PROGRESS (2026-12-21).
**Repo:** four new repositories in `trx64-mc`: `sinclair` (cores `zx`, `zxnext`), `nintendo` (cores `nes`, `snes`), `cpc`, `neogeo`;
`trx64-mc/sdk-foundation` (shared gateware as building blocks); TRX64U-MultiCore (the cores leave the matrix, the package and the tree); the
builder repository; the registry.
**Number:** T337.
**Origin:** Alex, 2026-12-21 (translated): "The rest grouped as makes sense?"; on the proposal (sinclair: zx, zxnext; nintendo: nes, snes; cpc;
neogeo): "Yes". "OK, write the specs, all of it 0.3.7 too."
**Depends on:** T334 (the blocks pin, T336 D5), T336 (the same way; its answers to Q1-Q3 apply here), T329, T334 D2.
**Milestone:** M3. Release label 0.3.7.

---

## §1 The problem

After T336 MultiCore still builds six showcase cores (cpc, neogeo, nes, snes, zx, zxnext) beside diag. They follow the same move, with the
registry state `experimental` (MultiCore's tenor: the Commodore machines are maintained, the rest is showcase).

Read from the tree, 2026-12-21:

| Core | App tests | Emulator features | Gateware read from outside its folder |
|---|---|---|---|
| zx | 17 files | 0 | `cores/common/drive_*` |
| zxnext | 14 files | 0 | `cores/zx` (rtl, shared, gen), `cores/amiga1200/sd`, `cores/common/drive_*` |
| nes | 30 files | 2 | `cores/common/drive_*` |
| snes | 15 files | 1 | `cores/common/drive_*` |
| cpc | 20 files | 1 | `cores/zx/shared/zxcpc_keyeng.v`, `cores/zx/trx/zx_keys.v`, `cores/common/drive_*` |
| neogeo | 17 files | 2 | `cores/common` |

Two reads cross the groups: zxnext reads amiga1200's SD module (`cores/amiga1200/sd`), and cpc reads zx's key engine. In the foundation both sit
inside machine blocks (`reference-machines/amiga-a1200`, `reference-machines/zx-spectrum`), not as blocks of their own.

The parts:
- **P1** One repository per group, made from core-example.
- **P2** Each core builds flat there and meets timing, with shared gateware from the foundation; the two cross-group pieces become blocks of their own.
- **P3** Each core's app, tests and emulator features move with it and run in its pipeline.
- **P4** The cores are installable from the registry with the state `experimental`.
- **P5** Each core runs on the board from its new repository as from the 0.3.6 package.
- **P6** MultiCore stops building and packing them, then drops their code.
- **P7** Builder rows and registry credentials per repository.

## §2 Scenarios — what proves it is solved

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P1 | `trx64-mc/sinclair`, `nintendo`, `cpc`, `neogeo` exist, made with `tools/new_core.py`; `trx64.toml` names their cores; lint green. | the repository's lint | GitHub |
| S2 | P2 | Each core's flat bitstream builds, WNS >= 0, the entry holds `<id>.bit`, `wns.txt`, the reports. | `wns.txt` | builder |
| S3 | P2 | The foundation holds the SD module and the ZX/CPC key engine as blocks of their own (`used_by` names both readers); no repository carries a copy of a foundation block. | `tools/blocks.py check`; the repositories' lint | GitHub |
| S4 | P3 | Every unit of each core's `units.sh` and its emulator features run in the repository's pipeline; the counts equal MultiCore's on the day of the move. | the run's unit lines | GitHub |
| S5 | P4 | A tag publishes the registry entry; the index lists each core with `state = "experimental"`. | the index | registry CI |
| S6 | P5 | On the board each core installs from F5, starts from the boot menu, shows its picture and sound and loads one medium (ZX: a `.tap`; Next: an SD image; NES: a `.nes`; SNES: a `.sfc`; CPC: a `.dsk`; Neo Geo: a `.neo`). | board card | board (Alex) |
| S7 | P6 | MultiCore: `pipeline = false`, then the package carries none of their `.cor`; then `cores/<id>`, profiles and features leave the tree; lint, plan, apptests, package green. | the branch's run | MultiCore CI |
| S8 | P7 | A push with a missing key builds on the builder; a tag publishes without a hand step. | statuses, the publisher's PR | builder, registry |

## §3 Decision

- **D1 (Alex, 2026-12-21).** The grouping above, release 0.3.7.
- **D2 (coordinator).** Names `trx64-mc/sinclair`, `trx64-mc/nintendo`, `trx64-mc/cpc`, `trx64-mc/neogeo`; made as T336 D2; state `experimental`.
- **D3 (Alex, "no redundancy").** As T336 D3. The SD module and the ZX/CPC key engine are cut out of their machine blocks into blocks of their own
  before the move (a foundation pull request), so that two repositories read one block.

## §4 Out

- The order after T336: these move once the Commodore and Amiga repositories run.
- diag stays (T336 D1). The DDT cores: T338.

## §5 Decisions taken while building

- D4 (coordinator, 2026-12-21): the same way as T336 D13, D14; so no blocks are cut out of the machine blocks first (D3, S3): `zxnext`'s SD module and `cpc`'s key engine and Z80 are
  files of their repository, at the paths MultiCore has them.
- `sinclair`, `nintendo`, `cpc`, `neogeo`: public, the check of the move as T336, lint and app tests green (2026-12-21); the bitstreams queue.
- S7, 2026-12-22: the trees of `zx`, `zxnext`, `cpc`, `neogeo`, `nes` and `snes` leave `cores/` on the branch `t336-s9-clean` together with the T336 cores (T336 §5, S9); their repositories carry the code.
