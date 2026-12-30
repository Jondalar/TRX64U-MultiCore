# T363 — A core that came with the bundle, the installer or a copy by hand is linked to the registry: F5 knows it and offers its updates

**Status:** DONE (2026-12-26): released with host 0.3.9, #512 closed. Board (Alex, 2026-12-26, host 1532134a): F5 knows the cores of the release, passed.
**Repo:** TRX64U-MultiCore (the release tools, the installer patch, `apps/registry`, `host/app/lib/regclient.h`) and the registry repository `trx64-mc/registry` (index, branch `older-versions`).
**Number:** T363 (registry: `TODO.md`). Issue #512.
**Origin:** Alex, 2026-12-25, on #512 (translated from the issue's decisions): (a) cores that come with the bundle are connected to the registry from the start; (b) F5 recognises the cores that are on a card
already: the registry's list names size and SHA-256 of the earlier versions of each core too, a file that equals one of them is linked and shows `update`, so nobody who installed the 0.3.8 ZIP has to press `I` on every core;
to check first: the released hosts (0.3.5 to 0.3.8) read the longer list without trouble.
**Depends on:** T347 (the source record, F5's comparison), T239.4.2 (F5, the client), T358 (where the cores folder lies).
**Milestone:** M3.

---

## §1 The problem

A core is known to F5 by `<medium>/cores/<id>/<id>.source` (two lines: `url=` and `name=` of the registry), which F5 writes when it installs. The website's ZIP carries the record (T347 D8); the release bundle of this
repository, the installer and a copy by hand did not. Such a core shows `no source` until the person presses `I`, and `I` replaces the file.

- **P1 The bundle:** the release bundle holds no record, so the installer copies none.
- **P2 The index:** the list names one file per core, so F5 can compare a file that came another way only with the newest one (T347 section 4: "an older version cannot be compared"); everyone who installed an earlier bundle stays `no source`.
- **P3 F5:** a file without a record is read only when the version equals the entry's, and an older file is never recognised.
- **P4 The released hosts:** the longer list must not break a host that is already out (0.3.5 to 0.3.8).
- **P5 The copy tools:** `tools/board_put.sh` copies `.cor` files only.

## §2 Scenarios

| # | Solves | Scenario | Test |
|---|---|---|---|
| S1 | P3 | A core without a record whose size and SHA-256 are an earlier file of its entry: the record is written, the row shows the installed version and `update` | `test_regclient.cc` T512 S1 |
| S2 | P3 | A file of an earlier file's size and other bytes is hashed once, gets no record and stays as it is; a file of a size no file of the entry has is never read | `test_regclient.cc` T512 S2 |
| S3 | P2, P4 | The client reads a long `older` list (keeps 8), rows without size or SHA-256, other keys, a list of another shape: the entries still come | `test_regclient.cc` T512 S3 |
| S4 | P1 | A core with the record of a bundle shows installed and `update` without a file being read; `U` installs the update and the record is the same | `test_regclient.cc` T512 S4 |
| S5 | P1 | The release tool writes `<id>.source` in the form F5 writes, only beside a `.cor` that is the catalog's file; the form is the host's (read from `regclient.h` and `regclient.cc`) | `tools/test_release_add_cores.py`, `tools/test_make_release_mc.py` |
| S6 | P2 | The registry's index gets `older` per core and part from the history of `cores/`, newest first, at most 8, never the current file, the file stays at 64 KiB or less | registry `tests/test_history.py` |
| S7 | P4 | The four released clients (v0.3.5 to v0.3.8) run their own test unit with every entry of its index fixture carrying an `older` list: unchanged result | their `tests/hostapp/test_regclient.cc` against the changed fixture, §5 |
| S8 | P1 | The installer copies `<id>.source` to `cores/<id>/` for each `.cor` it copied, not for a core it did not copy; leaves a record that is there when the `.cor` was the same file already, and replaces it with a `.cor` it replaced | board or ue2emu (Alex), §5 |
| S9 | P3 | Pictures of F5: a card with a bundle core with record, an old release without record, an unknown file | ue2emu, §5 |

## §3 Decision

From 0.4.0 on (T53, 2026-12-30) the release holds no cores: the download page writes the records into its ZIP, and `release_add_cores.py` with its test is gone.

- **D1 The record** is what F5 writes: `url=https://github.com/trx64-mc/registry\nname=trx64-mc/registry\n` (`regclient.cc act()` and `link_step()`). `tools/release_add_cores.py` writes `<id>.source` flat beside each `<id>.cor` it takes
  from the catalog, after the file's size and SHA-256 are the catalog's, and checks again before the files are written (`check_records`). The `.txu` carries no core, so no record. The pre-release of the pipeline holds the cores the
  pipeline built, which are no registry files, so no record there.
- **D2 The index** (registry `tools/history.py`, `tools/indexgen.py`): each row of the kind `core` gets `"older": [{"sha256", "size", "version"}, ...]` (one object to a line), the earlier files of the core and part from the git history of
  `cores/<id>.toml` of the registry (every release of a core is one commit that changed its entry; the entry holds version, size and SHA-256 per part). The current file is not in the list, a file is listed once (by SHA-256), newest first,
  at most `MAX_OLDER` = 8 per core and part. The file is held to 64 KiB (`MAX_BYTES`): when it would be longer the oldest file of the core with most goes first, until it fits. The released hosts read at most 96 KiB (§5, proof). The workflow
  checks out the whole history (`fetch-depth: 0`); a checkout without git history writes no `older`. Host entries get none. One file per part, as before: a second file would be a second TLS handshake on every F5.
- **D3 F5** (`regclient.cc`): the client keeps size and SHA-256 of the first `RC_OLDER` (8) earlier files of each entry (heap, 36 bytes each, made when an index names one). A row `no source` is a candidate when its file's size is the entry's or one of the earlier
  files' (size first, from the directory, nothing read), no record is there and the file was not compared before (size and date, `link_seen`); then it is hashed in slices as T347 D9. A file that equals one: the record of its source is written,
  the rows are made again; the row shows the version of the file and `update` when the entry is newer. A file that is none: as before, no guess, nothing written. The version check of T347 D9 is gone (size decides what is read; the
  SHA-256 decides what is linked). `REGAPP_ABI` moved (`RcEntry`, `RegClient`).
- **D4 The installer** (`tools/patches/gideon-app/0006-t512-installer-source-records.patch`, `update_trx.cc`): a `<id>.source` of at most 512 bytes beside the update file is listed with the bundle (`BUNDLE_MAX` 64 to 128: 44 cores, 44 records, the apps), and copied to `<cores>/<id>/` after
  its `<id>.cor` was copied and its folder made; not for a core of the other FPGA, a failed copy or a core left out; a record on the card stays when the `.cor` there was the bundle's file already, and is replaced with a `.cor` that was another file (review, 2026-12-26: it could name another registry). The screen ends the step with `Source records: n written, m there already, k failed`.
- **D5 `tools/board_put.sh`** (the maintainer's overlay, side repository) copies `<id>.source` to `/SD/cores/<id>/`.

## §4 Out

- A file of an earlier release that was never in the registry's history (a pre-release or test build): stays `no source`, as before; `I` links it.
- A second index file for new hosts: not needed, §5 proof (decided by the proof the owner asked for first).
- Records inside `SD.zip` or a second zip for a hand copy: a hand copy is recognised by F5 (D3), or the person copies the `.source` file (INSTALL.md says so).
- Cores of a registry other than the official one: not in the bundle; F5 compares against every source in the list as before.

## §5 Built

Built 2026-12-25 on `t512-registry-link` (from `t53-100t-pkg`) and, for the registry, `older-versions` of `trx64-mc/registry`; neither is pushed. One test round at the end.

- **Where the earlier files come from:** the registry has no list of its own; its release history is the git history of `cores/<id>.toml` (one commit per release; on 2026-12-25 42 cores, 78 earlier files; a core has at most 6 today, the most is 8 by D2).
- **Index size (t50, live file as downloaded 2026-12-25 against the file `tools/buildindex.py` makes from the same history):** 18,392 bytes before, 27,977 bytes after (+9,585, 78 rows of 116 bytes). Bound: at most 8 rows a core and part, about 116 bytes a row, and the hard stop at 64 KiB (`MAX_BYTES`). With the 96 entries a host keeps
  and 8 rows each the untrimmed file would be 131,126 bytes by calculation; the trim (tested with a made-up limit, `test_history.py`) holds it at 65,536. The released hosts take 96 KiB (`RC_INDEX_MAX`), their kept file 128 KiB (`RC_KEEP_MAX`).
- **S7, the released hosts (the proof):** `v0.3.5` `v0.3.6` `v0.3.7` `v0.3.8` read the same way, line numbers of `apps/registry/src/regclient.cc` at v0.3.5 / v0.3.8: an entry's key that is none of `id name kind listed version url sha256 idcode size` goes to `js_skip` (459, 462 / 471, 474), which skips strings, objects and lists to a depth of 8
  (241, 244 / 253, 256; `older` is depth 3); the key buffer is 16 bytes (422 / 434) and `older` has 5; the entry count limit `RC_ENTRIES` 96 (512 / 524) counts entries, not their keys; the file limit `RC_INDEX_MAX` 96 KiB (`regclient.h` 33 / 37) is checked while the file comes (`b.over`, 1213 / 1247) and gives "the index file is too big". Run, not only read: each tag's own
  `tests/hostapp/test_regclient.cc` and `run_regclient.sh` (made in a scratch tree from `git archive <tag>`) with `older` (two rows, one with a nested key) in every entry of every index the test serves and in its `regindex-t50.json`: v0.3.5 314 checks, v0.3.6 312, v0.3.7 344, v0.3.8 361, 0 failed
  (the script is `old_hosts.sh` of the session's scratch folder; the test unit of a tag needs `ulimit -s 65520` on the Mac, the frame of its `main` is over the 8 MB default with or without this change). The SDK's `registry.py` (the published client) reads `id`, `version`, `sha256` of a row only. The website's
  `tools/prepare-mc-downloads.py` builds `{**entry, ...}` from a row: the new key goes into its catalog (+9.6 KB), no failure; Alex decides whether it drops it (§open).
  So no second file is needed.
- **F5** (`regclient.cc`): `js_older` reads the list in `parse_index` (whole rows only, 8 kept, anything odd skipped), `size_known` and `known_file` decide, `link_step` is otherwise T347 D9's (the version equality test is removed). `old_` is a heap table of 8 x 36 bytes per entry made at the first list that names one.
  Tests: `tests/hostapp/test_regclient.cc` T512 S1 to S4, 379 checks, 0 failed (T347 S12's "another version is not read" now says "another size": the card's 0.1.0 and the entry's 0.2.0 have the same size in that fixture and are compared; the check uses a file of another size). Before and after, `RcEntry` and `RegClient` changed:
  `REGAPP_ABI` 0x5ceb956a to 0xe01d5686 (`tests/hostapp/regabi.py --check` passes).
- **Release bundle:** `tools/release_add_cores.py` (`source_record`, `check_records`); `tools/test_release_add_cores.py` 3 tests and `tools/test_make_release_mc.py` (24 tests) pass. INSTALL.md (`release_notes_mc.py`) lists the records and says what F5 does for a core without one.
- **Installer:** patch `0006` applies to the file as it stands; `update_trx.cc` compiled and linked in the build image on the builder (no warning in the build log). **S8, the emulator pass** (`tests/updater/emu_t512.sh`, fixture `mk_t512_fixture.py`, 50T, Commodore 1.2.1 firmware, an `--emu-test` build of 4e94d6146, USB stick plus SD card, the cores to SD): PASS on the second run (the first stopped at the file browser: the script lacked one Return of the navigation of `emu_t53_100t.sh`; the installer was not involved). Stick: a, b, c, e as .cor, a, b, e, d as .source (d has no d.cor). Card before: b.cor equal to the stick's and another b.source; another e.cor and another e.source. Read back from the SD image: `cores/a/a.source` equals the stick's file; `cores/b/b.source` is the card's own; no `cores/c/c.source`; no `cores/d`, no `d.cor`; `cores/e.cor` and `cores/e/e.source` are the stick's; all four .cor copied byte for byte. Screen (`c64screen` dump in the run's `emu.log`, 40 columns, wrapped): `Source records: 2 written, 1 there alrea` / `dy, 0 failed`. Pictures: the picture of that line was not taken (the script's `png` fired during the copy, `2_source_records.png` shows `Record a.source`); `3_done.png` shows Update OK, 5 boot entries.
- **tools/board_put.sh** is in the side repository: changed there and in the overlay, not committed (the maintainer's repository).
- **S9, the emulator pass** (`tests/hostapp/emu_t512.sh`, kit of `ci/emu_kit.sh`, this build's `hostapp_emu.elf` and `registry.u2a` from `tools/dev.sh riscv`, the made-up index as the kept index `/Flash/trx/registry.idx`, no network): PASS. Log: `registry: beta is a file of trx64-mc/registry: source record written (bound)`; the card read back:
  `cores/beta/beta.source` is the record, `cores/gamma/` has none, `cores/alpha/alpha.source` is as it was. Pictures: Alpha `update`, Beta `update`, Gamma `no source` (the pictures are taken 30 s and 50 s after F5, so both show the end state).
  A first run with `--net user` reached the real registry (the emulator's NAT): its list replaced the made-up one (a read only); the script now runs without a network.
- **Not checked:** a board; F5's picture before the comparison; the T360 web UI (it reads `regclient.h` too; its `RcEntry` use is by field).
- **Review (2026-12-26, one independent read of the whole T363 code and of T53 for the 50T):** nothing that stops the pull request. Changed: a record is replaced with a `.cor` the installer replaced (D4); an over-long SHA-256 in `older` no longer
  refuses the whole list; a removed source takes its earlier files with it; a link makes only the rows of its core again, not the whole list (a card with a whole release without records made about 44 full reads); an erase that did not take after
  something was written goes back to the step's three attempts; the tests of the flash regions, of the bundle's records and of the update package run in the pipeline. Versions 0.3.9.
