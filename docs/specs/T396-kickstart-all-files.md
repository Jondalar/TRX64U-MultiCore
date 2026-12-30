# T396 — A Kickstart in the core's folder is always found, and the menu says which one runs

**Status:** built 2026-12-30, unit tests green (S1 to S9); open: pictures with UX review, SDK release, core release
**Repo:** trx64-mc/sdk-foundation (`coreapp/src/romset.*`), then this one by the sync, and trx64-mc/amiga (both cores, app only). No bitstream.
**Number:** T396
**Origin:** a user on Discord (Darkuni) sees the Kickstart 2.0 screen although a 1.3 is there; issue #570. Alex, 2026-12-30: "ja" to the ticket for 0.4.1.
**Depends on:** the next SDK release.
**Milestone:** 0.4.1

## §1 The problem

A person puts all their Kickstart files into `cores/amiga/roms/` and leaves `Kickstart file` on `Auto (1.3 first)`.

- P1 `romset_scan` keeps the first 8 files of an allowed size in the order the folder gives them (`cnt >= max`), not in the order of their names. A 1.3 behind them is not in the list, so neither `Auto` nor the person can choose it.
- P5 A file with a name of 48 characters or more is skipped as well (`romset.cc:143`; from 56 on the folder listing cuts the name). `Kickstart v1.3 rev 34.5 (1987)(Commodore)(A500-A1000-A2000-CDTV).rom` is such a name: it is invisible even as
  the only 1.3 there.
- P2 Nothing says that files were left out.
- P3 When `Auto` finds no 1.3 it takes another version. The menu still says `Auto (1.3 first)`; which file runs is only in the log.

- P4 A file can hold another version than its name says: a `Kickstart1.3.rom` that is a 2.0. `Auto` reads the version inside and is not fooled, but who picks that file by its name gets the 2.0 without a word.

What Darkuni sees is not known. Alex suspects P4 (2026-12-30, translated: "I rather suspect they loaded something by file name that is really 2.0 instead of 1.3 but is called Kickstart1.3.rom or so"). The version in the menu shows P1, P3 and P4 alike.

## §2 Scenarios

| # | Solves | Scenario | Test | Where |
|---|---|---|---|---|
| S1 | P1 | 12 fitting files, the 1.3 last in the folder's order: `Auto` starts the 1.3, and all 12 are in the list by name | unit test of the ROM set | trx64-mc/amiga |
| S2 | P1 | The same on the Amiga 1200 with a 3.1 | unit test | trx64-mc/amiga |
| S3 | P5 | The only 1.3 has a name of 67 characters and lies beside a 2.0 with a short name: `Auto` starts the 1.3; picked by hand it starts too, and the choice is still there after a restart; the menu shows the name cut in the middle | unit test; emulator picture | trx64-mc/amiga |
| S4 | P2 | 40 fitting files: 32 are in the list by name, the `Kickstart file` row says how many are not listed and why | unit test of the text; emulator picture | trx64-mc/amiga |
| S5 | P3 | No 1.3 there: the menu names the file and the version that runs, for example `kick204.rom (2.04)` | unit test of the text; emulator picture, UX review | trx64-mc/amiga |
| S7 | P4 | `Kickstart1.3.rom` holds a 2.0 and is picked by name: it starts, and the menu says 2.0 beside its name | unit test of the text; emulator picture, UX review | trx64-mc/amiga |
| S6 | - | A stored choice of a file by name still names the same file after the update | unit test | trx64-mc/amiga |

| S8 | - | A new Amiga core on host 0.4.0: its settings can still be opened from the boot menu | unit test: the record in the `.cor` is unchanged | trx64-mc/amiga |
| S9 | - | With 3 files the setting has 4 values, no `-` to step through, and the web page still offers its list | unit test | trx64-mc/amiga |

## §3 Decision

- **D1** The core app's list holds 32 files (`ROMSET_MAX`). The record in the `.cor` keeps `max = 8`: a host up to 0.4.0 refuses a record with more and could not open the core's settings. `descrec_core`, which only the core app calls, sets the
  larger number. `descrec.py` and the `.cor` format do not change.
- **D2** After the scan the setting has as many values as there are files plus `Auto`, set before the settings are read again, as `picture.cc` does for its row.
- **D3** Every file of a fitting size that is not in the list is counted, whatever the reason. The count stands behind the file name, never in front of it.
- **D4** The menu always shows the file in use and the version read from inside it, with `Auto` and with a file picked by hand: in the foot of the `Kickstart file` row (`In use: Kickstart1.3.rom (2.04)`) and in the `ROMs` row of `Status`. Both come
  from one text, so the board and the web page get the same. `romset_put` keeps version and revision beside the name. The names of the versions (34 = 1.3, 37 = 2.04/2.05, 40 = 3.1 and so on) stand in `app/loaders/kickstart.cc`; a file
  without a header says `version unknown`. The setting's own label stays.
- **D5** `g_rom_gen++` in `roms_block.cc` moves behind the ROM set, else a page that asks in between keeps the old name.

- **D6** Files with long names work like any other (Alex, 2026-12-30: "1" to the question whether they work or are only reported). Names up to 127 characters are listed, compared, stored in the `.cfg`, opened and shown; the menu cuts a long one in
  the middle, so its version and its end stay readable. Only a longer one is left out and counted (D3).

- **D7** The documentation says it, in the same change: the manual of this repository (the ROM import, chapter 11 Amiga) and the READMEs of the Amiga cores name both limits, 32 files in the core's list and 8 from one import, and what the
  version behind the file name means.

## §4 Out

- Folders with more than 128 entries (`LIST_MAX`): as today.
- The host's ROM import brings at most 8 Kickstarts per core, as today; more are copied by hand (Alex, 2026-12-30: "8 ROMs? Yes, but it must be in the docs!!!", translated).
- A preferred file that pushes another out of a full list of 32: D3 and D4 say enough.

## §5 While building

- 2026-12-30, architect: FAIL for the first version (32 in the record would lock a host up to 0.4.0 out of the core's settings; 29 empty values in the row; long names not covered). All findings are taken over above.

- 2026-12-30, built: SDK `romset-all-files` (`3b2bad3af`, `90359309b`), tests in trx64-mc/amiga `kickstart-all-files` (`d4a728b`). `amiga_romset`, `a12_romset`, `amiga_descgen`, `a12_descgen` pass; the app grows by 1,732 bytes.
- Decided while building, for Alex to see: a row and its foot show at most 44 characters of a name, cut in the middle; the web page's list shows the whole name. `FsEntryShort` stays small, the scan reads whole names into the heap while it runs.
- Known and left: above 23 files the web page steps through the values as the board does (its list ends at 24 values). When the file chosen by hand is deleted, the search for a similar name can take a sibling instead of `Auto`; the line `In use` names it.

## §6 Open

1. Decided: D6.
2. Decided: see §4.
