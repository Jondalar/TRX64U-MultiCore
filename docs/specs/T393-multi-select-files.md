# T393 — Several files are copied, moved or deleted in one go in the File Browser

**Status:** PROPOSED (2026-12-30), architect's corrections taken in.
**Repo:** the browser is made in trx64-mc/sdk-foundation (`host/app/lib/host_core.cc`, `host_core_flow_fileops.cc`, `hostui.cc`, `hostdecl.cc`, `app/view/trxbrowse.*`), copied here with the next sync; the web page (`host/web/app.js`), tests, emulator script and manual are made in TRX64U-MultiCore.
**Number:** T393.
**Origin:** issue #555, "Multi-Select Files for File Operations (copy, move, delete)". A comment there asks for files and directories.
**Depends on:** T389 (`files.copy`, `files.move`, `files.delete`) merged first.
**Milestone:** M3, release 0.4.1.
**Architecture:** open.

---

## §1 The problem

**P1 F3 of the host handles one file at a time.** C, M and DEL take the row under the cursor (`host_core_flow_fileops.cc`, one source path).

**P2 The core's Library can do it already, the host cannot.** There SPACE marks a row and goes to the next, C= A marks all, C= N none, and a marked row has `* ` before its name (`coreapp/src/menuctl.cc:5826`, `screens.cc:974`). The two are not one component: the Library is `filemgr`/`screens`, F3 is `trxbrowse` and the host's own service. So the Library needs no change, and F3 has to take over its keys and its look.

**P3 The operations take one path.** `files.copy`, `.move` and `.delete` (`host/app/lib/hostops.cc`) are one file per call, one job at a time. The job behind copy and move (`FilesJob`, `host_core_flow_fileops.cc:228`) knows one plan; delete is no job at all. The board's own C and M do not use that job, they copy inside the key.

**P4 The target is chosen in the same browser.** C and M turn the browser into the chooser of the target folder. Marks that go when the folder changes would be gone before the copy starts.

**P5 The host does not copy or move folders, and deletes only empty ones** (`fo_plan()`, `coreapp/src/fileops.cc:40`; `hc_fo_delete_check()`).

## §2 Scenarios

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P1, P2 | SPACE marks and goes on, SPACE again takes the mark away, C= A all, C= N none; `..` and a medium cannot be marked; another folder drops the marks | `tests/hostapp/test_browser_n.cc` | unit |
| S2 | P1, P3 | Three marked, C, choose a folder: one job, three files there, marks gone | `test_fileops.cc` | unit |
| S3 | P1, P3 | The same with M; the source files are gone | `test_fileops.cc` | unit |
| S3a | P4 | Three marked, C, walk to another folder, cancel: the first folder is back with its three marks | `test_browser_n.cc` | unit |
| S4 | P1 | Three marked, DEL: the question names the number and the menu entries that use one of the files; DEL again deletes, another key does not | `test_fileops.cc` | unit |
| S5 | P3 | One target exists: Yes writes over it, No leaves it and goes on, `All` asks no more | `test_fileops.cc` | unit |
| S6 | P3 | A protected file among the marked ones is left out and named at the end; a full medium stops the rest | `test_fileops.cc` | unit |
| S7 | P3 | Stop during file 2 of 3: file 1 is there, no half file, file 3 is not touched | `test_hostjobs.cc` | unit |
| S8 | P1 | Nothing marked: C, M and DEL do what they do today | the present tests stay green | unit |
| S9 | P2 | Marks, foot, question and progress at 1080p and 480p | `tests/hostapp/emu_browser_n.sh`, then the UX review | emulator |
| S10 | P1 | The web page: a mark set in the page shows on the board and the other way; copy of the marked files; without marks Delete sends `files.delete` with the path | `tests/hostweb/views.py` for the page, `emu_web.py` with the board's app | page test, emulator |
| S10a | P3 | `files.copy` with one path does what it does today, for page, REST and terminal | `test_hostapi.cc` | unit |
| S11 | P1 | Mark, copy to a USB stick, delete, on a real card | by hand | board |

**Only with answer 2 to Q1:**

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| F1 | P5 | A folder with subfolders is copied; every file is there and read back | `test_fileops.cc` | unit |
| F2 | P5 | Moved on the same medium (rename) and to another medium (copy, then delete); a file that could not be copied stays at the source, and so does its folder | `test_fileops.cc` | unit |
| F3 | P5 | Deleted with its content; the question names the folder, the number of files and the menu entries below it | `test_fileops.cc` | unit |
| F4 | P5 | A folder into itself or below itself is refused | `test_fileops.cc` | unit |
| F5 | P5 | A folder of that name is at the target: its content is filled up, files that exist are asked about | `test_fileops.cc` | unit |
| F6 | P5 | A file of the host inside: a move or delete of the folder is refused before anything is changed | `test_fileops.cc` | unit |
| F7 | P5 | Not enough room for the whole folder: refused before the first byte | `test_fileops.cc` | unit |
| F8 | P5 | Stop in the middle of a folder: whole files only, the source is untouched for what is not done | `test_hostjobs.cc` | unit |
| F9 | P5 | A move of the MultiCore folder still works after its tree walk became shared | the present tests of the move | unit |

## §3 The decision

**D1 Keys and look are those of the Library.** SPACE, C= A, C= N, `* ` before the name, `SPACE mark` in the foot. The line that shows the position says how many are marked. SPACE is not used in F3 today.

**D2 C, M and DEL take the marked rows; without marks, the row under the cursor.** All other keys stay with the row. Marks are kept by name, only for the folder shown, and go when the folder changes or the work is done; files that failed or were left out stay marked.

**D3 C and M take the list along.** When the key is pressed, the names and the source folder go into the pick (`Pick`, today one path). Then the browser may change folders. Cancel brings back the folder, the cursor and the marks.

**D4 One engine for one and for many.** `FilesJob` takes a list: source folder, names, target, and copy, move or delete. The board's keys, the page and `files.copy`/`.move`/`.delete` all start it; an operation with one path is a list of one. So there is one progress, one cancel and one end line. The operations keep their one path. The terminal resolves `*` and `?` itself and keeps one call per file (T386 D7).

**D5 The questions.**
- Copy and move: a file is there already: `Yes`, `No`, `All`. With a list, `No` leaves this file out and goes on, and `All` holds for the rest of this job. With a list of one there is no `All`, and `No` ends the job as today.
- Delete: one question for the list, with the number and the menu entries that use one of the files. On the board it is answered with DEL as today.

**D6 One progress page:** `File 2 of 7`, the name, the bar of this file. Stop ends the file that runs and leaves out the rest.

**D7 One line at the end:** `6 copied, 1 left out: <first reason>`. A refused file does not stop the others. A full or missing medium does.

**D8 Marks are shared state (T360 D13).** The state that board and page read gets the number of marks; a small list `marks` gives the names, read through the UI task like the other lists of the host. The page shows a tick box per row.
- New actions `browse.mark`, `browse.mark_all`, `browse.mark_none`. They change no file, so they count as navigation in the check of T389 D12.
- With marks, Copy, Move and Delete of the page act on the marks, as the keys do.
- Without marks, Delete sends `files.delete` with the path. Copy and Move need a target first: the page starts the shared pick as today, and its end starts the job of D4. A client that knows the target sends `files.copy` with both paths.

**D9 Only with answer 2: folders with everything in them.**
- The tree walk `Walk` in `mcmove.cc` becomes a shared one; no second one is written. Only the walk is shared: what `mcmove.cc` does per file (new paths in `.cfg` files, the comparison before it deletes) belongs to the move of the MultiCore folder.
- A folder into itself or below itself is refused.
- A folder that exists at the target is filled up; the overwrite question is asked per file.
- The host's own files, `boot.cfg` and `menu.cfg` are looked for in the whole folder first. If one is inside, move and delete of that folder are refused.
- The room for everything is checked before the first byte.
- Menu entries that point at a file below the folder are found by the path in front, named in the delete question and marked missing afterwards.
- On the same medium a move is one rename. To another medium it is copy, read back, then delete.
- `files.copy`, `.move` and `.delete` take a folder path for every client.

## §4 Out
- A change of the core's Library: it has this.
- Marks across several folders: the Library has none either.
- Copy and paste keys (C= C, C= V) in F3: F3 has its own way with C and M.
- Add to menu, start, unzip for several files: #555 asks for copy, move, delete.

## §5 Decisions taken while building

Built 2026-12-31 (sdk-foundation branch `fleet-multi`, synced into this tree). One engine, `host/app/lib/fobatch.cc`: it looks at the whole list (and each folder's tree) before anything changes, then does at most one file
per step; the job `FilesJob` drives it for the board's keys, the page and `files.copy` / `.move` / `.delete`. The tree walk moved from `mcmove.cc` into `host/app/lib/fowalk.h`; the marked names are `host/app/lib/fonames.h`.

Proofs: S1, S3a `tests/hostapp/test_browser_n.cc`; S2 to S7 and F1 to F8 `tests/hostapp/test_fileops.cc` (engine, with six negative controls on the delete and move paths); S2 to S5, S7, S8, S10 (board keys and intents), F3, F4 and
`files.*` with a folder `tests/hostapp/test_hostops.cc` (`t393`); F9 the present `test_mcmove`, whose control for "a folder that cannot be read" now breaks `fowalk.h`.

Decided while building, for Alex to see (none of these is a decision of Alex's):

1. **The board's "already there" question is the job's page now**, for one file too (D4, D5): `<name> is there already. Write over it?` with RETURN / <-, instead of the note line `... RETURN replaces it, any other key cancels.`
   The pick has ended when it is asked; a "no" says `Not done. Nothing was changed.` and the person picks again. The replace question of registering a `.txp` is unchanged.
2. **Keys of the list question:** RETURN yes, `N` no, `A` all, <- or RUN/STOP stops the job.
3. **A single file or an empty folder is deleted as before** (inside the key, no progress page); a folder with content and a marked list run as a job.
4. A copy of a folder leaves out the boot menu files; a move or a delete of a folder that holds any file of the host is refused as a whole.
5. A folder deeper than 16 levels, or with a path longer than a path may be at the source or the target, is refused as a whole.
6. The row's mark column already shows `*` for a file, so a marked file reads `* * name` (D1 says `* ` before the name). For the UX review.
7. The position line reads `1-13 of 784, 3 marked` (`3 marked` when the list fits); the label is wider.
8. The page's tick boxes send `browse.mark` with the row's name; with marks the rows' own Copy, Move and Delete are replaced by one bar above the list.
9. The `DEL` question of one folder names the folder and its files; with menu entries below it says `Menu entry <name> points at one of them.`
10. With rename and new folder (T389 D9) the file footers take two lines, so `mark` is added to them without shortening another entry. A folder's foot offers copy, move and `DEL twice deletes` (no longer only an empty folder); the foot with marks leaves out rename and new folder, which act on one row.

UX review of the 0.4.1 screens (2026-12-31). Items 9 and 10 above read now: the board's question is `DEL again deletes <name> (<n> files). Other keys cancel.` (the page's "Delete ...?" keeps its words), and the footers say `DEL delete`. Decided while building, for Alex to see:

11. A name in the board's question is cut in the middle to 24 bytes, so the count stays.
12. A status line wider than the column takes two lines; the two panels end higher by their empty space meanwhile.
13. A path that does not fit keeps its last folder; in a folder pick at 480p the words `Copy to:` / `Move to:` give way too (the line under the title says it).
14. At 960 a two-line foot makes the bar 40 px under the boot menu, the editor and the File Browser; the bar lies above the pages.
15. The line under the title is `Media and files.`; the panel of a .zip without an application says `Zip archive.` (RETURN says the rest).
16. The empty page Apps says its sentence in three rows: one row holds half the width at 480p.

Known limit, present before this spec: the File Browser holds a name's first 55 characters. A longer name cannot be copied, moved, deleted or marked from the board or by a tick box; a path given to `files.*` is whole.

Review fixes (2026-12-31, decided while building, for Alex to see):

11. Hidden files (a name that starts with `.`, the hidden attribute) are copied, moved, deleted and counted with their folder; no list shows them. The walk is `hostfs_page_all` (`FileManager::walk_directory` with `all`), and
    "is the folder empty" counts them too. The hidden attribute itself is not carried by a copy.
12. The host's private files (the passwords, the TLS sessions, `flashdrive.bak`) are seen by that walk only: move and delete of the folder are refused, a copy leaves them out as before.
13. The move of the MultiCore folder takes the hidden files of the `cores` folder along (copied, read back, deleted like any file), so nothing is lost and the old place can be cleared. A `._` file is not read as a settings
    text. Private files are left where they are, as before. The settings folder `trx` is moved by its file names; other files in it stay, as before. The tidy step moves only the host's own patches, reports and updates, never hidden files.
14. A move or delete is refused while the web page uploads into the folder or the file (`An upload goes into that folder now; wait for it.`); in a list only that item is left out.
15. A row whose name is cut refuses every key that would use its name, also opening a folder and RIGHT, with `The name is longer than 55 characters.`
16. The delete question shortens the file's name (its end stays) and a menu entry's name (its first 24 characters) so that the question ends with its last words.
17. A tree is read in pages of 128 entries, and `files.delete` looks at it once before its job (a `DEL` of the board not at all: the key looked and the job looks again).

Proofs of 11 to 17: `tests/hostapp/test_hostops.cc` (`t393_review`), `test_fileops.cc` (`review_tests`, two more controls), `test_mcmove.cc` ("hidden files", one more control), `tests/netshare/test_filemanager_remote.cc` (the two walks).

The page against the real app in ue2emu (2026-12-31, decided while building, for Alex to see):

18. The tick boxes, `Mark all` and `None` name the row in the intent's `args` (the app reads `args`, not the top level).
19. While a pick for marked files runs, the page walks to the target with `browse.up` / `browse.open`; `open browse:<path>` sends the board's F3 and dropped the pick and the marks.
20. The page rebuilds its view only when the HTML differs, and its two file inputs live outside the view: before, a redraw replaced an open file input and the chosen files were lost.

## §6 Questions for Alex

**Q1 decided: 2, folders with everything in them too** (Alex, 2026-12-30: "Ja, darfst du so starten", to the five assumptions named before the night).
**Q1 What can be marked?**
1 = files, and empty folders for delete, as F3 can do today.
2 = folders with everything in them, too, for copy, move and delete (D9).
What 2 costs: the host's copy, move and delete learn to go through folders, with nine more tests (F1 to F9); without it the change is marks, list and questions only.
The core's `files.copy`, `.move` and `.delete` with a path take folders already, so with 1 the same call does less in the host than in a core.
Recommendation: 2. The comment in #555 asks for it, and host and core then do the same.
