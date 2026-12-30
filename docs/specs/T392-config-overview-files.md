# T392 — The config overview shows only patches whose files are there

**Status:** BUILDING (2026-12-30): D1 built (§5); open: S5 on the board.
**Repo:** made in trx64-mc/sdk-foundation (`host/app/lib/host_core_txp.cc`, `host_core_cfgov.cc`), copied here with the next sync; the test is in TRX64U-MultiCore (`tests/hostapp/`).
**Number:** T392.
**Origin:** Alex, issue #544: a patch was deleted, the config overview of its firmware (F1, RIGHT) still lists it. Decided by Alex: the overview checks when it opens whether the files are still there, however they were deleted.
**Depends on:** nothing. Both files are the same before and after T389.
**Milestone:** M3, release 0.4.1.
**Architecture:** open.

---

## §1 The problem

**P1 The overview takes the patches from memory.** `hc_cfgov_open()` (`host_core_cfgov.cc:333`) reads the configs of a core from the folder each time. The patches come from `hc_entry_patches()` (`host_core_txp.cc:157`), whose list is read once and kept.

**P2 Not every way of deleting tells that list.** The File Browser, F5 and a change of the medium call `hc_cfgov_forget()`. A file deleted over FTP, or on a PC or network drive without a change of medium, does not. The row stays, and so does the number of configs on the F1 row.

Which way it was in #544 is not known. The fix does not depend on it.

## §2 Scenarios

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P1, P2 | The list is in memory, the patch file is removed behind the host's back, the overview opens: the row is gone, the others are there | `tests/hostapp/test_txp_host.cc`: remove the file from the test's file system without `forget`, then `hc_cfgov_open` | unit |
| S2 | P1 | A patch file that came the same way is listed | same test | unit |
| S3 | P2 | After S1 the F1 row counts one less | same test | unit |
| S4 | P2 | Nothing changed: no patch file is opened again, also with a broken `.txp` in the folder | same test, counts the opened files | unit |
| S5 | P1, P2 | Delete a patch over FTP, then F1, RIGHT: the row is gone | by hand | board |

## §3 The decision

**D1 The overview compares when it opens.** `load()` keeps a checksum of the `.txp` names it saw in both patch folders, before it sorts any out. A small function in `host_core_txp.cc` lists the folders again, makes the checksum the same way and compares. If it differs, it calls the existing `hc_cfgov_forget()`: list and counts are read again. If not, no file is opened. `hc_cfgov_open()` calls it before `hc_entry_patches()`.

A listing is compared with a listing, not with the list in memory: that list leaves out a broken file, a refused name and a second file of the same name, so one broken `.txp` would mean "different" at every open.

The check costs one or two directory reads and also finds a patch that was added. A missing folder counts as empty.

**D2 The stored default config of the menu entry is left alone.** If it names a patch that is not there, the overview opens on `No config`. The medium may only be missing for the moment. The File Browser goes on clearing it, because there the person deleted the file.

**D3 The gap in T389: its list `configs` has no patches.** `u_configs` (`host/app/lib/hostlists.cc:167-186`) gives only the config files, so page and terminal cannot show what the overview shows. T389 W3 adds the patches, through the same check as D1. It is built there, not here.

## §4 Out
- Telling the list from the FTP server: the check when it opens covers every way with one piece of code.
- An overview that is open while the file goes: it is right the next time it opens.
- A file with the same name and new content: that is not this fault.

## §5 Decisions taken while building
- Built (2026-12-30): `hc_txp_changed()` in `host_core_txp.cc`, called by `hc_cfgov_open()`. The checksum is a sum of one hash per name, so the order of a listing does not count; each folder has its own start value.
- Unit run on the Mac: `test_txp_host` 244/0 (S1-S4). S5 (board) not run.

## §6 Questions for Alex
None. The decision is in the head.
