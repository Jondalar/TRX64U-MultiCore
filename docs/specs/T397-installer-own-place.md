# T397 — The first installer is changed in one repository: this one

**Status:** BUILT (2026-12-31) on the branch `fleet-installer` here and in the foundation, not merged; D4 gives the order.
**Repo:** TRX64U-MultiCore (`tools/foundation_sync.py`, `PROVENANCE.md`); trx64-mc/sdk-foundation (the installer's folder is deleted).
**Number:** T397.
**Origin:** issue #549.
**Depends on:** nothing. Order of the two merges: §3 D4.
**Milestone:** M3, release 0.4.1.
**Architecture:** PASS (2026-12-30), the findings answered in §1, §2 and §3 D3.

---

## §1 The problem

The first installer is `trx64host_update_<version>.ue2`/`.cfw`. Only this repository builds it (`tools/make_update.sh`, `ci/lib.sh`
`build_update_host`). Its sources are in two places:

- `vendor/gideon/software/application/update_u2p/` (16 files: `update_trx.cc`, `trxtexts.h`, `trxpages.*`, `trx_medium_serial.cc`, ...)
- `vendor/gideon/target/u64ii/riscv/update_trx/` (`Makefile`, `linker.x`, `chars.bin`)

The second folder is already only here: the foundation has no `vendor/gideon/target`. The first lies inside `vendor/gideon/software`,
which is one of the `DIRS` of `tools/foundation_sync.py`: copied whole from sdk-foundation, and a file the foundation does not hold is
deleted here.

- **P1** A change of the installer needs a pull request in both repositories, and a sync of the copy.
- **P2** The foundation holds files that nothing of it builds.

Who uses the folder (searched on 2026-12-30 in both trees; `integration` at `ae6048dcf`, the foundation at `42643cbdf`):

| Where | User | What it does with the folder |
|---|---|---|
| MultiCore | `vendor/gideon/target/u64ii/riscv/update_trx/Makefile` | `VPATH` on it; the only build that compiles these files |
| MultiCore | `tools/make_update.sh` | compares `trx_manifest.h` with `trx_pkg.py header` |
| MultiCore | `tools/installer_screen.py`, `tools/core_logos/recovery.py` | write `trx_screen.h`, `recovery_icon.h` |
| MultiCore | `tools/check_host_marker.py` (lint, and every host link in `ci/lib.sh`) | reads `update_trx.cc` |
| MultiCore | `tests/hostapp/run.sh` (`installer_pages`, `ourfw.h` compare), `tests/hostapp/run_hostcfg.sh` (`cfgfile.*` compare), `tests/updater/pages_dump.cc`, `test_w25q_protected.sh` | compile or compare |
| MultiCore | `tools/gideon_app.list`, `tools/vendor_gideon_app.sh`, `tools/patches/gideon-app/*.patch` | renew the copy from the 1541ultimate checkout |
| foundation | `tools/check_host_marker.py` | reads `update_trx.cc`; `link_host_app` in `ci/lib.sh` calls it, reached from `ci/lane.sh` (host build) and `ci/trxapps.sh` |
| foundation | `PROVENANCE.md` §5, `vendor/gideon/VENDOR.md` | name the installer in text |
| foundation | `tools/sdk_pack.sh`, every `Makefile`, `#include` and test | none: `sha256.c`, `cfgfile.*`, `ourfw.h` that the apps compile are their own copies in `coreapp/src` and `host/app/lib` |

## §2 Scenarios

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P1 | With the foundation commit that still holds the folder, the sync neither writes nor deletes a file of it | `tools/foundation_sync.py --check` against that commit after a local one-line change of `trxtexts.h`: the file is not listed (the change is taken back) | by hand, once |
| S2 | P1 | With the foundation commit that no longer holds the folder, the sync deletes nothing here | `foundation_sync.py <commit> --foundation <tree>`: the only line is `FOUNDATION` | by hand, once |
| S3 | P2 | The foundation is complete without the folder | `git grep update_u2p` finds text only; the foundation has no `ci/lint.sh`, so its own SDK run: `ci/lane.sh sdk unit\|build\|test\|package` | native, build image |
| S4 | P1 | The installer's readers here work as before | `ci/lint.sh host`, units `installer_pages` and `hostcfg`; `git diff` of both installer folders is empty | native |

## §3 Decision

- **D1 The first of the issue's two ways: the folder stays where it is, the sync leaves it out, the foundation deletes it.**
  `foundation_sync.py` gets `OWN = ["vendor/gideon/software/application/update_u2p/"]`; a path under it is taken neither from the
  foundation nor counted as a local file. The docstring and the `FOUNDATION` row of `PROVENANCE.md` name the exception.
- **D2 The second way (a folder of its own outside `vendor/gideon`) is not taken.** It would move 19 files and need new paths in the
  updater's `Makefile`, `make_update.sh`, six tools and tests, `gideon_app.list` and eight patches of `tools/patches/gideon-app`
  (they apply relative to `vendor/gideon`), and the renewal from the Gideon checkout would copy the upstream files back to the old
  place. It gives a person nothing over D1.
- **D3 In the foundation:** delete the folder, `tools/check_host_marker.py` and the line of `link_host_app` (`ci/lib.sh`) that calls it (the
  check stays here, where the updater is); correct the sentence in `PROVENANCE.md` §5.
  `FOUNDATION` here moves with the next sync.
- **D4 Order:** D1 is merged here before the foundation's pull request. The other way round, the next sync with today's tool deletes
  the installer (git has it back, but the run is red).
- **D5 The byte-for-byte copies stay compared** (`cfgfile.*` with `coreapp/src`, `ourfw.h` with `host/app/lib`). A change of the
  original in the foundation now needs the copy here changed in the sync's pull request; the two tests are red until then.

## §4 Out

- The two installer points of #561 are not part of this spec: both are built already with T391 (D8: the line `Board  XC7A50T` /
  `XC7A100T`, `TX_BOARD`; D9: `is_update_name()` knows `TRX64-MC-Install`; patch `0013`). Their emulator scenarios (T391 S10, S11)
  are still open there.
- No change of the installer itself, of its build or of the package.
- `vendor/gideon/VENDOR.md` of the foundation is generated by this repository's scripts and is not edited by hand there.

## §5 Decisions taken while building

None beyond §3. Proven on 2026-12-31 (MultiCore at D1's commit, the foundation at `5db635c0f`):

- S1: with a changed line in `trxtexts.h`, `--check ade40d379` says `3577 files the same, 0 to change`; the change was taken back.
- S2: `--check 5db635c0f` names `FOUNDATION` alone (`1 to change`). Run with `--check`: the record moves with the next sync (D3).
- S3: `git grep update_u2p` in the foundation finds text only (`PROVENANCE.md`, comments in `fm_setio.cc` and `ourfw.h`, the generated
  `VENDOR.md` copies); `ci/lane.sh sdk unit`, `build`, `test`, `package` green in the build image (`CODE_HASH=raw`: the image's grammars
  are not readable for a user other than root; it changes cache keys only).
- S4: `ci/lint.sh host` green, `installer_pages` and `hostcfg` green; both installer folders have no diff.
