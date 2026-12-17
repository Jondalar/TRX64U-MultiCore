# T325 — A merge of tested content into integration tests nothing: it fetches the bitstreams, builds the images and packs

**Status:** PROPOSED (2026-12-17).
**Repo:** TRX64U-MultiCore — the dispatcher (`ci/dispatch.py`), the matrix (`.github/workflows/matrix.yml`, the job `green`), their test
(`ci/test_dispatch_green.py`).
**Number:** T325.
**Origin:** Alex, 2026-12-17, while the integration run of PR #403's merge repeated every job (translated): "The pipeline is awful ... #403 was
tested completely before it went to integration, and now everything runs again. Even if it says 'cache hit' every time, it all takes far too
long. Nothing should have to run at all, or do I see that wrong?" Earlier, 2026-12-13 (T300 D6): "content that was tested is never tested again".
**Depends on:** T300 D6 (the green marker of a tree), T293 (`run_tests=false`: a run without any test job), T239.1 D51 (main and tags test nothing).
**Milestone:** M3.

---

## §1 The problem

**What happened** (2026-12-17):
- PR #401 merged into integration at 15:34. Its integration run 50089960486 took 51 minutes of serial chain, every result a cache hit or a test
  that had passed before:
  dispatcher 190 s → apptests 1,345 s → SDK lane 549 s → core lanes up to 467 s → the host menu's emulator test 499 s.
- PR #403 (branch run 50087819716 green on its tree) merged at 16:06. Its integration run 50096192645 started the same chain from the beginning:
  lint of every group, key tests, apptests, every lane with its tests, every emulator test.

**Why, read in the code** (`130a51925`):
- **P1 Only an identical tree counts.** `ci/dispatch.py` (T300 D6, `green_run`) looks for a green marker of the pushed commit's tree. A merge
  commit's tree is new whenever integration moved after the branch was tested (#401 landed after #403's branch run), even when both sides were
  tested green and git merged them without a conflict.
- **P2 A green tree still runs most tests.** With a marker found, the dispatcher drops lint and the key tests only. The apptests job runs
  again when the marker's run was below the integration tier (`keeps_apptests`, T300 §5.7, §5.8). The lanes' test steps, the emulator tests and
  the sims do not look at the marker at all: they run unless `run_tests` is false, which only a version-only push (T293) or main and tags give.
- **P3 The next merge needs a marker too.** A run that tests nothing leaves no marker today (the job `green` writes one only after lint, key
  tests and apptests). So the merge after it would find no green parent and test everything again.

## §2 Scenarios

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P2 | A push whose tree has a green marker (any branch of this repository) gives `run_tests=false` and `lint_groups=[]`: no lint, key test, apptest, lane test step, emulator test or sim job runs | `ci/test_dispatch_green.py` against the fake artifacts API | lint (tree) |
| S2 | P1 | A merge commit whose parents' trees both have a green marker, and whose tree equals `git merge-tree --write-tree` of the two parents (no hand resolution), gives `run_tests=false` | `ci/test_dispatch_green.py` with a two-parent git fixture | lint (tree) |
| S3 | P1 | The same merge with one parent without a marker, or with a tree that differs from the merge-tree result (a conflict resolved by hand), tests as before | `ci/test_dispatch_green.py` | lint (tree) |
| S4 | P3 | A run that tested nothing because of S1 or S2 leaves the marker `green-tree-<its tree>`, naming the runs it took the result from, once its package jobs are green | `ci/test_dispatch_green.py` (the marker's text) and the CI run below | lint (tree); CI |
| S5 | P1-P3 | The next merge of a branch run green into integration: its run shows no test job in the summary table, and its time from push to package is reported with the run's own numbers | the integration run itself (its id and times in §5) | CI |

## §3 Decision

- **D1 (Alex, 2026-12-17):** tested content is not tested again, also when it arrives as a clean merge of two tested trees. The fork's pull
  request (not this repository's run) keeps testing everything, as T300 D6 says.
- **D2:** the dispatcher decides in one place (`ci/dispatch.py`). It writes `run_tests=false` and `lint_groups=[]`. The matrix's existing
  `run_tests` conditions do the rest: no new job condition.
- **D3:** a clean merge is checked by content: `git merge-tree --write-tree <p1> <p2>` equals `HEAD^{tree}`. The dispatcher already checks out
  the commit. It needs the parents' history (`fetch-depth` of the dispatch checkout).
- **D4 (coordinator, from D1):** `keeps_apptests` (T300 §5.7, §5.8) goes. A green marker is enough, whatever tier its run had.
- **D5:** the job `green` also runs on a run without tests when its package jobs are green, and writes the marker with the line
  `inherited <run ids>`.

## §4 Out

Nothing deliberately left out.

## §5 Decisions taken while building

(empty)
