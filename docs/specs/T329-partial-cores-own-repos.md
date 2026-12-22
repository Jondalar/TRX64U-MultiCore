# T329 — Atari 800 XL, Apple IIe and DDT Look Ma, No VIC are large cores in repositories of their own, made from core-example

**Status:** IN PROGRESS (2026-12-19).
**Repo:** three new repositories `trx64-mc/atari800`, `trx64-mc/apple2`, `trx64-mc/ddt_novic` (the cores, their apps, their pipelines);
core-example (`trx64-mc/core-example`, build features the ports need); TRX64U-MultiCore (the three cores leave the package and then the tree);
the builder repository (one row per new repository).
**Number:** T329.
**Origin:** Alex, 2026-12-19 (translated): "Agents go, own repositories on the core-example base"; "open todos for the partial cores so that
they become large cores"; "They are ported already. So. Own repositories please. With CoreExample as the boilerplate so that the pipelines
are there. Will you do that autonomously?" (the first remark of the last quote is about ColecoVision, TI-99/4A and Defender, T315).
**Depends on:** T284 D4 (#317, #318, #319), T315 D4 (the same way for coleco, defender, ti99), core-example `main` (v0.1.x with the registry
publish, T239.4.5, T239.4.6), release 0.3.5.
**Milestone:** M3.

---

## §1 The problem

From 0.4.x the host has no partition (T284 D1, ADR-0065): a partial `.cor` stops starting. Three of our cores are still partial cores built
inside this repository: `atari800`, `apple2`, `ddt_novic` (`host/layers.txt` partial lane, `ci/test_plan.sh` DFX pairs). Each is a
`layer2_<id>.v` against contract 2, built out of context (`cores/<id>/core_sources.tcl`) and routed into the host's `pb_l2`. A 0.3.5 partial
`.cor` carries host key 3459e2c1 and stops with the next host gateware change, as the 0.3.4 copies did.

core-example builds the same thing flat: `cores/<id>/layer2_<id>.v` against the same contract, the host from `blocks/`, one bitstream per
core (`tools/build_core.sh`), its own pipeline, pre-releases and the registry publish. A core made from it is a large core.

- **P1** Each core needs a repository of its own made from core-example, so that the pipeline, the releases and the registry publish come
  with it.
- **P2** Each core's gateware must build flat in that repository and meet timing. The three cores read files outside their folder
  (`vendor/icepi/6502n`, `cores/ddt_mandel/trx`) and use build features core-example's `tools/build_core.tcl` lacks today: VHDL-2008
  (`atari800`), an include directory and a data file for `$readmemh` (`apple2`'s jt6805 and `6805.uc`).
- **P3** Each core's application and `.cor` must come out of that repository's pipeline: the app as it is (SDK app, `app/sdk.toml`), the
  emulator round of the lane.
- **P4** The cores must be installable: registry entries, so that F5 Download lists and installs them.
- **P5** Each core must run on the board as a large core, as the partial core does in 0.3.5.
- **P6** MultiCore must stop building and packing them once the registry has them, and then drop their code.
- **P7** The pipeline of each new repository needs a Vivado: the maintainer's builder (`[vivado] host = "builder"`), as GameBoy and MSX have.

## §2 Scenarios — what proves it is solved

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P1 | `trx64-mc/<id>` exists for each of the three, made with `tools/new_core.py <id>` from core-example `main`, remote `upstream` = core-example; `trx64.toml` names the one core; the lint of its pipeline is green (`ci/lint.sh`, ownership in fork mode). | the repository's pipeline run, job lint | GitHub |
| S2 | P2 | `tools/build_core.sh <id>` builds the flat bitstream in `vivado-env:2024.1`; WNS >= 0; the entry `bit-<id>-<key>` holds `<id>.bit`, `wns.txt` and the reports. | `wns.txt` of the entry | builder |
| S3 | P2 | core-example builds a core's VHDL as VHDL-2008, reads an include directory and copies a data file into the run, each named in `core.toml`; a core that names none builds the identical design (its key moves once: the build scripts are part of every key, so each core of a fork that merges the change is built once more). | core-example unit tests of `tools/trx64cfg.py` and of the build keys; the example's new entry routed | core-example CI |
| S4 | P3 | The repository's pipeline fetches the entry by its key, packs `<id>.cor` and publishes the pre-release `<id>-<sha8>` on a push to `main`; the core's own app tests pass. | the pipeline run | GitHub |
| S5 | P3 | The lane's emulator round shows the core's menu (F1 Home) in ue2emu. | the round's pictures | GitHub |
| S6 | P4 | A tag `v<x.y.z>` publishes the core's registry entry; after the merge the registry index lists `atari800`, `apple2`, `ddt_novic`. | the index after the merge | registry CI |
| S7 | P5 | On the board, F5 Download installs the core; it starts from the boot menu; keys, picture, sound and one medium (Atari: an `.atr`; Apple: a `.dsk`; Look Ma, No VIC: its scroller) work as in 0.3.5. | board card | board (Alex) |
| S8 | P6 | MultiCore: `pipeline = false` for the three (as T315 D4); the next package carries no `atari800.cor`, `apple2.cor`, `ddt_novic.cor`; the manual points to the registry. | package listing | MultiCore CI |
| S9 | P6 | MultiCore: `cores/atari800`, `cores/apple2`, `cores/ddt_novic` leave the tree with the removal of T315 S3 (one branch); lint, plan and package tests green. | the branch's pipeline run | MultiCore CI |
| S10 | P7 | A push to `main` of each repository with a missing key builds it on the builder (statuses `builder/bits-<id>`, `builder/order`). | the statuses on a commit | builder |

## §3 Decision

- **D1 (Alex, 2026-12-19).** Quotes above: repositories of their own, core-example as the boilerplate, built autonomously.
- **D2 (coordinator).** Names: the core id, in the organization `trx64-mc` (the repository split, T284 D4): `trx64-mc/atari800`,
  `trx64-mc/apple2`, `trx64-mc/ddt_novic`. Public, as core-example. Made by "a start without a fork" (core-example `docs/upstream/fork.md`):
  an organization cannot fork its own repository.
- **D3 (coordinator).** Copies, not links: everything a core reads from outside its MultiCore folder is copied into `cores/<id>/rtl/` of its
  repository (`vendor/icepi/6502n` for `atari800`, the five `cores/ddt_mandel/trx` files for `ddt_novic`), named in its `PROVENANCE.md`.
  The benches (`sim/`) and the app tests come along.
- **D4 (coordinator).** The build features of P2 are core-example `core.toml` keys (`vhdl2008`, `include_dirs`, `data_files`), an upstream
  change by pull request, not overrides in three forks.
- **D5 (coordinator).** Vivado: `[vivado] host = "builder"` (P7). A builder row needs the builder's App `trx64-builder` installed on the
  repository, its environments and the tokens extended to it: the App installation is Alex's. Until the rows run, the first entries are
  built by hand on the builder in `vivado-env:2024.1` under the heavy lock and published with `ci/bits.py publish`, the way
  `docs/upstream/fork.md` §3 names.
- **D6 (coordinator).** Versions: the next minor as a large core: `atari800` 0.2.0, `apple2` 0.4.0, `ddt_novic` 0.2.0.

## §4 Out

Nothing. S7 (board) and S10's App installation need Alex; they stay scenarios of this spec.

## §5 Built (filled in while building)

- 2026-12-19, P1: the three repositories made with core-example's `tools/new_core.py <id> --four-cc A8XL|APL2|DDTN --repo trx64-mc/<id>`
  (start without a fork, D2), created public in trx64-mc, not pushed yet (S1-S4 push only once the entry exists, so the first run is green).
  Each holds the MultiCore core folder of `origin/integration` (`ef96e65f8`): `layer2_<id>.v` against contract 2 (`tools/layer2_ports.py
  check <id>`: "the 247 ports of the contract (version 2)"; the unused `parameter REU_BASE` of atari800 and apple2 removed, the port
  reader takes no parameter), `core.toml` with `rtl` in the order of the old `core_sources.tcl`, `trx64.toml` `[vivado] host = "builder"`.
  Local lint `ci/lint.sh tree` and `ci/lint.sh core:<id>`: green for all three. `newfile`/`newdisk` come from the SDK
  (`base/src/coreapp/src`, byte-identical with MultiCore's `coreapp/src`), not copied.
- P2: core-example branch `t329-build-keys`: `vhdl2008`, `include_dirs`, `data_files` validated in `tools/trx64cfg.py`, passed by
  `tools/build_core.sh`, part of the bitstream key (`ci/keys.py`); tests `tests/tools/test_build_keys.py`. Review findings (path checks on the
  resolved path, `logo/` refused, allowed characters, duplicate data file names, data files copied into the stage) in work.
- P7: builder repository branch `t329-rows` (Gitea): the fork rows as one table, rows `atari800` (`A8_`), `apple2` (`AP_`), `ddt_novic`
  (`DN_`); `pull/run_tests.sh`: 233 tests OK. Environments `vivado` (reviewer: the maintainer) and `bitstreams` created in the three
  repositories; the App protection rule of `bitstreams` waits for the App installation (Alex).
- 2026-12-19 evening, S2-S5: core-example PR #22 merged (08fb396; its run green, Vivado skipped: the example's entry `bit-example-347af7f152d7530e`,
  WNS 0.268 ns, built by hand on the builder and published before the push). Entries built by hand (D5) and published with `ci/bits.py publish`:
  `apple2-b444ecda068870c4` (WNS 0.297), `atari800-aa37ecaa64d87987` (0.125), `ddt_novic-e91341a57d7bdb91` (0.296). First pipeline runs of
  `main`, all green, Vivado skipped: apple2 run 50524289535 (pre-release `apple2-a9469649`), atari800 run 50525930467 (`atari800-926675b9`),
  ddt_novic run 50526004547 (`ddt_novic-07ca56fa`). Emulator round of each run: atari800 and ddt_novic reach F1 Home; apple2 ends on its ROM
  page with the stand-in ROMs (its profile's `[round] ends = "rompage"`).
  Fixes on the way: atari800's 33 Watson `.vhdl` files are named `.vhd` (`build_core.tcl` reads only `.vhd` as VHDL; the first run read them
  as Verilog); the core's 6502n packages are `a8_pkg_6502_*` (the host reads Gideon's packages of the same name into `work`). A review of the
  three ports: findings fixed (stale references, bench paths, pronouns).
- 2026-12-19 night, S6: the publisher keys were deleted on 2026-12-14 (T239.4.5 D8), so: a new private key of the App `trx64-mc-publisher`
  (Alex generated it) as the organization secret `REGISTRY_APP_KEY`, a new signing key as the organization secret `REGISTRY_SSH_KEY` (both
  `selected`: atari800, apple2, ddt_novic) and in Alex's four repositories; registry #41 (the publisher's new public key, Alex merged). Tags
  `atari800` v0.2.0, `apple2` v0.4.0, `ddt_novic` v0.2.0: their runs green, the publisher's pull requests registry #43, #44, #42 merged (#42
  after a rerun of its merge job: three merges at once, "Base branch was modified"). Index `index-t50.json`: atari800 0.2.0, apple2 0.4.0,
  ddt_novic 0.2.0, state experimental, listed stable. S7: the board test page has the four steps (F5 list, install and start each).
- Superseded by the line above: the registry secrets `REGISTRY_APP_KEY` and `REGISTRY_SSH_KEY` (the publisher App's) in the three repositories, then
  `[registry] publish = true` and the tags (S6); the App `trx64-builder` on the three repositories and the merge of the builder branch
  `t329-rows` (S10); atari800's licence: the flat `.cor` joins Gideon's GPL-3 host with Watson's non-commercial files.
- Open (deviation from D3, a question to Alex): the MultiCore app tests of the three cores (72 files with goldens) run only in MultiCore's
  harness (`tests/coreapp`); the repositories do not carry them yet. `ddt_novic` has one stand-alone test (`app/tests/test_ddt_novic.cc`).
- 2026-12-20 evening, S7 on the board (Alex, the board test page, host 0.3.6 `98ad7d53`): Atari 800 XL 0.2.0, Apple IIe 0.4.0 and DDT Look Ma,
  No VIC 0.2.0 install from F5, start from the boot menu (the Atari to its READY or self test, the Apple's boot screen, the demo with its scroller;
  F1 Home names the core) and return to the host menu: all PASS. Not on the cards: a medium (`.atr`, `.dsk`) and sound, so S7 is not complete.
- 2026-12-20 evening (Alex, translated: "do the releases - who else should do them?!"): the three repositories on SDK 0.6.8 (core-example's main
  merged, `partition` dropped from `base_blocks`; pull requests #1, runs green), tags atari800 v0.2.1, apple2 v0.4.1, ddt_novic v0.2.1, their runs green,
  the publisher's registry #49, #51, #50 merged. These .cor need host 0.3.6 (base 4.4). The board cards above ran the 0.6.7 builds.
- S7 counts as passed (Alex, 2026-12-20, translated: "both are done, why test again!").
