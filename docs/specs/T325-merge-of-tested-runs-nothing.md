# T325 — A merge of tested content into integration tests nothing: it fetches the bitstreams, builds the images and packs

**Status:** BUILT (2026-12-17, PR #406), in release 0.3.4 (2026-12-17). S5 open: the two integration merges since then did not take T325's path (§5,
"S5, 2026-12-18"); a parent commit of documentation or version files only leaves no marker. Proposed 2026-12-17 (Alex).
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
| S2 | P1 | A merge commit whose parents' trees both have a green marker, and whose tree equals the content merge of the two parents (no hand resolution), gives `run_tests=false` | `ci/test_dispatch_green.py` with a two-parent git fixture | lint (tree) |
| S3 | P1 | The same merge with one parent without a marker, or with a tree that differs from the merge result (a conflict resolved by hand), tests as before | `ci/test_dispatch_green.py` | lint (tree) |
| S4 | P3 | A run that tested nothing because of S1 or S2 leaves the marker `green-tree-<its tree>`, naming the runs it took the result from, once its package jobs are green | `ci/test_dispatch_green.py` (the marker's text) and the CI run below | lint (tree); CI |
| S5 | P1-P3 | The next merge of a branch run green into integration: its run shows no test job in the summary table, and its time from push to package is reported with the run's own numbers | the integration run itself (its id and times in §5) | CI |

## §3 Decision

- **D1 (Alex, 2026-12-17):** tested content is not tested again, also when it arrives as a clean merge of two tested trees. The fork's pull
  request (not this repository's run) keeps testing everything, as T300 D6 says.
- **D2:** the dispatcher decides in one place (`ci/dispatch.py`). It writes `run_tests=false` and `lint_groups=[]`. The matrix's existing
  `run_tests` conditions do the rest: no new job condition.
- **D3:** a clean merge is checked by content: merging `<p2>` into `<p1>` in a temporary worktree (`git merge --no-commit --no-ff`, then `git write-tree`) equals `HEAD^{tree}`; a conflict is not clean. The build image has git 2.34.1 (measured on the builder), which has no `git merge-tree --write-tree` (2.38). The dispatcher already checks out
  the commit. It needs the parents' history (`fetch-depth` of the dispatch checkout).
- **D4 (coordinator, from D1):** `keeps_apptests` (T300 §5.7, §5.8) goes. A green marker is enough, whatever tier its run had.
- **D5:** the job `green` also runs on a run without tests when its package jobs are green, and writes the marker with the line
  `inherited <run ids>`.

## §4 Out

Nothing deliberately left out.

## §5 Decisions taken while building

- **`ci/dispatch.py`:** `green_run` takes the newest marker of the tree, no reading of its lines; `merge_parents` is the clean-merge test
  (`git rev-list --parents`: exactly two parents; the second parent is merged into the first in a temporary worktree outside the checkout (removed and pruned in a `finally`); the merge must exit 0 and `git write-tree` must give HEAD's tree; then the trees of both parents);
  `tested_runs` is the one decision: own tree first, else both parents' trees, else nothing and a reason (stderr line "dispatch: T325: ...").
  `main` turns it into `tested`: `lint_groups` `[]`, `run_tests` false, `tested_by` the run ids separated by a space, `apptests` false (the output block of `main`).
  `overview` leaves every test cell white and lists the runs, one line each, with their parent role. Gone: `keeps_apptests`, `integration_tier`,
  `INTEGRATION_TIERS`, `marker_of` (nobody reads the marker's lines any more), the `dl` and `keep` parameters, `fundamental_specs` import.
- **Checkout depth:** the dispatch job already checks out with `fetch-depth: 0` (job `dispatch`, step checkout in `matrix.yml`); depth 2 would not do, because the merge needs the merge
  base, which a shallow clone lacks. Left at 0, comment added. A failing `git worktree add` or merge means the run tests as before, with the reason on stderr.
- **Dead path removed with D4:** `apptests.yml` input `tested_by` and its cache-first fetch, `ci/apptests_cache.py fetch --run` and `find(first=)`. An
  integration run that took the result of two parents (S2) ran no apptests job, so it kept no cache, and the only marker of its own tree is the one it leaves
  itself, which `apptests_cache.py find` skips (the same run); no run before it tested that merged tree. So `find` does not stand for the cache of its parents'
  runs; it goes on to the next older integration run's cache. Written down, not built (Alex's coordinator, review): the cache only matters to a run that runs the
  apptests, and a run of an identical tree (S1) is followed as before.
- **`matrix.yml` job `green`:** `needs` is every job that builds or tests (lint, keys, apptests, sims, sdk, host, host-bits, bits, core, emu, host-emu,
  ovtest-emu, cor, collect, package, update). It runs when none failed or was cancelled, the package is green where one is made, and either the run tested
  itself (lint, keys green; apptests green or not wanted: as before) or took a result (`tested_by` set; lint, keys, apptests all skipped). It is also the
  rule for the first case now: a marker means the lanes' test steps and the emulator tests were green, because a run that takes the marker no longer repeats them.
  The step writes the old lines and, when `tested_by` is set, `inherited <run ids>` (step `The marker`). `ci/base_cor.py green_runs` and `ci/apptests_cache.py` read the
  artifact's name and run only, so the new line breaks no reader.
- **Tests (`ci/test_dispatch_green.py`):** S1 `GreenTree.test_found`, `test_found_on_a_branch_plan_too`, `test_not_found`, `test_fork`,
  `test_version_only_and_docs_keep_working`, `MarkerOfTheGreenJob.test_every_test_job_follows_run_tests`; S2 `MergeOfTested.test_s2_clean_merge_of_two_tested_trees`;
  S3 `test_s3_one_parent_untested`, `test_s3_hand_resolved` (an extra line by hand, and a conflict resolved by hand), `test_not_a_merge`;
  S4 `MarkerOfTheGreenJob.test_inherited_line` (runs the step's script), `test_job_waits_for_what_it_vouches_for`. The D1 cache test of T300 stays.
  The tests of the §5.7/§5.8 behaviour are gone with it. The step of the job `green` and the `if` of the test jobs are checked as text of the YAML, not run on GitHub.
- **Marker name (review A):** the artifact is now `green-tree2-<tree>` (`GREEN` in `ci/base_cor.py`, the upload in `matrix.yml` job `green`; the file inside stays
  `green-tree.txt`). Markers of the name `green-tree-` were left after lint, key tests and apptests only, possibly on a run whose lanes or emulator tests then
  went red; with this change a marker also means those were green, so the old ones must not count. Consequence: the first runs after this lands find no marker and
  test in full once; their markers are the first of the new name.
- **D6 (coordinator, review): a clean merge is checked across branches.** A clean merge of two tested trees skips the whole lint, so a rule that only the merge
  breaks (two branches that took the same T number) would pass. When the result of a clean merge would be taken, the dispatcher first runs
  `tools/check_todo.py` on the checkout (`merge_checks`); if it fails, the result is not taken, everything is tested as before,
  and the reason is on stderr and in the summary ("T325 D6: ..."). Not for the result of an identical tree (S1: the same content that was checked). Tests:
  `MergeOfTested.test_d6_whole_tree_checks_refuse_the_merge`, `test_d6_merge_checks_runs_check_todo`. Not `ci/orchestrate.py check`: it needs PyYAML, which the dispatch job's image
  (`trx64u-build`) does not have, so it would refuse every merge; a children row added twice is a conflict of the same lines anyway.
- **S5** is open: it needs the integration run of the next merge of a branch that went green.

### S5, 2026-12-18: the two integration merges after T325

- **Run 50132935350** (merge of PR #407, `3027f166e`, 2026-12-17 19:01:05-19:32:29 UTC): `dispatch: T325: no run of Jondalar/TRX64U-MultiCore left
  green-tree2-ba446a1d3215; a clean merge, but the first parent tree: no run of Jondalar/TRX64U-MultiCore left green-tree2-c0415a12931f: lint, the tests and
  the apptests run`, `run_tests=true`, `apptests=true`. The first parent `738f9f892` changed documentation only (T326 proposed). The run tested in full and
  its job Green tree (19:32:20) left `green-tree2-ba446a1d32157dd57f1477692dff42171b876385`.
- **Run 50150885549** (merge of PR #408, `530ebb279`, the version files of 0.3.4; 2026-12-17 20:31:19-20:57:26 UTC) is not S5's proof. The dispatcher printed
  `run_tests=false`, `tested_by=` (empty), `apptests=false`, `sdk_tests=true`, `lint_groups` with all 25 groups and `base_cor: 20 of 20 core .cor from run
  50132935350 of 3027f166`, and no `dispatch: T325:` line: this is T293's version-only path, and `ci/dispatch.py` asks for a green tree only when the push
  is not version-only (`if not docs and not vonly and tests_on`). Jobs: Dispatcher 20:31:28-20:35:54; the 25 lint groups (Lint (tree) until 20:42:59); the
  host's bitstreams, collect and the 20 Bitstream jobs (fetched) until 20:37:48; SDK (A) 20:43:01-20:50:57; Host menu 20:51:11-20:54:45; the 20 lanes (B)
  20:51:05-20:52:34; package 20:55:07-20:56:18; update until 20:57:20. Skipped: apptests, Key tests, sims, every emulator test, Pre-release, Green tree.
  From the push to the package 25 minutes (20:31:19 to 20:56:18). The run left no green marker (its artifacts hold none).
- **Found with it (not fixed):** a commit of documentation only (D33: pushed straight to integration; its push runs no matrix) or of version files only
  (T293: the job Green tree is skipped) leaves no marker of its tree. `tested_runs` takes a merge only when both parents' exact trees carry a marker, so a
  merge whose first parent is such a commit tests in full (run 50132935350). After the merge of #408, integration's tree `7fab8cc9` has no marker, so the
  next merge into integration tests in full as well. S5 waits for a merge whose first parent's tree a run tested or took over.
