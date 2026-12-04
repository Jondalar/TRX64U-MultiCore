# T285 — The package carries TRX64 Kawari (`trx64uk.cor`) and no longer carries `trx64g.cor`

**Status:** PROPOSED (2026-12-04, Alex).
**Repo:** TRX64U-MultiCore — the import pins (`release/imports/`), the import and package code (`ci/imports.py`, `ci/collect.sh`,
`ci/package.sh`, `ci/promote.py`, the ROM check), their tests, the documentation and the wiki page Cores. The Kawari core itself is
built and released in `Jondalar/TRX64-Ultimate-Kawari`; nothing of it is built here.
**Number:** T285 (registry: `TODO.md`).
**Origin:** Alex, 2026-12-04 (translated), after the question what is missing for the Kawari core and TRX64-Ultimate to be current in the
next release: "Then do that for Kawari. And trx64g is out from now on."
**Depends on:** T239.3 D21 (imports by pin), T261 (release form of a pin), T276 (promote: `release.txt`).
**Milestone:** M3.

---

## §1 The problem

- **P1 Kawari is not in the package.** `trx64uk.cor` (TRX64-Ultimate with the VIC-II Kawari) has its own repository and releases
  (v0.2.1, 2026-12-04, with the #189 HDMI fix); its pipeline publishes the pre-releases `uk-<branch>-<sha8>` in the shared builds
  repository `Jondalar/trx64mc-builds` (its `ci/pkg.env` `BUILDS_TAG_PREFIX=uk-`), e.g. `uk-v0.2.1-137d86a0` with `trx64uk.cor`
  (3,637,259 bytes, SHA-256 `3fd5158d…1864`) and `trex_crt.u2a`. This package has no pin for it, so a user gets it only from the Kawari
  repository.
- **P2 `trx64g.cor` goes.** It is pinned at `u18-82fe1b90` (the old Gitea form); TRX64-Ultimate's `fw-main` builds no longer carry it.
  Alex: out from now on. Today the package, the ROM check (T239.1 D44: the part of the C64 character ROM Gideon's application holds),
  `release.txt` (`trx64g strip`), tests and the documentation all name it.
- **P3 cuts across:** the ROM check of a package lets only known ROM windows through (T261 D9 for `trx64u.cor`); `trx64uk.cor` is the
  same TRX64-Ultimate design with another VIC and may carry the same window.

## §2 Scenarios — what proves it is solved

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P1 | the package of an `integration` run holds `cores/trx64uk.cor` byte for byte as pinned (SHA-256 of the pin) | the package job's import check (`ci/imports.py` finish) and its log line | CI package |
| S2 | P2 | the package holds no `trx64g.cor`, and no code path, pin or ROM exception names it | grep check in lint (as `tools/check_no_old_core.py`) + the package listing | CI lint, CI package |
| S3 | P1, P2 | the import, collect and promote tests pass with the new pin set | `ci/test_*` that cover `ci/imports.py`, `collect.sh`, `promote.py` | CI lint |
| S4 | P3 | the ROM check passes `trx64uk.cor` with exactly the window it carries, and nothing more | the package job's ROM check line | CI package |
| S5 | P1 | `trx64uk.cor` from the package starts from the host menu on the board | board, Alex (the Kawari .cor is already on the card from its own release) | board session |

## §3 Decision

- **D1 (Alex, 2026-12-04).** Kawari into the package; `trx64g.cor` out of it from now on.
- **D2 (coordinator).** Kawari is pinned in the existing release form: `RELEASE=uk-v0.2.1-137d86a0` of `Jondalar/trx64mc-builds` (the
  builds repository both pipelines share), `COR_FILE=trx64uk.cor`. No `U2A` line: its `trex_crt.u2a` is byte for byte the one the
  `trx64u` pin already ships (SHA-256 `4992891b…3c76`), and `ci/imports.py` refuses a U2A two pins list. `release.txt`: `trx64uk keep`
  (its version is the Kawari release's own).
- **D3 (coordinator, from T261 D9).** If `trx64uk.cor` carries the window of the C64 character ROM its Timewarp font needs, the ROM check
  allows exactly that window for it, as for `trx64u.cor` (Alex, 2026-11-25 on T261 D9, translated: "The C64 ROMs are everywhere on the net
  ... Just carry on with it"). Alex may reverse this.

## §4 Out

- Rebuilding or changing the Kawari core or TRX64-Ultimate from here.
- Removing `trx64g.cor` from cards that already hold it (users and the test board keep what they have).

## §5 Build notes

(filled in while building)
