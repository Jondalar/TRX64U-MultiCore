# T419 — Cores and ROMs opens from a cache

**Status:** PROPOSED (2027-01-02). **Asked by:** Alex (2027-01-02, translated: "Good point", then "Ok, let us do it that way": a small pull request of its own after #591), for release 0.4.1.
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

## §3 Decision (proposal)

- D1 A binary file `caches/romsums.tbl` beside `cores.tbl` (T407 D7): per file path, size, date and SHA-256. A row counts while size and date are the same. Limit as in T319 D8: a file replaced by one of the same size and date is not seen.
- D2 One service for the sums of ROM files; the page (`coremaint.cc`) and the import and start search (`romimport.cc`) ask it.
- D3 Before `DEL` deletes a file because a copy of it is in a core's folder, both files are read again.
- D4 The file is written once after a scan, only when something changed, never to the flash of a board whose MultiCore folder is on a card or stick.

## §4 Out

- The reading of the folders itself. Its time is measured with this change.
