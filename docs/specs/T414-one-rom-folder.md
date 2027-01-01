# T414 — One ROM folder, set in F8, that every core searches

Status: PROPOSED (2027-01-01, asked by Alex). Issue #588. Release 0.4.1 (Alex, 2027-01-01, translated: "Yes. We are in no hurry."). Architect before code.

## 1. Problem

Asked by Alex (2027-01-01, translated): "Instead of only 'install ROMs from folder', set a folder in F8. It is then used for 'install missing ROMs', but the cores also search there at their start when there is no hit in the ROMs folder."

- P1 `Import ROMs from a folder` (F8, Cores and ROMs, key `I`) asks for the folder every time.
- P2 A core that misses a ROM at its start looks only in its own folder and in a few fixed places (`<root>/roms/<core>` and older ones), never in the folder where a person keeps all ROM files.

## 2. Scenarios

| # | Solves | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | A folder is set in F8 (SD, USB, flash or network drive). The import takes it without asking; another folder can still be picked | unit, emulator, board |
| S2 | P2 | A core starts, a ROM is missing in its own folder and lies in the set folder or below it: it is copied into the core's folder and the core starts | unit, emulator, board |
| S3 | P2 | The next start: the ROM is in the core's folder, the set folder is not touched, also when its stick or network is away | unit |
| S4 | P2 | Nothing is missing: the set folder is not read at all | unit |
| S5 | P2 | Two files have the same name (`kernal.bin`): the one whose checksum the core knows is taken. A file without a known checksum never replaces one | unit |
| S6 | P2 | The set folder is away, empty or large: the start does not hang, and the message about the missing ROM names the folder as searched | unit, board |
| S7 | P2 | A card with too little room or a write error: the core says so, no half file stays | unit |

## 3. Decision

- D1 (Alex) One folder, set once in F8, used by the import and by every core as the last place it searches.
- D2 (Alex, 2027-01-01: "1", asked whether the core copies or reads in place) A core copies what it finds into its own ROM folder. So it starts fast afterwards and without the stick or the network, and T148 stays true: a core reads its ROMs from its own folder only.
- D3 (proposed) The core searches only when a ROM is missing. The existing import at the start (`rom_import` in `coreapp/src/romfind.cc`, `romset_import` in `romset.cc`) gets one more place, not a second mechanism.
- D4 (proposed) Checksums decide where the description has them (T378, T398), the file name only where it has none.

## 4. Out

Nothing decided.

## 5. Built

Nothing yet.

## 6. Open

- Limits of the search at a start: depth, number of files, time. What is shown while it runs.
- A core without checksums for a ROM: take a file by its name, or only name it in the message.
- Where the setting is kept so that every core reads it, and whether it follows when the MultiCore folder moves.
- The cores get it with their next build; the host alone gets S1.
