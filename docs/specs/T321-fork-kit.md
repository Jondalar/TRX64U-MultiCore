# T321 — A core author builds, tests, releases and registers a core from core-example without Alex's help

**Status:** PROPOSED (2026-12-17, Alex).
**Repo:** three repositories. trx64-mc/registry (its checks), trx64-mc/core-example (template, tools, CI), and TRX64U-MultiCore for every
core-example file that is a synced copy of a MultiCore file (`tools/sync_manifest.toml` in core-example names them; such a file is fixed at
its source here and reaches core-example by the sync).
**Number:** T321 (registry: the table in `TODO.md`).
**Origin:** Alex, 2026-12-17 (translated). The goal: "I want to set it up as a project so that I can look after the host, the registry, the SDK
and the further development of the host and the platform itself, and other people can build cores, as autonomously as possible, without me
having to take care of something all the time." On the list below: "Then do your fork-kit thing, please." Sources: core-example issues #7, #8, #10
(OldMan2525 / IG-11), the GameBoy fork's audit (`docs/coreexample-audit.md` in Jondalar/TRX64U-MC-GameBoy; items A18, A28, A30, A31, A34-A36,
A41, A45), and the registry run 50017895830.
**Depends on:** T303 D10 (the newest SDK release is found by name), T320 (the fork's boot ROM, built separately).
**Milestone:** M3.

---

## §1 The problem

A core author who forks core-example meets the same faults one by one, and each costs a round with Alex or with us. Checked against
core-example main e6d295c and registry main on 2026-12-17:

- P1 The registry checks a `.cor` with a hand copy of `cor_pack.py`, `descrec.py` and `libtab.py`, frozen on 2026-12-12 (`tools/vendor/SOURCE`).
  It refuses base 4.2's job flag, so gameboy-v0.2.1 and gba-v0.2.1 got no entry (run 50017895830). A fork's tag pins the registry commit
  (`uses: ...publish-entry.yml@<commit>`), so a re-run of an old tag keeps the old copy.
- P2 The registry's check runs only after the full release is published: a release can exist that the registry refuses.
- P3 `tools/pack_core.sh` reuses objects compiled against the previous SDK after `sdk_pin.py --fetch` moved the pin (the unpacked SDK keeps
  its release timestamps); those packs hung on the board (#7, part 2).
- P4 `ci/lint.sh tree` fails in every fork: test_new_core expects the seed `trx64.toml`, test_registry_register R4 expects
  `core_ids == ["example"]` (#10). `docs/upstream/releases.md` says in one place that a `v` tag makes a full release and in another that
  it makes a pre-release (#10).
- P5 `check_ownership.py` compares against the newest `v*` tag, which is the fork's own after its first release, so it lists no upstream path;
  lint runs it without `--strict`, so it is always green (A45).
- P6 The template core teaches what every fork has to unlearn:
  - it starts at PAL 50 Hz and has no 60 Hz path (#8, Rick's verified recipe);
  - its init and release hooks are empty, so Reset and Restart Core do nothing (A34);
  - `trx_j_rdata` is tied to 0, so trxdbg reads zeros (A31);
  - `tb_l2.cpp` drives `cw_*` without the host's two register stages, so a busy-bit timing bug passes the bench and fails on the board (A36);
  - `new_core.py` copies the example's icon and lint checks only that the file exists (A35);
  - a new core is pre-released under its new name with the example's content and nothing marks it as the template (A30);
  - nothing says how a core's own PLL is connected (Rick's intv: a PLLE2 behind the host's MMCM with RST tied to 0, #392 comment).
- P7 A fork's Vivado build on the builder that fails gives one status line, no log and no utilization report (A28); logs are uploaded only on
  `failure()`, so a cancelled or timed-out build leaves none (A41).
- P8 `actions/checkout` and `actions/cache` pins give the Node 20 deprecation note on every run (A18).
- P9 Rick's build notes (`NOTES-for-Alex.md` in OldMan2525/intv-trx64u; core-example #1, closed): `build_core.sh` starts Vivado's log before its
  folder exists; `build_local.sh` runs Vivado without `docker run --init` (zombie hang after synthesis); `pack_core.sh` refuses a relative
  `--bit`; `l2.sh` runs from the wrong folder for `$readmemh`; `sim/l2/unisim.v` has no `PLLE2_BASE`. Each is checked against e6d295c;
  what is still there is fixed.
- P10 The first outside maintainer's notes (registry issue #21, OldMan2525, 2026-12-17): the registry README does not say that the tools need
  Python 3.11 (`tomllib`), how to run `checkpr.py` locally (base checkout, `changed.json`), how to check a `.cor` and copy name, id, version
  and IDCODE from it for way 1, how a minimal caller of publish-entry looks for a core that is not a core-example fork, how to register without
  `register.py`, or that the entry's version comes from the `.cor` and never from the tag. publish-entry's action pins give the Node 20
  note. core-example's `trx64.toml` still names `Jondalar/TRX64U-MC-CoreRegistry` with the comment "Off until the registry repository
  exists", and `docs/upstream/registry.md` does not say how a fork that keeps its pipeline off disables `pipeline.yml` and
  `vivado-sweep.yml`.

## §2 Scenarios — what proves it is solved

| # | Solves | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | The registry's `.cor` check takes `cor_pack.py`, `descrec.py`, `libtab.py` and `gateware/host.toml` from the newest `sdk-*` release at each run (checked by its SHA-256), not from a vendored copy; a pinned old publish-entry commit gets the same tools | registry unit test; the check over every entry in `cores/` today passes |
| S2 | P1 | gameboy and gba 0.2.1 (base 4.2) pass the new check | registry check on their release assets |
| S3 | P2 | A fork's main build runs publish-entry's `.cor` check (dry run) on the `.cor` it built, so a refusal shows before a tag exists | core-example pipeline: the check step in a main run; a bad `.cor` makes it red (unit) |
| S4 | P3 | `pack_core.sh` rebuilds the app from scratch when the SDK identity (VERSION commit or base archive SHA-256) differs from the stamp the last build wrote | unit or script test: pin moved, objects rebuilt; pin unchanged, reused |
| S5 | P4 | `ci/lint.sh tree` is green in a fresh fork whose `trx64.toml` names another repository and core | a scratch fork made with core-example's own scripts, lint run |
| S6 | P4 | `releases.md` says one thing about a `v` tag, the thing the pipeline does | doc read against `ci/` |
| S7 | P5 | `check_ownership.py` compares against the merge-base with upstream main | unit test with a fork tag newer than upstream's |
| S8 | P6 | The template: a START hook and the 60 Hz raster follow System Mode as in #8 (picture_set_system, an own register bit, raster 501 x 263 / 504 x 312, 10-bit counter); init/release hold and release the machine; `trx_j_rdata` reads a register; tb_l2 drives `cw_*` through two register stages; lint compares the icon with the example's; a fresh core is marked as unchanged template; the core guide says how an own PLL is reset | l2 bench and app unit of the example; emulator round of the example at 60 Hz |
| S9 | P7 | A fork's builder build gives its log and utilization report back to the fork, on failure, cancel and timeout too | a forced failing build of a scratch fork |
| S10 | P8 | No Node 20 note in a core-example run | a run's annotations |
| S11 | P9 | Each still-present item of Rick's notes fixed | the scripts run once in the build image |
| S12 | P10 | Each item of registry #21 is fixed or answered in the registry README, publish-entry's pins, core-example's `trx64.toml` and `docs/upstream/registry.md`; the issue is answered item by item | doc read; the registry's and core-example's lint; a run without the Node 20 note |

## §3 Decisions

- D1 (Alex, 2026-12-17, translated): "Then do your fork-kit thing, please."
- D2 (Alex, 2026-12-17, translated): the example stays minimal: "the example, A, yes, I would say we leave it minimal for now." No worked
  examples of sound, input, a ROM in DDR2, a save file or mounts (A6, A38) in this spec.
- D3 (Alex, 2026-12-17, translated): forks get their builder logs: "I think that is no problem, because with the Hetzner server we see the logs
  too."
- D4 (Alex, 2026-12-17, translated): no emulator round with a game ROM for forks (A40): "The board is enough. It is only experimental anyway."

## §4 Out

- Worked examples beyond the minimal template (D2). Alex has a different idea for this, a gateware generator; it is discussed separately.
- The emulator round with a cartridge (a console's game ROM) and a stepped load (A40). Alex (2026-12-17, translated): "The board is enough. It is only
  experimental anyway."
- The load speed of large ROMs from SD/USB: T322.
- The fork's boot ROM: T320.

## §5 Decisions taken while building

(filled in while building)

**Regression and fix, 2026-12-17 (core-example #14, #15).** P8's action bump in core-example `a791d19` ("T321 P7-P8") moved `actions/download-artifact`
from v4.3.0 to v8.0.2 (`matrix.yml`, `pipeline.yml`). With `pattern: deliver-*`, v8.0.2 puts a single matching artifact straight into its path (v4.3.0: a
subfolder per artifact), so in a fork with one core the glob `"$RUNNER_TEMP"/deliver/deliver-*` stayed literal and `ci/release.py prerelease` stopped with
`FileNotFoundError: '/__w/_temp/deliver/deliver-*/deliver.json'`; the step stayed green (the container's `sh -e` has no pipefail, the output went through
`| tee`). Found by the MSX fork (Jondalar/TRX64U-MC-MSX run 50152277195, `cores = ["msx"]`); the GameBoy fork has two cores and never hit it. Fix,
core-example #15 (merge `f3170d84`, 2026-12-17 21:21 UTC): `ci/release.py prerelease` takes the folder - one that holds `deliver.json` is one core, else
each subfolder that holds one, none stops with a message; the step writes its output to a file without a pipe and goes red when `release.py` fails; new
unit `tests/tools/test_release_dirs.py` in `ci/lint.sh tree` (one core flat, two cores in subfolders, none); the PR: "`ci/lint.sh tree`: green". A fork
takes the fix with the tag that carries it (`v0.1.5`). Found the same day, core-example #14 (merge `af8ded8d`, 21:21 UTC): `tools/build_local.sh` ran
`ci/bits.py stage` and `publish` in the build image as the caller's user, and the image's `/opt/codehash/grammars` is root's (mode 0700), so the key failed
(`code_hash: grammar 'bash' is not in the local cache dir /opt/codehash/grammars`) after a 20-minute Vivado build of #13 (`bit-example-cc776c14db439aa1`),
without an entry and a publish. Fix: the two steps run in the image as root, with git's `safe.directory`, and `build/` is given back to the caller; the
PR's proof on the builder: `inbuild python3 -I ci/bits.py stage example ...`: "staged example-cc776c14db439aa1", exit 0, the entry belongs to uid 1000,
no file of the checkout belongs to root. The pipeline is not affected (its container runs as root).
