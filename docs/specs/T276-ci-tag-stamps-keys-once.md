# T276 — Integration builds the package once; main takes it over and a tag only stamps the version, and a run computes the bitstream keys once

**Status:** PROPOSED (2026-11-30).
**Repo:** TRX64U-MultiCore — the pipeline (`.github/workflows/matrix.yml`, `ci/`); P4 is in the builder repository (`pull/`).
**Number:** T276 (TODO.md table).
**Origin:** Alex, 2026-11-30, after the 0.3.0-rc1/rc2 tag runs (translated): "A tag is meta information. It must not take this
long." - "The version should come from a property, not from the code or the build." - "first the CI is optimised".
**Depends on:** T239.5 (the matrix pipeline, D24, D28, D29), T221 (versions), T239.1 D47 (a release takes the files of its tag build).
**Milestone:** M3.

---

## §1 The problem

Releasing 0.3.0-rc2 took from the merge into `main` to the release about 75 minutes, and nothing was built: every bitstream was in
the cache, the apps came from their cache. Measured on the tag run of `v0.3.0-rc2` (46481301886, 18:10:05 to 18:39:38 UTC, 29.5 min):

| Job (critical path) | Time | Of which |
|---|---|---|
| Dispatcher | 4.0 min | 188 s "Work order": the keys of every bitstream entry (`ci/keys.sh`) |
| Bitstreams: the host | 6.7 min | 174 s "3 Key", 186 s "fetch" |
| Bitstream: c64scpu (one of 19) | 7.9 min | 222 s "3 Key", 222 s "fetch" |
| Lane c64scpu (B) | 4.0 min | 19 s app build (cache), 173 s step 11 "Package" |
| Package, update, pre-release | 4.0 min | |

Beside it, "Whole package: 11 collect" took 8.6 min (220 s entry names, 252 s collect).

Read from the code: every `ci/fetch_bits.sh` call without `FETCH_KEYS` runs `ci/keys.sh` and `ci/imports.py names` again
(`ci/fetch_bits.py:65` `entry_names`). The dispatcher computes the names, then the host job twice (key, fetch), each core's
bitstream job twice, each lane once more (step 11), the collect job once more. The same names, about 3 to 4 minutes each time, five
times on the critical path.

A tag run makes the whole package again, as a branch run does (lanes, bitstreams, package), only to write `X.Y.Z` where the main run
wrote `X.Y.Z-dev+<sha8>`. The version is already a property of the files, not of the code: the app carries a 64-byte field that
`tools/stamp_version.py` overwrites (`TRXVSTAMP`, `TRXHSTAMP`, `TRXBSTAMP`), the `.cor` names it in its header (`"version"`), the update
files and `INSTALL.md` are named and written from it.

The rc1 tag run went the other way: it took the `.cor` of the base's package (T239.5 D24), so the cores showed `0.4.0-dev+834448c2`
(fixed by T239.5 D29, which made the rc2 run repack every core). The TRX64 import `trx64g.cor` still carried `0.3.1-dev+82fe1b90` in rc2.

Parts:

- **P1 Tag = metadata.** A tag run builds and fetches nothing; it stamps the version into the package the main run made of the commit.
- **P1a Main = metadata.** The merge of `integration` into `main` has the tree `integration` was built and tested with (rc2: the
  integration run 15 min and the main run 15.5 min over the same tree `07729bd5`, sequence picture of 2026-11-30); the main run builds it again.
- **P2 Keys once.** A run computes the entry names once; every later job reads them.
- **P3 The imports.** `trx64g.cor` (and any import that is not pinned byte for byte) shows `X.Y.Z` in a release.
- **P4 The builder's slot.** A stopped build's claim holds a build slot until `claim_timeout_h` (11 h); today one stopped NeoGeo build
  halved the builder for the 14 cores of PR #193 (2026-11-30, the claim was removed by hand).

## §2 Scenarios

Agreed with Alex 2026-11-30 ("Passt").

| # | Solves | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | a tag on a `main` commit: the run builds and fetches nothing, stamps the main package, and publishes the pre-release within 5 minutes of the main package; every `.cor`, app, `.txu`, `INSTALL.md` and the zip show `X.Y.Z`; every other byte equals the main package | the next tag run, its report line; a unit test that unstamps the tag package and compares it with the main package |
| S2 | P1a | a merge of `integration` into `main`: the main run builds nothing, it publishes the integration package of the same tree as `main-<sha8>` within minutes; a tag pushed before that waits for it | the next merge into `main`, its run's report line |
| S3 | P1a | a `main` commit without an integration package of its tree (D3): the main run builds as today and its report says why | a unit test of the choice; the report line of such a run when one happens |
| S4 | P2 | a run computes the entry names once, in the dispatcher; no later job runs `ci/keys.sh` | the job logs of a run; a unit test: the names a job reads equal what `ci/keys.sh` prints |
| S5 | P2 | an integration run whose bitstreams are all cached: its time against today's 15 min | the next integration run, its report line |
| S6 | P3 | `trx64g.cor` in a release shows `X.Y.Z` | the next tag run |
| S7 | P4 | a build stopped by hand frees its slot at the next poll | builder unit test (`pull/test_poll.py`) |

## §3 Decisions

- **D1 (Alex, 2026-11-30, translated: "A tag is meta information. It must not take this long." - "The version should come from a
  property, not from the code or the build").** A tag run builds nothing and fetches no bitstream: it takes the package of the tagged
  commit and stamps the version (P1).
- **D2 (Alex, 2026-11-30: "Ja", to: the main run builds nothing either, it takes over the integration package of the same tree).**
  The package is built once, on `integration`; `main` and a tag are metadata on it (P1a). A tag run waits for the main package of its
  commit.
- **D3 (Alex, 2026-11-30: "Ja", to: without an integration package of the same tree the main run builds as today).** A commit made on
  `main` directly, or a tree whose integration package has expired (the artifact `package` is kept 14 days), is built by the main run
  itself; its report names the reason (S3).

## §4 Out

Nothing (Alex, 2026-11-30: "Ja", to: build the whole of it, P1 to P4, nothing left out).

## §5 Build notes

**P2 keys once (built, 2026-11-30; a real run still has to show it).**
- `ci/order.py` writes `entry-names.txt` (env `ENTRY_NAMES_OUT`: the names `ci/keys.sh` printed, then the imports' names) in the dispatcher's work-order step
  (matrix.yml, step "Work order"); the dispatcher uploads it as the artifact `entry-names` (retention 3).
- The jobs `host-bits`, `bits`, `core`, `collect` and `cor.yml` download it and export `FETCH_KEYS` and `CI_ENTRY_NAMES` (a step "Entry names (T276 P2 ...)"); `cor.yml`
  does it only when the artifact exists (a run by hand has no dispatcher and computes as before). `ci/fetch_bits.py` already honoured `FETCH_KEYS`.
- `ci/lib.sh`: `named_keys_on`, `named_key host|aux|core <id>|mono <id>` (strict: `CI_ENTRY_NAMES` set and the entry missing or twice = red). Call sites: `ci/pack_one.sh`
  (lane step 11 of a DFX core: host, core, reference core), and the collect path only when `CI_COLLECT_ONLY` is set too: `ci/bitstream.sh` (aux), `ci/bitstream_layers.sh`
  (host, core, reference core; `ooc_key` is computed only where a build needs it), `ci/bitstream_mono.sh`. `build_core`/`ooc_key` stay for a build. Without `CI_ENTRY_NAMES`
  (dev.sh, the builder, a Mac) everything computes as before.
- `ci/lane.sh package names` copies the downloaded file instead of running `ci/fetch_bits.sh --names` (which would have truncated the file it reads).
- Tests: `ci/test_entry_names.py` (order.py writes names + imports; fetch_bits subsets from the file; named_key incl. the red cases), registered in `ci/lint.sh`;
  `ci/test_keys.sh` item 8: the file order.py writes equals `ci/keys.sh`, and named_key returns every entry's key.
- Only a real run proves: that `ci/keys.sh` runs once (job logs) and the time of S5.

