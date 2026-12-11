# T293 — A commit that changes only version files runs no tests

**Status:** PROPOSED (2026-12-11), decided by Alex the same day; not built (after the 0.3.1 release).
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
| S1 | P1 | A push that changes only `bundle.toml`, `host-app/version.toml`, `coreapp/version.toml`, `contract/version.toml` and/or the `version` line of a `core.toml` is recognised as version-only; a push with one more changed line of any file is not | `ci/dispatch.py` unit test |
| S2 | P2 | Such a push builds the apps and the package with the new version and runs no test job (apptests, unit tests of the lanes, emulator tests); lint still runs | one branch run, its job list |
| S3 | P3 | The run's summary names the rule and the files | the same run's summary page |

## §3 Decision

- **D1 (Alex, 2026-12-11):** a commit that only changes version files runs no tests. Lint stays (it checks the SemVer files,
  `tools/check_versions.py`).

## §4 Deliberately out

- Nothing yet; open questions go to Alex before the build.

## §5 Building

(empty)
