# T311 — A person chooses which ROM file a core loads for a ROM role, instead of the first name found

**Status:** DONE (2026-12-18): S1-S9 proven by the units, S10 on the board 2026-12-17 (cards s_rom and s_romfb PASS, with Alex's look at the three
choices decided while building); shipped in release 0.3.4 (2026-12-17). Before: BUILT (2026-12-16). Design decided (D1-D4 2026-12-16); S1-S10 in section 2, evidence in section 5. Merged into integration with the 0.3.4 bundle (#389, 2026-12-17).
**Repo:** TRX64U-MultiCore — the shared core app (`coreapp/`: the ROM table of the description record, `[[rom]]` rows; the ROM search and the
settings), generic for every core with `[[rom]]` rows (T192 D24: no per-core code), the manual.
**Issue:** [#359](https://github.com/Jondalar/TRX64U-MultiCore/issues/359) (0.3.4)
**Number:** T311 (registry: `TODO.md`).
**Origin:** Alex, 2026-12-14, during the SuperCPU topics of 0.3.4 (translated): "Also, I think one should be allowed to choose the ROMs."
**Depends on:** T289 (VICE's ROM names), T239.3 (the description record, `[[rom]]`).
**Milestone:** M3.

---

## §1 The problem

- **P1 The first name wins.** A `[[rom]]` row lists accepted file names; the core loads the first one it finds in its `roms/` folder. The SuperCPU
  ROM row: `names = ["scpu64.rom", "scpu.rom", "supercpu.rom", "scpu64-v2.04.rom", "scpu64"]` (`cores/c64scpu/app/desc.toml:77`). To compare two
  versions (#347: Elrondo46 runs SuperCPU ROM 2.04, Alex 1.40) a person has to rename files on the card.
- **P2 Every core has it.** The same holds for every role of every core with `[[rom]]` rows (KERNAL, BASIC, character ROM, drive ROMs ...).

## §2 Scenarios

Unit = `tests/coreapp/test_romchoice.cc` (unit `romchoice`, in `tests/coreapp/run.sh`) and `tests/coreapp/test_romfind.cc`; picture = the menu simulator (`tools/menusim/run.sh c64scpu`, pictures in §5).

- **S1 (D1) One row per role.** Each `[[rom]]` row that has a `put_op` and is not a part of an image is a text row of the core's settings, key `ROM <role>`, label the role, value `Auto` while empty; a core without ROMs gets none. Proof: unit `romchoice` block S1; picture `f5_first.png`.
- **S2 (D2) The list.** RETURN on the row lists `Auto` first, then every file of the core's `roms/` folder whose size is one of the role's sizes, any name, sorted, each name once; a long name is cut in the middle in the row, the value keeps the whole name. Proof: unit block S2 (`rom_candidates`, `rom_choice_list`); pictures `list_scpu.png`, `list_long_480p.png`.
- **S3 (D3) Auto is the default.** Without a choice the search is today's: the first known name; the start puts those files. Proof: unit block S3 and the unchanged `romfind` unit (123 checks).
- **S4 (D1, D3) The choice is used.** A chosen file is looked for first, without case; the start puts it through the role's `put_op`; the F8 status and the flash check read the same scan (`rom_scan_chosen`). Proof: unit block S4.
- **S5 (D1) Kept per core.** The choice is in the core's settings file (as every F5 value) and a new session reads it. Proof: unit block S5 (`Run again`).
- **S6 (D3) A chosen file that is gone.** The role falls back to Auto, the core is released, the role's row and the `ROMs` line of F8 Status show `chosen file missing, Auto used` in amber; the choice stays stored and works again when the file is back. Proof: unit block S6; pictures `fallback_yellow.png`, `status_yellow.png`.
- **S7 (D3, D4) Size and check.** The role's size and `check` apply to the chosen file: wrong size is `chosen file has the wrong size, Auto used`, a refused content `chosen file is not a <role> image, Auto used`; a good file of the role's other size passes. Proof: unit block S7.
- **S8 (D4) Acts at once.** With the core running, a new choice (REST/`settings.set` or the menu) puts every role again (the chosen file through its `put_op`), holds, resets and releases the machine; the core is not loaded again; the same choice again does nothing; before the start it only stores. The menu closes after the reset as after any reset. Proof: unit block S8; the menu path ran in the simulator (picture `fallback_yellow.png`, status line, `[core]` log).
- **S9 A required ROM is still required.** A role without a chosen file and without an Auto file is missing as before; any name works when chosen. Proof: unit block S9.
- **S10 Board.** SuperCPU: choose 1.40 and 2.04 one after the other in F5 > `SuperCPU ROM`; each choice resets the machine and the SuperCPU runs that version (#347); a deleted chosen file at the next core start shows the yellow row. Proof: board 2026-12-17, cards s_rom and s_romfb (§5).

## §3 Decisions

- **D1 (Alex, 2026-12-16, translated: "A, definitely"; asked: where does a person choose the ROM file - (A) in the core's F5, one row per ROM
  role, RETURN lists the files of the core's `roms/` folder, the choice kept per core; or (B) in the host's F8 > Cores and ROMs, per core and
  role):** A. Each `[[rom]]` row of a core is a row in its F5 (machine settings, T212 R4); the choice is kept per core. Generic for every core
  with `[[rom]]` rows (T192 D24).
- **D2 (Alex, 2026-12-16: "A"; asked: which files the list of a role offers - (A) every file in the core's `roms/` folder whose size is one of
  the role's `sizes`, or (B) only the role's `names`):** A. A file of a fitting size is offered under any name (`kernal-jiffy.bin`,
  `scpu64-v1.40.rom`), so two versions are compared without renaming (#347).
- **D3 (Alex, 2026-12-16: "A"; asked: what holds without a choice or when the chosen file is gone - (A) the list's first row "Auto" is the
  default and searches as today (the first known name); a chosen file that is gone falls back to Auto and the ROM check shows it yellow; or
  (B) without a choice as today, a chosen file that is gone stops the core with the missing name):** A. Nothing changes for a person who does
  not choose; a deleted file never blocks the core.
- **D4 (Alex, 2026-12-16: "A"; asked: when a new choice acts - (A) at once: the core loads the chosen ROM through the role's `put_op` and
  resets the machine, as at start but without loading the core again; or (B) at the next start of the core):** A. Two versions are compared
  one after the other.

## §4 Out

- A role that is not a file of its own: the parts of an image (C128 system image from VICE's six files, T258) have no row; the image's role does and takes a whole file of any name.
- The Amiga's Kickstart (`rom_set`, T104 5.2) keeps its own choice row ("Kickstart file"); it is not a `[[rom]]` row.
- No choice from the host's F8 > Cores and ROMs (D1: per core, in F5).

## §5 While building

### Design as built (2026-12-16)

- The rows are made by the application, not by the description record: `rom_choice_extend` (`coreapp/src/romfind.cc`, called first in `menu_build`, `menubuild.cc`) appends one `Setting` per role (kind 1, a text; `pick` = `rom.choice` marks it); the record layout is unchanged. A text setting persists in the `.cfg` as the other F5 values do.
- `rom_scan` takes an optional array of chosen names; `boot.cc` `rom_scan_chosen` reads them from the settings and is the one scan of the start, a reload, the F8 status (`run.cc`) and the flash check (`libboard.cc`).
- D4: `settings.set` on such a row calls `boot_rom_choice_changed` (`boot.cc`), which compares the choices with those the machine's ROMs were put for and runs `boot_cold_reset`, which reloads the ROMs (`reload`, no core load) when they differ; `boot_cold_reset` does the same for a config load or REST change before the next reset.
- UI: RETURN opens the pick list (`menuctl.cc`, rows from `rom_choice_list`, `boot.cc`; no "Enter manually" row for these rows), the amber value is `TrxRow::warn` (`app/view/trxview.*`, flat list) and the row's tone (layout screens).
- Decided here, not by Alex: a chosen file that is present but refused (wrong size, failed check) falls back to Auto like a gone file (D3 names only the gone file); the row's value then reads the reason in place of the name.

### Evidence

- `romchoice`: 116 checks, 0 failed; `romfind`: 123 checks, 0 failed (`CA_GROUP=shared CA_UNITS="romchoice romfind" nice -n 15 bash tests/coreapp/run.sh`, 2026-12-16).
- Pictures (menu simulator, c64scpu, `/private/tmp/claude-501/-Users-alex-Development-TRX64U-MultiCore/0ca06245-af10-4231-a6a6-09d268feb49b/scratchpad/n034/t311/`): `f5_first.png` (the nine rows, all Auto), `list_scpu.png` (list: Auto, then the files), `list_long_480p.png` (long names cut in the middle on the compact screen), `row_long_480p.png` (a long chosen name cut in the F5 row), `fallback_yellow.png` (amber `chosen file missing, Auto used`), `status_yellow.png` (F8 Status > ROMs, amber).
- UX R3 (2026-12-16): the ROM rows stand last in the machine tab under the heading "ROMs" (`menutree.cc`, plain settings tab; the heading takes no focus): pictures `f5_heading.png`, `f5_heading_480p.png`; unit `romchoice` block "UX R3". Commit: see `git log` (T311 UX R3).
- Sim artefact: after a choice the simulator's status line shows the SuperCPU put operation's refusal (no gateware to answer its identity check): the menu path ran the reload and reached the role's `put_op`.
- Neighbouring tests: every core's menu goldens (`ids_<core>.txt`, `keywalk_<core>.txt` of the cores with ROMs) list the new rows. The core lanes' tests compile the tree's base app, so they change with this bundle (the first bundle run went red on
  coleco's `ids_coleco.txt`: `fixed:13:ROMs`, `set:ROM BIOS`); every core's group was run with `UPDATE_GOLDEN=1`: only coleco's goldens changed (the two rows and the hashes that follow them). The keywalk rig
  (`tests/coreapp/record_menu.h`) runs `menu_build` over the library's compiled table before the record applies, so a core whose `[[rom]]` rows come from its record
  shows no ROM rows there; the board path (`coreapp.cc` start_identify -> `coreapp_run` -> `menu_build` over the record's descriptor) does, as the menu simulator shows.
- Alex, 2026-12-17 (translated), on the three choices decided here (a refused chosen file falls back to Auto, the "ROMs" heading at the end of the machine tab, the amber reason in place of the file name): "I want to look at it in the board test." They are part of S10.
- **S10, board 2026-12-17 (Alex, integration package `a06e128b`):** card s_rom PASS (F5, the machine tab's end, heading `ROMs`, row `SuperCPU ROM`:
  `scpu64.rom` (1.40), then `scpu-dos-2.04.bin` (2.04); each choice resets the machine and the SuperCPU runs that version). Card s_romfb PASS (the
  chosen file renamed on the card, the core started again: it starts on Auto and the row shows the amber `chosen file missing, Auto used` in place of the
  file name; renamed back, the file is used again). The card asked Alex to judge the three choices above (the `ROMs` heading, the amber text, the
  fallback); he passed it without a remark. #359 closed 2026-12-18.
