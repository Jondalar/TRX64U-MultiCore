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

## 3. Decision

- D1 (Alex) One folder, set once in F8, used by the import and searched last when a ROM is missing at a core's start.
- D2 (Alex, 2027-01-01: "1", asked whether to copy or to read in place) What is found is copied into the core's own ROM folder. T148 stays: a core reads its ROMs from its own folder only.
- D3 (Alex, 2027-01-01, translated: "Let's try it", asked whether the host searches right before the start instead of each core) The host searches, in `hc_start_sequence`, for every start of a TRX core (menu, power-on, restart): after the staging, before
  the last point at which a start can be stopped. It uses the import's code for this one core. The core applications do not change, so it works for every installed core at once.
- D4 It searches only when a folder is set and the core cannot start with what it has (a ROM it needs, or a complete set, is missing). Optional ROMs found on that walk are copied too. No folder set: nothing is read.
- D5 Matching, renaming, Kickstarts and limits are the import's (T373, T378). It copies without a question and overwrites nothing.
- D6 The start panel says `Looking for ROMs in <folder>`. Cancel is the start's own. Not found: `Not found in <folder>: <ROMs>` for 2 s and in the start log, then the core starts and shows its message as today. Folder away: the same with
  `<folder> is not there`. A copy that fails stops the start with the reason.
- D7 `host.cfg`, `[ROMs] Folder`. Operation `roms.folder` (a path; `/` = none), state `roms.folder`, after the pattern of the home folder (T403). When the path is not there, the same path on the other USB volumes is tried.
- D8 F8, Cores and ROMs: the head shows the folder, `R` picks it, `I` imports from it. `roms.import` with a path takes another folder once. Without a path and without a set folder `I` picks as today and the picked folder becomes the set one; a client
  gets `Set a ROM folder or give one`.
- D9 The web page shows the folder on Cores and ROMs and offers `Set as ROM folder` in its file browser, as for the home folder.
- D10 Old cores work. An older host ignores the setting.
- D11 Separate, in the foundation: a copy of a ROM in a core that fails half way (full card) removes its file (`corefolder_copy_verified`). Today the half file counts as there. It reaches the cores with their next build.

D4 to D11 are the architect's (2027-01-01) and the coordinator's choice, open to Alex's word.

## 4. Out

Told to Alex on 2027-01-01 together with D3. The host does not see files a core looks for by code of its own: machine packs of MSX, the DSP firmware of the SNES, the card image of the ZX Next, `romsets.xml` of the Neo Geo, a Game Boy boot ROM of one's own; on the
PET a missing ROM of only the chosen model. Zipped ROMs are not read, as in the import today.

## 5. Built

Nothing yet.

## 6. Open

- To measure: what the look at the core's ROM folder adds to a normal start; free memory at that point (the plan of a search takes about 145 KB).
