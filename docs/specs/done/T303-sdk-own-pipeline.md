# T303 — The SDK is released by a pipeline of its own, decoupled from the release of the board package

**Status:** DONE 2026-12-17: S1-S5 proven; S4 and S5 by the 0.3.4 nights runs (§5.3). Before: BUILT 2026-12-14, in `integration` and `main` with 0.3.3 (PR #365, #366): D1-D9 built; S1, S2, S3 and S5 proven by the 0.3.3 runs (§5.3); S4 open:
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
| S4 | P2 | A run builds our core apps and the host app against the newest published `sdk-<version>` when it is newer than the committed `sdk.pin` (D10: resolved once by the dispatcher, no commit, no pull request); a new release rebuilds the core apps on the next run, an unchanged one changes nothing; one run uses one release; the committed pin is the floor and the answer when the builds repository cannot be read | the run's summary names the release and where it came from; `Resolve` tests |
| S5 | P2 | The run that publishes `sdk-<version>` commits the sync from the same commit and the example's `sdk.pin` straight onto the `main` of `trx64-mc/core-example` (D10, D9: App token, one commit, no pull request); the example's pipeline starts on that push | that commit and its run |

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
  through pull requests):** no pull request and no merge step for the pin. (a) **This repository: the build takes the newest release.** GitHub refuses GitHub Actions as a
  bypass actor of a personal repository's ruleset (HTTP 422: "Actor GitHub Actions integration must be part of the ruleset source or owner organization"), so a run cannot commit
  `sdk.pin` onto `integration`. Instead the dispatcher resolves, once per run, the newest published `sdk-X.Y.Z` of the builds repository (by version, its tarball and SHA256SUMS
  present; `tools/sdk_pin.py --resolve`); when it is newer than the committed `sdk.pin` the run builds against it (`tools/sdk_pin.py --use <release> <sha256>` rewrites `sdk.pin` in the
  job's checkout, no commit) and the plan reads it as a changed `sdk.pin` (the core and host apps are built, as for any change of the file) when it is not the release the base was built against:
  every package records its release (`sdk_release` in `manifest.json`, and the small artifact `sdk-record`), the plan reads the record of the base's package (`ci/base_cor.py sdk_record`; else of the
  merge-base with integration; a package without the record counts as moved once; no package at all: compared with the committed `sdk.pin`), so a new release builds once and the next run is quiet. The committed `sdk.pin` stays the floor and
  the fallback: with the builds repository unreadable the run uses it and says so (no red). The summary names the release and whether it is the committed one or a newer one.
  (b) **core-example: a direct commit.** The run that publishes the release commits the sync with the new `sdk.pin` onto the example's `main` with the App `trx64-mc-publisher`, which
  bypasses that repository's `protected` ruleset (Alex allowed it, 2026-12-16). Replaces D5's and D7's pull requests ("Alex merges"); the pin file and the build's checks stay (D4, D5).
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
- Since D10 the App's token is asked for `contents: write` alone (D9 named pull-requests write for the pull request that no longer exists).
- `ci/sdk_pin_push.py` (new as `ci/sdk_pin_prs.py` with pull requests; D10 renamed and rewrote it): the example's commit alone, no pull request, no target of this repository. Clone of the example's `main`, `sync_from_multicore.py <sha> --multicore`
  and the example's `sdk_pin.py <release>`, one commit, push to `refs/heads/main` with the App token (D9, contents write only; the App's push starts the example's workflows). A push rejected as non-fast-forward is
  redone on the new head (fetch, reset, change, push), at most 3 times; any other refusal is red. Job `sdk-pin-push` (needs `contents: read` only).
- `tools/sdk_pin.py --resolve` / `--use`, the dispatcher's step "SDK release of this run (T303 D10)" (outputs `sdk_pin`, `sdk_pin_sha256`, `sdk_pin_note`; env `SDK_PIN`), `ci/plan.py` (`sdk_state`: the resolved release against the base package's
  record, §5.5; when it differs the rows of `sdk.pin` in `ci/targets.txt` fire as for a changed file), `ci/dispatch.py` (a row in the summary's table 1), job `sdk-pin` (`--use` before `--stage`). `pipeline.yml`'s `matrix` job grants `contents: read`, `actions: write` again.
- `tools/check_workflows.py`: `sdk-release` main only (selftest updated). `ci/lint.sh`: the two test lines below. `ci/lane.sh`, `ci/lib.sh`, `ci/dispatch.py`: comments.

### 5.3 Evidence

| S | Proof | Result |
|---|---|---|
| S1 | `ci/test_sdk_pipeline.py` Publish, Lanes.test_main_publishes; `ci/test_publish_sdk.py` test_publish_once | decision and publish pass; main run 49438640502 (0.3.3, 2026-12-15): job "SDK release (T303)" success, release `sdk-0.6.3` in `Jondalar/trx64mc-builds` (01:34Z). A second push to main with the same version: unit only |
| S2 | the same tests: integration, feature branch, tag, pull request, dispatch publish nothing; `test_sdk_lane_by_inputs`: the SDK lane starts on `apps.sdk` | unit pass; integration run 49432689438 (0.3.3): the SDK lane ran, "SDK release (T303)" and "SDK pin (the example's commit) (T303)" (now "SDK pin push") skipped |
| S3 | `Pin` tests (fetch with SHA-256 and VERSION check, staged `archives.sha256` in `sha256sum ./*.a` form), `test_matrix_wiring`, `test_sdk_lane_by_inputs` (host-only: no SDK lane); the real `sdk.pin` was written and `--stage` run against `sdk-0.6.3-e304aa5b` | unit pass; integration run 49432689438: job "SDK pin" (152163133115) fetched and staged `SDK 0.6.3 (sdk-0.6.3-e304aa5b, commit e304aa5b)` as the artifact `sdk-pinned`, which the core lanes download (c128 job 152175958374: `sdk-pinned`, sha256 de37bdc6...) |
| S4 | D10: `Resolve` tests (newest by version, incomplete or draft releases ignored, committed pin as floor and when unreadable, `--use` one release with its SHA-256, the plan reads a newer release as a changed `sdk.pin`, dispatch wiring) | unit pass (5.5). proven 2026-12-17: run 49954339323 (branch n034-amiga-optin), job "SDK pin": `SDK_PIN: sdk-0.6.5`, `sdk-0.6.5 is newer than the committed sdk.pin sdk-0.6.4`; the Amiga lanes built the record with `picture_rows`, which 0.6.4 refuses |
| S5 | D10: `Prs.test_example_commit_syncs_and_pins`, `test_example_retries_when_main_moved`, `test_current_pin_makes_no_commit`, `test_app_token_request`, `test_jwt` (signature verified by openssl) | unit pass (5.5). proven 2026-12-17: main run 49949160796 published `sdk-0.6.5` and its job "SDK pin push to core-example (T303)" committed e6d295c84 "Sync from TRX64U-MultiCore 46d32c29, sdk.pin sdk-0.6.5" (author trx64-pipeline) onto the example's `main`. (Before D10, main run 49438640502: `trx64-mc/core-example` PR #5 by `app/trx64-mc-publisher`, checks green) |

Test lines of `ci/lint.sh`: `check "SDK release: once per version, from main (T303 D2, D3)" python3 -W ignore ci/test_publish_sdk.py` and
`check "SDK pipeline: publish decision, lanes, pin, pin push (T303)" python3 -W ignore ci/test_sdk_pipeline.py`.

### 5.4 Open points

- D10: the example still takes the release by a direct App commit, not by the rule "newest release" (its own pin PR is replaced by that commit; no work there tonight); this repository takes it by the rule, not by a commit (GitHub Actions cannot be a bypass actor here). The committed `sdk.pin` lags behind until someone moves it by hand (`tools/sdk_pin.py <release>`); that costs nothing per run, because "moved" is measured against the base's package record.
- The installation of the App `trx64-mc-publisher` on `trx64-mc/core-example` was done on 2026-12-14 (D9), so S5 needs no further step.
- A core lane compares its copy of a shared library with the shared app's link map only when the SDK lane ran in that run (see 5.2).
- `sdk-pin-push` has no "first red job ends the run" step: a failed push does not cancel the package or the pre-release.
- **First push (bundle `rel-033`, 2026-12-14): `startup_failure`.** A called workflow's job gets no more than its caller grants, and `pipeline.yml`'s job `matrix`
  granted `contents: read`, `actions: write`, while `sdk-pin-prs` asked for `contents: write` and `pull-requests: write`. The caller granted those three; since D10 it grants `contents: read` and `actions: write`, and `sdk-pin-push` asks for `contents: read` (the example's push uses the App's token, contents write only);
  every job of the matrix names its own permissions (`green` had none and now reads only), so no other job gets more than before.

### 5.5 D10 (2026-12-16, n034-sdkpin)

First built as a commit onto `integration` by the run (`github-actions[bot]`); GitHub refused that bypass (422, see D10), so the MultiCore side was rebuilt as "the build takes the newest release" and the example keeps its direct App commit.
`ci/sdk_pin_prs.py` became `ci/sdk_pin_push.py`; job `sdk-pin-prs` became `sdk-pin-push` (the example only).
"Moved" (Alex via coordinator: not every run may rebuild the core apps while the committed pin lags) is measured against the base: the package job records `SDK_PIN` in `manifest.json` (`sdk_release`, `ci/package.sh`) and uploads the artifact `sdk-record`
(14 days); `ci/plan.py sdk_state` asks `ci/base_cor.py sdk_record` for the base commit, then the merge-base with `origin/integration`; plan.json carries `sdk` (release, moved, note), the dispatcher's summary shows it.
Evidence, `python3 ci/test_sdk_pipeline.py` (24 tests OK): "PASS T303 D10: a new release moves once (core and host apps built, as a changed sdk.pin), the next run whose base carries the record is quiet", "PASS T303 D10: a base package without the SDK record moves once", "PASS T303 D10: no package of the base found: moved = differs from the committed sdk.pin", "PASS T303 D10: the record of a base is read from the artifact sdk-record of its newest run; a package without it is "", no package is None", plus the resolve tests ("the newest published release, by version...", "the committed sdk.pin is used when it is the newest release...", "a job takes the release and tarball SHA-256 the dispatcher resolved...") and the example's S5 tests ("the example's main gets one commit...", "...kept; the sync and the pin are redone on top of it", "...makes no commit", "a refused push is an error of the job"). `python3 tools/sdk_pin.py --resolve` against the real builds repository: committed `sdk-0.6.4`, newest `sdk-0.6.4`, moved no.
seen 2026-12-16/17: the bundle's first run found no `sdk-record` (every core lane ran once); the integration run of #389 uploaded `sdk-record`.

2026-12-20, one release by hand (Alex: "Ja", after FW's T333 session could not finish without SDK 0.6.8 while D3 waits for `main`): `sdk-0.6.8` was published in
`Jondalar/trx64mc-builds` from the SDK package of integration run 50639399851 (commit `4efa895a`, #454) with `ci/publish_sdk.py`'s `stage()` and `publish()` (the body names
the hand publish): `trx64-sdk-0.6.8.tar.gz`, `unzip.u2a`, `SHA256SUMS`. The core-example pin did not move: an example built on 0.6.8 needs base 4.4 (host 0.3.6), and
the example's `tools/sync_from_multicore.py 4efa895a` stops at `host/app_input.v`, which T284 removed - job `sdk-pin-push` will be red on `main` until the example's sync
list follows T284. D3 itself is unchanged.
Fixed the same day: core-example #25 (eb51963) syncs no `blocks/host` and no `blocks/contract` any more (both kept as of 2fa7d7f0 until T334 gives them a source;
`gideon`'s file list is read from the example's own `blocks/host/gideon_vhdl.tcl`), pins `sdk-0.6.8` and drops `partition` from the example app's `base_blocks`
(SDK 0.6.8's host TOML has none); its run 50659948228 was green (lint, bitstream by key, app, .cor, emulator). The next `sdk-pin-push` finds a sync that runs.

T334 D3 (2026-12-21) supersedes D2, D3 and D10: the SDK is released by trx64-mc/sdk-foundation; this repository publishes no SDK release and pushes no pin to the example (jobs `sdk-release`, `sdk-pin-push` removed); the pin and `--resolve` stay.
