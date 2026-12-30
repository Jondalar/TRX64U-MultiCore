# T396 — A Kickstart in the core's folder is always found, and the menu says which one runs

**Status:** PROPOSED (2026-12-30)
**Repo:** trx64-mc/sdk-foundation (`coreapp/src/romset.*`), then this one by the sync, and trx64-mc/amiga (both cores, app only). No bitstream.
**Number:** T396
**Origin:** a user on Discord (Darkuni) sees the Kickstart 2.0 screen although a 1.3 is there; issue #570. Alex, 2026-12-30: "ja" to the ticket for 0.4.1.
**Depends on:** the next SDK release.
**Milestone:** 0.4.1

## §1 The problem

A person puts all their Kickstart files into `cores/amiga/roms/` and leaves `Kickstart file` on `Auto (1.3 first)`.

- P1 `romset_scan` keeps the first 8 files of an allowed size in the order the folder gives them (`cnt >= max`), not in the order of their names. A 1.3 behind them is not in the list, so neither `Auto` nor the person can choose it.
- P2 Nothing says that files were left out.
- P3 When `Auto` finds no 1.3 it takes another version. The menu still says `Auto (1.3 first)`; which file runs is only in the log.

- P4 A file can hold another version than its name says: a `Kickstart1.3.rom` that is a 2.0. `Auto` reads the version inside and is not fooled, but who picks that file by its name gets the 2.0 without a word.

What Darkuni sees is not known. Alex suspects P4 (2026-12-30, translated: "I rather suspect they loaded something by file name that is really 2.0 instead of 1.3 but is called Kickstart1.3.rom or so"). The version in the menu shows P1, P3 and P4 alike.

## §2 Scenarios

| # | Solves | Scenario | Test | Where |
|---|---|---|---|---|
| S1 | P1 | 12 fitting files, the 1.3 last in the folder's order: `Auto` starts the 1.3, and all 12 are in the list by name | unit test of the ROM set | trx64-mc/amiga |
| S2 | P1 | The same on the Amiga 1200 with a 3.1 | unit test | trx64-mc/amiga |
| S3 | P1 | More fitting files than the list holds: the file `Auto` wants is still in the list and starts | unit test | trx64-mc/amiga |
| S4 | P2 | As S3: the menu says how many files are not shown | unit test of the text; emulator picture | trx64-mc/amiga |
| S5 | P3 | No 1.3 there: the menu names the file and the version that runs, for example `kick204.rom (2.04)` | unit test of the text; emulator picture, UX review | trx64-mc/amiga |
| S7 | P4 | `Kickstart1.3.rom` holds a 2.0 and is picked by name: it starts, and the menu says 2.0 beside its name | unit test of the text; emulator picture, UX review | trx64-mc/amiga |
| S6 | - | A stored choice of a file by name still names the same file after the update | unit test | trx64-mc/amiga |

## §3 Decision

- **D1** The list holds 32 files instead of 8: `ROMSET_MAX`, `max` in both cores' `[romset]`, the host's `RI_SET_MAX`. One number, no second mechanism.
- **D2** Behind that limit nothing is lost for `Auto`: the scan reads the version of every fitting file, and when the list is full the file `pick` prefers replaces the last one that it does not prefer.
- **D3** The files left out are counted. The status of the ROM set says `<n> more files not shown`.
- **D4** The menu always shows the file and the version that went into the window, read from the file and not from its name, with `Auto` and with a file picked by hand, where the ROM's state is shown today. The setting's own label stays.

## §4 Out

- Choosing by the file's name instead of the version inside it.
- Folders with more than 128 entries (`LIST_MAX`): as today.

## §5 While building
