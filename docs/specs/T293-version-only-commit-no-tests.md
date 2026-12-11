# T293 — A commit that changes only version files runs no tests

**Status:** BUILT (2026-12-11), not yet proven on a branch run (S2, S3 need the pipeline); decided by Alex the same day.
**Repo:** TRX64U-MultiCore — CI: the dispatcher (`ci/dispatch.py`) and the matrix (`.github/workflows/matrix.yml`).
**Number:** T293 (registry: the table in `TODO.md`).
**Issue:** [#310](https://github.com/Jondalar/TRX64U-MultiCore/issues/310) (0.3.2 backlog item, Alex 2026-12-11).
**Origin:** Alex, 2026-12-11, while the branch `release-0.3.1` (PR #305: only `bundle.toml`, `host-app/version.toml`, `coreapp/version.toml`,
`contract/version.toml` from 0.3.0 to 0.3.1) ran the SDK lane, the host menu lane, a core lane and the emulator tests (translated): "why we
then run all SDK unit tests and so on again ... I have given up understanding that". Asked whether such a commit needs tests at all, he
answered (translated): "That would make sense, yes".
**Depends on:** T221 (the version files, `ci/version.sh`), T239.5 (the matrix and the dispatcher).
**Milestone:** M3.

---

## §1 The problem

- **Who:** Alex, waiting for a release PR; the CI queue.
- **What happens today:** the version files are compiled into the host menu, the core application and the SDK (the version a display
  shows, the `.cor` manifest). The dispatcher reads them as source changes of those parts and runs their lanes with every unit test,
  the app tests and the emulator tests. For #305 that was about an hour of runs for four changed lines; the content keys of the
  bitstreams do not move (`contract/version.toml` lies outside `host/` for that reason), so no gateware is built.
- **Why it matters:** a release takes two such runs (the version branch, then `integration`) before `main` can promote, and the tests
  prove nothing new: the code they test is the code `integration` already tested; only the version string differs.

Parts: P1 the dispatcher recognises a push whose changed files are all version files; P2 such a push builds what carries the version
(the images and the package, so `main` can promote it) and runs no test job; P3 the summary says why the tests were left out.

## §2 Scenarios — what proves it is solved

| # | Part | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | A push that changes only `bundle.toml`, `host-app/version.toml`, `coreapp/version.toml`, `contract/version.toml` and/or the `version` line of a `core.toml` is recognised as version-only; a push with one more changed line of any file is not | `ci/test_plan_version.py` (plan.py over a throw-away repository), `ci/test_orchestrate.py` (dispatcher) |
| S2 | P2 | Such a push builds the apps and the package with the new version and runs no test job (apptests, unit tests of the lanes, emulator tests); lint still runs | one branch run, its job list |
| S3 | P3 | The run's summary names the rule and the files | the same run's summary page |

## §3 Decision

- **D1 (Alex, 2026-12-11):** a commit that only changes version files runs no tests. Lint stays (it checks the SemVer files,
  `tools/check_versions.py`).

- **D2 (what counts as "a commit", 2026-12-11):** the dispatcher sees the range of the push (`ci/plan.py`: the diff from the base, the last green
  run of the branch, to the head), not one commit. The push is version-only when every changed path is one of `bundle.toml`,
  `host-app/version.toml`, `coreapp/version.toml`, `contract/version.toml`, or a `cores/<id>/core.toml` that differs only in its top-level
  `version` line, or documentation (`is_noncode`: `docs/`, `*.md`, `TODO*`: no input of any build or test) - at least one version file among them.
  Any other changed path, a new or removed `core.toml`, or no known base makes the push ordinary. Documentation beside the version files is the
  reading to confirm with Alex (release commits update TODO/specs in the same commit).
- **D3 (which jobs are tests):** off on a version-only push: keys, apptests, sims, the unit tests/comparison/mock-bitstream steps 2, 4, 7, 8-10 of the lanes,
  and the emulator jobs (12). Kept: dispatch, approve, lint (every leg), the lanes' build, bitstream, collect and package steps, update, pre-release. The
  rule is the same switch the push to `main` already has (T239.1 D51, input `tests`), made per run by the dispatcher (output `run_tests`).
- **D4:** a push to `main` or a tag runs no test job anyway and `promote` takes the package over; the new rule changes nothing there.

## §4 Deliberately out

- A version-only push still builds every lane and the package (the version is compiled into the apps); skipping builds is not part of this.

## §5 Building

- `ci/plan.py`: `is_version_only`, plan.json key `version_only`. `ci/dispatch.py`: output `run_tests` (false on a version-only plan), `apptests` false, no sim
  leg, summary line naming the rule and the files, lint cells stay lit. `.github/workflows/matrix.yml`: dispatch output `run_tests`; every test gate
  (`inputs.tests`) except the lint job's now also needs `run_tests == 'true'`. `ci/lint.sh` runs the new test.
- Measured (2026-12-11, `nice -n 15`): `python3 -I ci/test_plan_version.py` -> `test_plan_version: ok` (10 cases: four files, one file, core.toml version line, docs
  beside, docs only (not), plus one source line (not), core.toml sources line (not), version key inside a table (not), new core.toml (not), no change (not));
  `python3 -I ci/test_orchestrate.py` -> `test_orchestrate: ok` incl. the six `T293` lines (run_tests false/no apptests/no sims, lanes+package+lint stay, ordinary
  plan true, docs-only unchanged, summary names rule and files, lint cell lit and test cell not); `orchestrate.py check` ok; matrix.yml parses.
- S2 (job list of a branch run) and S3 (summary page of that run): open until a version-only push runs on GitHub.
