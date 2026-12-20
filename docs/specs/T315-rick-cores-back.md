# T315 — TI-99/4A, ColecoVision and Defender go back to Rick: each is a large core in his fork of the example, published through the registry, and leaves MultiCore's tree and package

**Status:** IN PROGRESS (2026-12-19): S2 and S4 done; release 0.3.5 ships without the three (D4); S3 (removal) built, merged into the T284 branch; S1 (guide) open. Proposed 2026-12-15 (Alex).
**Repo:** TRX64U-MultiCore (the removal: `cores/ti99/`, `cores/coleco/`, `cores/defender/`, the package, the manual, `PROVENANCE.md`);
`trx64-mc/core-example` (the guide, an upstream path under `docs/upstream/`); Rick's (OldMan2525) repositories (the cores, built by him).
**Issue:** [#372](https://github.com/Jondalar/TRX64U-MultiCore/issues/372) (0.3.5); it takes over #320, #321, #322.
**Number:** T315 (registry: `TODO.md`).
**Origin:** #207 (0.3.0, Alex): Rick's partial cores came into MultiCore "to reduce dependencies": ColecoVision (#209), Defender (#210),
TI-99/4A (#102). Alex, 2026-12-15 (translated): "We had taken over Rick's partial cores, he wants them 'back' ... so out of MC into a fork
repo." Asked whether this becomes a spec of its own with the guide as an acceptance criterion and #320-#322 in it: "Yes please".
**Depends on:** T279.1 (the example), T239.4.5 (publishing through the registry), T284 / ADR-0065 (from 0.4.x every core is a large core;
announcement #233).
**Milestone:** M3.

---

## §1 The problem

- **Who:** Rick (OldMan2525), the author of the three cores; MultiCore, which builds and ships them today; the testers who load them.
- **What he wants:** the three cores back in repositories of his own, built the way the example builds a core, so that he releases them
  himself and MultiCore no longer carries them.
- **What happens today** (2026-12-15):
  - The three are DFX cores in this tree: `cores/<id>/` with `layer2_<id>.v`, `core_sources.tcl`, `app/`, `experimental = true`
    (`ti99` 0.0.1, `coleco` 0.1.0, `defender` 0.1.0). The package ships `ti99.cor`, `coleco.cor`, `defender.cor`. The manual has
    11.21 (ColecoVision) and sections for the other two; `PROVENANCE.md` names their sources.
  - #320, #321, #322 (0.3.5) plan to make them large cores here (T284 P2, T297 D2).
  - Rick builds TI-99 as a large core in his fork of MultiCore (`OldMan2525/TRX64U-MultiCore`, branch `ti99-peripherals`, test builds on 0.3.2,
    #280), not in a fork of the example. He built the Intellivision core on the example (`OldMan2525/intv-trx64u`; his notes:
    trx64-mc/core-example#1, all fixed but one).
  - No guide of the example says how a core of MultiCore moves into a fork: which files of `cores/<id>/` go along, what replaces
    `layer2_<id>.v` and `core_sources.tcl`, what happens to the app, how the core then reaches the testers.
- **Why it matters:** from 0.4.x MultiCore ships no partial core (ADR-0065); without the move the three either need work here that their
  author wants to do himself, or they drop out.

Parts:
- **P1** A guide of the example: a core leaves MultiCore into a fork.
- **P2** Each of the three is a large core in Rick's repository, released there, with its entry in the registry.
- **P3** MultiCore drops the three from its tree, its package and its documents.
- **P4** The testers find each core at its new place.

## §2 Scenarios — what proves it is solved

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P1 | `docs/upstream/` of the example has a guide that names the files of a MultiCore `cores/<id>/` that move, what replaces `layer2_<id>.v` and `core_sources.tcl`, what the app needs, and the way to the registry. Rick follows it for the first of the three. | the guide; the first run of Rick's fork green | the example; Rick's CI |
| S2 | P2 | For each core: a release `v<x.y.z>` in Rick's repository, and its entry `cores/<id>.toml` merged in `trx64-mc/registry`, naming that release's asset. | the registry pull request, merged | the registry |
| S3 | P3 | MultiCore's next package after a core's S2 holds no `.cor` of it; the tree has no `cores/<id>/`; the manual and `PROVENANCE.md` no longer describe it as ours; the pipeline is green. | the package listing of that run; `git ls-files cores/<id>` empty | CI |
| S4 | P4 | #66 and the wiki page Cores link each of the three to Rick's release. | the two pages | GitHub |

## §3 Decision

- **D1 (Alex, 2026-12-15, translated):** "he wants them 'back' ... so out of MC into a fork repo". The three cores move to Rick.
- **D2 (Alex, 2026-12-15):** "Yes please" to: a spec of its own; the guide in the example is an acceptance criterion (S1); #320, #321
  and #322 (the move to large cores inside MultiCore) are part of this spec and are no longer done here.
- **D3 (Alex, 2026-12-15, on PR #375, the Microbee core):** "I am in the middle to ramp up a core registry, in order to not build every core
  in my CI/CD here, as this already take 4-8 hours to build MultiCore completely and every new core extends the timeline". Asked whether the
  documentation suggests that new cores are taken in here (translated): "Does our documentation suggest that we 'happily' take new cores and
  build them here?" - it did (the core guide's checklist leads into this tree and its CI) - "do it urgently". `CONTRIBUTING.md` gets the section
  New cores (a new core lives in a fork of the example, is released there and goes through the registry); the core guide points there.

- **D4 (Alex, 2026-12-19, translated):** "first we finish 0.3.5! then this cleanup" - the removal (S3) waits for the release. After the board
  test of 0.3.5: "you can take them out of the package then? coleco.cor, defender.cor and ti99.cor" - yes: `pipeline = false` in the three
  `core.toml` (T92 D-17e: not built, not packed, not in `ROMS.txt`, no lane; the code stays until S3), and `ci/test_plan.sh` takes apple2
  as its DFX example in place of coleco (the change of the S3 branch). Two checks follow from it (review 2026-12-19): `host/layers.txt`
  ignores the three folders whole (a core out of the pipeline has no `core:` section, `ci/layers_check.sh`), and the issue form
  `experimental.yml` no longer offers them (`tools/check_issue_forms.py` lists only pipeline cores).

## §4 Out

- Changes to the cores' gateware or applications: Rick's.
- The host menu's registry client (T239.4.2).

## §5 Decisions taken while building

- 2026-12-19 S2: Rick's v0.3.3 releases are in the registry (`trx64-mc/registry` PRs #24 defender, #28 coleco, #35 ti99; maintainer OldMan2525).
- 2026-12-19 S4: Discussion #66 and the wiki page Cores link each of the three to `OldMan2525/<core>-trx64u`.
- 2026-12-19 D4: release 0.3.5 is packed without the three (`pipeline = false`); S3 (the tree) follows on its own branch after the release.
- **S2 proven (2026-12-19):** registry pull requests trx64-mc/registry #24 (defender), #28 (coleco) and #35 (ti99) are merged. Each core has its release v0.3.3 in Rick's repository.
- **S4 proven (2026-12-19):** Discussion #66 and the wiki page Cores link Rick's releases.
- **S1 stays open:** the guide in the example (`docs/upstream/`) is not written.
- **S3 built (2026-12-19), proven by the next pipeline run** (the coordinator adds the package listing):
  - Removed: `cores/ti99`, `cores/coleco`, `cores/defender` (`git rm -r`); their benches and lane lines in `ci/sims.txt`, `ci/sims.deps`, `ci/sims.lane`; the three `sim` lines of `host/layers.txt`;
    the ui features `coleco_missing`, `coleco_shots`, `ti99_shots`, the ti99/coleco branches of `tests/ui/fixtures.py` and the two ids in `tests/ui/emu.py`;
    the pairs in `tools/check_core_id.py`; the coleco T80 exception of `tools/check_zxcpc_shared.py`; the three cores in `tools/core_logos/build.py` (and the contact sheet, made again);
    their entries in `tools/release_notes_mc.py` (and its stale line cite of `romreq_table.inc`, now 58-65).
  - `ci/test_plan.sh`: the DFX test subject is `apple2` (was `coleco`). Why: its benches (`@apple2` in `ci/sims.deps`) read only `cores/apple2`, `tools/64tass.sh` and `contract/VERSION`, as `coleco_pad` read only its own directories; `apple2_clk` is the bench the scenarios name.
    The D9-5 oracle now also follows a `@macro` that names `cores/apple2` (the apple2 benches name it through `@apple2`, not literally). D9-6 pairs `atari800` with `ddt_novic` (was `coleco`), D2 addendum's second-core control uses `atari800`.
  - `tests/rtl_check/test_rtl_check.py`: the ti99 case is removed, not moved. Why: the amiga case in the same file is a clean pass of the same kind (a core window, `--bus`, `--toml-a`; "16 block(s), 49 properties agree"), so a real core still covers it.
  - `host/app/lib/romreq_table.inc`: the Defender row, the ColecoVision BIOS row and the five TI-99/4A rows are removed (coordinator, after first keeping them). Why: the host reads a core's ROM needs from the .cor's own description record 6 (`coremaint.cc`, `list.core_roms`, `cm_rows_from_record`); the table is only the fallback for a .cor without that record.
    Rick's v0.3.3 .cor files carry their `[[rom]]` rows (his ti99 has two more than our table: `fdc_dsr.u26`, `fdc_dsr.u27`), so the rows were dead and stale. `t_romreq` in `tests/coreapp/run.sh` requires only that the shared app's rows are in the table, in order (it holds none), so extra or fewer host rows keep it green.
    `tools/gen_roms_txt.py` writes ROMS.txt from the table at package time; no checked-in file is generated from it; `tools/test_roms_txt.py` passes (9 tests).
  - Documents: README, CONTRIBUTING, LICENSING, PROVENANCE, issue template, manual 11.21 (one section, three links) and 12 (rows and 12.3.4), `docs/dev/sdk-guide.md` 4.3 (now the Neo Geo app, from `desc.toml`, `sdk.toml` and `neogeo.cc`); done specs T280-T282 marked superseded. Left as history: ADR-0065, `docs/dev/core-guide.md` line 4, `app/sdkpkg/readme.in` (0.6.7 note), `tests/hostapp` registry test data.
  - Checks: `check_todo.py` ok; `check_d24.py` rc 0; `check_core_id.py`, `check_zxcpc_shared.py`, `check_public_tree.py` clean; `test_roms_txt.py` OK. `tools/core_logos/build.py --check` fails on `diag` before and after this change (not ours).

