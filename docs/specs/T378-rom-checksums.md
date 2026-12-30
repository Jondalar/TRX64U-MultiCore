# T378 — Optional checksums for the ROMs in a core's description

**Status:** IN PROGRESS (2026-12-30): released with host 0.4.0 and SDK 0.10.0; open: the sha1 rows into our cores. For 0.4.0 (Alex, 2026-12-28, translated: "Candidates without the 0.4.0 label ... all into 0.4.0").
**Repo:** trx64-mc/sdk-foundation (`desc.toml`, record, menu), TRX64U-MultiCore (the ROM import, T373).
**Depends on:** T373.

## §1 The problem
- **P1** The ROM import of F8 finds a file by its name only; a known dump with another name is not found.
- **P2** The menu cannot say which version a ROM is.

## §2 Scenarios
| # | Solves | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | The import finds a listed dump under any name and says for which core and role | host test, emulator |
| S2 | P1 | A file whose name and size fit and whose checksum is not in the list is accepted as today | host and core test |
| S3 | P1 | A core without the field behaves as before; an older host reads a `.cor` with it, a new host an old `.cor` | record test with the released readers |
| S4 | P2 | The core's menu names the version of a listed ROM | core test, emulator |

## §3 Decision
- **D1 (#517)** the field is optional and never refuses a file.

D2 to D8 are as built (2026-12-28), not yet confirmed by Alex.

- **D2 The field.** `sha1 = ["<40 hex digits>", "<40 hex digits> 901486-07 PAL"]` in a `[[rom]]` or in the `[romset]` of `desc.toml`: the SHA-1 of the known dumps, the preferred one first, each with a label of up to
  23 printable ASCII characters behind a blank if wanted. The same sum twice in one list is refused, as are more than 128 sums in one core.
- **D3 In the `.cor`:** a record of its own, type 11 (`coreapp/src/romsum.h`: magic `TRXS`, version 1, the count, 48 bytes per sum: 20 bytes SHA-1, the number of the ROM or 255 for the ROM set, the label), with
  `sums_size` and `sums_sha256` in the manifest. Not in the description record (6): that one stays byte for byte what it was. The hosts from 0.3.5 on skip a record type they do not know.
- **D4 What the import takes, for each ROM of a core:** (1) a file with a name the core takes in a folder named as the core, as before; (2) a listed dump under a name the core takes; (3) a listed dump under any other name,
  the preferred one of the core's list first; (4) a file with a name and a size the core takes, as before. So a listed dump goes before a file that only has the right name, unless that one lies in the core's own
  folder of the collection. A core that takes any Kickstart gets the listed ones first and then the others as before.
- **D5 The name a listed dump gets:** its own if the core takes it; else the core's name for that ROM with the first word of the label in it (the PET chooses its model by the name); else the first of the core's names that is free.
  What lies in the core's folder already is never overwritten.
- **D6 Speed:** only a file whose size fits a ROM with listed dumps is read for its sum, once, in the task of the import with its progress line; `<-` stops between two files.
- **D7 The core's menu:** the row of the ROM says `Auto (<label>)`, its foot `In use: <label>. RETURN lists the files that fit`; the list of files says label and size. A list reads at most 1 MiB of files for this; the
  rows after that say the size alone. A core with a ROM set names file and label in F8, line `ROMs`.
- **D8 The sums of our own cores** come from public lists only, with the source at each value: [T378-sha1-rows.md](T378-sha1-rows.md). They are pasted into the core repositories when a core moves to the SDK that has the field.

## §4 Out

- The pasting into the core repositories (D8): each core's own release.
- One file per ROM as T373 has it: a PET that switches models needs several files of one role; the import gives it the preferred one.
- PET 4040 and 8250 controllers, the C128 system ROM image: no public list has a sum of these files ([T378-sha1-rows.md](T378-sha1-rows.md)).

## §5 Built

- 2026-12-28: the field and the record (`tools/descrec.py`, `tools/cor_pack.py`, `coreapp/src/romsum.h`), the core's side (`bundle.cc`, `roms_block.cc`, `menuctl.cc`, `run.cc`), the import (`romimport.cc`,
  `host_core_flow_roms.cc`). The same in the SDK (branch `rom-sums`), with the section "Checksums of the known ROM dumps" in its readme for core authors.
- S3, the released readers: `tests/hostapp/rom_sums_readers.py` (by hand: it needs the tags) compiles the record readers of v0.3.5 to v0.3.10 and this tree's, and reads a core with named ROMs and one with a ROM set, each
  packed with and without the field: 12 of 12 `PASS v0.3.x, ...: the .cor with sha1 reads as the one without`, 2 of 2 `PASS this tree, ...: reads both files, the sums of the one that has them`.
- Units (dev run 52308286220, ok): `test_romimport: 80 checks, 0 failed` (S1, S2), `romchoice: 138 checks, 0 failed` (S2, S4), `test_bundle: 125 checks, 0 failed` (S3), `test_correc: all ok` (S3),
  `test_descrec: 2747 checks, 0 failed`. After it one line of `romimport.cc` changed (the board's printf knows no `%.*`, found by lint): `test_romimport` again on the Mac, 80 checks, 0 failed.
- S1, S2, the import in the emulator (`emu_host040.py --only=roms`, 480p, without the web page; released .cor files with a made-up record 11): `11 rows, 0 FAIL`. The list says
  `basic-318006-01.bin (BASIC, 318006-01) from drawer/eprom 7.bin`; the three listed dumps lie in the cores' folders with the right contents, a KERNAL that is not listed was taken as before.
- S4, S2, the core's menu in the emulator (`tests/ui/features_cores/romsums_vc20.feature` of the SDK, SDK run 52311286999 on `rom-sums`: `14 passed, 0 failed, 0 errors`): `KERNAL` shows `Auto (TEST-07 PAL)`, the list
  `TEST-07 PAL  8K`, `TEST-06 NTSC  8K` and, for a file nobody lists, `8K`.
- Not checked: the board; a Kickstart's version on the line `ROMs` in the emulator; a drop on the web page with listed dumps (it is the same import).
