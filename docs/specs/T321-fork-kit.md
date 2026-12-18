# T321 — A core author builds, tests, releases and registers a core from core-example without Alex's help

**Status:** BUILDING (2026-12-18: P1-P2 in registry #22, P3-P10 in core-example #11 and on the builder's main, the MultiCore part in its pull
request; open: §5 "Open"). Before: BUILDING (2026-12-17: P3-P9 on local branches). PROPOSED 2026-12-17 (Alex).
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
- D6 (Alex, 2026-12-17, translated): the example's new bitstream is built once by an agent run on the builder, as for T301: "Yes, sure,
  build it."
- D7 (Alex, 2026-12-17, translated): T301's release `bit-example-c3d58c7d91887ee5` (built before the redaction, its `vivado.log.gz` names the
  build folder under the builder user's home) is deleted once core-example #11 is merged: "Yes ok". The new entry was built under `/var/tmp`.

## §4 Out

- Worked examples beyond the minimal template (D2). Alex has a different idea for this, a gateware generator; it is discussed separately.
- The emulator round with a cartridge (a console's game ROM) and a stepped load (A40). Alex (2026-12-17, translated): "The board is enough. It is only
  experimental anyway."
- The load speed of large ROMs from SD/USB: T322.
- The fork's boot ROM: T320.

## §5 Decisions taken while building

### P1, P2 (S1-S3): the registry's `.cor` check

Registry: 566c5fa, 709f92a, 79dbb47, 4cbfd90, merged with registry PR #22 (merge 02f5690c, 2026-12-17). MultiCore: M2, M3 and H1 below, in this
spec's pull request.

- S1 (566c5fa): `tools/sdktools.py` takes `cor_pack.py`, `descrec.py`, `libtab.py` and `gateware/host.toml` from the newest `sdk-X.Y.Z` release of
  `Jondalar/trx64mc-builds` at each run, checked against SHA256SUMS and GitHub's digest. The copies frozen on 2026-12-12 are deleted. S3 (566c5fa):
  publish-entry takes `cor-artifact` and runs step 2 on a build's `.cor` files as a dry run, before a tag.
- S1 (79dbb47): no registry process imports the SDK. `tools/sdkchild.py` runs it in a child: no secret in its environment, `RLIMIT_NPROC` 0,
  `RLIMIT_FSIZE` 0, `PR_SET_NO_NEW_PRIVS` on Linux; the caller is non-dumpable on Linux.
- D5 (the coordinating session, 2026-12-17, on the review of 79dbb47): publish-entry is two jobs in the same reusable workflow; the caller's
  inputs and secrets stay the same. Job `check` has no secret and `contents: read`; it runs all SDK code through `sdkchild.py` and uploads the
  entries as an artifact. Job `send` has the secrets and runs no SDK code; it downloads the entries, compares each entry's url, size and sha256
  with the release asset itself, then signs and opens the pull requests. The child process and the environment scrub stay (check.yml and
  publish.yml use them). No Landlock: the trust root is the one every fork build already trusts, whoever can publish an `sdk-*` release to
  `Jondalar/trx64mc-builds` (fork builds fetch that tarball and run its tools in jobs that hold their own tokens); the registry README says so.
  Stopgap: before the first child the caller records device, inode, size and mtime of `GITHUB_ENV`, `GITHUB_PATH`, `GITHUB_OUTPUT` and
  `GITHUB_STEP_SUMMARY` and stops when one changed after the children ran. Sentences that claimed more than the code does are corrected (the
  child can `execve`; it can truncate, rename and link; the README's "nothing that holds a secret runs after it").
- Built (4cbfd90): `publish_entry.py` `PE_STAGE=check|send`. `check` stops when a `REGISTRY_*` secret is set and writes `entries.json`
  (a new folder, `O_EXCL`) after the children; the artifact name is drawn per call before any SDK code (a caller may call twice in one run).
  `send` calls `sdktools.forbid`, downloads the release's files again with step 1's checks and compares every entry with `entry_of` of its
  file and this call's inputs: url, size, sha256, tag, file, maintainer, repository, state, skip, host id and name; then the entry rules. With
  `cor-artifact` it compares with the build's `.cor` files.
- M2 (the review): the release list gave the first 300 of 727 releases of the builds repository, in no useful order. The newest SDK release
  now comes from `GET repos/{r}/git/matching-refs/tags/sdk-` (every tag), tags matching
  `^sdk-(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$`, highest first, then `GET releases/tags/{tag}`, walked down to the first that is no
  draft, no pre-release and has both assets. Same rule in MultiCore's `tools/sdk_pin.py` (`find_newest`; `--resolve` is what the dispatcher of
  `matrix.yml` runs for T303 D10). core-example's `tools/sdk_pin.py` is not in its `tools/sync_manifest.toml` and lists no releases (no
  `--resolve`), so it has no such limit. `tools/builds.py` pages through every release (no limit); `ci/publish_release.py` reads 5 pages
  only to delete a leftover draft of the tag it publishes, not to find a release.
- M3 (the review): the surface of `cor_pack.py`/`descrec.py` the registry runs, written at the top of the registry's `tools/sdkchild.py` and
  checked on the real files by `tools/test_registry_contract.py` (lint group `sdk`, beside the cor_pack test):
  `cor_pack.descrec` and `cor_pack.libtab` (the imported modules, beside it); `descrec.HOST_TOML_A` (the host.toml it reads);
  `BIT_MAGIC` (bytes); `IDCODE_XC7A50T` (int, a module global that `parse`/`parse_large` and `pack_large` read at call time; the registry sets
  it to the part's IDCODE); `IDCODE_MASK`; `parse(blob)` returning a 2-tuple whose manifest has `kind == KIND_LARGE` and str `id`, `name`,
  `version`, `idcode` (8 lower-case hex digits), `fpga`, JSON-serialisable; `KIND_LARGE`; `CorError`; `scan_config(data)` giving
  `(idcode, axss)`; `pack_large(cid, name, version, bit, app, fpga=, desc=, pre=, post=)`. The container the registry's `corhooks.py` reads
  itself: `TRXCOR01`, records in rising order, the manifest first, hooks as records 9 and 10 with `pre_size`/`pre_sha256`/`post_size`/`post_sha256`.
- Lows (the review, 4cbfd90): `newest()` and `newest_release()` skip pre-releases; leading-zero tags do not match; the child's stderr is
  relayed between `::stop-commands::<token>` and `::<token>::`; `sdk_error` and `ToolError` texts pass `safe()`, which also escapes `##[`;
  `checkpr.py` and `checkall.py` drop `tools/` from `sys.path`; no child as root on Linux; a failed `ready()` is kept; tarball members are
  regular files or folders only (links refused), the unpacked files at most 64 MiB.
- H1, open until the registry branch is on main: core-example's `registry_check` and `registry` jobs pin the registry commit that lands on
  main. Jondalar/TRX64U-MultiCore's selected-actions policy lists commits: it must allow that publish-entry commit and the new action pins
  (`actions/checkout` 3d3c42e5 v7.0.1, `actions/download-artifact` 9000827c v8.0.2, `actions/upload-artifact` cf430e03 v7.0.2) before
  `registry.yml` moves its pin.
- H1, MultiCore part done 2026-12-17: registry PR #22 merged as 02f5690c (a merge commit, so 79dbb47 and 4cbfd90 are on main; its `publish.yml`
  run on main green). The selected-actions policy of Jondalar/TRX64U-MultiCore got that publish-entry commit and the three action pins (11 -> 15
  patterns, `gh api -X PUT .../actions/permissions/selected-actions`); `registry.yml` pins 02f5690c on integration. `main` keeps d7420ea until
  the next merge into main, so registry run 50161552884 of v0.3.4 used d7420ea and failed ("amiga.cor fails the registry's .cor check: ... section
  video: 88 bytes"); the registry has no entry of 0.3.4. Main's `cor_pack.py` (the source of sdk-0.6.6) accepts v0.3.4's `amiga.cor` and `c128.cor`
  (checked 2026-12-18). Open: `registry.yml` dispatched for v0.3.4 after the merge (it opens the registry's pull requests). core-example's two jobs move in its T321 pull request.
- Proof (2026-12-17): registry `python3 -I -m unittest`: "Ran 180 tests ... OK" (169 before). `python3 -I tools/checkall.py` with the live
  lookup: "sdktools: sdk-0.6.5 (Jondalar/trx64mc-builds) ... checked", "22 entries, 0 fail". MultiCore `python3 -I tools/test_registry_contract.py`:
  "Ran 4 tests ... OK"; `python3 -I ci/test_sdk_pipeline.py`: "Ran 25 tests ... OK"; `python3 -I tools/sdk_pin.py --resolve`: "sdk_pin=sdk-0.6.5",
  "sdk_pin_source=newer".

### P10 (S12): the registry's items of registry #21

Registry 4cbfd90. Items 5 and 10 are core-example's, built on its own branch.

| # | Item | Where |
|---|---|---|
| 1 | Python 3.11+ (`tomllib`) | README "Run the checks and tests locally"; no `tomli` fallback (four modules read TOML, and `tomli` is no standard module on 3.10 either) |
| 2 | a worked local `checkpr.py` run | README, same section: base worktree, `changed.json`, the command |
| 3, 4 | check a `.cor`; copy name, id, version and IDCODE for way 1 | new `python3 -I tools/corcheck.py FILE.cor`: the pull request's `.cor` check and the entry's lines; README "Way 1" also names the SDK's `cor_pack.py check` |
| 6 | a minimal caller for a core that is not a core-example fork | README "Publish from your release workflow": `on: release` plus `workflow_dispatch` |
| 7 | register without `register.py` | README "Way 2": key, token, `gh secret set`, the `[[maintainer]]` table by pull request |
| 8 | Node 20 note of publish-entry's pins | checkout v7.0.1, download-artifact v8.0.2, upload-artifact v7.0.2, all `node24`, by full commit |
| 9 | the version comes from the `.cor`, never from the tag | README "Publish from your release workflow" |

### P3-P9, P10 (core-example part): the template, the tools and the builder

P3-P9 (the core-example and builder part). core-example: 7fd1936 (P3-P6), a791d19 (P7, P8), f19f407 (the review's findings, P10's
core-example part), merged with core-example #11 (2026-12-17 12:39 UTC). Builder: 36e37c1, 8fd5c82 (the review), on the builder's main. Here:
the core guide's map of the example (S8) and the mouse of S11, in this spec's pull request.

- S4: the stamp is `build/<id>/sdk.stamp`, the `commit` and `base_archive_sha256` lines of the SDK's `VERSION`. Another stamp removes
  `build/<id>/app`, `desc.bin` and `<id>.elf` and says so; `build/<id>/out` (the bitstream) and the stage stay. PASS
  `tests/tools/test_build_scripts.sh` (fake SDK and compiler): "T321 S4 ... the same SDK reuses the app's objects", "another VERSION commit builds
  the app from scratch", "another base archive builds from scratch once, then reuses".
- S5: test_new_core.py checks the seed's `trx64.toml` (name and cores replaced) or a fork's (name kept, the core added); test_registry_register R4
  reads the ids of `[fork] cores`. PASS: a scratch fork (a clone of the branch, origin renamed `upstream`, `tools/new_core.py mycore --repo
  someone/my-fork --four-cc MYCR`, committed): `ci/lint.sh tree` "lint tree: green" (rc 0); `ci/lint.sh core:mycore` green with the two warnings.
- S6: `releases.md`, `pipeline.md` and `registry.md` say a `v<x.y.z>` tag gives the full release `<core>-v<x.y.z>`, published by the pipeline
  (`ci/release.py`: `prerelease=not tv`).
- S7: the fork base is `git merge-base HEAD <upstream main>`; upstream's main is the remote `upstream`, else a remote whose URL names
  `ci/upstream.toml`'s repository, else fetched from `[upstream] url` (default `https://github.com/<repository>.git`). Lint keeps running it
  without `--strict` (a list for the author, not a gate). PASS `tests/tools/test_check_ownership.py` (run by lint tree): O1 a fork tag v0.2.0
  above upstream's v0.1.1, base = the merge-base, the fork's change listed and upstream's not; O2 after merging upstream's main; O3 no remote,
  fetched by URL; O4 `--strict` red; O5 a remote whose owner/name is `<owner>/core-example-foo` is not upstream, a mirror's
  `.../core-example.git` is (owner and name compared exactly, `url_repo`); O6 lint's `ownership_warn` turns a listed path into one warning
  (`::warning::` on GitHub) and a "Path ownership" list in the run's summary. The tests run with `GIT_CONFIG_GLOBAL=/dev/null` and
  `GIT_CONFIG_NOSYSTEM=1`. P5's "lint stays without `--strict`" is the coordinator's decision (review, 2026-12-17): the list is the
  author's, the warning and the summary make it seen.
- S8: the example 0.1.5.
  - CTRL keeps b0 hold and b1 halt; the test picture moves to PICTURE 0x0A2 and the 60 Hz bit is VMODE 0x0A1 b0: the base writes a `reg_bind`
    register whole (`regset_commit`) at every start, which would clear a hold or a mode bit beside it.
  - The setting "Video system" (PAL, NTSC, PAL-60 = System Mode 0, 1, 2) runs `example.set_system`: `board->video_set_system` and VMODE b0, no
    `io->video_format` (#8's correction). The start hook applies the stored setting once more (`settings->find` / `apply`): the place for a fixed-system
    core's two calls. init sets CTRL b0, release clears it (read, change, write).
  - The raster: two flops of VMODE b0 into `sys_clk`, 10-bit dots, 501 x 263 or 504 x 312 dots of 4 `sys_clk` (59.82 / 50.12 Hz).
  - `rtl/example_jrd.v` is the GameBoy fork's `trx_jrd.v` (1251671), renamed, with the read port of `example_regs` shared as there.
  - The unchanged-template mark is core.toml `template` = `trx64cfg.template_hash(<id>)` (the folder without core.toml), written by `new_core.py`;
    lint warns (also as a GitHub annotation), `ci/release.py` starts the release text with "Unchanged example" and sets `"template": true`.
    The icon check is a warning too: a fresh fork stays green. Neither is a build value (`ci/keys.py` reads core.toml's build keys only).
  - The core guide's section "A clock of the core's own" (core-example's own `docs/upstream/core-guide.md`, not synced; MultiCore's
    `docs/dev/core-guide.md` has no PLL text): from `cpu_clk`, RST = `cpu_rst`; from `sys_clk`, RST = `sys_rst | mc_halt_s[1]`, because
    `sys_rst` hides mmcm_sys's lock loss during a video mode change (top.v `mc_reconf`; mode_ctl.v S_HALT to S_I2C raises halt before
    `sys_en` drops); the VCO range must hold for every `sys_clk` the modes give; never 0. The domain from LOCKED; a wait across the clocks
    with a time limit, and `cw_ack` always answered. The example has no PLL (only `sim/l2/unisim.v` models one).
  - `example_jrd.v`: each toggle moves one clock of its own after its data (`rq_go` in `sys_clk` after `rq_off`, `dn_go` in `cpu_clk`
    after `word`): the clocks are asynchronous groups, so the far side may sample the toggle in the clock the data changes. The GameBoy
    fork's `trx_jrd.v` (1251671) has the old code.
  - Reset and Restart Core as `coreapp/src/boot.cc` does them (`example-core.md`, `example.cc`, `updates.md`): Reset = init, the reset-time
    settings, the reset time, release; Restart Core = the `cold_start` hook, then init, the ROMs, `after_roms`, every setting, the reset
    time, release; neither runs `start` again.
  - The template mark hashes what `new_core.py` copies, and it copies only the files git tracks (`git ls-files`; outside git the whole
    folder): an untracked file in the author's `cores/example/` never reaches the copy or its mark. PASS `test_new_core.py` "only the
    files git tracks are copied".
  - The app's host test `app/tests/test_example.cc` (fake base: io, board, settings) is built and run by `ci/lint.sh core:<id>` where a host
    C++ compiler is installed; `new_core.py` renames it.
  - PASS `cores/example/sim/l2/l2.sh` (Mac, Verilator 5.052): every check ok, among them "PICTURE = 1: the picture is the grid", "raster: 504 x
    312 ... (50.12 Hz)", "raster: 501 x 263 ... (59.82 Hz)", "init's hold (CTRL b0): the machine is in reset (STATUS b0 = 1), no frame",
    "release (CTRL b0 = 0): the machine runs again", "JTAG reads the window as the app does (trxdbg trx: ident, video.fb_base)", "JTAG and the
    app read the window at the same time, each its own word"; "pass l2 example"; the three controls fail as they must. PASS `test_example: ok`
    (14 checks, `ci/lint.sh core:example` green). PASS `tests/tools/test_new_core.py`: six renamed RTL files, `test_tcore.cc`, "core.toml
    template marks the unchanged copy (True) and a changed icon ends the mark (False)".
  - Not run: the emulator round of the example (needs the RISC-V compiler with newlib or the build image; neither is on this Mac). The
    example's bitstream key moves (its RTL and core.toml `rtl`); with `[vivado] host = "none"` core-example's pipeline is red until the entry
    of the new key is built and published once (as for T301). No Vivado run was made.
- S9: the builder publishes a failed, cancelled or timed-out build of a row with `fail_logs` (only `gameboy`) as the pre-release
  `bitlog-<entry>-<claim time>` in the row's releases repository: `build.log.gz`, `vivado.log.gz`, `utilization*.rpt`, `timing.rpt`,
  `route_status.rpt` from `build/<id>/out`, else the stage folder; the status and the rejection link it; a later failure replaces it, a green
  publish deletes it, and every poll of the row deletes those whose build started 14 days ago or more (the tags listed by
  `git/matching-refs/tags/bitlog-`; a tag left without its release goes too). A unique tag per build: an immutable repository never takes
  a deleted release's tag again. What a log can carry: the tee starts at the fork's own command (`keep_log`, only for a row with
  `fail_logs`), that command runs with no variable of the runner or the job (`ACTIONS_*`, `GITEA_*`, `GITHUB_*`, `RUNNER_*`, `IN_*`, `SRC_*`,
  `FW_*`, `UK_*`, `GB_*`, `*TOKEN*` unset), a failed fetch is one fixed line without git's output, and every copied file passes
  `redact_line`: the builder's Gitea and source URLs and their hosts become `<internal>`, `://user@` loses the user, RFC 1918 addresses and
  GitHub tokens are replaced, a line naming a job variable is dropped, `/cache/` becomes `<cache>/`, Vivado's `# Running On`, `# Current
  directory` and `| Host` lines keep only their label. The fork's green path does the same to its reports and `vivado.log.gz` (core-example
  `ci/bits.py` `redact`, the header lines). Not known here: whether act_runner puts `ACTIONS_RUNTIME_TOKEN` into the step's environment;
  `build.sh` unsets it either way. PASS builder `test_fork_row.py` (48 tests: failure, cancel, timeout, an approved outside build, green
  unchanged, other rows unchanged, the filter's rules, the clean environment, the fetch line, the sweep each poll), `test_publish.py` (18),
  `test_poll.py` (71), `test_sources.py` (33); core-example `tests/tools/test_build_scripts.sh` "T321 S9 bits.py stage". The fork's Vivado jobs (host `local`, `ephemeral`) upload
  `logs-vivado-<id>` / `logs-vivado-ephemeral` with `if: always()`, from `out/` and the stage folder (A41); not named `vivado-*`, which
  bits_publish takes as entries. Not run: a forced failing build of a real fork on the builder, and the deletion of a release and its tag with
  the row's token against GitHub.
- S10: actions/checkout v7.0.1, actions/cache v6.1.0, and with them actions/upload-artifact v7.0.2 and actions/download-artifact v8.0.2 (both
  were node20 too, so the scenario needs them), each by its commit; all `node24`. The runners' pinned 2.338.2 is above node24's 2.327.1.
  `ci/check_workflows.py` PASS. Not run: a run's annotations (needs a push).
- S11: Rick's notes against e6d295c. Items 1 (`mkdir` before `vivado -log`), 2 (`docker run --init`, the exit-124 line), 5 (`l2.sh` runs in
  `stage/host`), 6 (tb_l2.cpp's header), 7 (`PLLE2_BASE` in `unisim.v`) and 9 (a relative `--bit`) were fixed by T301: PASS
  `tests/tools/test_build_scripts.sh` S1, S2, S5, S6, S8 and `tests/sim/pll_model.sh` "PASS pll_model n0=400 n1=200 n2=100" (on the Mac with
  fakes, not in the build image: no docker here). Item 3 (zicsr) stays as T301 D2 decided (the build image's compiler; the guide's row).
  Item 4 is out (D2). Items 10 and 12 are S8. Item 11 (a mouse reaches a core without "mouse" in `caps`): an app linked without the mouse
  library registered no mouse sink, so the USB driver handled each report itself (`process_mouse_report`: cursor keys in the default mode,
  port 1); `coreapp.cc` now registers a sink that drops every report after `libtab_init` when no table "mouse" is linked (generic, D24).
  PASS `tests/coreapp/test_mousenav.py` (11 checks, among them "coreapp.cc registers it after libtab_init when no mouse library is linked").
  Not run: the RISC-V build and the board. A core gets it only with the next SDK release (0.6.7): the core lanes link the pinned, published SDK
  (`ci/lane.sh`), so the merge changes no `.cor`. Then a USB mouse does nothing in the in-tree cores without the mouse library, which since
  T239.3 L-1 (v0.3.0) ran the driver's own path (port-1 buttons and pots, cursor keys): apple2, atari800, c264, coleco, cpc, ddt_novic, defender,
  diag, neogeo, nes, pet, snes, ti99, vc20, zx (trx64u links "mouse" and keeps it). That is T104.1 5.6's design; the release notes of that SDK's
  first package name it.
- S12 (core-example's part): `trx64.toml` `[registry] repository = "trx64-mc/registry"` with a comment that says what publish does and that
  `tools/register.py` turns it on (#21 item 5); `docs/upstream/registry.md` "A fork whose pipeline stays off" (`gh workflow disable`
  `pipeline.yml` and `vivado-sweep.yml`, a release workflow of the fork's own as the caller, #21 item 10). PASS core-example
  `test_registry_register.py`.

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

**Open (2026-12-18).** S2: the GameBoy fork's `gameboy` and `gba` are 0.2.0 in the registry, and its `pipeline.yml` still pins d7420ea. S3: a
core-example main run with the check step, and a red unit for a bad `.cor`. S8: the example's emulator round. S9: a forced failing build. S10: a
run's annotations. S11: SDK 0.6.7, the RISC-V build, the board. H1: the registry entries of v0.3.4 (above). The follow-ups of registry #26 (items
5, 8, 12) are registry #29 and core-example #16. D6 and D7 are done: trx64-mc/core-example has the releases
`bit-example-9745a4726b8cb09a` and `bit-example-cc776c14db439aa1`, and `bit-example-c3d58c7d91887ee5` is gone (checked 2026-12-18).
