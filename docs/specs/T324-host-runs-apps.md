# T324 — The host app runs `.u2a` applications as a core's menu does: it finds and starts them, answers their dialogs and draws their screens

**Status:** PROPOSED (2026-12-17), revised 2026-12-30. Planned for 0.4.1 (Alex, 2026-12-30), needed by the terminal on the board (T386, #358).
**Repo:** trx64-mc/sdk-foundation owns the work: the base (`coreapp/`), the host libraries (`host/app/lib/`), the SDK package and its contract (`app/sdkpkg/`). This repository takes it by sync and SDK pin; its own are the host's TOML files, the web page, `tests/hostapp` and the manual.
**Number:** T324. Issue: [#404](https://github.com/Jondalar/TRX64U-MultiCore/issues/404) (enhancement, 0.4.1).
**Origin:** Alex, 2026-12-17. He asked whether the SDK can build a sub-app, and then why the host, which has everything for applications, does not run
them. Translated: "Then a spec for that too, because I think we will take u2a apps into the host app sooner or later, and an enhancement issue
with 0.4.0 please."
**Depends on:** T389 (operations, lists, questions, one job). T239.3 (application API), T239.6 (host on SDK blocks), T383 D3 (the MultiCore folder). T386 builds on this spec; the shape of `svc` is T386 D16.
**Milestone:** M3; release 0.4.1.
**Architecture:** PASS with notes (2026-12-30, second look); the first review's 7 findings are answered in §3 (D2-D11), the notes in D2, D4, D6 and D7.

Paths are those of sdk-foundation.

---

## §1 The problem

**Who:** a person who builds a tool with the SDK (a file viewer, a disk tool, the terminal of #358) and wants it in the host menu too; and the host itself, whose only application, Unzip, is wired in by name.

**What happens today:**
- **A core's base runs applications.** `AppIndex` scans the applications folders, `AppHost` starts one by name or by file, a `[[file_action]]` adds actions to a file type, and the base draws the application's screens.
  `app.open` and the list `apps` exist there (`ops_glue.cc:26`, `svclists.cc:190`). `app.close` exists nowhere.
- **The host links the loader for three files it knows by name:** `unzip.u2a` (`host_core_flow_zip.cc`), `registry.u2a` (`regload.cc`), `netdrives.u2a` (`coreapp/src/netlib_board.cc`). The last two are parts of the host in a file, not applications a person opens. They stay as they are.
- **One loader at a time, for all tasks.** The services find "their" loader through one global, `s_ld` (`libload.cc:16`), and `LibLoader::Use` (`:192-202`) swaps it. F5 and the network drives do so on tasks of their own. An application that runs meanwhile reaches the wrong loader. A core has the same fault with a network drive.
- **The zip loader fills no service group** beyond the first ones: it never calls `add_services`. api.md 3.2.12 says such a loader refuses a file with `needs base >= 3.3`; the code does not.
- **The host draws no application screens,** and the SDK package has no example application.
- **A text screen with a cursor cell exists for linked libraries only** (`screens.cc:1816`, `!m.app_mode()`). An application's `terminal` layout (`screens.cc:1722`) is 80 columns of 8 pixels in a frame, 21 rows, without a cursor. RUN/STOP closes every application before it sees the key (`menukeytab.cc:63`). CTRL alone never arrives: nothing in the base switches it on.

**The parts (MECE):**
- **P1 Finding and starting.** By file, by a file's action, from a list, and by any client through one operation. No application is named in the host's code.
- **P2 Dialogs, jobs, closing.** The base's rules: one application at a time, an open question is answered "cancelled" on close, transient and resident (api.md 2.2.6-2.2.9).
- **P3 Screens.** Nodes, lists, tabs, settings rows, drawn in the host and driven by its keys.
- **P4 Text screen** of 80 columns with cursor cell, typed text, RUN/STOP and CTRL alone, in host and core.
- **P5 Services.** No application is started into a null pointer; loaders on several tasks do not mix.
- **P6 Memory.** Checked before loading, given back after closing.
- **P7 The group `svc`:** an application calls the board's operations and lists as a network client does.
- **P8 The SDK example.** One application that runs in a core's menu and in the host.

## §2 Scenarios — what proves it is solved

The test applications live under `tests/` and are not shipped. Pictures come from the menu simulator and from ue2emu for the UX review.

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P1 | A test application in `cores/apps` declares `[[file_action]]` for `.txt`. The File Browser shows its label on a `.txt` file and on no other. RETURN starts it with that action and that file | `tests/hostapp` unit; menusim picture | apptests |
| S2 | P1 | A `.u2a` opened in the File Browser starts. A file that is no application says "This is not an application file." | `tests/hostapp` unit | apptests |
| S3 | P1 | Unzip's three `.zip` actions come from its `app.toml`; `ZIP_APP` and `BROWSE_UNZIP` are gone. The same files are written as before, and unpacked cores are in the list at once | `tests/hostapp` unit (`test_hostzip.cc`) | apptests |
| S4 | P1 | A client calls `app.open`, reads the list `apps`, calls `app.close`: same effect as the keys, in host and core. `app.close` with nothing open says so | unit, host and core | apptests |
| S5 | P1 | F6 opens `Apps`; an application that asks to be shown is started there, one that does not ask is not in it (D15). The list has name and version. Unzip, `registry.u2a` and `netdrives.u2a` are not in it. One that cannot run here is refused with the loader's sentence | `tests/hostapp` unit; menusim picture | apptests |
| S6 | P2 | The test application asks a message, a choice, a text, a file, and shows progress. Each is answered with keys and by a client. Closing with a question open answers "cancelled" and frees the image | `tests/hostapp` unit; menusim pictures | apptests |
| S7 | P2 | A second application while one is open: "Close <name> first." An application that is open without a question or progress does not block another operation of the host | `tests/hostapp` unit | apptests |
| S8 | P2 | A core is started while an application is open and does not answer: after 4 s the core starts. While a job of the application runs, the start is refused with a sentence | `tests/hostapp` unit | apptests |
| S9 | P3 | A test application with a list, a settings row and two tabs is drawn in the host and walked with the keys. `<-` goes back, closing frees it | menusim key run; UX review with ue2emu | apptests; review |
| S10 | P4 | Text screen: type a line, move the cursor, RUN/STOP, CTRL alone and TAB arrive as keys; F10 closes. At 960, 720 and 640 pixels width, in host and core. An application of today still closes with RUN/STOP | unit; menusim pictures | apptests |
| S11 | P5 | An application of today that uses settings, ctx, overlay, wb and screen, and tests `io`, runs in the host: each call answers "not there", nothing crashes | `tests/hostapp` unit | apptests |
| S12 | P5 | Two tasks use two loaders at the same time (F5 or a network drive, and an application): each reaches its own, before, during and after; the second loader is made inside a `Use` | unit with two tasks | apptests |
| S13 | P6 | 20 times open and close: the free heap is where it was. One that does not fit is refused: "Not enough memory for <name> (needs ... KB, ... KB free)." | `tests/hostapp` unit | apptests |
| S14 | P7 | The test application gets the same answer from `svc->request` as the network gives for the same call, and sees the event of a change; host and core. In an older core the file is refused by `needs base` | unit, host and core | apptests |
| S15 | P8 | The example builds from the unpacked SDK package and runs in a core's menu (ue2emu) and in the host (menusim) | `tools/sdk_check.sh` and the two runs | sdk lane |
| S16 | P1-P4 | On the board: Unzip, the example and a text screen from the host menu, with the C64 keyboard and a USB keyboard, F5 in between | by hand | board session |
| S17 | P1 | F6 appears and goes with the file and with the stick, in the host and on the web page (D16) | `tests/hostapp` unit; emulator walk | apptests; emulator |
| S18 | P1 | `A` by key and from the web page: a new file; a newer one over an older one with the question; the old copy under another file name; each refusal of D16 | `tests/hostapp` unit | apptests |
| S19 | P1 | F6 in a core, with and without an application that asks for it | `tests/coreapp` unit; menusim picture | apptests |

## §3 Decision

- **D1 One path.** The host links the base's `AppHost` and `AppIndex` and writes no second copy. They get the host's context `hostops_ctx()` (`host/app/lib/hostops.cc`), which already holds the host's operations; the base's `ops_of` finds them there. (The second `ops_of` in `hostops.cc`, which the review found, is gone since `d6762fc9d`.)
  Host and cores read the same folder `cores/apps`.
- **D2 A loader per task (P5).** `s_ld` stays as the default: the application's loader. `Use` holds for the calling task only: a small table of task and loader beside `s_ld`; `self()` looks there first, a nested `Use` puts the former entry back. The callers of `Use` do not change.
  A loader made inside a `Use` goes into that task's entry; only the application's loader sets the default (today the constructor writes `s_ld`, and nothing would put it back).
  The table by task and the real mutexes exist in `libboard.cc` (`task_scope`, `:75-165`). That code moves to where `HostLibHost` (`hostzip_board.cc:14`) uses it too; today the host has one scope for all tasks and a mutex that waits for nothing.
- **D3 Services (P5).** The host calls `add_services()`. No group is null but `io`, exactly as in a core without `io`; api.md already tells authors to test `io`. No list of groups in the file, no new check.

  | Group | In the host |
  |---|---|
  | `sys`, `mem`, `ops`, `fs`, `dlg`, `job`, `net`, `lib`, `sync`, `board`, `svc` | works; `board` as far as the host has the part |
  | `settings`, `ctx`, `overlay`, `wb`, `screen` | there, answers "not there" (0, "", or the group's own error) |
  | `io` | null |

  What is refused stays as today: `needs base` too new, a cartridge or a program the application needs. api.md 3.2.12 (and 4.1.10.3) and the comments in `libload.h` and `host_core_flow_zip.cc` are corrected in the same commit.
- **D4 Operations (P1).** `app.open` (app, action, file), `app.close` and the list `apps`, declared once in the base, in host and core. New are `app.close` and the host's side. The File Browser, the list of question 1, the web page and the terminal call these.
  - The list `apps` marks which files ask to be shown on the page `Apps` (D15); the page shows only those with screens (`AppEntry.has_screens`) that ask for it. The file has no text about what it does, so the list shows name and version.
  - `registry.u2a` and `netdrives.u2a` lie in the applications folder too (T383), but have no screens, so they do not appear. They count toward the 8 files of `APPS_MAX`; a file too many leaves a line in the log.
  - RETURN on a file the host has an action for itself (`.cor`, `.txu`) keeps that one first.
- **D5 Open is a state, not a job (P2).** The host's loop calls `AppHost::service()` on each pass, as a core's does. An open application does not take T389's one job. Only its open question counts as T389's question (the same four kinds, answered through `AppDlg::answer`) and only its progress as T389's job.
- **D6 A core start (P2)** uses `AppHost::leave_app`: ask the application to stop, wait at most 4 s, then go on: the FPGA is loaded anew anyway. Exception: while a job of the application runs or its progress bar is open (Unzip writes in its main task, not in a job), the start is refused with a sentence, because it may be writing. `leave_app` answers both cases alike today, so the caller asks `jobs_running`.
  `app.close` also asks an application without a screen to stop and waits 4 s, else "still working"; today `close_session` says "closed" at once when there is no screen.
- **D7 Who draws (P3).** `MenuCtl` and `screens_render` of the base, on the host's LVGL screen, with an empty descriptor (no settings, tasks, media). The host's own screens stay as they are; while an application is open, its screen has the picture and the keys. To do for it:
  - `AppHost` asks `ui_available()` of `ui.cc`, which the host does not link. The host gives this and the four other small functions the drawing needs (`ui_menu_forget_rows`, `ui_live_key`, `ui_still_under`, `ui_shell_tab`) itself.
  - The empty descriptor goes into `hostops_ctx()`; `AppIndex` and `build_session` read it. The context also gets `fs` and a small `io` with the clock, which `AppHost` uses; `menu_first = true` in the descriptor keeps the group `io` null for applications (D3).
  - `core_menu_` is null in the host. `apphost.cc:376` uses it without a check; its sentence goes to the host's note line.
- **D8 Text screen for applications (P4),** in the base, so host and core get it:
  - The application hands the grid over through `lib_register`'s `export_list`, not through `APP_EXPORTS`, which packer and loader take for libraries only; api.md says so.
  1. An application hands over its `TextGrid` (`textgrid.h`) as a linked library does, in the exports of `lib_register`. The base looks at the open application first, and draws, enters and ticks the grid for it too (`screens.cc:1816`, `menuctl.cc:520`, `:3750`).
  2. The cell follows the canvas: 12 pixels wide at 960, 9 at 720, 8 at 640; always 80 columns.
  3. On such a screen RUN/STOP goes to the application. F10, Scroll Lock and Menu still close it. Everywhere else RUN/STOP closes as today.
  4. The base switches CTRL alone on (`Keyboard::set_report_ctrl`) while such a screen is open, and off when it closes.

  The present `terminal` layout of applications stays for the files that use it.
- **D9 Memory (P6)** as `AppIndex::prepare_open` does it: image plus 64 KB of work memory against the free heap, with its sentence. No reserve for F5 and network drives; they say themselves when memory is short.
- **D10 `svc` (P7)** as T386 D16 describes: `request(method, address, body)` and `event()`, at the end of `LibApi`, base 4.7, in host and core. It calls the functions the network's routes call, without network and key.
- **D11 Unzip.** Its own page with F, H and O goes. RETURN on a `.zip` shows the actions of the file, as in a core: "Unzip to folder", "Unzip here", "Extract one file". The key `Z` goes with `BROWSE_UNZIP`; RETURN does it. `host_core_flow_zip.cc` goes; what stays is telling the core list which folder was written (T319 S4).
  When no application takes the file, the File Browser says so in one general sentence that names the applications folder. It replaces "Unzip is not installed.".
- **D12 Example (P8).** `app/sdkpkg/example-app/`: one screen, one dialog, one file action, built with `mk/app.mk`.
- **D13 Old and new.** Applications of today run in the new host unchanged. A file that needs base 4.7 is refused in an older core with the loader's sentence; the rest of that core's menu is not affected.
- **D14 Size.** Not measured in the host. The objects of a core build (`menuctl`, `screens`, `contrib`, `libsvc`, `apphost`, `appdlg`) are 192 KB of code before packing, and they pull in more (file manager, settings). The host's slot has 620 KB left, packed, on the XC7A100T (T389). `screens` and `contrib` also take 114 KB of RAM. W1 links them first and writes the figures here.

- **D15 `Apps` on F6.** F6 opens a page `Apps` in the host (the name is a placeholder; F6 had no function in host or core). It lists the applications that ask for it, with name and version; RETURN starts one.
  - The application says it itself, with one entry in its `app.toml` that the packer writes into the `.u2a`. Without the entry it is not shown, so a file of today stays out until its author adds it. It still starts from the File Browser. A loader that does not know the entry must still load the file.
  - The page is one piece of the base that takes the list `apps`, with nothing of the host in it, so a core can show the same page on its F6 later. What a core shows today stays as it is until Alex decides that.
  - Nothing about it is in F8. The web page and the terminal get the same list and the same mark through `apps`.

- **D16 F6 is there only when there is an application for it, and `A` in F3 adds one** (Alex, 2027-01-01, translated: "I want it to show up only when an app is installed or running. It must also work in the F3 browser to add an app with "A" to
  the apps (and so to copy it into the apps folder)."). Architect: PASS with notes (2027-01-01), the notes are in the text.
  - **Shown:** the row `F6 Apps` in the rail, the key and the page are there while at least one file of the apps folders asks for the page (D15), has screens and can run here, or while an application with screens is open. Otherwise there is no row and F6 does
    nothing; the empty page ("No application asks to be shown here.") goes. The rail follows a change of the folder without a restart. The web page follows the same value.
    One rule for all: `AppIndex::on_page(entry)` = offered, available, has screens, asks for the page, and the base is new enough (the index keeps the file's need of the base for this). Page, rail, key, the snapshot's `areas` and the list `apps` use it. The
    host looks at the folders every 3 s as today; while an application is open it does not. Nothing is redrawn during a job, a text field or a question. If the last application goes while the page is up, the page closes. The web page has no such page
    today: it gets the tab from `areas`, with open and close, and "Add to apps" on a `.u2a` in Files.
  - **`A` on a `.u2a` in F3** copies it into `cores/apps` of the MultiCore folder, as one operation that every client can call. The file gets the name of the application in its header plus `.u2a`, never the name it happens to have. So a newer file of the
    same application replaces the older one, after a question that names both versions, and applications with different names never overwrite each other. If the folder already has that application under another file name, that file is the one replaced; if
    an earlier folder holds it, the closing note says which file is used. Refused with one sentence: a library, an invalid header or menu record, a name that is not `[a-z0-9_]` with 1 to 15 characters, `registry` and `netdrives` (the host's own), a newer base, 8 applications already (a
    replacement is always allowed), no MultiCore folder. An application that runs only in cores is copied, and the note says so.
    An application that does not ask for the page is copied too; the note says that it starts with its files and not from F6. The copy is written under a temporary name until it is complete.
    It is an operation of its own, `app.add(path)`, a job with the copy code of the File Browser (temporary name, room, read back with SHA-256); the key picks it by the file type, as `P` does for patches. It forces a new scan, because a
    replaced file of the same size is not noticed otherwise.
  - **In a core** F6 is one more area with one tab, rows by the same rule; an area without rows does not appear, so nothing else is needed. A core reads the folder when its menu opens. Cores get it with their next build. No released core uses F6. Its name there is Alex's (question below).

**Order.** One after the other; the release has all of them (no part moves without Alex's decision).

| # | Work | Scenarios |
|---|---|---|
| W1 | D2, D3, link and size (D14) | S11, S12 |
| W2 | D1, D4, D5, D6, D9, D11 | S1-S8, S13 |
| W3 | D7, the page of D15 (the entry in the `.u2a` and the mark in the list are W2) | S5, S9 |
| W4 | D8, D10 | S10, S14 |
| W5 | D12, api.md, manual, UX review, board | S15, S16 |
| W6 | D16 in host, web page and core | S17-S19 |
- **D16.1 Names in the cores: F6 `Apps`, F7 `Menu`** (Alex, 2027-01-01, translated: "Then F7 = Menu is ok for me"). F7 was called `App` and holds the settings of the core's menu (storage, menu, hotkeys), no applications; right below `Apps` the two were mistaken for one another.
  F8 `System` stays (actions and state of the board), and so do the host's names.

## §4 Out

Nothing. Anything not built is decided with Alex before the work and written here.

## §5 Decisions taken while building

**D14 size, measured (2026-12-30, pipeline image, `tools/dev.sh riscv`).** Before (branch point) → with W1/W2: `hostapp.app` 1,294,820 → 1,367,736 bytes (+72,916);
`.text` 1,511,388 → 1,624,792, `.data` 620,696 → 635,132, `.bss` 1,665,572 → 1,700,388. The slot holds 1,834,996 bytes: 467,260 are left for the host, W3 included.
With W3 and D8 (2026-12-31): `hostapp.app` 1,475,160 bytes (+107,424 over W1/W2), 359,836 left.
With D10 (2026-12-31): `hostapp.app` 1,479,704 bytes (+4,544), 355,292 left.

Decided while building, for Alex to see:

1. **An application with screens of its own was refused in the host** until W3 drew them (below).
2. **The operation `files.unzip` is gone** with the built-in flow (D11); a client calls `app.open` with `app = "unzip"`, an `action` of its `app.toml` and the file.
3. **RETURN on a `.cor`, `.cfw`, `.ue2` or `.txu`** that no application takes does what it did. When one does, a page asks which action, with the host's own first (`Start` or `Install`).
4. **`app.close` answers at once** (`Closing <name> ...`), as `app.open` does; the next pass of the menu loop closes, waits up to 4 s for the application and says how it went on the status line. A core runs every operation on the executor, a network client's too, and the menu waits for the executor: a caller that waited could have the menu it runs in deleted under it.
5. **Page words**: a question's page has the application's name as its title; the progress page says "working    no key stops it".
6. **`api->ctx->target_path` answers a path on the first medium**, as a core does with no folder open. `core_folder` and `media_source` answer false.
7. **No File Browser row for a zip without an application**: RETURN says "No application in the folder cores/apps opens this file."
8. **Built here although step 7 of the hand-over:** RETURN on a file, the choice of actions, the removal of the Unzip flow and of the key `Z`, and the labels in footer and panel.
   Still open there: the manual and the texts.

Not proven by a unit: T319 S4 (the folder an application wrote leaves the core table) - `hostui.cc` does it when the application ends; no bench of the host's screens runs an application.
S12's board half (`librtos.h`) is compiled for RISC-V and runs on the board only.

- **The entry of D15 (decided while building, for Alex to see).** `apps_page = true`, a top-level key of `app.toml`. `u2a_pack.py` takes it out of the menu record and writes `{"apps_page":true}` into the manifest of the `.u2a`, the one part of the file a base of 0.4.0 does not look into; a new header flag or record key would make it refuse the file. The list `apps` has `apps_page` (true or false) in every item, `AppEntry.apps_page` holds it. The packer refuses the key in a library and beside `--manifest`.
  Checked: files with and without the entry load with the loader and the index of tag `v0.4.0` and of this change (scratch harness, not committed).

**W3 and D8, built (2026-12-31).** Decided while building, for Alex to see:

1. **The base's renderer is a block of its own** (`view`, `ui.cc`) that the host links, instead of five functions the host would answer itself (D7): the lists and prompts of an application are drawn only by `ui.cc`.
2. **The page Apps and an application's screens are a full screen of the base**: the host's rail is not on them. A function key on the page leaves it for that view; F6 again leaves it.
3. **The page reads the `AppIndex`**, not the JSON of the list `apps`, which has no `has_screens`.
4. **The empty page** says "No application asks to be shown here."
5. **No state chip in the host**: the word a core shows at the top right (RUNNING) is left out, the host has no machine.
6. **A `[[setting]]` of an application's record makes no row on its own screens**, in the host as in a core: the record's settings go to the menu around the application, and the host has none. S9's "settings row" is a state row with an operation in the test application. Unchanged behaviour of the base.
7. **S9 and S10 in the simulator**: `MENUSIM_APPS=<folder of tools/menusim/mk_apps.py's files> tools/menusim/run.sh --host --keys F6,...` runs two test applications with the real loader, index, application host and renderer; their code is native (`hostsim.cc`).

S10's width of 640 pixels has no picture (the simulator's screen offers no mode of that width); 960 and 720 have. The UX review (S9) and the board are open.

**D10, the group `svc`, built (2026-12-31).** `api->svc` is `request(method, address, body, out, cap, &status)` and `event(out, cap)` (`coreapp/src/svc_local.h`, api.md 4.20), base 4.7. It builds the request as the network's reader does and hands it to `rest_serve` in a core and `webnet_serve` in the host.

Decided while building, for Alex to see:

1. **A `yes` sent along does not count** through `svc`, for any operation: the question opens and the person at the board answers it. Over the network it still counts, except for firmware, flash, format and `/Flash`.
2. **`svc` presses no key and answers no question, open or not** (a question can open between the look and the call). `POST`/`PUT` to `/v1/answer` and `/v1/machine:input` and every `/v1/ui/intent` but `op` get 403; `cancel` is left while no question is open. So `select`, `activate`, `set`, `key`, `history`, `back`, `open`, `answer` and `text` are refused; what they change is reached by operations. The base's popup is over the application's screen and takes the keys (core: unchanged behaviour). T386 3.6 has the terminal show the answers `[y] [n]` as its own text and pass on arrow keys and RETURN; as built, the person answers in the base's popup. If the terminal is to pass them on, this rule has to be opened for it.
3. **The host's screen comes up over an application's screens while something on it waits for a person** (a question, a text field, a list, a page without a bar), and goes when it is answered. Before this, a question from the network was asked on a hidden screen.
4. **`event()` is the UI socket with `push` `note`**: events and a note on a change; the snapshot is read with `request("GET", "/v1/ui/state")`.
5. **Not part of `svc`:** files up and down, uploads, WebSockets; a body is at most 1024 bytes (the network's inline body).
6. **On the menu's task the call is refused** (`SVCL_E_TASK`): an intent waits for that task. `app.close` of the application itself answers at once (item 4 above).
7. **The host's requests take turns** (one lock over `webnet_serve`), and the files of a request are set up at the start, with or without a network.

**W5 without the board and the UX review: the sample application (2026-12-31).** Decided while building, for Alex to see:

1. **The folder is `app/sdkpkg/example-app/` and the application is `sample`**, not `example`: the example core's library has that name, and the loader refuses a second image of one name.
2. **The setting is a state line with a button** ("Order" turns the list around), kept only while the application is open: a `[[setting]]` of an application's record makes no row on its screens (point 6 above), and a place to store it that exists in the host and in a core was not invented for a sample.
3. **`svc` is called from a job**, on `GET /v1/info` (the version); from an operation the call would wait for itself.
4. **The key codes of a text screen are written into api.md (9.6.8)**: the package ships no `keyboard.h`.
5. `tools/sdk_check.sh` leaves `sample.u2a` beside the package, and `tools/dev.sh riscv` brings it home.
6. **The host reads the board's menu button while an application is open** (`hostapps.cc`, as `KEY_MENU`), which D8 3 asks for and the host did not do: with the C64 keyboard alone a text screen could not be left there at all. A core did it already.

Walked on the real images with `tests/hostapp/emu_t324.py` (ue2emu, 1080p60 and 480p60): 52 PASS, 0 FAIL, host and a core built from the SDK package by `tests/sdk_minimal/run.sh`. The sample's way into a core is its file action on a `.txt` file (and `app.open`); it adds no menu row. In a core booted without the host the sample's "Board version" row is empty: the answer's `version` is the core's version, which comes with the host's handover. `hostapp.app`: 1,493,056 bytes.

The message "lib_register failed (1)" of the UX review was no fault of the host: `tools/menusim/mk_apps.py` packs the loader's fixture `testlib.at0.elf`, which is compiled for API major 3 (its first instructions compare `abi_major` with 3); the simulator never runs that code. Those two files stay for the simulator.

**Review findings of 2026-12-31, fixed.**

- The board's keys reach the application's own question, list and choice of an action (they are host pages, so the host took them for a question of its own). The question about the picture goes before them, is visible and is answered over an application's screens.
- A job of the host's started while an application's screens or the page Apps are up: they step aside, the job draws and reads the keys, the application comes back after it.
- After the host's screen is built again, the open config list and the question about the picture are drawn again.
- An application's `svc` events end when it ends, also when its image stays loaded.
- api.md 9.6.7: a text screen on a board with only the C64 keyboard needs an exit of its own.
- Checked by `tests/hostapp/test_hostops.cc` (the loop's own order, keys through `menu_getch`), `test_hostapps.cc`, `test_webnet.cc`, `tests/coreapp/test_svc324.cc`.

7. **C= and left arrow closes an application, the board's menu button does not** (2026-12-31; Alex after the board test, translated: "Menu Button Closes -> that is bad ... then rather C= + left arrow, what counts as ESC in the text editor").
   This replaces point 6. It holds for a text screen and for a normal screen, in the host and in a core; F10 and Scroll Lock close too, on a USB keyboard it is Windows or Command with the key left of 1. While a question of the
   application is open the menu button puts the question away and leaves the application open. A client on the network sends the key name `close`. Proof: `tests/coreapp/test_apptext.cc`; open: the board.

**D16 as built (2027-01-01).** The rule is `AppIndex::on_page` (`coreapp/src/appindex.h`); the page, the rail, key F6, the snapshot's `areas` and the list `apps` use it. `app.add(path)` is an operation and a job of the File Browser's kind.
Decided while building:

1. A `<name>.u2a` in the apps folder that holds something else is not overwritten: `Not added: <name>.u2a in the apps folder is another file.`
2. An application whose `abi` range does not hold this base's major is refused like a newer base: `Not added: <name> was built for another base.`
3. The row F6 changes only on a view as it stands (no job, question, page over it, wizard, or the WiFi and Ethernet pages); it changes when that view is back.
4. The web page keeps its tab F6 on itself: the board has no screen for it. While the board shows its page Apps, the web page does too.
5. A resident application that is loaded keeps running its old image after its file is replaced, until the next start of the host.
6. Proof: S17 and S18 `tests/hostapp/test_hostops.cc` (`apps_d16`), S19 `tests/coreapp/test_appsf6.cc`. Open: the emulator walk of S17, the menusim picture of S19, the web page in a browser, the board.

**Review of D16, repaired (2027-01-01).** The page Apps is rebuilt after any scan of the folders (a counter in the index), also one made by `app.open`, `app.add` or RETURN on a file, and the cursor stays on its
application. A core with a route of its own (`[[area]]`) gets the default area F6 when an application asks for the page. The rail waits while the picture question, the find overlay or a page is up. The snapshot's
area `apps` carries `rev`; the web page reads the list again when it changes and after a job.

Known limit: a power cut between the removal of the old file and the rename of the new one in `app.add` leaves `<name>.u2a.part` in the apps folder.
7. Walk with the terminal (`tests/hostapp/emu_t386.py`, ue2emu, 1080p60 and 480p60, second pass; verdicts read from the pictures and the file lists): no F6 without an application; `A` in F3 copies and F6 appears; the terminal from F6 with `!ls`, `/help`, a setting read and written, `!copy`, `!delete` with its question (yes and no), a wrong command, a masked password, history, RUN/STOP; `/exit`, C= `<-`, F10 and `<-` close it; in the SDK example core F6, `!copy`, `!delete` and `/exit`. **Not walked:** the application's file deleted in F3 (F6 goes) and one application going while the page is open: the script did not leave the folder (`<-` for LEFT), corrected afterwards and not run. S17 stays on its unit proof. Seen and open: `A` refuses with "there is no MultiCore folder" on an installation without a pointer, although `cores/apps` on the medium is read for F6.

## §6 Question for Alex

**Decided (Alex, 2026-12-30, translated): "No, the application should not be startable from F8. I want you to build it so that we have Apps under F6. Whatever we call it. The placeholder can be Apps for now. And then we have to look again. Later it should be able to
work in the core just the same. And the U2A application should say itself whether it wants to show up there or not."** This replaces the assumption of the same evening (a page in F8). See D15.

1. **Where does a person start an application that needs no file (the terminal)?** 1 = a page `Applications` in F8, tab System; 2 = only from the File Browser (RETURN on the `.u2a`) and from the terminal. Suggested: 1, because T386 starts the terminal from a list. No new F key in either case.

**Board test, 2026-12-31** (Alex, host d430bafc4, the sample application and `unzip`): PASS. One change wanted (translated): "Menu button closes: that is bad. Rather C= + left arrow, what counts as ESC in the text editor." So C= and the left arrow
key together close a text screen of an application, and the board's Menu button does not close an application any more. Built after PR #574, together with T403.

**Board test, 2026-12-31** (Alex, host 3a095712, cores with SDK 0.11.0, XC7A50T, the sample application): C= + left arrow closes it. Alex (translated): "C= + <- closes it, but not quickly (!) and it feels odd. It is okay like this for now." The menu button closes nothing.

**Open: what the page is called in the cores** (Alex, 2027-01-01: the name for the cores is still to be decided). `Apps` is the placeholder in the host.

## §7 The questions asked about the same idea at GideonZ/1541ultimate#1320, answered for us (2027-01-01)

Chris Gleissner reviewed Alex's application loader for the stock firmware. Read from our code (SDK `2e6996e6b`), not tried:

| Question there | Here |
|---|---|
| A new major version of the tables stops every older application | The same rule here (`abi_major`, `needs base >= 4.x`). New groups are added at the end, so the minor number grows and old files run on. A new major needs Alex's decision |
| A fixed address is part of every file | Not here: the image is placed on the heap and relocated (`libload.cc:1432`) |
| An application that hangs blocks the menu | C= and left arrow, F10 and Scroll Lock close one. An application whose own code never returns is **not** ended: the menu asks it to stop, waits 4 s and says that it cannot stop yet; then only the power switch helps. Known limit: killing a task would leave locks, files and memory broken. To be said in api.md |
| No checksum: a changed byte is not noticed | The same here (confirmed by the architect): sizes, offsets and entries are checked, there is no checksum. Known limit, no change of the format |
| An application from any drive has full access | The same here, there is no memory protection. Through `svc` a `yes` does not count (D10) |
| Two applications with one file name overwrite each other | D16: the file is named after the application |
| What an application changed is not always undone at its end | Jobs, blocks, events and registrations are given back at release; hardware an application changed itself is not covered by that |
| The list of applications has no lock | None needed as built: only the menu's task, or an operation it waits for, touches `AppIndex`; a network read opens the files itself. This stays the rule |

**UX round and emulator walk (2027-01-01, SDK `a746e6009`, 1080p and 480p).** The walk of D16 passes in host and core: no F6 without an application, `A` copies and F6 appears, the page follows a deleted file (also while it is open), closing by `/exit`, left arrow,
C= and left arrow and F10, `A` without a named MultiCore folder, the replace question. It was not one clean run: the host part was repeated after a repair of the script, and two faults seen in the pictures were repaired and looked at once more (1080p only).

Changed by it, decided while building:

- A question takes RETURN (and `A` = yes to all) only after its first second, so that typed-ahead keys confirm nothing. An answer from the web page is not delayed.
- A file job started by an application keeps the application's screen in host and core (before, the progress page replaced it). RUN/STOP cancels it there as ESC did.
- After closing, the page Apps is shown again with `<name> closed.`

Open: the board; the browser page's close button; the reply `the board cannot ask now` to an operation over HTTP although the question is on screen (seen in step 6, cause not looked for).

**D17 (Alex, 2027-01-01, asked with both pictures whether the host's page Apps gets the rail):** "Ja klar. Die Navigation bleibt immer gleich. Nur Apps können den Screen komplett anders darstellen." Rule for host and cores: every page of the menu has the same navigation
(the rail at the left, top bar, foot). Only an application that is running may use the whole screen. The host's page Apps is changed to it before the board test.

Built 2027-01-01 (foundation f23dc95b). It brought a tenth screen area while the table of their names had nine places: the tenth name was written over the first row of the boot menu, and the host halted or ran with damaged memory. Found in the
emulator before any release (0.4.0 has eight and eight), shown with gdb and with AddressSanitizer, repaired in 2e1a5e36: the names are constants now and a missing one stops the build. Three of three starts pass since. The walk `tests/hostapp/emu_t386.py` passes at 1080p and 480p (58 rows, f9150f682; rail, top bar and foot as on the other pages). Open: the board.

**Board test, 2027-01-01 (Alex, host c50c1185, XC7A50T): PASS.** `terminal.u2a` added with `A` in F3, F6 Apps appears with it, and the navigation stays the same on every page.
