# T341 — A core's own repository runs every app test of the core with the foundation's harness, as MultiCore runs them, without a copy of it

**Status:** IN PROGRESS (2026-12-21: Q1 decided, built in core-example).
**Repo:** trx64-mc/core-example (`ci/lint.sh`, `tools/`, the seeds and `docs/upstream/`), so every repository made from it; trx64-mc/sdk-foundation
(the harness, unchanged unless a question below says otherwise); TRX64U-MultiCore only for the count it is compared with.
**Number:** T341 (registry: `TODO.md`).
**Origin:** Alex, 2026-12-21 (translated): "then write the spec, refinement and build", for T336 D6 ("Then 1": one harness for all, from the
foundation with the SDK pin; each core's repository carries only its own test list).
**Depends on:** T336 D3, D6; T334 D6 (the blocks pin: how a repository fetches from a pinned foundation commit); SDK 0.7.2.
**Milestone:** M3 (0.3.7, before the first move of T336).

---

## §1 The problem

- **P1 A core's repository cannot run the app tests of a real core.** core-example's lint builds each `cores/<id>/app/tests/test_*.cc`
  alone with the core's `app/lib` (`ci/lint.sh` core step). A moved core's tests are written for MultiCore's harness
  `tests/coreapp/run.sh`: amiga has 85 `amigaapp run|control` lines in `cores/amiga/app/tests/units.sh`, a register model, goldens and a
  render build (lane step 9, `tests/coreapp/render/run.sh RENDER_CORE=amiga`). The harness compiles them with the base's sources
  (`coreapp/src`, `uicore`, `host/app/lib`), the fakes, the generated host tables (`tests/hostgen.sh`) and the unit cache (`tests/ctlcache.sh`).
- **P2 No copy (T336 D3, D6).** The harness and the base's sources come from the foundation, at the commit the pinned SDK was built from
  (`sdk.pin` `source_commit`), so a test compiles the same base the board app links. A new base file reaches every core with the next pin move.
- **P3 The same coverage as MultiCore (T336 S4).** On the day of a move the repository runs every unit of the core's `units.sh` and its render
  cases, the same number MultiCore runs for that core; a red unit makes the run red.
- **P4 A core without `units.sh` keeps today's path** (example, atari800, apple2, ddt_novic, the GameBoy and MSX forks).

## §2 Scenarios — what proves it is solved

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P1, P2 | A made-up core with a `units.sh` of two units (one built as its app, one with a golden) in a made-up repository: `ci/lint.sh core:<id>` fetches the foundation at the SDK pin's `source_commit`, runs both units, one PASS line each. | `tests/tools/test_harness.py` (made-up foundation and repository trees, T-feedback "test data made up") | Mac, core-example CI |
| S2 | P3 | One of the two units fails: lint is red and names the unit. | the same test | Mac, core-example CI |
| S3 | P2 | The pin moves to a foundation commit whose harness file changed: the next run uses the new file; no harness file is tracked in the repository (`tools/check_no_copies.py` is red for a byte copy of a foundation `tests/` file). | the same test, `tests/tools/test_blocks_pin.py` | Mac, core-example CI |
| S4 | P4 | `ci/lint.sh core:example` takes today's path: `test_example: ok`. | the lint run | core-example CI |
| S5 | P3 | The first moved repository (T336, amiga): the run's unit lines for amiga and amiga1200 count as many units as `CA_GROUP=amiga` and `CA_GROUP=amiga1200 tests/coreapp/run.sh` in MultiCore on the day of the move, and the render cases of both run. | the run's lines against MultiCore's | GitHub (trx64-mc/amiga), builder |

## §3 Decision

Proposed by the coordinator, to be refined with Alex (open questions below, one at a time):

- **D1 The source.** The foundation at `sdk.pin`'s `source_commit`, fetched as `tools/blocks_pin.py fetch` fetches the blocks (the commit's
  tarball, cached by commit, unpacked with `filter="data"`), the folders the harness reads: `tests/`, `coreapp/`, `uicore/`, `host/`, `app/`,
  `tools/`, `vendor/` (LVGL for the render build, 28 MB).
- **D2 The stage.** A build folder made of that tree with the repository's `cores/<id>/` laid over it; there `CA_GROUP=<id>
  tests/coreapp/run.sh` runs the core's units (its `units.sh`, sourced by the harness as in MultiCore; the core's test files win, `CORE_TESTS`),
  and `RENDER_CORE=<id> tests/coreapp/render/run.sh` its render cases when its `sdk.toml` says `render = true`.
- **D3 The cache.** The harness's unit cache (`tests/ctlcache.sh`) lives in the repository's Actions cache, keyed by the source commit: an
  unchanged unit is "cached PASS".

- **D4 (Alex, 2026-12-21, translated), where (Q1).** On "(1) in lint, every push, before the bitstream; (2) a step of the core job after the app
  build, by the TOML B's steps": "1 is on the GitHub hosts though? Because I don't want that locally on the Mac" (yes: the lint job runs on
  `ubuntu-latest` in the image `trx64u-build`), then "Then 1". The core's tests run in `ci/lint.sh core:<id>`, one run of its group, on
  GitHub's runners; nothing of it on the Mac or the builder. The lint job's time limit (20 min) is set from the first measured run.

- **D5 (coordinator), the tier.** On a branch or pull request `TEST_TIER=fast` (the flash and persistence controls are left out), on `main` and
  tags every control runs, as MultiCore runs them on integration only.

Open questions:
- **Q1** Decided: D4.

## §4 Out

(decided with Alex during the refinement)

## §5 Decisions taken while building

- 2026-12-21, core-example branch `harness`: `tools/harness.py` (fetch, has, run), `ci/lint.sh core:<id>` (a core with `units.sh` through the
  harness; the board-flags check of `app/lib` for every core), the lint job caches `build/foundation` and `build/harness-cache`,
  `tools/check_no_copies.py` also over the harness and base files, `tests/tools/test_harness.py` (S1-S4 and the archive path, made-up data),
  `docs/upstream/core-guide.md` "App tests", `updates.md`.
- 2026-12-21, a preview of S5 on the builder (the CI image `trx64u-build`, 4 CPUs): a copy of core-example with MultiCore's `cores/amiga` and
  `cores/amiga1200` (integration of that day): the harness ran 43 and 26 test programs, the same as `CA_GROUP=amiga` / `amiga1200
  tests/coreapp/run.sh` in MultiCore (43, 26, fast tier), and both render builds PASS; cold 251 s and 169 s. Two faults found on the way:
  - Python 3.10.12 (the image's) refuses the foundation's relative links `host-app/software/<x> -> ../../vendor/gideon/software/<x>` under the
    tarfile "data" filter (it resolves them from the wrong folder): `harness.py` makes the links itself, checked the same way.
  - The foundation's `tests/coreapp/gen_bundle.py` packed every `cores/*/app/desc.toml` without the TOML B's libraries, so a core that names
    its hooks library (`cores/example`, in every repository made from core-example) stopped the harness. Fixed in the foundation: SDK 0.7.3
    (`768606e`).
- 2026-12-21, review (one agent, the whole diff): the archive's links were checked by name only, so a link under an earlier link could
  point out of the cache. Now each link is checked on the disk (no folder on its way is a link, its resolved target is inside the tree), the
  archive must have one folder at its top, the leave filter reads normalised names, and the cache keeps only the trees of the current pins.
  `test_harness.py` 24 checks, green on the Mac and in the CI image (Python 3.10.12).
- 2026-12-21, core-example PR #31 merged (`ab7db40`): every check green; lint `tree` ran `test_harness: green` and `check_no_copies: green`,
  lint `core:example` took today's path (`test_example` ok, S4). sdk.pin is sdk-0.7.3 there (`4ba3d06`, the first pin push of the release
  workflow since the organisation's `REGISTRY_APP_ID` is set).
- Evidence by scenario: S1, S2, S3 `tests/tools/test_harness.py` (made-up foundation and repository) in lint `tree`; S4 the lint run of PR #31;
  S5 the preview above (43 and 26 units, render PASS) - its proof of record is the first lint run of the amiga repository (T336 move).
- Seen, not part of this spec: core-example tracks `tests/coreapp/emu/core_round.sh`, a byte copy of the foundation's (kept by
  `tools/sync_from_multicore.py`, run with core-example's own `ci/lib.sh`); `check_no_copies` leaves `tests/coreapp/emu/` out. To be decided
  with Alex.
