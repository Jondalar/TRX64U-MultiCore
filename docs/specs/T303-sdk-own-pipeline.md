# T303 — The SDK is released by a pipeline of its own, decoupled from the release of the board package

**Status:** PROPOSED (2026-12-13, Alex). D1-D7 decided, scenarios written; nothing built.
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
| S4 | P2 | The `main` run that publishes `sdk-<version>` opens a pull request into `integration` whose only change is `sdk.pin`, written by `tools/sdk_pin.py`; its run builds our cores against the new release | that pull request and its run |
| S5 | P2 | The same run opens the pull request in `trx64-mc/core-example` with its `sdk.pin` and the sync from the same commit (D7); the example's pipeline runs on it | that pull request and its run |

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
  after its release on `main`. Answer: "against an SDK release".
- **D5 (Alex, 2026-12-14, "one pin, automatic"):** one `sdk.pin` in this repository for all our cores and the host, written by `tools/sdk_pin.py` as in the
  example; the run on `main` that publishes `sdk-<version>` opens the pull request into `integration` that moves the pin by itself.
- **D6 (Alex, 2026-12-14, "the SDK lane is enough"):** an SDK change on `integration` is tested by the SDK lane as today (units, build, the emulator test with
  the SDK's example core); our cores meet the new SDK first in the run of the pin's pull request, after the release. No check build of our core apps against an
  unreleased SDK.
- **D7 (Alex, 2026-12-14, "yes, there too"):** the same run on `main` also opens the pull request in `trx64-mc/core-example` that moves its `sdk.pin`
  together with the sync from the same commit (T279.1 D19's pull request, now opened by the run instead of by hand); the example's pipeline tests it, Alex merges.
- **D8 (Alex, 2026-12-14, asked whether T303 and T239.4.5 still go into 0.3.3: "Both into 0.3.3"):** 0.3.3 waits until this spec is built and proven.

## §4 Out

## §5 While building
