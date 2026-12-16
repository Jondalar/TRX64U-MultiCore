# T303 — The SDK is released by a pipeline of its own, decoupled from the release of the board package

**Status:** BUILT 2026-12-14, in `integration` and `main` with 0.3.3 (PR #365, #366): D1-D9 built; S1, S2, S3 and S5 proven by the 0.3.3 runs (§5.3); S4 open:
the run pushes the pin branch and starts its pipeline, but opened no pull request while the repository setting was off (§5.4). The setting
"Allow GitHub Actions to create and approve pull requests" is on since 2026-12-15 (default workflow permissions stay `read`); S4's proof is the
next SDK release, tracked in #370. #342 closed with 0.3.3 (Alex 2026-12-15, translated: "I want things to be finished").
**Repo:** TRX64U-MultiCore — CI (`.github/workflows/matrix.yml` jobs "SDK (A)" and "SDK release (T261)", `ci/dispatch.py`, the SDK lane), the builds repository's
SDK pre-releases; the example repository's pin (T279.1 D19).
**Issue:** [#342](https://github.com/Jondalar/TRX64U-MultiCore/issues/342) (0.3.3)
**Number:** T303 (registry: `TODO.md`).
**Origin:** Alex, 2026-12-13, deciding GameBoy audit A42 (T279.1 D19), translated: "A, and I think we need a pipeline of its own for the SDK, so that it is decoupled
from the general release."
**Depends on:** T261 (the SDK lane publishes SDK releases), T279.1 D19.
**Milestone:** M3.

---

## §1 The problem

- **P1** The SDK is built and published inside the pipeline of the whole package: every integration push that touches its inputs builds it (job "SDK (A)", 9 minutes on
  run 49111693062) and publishes `sdk-<version>-<sha8>`; a host-only change runs it too, and every core lane waits for it.
- **P2** An SDK fix reaches outside cores only with a MultiCore package run, and their pin moves only with a release (T279.1 D19).
- To be measured and read before the design: what triggers the SDK job today (`ci/dispatch.py`, `ci/plan.py`), how many SDK pre-releases one version has (0.6.3: twelve
  between 12-11 and 12-13).

## §2 Scenarios

| # | Solves | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | A push to `main` whose `app/sdkpkg/SDK_VERSION` has no release yet publishes `sdk-<version>` once (D2, D3); the next push to `main` with the same version publishes nothing | the `main` run's summary; the release list of the builds repository |
| S2 | P1 | A push to `integration` or a feature branch that changes the SDK builds and tests it in the SDK lane (D6) and publishes no SDK release | the run's summary; no new `sdk-*` release |
| S3 | P1 | Our core lanes and the host lane build against the release named in `sdk.pin` (D4, D5: fetched, its SHA-256 and VERSION checked as in the example), not against the SDK lane's build; a change that does not touch the SDK runs no SDK lane | the run of a host-only change: no SDK job; a core lane's log names the pinned release |
| S4 | P2 | The `main` run that publishes `sdk-<version>` commits `sdk.pin` onto `integration` (D10: one commit, only that file, written by `tools/sdk_pin.py`, no pull request) and starts the pipeline there; its run builds our cores against the new release; a commit that landed meanwhile is kept (retry); a pin that is current makes no commit | the commit on integration and its run |
| S5 | P2 | The same run commits the sync from the same commit and the example's `sdk.pin` onto the `main` of `trx64-mc/core-example` (D10, D9: App token, one commit); the example's pipeline starts on that push | that commit and its run |

## §3 Decisions

- **D1 (Alex, 2026-12-13):** the SDK gets a pipeline of its own, decoupled from the general release.
- **D2 (Alex, 2026-12-13, "A"):** an SDK release is made only by a raise of the SDK version: the commit that raises it publishes `sdk-<version>` once. Every
  other change of the SDK is built and tested, not published. One release per version (0.6.3 had twelve pre-releases), independent of the package release; the
  example's sdk.pin names that release (T279.1 D19).
- **D3 (Alex, 2026-12-13, translated: "How can it, as a release artefact of its own, not be on main?", then "Yes"):** the SDK is released from `main`. A push
  to `main` whose `app/sdkpkg/SDK_VERSION` has no release yet publishes `sdk-<version>`; no `v*` tag and no package release is needed. The change reaches
  `main` as everything does, by a merge from `integration`.
- **D4 (Alex, 2026-12-14):** our own cores build against a published SDK release, as outside cores do, not against the SDK that the SDK lane builds in the
  same run (today `ci/dispatch.py:255-299`: the core and host lanes link the SDK lane's build). Asked with the cost: every SDK change reaches our cores only
  after its release on `main`. Answer: "against an SDK release". The host since T239.6 D20 (Alex, 2026-12-16): the host lane links the run's SDK.
- **D5 (Alex, 2026-12-14, "one pin, automatic"):** one `sdk.pin` in this repository for all our cores and the host, written by `tools/sdk_pin.py` as in the
  example; the run on `main` that publishes `sdk-<version>` opens the pull request into `integration` that moves the pin by itself.
- **D6 (Alex, 2026-12-14, "the SDK lane is enough"):** an SDK change on `integration` is tested by the SDK lane as today (units, build, the emulator test with
  the SDK's example core); our cores meet the new SDK first in the run of the pin's pull request, after the release. No check build of our core apps against an
  unreleased SDK.
- **D7 (Alex, 2026-12-14, "yes, there too"):** the same run on `main` also opens the pull request in `trx64-mc/core-example` that moves its `sdk.pin`
  together with the sync from the same commit (T279.1 D19's pull request, now opened by the run instead of by hand); the example's pipeline tests it, Alex merges.
- **D9 (Alex, 2026-12-14, on D7; "App auch auf core-example", translated: "the app on core-example too"):** the pull request into `trx64-mc/core-example` is opened with an
  installation token of the organization's GitHub App `trx64-mc-publisher` (its installation is extended to core-example). MultiCore holds `vars.REGISTRY_APP_ID` and
  `secrets.REGISTRY_APP_KEY` already; the token is minted as the registry's `tools/publish_entry.py` does it (JWT RS256 by `openssl dgst -sha256 -sign`, the key in a 0600 file,
  `GET repos/trx64-mc/core-example/installation`, `POST app/installations/<id>/access_tokens` for `core-example` alone, contents and pull-requests write).
- **D8 (Alex, 2026-12-14, asked whether T303 and T239.4.5 still go into 0.3.3: "Both into 0.3.3"):** 0.3.3 waits until this spec is built and proven.
- **D10 (Alex, 2026-12-16, translated: "When we make an SDK release, it shall apply automatically at the next build."; after asking why the pin goes
  through pull requests):** no pull request and no merge step for the pin. The run on `main` that publishes `sdk-<version>` commits the new `sdk.pin` itself
  onto `integration` (on top of its head, `tools/sdk_pin.py <release>`) and starts the pipeline there; in `trx64-mc/core-example` it commits the sync with
  the new `sdk.pin` onto `main` the same way. Replaces D5's and D7's pull requests ("Alex merges"); the pin file and the build's checks stay (D4, D5).

## §4 Out

Nothing was left out of D1-D9. The two things the build could not decide are in §5.4.

## §5 While building

### 5.1 What was read (the state before)

- Job "SDK (A)" (`sdk`, `.github/workflows/matrix.yml`) ran on every run with a core lane, the host lane or a core-app change (`ci/dispatch.py touched()` returned sdk true for
  any started lane); its artifact `sdk` (tarball, `.u2a`, `coreapp.map`, `archives.sha256`) was downloaded by the host lane, every core lane and the package job. Job
  "SDK release (T261)" published `sdk-<version>-<sha8>` from integration, main and t239.3 whenever the package differed from the last one of its version (`ci/publish_sdk.py`).
- `app/sdkpkg/SDK_VERSION` (0.6.3) is read by `ci/publish_sdk.py` and `tools/sdk_pack.sh`. The builds repository holds one draft (`sdk-0.6.0-5206d6eb`) and 31 pre-releases
  `sdk-0.6.3-<sha8>` (12-10 to 12-14); no release `sdk-0.6.3`.
- The example's `tools/sdk_pin.py` and `sdk.pin` (copied, trial override dropped), its `docs/upstream/upkeep.md` (the sync pull request: branch, `sync_from_multicore.py <commit>
  --multicore`, then `sdk_pin.py <release>`; a pull request made with `GITHUB_TOKEN` starts no workflow).
- Credentials: `BUILDS_TOKEN` (environment `builds`, builds repository only); `REGISTRY_APP_KEY` (secret) and `REGISTRY_APP_ID` (variable): the App `trx64-mc-publisher`
  (contents and pull-requests write). The Actions policy does not allow `actions/create-github-app-token`, so the token is minted by our own code (D9). This repository's setting
  "Actions may create pull requests" is off.

### 5.2 What was built

- `ci/sdk_release.py` (new): the one decision, `due(event, ref, exists)`: a push to `refs/heads/main` and no release `sdk-<version>` (a failed lookup counts as "publish": the job asks again).
  Read by `ci/dispatch.py` and tested.
- `ci/publish_sdk.py`: publishes `sdk-<version>` once, as a release (`prerelease=False`, never latest; `ci/publish_release.py publish()` got the parameter), from main only
  (`SDK_BRANCHES`); an existing release is left alone; writes `published` and `release` to `$GITHUB_OUTPUT`. The per-commit comparison and the `sdk-<version>-<sha8>` tags are gone.
- `ci/dispatch.py`: output `sdk_release`; the SDK lane runs when the plan's `apps.sdk` is set, when a `.cor` leg needs the shared image, on a package run, and on the push to main
  that has to publish (even when the run takes a package over); host and core lanes no longer start it.
- `ci/plan.py`, `ci/targets.txt`: the target `app:sdk` (`app/`, `coreapp/`, `vendor/gideon/{software,tools,target,roms}`, `tools/sdk_pack.sh`, `tools/sdk_check.sh`, `tests/ui/ovtest`);
  a change of it starts no core lane (`lanes_of` ignores it); `sdk.pin` is `app:host app:core` (the pin's pull request builds our cores and the host app).
- `tools/sdk_pin.py`, `sdk.pin` (new): the pin tool of the example without the trial override, plus `--stage DIR` (tarball and `archives.sha256`). `sdk.pin` names
  `sdk-0.6.3-e304aa5b`, the newest release of the builds repository (12-14 18:41, commit e304aa5b = integration's merge of PR #361, an ancestor of origin/integration). No
  `sdk-0.6.3` exists yet: the first push to main publishes it and the first pin push moves the pin there.
- `.github/workflows/matrix.yml`: job `sdk-pin` (fetch, check, stage, artifact `sdk-pinned`; runs when the host lane or a core lane runs); host and core lanes `needs` it and
  download `sdk-pinned` as `handoff/sdk`, and accept a skipped SDK lane; a core lane also takes the artifact `sdk` as `handoff/sdk-run` when the SDK lane ran (for the link
  map of `ci/lane.sh core compare`; without it that comparison is skipped and says so). `sdk-release`: main only, only when `dispatch.outputs.sdk_release`. New job `sdk-pin-push` (first built as `sdk-pin-prs`, pull requests; D10 replaced it).
  The package job still takes the SDK lane's `sdk` and `shared-app` (the package ships this run's SDK).
- `ci/sdk_pin_push.py` (new as `ci/sdk_pin_prs.py` with pull requests; D10 renamed and rewrote it): the two commits, no pull request. This repository: clone of `integration`, `tools/sdk_pin.py <release>`, refused if more
  than `sdk.pin` moved, one commit of `sdk.pin` alone ("sdk.pin: <release> (T303 D10)", author and committer `github-actions[bot]`), push to `refs/heads/integration` with the run's `GITHUB_TOKEN`, then a
  `workflow_dispatch` of the pipeline on `integration` (a push of that token starts no run). Example: App token (D9, contents write only), clone of `main`, one commit of `sync_from_multicore.py <sha> --multicore` and the
  example's `sdk_pin.py <release>`, push to `refs/heads/main` (the App's push starts the example's workflows). A push rejected as non-fast-forward is redone on the new head (fetch, reset, change, push), at most 3 times; any other refusal is red.
  The actors need a ruleset bypass: `github-actions[bot]` on `integration`, the App `trx64-mc-publisher` on the example's `main` (set on GitHub by the maintainer).
- `tools/check_workflows.py`: `sdk-release` main only (selftest updated). `ci/lint.sh`: the two test lines below. `ci/lane.sh`, `ci/lib.sh`, `ci/dispatch.py`: comments.

### 5.3 Evidence

| S | Proof | Result |
|---|---|---|
| S1 | `ci/test_sdk_pipeline.py` Publish, Lanes.test_main_publishes; `ci/test_publish_sdk.py` test_publish_once | decision and publish pass; main run 49438640502 (0.3.3, 2026-12-15): job "SDK release (T303)" success, release `sdk-0.6.3` in `Jondalar/trx64mc-builds` (01:34Z). A second push to main with the same version: unit only |
| S2 | the same tests: integration, feature branch, tag, pull request, dispatch publish nothing; `test_sdk_lane_by_inputs`: the SDK lane starts on `apps.sdk` | unit pass; integration run 49432689438 (0.3.3): the SDK lane ran, "SDK release (T303)" and "SDK pin pull requests (T303)" (now "SDK pin push") skipped |
| S3 | `Pin` tests (fetch with SHA-256 and VERSION check, staged `archives.sha256` in `sha256sum ./*.a` form), `test_matrix_wiring`, `test_sdk_lane_by_inputs` (host-only: no SDK lane); the real `sdk.pin` was written and `--stage` run against `sdk-0.6.3-e304aa5b` | unit pass; integration run 49432689438: job "SDK pin" (152163133115) fetched and staged `SDK 0.6.3 (sdk-0.6.3-e304aa5b, commit e304aa5b)` as the artifact `sdk-pinned`, which the core lanes download (c128 job 152175958374: `sdk-pinned`, sha256 de37bdc6...) |
| S4 | D10: `Prs.test_self_commit_changes_only_the_pin`, `test_self_retries_when_integration_moved`, `test_current_pin_makes_no_commit`, `test_rejected_push_that_is_not_a_race_is_red` (local bare repositories) | unit pass (5.5). pending: pipeline - the first release run after the ruleset bypass is set. (Before D10, main run 49438640502: branch `sdk-pin/sdk-0.6.3` pushed, no pull request because the setting was off; opened by hand as #367) |
| S5 | D10: `Prs.test_example_commit_syncs_and_pins`, `test_app_token_request`, `test_jwt` (signature verified by openssl) | unit pass (5.5). pending: pipeline - the first release run after the App's bypass on the example's `main`. (Before D10, main run 49438640502: `trx64-mc/core-example` PR #5 by `app/trx64-mc-publisher`, checks green) |

Test lines of `ci/lint.sh`: `check "SDK release: once per version, from main (T303 D2, D3)" python3 -W ignore ci/test_publish_sdk.py` and
`check "SDK pipeline: publish decision, lanes, pin, pin push (T303)" python3 -W ignore ci/test_sdk_pipeline.py`.

### 5.4 Open points

- D10 (no pull requests): the pushes need a ruleset bypass on GitHub - `github-actions[bot]` (the run's `GITHUB_TOKEN`) for `integration`, the App `trx64-mc-publisher` for the
  `main` of `trx64-mc/core-example`. Without it the push is refused and the job is red (the release stays); the repository setting "Allow GitHub Actions to create and approve pull requests" is no longer used.
- The installation of the App `trx64-mc-publisher` on `trx64-mc/core-example` was done on 2026-12-14 (D9), so S5 needs no further step.
- A core lane compares its copy of a shared library with the shared app's link map only when the SDK lane ran in that run (see 5.2).
- `sdk-pin-push` has no "first red job ends the run" step: a failed push does not cancel the package or the pre-release.
- **First push (bundle `rel-033`, 2026-12-14): `startup_failure`.** A called workflow's job gets no more than its caller grants, and `pipeline.yml`'s job `matrix`
  granted `contents: read`, `actions: write`, while `sdk-pin-prs` asked for `contents: write` and `pull-requests: write`. The caller granted those three; since D10 it grants `contents: write` and `actions: write` (no pull requests);
  every job of the matrix names its own permissions (`green` had none and now reads only), so no other job gets more than before.

### 5.5 D10 (2026-12-16, n034-sdkpin)

`ci/sdk_pin_prs.py` became `ci/sdk_pin_push.py`; job `sdk-pin-prs` became `sdk-pin-push` (permissions `contents: write`, `actions: write`; `pipeline.yml`'s `matrix` job no longer grants `pull-requests`).
Evidence, `python3 ci/test_sdk_pipeline.py` (16 tests OK): "PASS T303 S4: the run commits sdk.pin and nothing else onto integration (github-actions[bot], no pull request) and starts the pipeline there", "PASS T303 S4: a commit that landed on integration meanwhile is kept; the pin is redone on top of it and pushed", "PASS T303 S4: a pin that already names the release makes no commit and starts no run", "PASS T303 S4: a refused push is an error of the job (red), not a retry", "PASS T303 S5: the example's main gets one commit: its sync from this commit and its sdk.pin, no pull request".
The ruleset bypass is not set by this change (pending: maintainer on GitHub).
