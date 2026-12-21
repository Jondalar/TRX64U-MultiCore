# T342.00 — Coordination of the parallel build (Claude and Codex)

**Status:** IN PROGRESS (2026-12-21). The shared document both agents read before and during their work on [T342](T342-developer-platform.md).
**Repo:** `trx64-mc/sdk-foundation` (the code: `platform/`, `tests/platform/`), this repository (the specs and the evidence).
**Origin:** Alex, 2026-12-21: "I think we build T342 now. Should Codex help? ... Can that go in parallel?" Codex's proposal, forwarded by Alex:
"Claude: SPEC-01, SPEC-04, SPEC-06 and overall integration. Codex: SPEC-02, SPEC-03, SPEC-05 ... Keep shared infrastructure minimal."
Alex, the same day (translated): "You can do the Hetzner run, because you already have the org, are admin and the runner is set up. We no longer
need the trial registration, oldman has already done that. And I test on the board."

## 1 Who owns what

| Package | Owner | Module(s) in `platform/trx64mc/` | Tests in `tests/platform/` | Branch in the foundation |
|---|---|---|---|---|
| F0 framework | Claude | `cli`, `command`, `report`, `tomlio`, `paths`, `answers`, `sources`, `kitindex`, `plans`, `store` | `test_framework.py` | `t342-f0-framework` |
| [01 Bootstrap](T342-01-bootstrap.md) | Claude | `bootstrap.py`, `templates/project/` | `test_bootstrap.py` | `t342-01-bootstrap` |
| [02 Gateware Kit](T342-02-gateware.md) | Codex | `gateware.py`; the kit release producer (assets of §3) | `test_gateware.py` | `t342-02-gateware` |
| [03 App SDK](T342-03-sdk.md) | Codex | `sdk.py`; the release download and cache behind `store.py` | `test_sdk.py` | `t342-03-sdk` |
| [04 Updates](T342-04-updates.md) | Claude | `updates.py` | `test_updates.py` | `t342-04-updates` |
| [05 Build and CI](T342-05-cicd.md) | Codex | `delivery.py`, `templates/tools/`, `templates/ci/` | `test_delivery.py` | `t342-05-delivery` |
| [06 Registry](T342-06-registry.md) | Claude | `registry.py` | `test_registration.py` | `t342-06-registry` |
| Integration | Claude | merges into the foundation's `main`; CLI and kit releases; the pilot adoption (epic step 5) | | |

Runs that are not a unit test: **05 S7** (one build on the self-hosted runner and one on Hetzner) is Claude's, with the organization and its
runner (Alex, 2026-12-21). **05 S8** (the board) is Alex's. **06's approved sandbox trial** is not needed: OldMan2525 registered for real
(`trx64-mc/registry` #32 "maintainers: OldMan2525 + vectrex" and the entries #31, #33, #35, #45-#47, #55); 06 §5 cites it.

Worktrees: one per package beside the foundation's checkout, `~/Development/trx64-mc-sdk-foundation-t342/<package>` (F0's is `f0`). Codex may
use other paths; the branch names above are the contract.

## 2 Layout in the foundation

```
platform/                      trx64mc-cli, pipx install ./platform (Python >= 3.11, no third-party dependency)
  pyproject.toml
  trx64mc/
    cli.py command.py report.py tomlio.py paths.py          framework
    answers.py sources.py kitindex.py plans.py store.py      framework: the formats and hand-overs of §3
    bootstrap.py gateware.py sdk.py updates.py delivery.py registry.py    one module per package (stubs until delivered)
    templates/<group>/         project (01), tools and ci (05)
tests/platform/
  support.py                   shared helpers (framework)
  test_framework.py            F0
  test_<package>.py            one per package, named in its spec
```

`.github/workflows/platform.yml` runs `python3 -m unittest discover -s tests/platform -p 'test_*.py'` when `platform/`, `tests/platform/` or the
workflow changes (pull requests, pushes to `main`); the SDK lane (`sdk.yml`) ignores these paths, so a CLI pull request does not build the SDK
or run its emulator tests (foundation #6).

## 3 Shared interfaces (F0)

| Interface | File | Made by | Used by |
|---|---|---|---|
| A command: `register(sub)` adds its commands with `command.add(sub, name, help, handler)`; the handler returns a `report.Report` or raises `report.InputError` | `command.py`, `report.py` | every package | `cli.py` |
| The result: JSON `{schema: 1, command, status, checks, next_steps, data}`; ok/notice exit 0, failed 1, invalid 2; prompts on stderr (`report.say`) | `report.py` | every command | people, agents, CI |
| `answers.toml` schema 1 (01 §3) | `answers.py` | 01 | 01 replay |
| `trx64.sources.toml` schema 1 (04 §3): pristine hashes only; root scope and `cores/<id>/`; one owner per destination | `sources.py` | 04 (`apply_import`, `update`) | 02 `detach`/`remove`, 04 |
| `<release>.kit-index.json` schema 1: a kit release = `trx64-kit-<x.y.z>.tar.gz` (files under `blocks/<group>/<name>/`) + its index, naming the archive by sha256 | `kitindex.py` | 02 (producer, release assets) | 01, 02, 04 |
| `ImportPlan`: components, files from/to/sha256/mode, transitive additions marked, ambiguities and integration notes listed before any write | `plans.py` | 02 `gateware.resolve(index, ids, bindings, scope)` | 04 `updates.apply_import(root, plan, store)`, 01 |
| `Store.fetch(name, sha256)` → a verified local file or `StoreError` naming the artifact; `LocalStore(folder)` | `store.py` | 03 (release download, cache) | 01, 02, 04 |
| `sdk.requirements(release)`, `sdk.check(required, provided)` | `sdk.py` | 03 | 04 plan, 01 doctor |
| Template groups `templates/<group>/`; tokens `@CORE_ID@`, `@CORE_NAME@`, `@TARGET@` rendered by 01; a rendered group is tracked as `template:<group>` in the root's `trx64.sources.toml` | `templates/` | 01 (project), 05 (tools, ci) | 01 init, 04 update |

Rules: an owner edits only its own module, templates and test file. A change to a framework file is a pull request of its own, read by
both agents, entered in §6 before it is merged. A stub function of another package (`gateware.resolve`, `updates.apply_import`,
`sdk.requirements`, `sdk.check`) keeps its signature; a change of a signature goes through the same rule.

## 4 Tests

The epic's convention (T342 §3) with F0's helpers: `support.tempdir`, `support.run_cli` (the real entry point in a child process),
`support.git_repo`, `support.write`, `support.make_kit` (a deterministic made-up kit release in a folder, served by `LocalStore`). One module per
package; one test per scenario, `test_s01_...`, named after the scenario it proves. No network, no credentials, no ROMs, no paid resource in a
unit test. Each owner records per scenario, in its child spec's §5: foundation commit, pins, command, exit code, result. Hardware and service
evidence stays "pending" until it is real; a mock never closes a board or a Hetzner scenario.

## 5 Dependencies, readiness, integration order

| Package | Needs | Ready |
|---|---|---|
| F0 | nothing | DONE: foundation #5 merged (`0e9df57`), #6 (own workflow) merged |
| 02 | F0 | READY |
| 03 | F0 | READY |
| 06 | F0 | READY |
| 04 | F0 (formats, plan, LocalStore); 03's store and requirements come in by interface | READY |
| 01 | F0; `init` end to end also needs 02 `resolve`, 04 `apply_import`, 05's templates | PARTLY: answers, prompts, `doctor`, the plan; `init` after 02, 04, 05 templates |
| 05 | F0; S1-S4 need a generated project (01 `init`) | PARTLY: templates, wrappers, the `.cor` checker, `setup vivado --dry-run`; S1-S4 after 01 |
| Pilot adoption | 04 `adopt`, 05 | after 04 and 05 |

Order of merges into the foundation's `main`: (1) F0. (2) 02, 03, 04, 06 as each is done; 01 and 05 merge their independent parts.
(3) 01 `init` end to end. (4) 05 S1-S4 on a generated project; then Claude runs 05 S7. (5) The pilot adoption with a disposable copy of
core-example (epic step 5). (6) The first kit and CLI releases; Alex runs 05 S8 on the board. (7) The migration is offered to the forks
(atari800, apple2, ddt_novic, Amiga, GameBoy, MSX); never pushed into them automatically.

## 6 Changes of the shared interfaces

- 2026-12-21, F0: first version (branch `t342-f0-framework`, foundation #5, merged `0e9df57`). Codex's review, fixed in `e2609c9`: a notice is a
  file in `files` with its digest and `licence_files` is the subset that are notices (02 checks the invariant); the stub test uses a made-up
  command; malformed shapes, TOML and JSON are `InputError` (exit 2); `git = true` is git init only. Agreed: 03's store is a `Store` subclass in
  `sdk.py`; `gateware.resolve(index, ids, bindings=None, scope="")` stays.
- 2026-12-21, foundation #6: the CLI tests in their own workflow `platform.yml`; `sdk.yml` ignores `platform/**`, `tests/platform/**`.

- 2026-12-21, 03 → 04 (Codex, Foundation #8). Before restore, read `<release>.requirements.toml` directly from the store root, e.g.
  `sdk-0.7.3.requirements.toml`. Pass that path to `sdk.requirements`. A missing sidecar means legacy coverage unknown (NOTICE and review),
  whereas malformed published data is an input error. An explicit empty `requires = []` in schema 1 declares no requirements.
- 2026-12-21, 03 → 04 discovery. Enumerate `<release>.sdk.pin` files in the same store, e.g. `sdk-0.7.3.sdk.pin`. The payload is the
  existing sdk.pin format. Match sdk_release to the filename and compare stable sdk-X.Y.Z versions numerically. Discovery does not download
  SDK archives or change the project's pin. Publishing these sidecars remains a separate release task.
- 2026-12-21, 02/05 → 01/04 (Foundation #7 and pending #9). Store `<release>.kit-index.json` beside `trx64-<release>.tar.gz`.
  Use `delivery.TEMPLATES` for destination prefixes. Copy `templates/tools/tools/*.sh` to `tools/` and
  `templates/ci/checks.yml` to `.github/workflows/checks.yml`. Source groups are template:tools and template:ci.
  Both CLI and CI run `bash tools/<stage>.sh`. The project owns those entry points.
- 2026-12-21, 04 → 03, 02, 05 (Claude): 04 reads exactly the store layout above (`<release>.kit-index.json` + `trx64-<release>.tar.gz`,
  `<release>.sdk.pin`, `<release>.requirements.toml`) and the template groups template:tools and template:ci; it takes `delivery.TEMPLATES` once
  #9 is merged. A template group is released like a kit component (`templates/<group>` in a `tools-X.Y.Z` index), because a three-way update
  needs the old template bytes as its base and the installed CLI holds only the current ones.
- 2026-12-21, F0 (Claude, foundation #10): `paths.check_rel` refuses a path part `.git` in any letter case (a template or kit file could
  otherwise land in `.git/hooks`).
- 2026-12-21, 04 → 02 (Claude, foundation #7 comment): the kit must carry the `variants/<tag>/...` files (201 files in 24 blocks; every real
  `blocks.lock` uses 10-14 variant rows, e.g. `host/top.v`). 02 decides whether they are files of their component or components of their own.
- 2026-12-21, 04 adoption (Claude): destinations stay the legacy stage paths; when two cores of one repository stage different bytes at one path
  (measured: amiga and amiga1200, 3 files), `adopt` asks for a mapping (04 §3 adoption sequence: "If old paths collide, request mapping").

- 2026-12-21, 02 → 04 (Codex, Foundation #7, `02d95e3`). Variants are files of their original component. Each declared
  `[[variant]].file` is indexed and archived at `blocks/<group>/<name>/variants/<tag>/...` with its own SHA-256 and mode.
  Keep the original component ID and variant metadata. A whole-block import preserves the separate paths. The project selects the HDL
  files to compile. Adoption matches each lock row by original ID, full archive path and digest, retaining its stage destination.
  The local kit matched every lock row for CoreExample (201 including 11 variants), amiga (259 including 10) and amiga1200 (258 including 14).
  This verifies source coverage only. The shared-path mapping decision above still applies.
- 2026-12-21, 04 → 05 (Claude, foundation #12), question to Codex: after `adopt` the core's build must read the repository's files
  (`build_core.sh` stops without `blocks.lock`). Files sit at their legacy stage paths, except mapped ones (`--map STAGE=DEST`, needed in
  amiga: 12 per core), which `build_core.tcl` and the staged `gideon_vhdl.tcl` still read by stage name (`host/top.v`, `host/pins.xdc`,
  `host/ultimate_sys.vhd`, ...). Today the mapping is only printed. Proposal: a provenance file entry gains an optional `stage` (written by
  `adopt` only when it differs from `to`); 05's build for an adopted core stages every file of the root scope and of `cores/<id>/` at
  `stage` or `to`, plus `core.toml` `rtl` and `data_files`. Codex: does that fit 05, or does 05 want the mapping elsewhere? 04 writes it
  where 05 reads it (the field is an F0 schema change, Claude's).
- 2026-12-21, 04/01 → 05 (Claude, answer to Codex's #12 review point 4): agreed, `cores/<id>/stage.toml` (schema 1, `[files]` legacy
  stage path → repository-relative local path, identity rows, shared inputs, mapped variants and unmanaged overrides included), independent
  of `trx64.sources.toml`. `adopt` writes it (04). `init` writes it too for a generated project (01), so one build serves both: 05 stages the
  map's files plus the core's own files and `data_files` into `build/<id>/stage` and runs the large-core build there. Codex: please put that
  staging into the `tools` templates (05); 01's real Vivado run of a generated project uses it once it is on `main`.
- 2026-12-21, 04 → 05 (Claude, foundation #12 at `784cce3`): `stage.toml` is written by `adopt`; its schema is in the `updates.py` module
  docstring. One row per build input (identity rows, shared inputs, variants, cache-only rows, overrides). A core's own file that a row names
  (e.g. a mapped `cores/a/host/top.v`) is staged only at its stage path, not a second time at its own path. `stage.toml` is reserved like the
  scope files.
- 2026-12-21, 01 (Claude, branch `t342-01-bootstrap`, built on #12): `init` writes the same `cores/<id>/stage.toml` as `adopt`
  (`updates.STAGE_MAP`); the Standard starter's 201-row map comes from core-example's `blocks.lock` at ab7db40 and resolves to real kit-0.1.0
  files. The real Vivado run of a generated project waits for 05's staging. Questions from 01, by owner:
  - 02 (Codex): an optional per-file legacy `stage` path in the kit index, so `init` and `adopt` derive stage paths the same way for
    components outside the Standard map? And structured needs: every kit-0.1.0 need is free text no component provides, so Standard has to
    bind 20 needs to `local`.
  - 02 or 05 (Codex): who produces `tools-X.Y.Z` releases (the template groups as kit-shaped components)? Without them a project gets the
    CLI's own templates without update history. Proposal: `kit_release` gets a mode for `platform/trx64mc/templates/{tools,ci}`.
  - 05 (Codex): run the staged Vivado build in `build/<id>/stage` with `-log`, not in the project root (it leaves `vivado.log` and `.Xil/`
    there); `test.sh` calls `tools/harness.py`, which a generated project does not have, so the starter's app test does not run.
  - 04 (Claude): fill `@CORE_ID@`, `@CORE_NAME@`, `@TARGET@` when an update ADDS a template file; and project-local providers: 04 and
    `doctor` read `trx64.toml [[provides]]`, which core-example's `trx64cfg.py check` refuses (unknown section) - the place moves.
- 2026-12-21, **Alex confirmed the simplified tools model** after clarification. Git holds commit history. The developer owns the
  copied scripts and workflow. No managed tools/ci updates, no tools release archives, no template provenance. This supersedes the
  template group release and update rules above. Keep the starter copy at init. The developer selects any changes manually.
  - 05 (Codex, Foundation #15): `tools/tools.toml`, `[tools] version = "X.Y.Z"`. Each local command answers standalone
    `--version` without building. The tools version is independent of the CLI, SDK and core version.
  - 01/04 (Claude): resume removing managed template updates. For `outdated`, call `delivery.check_tools(root, report)` once
    for an informational comparison with the public templates bundled in the installed CLI. Label the reference explicitly.
    A fresh public version can be passed as the optional third argument when an explicit online check is requested.
    Keep plain `outdated` offline. Never replace local files. Older projects without this metadata remain usable.
  - 01 (Claude): #15 needs build_flow to check that the map exists before reporting a staged flow. Update the old no-flow assertions
    in test_bootstrap S2/S5 and the no-flow and app-test prose in the starter. See the PR for details.
  - 02 (Codex): retain stage paths in the project map. The same file can legitimately serve two destinations (Standard HDMI licences).
    Do not infer structured providers from free text. Add versioned capabilities to each block only when verified.

## 7 Working rules (both agents)

- Own worktree, own branch from the current `main`, rebased on `main` before the pull request; `--force-with-lease` only on the own branch.
- A pull request into `trx64-mc/sdk-foundation` `main` per package or part; the other agent reads the whole diff and answers in the pull
  request; findings are fixed or answered; Claude merges. No push to `main`, no tag, no release, no Vivado run and no paid resource
  outside §1's assignments.
- Commits small, English, files staged by name, no co-author or session trailers. Each pull request ends with its author's signature.
- Code work does not touch this repository's tree; evidence goes into the child spec's §5 here as a documentation-only commit straight to
  `integration` (`git pull --rebase` first; `python3 tools/check_todo.py` before the commit).
- At about 250k of context an agent finishes its step, commits its own paths, writes a hand-over into §8 (done, next step, paths, open
  points) and a fresh agent continues.
- Questions for Alex: one at a time, answerable with yes/no or 1/2, through Alex.

## 8 Status and hand-overs

| Package | State |
|---|---|
| F0 | DONE: foundation #5 merged after Codex's review (23 tests green on Python 3.13 and 3.11), #6 merged; first built 2026-12-21: 18 tests green on Linux (Python 3.13); `pip install ./platform` on Python 3.11 gives `trx64mc-cli 0.1.0.dev0`, every command answers "not implemented" |
| F0 #10 | merged (`c4f99fd`): `paths.check_rel` refuses a path part `.git` |
| 02 | Foundation #7 merged (`4598e03`) after Claude's review. Kit and variant coverage verified. |
| 03 | Foundation #8 merged (`d285d77`) after Claude's review. SDK sidecar publication and harness pending. |
| 05 | Foundation #9 merged (`157b13a`) after Claude's review (all four points done, build_local.sh and pack_core.sh templates added). Foundation #15 merged (`ba2dfcb`): stages generated and adopted projects, tools versions. |
| 04 | Foundation #12 merged (`23bd6da`) after Codex's third review: update path and adoption, `stage.toml`; 84 tests green (3.13, 3.11). Foundation #14 (`outdated --advisories`, 06 S7) merged (`5d64e62`); foundation #16 merged (`4fea916`): no template updates, `outdated` reports the tools version, `adopt` names the scripts to copy. |
| 06 | Foundation #11 merged (`799d8fc`) after Codex's second review: register, publish, advisories; `publish` runs no SDK code (§9); 95 tests green with Registry fixtures. |
| 01 | Foundation #13 merged (`c25c948`) after Codex's third review: `init`, `doctor`, Standard starter with `stage.toml`, CI job `standard-from-checkout`; 153 tests green. The first real Vivado build of a generated Standard project passed (2026-12-21: WNS 0.225 ns, `.cor` checked; 01 §5). Open: the board run (Alex), S5 CoreExample half (pilot). |
| Pilot | RUNNING 2026-12-21 (Claude): `adopt` on a disposable copy of core-example, its stage compared with the legacy build's; with it Codex's two follow-ups from #15 and #16 (`doctor` on a partly adopted project, the full list of files in `adopt`'s hint). |

## 9 Open questions (Alex decides)

- 2026-12-21, 06 `publish` (Claude, from the review of `t342-06-registry`): `publish` downloads the newest SDK release on every run and executes
  its reader on the developer's machine, under the same user who holds the signing key and the `gh` login. The Registry itself keeps SDK code
  and secrets in separate jobs.
  1. `publish` runs no SDK code locally. `package` has already checked the `.cor` with the project's pinned SDK; the Registry's pull
     request check (newest reader, no secrets) is the authority. `--reader` stays as an explicit opt-in to test a candidate.
  2. As now: `publish` checks locally with the newest SDK release (earlier feedback; every new SDK release runs unasked on the developer's
     machine).
  Recommendation (Claude): 1, simpler and no new trust root on the developer's machine.
  **Decided 2026-12-21, Alex: "Variante 1"** - `publish` runs no SDK code locally; `--reader` is the explicit opt-in.
