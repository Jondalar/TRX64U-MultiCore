# T282 — The Defender arcade core lives in this repository, with its own SDK app and lane

**Status:** DONE (2026-12-03, board pass by Alex; merge on his click).
Superseded (2026-12-19, T315): the core left this tree; it is maintained in OldMan2525/defender-trx64u.
**Repo:** TRX64U-MultiCore — `cores/defender` (gateware, app), `ci/`, `tests/`, docs.
**Number:** T282 (TODO.md table).
**Origin:** Alex, 2026-12-03 (translated): "PRs 102, 209 and 210 must come from Rick to us. Look at them, make a plan, a short review, then implement. The code shall live FIRMLY with us, no longer at Rick's." Issue #207, PR #210 (OldMan2525 = Rick, branch `defender-core`).
**Depends on:** T239.3 (the SDK, `desc.toml`), T239.5 (lanes), T273 (Input tab). Sister specs: T280 (TI-99/4A, #102), T281 (ColecoVision, #209).
**Milestone:** M3.

---

## §1 The problem

Williams Defender (1980), ported from MiSTer-devel Arcade-Defender_MiSTer (041e62c; Dar's machine, Kent's 6809 and PIA, glue by Rick), runs on a C64U at host 0.2.0
(Rick's hardware test). PR #210 brings the gateware slice only (`cores/defender/**`, rows in `LICENSING.md`, `PROVENANCE.md`, `host/layers.txt`). The core application of 0.2.0
(`app/lib/defender.cc`, `defender_regs.h`, a menu golden) is carried over unwired: there is no `sdk.toml`, `desc.toml`, `gateware.toml`, no tests, no lane, so no `.cor`. Parts:

- **P1 Import:** Rick's commit enters this repository with its authorship, on the current `integration`.
- **P2 Gateware:** builds and routes against the current host contract, in the matrix.
- **P3 App:** own SDK app on the 0.3 layout (TOML A, TOML B, `desc.toml`), its lane, its tests from TOML.
- **P4 ROM:** the arcade image comes from the user's stick through the generic ROM path; no ROM bytes anywhere.
- **P5 Licence:** Dar's non-commercial terms and Alex's permission travel with the code and the package.
- **P6 Wiring:** sims, logo, ROM table, manual, release notes, core list.
- **P7 Board:** the game plays with joystick, the five Defender buttons and sound.

## §2 Scenarios

| # | Solves | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | `git log` of the branch holds Rick's commit with its author line, on top of `origin/integration` | `git log --format=%an` |
| S2 | P2 | the gateware synthesises, routes and meets timing in the matrix (host + core against the cached result); the layer-2 checks pass | matrix run, Vivado report lines; `tools/check_layer2_pins.py`, `core_toml.py --check` |
| S3 | P2 | its benches pass (`tb_def_core`, `tb_def_inputs`) | `ci/sims.txt` entry `defender`, `sh cores/defender/sim/run.sh` |
| S4 | P3 | the app builds from the SDK in its own lane (`defender dfx` in `core_toml.py lanes`); TOML A agrees with the RTL | `rtl_check.py check` ("6 block(s), 20 properties agree"), `tools/dev.sh riscv`, matrix step 4-7 |
| S5 | P3 | the descriptor is data: `desc.toml` compiles to the record and equals the compiled descriptor; its tests run from TOML B | `test descgen`, `test desc`, `test memops`, `test uicover`, `test keywalk`, `test hotkeys`, `test defender` PASS; matrix steps 8-10 |
| S6 | P4 | the app takes `defender.rom` (36,864 bytes) from `cores/defender/roms/` through the generic ROM request; a wrong size is refused with a message; the image is read back | `test defender` (put_rom against a register model), `test romreq`, `ROMS.txt` |
| S7 | P4, P5 | no ROM in the tree, the CI or the package | `tools/check_no_roms.sh`, `check_no_rom.py`, `check_package_layout.py` |
| S8 | P5 | `DAR-NOTICE` and the permission row are in the package | package listing (D10) |
| S9 | P6 | menus in ue2emu look right: F5 tab "DEFENDER" and "Input", F8 | `tools/ui_emu.sh` pictures, ux-specialist PASS |
| S10 | P6 | logo, sims entry, manual 11.x, release notes, `CORES.md` consistent | `check_todo.py`, `check_core_id.py`, `release_notes_mc.py`, `gen_roms_txt.py` |
| S11 | P7 | on the board: joystick, the five Defender buttons, sound | by hand, Alex (the real ROM set cannot be in a bench) |

## §3 Decisions (engineer's, until Alex says otherwise)

- **D1** Rick's commit is cherry-picked, not squashed: his author line stays; ours are separate commits on top.
- **D2** The descriptor tables stay in the library `cores/defender/app/lib/defender.cc` like every moved core (code: `init`, `release`, `put_rom`, the register function); their data is `desc.toml` and `descgen` proves record and descriptor equal. Registers are named through the driver table (`drvtab.h`, `DEF_OFS(DRV_...)`), no literal offsets.
- **D3** `gateware.toml` is hand-written from `def_regs.vhd` (the full-scan emitter takes over 30 minutes for 64 KiB) and proved by `rtl_check.py check`.
- **D4** `experimental = true` stays (community core, first port; Rick's PR says so, only hardware-tested at 0.2.0).
- **D5** `order = 24`, provisional (Q2; ColecoVision 22, TI-99/4A 23). Alex decides the place later. (Was 30 until 2026-12-03.)
- **D6** Shape of the app: `sdk.toml` as the other DFX cores (`base_blocks` of the VIC-20), pad service library `pad` (as the NES), `render = true`.

Decided 2026-12-03 by the coordinating session as architect (dated here, so Alex can overrule any line):
- **D7 (Q4)** "Flip picture" gets `group = "video"`: the core has no F5 tab of its own (ux-review R3), F5 shows the tabs Video and Input. There is no "Joystick ports" row (decided by the coordinating session as architect, 2026-12-03, after the UX review): the gateware ORs both C64 joystick ports and both pad words (`def_inputs`), so the row would change nothing, and a focusable row that does nothing breaks ux-review R10 (R4 applies to rows that do something). No gateware change.
- **D8 (Q3)** Rick's hardware-tested default stays (A fire, RB thrust, B smart bomb, Y hyperspace, LB reverse, Start = start 1, Back = coin).
- **D9 (Q2)** `order = 24`, provisional.
- **D10 (Q1)** Decided by Alex, 2026-12-03 (translated): "Ok, Dar does not answer e-mails asking. Into the provenance the same caveat as for the rest: 'we respect Dar's work, commit, changes, etc.' and 'if it should be taken offline, please get in touch, then we do that asap'." So the Defender `.cor` may go into our public packages. The caveat is in `PROVENANCE.md` (row of the Defender), `cores/defender/PROVENANCE.md` and the delivered `rtl/NOTICE`.

## §4 Out (decided with Alex beforehand)

Nothing yet. Open with Alex: Q2 (the final boot menu place; 24 is provisional). Q3 and Q4 are decided (D7, D8).

## §5 Build notes

### Review of Rick's code (2026-12-03)
- Gateware: `core_toml.py --check`, `check_layer2_pins.py`, `check_no_roms.sh` pass; benches `tb_def_core` (3 frames in 50 ms, 148048 white px) and `tb_def_inputs` PASS in GHDL (container `a8-ghdl`) after the register decode moved to the generated constants. `sim/` had no `run.sh`: written (`cores/defender/sim/run.sh`, `run_pins.sh`), `tb_probe.vhd` (hierarchical names into the DUT) is not run.
- Not in the tree before: `register_defender.py`, `coreapp/cores/defender.cc` (PROVENANCE and README named them): stale lines fixed. PROVENANCE keeps three `TODO(user)` lines (commit of the copied host files, `check_no_roms.sh` hashes): Rick's to confirm.
- README said "not yet run in Vivado or on the C64U", PR body says hardware-tested at 0.2.0: README corrected. Not built on the 0.3 host by anyone yet (S2 open until the matrix run).
- `def_regs.vhd` had no generated constants block (T264 S2): converted by `toml_a_gen.py convert` (offsets unchanged).
- Licence: `rtl/NOTICE` itself says "maintainers should confirm Dar's terms are acceptable for the release package" = Q1, decided by D10 (that sentence is removed from the NOTICE). The .cor holds a synthesised Dar machine without ROM; Dar: "Do not redistribute synthetized file with roms" (no ROM in it), "Educational use only". Carried: `ci/lane.sh` delivers only `rtl/NOTICE`, so DAR-NOTICE's text and the permission line are appended to `rtl/NOTICE`.
- Alex's permission covers only his own files; Kent GPL files keep their licences.
- ROM: size check only (36,864), no content check; a wrong image plays garbage rather than being refused.
- No "Joystick ports" setting (the NES has one); both C64 joystick ports feed the machine.

### Build notes
- 0.3 app: `sdk.toml`, `gateware.toml` (hand-written, 6 blocks, 20 properties agree), `desc.toml`, `lib/` (`defender.cc` keeps the descriptor like every moved core; `descgen` proves record = descriptor), tests in `app/tests` (`defender`, `_memops`, `_desc`, `_descgen`, `_hotkeys`, `_keywalk`, `_uicover`, `_romreq`: all PASS, 14 test programs), render build PASS (12387 checks; shared `render.cc` line "Hotkeys" now skips a heading of the same name), logo (text "DEF", `tools/core_logos/build.py`; its check already fails for `diag` on integration), host ROM table row, manual 11.23 / 12, release notes, issue form, sims entries.
- Lint legs run locally: core:defender, host, rtlchk clean; tree shows `slots: 1 of 82 opcode fetches differ` (not touched by this branch, not checked on integration) and sdk shows AttributeError lines (not analysed).
- ux-specialist (Mac menu simulator pictures, no .cor yet): PASS. Findings: "Flip picture" alone on tab DEFENDER (suggest group "video", Q4); Home shows "304 x 240, scale 3" (generic); F7 Hotkeys badge shows CTRL; golden lists no Video/Audio tabs (generic).

### Round 2 (2026-12-03)
- D7-D10 built: Flip picture in group video, `order = 24` (the Joystick ports row built first was removed again, D7). F5 now shows the tabs Video and Input (golden `menu_defender.txt`, ids, keywalk renewed). The defender copy of `test_desc.cc` accepts a first F5 tab that is a group tab when every setting of the core is grouped; render floors renewed (`render.h`).
- Local runs: `CA_GROUP=defender tests/coreapp/run.sh` 14 programs PASS; render builds defender 13285, NES 13824, VC-20 16969, A500 19741, shared 11063 checks, 0 failed (the `render.cc` Hotkeys change did not move any of them); `ci/lint.sh` legs core:defender and host clean; tree (`slots: 1 of 82 opcode fetches`), sdk (no riscv toolchain on the Mac, `u2a_pack test`) and rtlchk (`vc20` + `rtl_check test`) are red identically on a clean `origin/integration` worktree; `tools/dev.sh riscv --branch core-defender` ok (defender.elf built); `tools/dev.sh test --branch core-defender` ok (coreapp 64 programs).
- Not mine: `tools/core_logos/build.py` fails on `diag` on integration.

### Review round (2026-12-03, one review agent on origin/integration...core-defender)
- HIGH fixed: the NOTICE (Dar's terms + Alex's permission line) was delivered by the lane (`deliver-defender/docs/NOTICE-defender`) but no stage carried it into the package. Now `ci/package.sh` copies `deliver-*/docs/NOTICE-*` to `docs/` of the package, `ci/prerelease.sh` passes them as `--notice` to `tools/make_release_mc.sh`, which puts `NOTICE-<id>` flat into the bundle (not for a core left out of a release bundle); the Defender text of `release_notes_mc.py` names the terms. `tools/test_make_release_mc.py` (22) and `ci/test_prerelease.sh` pass; the real proof is the delivered bundle of the run.
- S1/D1: Rick's commit in PR #210 has the author line `Claude <noreply@anthropic.com>` itself; the cherry-pick keeps it unchanged.
- Fixed: PROVENANCE TODO lines and two entries that are not in the core (`check_no_roms.sh`, `LICENSE`), `def_regs.vhd` header names `vc20_regs.vhd`, the hotkey comments (every hotkey is CTRL + key).
- Left: DAR-NOTICE and its copy in `rtl/NOTICE` have no drift check (no new CI infrastructure); `CORES.md` is a pointer to the wiki, the Defender wiki entry is Alex's.

- CI run 47071674792 (two attempts, a third) was cancelled by the red `Lint (rtlchk)` leg: our 4-line defender case in `tests/rtl_check/test_rtl_check.py` made the dispatcher start that group, whose vc20 case is stale on integration (expects 7 blocks / 32 properties, the tool reports 8 / 33; same locally on a clean `origin/integration`). The case is removed again (the lane's step 4 `rtl_check.py check` proves defender, S4); the vc20 expectation is not ours.

- Matrix run 47075832494 (core-defender, commit 79360f780): green. Bitstream `core-defender-10415de317528b35`: WNS +0.075 ns, WHS +0.044 ns, 0 failing endpoints, 0 routing errors; `defender.cor` 2,394,738 bytes, sha256 `3a38279a88fbbba8f828ae6c76d9f8d605746d371befffc45d8ff34da504b4fb`; `deliver-defender/docs/NOTICE-defender` holds Dar's terms, the permission line and the D10 caveat. The package job is skipped on a feature branch, so `ci/package.sh` / `prerelease.sh` carrying `NOTICE-defender` into the bundle is proven only by a main or tag run.
- ux-specialist on ue2emu pictures of the real .cor (stand-in ROM): menus PASS except R10 on `Joystick ports`; the row is dropped (D7). Open with Alex: whether F3 Library is hidden for a core with no media; the F1 line "304 x 240, scale 3" (generic).

### Integration merge and board ROM (2026-12-03)
- origin/integration (Coleco #221, TI-99 #222) merged into the branch: the manual section of the Defender is now 11.23 (Coleco 11.21, TI-99 11.22); the Defender's rows sit beside the others in LICENSING, PROVENANCE, the ROM table, release notes, logos and `host/layers.txt`; the render bench's Hotkeys walk takes the row that has a value and is active (both sides' changes).
- The hotkey default "J swap joystick ports" is removed from `hk_defaults.h` and `desc.toml` (`actions` slot 4 = none): the core has no "Joystick ports" row (R10), so the key did nothing.
- Board ROM (measured, no bytes in the repository): the image for the board test was built from the public source (`github.com/mwenge/defender`, `make redlabel`). The 11 game ROMs and `defend.snd` are byte-identical to the MAME set (CRC32 of all 12 equals the MiSTer MRA). The two decoder PROMs `decoder.2` / `decoder.3` are not in that source; they were derived from `defender.vhd`'s use: functional, not byte-identical (CRC32 8993f1f0 / 1c613576 against 8dd98da5 / c3f45f70). In GHDL the core with that image passed the game's own ROM self test ("INITIAL TESTS INDICATE UNIT OK") and started the attract mode. Board test by Alex (2026-12-03, translated): "Defender core on the board is first-rate! From my side it can be merged as soon as it is ready." He ran it with exactly this ROM (the 12 byte-identical ROMs plus the two derived decoder PROMs): the derived decoder PROMs work on the board too. Q2 (the final boot menu place) stays at the built `order = 24`; Alex did not name another.

### Hand-over
Done: S1, S3-S7 (units), S9 (simulator pictures; ue2emu after the .cor), S10; Q1-Q4 handled (D7-D10), local lint/riscv/test green. Next: review agent on `origin/integration...core-defender`, one push when `gh run list` is idle, watch the matrix incl. Vivado (`=== core defender: WNS`), check DAR-NOTICE in the delivered NOTICE, fetch the .cor + sha256, ue2emu pictures + ux-specialist. Open with Alex: Q2 final order. Paths: `cores/defender/`, `docs/specs/T282-defender-core.md`, worktree `.claude/worktrees/core-defender`.
