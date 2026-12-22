# T336 — The Commodore and Amiga cores live in repositories of their own, made from core-example, with the registry state "maintained"

**Status:** IN PROGRESS (2026-12-21).
**Repo:** six new repositories in `trx64-mc`: `amiga` (the cores `amiga` and `amiga1200`), `c128`, `c264`, `c64scpu`, `pet`, `vc20` (each core, its
app, its tests, its pipeline); `trx64-mc/sdk-foundation` (the shared gateware as building blocks); TRX64U-MultiCore (the cores leave the matrix,
the package and then the tree); the builder repository (one row per new repository); the registry.
**Number:** T336.
**Origin:** Alex, 2026-12-21 (translated): "Wouldn't it make sense now to move the remaining cores into repositories of their own too? Amiga +
amiga1200, C128, C264, scpu, pet, VC20 as 'maintained' in the status. The rest grouped as makes sense? Diag stays here in the repository in my
opinion." On the grouping: "Yes". On two cores in one repository: "GB has 2 cores already!!!" (`TRX64U-MC-GameBoy`: `cores/gameboy`, `cores/gba`).
"OK, write the specs, all of it 0.3.7 too." On contributions: "In the PRs of the other repositories build NO redundancy please. Always check first."
**Depends on:** T334 (the blocks pin, D5), T329 (the way: `tools/new_core.py`, start without a fork, builder rows, registry publish), T334 D2 (the building blocks live in
the foundation), core-example `main`, SDK 0.7.0 (T335).
**Milestone:** M3. Release label 0.3.7.

---

## §1 The problem

MultiCore builds 14 cores in its own matrix (`tools/core_toml.py lanes`: amiga, amiga1200, c128, c264, c64scpu, cpc, diag, neogeo, nes, pet,
snes, vc20, zx, zxnext). The platform goal is that MultiCore holds the host, the registry and the platform, and cores live on their own. The
three cores of T329 and GameBoy/MSX already do. The six Commodore and Amiga cores are the ones Alex maintains; in the registry they are to say so.

What each core consists of today (read from the tree, 2026-12-21):

| Core | App tests (`cores/<id>/app/tests`) | Emulator features (`tests/ui/features_cores`) | Gateware read from outside its folder |
|---|---|---|---|
| amiga | 44 files | 0 | `cores/common/drive_*` |
| amiga1200 | 29 files | 2 | `cores/amiga` (Minimig), `cores/common/drive_*` |
| c128 | 19 files | 5 | `cores/c1541`, `cores/c64u`, `vendor/icepi`, `cores/common/drive_*` |
| c264 | 16 files | 0 | `cores/c1541`, `cores/common/drive_*` |
| c64scpu | 18 files | 1 | `cores/c1541`, `cores/c64u`, `vendor/icepi`, `cores/common/drive_*` |
| pet | 14 files | 4 | `cores/common/drive_*` |
| vc20 | 15 files | 5 | `cores/c1541`, `cores/common/drive_*` |

Each also has `mono/` (its copy of the host files, `build_mono.tcl`, `core.toml`), an emulator profile (`tests/coreapp/emu/profiles/`), its
app (`cores/<id>/app`) and, for several, benches under `sim/`. Every gateware file read from outside the core's folder is already a building block in
the foundation (`chipsets/chipset-c64`, `drives-and-buses/bus-iec`, `drives-and-buses/drive-1541-gideon`, `drives-and-buses/drive-leds-map`,
`chipsets/chipset-amiga-minimig`, `cpus/cpu-6502n-gideon`, `trx-services/*` and others).

MultiCore itself uses vc20 beyond its lane: the host menu's emulator test runs with the `.cor` of vc20, and the overlay test (`ovtest-emu`) uses
vc20's app (`COREAPP_vc20`, `overlay_vc20.feature`, `screen_vc20.feature`).

The parts:
- **P1** Each group needs a repository made from core-example, so that the pipeline, the releases and the registry publish come with it.
- **P2** Each core's gateware must build flat there and meet timing, with the shared gateware taken from the foundation, not copied (no redundancy).
- **P3** Each core's app and its tests move with it and run in that repository's pipeline: every unit it runs in MultiCore today, and its
  emulator features.
- **P4** The cores must be installable from the registry with the state `maintained`.
- **P5** Each core must run on the board from its new repository as it runs from the 0.3.6 package.
- **P6** MultiCore must stop building and packing them once the registry has them, then drop their code; its own emulator tests must keep a core.
- **P7** Each new repository needs its Vivado (builder rows) and its registry credentials.

## §2 Scenarios — what proves it is solved

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P1 | `trx64-mc/<repo>` exists for each of the six, made with `tools/new_core.py` from core-example `main` (start without a fork), `upstream` = core-example; `trx64.toml` names its cores (`amiga`: amiga and amiga1200); lint green. | the repository's lint | GitHub |
| S2 | P2 | Each core's flat bitstream builds in `vivado-env:2024.1`, WNS >= 0; the entry holds `<id>.bit`, `wns.txt` and the reports. | `wns.txt` of the entry | builder |
| S3 | P2 | No gateware file of a block the foundation holds is a copy in the repository: the build reads it from the foundation (by the mechanism of Q1). | a check of the repository's lint (file hashes against the foundation's `[sha256]`) | GitHub |
| S4 | P3 | The repository's pipeline runs every unit of the core's `units.sh` and the core's emulator features; the unit count equals MultiCore's for that core on the day of the move. | the run's unit lines | GitHub |
| S5 | P3 | The emulator round shows the core's F1 Home in ue2emu. | the round's pictures | GitHub |
| S6 | P4 | A tag publishes the registry entry; the registry index lists each core with `state = "maintained"`. | the index after the merge | registry CI |
| S7 | P5 | On the board, F5 Download installs each core; it starts from the boot menu; keys, picture, sound and one medium work as in 0.3.6 (C64 family and VC-20: a `.d64` through the 1541; C264: a `.d64` or `.prg`; PET: a `.prg`; Amiga: an `.adf`; A1200: an `.hdf`). | board card | board (Alex) |
| S8 | P6 | MultiCore: `pipeline = false` for the seven cores, then the next package carries none of their `.cor`; the release carries them from the registry snapshot. | package listing | MultiCore CI |
| S9 | P6 | MultiCore: `cores/<id>` of the seven, their profiles and features leave the tree (one branch), with `cores/c64u` and `cores/c1541` (only these cores read them: `host/layers.txt` lists both under `ignore:`); lint, plan, apptests and package green; the host menu's and the overlay's emulator tests still run (with the core of Q4). | the branch's run | MultiCore CI |
| S10 | P7 | A push to `main` of each repository with a missing key builds it on the builder; a tag publishes to the registry without a hand step. | statuses on a commit, the publisher's PR | builder, registry |

## §3 Decision

- **D1 (Alex, 2026-12-21).** Quotes above: own repositories, the grouping, state `maintained`, release 0.3.7, diag stays in MultiCore.
- **D2 (coordinator).** Names: `trx64-mc/amiga` (cores `amiga`, `amiga1200`: amiga1200 reads amiga's Minimig), `trx64-mc/c128`, `trx64-mc/c264`,
  `trx64-mc/c64scpu`, `trx64-mc/pet`, `trx64-mc/vc20`. Public. Made as T329 D2 (`tools/new_core.py`, start without a fork). Two cores in one
  repository as `TRX64U-MC-GameBoy` does.
- **D3 (Alex, "no redundancy").** Shared gateware comes from the foundation's building blocks, not as copies per repository. How a repository's build
  reads them is Q1.
- **D5 (Alex, 2026-12-21, translated), the order (Q1).** On "(1) wait for a blocks pin and move after it; (2) move now with copies": "Yes,
  definitely so" (1). T334 builds the blocks pin first (a repository names the foundation commit of its blocks, as `sdk.pin` does for the SDK);
  the repositories of this spec are made only after it, and carry no copy of a foundation block from the start.
- **D6 (Alex, 2026-12-21), the app tests (Q2).** "Then 1": one harness for all, from the foundation with the SDK pin; each core's repository
  carries only its own test list (`cores/<id>/app/tests/units.sh`, its test files and goldens). The list names the core's own sources; the
  base's sources come from the harness (one list there), so a new base file (as `screensvc.cc`, T335) reaches every core with one change in
  the foundation instead of one per core. The gateware benches (`sim/`) stay per core.
- **D7 (Alex, 2026-12-21), the history (Q3).** "1.": a plain copy, as T329; the repository starts with one commit and names the MultiCore
  commit it was copied from in its `PROVENANCE.md`; the history stays readable in MultiCore.
- **D8 (Alex, 2026-12-21), MultiCore's own emulator tests (Q4).** "Yes please, with diag. I had thought about that too." The host menu's
  emulator test boots with `diag.cor` (`HOST_EMU_CORE` in `ci/orchestrate.py`), the overlay test runs the SDK example's app on diag's profile
  (`cores/diag/app/ue2emu.toml`, already in `tests/ui/emu.py` CORES); the vc20 features move with vc20. Done in MultiCore before vc20 leaves.
  Follow-up: the foundation runs its own screen and overlay tests on a copy of vc20's profile (`cores/vc20/app/ue2emu.toml` there); once vc20
  lives in `trx64-mc/vc20` that copy is a duplicate, and the foundation needs a machine of its own for these tests.
- **D9 (Alex, 2026-12-21), Vivado on Hetzner.** T278 D10: the new repositories build their bitstreams on Hetzner (`[vivado] host = "ephemeral"`), not
  on the builder, once the organisation holds the Hetzner App and secrets.
- **D12 (Alex, 2026-12-21, translated), a fork owns its tree.** "The idea is to have the SDK and the foundation, and core-example. Then I come
  along and think, I feel like building a core. Look, there is a core example, I'll fork it. Once I've done that, I can build. And when I
  see that core-example has 3 new things, I can make a pull request. How I resolve it on my side is my job, not core-example's. We are
  creating odd, tangled dependencies that make no sense." So a need of one core repository (here: reading the Amiga's Verilog with `-sv`, a
  layer2 module with a parameter list) is that repository's own change of its build files, not a change of core-example (core-example #32
  closed). `tools/check_ownership.py` already only warns in a fork.
- **D4 (coordinator).** Versions: the next minor of each core as its first release from its own repository; `[registry] state = "maintained"`.
- **D10 (Alex, 2026-12-21, translated), the state.** "OK, along with this all C= cores and the Amiga become 'maintained' cores please." The seven
  cores of this spec get `[registry] state = "maintained"` and `experimental = false` in their `core.toml` (all seven are `experimental = true`
  in MultiCore today).
- **D11 (Alex, 2026-12-21, translated), two cores that share files.** "Again! The GameBub code is in 2 cores. So what is different now?" As
  `TRX64U-MC-GameBoy` does it (each core its own `rtl/`; `ddt_regs.v`, `ddt_clk_load.v`, `trx_jrd.v` are in both): a file two cores of one
  repository read is in each core's folder; no key for reading another core's folder. A file of a foundation block comes by the lock, not as a
  copy (D3). The core's own files (what the foundation's `reference-machines/<machine>` holds of it) belong to the repository; that block leaves
  the foundation when the repository is made, so the gateware is in one place.

Open questions, asked one at a time:
- **Q1** Decided: D5.
- **Q2** Decided: D6.
- **Q3** Decided: D7.
- **Q4** Decided: D8.

## §4 Out

- diag stays in MultiCore (D1).
- The showcase cores: T337. The two DDT cores: T338.
- `cores/common` stays in MultiCore: `host/build.tcl`, diag and the showcase cores read it.

## §5 Decisions taken while building

- D13 (Alex, 2026-12-21, translated): "All repositories into the organisation trx64-mc, as atari800 and Apple2." The order is the Todo lane of the board. "When you touch a
  core, scan the issues for something you can clearly do on your own."
- D14 (coordinator, 2026-12-21; replaces D3 and D5): the repositories take the form of T342, every file of the bitstream in the repository (`cores/<id>/stage.toml`), no blocks pin.
  Files that equal a kit file have their source history (`trx64.sources.toml`, kit-0.1.0). The Amiga cores were moved to the pin form first and then adopted with
  `trx64mc-cli adopt`; the other cores keep MultiCore's tree shape and their own `mono/build_mono.tcl`, run by a small `build.tcl`.
- Check of a move, per core: a recorder runs the build script up to `synth_design` in MultiCore (`c086d4d7a`) and in the new repository's stage; the list of the files read, their
  SHA-256 and the arguments of `synth_design` are the same. Then `ci/lint.sh` (tree, core with every app test) in the CI image.
- S1, S2, S4 (units), S5 on 2026-12-21: `amiga` (both cores) and `c128`: pipeline green, bitstreams on Hetzner, pre-release, the registry's dry run green. `c264`, `c64scpu`,
  `pet`, `vc20`: lint green; the bitstreams queue, because the Hetzner account allows about two of these servers at a time ("dedicated core limit exceeded").
- 2026-12-21, later: all six repositories and the four of T337 are public, lint and app tests green for all; every one on SDK 0.7.4 (#427, a pad plugged in before the start).
  The scripts are in [T336-move](T336-move/README.md).
- 2026-12-22, 03:20: S1, S2, S5 for all: the newest `main` run of `amiga`, `c128`, `c264`, `c64scpu`, `pet`, `vc20` and of T337's `sinclair`, `nintendo`, `cpc`, `neogeo` is
  green, bitstreams on Hetzner included, each with its pre-release; so is core-example #33.
- Why the runs were red before: a repository rents one server and its keeper job deletes it at minute 55 of the paid hour. `gh run rerun --failed` does not run the keeper
  again, so the servers of reruns stayed idle and held the account's limit (8 dedicated vCPU, two CCX23). After a rerun: dispatch `vivado-sweep.yml` in that repository.
- Open, for Alex: servers shared by all repositories (his proposal, 2026-12-22, translated: "reachable for all, and then two of them ... 2 times 8 vCPUs"). It needs runners
  registered at the organisation (its runner group does not admit public repositories today), one more permission of the App and a higher limit at Hetzner (16 vCPU). Kawari and
  TRX64-Ultimate do not share: they rent one server per repository, with the same script. Nothing built.
- Not moved: the UI feature files `tests/ui/features_cores/*` (they need MultiCore's `tests/ui` runner). The repositories run the emulator round of the core lane.
- With the move: #425 (Amiga: the reset keys are held for half a second), #424 (C128: `Drive A model`).
- Open: S6 (a tag, the registry entry) and S7 (board, Alex) per core; S8, S9 (MultiCore stops building and drops the cores), after S6.
- S7, board, 2026-12-22 (Alex): `amiga`, `amiga1200`, `c128`, `c264`, `c64scpu`, `vc20` start and work from their repositories' builds ("everything works that I can test", translated); of T337
  `nes` (the pad without plugging it in again) and `zx`. Not tried: `pet`, `snes`, `zxnext`, `cpc`, `neogeo`. Still open per core: S6 (tag, registry entry), then S8 and S9.
- S6, 2026-12-22 (Alex: "then do those already", translated): `c128` 0.4.0, `c264` 0.4.0, `c64scpu` 0.4.0 and `vc20` 0.6.0 tagged, released and signed into the registry by the pipeline. Four entries at
  the same moment: the last merge met a changed base and was started again.
- S8, 2026-12-22 (Alex: "Why are you still building those?!", translated): the twelve cores with a repository of their own are `pipeline = false` here, those of T337 too, without waiting for their first
  release: the registry names the files of release 0.3.6 until then. The trigger was a red run of `integration`: MultiCore builds against the newest SDK (T303 D10), and the C128 copy does not compile
  with 0.7.5. `vc20` stays in until the host menu's emulator test walks `diag.cor` (D8); that follows T347, which changes the same test. Then S9.
- S9, 2026-12-22 (branch `t336-s9-clean`, not finished): the host menu's emulator tests run with `diag.cor` (D8; `emu_host.sh` and `emu_t328.sh` PASS every flow, none skipped); the overlay feature runs on diag's profile
  (`overlay_diag.feature`, `tests/ui/ovtest/video_regs.toml`) and fails its S5 step "the still is the picture that stopped" exactly as it does on the vc20 profile (the job had run nothing since T239.5 D19:
  skipped out loud, no ELF, no core section). The thirteen core trees, `cores/c1541`, their sims, tools and lint entries are removed; what ROMS.txt, the issue form and INSTALL.md need of them is
  `release/external_cores.txt`, `host/app/lib/romreq_table.inc` and `tools/release_notes_mc.py`. The bitstream keys of host, aux and diag are unchanged. Open: the `ci/test_*` that use these cores as fixtures, docs, `cores/c64u`.
