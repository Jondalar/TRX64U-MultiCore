# T326 — The pipeline has one truth, the content key, and one cache for every stage

**Status:** PROPOSED (2026-12-17, Alex). After release 0.3.4.
**Repo:** TRX64U-MultiCore — the pipeline (`ci/`, `.github/workflows/`), the builder's cache.
**Number:** T326.
**Origin:** Alex, 2026-12-17, after the integration run of PR #405 went red at the package (translated): "For 6-8 weeks it has always been about
the pipeline ... I forgot that, the version was wrong, the script did not exist in CI." He first asked for deterministic checks before a push
("If they are rules, you should work deterministically. Make yourself py scripts that validate the stuff before the push"; "and no - testing
everything locally first is not an acceptable option"), then: "The complexity is too high here." Asked whether a reduction to one truth after the
release replaces the checks: "Yes. But then one cache for all. We also had caches per stage."
**Milestone:** M3.

## §1 The problem

- **P1 Several truths.** Each shortcut that made a run faster decides from something other than the content, and each can disagree with it:
  - the plan by changed paths (`ci/plan.py`, `ci/targets.txt`);
  - the green marker of a tree (T300 D6, T325 `green-tree2-`) and the merge check of T325;
  - the base's `.cor` taken into a package (T239.5 D24, `ci/base_cor.py`);
  - the take-over of a package by `main` and a tag (T276, `ci/promote.py`).
  The bitstream keys (`ci/lib.sh` `host_key`, `ooc_key`, `core_key`, `mono_key`) are content keys and were right every time. Evidence: run
  50115546949. T320 D6 moved the host key; the builder built the host and six DFX cores; the plan named no host (`host/layers.txt` in no
  targets row); the package took six base `.cor` with the old host key and was red after 43 minutes (T320 §5).
- **P2 A cache per stage.** Beside the builder's bitstream cache by key (`/cache/multicore/bit`) there are: GitHub caches by commit
  (`ci-cache-apptests-`, `ci-cache-lane-sdk-`, `ci-cache-lane-host-`, `ci-cache-lane-core-<core>-`, `ci-cache-update-`, each keyed by
  `github.sha`), `gideon-roms-`, the bitstream-name cache, `/cache/multicore/apptests-ok`, `/cache/trxapps`, `/cache/runs`,
  `/cache/multicore/build/ci-*`, ccache, `pylibs-cp`, `ue2emu-kit`, the green markers as artifacts and the base package as an artifact.
- **P3 A large core's `.cor` is checked against no key.** `cor_pack.py check --host-key` refuses a DFX `.cor` built against another host;
  nothing refuses a large core's `.cor` taken from a base whose `mono_key` differs. Such a `.cor` would ship silently.

## §2 Scenarios

To be written before the design (template): each names the run that proves it.

## §3 Decision

- **D1 (Alex, 2026-12-17, "Yes"):** the content key is the only truth. What the cache lacks under its key is built; what has never been green
  under its key is tested; every package is packed from the cache. The plan by paths, the green markers, the base `.cor` and the merge check of
  T325 go once the key does their work.
- **D2 (Alex, 2026-12-17, translated: "But then one cache for all. We also had caches per stage."):** one cache, by key, for every stage; the
  caches per stage go.
- **D3 (Alex, 2026-12-17):** this replaces the pre-push checks asked for the same day; none are built.

## §4 Out

Not decided yet.

## §5 Decisions taken while building

None yet.
