# T419 — Cores and ROMs opens from a cache

**Status:** BUILT (2027-01-02), board times below. **Asked by:** Alex (2027-01-02, translated: "Good point", then "Ok, let us do it that way": a small pull request of its own after #591), for release 0.4.1.
**Repo:** sdk-foundation (`host/app/lib`), then `FOUNDATION` here. No SDK release, no rebuild of a core.
**Depends on:** T407 (the folder `caches`, `cores.tbl`), T414 (the ROM folder), T319 (the core table).

## §1 The problem

- P1 The page `Cores and ROMs` (F8) reads and hashes every ROM file whose size another one has, each time it opens, and again after the ROM folder is set or cleared. Measured on the board on 2027-01-02 (host 800da6b0, 153 files): up to 51 s in
  one pass of the menu (`long pass 51435 ms`), about 110 ms a file. It shows its progress and can be stopped. Host 0.4.0 does the same.
- P2 The search for a missing ROM at a core's start took about 17 s with `/SD/roms` as the ROM folder (the same board). How much of it is hashing is not measured.

## §2 Scenarios

| # | Solves | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | The page opens a second time, also after a restart: no file is hashed that has not changed | unit, board (time) |
| S2 | P1 | A file is new, or has another size or date: it alone is hashed | unit |
| S3 | P1 | The cache file is missing, cut, of another format, or the medium is read only: the page works as today | unit |
| S4 | P1 | The ROM folder is set or cleared: the page comes back without the comparison | unit, board |
| S5 | P2 | A core's start with a missing ROM uses the sums that are known | unit, board (time) |
| S6 | P1 | Deleting on the page never trusts a remembered sum alone | unit |

## §3 Decision

Architect 2027-01-02: FAIL with small repairs, no new structure; all are taken in here.

- D1 One sum for ROM files everywhere: SHA-1 (`Sha1`, `coreapp/src/romsum.h`), the one the import and the start search know dumps by. The SHA-256 used for "are these two files equal" goes (`coremaint.cc`, `romimport.cc`).
- D2 A binary file `romsums.tbl` in the folder of `cores.tbl`, one service (`host/app/lib/romsums.h`). Row, 36 bytes: 8 bytes of the SHA-1 of the lower-case path, size, date, SHA-1. At most 1024 rows; a full table gives up a row that was not
  asked for since it was loaded, and if there is none the new one is not kept. The frame of the file (magic, format, checksum, write only when different) moves out of `CoreTable::load/save` and both use it; the format of `cores.tbl` stays.
- D3 A row counts while size and date are the same. A date before 1980-01-02 is no date: the import and the start search always read such a file; the page may use the remembered sum, it only shows. A file replaced by one of the same size and
  the same valid date is not seen until `caches` is deleted (the limit Alex was told on 2027-01-02, as with the `.cor` files); the manual says it.
- D4 A delete never trusts a sum: `CmOrphan` names the copy, and `cm_delete` compares both files byte by byte right before the delete of an old ROM file. Not equal or not readable: refused, the file stays, both rows are forgotten.
- D5 `cores.tbl` is loaded at the first use of `host_table()` and saved by `host_table_save()`; F8, the setup and the start search get it too, not only F5. After a restart the page does not read every `.cor` again.
- D6 After a pick or a clearing of the ROM folder the page shows the report it has; only an import scans again.
- D7 Written once, at the end of a scan (also a stopped one), of an import's sort and of a start search, only when changed. Never to the flash; without a MultiCore folder on a card or stick the table lives in the memory only. The path is made
  from the folder of `cores.tbl` in a host header, not in `SETLOC_FILES` (that would change REGAPP_ABI). The move of the MultiCore folder removes the file too.
- D5a (review 2027-01-02) `cores.tbl` is read at the first listing, not when the board starts, so a stick that comes late is not missed and a direct start does not wait for it. A core's start does not list the folder: `core_fresh` compares
  the size and date of its `.cor` first, or a core replaced over FTP would start with the ROM rows of the one before.
- D8 One log line for each scan and each start search: cores read and ms, ROM files read / remembered and ms, total ms. It says what is left.

## §4 Out

- The reading of the folders itself. Its time is measured with this change (D8).
- The page compares at most 160 ROM files (`CM_FILES`), as before; Alex's board has 153.

## §5 Built

Built 2027-01-02 (sdk-foundation `host/app/lib`, copied by `tools/foundation_sync.py`). The copy also brought `app/sdkpkg/SDK_VERSION` 0.13.0 and `readme.in` of the foundation's 0.13.0 commit; `sdk.pin` is unchanged.

Decided while building, for Alex to see:

- `romsums.h` and `cachefile.h` are headers only, in C++11 (the native tests build with `-std=gnu++11`): `inline` functions with their state inside, no new line in a link list. The counters and the clock of D8 are in `cachefile.h`.
- `CmOrphan` names the copy by its path. Cost: 80 x 200 bytes more in the static report of the page. The table of the sums takes 1024 x 37 bytes of heap from its first use.
- `HostPageEntry.mtime` lies in what was padding: an entry is still 272 bytes (`static_assert`).
- A cancel of the folder pick comes back without a scan too (it is the same way back as a pick or a clearing).
- `cores.tbl` is written after a scan of the page, after a start search, when the setup wizard closes and, as before, by F5.
- A file whose length differs from what the listing said is not remembered.
- D6 is proven by `hc_cm_show` in `test_coretable`: `host_core_ui.cc` (the pick's end) is in no unit test's link.

Proofs (units run on the Mac, 2027-01-02):

| # | Proof |
|---|---|
| S1 | `test_coremaint` t419: the second scan opens no ROM file, also after the table was forgotten and read from `romsums.tbl`; `test_coretable`: `cores.tbl` read by `host_table()`, 0 `.cor` reads after it. Time on the board: open |
| S2 | `test_coremaint` t419: another date reads that file alone, another size the files of that size |
| S3 | `test_coremaint` t419: file missing, cut, foreign, three bytes, or not writable |
| S4 | `test_coretable`: the page comes back from its report, no scan, no read. Board: open |
| S5 | `test_romimport` t419: a second search and the start search open no file they know; a file of 1980-01-01 is read every time. Time on the board: open |
| S6 | `test_coremaint` t419: other bytes under the same size and date: the delete is refused, the file stays, both are read again |

**Board, 2027-01-02** (host b8e1d693, the SD card of the reports, 26 cores, 153 ROM files, over the board's interface):

- The page with the host before (800da6b0): 59.5 s. First opening with this one: 62.6 s (`26 cores read in 2680 ms, ROM files 153 read / 0 remembered in 41430 ms, total 61585 ms`); again: 8.1 s (`0 cores read, 0 read / 153 remembered`); after a
  restart 9.7 s; after ROM files had changed and the ROM folder was cleared 10.6 s.
- The search at a start with a missing ROM (VC-20 without BASIC, ROM folder `/SD/roms`): about 2 s when a file of the right name is there; without one 18 s, and 16.9 s the second time with `0 read / 32 remembered in 0 ms`. So P2 is not hashing: the time
  goes into walking the folders, and this cache does not help there. It happens once per missing ROM, the file is copied to the core.
- What is left of the page's 8 s is the walk too. The menu stands still meanwhile (one long pass).
- The update kept menu, settings and the auto start.
