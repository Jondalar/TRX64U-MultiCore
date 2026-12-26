# T334 — Every large core is built from one maintained set of gateware building blocks, and a generator makes a new core from them

> **2026-12-21 — Scope correction.** [T342](../T342-developer-platform.md) replaces D9 and D10 and owns bootstrap, distribution and updates. Earlier starter and mandatory base assumptions are historical. T334 owns the Foundation block inventory and interfaces.

**Status:** DONE (2026-12-26). The kit and `trx64mc-cli` are released (T342); the Atari Lynx core, made with them, passed on a board on 2026-12-25 (T361). #458 closed.
**Repo:** TRX64U-MultiCore (where the building blocks are kept) and `trx64-mc/core-example` (how they reach a core in its own repository).
**Number:** T334 (registry: the table in `TODO.md`).
**Origin:** Alex, 2026-12-20, after the core-example sync stopped at `host/app_input.v` (T284): "ok, then it stays like that. First item
for 0.3.7: Gateware Building Blocks and Core Generator" (translated). Before that, the same evening (translated): the core-example is the
template and at the same time the distribution channel, so that a core gets the basic gateware building blocks and the SDK by an update;
"What we did not do is set up a gateware kit from which all large cores draw. But that would be the second step, we only deferred it."
**The picture (Alex, 2026-12-20, issue #458, translated):** "What I imagine under the gateware kit is relatively simple. Everything we have built so far in
gateware, sorted by classes or groups, and then a Python script, or we make another proposal, whatever is better, I have no idea, whatever helps, so that one can
say, as a human and also as an LLM: I want to port a core here, it needs the following things and it brings the following things. And then, in a kind of
onboarding, I would suggest as heuristic and deterministic as possible, the gateware building blocks are put together. And with that a first Vivado can be
tested, to see whether it works. The rest from then on is the business of the person or the LLM who builds in the fork repository. And with that I ask myself
whether that should not be the master repository, or the master for everything, and our host also draws its building blocks from there. That would be, I think,
the cleanest solution for everything."
**Depends on:** T284 (large cores only, flat host), T279.1 (core-example: P-4 host copy and blocks, P-8 upkeep, D3, D6), T164 3a Q1
(copies instead of links), T303 (the SDK pin push into the example).
**Milestone:** 0.3.7.

---

## §1 The problem

A large core is one full bitstream: the parts every core needs (HDMI and the A/V port, DDR2, the RISC-V system with the menu app, USB,
network, buttons, pins) and the core's machine, which the top-level file `top.v` instantiates as the module `layer2`
(core-example `blocks/host/top.v:1677`: `layer2 l2 (`).

- **P1 No maintained home for the large-core host.** T284 G2 (b21b5ca1b, 2026-12-19) took the `layer2` instance out of MultiCore's
  `host/top.v` (976 lines, no `layer2`), because the menu bitstream holds no machine, and deleted 8 host files that served it
  (`app_input.v`, `c64_text.v`, `cart_fill.v`, `dfx_decouple.v`, `pktport_host.v`, `portlock_clk.v`, `reu_ddr_map.v`, `uci_unit.vhd`); 9 more
  changed for the menu (`top.v`, `ultimate_sys.vhd`, `hdmi_out.v`, `pins.xdc`, `gideon_vhdl.tcl`, `av_rgb.v`, `pix_layer.v`, `rv_dcache.vhd`,
  `rv_icache.vhd`). 47 of the host files the example takes are unchanged since 2fa7d7f0. A top with the `layer2` instance now exists only as
  copies: 14 in MultiCore (`cores/{amiga,amiga1200,c128,c264,c64scpu,cpc,diag,neogeo,nes,pet,snes,vc20,zx,zxnext}/mono/host/`) and one in
  the example (`blocks/host/`, as of MultiCore 2fa7d7f0). A fix to a shared part reaches none of them by itself.
- **P2 The distribution channel is cut for the host block.** The example's `tools/sync_from_multicore.py` took `blocks/host/` from
  MultiCore's `host/` (T279.1 P-4); since T284 it stopped there. Core-example PR #25 keeps `blocks/host/` and `blocks/contract/` as they are
  until this spec gives them a source; `common`, `gideon`, `icepi`, `tools` and the SDK keep flowing.
- **P3 A new core is a copy of the example.** `tools/new_core.py` of the example copies `cores/example/` under a new name. What a
  "core generator" makes beyond that (which blocks, which machine skeleton, repository and pipeline) is not decided.
- **P4 The gap that caused P2.** T284's list of every place that changes (§5 of T284) had no row for the example's sync, although
  T279.1 names T284 D1 as a dependency; the reader of `host/` outside MultiCore was not checked.

## §2 Scenarios — what proves it is solved

The blocks pin (D5, D6; Alex 2026-12-21 "then do it", translated: the machinery is ours, so the scenarios are written here, not asked):

- **S1** trx64-mc/core-example: the stage of the example built from the pin (`tools/build_core.sh example --stage-only`) holds the same
  files with the same bytes as the stage built from its copied `blocks/` before (`diff -r` of the two stages, the `FROM` files aside); then
  `blocks/` is deleted. Proof: the diff output (empty) in §5.
- **S2** each fork (atari800, apple2, ddt_novic): the same diff of its stage before and after its merge of upstream main; a file of its own
  that is a byte copy of a foundation file becomes a lock line. Proof: the diff output per fork in §5.
- **S3** a fork's pipeline builds its bitstream from the pin and makes its `.cor` (a green run of the push after S2). Proof: the run number.
- **S4** moving the pin (`tools/blocks_pin.py <commit>`) rewrites the lock's sha256 values from the new foundation commit and names every
  changed line; the content key of a core moves only when one of its locked files changed. Proof: the unit test (made-up foundation trees).
- **S5** lint is red for a tracked file that is a byte copy of a file of the pinned foundation's blocks (licence texts excepted). Proof: the unit
  test (a made-up tree).
- **S6** a fetched file whose sha256 differs from its lock line stops the stage. Proof: the unit test of S4 (one changed byte).

## §3 Decision

- **D1 (Alex, 2026-12-20).** The first item of 0.3.7. Until it is built the example keeps its host block as of 2fa7d7f0 ("ok, then it
  stays like that", translated).
- **D2 (Alex, 2026-12-20, translated).** The SDK and the gateware building blocks go into an SDK foundation repository from which all others draw
  (the MultiCore host, the core-example, the forks), "so that we do not always have all the gateware building blocks in the forks". The cost of working in
  two repositories falls on us: "basically only we do that".
- **D3 (Alex, 2026-12-20, translated), the order.** "Will you create the repo? Then sort the SDK and the gateware building blocks from MC in there, then build
  the fix for the SDK, and the FW session should get the SDK from there. And after that we switch over step by step. CoreExample then also gets the SDK
  from there, and with that the forks get it at the update to upstream main." The fix is T335's.
- Idea (Alex, 2026-12-20, translated): "maybe we can find out from the registry or the forks what other gateware building blocks are there".
- **D4 (Alex, 2026-12-21, translated), the forks deliver blocks.** "They should A) take the SDK from the org repo too, B) check whether they still have
  gateware building blocks to deliver there" (to GBDev, Kawari, TRX64U-FW, MSX). On the Game Boy and GBA blocks (Game Bub, CERN-OHL-S-2.0): "No, Game Boy
  is released just like reDIP-SID, and Game Bub is welcome to ask us to take it offline because of the CERN licence." A delivery is a pull request to
  the foundation in the format of `blocks/INDEX.md`; the maintainer reviews and merges.
- **D5 (Alex, 2026-12-21, translated), the blocks pin first.** T336 D5: the cores leave MultiCore for repositories of their own (T336, T337) only
  after a repository can read the foundation's blocks by a pin ("Yes, definitely so"). So the first piece of this spec is the blocks pin: a file
  that names the foundation commit, a fetch that puts the named blocks into the build, a lint that refuses a copy of a foundation block. Then
  the consolidation the contributions showed: one shared block where the foundation holds near copies (the 11 pixel writers inside the machine
  blocks, two YM2149 blocks), then the generator.
- **D6 (coordinator, 2026-12-21), the shape of the pin.** The foundation keeps a block's files flat; the same file is read from different
  places by different cores (T80 at `cores/zx/rtl/T80/` for zx, at `cores/c128/z80/` for c128; 95 of 1,286 files have more than one place
  in MultiCore at the origin commit). So the place is the consumer's, not the block's: each core of a repository has a lock,
  `cores/<id>/blocks.lock`, one line per staged file: the path in the stage, the foundation file (`<group>/<block>/<file>`, a variant by its
  `variants/<tag>/` path) and its sha256. The repository's `blocks.pin` names the foundation repository and commit, where the files are fetched
  from (`codeload` tarball of the commit, cached by commit); the lock's sha256 values, in the consumer's git, are what the stage must hold.
  The first lock is made from the files the repository holds today (matched by sha256), so the stage stays byte for byte as it was (S1, S2).
  A core's key hashes its lock lines instead of `blocks/<b>`. Overrides keep their paths. The tools live in core-example (forks and new core
  repositories take them from there); the foundation is unchanged by this step. The generator (later) writes locks from block names.
- **D7 (Alex, 2026-12-21, translated), the foundation is the intersection.** "The foundation is not the union of all the specialities and parts
  of all cores, it is the intersection that all cores need. All cores need base building blocks of the RTL, all cores need the SDK, all cores
  need CI/CD, all cores need tests. And everything core-specific lies only in the fork repository, please. Only when 2 or 3 repositories do or
  need something alike can we consider taking it into the foundation. As far as I am concerned the gateware building blocks are still the
  exception, because there we can put out a Lego kit and one does not always have to take all the bricks." (Same day, on core-example: a need
  of one core repository is that repository's change, T336 D12.)
- **D8 (Alex, 2026-12-21, translated), the reference machines.** "Leave the reference machines in, but we do not maintain them any further for
  now." `blocks/reference-machines/` stays as it was imported (T334 §5.1); no tool or core stages from it and no change is carried into it.
- **D9 (Alex, 2026-12-21, translated), a vendor branch in every core repository.** After describing the platform of his day job (a pipeline
  template copied into each repository at creation and refreshed by one command, a tool released normally and pulled by one update command,
  each team resolving its own merge conflicts, "and yes, they keep working without us"): "The core must build *without* needing me/you/core-example."
  Then: "Maybe it makes sense to turn git on its head ... a branch called upstream default. And I have my main ... whenever one wants to,
  one refreshes one's upstream default and then resolves the merge conflicts by hand oneself. Maybe simpler than downloading files with a
  Python script and diffing by hand." And: "If it makes sense that everything lies together on this vendor branch, yes, I find that totally
  sensible. Let us do that. Simply put everything there, the building blocks too, the SDK, the template, everything one needs to build
  core-example plus the foundation material around it, so that I can pick and choose from it the things I want to put my actual core together
  with. And I can bring in other gateware parts from the side too, because it may be a MiSTer core I want to port." Open (asked one at a time):
  how a whole-tree merge and pick-and-choose fit together; who assembles the branch; what of today's pins, locks and lint stays.
- **D10 (Alex, 2026-12-21, translated), the starter's flow.** Confirmed ("Yes"): the starter script in core-example asks once (name, CPU,
  drives, ...), creates the repository with the template, copies of only the chosen blocks and the SDK, as the branch `upstream-default` and
  the start of `main`, and keeps the answers in the repository; the build fetches nothing; `update` rebuilds `upstream-default` (new template,
  new versions of the chosen blocks, new SDK) and the repository merges it, resolving its own conflicts; the pipeline only hints, never red;
  other sources (a MiSTer core) get a vendor branch of their own. The selection changes on the way: "when on the way to the finished core I
  notice, oh, I am missing 13 different cartridge variants, 2 drives, and I do not want this tape stuff, then it simply changes." Pins at build
  time, the override folders and `tools/check_no_copies.py` go.
- Generator language (Alex asked "in which language, Python?"): Python, as the tools around it (`tools/blocks.py`, `core_toml.py`, `sdk_pin.py`).
- Idea (Alex, 2026-12-20, translated), after the generator: a `projectstarter.py`, "only a script, download, start, and it asks, puts the repo locally,
  connects with GitHub, sorts out CI/CD, forks, makes the first build".

Open questions, asked one at a time:
- Where the building blocks live: decided, D2.
- What the onboarding asks and what it produces (the script or another tool).
- Whether MultiCore's 14 `mono/host/` copies move onto the blocks.

## §4 Out

Nothing decided yet.

## §5 While building

### §5.0 The SDK sources moved in (2026-12-20)

The foundation's main (2cecb20) holds the SDK sources copied from MultiCore 79e33b8e2 with MultiCore's relative paths (`coreapp/`, `uicore/`, `app/`,
`host-app/`, `vendor/gideon/software/`, the `ci/` and `tools/` the SDK lane reads, `tests/coreapp`, `tests/ui/ovtest`); one copied file changed
(`ci/apptests.sh`: the cache-key paths that do not exist there). `.github/workflows/sdk.yml` runs unit, build, test, package in MultiCore's CI image
and publishes a release `sdk-X.Y.Z` on a tag of that name (same asset names as the builds repository's `sdk-0.6.8`; not yet exercised). Run
50676322361 green. The package has 3 entries more than `sdk-0.6.8` (`menusim/host/app/lib`: hostsplash.h, ntpstate.h, ntpstate_board.cc, newer on
integration than the 0.6.8 commit). Not wired in: lint, the uicore and hostapp suites. Consumers still pin the builds repository (`tools/sdk_pin.py`).

### §5.1 The gateware sorted in (2026-12-20)

`trx64-mc/sdk-foundation` (public, GPL-3.0, created 2026-12-20), main since d62b889 (merged from `blocks-import`, de002e5): 87 blocks from MultiCore ddeb30a9c (every `block.toml` names it; the gateware is the same at dc8a1e7a6, which the agent's report named) in
`blocks/<group>/<block>/`, each with a `block.toml` (summary, licence, provides, needs, used_by, files with sha256, origin); `blocks/INDEX.md`;
`tools/blocks.py check|index` (passes). Groups: host-platform 14, trx-services 4, cpus 12, video-chips 10, sound-chips 8, io-chips 11, drives-and-buses 5,
memory-and-mappers 5, chipsets 2, reference-machines 16 (one per MultiCore core with gateware). Copies only, no file edited.
- The large-core host is one block with the SNES copy as reference (it matches the most common version in 21 of the 25 files that differ anywhere);
  the 14 copies have 70 file names, 48 identical wherever they exist, 22 differing; 103 deviating files under `variants/<core>/`, one line each in
  `DEVIATIONS.md`; all 898 files of the 14 copies rebuild from the block by hash. The reference is not the newest of everything (vc20 and the example
  are newer in `pix_layer`, `hdmi_out`, `hdmi_enc/hdmi.v`).
- Left out as ROM-like: the ZX Next boot ROM VHDL (`cores/zxnext/rtl/rom/bootrom*.vhd`), `char_generator_rom_pkg.vhd`, `vendor/gideon/roms/chars.bin`;
  not imported: testbenches, `app/`, Vivado reports. No Gideon UltiSID, Copper, lp_filter or sampler VHDL exists under `vendor/gideon/fpga`.
- Checked: `check_public_tree.py --messages --trailers` on a clone of the branch, clean; no IP address or internal path in the files.
- Open (for the design talk): testbenches; the ZX Next boot ROM VHDL; the reference host's file versions (SNES or the newest of each file); the
  `provides`/`needs` words are a first pass, to be reviewed before a tool relies on them.

### §5.2 Provenance (2026-12-20)

Alex, translated: "Don't forget provenance." The foundation's main (766946b) has `PROVENANCE.md` (which MultiCore commit each part comes from, where
MultiCore's per-subtree records are in this repository, what changed here, what was left out, and MultiCore's whole-tree record as it stood),
`LICENSING.md` (the CERN-OHL-S parts by Dag Lem: the reDIP-SID and reDIP CIA/VIA blocks) and `THANKYOU.md`. Later code that follows another source
names it at the code in MultiCore's `PROVENANCE:` form and gets a row there.

### §5.3 MultiCore takes the SDK from the foundation (2026-12-21)

Branch `t334-foundation-sdk`. D3 done for MultiCore: the foundation (`e626fd4`, release `sdk-0.7.0`: T335's screen service, volume mute, base API 4.5) is the
master of the SDK; this repository holds a copy and a pin.
- `tools/foundation_sync.py <commit> --foundation <checkout>` copies the SDK directories (`coreapp`, `uicore`, `app`, `apps/unzip`, `apps/miniz`, `host-app`,
  `host/app/lib`, `vendor/gideon/software`, `tests/coreapp`, `tests/loader`, `host/hdmi_modes.vh`) from a foundation commit, deletes what the foundation does not
  hold, keeps symlinks (`host-app/software/FreeRTOS`), writes the commit into `FOUNDATION`; `--check` writes nothing. First run at e626fd47: 40 files changed
  (T335's `screensvc.*`, `svc_screen.h`, `test_screen.cc` and the files they touch); no MultiCore commit had touched these directories since the import (79e33b8e2).
- Outside those directories only `tools/check_api_doc.py` was taken (it lists `svc_screen.h`; the foundation's provenance line left out). Not taken: `tests/ui`
  (T335's emulator steps, `screenapp`, `screen_vc20.feature`: the foundation's own suite), `tools/test_cor_pack.py` (only a provenance line differs), the
  foundation's `blocks/`, `tools/blocks.py`, workflow and top-level files. `ci/emu_kit.sh`, `ci/ue2emu.sh`, `cores/vc20/app/ue2emu.toml`, `tests/readlog.c` and the
  `tests/hostapp` stubs were identical already.
- `sdk.pin` names `sdk-0.7.0` of `trx64-mc/sdk-foundation` (`tools/sdk_pin.py <release> --repository R`; its default is now the foundation).
- Removed: the matrix jobs `sdk-release` and `sdk-pin-push`, `ci/sdk_release.py`, `ci/publish_sdk.py`, `ci/sdk_pin_push.py`, `ci/test_publish_sdk.py`, the
  dispatcher's `sdk_release` decision and output (the SDK lane runs when the plan or the host needs it), the `sdk-release` exception of `tools/check_workflows.py`
  and `ci/orchestrate.py` (environment `builds` belongs to `prerelease` alone). The pin's key and the package record `sdk_release` stay.
- Evidence: `ci/test_sdk_pipeline.py` (14 tests), `ci/test_orchestrate.py`, `ci/test_dispatch_green.py`, `ci/test_publish_release.py`, `tools/check_workflows.py` (and
  `--selftest`), `tools/check_api_doc.py` (499 symbols), `tools/test_check_api_doc.py`, `tools/test_sdk_api.py`, `tools/sdk_api.py check` pass.


### §5.4 The first foundation release and the switch of the example and the forks (2026-12-21)

- The foundation's main `e626fd4` (T335 merged) is the release `sdk-0.7.0` (run 50691372900: build, unit, emulator, release; files
  `trx64-sdk-0.7.0.tar.gz`, `unzip.u2a`, `SHA256SUMS`).
- A release of the foundation moves the pin of trx64-mc/core-example by itself: job `pin-push`, `ci/sdk_pin_push.py` there (after MultiCore's,
  the pin alone, no sync). It needs the organization's App key (`REGISTRY_APP_KEY` granted to the foundation, variable `REGISTRY_APP_ID`); that grant is
  not made (left to Alex), so for 0.7.0 the job warned and the pin was moved by hand.
- trx64-mc/core-example #26 (merge `4314df0`): `tools/sdk_pin.py`'s default repository and the pin documents name the foundation, `sdk.pin` is
  `sdk-0.7.0`; its pipeline was green (lint, the example's bitstream, app, .cor, emulator).
- The forks atari800, apple2 and ddt_novic took it by an upstream merge (#2 each: `081909cc`, `242014fa`, `97245d2a`), their pipelines green.
- The branch's first pipeline went red in apptests (loader): the loader tests link `libsvc.cc` without `screensvc.cc` (T335); the foundation's SDK lane
  had not run them. Fixed in the foundation first (`31e3f48`: the loader builds link the service, the SDK lane's unit step runs `loader` too; api.md 4.19.5
  says an own-volume core mutes in its hooks, the TRX64U firmware's finding; base 4.5 marked released), then synced here at `31e3f48`.
- The second pipeline went red in apptests (hostapp): `tests/hostapp` (this repository's own, not synced) links `libload.cc` without `screensvc.cc`.
  `run_regload.sh`, `run_hostzip.sh` and `srclist.sh` link it now (regload also gets `app/video` for `trxcanvas.h`); `tests/hostapp/run.sh`
  locally: 86 units (71 tests, 15 controls), rc 0.
- The third went red in the core lanes' unit step: each core's `cores/<id>/app/tests/units.sh` links `libload.cc` (c64scpu also `libsvc.cc`)
  without `screensvc.cc`. All 14 link it now (the harness links a source named twice once). Every build list of the tree that names `libload.cc`,
  `libsvc.cc` or `run.cc` was read in one pass; `tests/coreapp/run.sh` with every group (fast tier) locally: 288 test programs, rc 0.
- 2026-12-21, sdk-0.7.1 (foundation `78648da`, tag run 50758930900): the TRX64U firmware's linker fix (foundation #3: the trap entry's four
  `jal`/`j` targets next to the start-up code, so an app of about 1 MiB links). Synced here at `78648da` with `sdk.pin` in the same change, as
  `tools/foundation_sync.py` asks; core-example #27 moves its pin by hand (the foundation's pin push still has no App key). The foundation also took
  the blocks of GameBoy (#1, after two duplicates were dropped) and MSX (#2, after three were dropped): 102 blocks (T334 D4).
- 2026-12-21, the blocks pin (D6) built: trx64-mc/core-example #28 (merge `8aa33654`): `blocks.pin` (foundation `78648da9`), `cores/example/blocks.lock`
  (201 lines), `tools/blocks_pin.py` (fetch, lock, move, stage), `tools/check_no_copies.py` in lint, `ci/keys.py` hashes the lock, `blocks/` (207 files)
  deleted; the seeds and `docs/upstream/` say so, `docs/upstream/updates.md` has the fork migration (lock before the merge). Evidence:
  - **S1** `diff -r` of the example's stage from `blocks/` (main) and from the pin: `Only in B: contract`; every block file byte-identical; the core's own
    files differ in comments only.
  - **S2** atari800 #3, apple2 #3, ddt_novic #3 (merged): the same diff per fork: `Only in B: contract`. Own byte copies became lock lines (atari800: four
    files of `rtl/6502n/`, the foundation's `cpu-6502n-gideon` variant `icepi`; ddt_novic: `ddt_dots.v`, `ddt_pixw.v` of `ddt-mandelbrot`); lint
    (`tree`, `core:<id>`) green; `check_no_copies` green.
  - **S3** the forks' push runs 50794250388 (atari800), 50794261308 (apple2), 50794271209 (ddt_novic): green, each made its `.cor`. The bitstream came
    by key, not from Vivado: the key changed with its formula while the stage stayed byte-identical, so the existing entry was published again under
    the new key (Alex, 2026-12-21, "1": no Vivado run for the same inputs); releases `bit-example-ef9620a949e59457`, `bit-atari800-7680879e35819000`,
    `bit-apple2-08e0401b8a5aaca4`, `bit-ddt_novic-2d7040d03c2dbb22`, each naming the entry it came from. The new keys were computed locally with the
    pinned code-hash libraries (the example's matched the pipeline's) before any push, since a fork's branch push orders the builder for a missing key.
  - **S4, S5, S6** `tests/tools/test_blocks_pin.py` PASS (made-up foundation trees: a moved pin rewrites only the changed line and moves only that
    core's key; a planted copy is red, a licence text is not; one changed byte stops the stage).
  - Review (one agent, the whole diff): a commit folder without `blocks/` never healed (fixed), stale fetch folders, the override aliases not in the
    key, the contract read from `cores/example` only (all fixed). Added on the way: `core.toml` `rtl` may name a file the lock stages (for the forks'
    moved copies).
  - Other forks of core-example (GameBoy, MSX) were told how to migrate; they do it with their next merge of upstream.
