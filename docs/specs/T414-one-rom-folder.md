# T414 — One ROM folder, set in F8, that every core searches

Status: BUILDING (2027-01-01, asked by Alex). Issue #588. Release 0.4.1 (Alex, 2027-01-01, translated: "Yes. We are in no hurry."). Architect: FAIL for a search in each core, PASS for the search in the host (D3).

## 1. Problem

Asked by Alex (2027-01-01, translated): "Instead of only 'install ROMs from folder', set a folder in F8. It is then used for 'install missing ROMs', but the cores also search there at their start when there is no hit in the ROMs folder."

- P1 `Import ROMs from a folder` (F8, Cores and ROMs, key `I`) asks for the folder every time.
- P2 A core that misses a ROM at its start looks only in its own folder and in a few fixed places (`<root>/roms/<core>` and older ones), never in the folder where a person keeps all ROM files.

## 2. Scenarios

| # | Solves | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | A folder is set in F8 (SD, USB, flash or network drive). The import takes it without asking; another folder by changing it, or once with `roms.import` and a path | unit, emulator, board |
| S2 | P2 | A core is started, a ROM it needs is missing in its own folder and lies in the set folder or below it: it is copied into the core's folder and the core starts | unit, emulator, board |
| S3 | P2 | The next start: the ROM is in the core's folder, the set folder is not touched, also when its stick or network is away | unit |
| S4 | P2 | No ROM the core needs is missing, or no folder is set: the set folder is not read | unit |
| S5 | P2 | Two files have the same name (`kernal.bin`): the one whose checksum the core knows is taken | unit |
| S6 | P2 | The set folder is away, empty or large: the start does not hang; the start panel names the folder and what was not found | unit, board |
| S7 | P2 | A card with too little room or a write error: the host says so and the start stops, no half file stays | unit |
| S8 | P2 | The stick with the folder is in the other USB port: found | unit |
| S9 | P2 | An installed core that was built before 0.4.1 gets its ROM | emulator |
| S10 | P2 | The Kickstart folder is empty, the set folder has several versions: `Auto` starts the one the import would choose | unit |
| S11 | P2 | Start at power-on while the network drive is not up yet: the start goes on; a later start from the menu finds the ROM | board |
| S12 | P2 | Cancel during the search: back in the menu, no half file | emulator |
| S13 | P1 | The folder is set and read over REST, web page and terminal; the board shows the same | unit, page |
| S14 | P2 | Only an optional ROM is missing (JiffyDOS, 1571): no search | unit |
| S15 | P1 | The ROM folder is cleared at the board and on the web page: no search at a start, the import asks for a folder again | unit, emulator, page |

## 3. Decision

- D1 (Alex) One folder, set once in F8, used by the import and searched last when a ROM is missing at a core's start.
- D2 (Alex, 2027-01-01: "1", asked whether to copy or to read in place) What is found is copied into the core's own ROM folder. T148 stays: a core reads its ROMs from its own folder only.
- D3 (Alex, 2027-01-01, translated: "Let's try it", asked whether the host searches right before the start instead of each core) The host searches, in `hc_start_sequence`, for every start of a TRX core (menu, power-on, restart): after the staging, before
  the last point at which a start can be stopped. It uses the import's code for this one core. The core applications do not change, so it works for every installed core at once.
- D4 It searches only when a folder is set and the core cannot start with what it has (a ROM it needs, or a complete set, is missing). Optional ROMs found on that walk are copied too. No folder set: nothing is read.
  What the core copies itself at its start from its old places counts as there (review, 1a): `<root>/roms/<folder>`, `<root>/roms` for a shared drive ROM, the old `roms/` beside the `.cor`, and `/flash/roms` for a core that is the
  firmware of a board of its own (the flag `board_caps` of its record; checked in the released `trx64u.cor` 0.4.5 and `trx64uk.cor` 0.4.0, which state BASIC, KERNAL and CHAR) or whose `.cor` states no ROM needs. For any other machine a file of
  that name there is a wrong ROM. The core and the host read the places from one list (`corefolder.h` `rom_place`), the folder name comes from the `.cor`'s record. A ROM found there is not searched; when all needed ones are there:
  no search and no notice.
- D5 Matching, renaming, Kickstarts and limits are the import's (T373, T378). It copies without a question and overwrites nothing.
  One rule is stricter at a start (review, 1b): where the core lists dumps for a ROM, only a listed dump or a file in a folder named after the core is taken, never a file that has only the name and the size (a Kickstart found by its version
  stays as in the import). ROMs without checksums go by name and size. The import in F8 keeps its rule.
- D6 The start panel says `Looking for ROMs in <folder>`. Cancel is the start's own. Not found: `Not found in <folder>: <ROMs>` for 2 s and in the start log, then the core starts and shows its message as today. Folder away: the same with
  `<folder> is not there`. A copy that fails is logged, the others still run; the start stops with the reason only when the core then lacks a ROM.
- D7 `host.cfg`, `[ROMs] Folder`. Operation `roms.folder` (a path; `/` = none), state `roms.folder`, after the pattern of the home folder (T403). When the path is not there, the same path on the other USB volumes is tried (a partition stays one; a drive alone has no second place).
- D8 F8, Cores and ROMs: the head shows the folder, `R` picks it, `I` imports from it. `roms.import` with a path takes another folder once. Without a path and without a set folder `I` picks as today and the picked folder becomes the set one; a client
  gets `Set a ROM folder or give one`.
- D9 The web page shows the folder on Cores and ROMs and offers `Set as ROM folder` in its file browser, as for the home folder.
- D10 Old cores work. An older host ignores the setting.
- D11 Separate, in the foundation: a copy of a ROM in a core that fails half way (full card) removes its file (`corefolder_copy_verified`). Today the half file counts as there. It reaches the cores with their next build.

D4 to D11 are the architect's (2027-01-01) and the coordinator's choice, open to Alex's word.
- D12 (Alex, 2027-01-01, translated: "The ROM folder shall be deletable, yes.") **O** in the pick of the ROM folder clears it, while one is set, and the page comes back; the key is the one that clears the home folder (T403). The web page offers `Clear ROM folder` on the list of drives. The folder and its files stay.

## 4. Out

Told to Alex on 2027-01-01 together with D3. The host does not see files a core looks for by code of its own: machine packs of MSX, the DSP firmware of the SNES, the card image of the ZX Next, `romsets.xml` of the Neo Geo, a Game Boy boot ROM of one's own; on the
PET a missing ROM of only the chosen model. Zipped ROMs are not read, as in the import today.

## 5. Built

2027-01-01, on branch `t414-rom-folder` here and in sdk-foundation (the foundation commit is in `FOUNDATION`).

- `romimport.cc`: `ri_start`, the search before a start (own folder first, then the set folder), `ri_core_one` split out of `ri_cores`, `ri_folder` (the other USB port); the walk reads 128 entries a page.
- `host_core.cc` calls it in `hc_start_sequence` for a TRX `.cor` through the platform hook `roms`; `hostui.cc` draws the lines and logs `[host] roms: ...`.
- Setting `[ROMs] Folder` (`hostsetup_board.cc`), operation and state `roms.folder`, `roms.import` without a path; F8 head, `R`, `I`; the web page's `Set as ROM folder`.
- The places a core copies from: `corefolder.h` `rom_place`, used by `rom_import`, `romset_import` and `ri_start`; the start panel's notice: `trx_start_notice`.
- D11 in `coreapp/src/corefolder.cc`.
- Review of 2027-01-01, repaired: the core's old places count (D4), listed dumps only at a start (D5), a misnamed dump is copied under the name the core takes, a failed copy does not end the loop (D6), the USB fallback keeps the partition (D7),
  the ROM folder is looked at with a plain stat (a network drive that failed once is asked again; a dead one costs one network timeout, then fails at once until it is tried again), a list of missing names ends in `...` at a name, and the start
  panel shows the names directly under the sentence, without the bar of the step before.
- Only `R` picks the folder at the board; it is cleared by `roms.folder` with `/` (REST, terminal).

Evidence (suites `hostapp`, `hostapp_render` and `coreapp` PASS on 2027-01-01 after the review's changes, RISC-V build PASS; emulator: `tests/hostapp/emu_t414.py`, 1080p60 and 480p60, 12 of 12 PASS, with the released VC-20 0.11.0 and made-up ROM files; the emulator ends at the
hand-over to the core, so the core's own run is not seen there):

| # | Evidence |
|---|---|
| S1 | unit (`test_romimport`, `test_hostops`); emulator `S1 R sets the folder`. Board 2027-01-02 (host 800da6b0): set with `R` by keys, kept |
| S2 | unit (`test_romimport`, `test_hostcore`); emulator `S2 S9` (`basic.bin`, `char.bin` copied, hand-over). Board 2027-01-02: VC-20 without its BASIC ROM, found in a folder below the set one in 1.7 s, copied, the core runs; with all of `/SD/roms` as the folder about 17 s more (T419) |
| S3 | unit; emulator `S3` (`3 of 3 there`, the set folder not walked) |
| S4, S5, S7, S8, S10, S14 | unit (`test_romimport`) |
| S6 | unit; emulator `S6` (missing ROMs named, the start goes on). Board: not run |
| S9 | emulator `S2 S9` |
| S11 | not run (board only) |
| S12 | unit; emulator `S12` (cancel, back in the menu, no file) |
| S13 | unit (`test_hostops`: set, read, refuse, import). Page: `tests/hostweb/check_romdir.py` (by hand; headless Firefox against `mock_host.py`, whose `roms.folder` and head row the script makes up): `Set as ROM folder` sends `roms.folder`, Cores and ROMs shows the folder. Not against a board |

D11: unit (`test_corefolder`). The review's rules (old places, listed dumps, target name, failed copy, partition, cut list): units in `test_romimport`.
| S15 | unit (`test_hostcore`: key and foot; `test_hostops`: `/` clears); emulator `S15` at 480p60 (`R`, `O`: no folder, back on Cores and ROMs). Page: `check_romdir.py`, not run again |

**After the UX review (2027-01-01, PASS with small findings):** `Nothing to copy` in place of `No ROM file to copy in this folder`, amber only while a core misses a ROM; `<folder> is not there. R picks another.`; the action is called `Import ROMs` everywhere.

## 6. Open

- Board: S6, S11 (S1, S2 and the clearing of the folder pass since 2027-01-02, over the board's interface; the picture was not looked at); what the look at the core's ROM folder adds to a normal start (the log line `[host] roms: ... looked in <ms>`; the emulator said 5 to 95 ms, which says nothing about the board); free memory at that point (the plan of a
  search takes about 145 KB).
- Not run: a network drive (the one timeout of a dead one), and the direct start's two text rows (the emulator walk starts from the menu).
- The host does not run the content check a core has for some ROMs: a file in an old place that has the name and the size but fails that check keeps the host from searching, and the core shows its message.
