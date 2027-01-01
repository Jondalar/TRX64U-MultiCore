# T407 — F5 opens from what is kept on the card: the list of the installed cores with their SHA-256, and the registry

**Status:** PROPOSED (2027-01-01).
**Repo:** this repository (`apps/registry`, `tests/hostapp`, manual); the host's side in `host/app/lib` comes from trx64-mc/sdk-foundation.
**Number:** T407.
**Origin:** Alex, 2027-01-01, after a measurement on the board (translated): "You are to work with caches! Core list with the SHAs -> cache, persisted! So that such a thing and building the picture and changing views does not take long. Cache the
registry beside it too, persisted, it has a SHA file, hasn't it? When that changes, load anew, else the cache counts." Before that: "Reading the registry takes much longer now ... the progress bar should perhaps come back there?"
**Depends on:** T239.4.2 D10 (the kept index), T319 (the core table), T363 (a core recognised by its SHA-256), T404 D5 (where F5 installs).
**Milestone:** M3; release 0.4.1.
**Architecture:** FAIL with small repairs, no new structure (2027-01-01); all of them are taken in §3.1, which goes before D1 to D7 where they differ.

---

## §1 The problem

**Who:** everyone who opens F5.

Measured on the board (50T, 578ff9b7, 2027-01-01; 51 entries in the index, 41 `.cor` in the cores folder, a network drive connected, no stick):

| Step | Time | The menu |
|---|---|---|
| index over the network | 4.5 s | runs on |
| after it: `index_take` (`[host] long pass 27790 ms`) | 28 s | stands still, answers no key and no network |
| F5 again, no network at all | 11.7 s to 12.5 s (four times) | stands still |

Why, read from `apps/registry/src/regclient.cc`:
- **P1** `refresh()` asks for every entry on every medium again: `find_cor`, `cores_dir` and `is_file` are a `stat` each, every `stat` searches the folder from its start, also for files that are not there, also on a network drive. Then it opens the `.cor`
  (`cor_info`) and its `.source`. Nothing of it is remembered. It grows with the registry times the folder.
- **P2** `clean_cut()` does the same search for `.old`, `.part` and the firmware's rests of each entry, after every read.
- **P3** Both run on the menu's task, without a bar.
- **P4** The kept index exists (`registry.idx`), but it is thrown away when the host's version or the boundary stamp changes, so the first F5 after an update starts from nothing. An unchanged index is loaded and taken in again at the first F5 of every start.
- **P5** The application `registry.u2a` is loaded anew at each F5. Its share of the 12 s is not measured.

## §2 Scenarios

| # | Solves | Scenario | Test | Where |
|---|---|---|---|---|
| S1 | P1, P5 | F5 a second time: the list is there within 1 s with 50 entries and 41 cores | count of file calls in the unit; time on the board | apptests; board |
| S2 | P1 | First F5 after power-on, nothing changed: the list is there within 2 s, from the card, before the network answers | the same | apptests; board |
| S3 | P1 | A `.cor` was added, replaced, deleted or renamed outside F5 (F3, FTP, computer): the row is right after the check; only that file is read | unit | apptests |
| S4 | P1 | Install, update and remove in F5: table and list are right at once, without reading the folder again | unit | apptests |
| S5 | P4 | The registry has not changed: the server says 304, nothing is taken in again, the time of the check is shown | unit with a made-up server; once on the board | apptests; board |
| S6 | P4 | The registry has changed: loaded and taken in, the cursor stays on its row | unit | apptests |
| S7 | P4 | After a host update the kept index and the table still count | unit | apptests |
| S8 | P3 | While anything takes longer than half a second there is a bar with "core k of n"; keys and network are answered; leaving F5 stops it | unit; emulator picture | apptests; emulator |
| S9 | P1 | The table's file is damaged, of another format or missing, the card is write protected, the stick or network drive is away: it is made again or done without, no wrong mark | unit | apptests |
| S10 | P2 | A download that was cut is still cleaned up, without a search per entry | unit | apptests |

## §3 Decision (proposed)

- **D1 One table of the installed cores,** in the settings folder beside `registry.idx`. Per `.cor`: path, size, date, version, SHA-256 (when known), what F5 and the patches need of it (bitstream hash, source record). A row counts while name, size and date in
  the folder are the same. The SHA-256 is known from the download, or from the comparison of T363, which then runs once per file and not once per start.
- **D2 The folder is read, not searched.** One listing per cores folder gives names, sizes and dates; every question (`find_cor`, `cores_dir`, `.old`, `.part`, `.source` there or not) is answered from it. A file is opened only when its row does not count.
- **D3 The list first, the check after.** F5 shows index and table at once. The listing is compared behind it, off the menu's task or in short steps, with a bar when it takes longer than half a second.
- **D4 The registry by its mark.** The server's `ETag` is kept with each index and sent along (`If-None-Match`). 304: the kept index counts. Tried on 2027-01-01 against the released index: 304, 0 bytes, through the redirect. So no registry needs a new file, others'
  registries included. There is no SHA file today.
- **D5 The index's text does not depend on the host,** so neither the host's version nor the boundary stamp throws it away; its own format number does. The FPGA part and the address stay in the key.
- **D7 A folder of its own, `caches`, in the MultiCore folder; binary files, fast look-up** (Alex, 2027-01-01, translated: "you can create a caches folder under MultiCore. And then really fast algorithms. Binary for all I care."). Rows of fixed size, sorted by
  name or by a hash of it, read in one go and searched in memory; no text to parse. The index is kept in the form F5 uses, not as JSON that is parsed again. Everything in `caches` may be deleted at any time: it is made again, nothing is lost. `registry.idx`
  moves there. Whether the other remembered files (`menu.rows`) follow: architect. This replaces "in the settings folder" in D1.
- **D6** The application stays loaded or not: to be decided when its share is measured (P5).

### §3.1 After the architect's review (2027-01-01)

Chosen by the coordinator from the review, open to Alex's word.

- **E1 (D1) No second table: `CoreTable` (T319) is extended and written to the card.** It has a row per `.cor` with size and date already, and F8, the setup and the page use it; F5 goes past it. New in a row: version, bitstream hash, file SHA-256 (empty: not known), the text of
  the `.source` record (up to 160 bytes). 128 rows, about 59 KB (estimate). The host owns it; `registry.u2a` asks through `RcEnv`. The boot menu keeps its own `menu.rows`.
- **E2 (D7) The index stays as the JSON text it came as, inside the binary file.** A dump of the structures would be void after every host update, which is P4 again. 45 KB are one parse; its time is measured, and another form is talked about above 200 ms.
- **E3 (P1) The patch rows** take the bitstream hash from the table (`bits_in_menu` opens up to every `.cor` of the boot menu today).
- **E4 Order:** the table is told after the `.source` record is written, in `act()` and in `link_step()`.
- **E5 A row whose file is not read yet** shows `...`; install, update and remove on it say that it is still being read. The page gets the same mark.
- **E6 The listing has no limit** (256 entries today, folders first). One that breaks off never means "not installed": the old rows stay.
- **E7 A medium that is away** keeps its rows in the file; they are not shown.
- **E8 Short steps on the menu's task,** one per pass, none within 200 ms of a key, like the comparison of T363. The listing at once, then only new and changed files, then the network. No job of T389.
- **E9 (D4)** The mark is sent only when that registry's index came from the file. No mark from the server: compare the body, equal counts as 304. One registry 304 and another 200: the first one's text comes from the file. On 304 nothing is written.
- **E10 Folder:** a class of its own in `setloc`: `<MultiCore folder>/caches`, `/SD/caches` in the root layout. Not inside `cores`. The move in F8 does not copy it and removes it at the old place. Settings in the flash without a folder: the index stays in `/Flash/trx`, the table
  lives in memory only. The old `trx/registry.idx` goes when the new one is written. `menu.rows` and `tls.sessions` stay where they are.
- **E11 Writing:** once when the steps are finished and after each action, only when the content differs, with a checksum and a format number; before a core can be started. "Not a core this host reads" is never kept.
- **E12 (D6) The application stays loaded after the first F5;** only its client is made anew. Loading is about 0.8 s (estimate) of the 1 s, against 275 KB of about 5 MB of memory. Checked by the measurement.
- **E13 S2 does not cover the very first time,** when nothing is kept: every core is read once, in steps, with the bar.
- **Known limits:** a file replaced by one of the same size and date is not seen (T319 D8); a `.source` changed from outside alone is seen only when the `.cor` changes; a dead network drive blocks for its own timeout.

## §4 Out

Nothing decided. The time the menu itself takes after a start (`menutime.txt`) is not part of this.

## §5 Decisions taken while building

**M1 Where the time goes (board, 50T, log build 01c8792e, 2027-01-01; one medium with cores, a network drive connected, no stick).** Lines of the host's log:

```
registry: time: 53 rows 10205 ms (number/ms): stat 124/4470, cores folders 124/925, .cor 33/2070, source 33/2030, firmware in menu 2/0
registry: time: index taken: parse 55 ms, keep 165 ms, cut downloads 15810 ms, rows 10220 ms
registry: time: kept index: read 130 ms, parse 135 ms, rows 10210 ms
registry: time: application load 440 ms, client 120 ms
listing /SD/MultiCore/cores: 92 entries, 70 ms
```

- The search for rests of cut downloads is the biggest part (15.8 s), then the rows (10.2 s, the same with the second F5). One `stat` takes 36 ms, the whole listing with size and date 70 ms. So E1 and D2 take nearly all of it away.
- The index's text is no cost (55 ms and 135 ms): E2 is confirmed, no other form.
- `bits_in_menu` (E3) cost nothing here: the hashes of the boot menu were known.
- Loading the application is 0.56 s with its client and takes 366 KB of memory (3503 KB free before). E12 stays: without it S1 would use more than half of its second for that.

**M2 With the cache (board, 50T, build b924d6ff, 2027-01-01, same board and card).**

| | M1 | M2 |
|---|---|---|
| F5 again | 11.7 s to 13 s, menu stands still | 1.4 s until quiet, three times; one pass of 1240 ms to 1290 ms |
| F5 the first time after the update, nothing kept of the cores | 33 s | list after about 2 s, then one core per step (about 0.46 s each) with keys |
| R, registry unchanged | 4.5 s and 28 s of standstill | 4.7 s behind the list; 304 from GitHub, "no registry has changed", nothing written |

The pass: client 120, index read 135, parse 130, rows 400 (listing 65), the rest not yet known. `caches` holds `cores.tbl` (33440 bytes) and `registry.idx` (45281 bytes). Not measured: the first F5 after power-on with a filled cache (S2).

**Review (2027-01-01):** no-go for one deviation (the table went to the flash without a MultiCore folder, against E10) and smaller faults; all in repair, with the search for the unknown part of the pass.

**M3 After the repair (board, 50T, build 21c9f20c, 2027-01-01).** F5 again: 0.8 s, twice (one pass of 770 ms and 780 ms: checks 85, folders 230 of them the listing 70, rows 65, drawing 45; the rest is not itemised). First F5 after a restart with a filled cache: an answer
after 1.8 s, quiet after 9 s with the question to the registry behind the list. S1 and S2 are met. The client with its index stays loaded after F5 is closed; the former unknown part was a loading screen and a second drawing, the kept TLS sessions, a table written
without a change, and the patch folders.

**Second review (2027-01-01, the repair only):** three medium and two low faults, all repaired (`remove()` read all waiting cores; a registry added while a client was in use was not read by the next F5; F8 worked on the parked client's list; the answer to "which medium"
outlived F5; the record of a core beyond 128 rows). `test_regclient` green with two new checks. These last lines have not been on a board.

**Board test, 2027-01-01 (Alex, host c50c1185, XC7A50T): PASS.** The update installs; F5 opens fast, again after a power cycle; nothing stands still.
