# T360 — The host has a web UI of its own, in the design of trx64.org

**Status:** IN PROGRESS (2026-12-30): released with host 0.4.0, board PASS; open: the finding of 2026-12-30 (F5 of the page and an older host). State in §5.2.
**Repo:** TRX64U-MultiCore: the design and prototype in `docs/host-web-ui/` (part A), the page's files and the host's routes in `host/` (part B).
**Number:** T360 (registry: `TODO.md`).
**Origin:** Alex, 2026-12-25 (translated): "Host web UI (not such a copy of Gideon's)", and: "Codex made the design of the website, so let it do the
base design of the UI too." Ticket #507.
**Depends on:** T192 (the UI service: state, intents, token), T200 P1 and P2 (host routes and the first token). Release 0.4.0.
**Milestone:** M3.

List design selected (Alex). Part A reference available. Part B in work (§5.2).

---

## §1 The problem

- **Who:** a person with a phone, tablet or PC in the same network as the board.
- **What they want:** start a core, sort the boot menu, bring files onto the board, change settings, install cores and updates, and see why
  something does not work, without a keyboard at the board and without an FTP program.
- **What happens today:** `http://<board>/` shows one plain page made in C (`host/app/lib/webui.cc`, T106): the boot menu with Start and Remove, the
  picture mode, a link to the JSON. No files, no settings, no download, no design. Some of its routes change the board without a token (T200 F1).
- **Why it matters:** it is the first thing many people see of MultiCore, and it is the only way in when the screen stays black.

Parts:
- **P1 Look and structure:** what the pages are, how they look and behave on a phone and on a PC.
- **P2 Data and actions:** where the page reads its state and how it starts an action.
- **P3 Delivery:** where the files lie on the board, and how they get there and are updated.
- **P4 Access:** who may do what.

## §2 Scenarios

| # | Part | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | The boot menu on a phone of 390 px width: the cores with their icon and state, one tap starts a core, no sideways scrolling. | prototype pictures at 390, 820, 1440 px; later the emulator |
| S2 | P2 | A core is started from the page. The page shows the progress and says that the board is now in the core; when the host is back, the page is back by itself. | emulator, board |
| S3 | P2 | The board asks a question (for example before an update). It shows on the page and on the screen; an answer at one place closes it at the other. | emulator |
| S4 | P2 | A key at the board moves something: the page follows without a reload. | emulator |
| S5 | P1, P2 | Files: browse SD, USB, flash and network drives; upload by dropping a file with progress; download, rename, copy, move, delete with a question. | emulator, board |
| S6 | P2 | Install, update and remove a core as on F5. | emulator |
| S7 | P1 | The host is not reachable, the token is missing, the list is empty, a medium was pulled out: each has a state of its own that says what to do. | prototype pictures |
| S8 | P3 | The page works without internet: no file comes from another server. | browser log of the prototype and the board |
| S9 | P4 | Without the access key nothing changes on the board; the key is made at the board, F8, tab Network (D17). | T200 S1, S2 |
| S10 | P1 | Keyboard only, and a screen reader: every action can be reached and has a name; contrast at least 4.5:1. | check of the prototype |

## §3 Decision

- **D1 (Alex, 2026-12-25):** a design of its own, not in the manner of the Ultimate firmware's page. Codex makes the base design, as it made trx64.org.
- **D2:** two parts. **A** is a design and a clickable prototype with made-up data, in the browser of a PC. **B** is the wiring, the
  delivery and the access on the board. Alex selected direction 01, List. Keep the table and selection inspector. On narrow screens the inspector expands above the rows.
- **D13 (Alex, 2026-12-25, after the first board test): board and page are one operation with two displays** (translated): "When I do something in the browser it has to
  happen on the screen too; now it is something like multitasking, and that makes no sense on the C64U board and for its purpose. The displays must be in sync." Asked
  whether a change of the tab or the selection in the browser moves the board too, and the other way round: "Yes, it jumps along just like that for all I care - or it
  works so that 2 people can do the same thing, which makes no sense." So the page shows the board's own state (tab, selection, folder, dialogs, questions, running jobs:
  T192's state) and sends what a person does as the board's own actions (T192's intents). The first build had operations of its own beside the board's screen
  (`web.*`); that was the coordinating session's decision, not Alex's, and it is replaced.
- **D14 (Alex, 2026-12-25)** (translated): "The layovers / canvas submenus too, please." Every overlay and submenu of the board (search, WiFi, Ethernet, Cores and ROMs, Setup,
  picture, network drives, configs, questions) is in the page and in sync; nothing says "Open on the board".
- **D15 (Alex, 2026-12-25)** (translated): "Take the token per core out! With the next host and the SDK changes, please. It is annoying to death." One access for the whole board: a
  browser or a script that was let in once is let in by the host and by every core. The cores take the host's token (settings block, `API_TOKEN`), no core makes one of its own, and the
  old `ui.token` files in the core folders are not read any more. In force for a core once it is built with the SDK that has it. Replaces "one token per app" of T192 (D4).
- **D16 (Alex, 2026-12-25)** (translated): "Always only 1 web UI connection, please." (A terminal may be connected beside the page: Alex, 2026-12-30, T386 §6.) One page is connected at a time. How (coordinator): the newest takes over, so a forgotten tab locks nobody
  out; the page before says "open on another device" and offers "Use it here". The connection limits of the board stay.
- **D17 (Alex, 2026-12-28)** (translated): "We rebuild that with the token, as in every other application. I issue a PAT, which I have generated by an algorithm for such a PAT, under F8 Network. And that is then shown on the
  screen and put into an FTP file somewhere. And that is what everybody uses. And if I do not change that by hand, then it stays valid." Reason: a script asked for access while a game ran, and the question opened the menu
  and held the Amiga; the old `ui.token` in a core folder was refused. Replaces the question at the board "Allow web access?" (host and cores).
  How (coordinator, not decided by Alex): F8, tab Network, a row `Access key` that shows the key, and an action that makes a new one (asks first; the old key ends at once and open pages are let go). The key is the
  `API_TOKEN` of the settings block (`ui.token` beside the other settings, flash or card), so FTP reads it and D15 holds: host and all cores take the same one. It changes only by that action. The page asks for the key
  once and the browser keeps it. A board without a key says on the page where to make one. The key never goes into a log or a bug report.
- **D18 (Alex, 2026-12-28)** (translated): "Can you not please generate a perfectly ordinary PAT? As every other CLI/API tool does?" The key has the usual form: `trx_` and 36 random letters and digits (A-Z, a-z, 0-9), shown in one piece
  as it stands in the file. It replaces the 32 characters of `2345679acdef` in groups of four. The key of 32 hex digits a board already has stays valid until a new one is made (coordinator). Cores built with SDK 0.9.0 or older
  do not know the new form: their web page takes the key after they are rebuilt.
- **D3 (proposed):** the page is a client of the UI service that the host already has (T192). It holds no logic of its own about what is
  allowed: it shows the items and offers the actions that the state names. So a new row in the host shows on the page without a change there.

### 3.1 The brief for part A (Codex)

[Design handoff](../host-web-ui/README.md) · [Layout](../host-web-ui/prototype/index.html) · [CSS](../host-web-ui/prototype/style.css) · [Interactions](../host-web-ui/prototype/app.js)

**D4 (Alex, as Codex recorded it).** F1 runs machines. F7 edits the menu and configs. Keep the selection across both screens.
Use the same entry identity for keyboard, pointer and touch. Search filters the list without changing its order.
A launch with a one-time config, including explicit No config, must leave the saved auto config unchanged.

**D5 (Alex, as Codex recorded it).** Reorder in F7 by dragging a handle or using Up and Down. Show the insertion edge locally.
On drop send one move relative to an entry, with the observed list revision. The host checks both entries
and the revision before saving. A stale list requires a refresh. Cancel, Escape and a drop outside the list
leave the menu unchanged. The default and configs follow the entry. This operation is a part B requirement.
The existing host actions move one row at a time.

**D6 (Alex, as Codex recorded it).** F7 edits core settings and named configs. Offer create, rename, delete, set or clear auto
and Save/Cancel. Respect chapter 4.11 limits and chapter 11.1.13 media semantics. Preserve mounts, unknown
fields and hidden settings when saving. Respect descriptor types, choices, reset timing and runtime conditions.
If a value depends on a running core, explain why editing is unavailable. The host validates every change.

**D7 (Alex, as Codex recorded it).** F1 details and F5 inspection show registry, maintainer, registry version, state, package size
and ROM requirements. Keep installed version and source separate from catalogue matches. Never infer ownership
from the repository path. Show the actual directory, alternative names and sizes, optional ROMs, sets and parts.
Only mark a file present or missing after checking the medium. Distinguish an unknown requirement from none.

**The screens**

| Screen | What it does | The host's page |
|---|---|---|
| Start | the boot menu: cores with icon, version, state, configs; start with Auto or a one-time config, read-only details | F1 |
| Files | all media in one place, two folders side by side on a wide screen, upload and download | F3 |
| Download | the registry: installed, update there, new; filter and search; install, update, remove | F5 |
| Edit | reorder, rename, remove, default, core settings, configs and auto config | F7 |
| System | picture, network, flash, registries, network drives, update of the host, bug report, power | F8 |
| Always there | which board and version, connection, a running job with progress, a question of the board | top bar |
| In a core | the host does not run while a core runs: the page says so and links to the core's own page | none |

**The look**
- One family with [trx64.org](https://trx64.org) and [trx64.org/mc](https://trx64.org/mc): near black ground, cyan and violet as accents, amber and coral only for state,
  the pixel font only for the name. A tool, not a landing page: dense, calm, quick; no hero, no marketing text.
- It should feel related to the menu on the screen (`docs/lvgl_ui_project/`), but use what a browser does better: hover, drag, drop, several columns, search.
- The core icons are the ones of the boot menu. No logo or artwork of others.
- Words as in the host (`docs/manual/`, glossary): one name for one thing. English.

**Not wanted:** the look or the page structure of the Ultimate firmware's web page; the C64 screen as a gimmick; animated backgrounds;
a hint like "press S": the page is for a finger and a mouse. Keyboard shortcuts are a plus and never the only way.

### 3.2 What the board can do (limits for the design)

- The web server is a small task on a RISC-V processor. Files go over the wire with about 1 MB/s; a few connections at a time.
- **Budget:** all files of the page together at most 150 KB packed (gzip), the first view at most 60 KB. No framework that breaks this; plain
  JavaScript is fine. At most one font file, as a subset; its licence has to allow it.
- **Plain HTTP in the local network.** So the browser gives no service worker, no `crypto.subtle` and no `navigator.clipboard`.
- No file from another server (fonts, scripts, icons, statistics). It has to work with no internet at all.
- Current Safari, Chrome and Firefox, phone and PC.
- The list can hold 256 cores and a folder some thousand files: lists have to stay quick.

### 3.3 The interface the page uses

- `GET /v1/ui/hello`, `GET /v1/ui/state`, `POST /v1/ui/intent`, WebSocket `/v1/ui/ws` with events (`note`, `resync`). The contract is
  `uicore/uic.h` (version `UIC_CONTRACT`), what the host offers is `host/app/lib/hostdecl.cc`, the background is
  `docs/specs/done/T192.1-ui-core-framework.md` and `T192.2-host-app-on-core.md`.
- Intents: `select`, `activate`, `set`, `key`, `back`, `open`, `answer`, `cancel`, `op`, `text`.
- Part A does not talk to a board. Where the state lacks something the design needs (sizes, icons, upload, download of a file, search), Codex lists it in the README as
  "needed from the host", one line each with the reason. That list is the input of part B.

### 3.4 Part B (ours, after the choice)

1. T200 P1 and P2 first: no change without a token, the first token only with a yes at the board.
2. **(Coordinating session, 2026-12-25, D8; not Alex)** The page's files are linked into the host application as read-only data (packed with gzip), built by a script from the page's sources
   (`host/web/`). They are at most 32 KB gzip together (fixtures, the font's licence text and pictures are not part of it; the licence text goes into the repository's notices and
   one line on the page's about place; core icons come from the `.cor` files at run time). So the page always fits the host's version and F5, `.txu` and installer bring it with
   nothing new. If the whole feature would leave less than 25 KB in the application slot of the XC7A100T (`tools/check_app_size.py`), build stops and the numbers go to Alex; the
   host application's size is reported after each step. Served gzip, versioned names, `Cache-Control: immutable`.
3. What the design needs from the host, from the list of part A.
4. The page of T106 goes (D8): one page. A browser without JavaScript gets a plain text answer (what the board is, where the token comes from).

**Who decided what.** Alex decided D1 (a design of its own, Codex makes it), the selection of the List design and D4 to D7 as Codex recorded them. The coordinating session
decided, and Alex has not yet confirmed, D8 (the page linked into the application), **D9** (a second surface `/v1/web/*` beside the T192 state, section 5.1 point 1), **D10** (the grant:
a four digit code on the board, answered within 60 s, the token delivered once) and **D11** (the token also for `GET /v1/report`, which carries the log).

### 3.5 Remaining decisions

- **Q1 resolved.** List (01). No launcher switch.
- **Q2** Does the first version hold all screens, or first Start, Files and System?
- **Q3** Shall the page also show the board's picture, live or as a snapshot? It is not in the brief.
- **Q4** Should the SDK provide the same shell to running cores? See the [Amiga 1200 design study](../host-web-ui/README.md#running-core--amiga-1200-design-study). This example does not change the host implementation scope.

## §4 Out

- The web pages of the cores (Q4), and TLS in the local network (T200 §4).
- Access from the internet.

## §5 Build notes

The prototype is a local simulation. Its JSON fixtures are view models, not the wire format. See the [handoff](../host-web-ui/README.md) for missing capabilities and checks. No change to firmware or the public site.

**D17 (2026-12-26, proposed, not Alex).** The limit of the page is 60 KB packed, no longer 32 KB. The 32 KB of D8 were a number of ours from the time the host's slot had about 85 KB left; the page is read-only data
of the application and goes out through the web server's one output buffer (`webui.cc` `out_max`), which the bug report makes larger than 60 KB with its headers (`HOST_REPORT_OUT_MAX`, 110 KB with 256 menu entries). Since T355 the application is packed in its slot and hundreds of KB are free for it (section 5 there), and the budget of this spec names 60 KB for the first view, which the
one document is. `host/web/build.py` holds the number.

### 5.1 Plan of part B (2026-12-25, written from the code, not from comments)

**What the code says (the points that shape the build)**

1. **The T192 state is a mirror of the board's one screen, not a data API.** `HostDomain::snapshot` (`hostdomain.cc`) renders the page the board shows now; `select`, `activate`,
   `op` and `key` are refused with `blocked` unless `keys_owner()` is `menu` (`uic_svc.cc` `apply_inner`, `hostdomain.cc` `do_op`), and every row action works on the screen's cursor
   or on a row of the current page's list. The design shows F1, F3, F5, F7, F8 and a config editor, each with its own selection, and the board's screen may be on any of them or on a
   dialog. D3 ("the page holds no logic, a new row shows without a change") holds for the screen mirror, and it stays as the way for flows and questions. It cannot carry lists
   (a folder of thousands, 256 entries with revision, the registry with ROM needs, a core's descriptor). **Decision (coordinating session, D9):** part B adds a second, screen-independent surface
   `/v1/web/...` (JSON, token) beside T192, served by the host's network tasks for reads of the media and by the UI task (one writer, T106 D2) for everything that changes the menu or
   the settings. Jobs, questions and events stay T192 (`/v1/ui/ws`). The page uses both.
2. **Writes of the menu are on the UI task.** `boot.cfg` and the settings have one writer, the UI task (`webui.h` T106 D2; its comment that nothing changes the menu is wrong since
   T192 and is corrected in this build). New ops are intents of the service (`op`, name, JSON `args`) with no screen dependency, applied by the model: `menu.move`
   (entry, relative to entry, revision), `menu.rename`, `menu.remove`, `menu.default`, `menu.add`, `menu.start` (with `config`, or `none`, or the auto config; never writes the
   auto config), `cfg.save`, `cfg.delete`, `cfg.auto`. The model already has the single-row steps; a move relative to an entry is new (`boot.cfg` write once).
3. **Files are served by the network task, on its own file handles** (as FTP does): `hostfs_list_n` copies at most `max` entries of 56-character names into the caller's array;
   a folder of thousands needs a skip/limit walk and long names, so `hostfs_page` is new (`FileManager::get_directory` builds the whole `IndexedList` of the folder: a folder of 5000
   files costs about 5000 `FileInfo` objects once, then pages are cut from it; a cache of one folder per client, dropped after 30 s, is the price: stated below).
4. **Uploads need the body plan.** `HostNet` has no `body_plan` (`webui.cc`), so a body over `HTTP_BODY_MAX` (1024) is 413 and chunked is 501. The core application has the machinery
   (`HttpSink`, `restx.cc` `RestFileSink`, 4 KB buffer); the host gets a sink of its own that writes `<name>.trxup` (5.5; it was `.part`) beside the target and renames when complete (no half file under
   the real name; a cut connection runs `abort()` and the part is removed). Download needs a streamed response: `NetApp::serve` returns one buffer (`out_max`, about 33 KB),
   so a 3-4 MB `.cor` or a disk image needs a second answer type (a file the transport streams). `nettransport.cc` is shared with the core app; the addition is a new virtual
   with a default, as `body_plan` was.
5. **Origin and Host are not read by the HTTP parser** (`HttpReq` has no field for them). Added (`httpreq.cc`, shared): `origin` and `host` as received. CORS: the host sends no
   `Access-Control-*` header, so a cross-origin page cannot read an answer; a changing request needs the token in a header (`Authorization` or `X-Trx-Token`), never in a form
   or a URL, so a plain cross-site form cannot carry it; a `GET` changes nothing.
6. **The token gate is on `/v1/ui/` only** (`webnet_authorized`): `/v1/boot`, `/v1/menu/remove`, `/v1/default`, `/v1/video`, `/v1/answer`, `/v1/countdown` (not in the code:
   the manual and T200 name it), `/v1/powercycle` and `/v1/ws` are open. They go behind the same gate (`webnet_authorized` for every method that is not GET; `GET /v1/report` too, it
   carries the log). 401 answers with a text that says how to get a token.
7. **Grant hands the token to whoever asks first** (`do_grant`, `uic_route_public`). New: `POST /v1/ui/grant` with a client secret raises a question on the board (`uic_ask`, "Allow
   this browser to change the board? <address>") and answers `asked`; the token is delivered once to the request that repeats the same secret after a yes; no or a timeout (60 s)
   discards it. The same file `/Flash/trx/ui.token` keeps the token; "remove all web access" is `file_remove` plus clearing the copy in memory, as an F8 row. `uicore` is shared with
   the core app: the question is used where the domain can ask (both do, `UicDomain::question`). Every browser asks for itself: when a token exists already, the board's yes
   gives the next browser the same token (2026-12-25; before, a second browser was refused until the token file was deleted).
8. **The page's files:** all of the prototype packs to **about 23 KB gzip with its fixtures** (measured: html 0.4, css 2.8, js 8.8, font 1.6, registry.json 5.2, roms.json 1.7,
   settings.json 3.2 KB); without fixtures about 14 KB. The 150 KB / 60 KB budget is not a problem. The delivery is the open point (next block).

**Delivery decision (B), revised 2026-12-25 (D8).** A third `.txu` member is impossible for the released hosts: v0.3.5 allows exactly one member before part 0 and ignores nothing
behind the last part; v0.3.8 requires `next == part[1].off` after the second member (`member2_probe`; its `txu.cc` is identical to this tree's). So the page is not a file.
It is a generated C array in the application (`host/web/build.py` -> `host/app/lib/webui_pkg.inc`, checked against its sources in lint): an index of at most 16 entries
(name, type, gzip bytes, sha) and the gzip data. No file, no repair, no change of the `.txu` format and nothing for `update_trx.cc`. Served as `/w/<version>/<file>` with
`Content-Encoding: gzip` and `immutable`; `/` is a stub that names the version. T106's page and the `webui.cc` HTML renderer go; the JSON `/v1/status` and the posts that the page
needs stay behind the token.

**Access (A)** is items 5-7 above plus: every changing route and `/v1/web` write needs the token; `GET` of `/v1/web` lists need it too (the lists show files); public: `/`,
`GET /v1/ui/hello`. How a browser gets in is D17 since 2026-12-28 (section "D17, built"): the page asks for the access key once and keeps it in `localStorage` (plain HTTP); a 401 anywhere asks again. The question of
item 7 and the picture token.png are the state before it.

**One row per control of the prototype**

| Control (prototype) | Served today by | Missing | Cost |
|---|---|---|---|
| Top bar: board, host version, connection dot | `GET /v1/ui/hello`, `webnet_ws_open` hello | board name, address: in `hello` | none |
| Question banner / answer | `UicService` question, `answer` intent, `closed` event | page raises its own questions through `op` flows: none | none |
| Job bar with progress, cancel | `jobs`, `uic_job_*`, `cancel` intent | upload/download progress is the client's; host jobs exist for flows | none |
| Host away (a core runs) | none: the web task stops with the host | host sets a `core running` marker file name the core app shows; the page polls `hello` and says so, returns by itself when it answers again | 1 file, none in the core |
| Offline / token / empty / media states | none | page: HTTP error classes; `hello` flag `media` | none |
| F1 list: icon, name, config, registry version, status, default | `state` (page entry, rows, `configs` count, `default`, `startable`) only when the board is on F1 | `GET /v1/web/menu`: entries with stable id (index in `boot.cfg` + path hash), revision, configs, auto config, default, state, icon (RGB565 32x32 from the bundle, 2 KB each, cached by the page) | RAM: render 256 entries about 20 KB in a heap buffer for one request |
| F1 search, selection across F1/F7 | none needed | page only (D4) | none |
| F1 Start | `web.start`, `entry.start` ops (screen) | `menu.start` on the UI task: with auto config / named / none, never writes the auto config; `.cfw` asks on the board first | model code |
| F1 Start with... (config list) | `config.list`, `config.start` (screen) | list from `/v1/web/menu` entry `configs[]` | none |
| F1 details: registry, maintainer, version, state, size | none | registry index of the installed core by package id (D7: never from the path): `GET /v1/web/core?id=` | regclient reads, a task of its own |
| F1/F5 ROM needs | `descrec` roms section (3, 14) in the .cor | `GET /v1/web/roms?id=` scans the real folder, names and sizes, present/missing | one `.cor` descriptor read, 64 KB peak heap |
| F1 boot mode select | `set.boot` | `op` by name, no screen | none |
| F3 volumes with network drives | `hostfs_media`, netdrive registry | `GET /v1/web/fs/volumes` | small |
| F3 folder list, paged | `hostfs_list_n` (56-char names, copies max) | `hostfs_page(path, skip, n, &total)`, long names, sort, `GET /v1/web/fs/list?path&skip&n` | one folder list per request, cached 30 s |
| F3 upload by drop and chooser, progress | none (413 over 1 KB) | host `body_plan` + `HostUploadSink`: `PUT /v1/web/fs/file?path` raw body, `.part` then rename, 507 on full medium, 409 on exists unless `overwrite=1` | 4 KB buffer; paced writes so the UI task and the watchdog run; flash drive writes take `flashgate` |
| F3 download | none | streamed answer, `Content-Length`, range not needed; `Content-Disposition` with a safe name | 4 KB buffer per stream, two streams at most |
| F3 rename, copy, move, delete (question), add to boot menu | `fileops.cc` (`FoFs`, used by F3's flows) | ops on the UI task through the same `FoFs`; delete asks on the board and on the page (same question) | model code |
| F3 path safety | `Path` class | one normaliser: no `..`, no `//`, no control bytes, volume must exist, names to 255 bytes, case-insensitive duplicates refused | tested |
| F5 list, filter, search | `state` (download page) only when the board is on F5 | `GET /v1/web/registry`: index rows with state (new, installed, update), size, maintainer, registry | the F5 index is in RAM when F5 was open; else loaded once (about 40 KB) |
| F5 install / update / update all / remove | F5 flows on the board (`host_core_dl.cc`) | ops `dl.install`, `dl.update`, `dl.update_all`, `dl.remove` that start the same flow as a job with progress (`uic_job_*`) | model code |
| F7 list, drag and Up/Down as one move | `entry.move_up/down` (one row, screen) | `menu.move {id, before|after, rev}`: refused 409 on a stale revision or a missing entry; one `boot.cfg` write | one write |
| F7 rename, remove (question), default, add core | `entry.rename`, `entry.remove`, `entry.default`, `browse.add` (screen) | the same as ops without screen | model code |
| Config list, named configs, auto, save/cancel | `config.*` (screen), `.cfg` files per `cfgfile.h` | `GET /v1/web/core/settings?id` (record 6 settings and values), `PUT .../config?name` with validation, chapter 4.11 (64 configs, names), 11.1.13 media | `descrec` parser reused, no per-core code |
| Core settings: types, choices, reset timing, "needs running core" | `descrec.h` core settings (36-byte rows) | JSON of the rows: key, label, values, default, `when` (reset/text/secret), pick/show_state/lock_state = not editable | tested against `tools/descrec.py` output |
| F8 tabs: picture, network (WiFi, Ethernet, FTP, NTP), flash, registries, network drives | `state` items of settings pages (screen) | settings model without screen: `GET /v1/web/settings`, `set` by key (validated by the model) | model code |
| F8 power cycle, power off | `/v1/powercycle`; `set.power_off` | asked on the board; token | none |
| F8 host update | `browse.update` (screen) | upload of a `.txu` to the medium then op `update.run {path}` (board asks) | upload path above |
| F8 bug report download | `GET /v1/report` | token only | none |
| F8 access key (D17; before: remove all web access) | none | row `settings.webkey` in F8 | small |
| Footer "Reset demo", "Export demo backup", "Preview settings" | demo only | not shipped | none |
| Keyboard, screen reader, 4.5:1 contrast | prototype | kept in the split; checked per screen | none |

**What the host cannot give today (for Alex)**
- A streamed download answer and the upload sink are transport work in the shared `nettransport.cc`/`httpreq.cc` (a default-off virtual and two fields; the core app does not change).
- The page cannot show a running core's own page; the host is not there. It shows the state and polls.
- The registry's icon and ROM rules are read per request from files and the F5 index; a cold F5 index costs a registry read over the network (seconds), shown as a job.
- Uploads to `/Flash` hold the flash drive's lock for the whole write: the UI refuses other flash writes meanwhile; a `.cor` of 3-4 MB is therefore uploaded to SD, USB or a network drive, and `/Flash` takes small files only (the page says so).

**RAM and flash (added, to be measured on the board image at the end)**
- Flash: the page about 14-25 KB gzip in the application (limit 32 KB) plus the code of routes, validators and sinks; the slot has about 85 KB left; stop below 25 KB left (`tools/check_app_size.py`); the size is reported per step.
- RAM: per request at most one 33 KB output buffer (shared, one at a time, as today), one folder list per client (about 100 bytes an entry), a 4 KB upload buffer per upload (one upload at a time), a 4 KB download buffer per stream. Nothing runs on the UI task but menu and settings writes (microseconds; a `boot.cfg` write is the largest) and the question.

**Build order** (each commit small, tests in `tests/hostapp` and `tests/uicore`): 1 gate, Origin/Host, 401 text, grant question, revoke; 2 package format, packer, serving, fallback; 3 `/v1/web` reads
(menu, volumes, list, roms, registry, settings of a core); 4 ops (move with revision, rename, remove, default, start once, configs); 5 upload/download/rename/copy/move/delete; 6 page
(client, views, screens, states); 7 ue2emu proof, pictures, manual 16.

### 5.2 State of part B (2026-12-25, written from the code and the runs)

**Built and tested** (host tests; the RISC-V application builds; sizes in the hand-over): access (token, cross-site check, grant with a four digit code, revoke in the host API); the page's
sources `host/web/` and the generator `host/web/build.py` -> `host/app/lib/webui_pkg.inc` (gzip, `/w/<version>/`, at most 32 KB, lint `tools/check_web_pkg.py`); serving (`webnet.cc`,
`webpkg.cc`), the T106 page gone; the page's client `client.js` and view `app.js` (F1, F3, F7, token, offline, away, empty and media states); `GET /v1/web/menu`, `/v1/web/fs/volumes`,
`/v1/web/fs/list` (`webapi.cc`); the screen-free ops `web.menu.move|rename|default|boot|remove|start` (`hostdomain.cc`), with the list revision and the entry id; `hello` names the version.

**Built since (coordinating session's answers, 2026-12-25; unit-tested, not yet run in the emulator):** upload (`PUT /v1/web/fs/file`: body plan and sink of the shared transport, `.part` then rename, room checked first,
one at a time, /Flash up to 64 KB, secrets and odd names refused) and download (`GET`, a streamed answer, `NetStream` in `nettransport.h`, default off, the core application is unchanged); the F3 operations as intents
`web.fs.mkdir|rename|delete|copy|move` (`webfsops.cc`; delete asks, copy and move are a job of the service run by the UI loop after the reply); a question the page raised shows on the board's screen too (S3, `confirm_webq`
in `hostui.cc`). Folders page in constant memory by a cursor (`after`, `adir`; `FileManager::walk_directory`, `hostfs_page`, `hostpage.h`): any size, one read of the folder per page, no cap. Size of `hostapp.app` after these: 1784588 bytes, 50408 left of the slot limit.

**Built since, second pass (state 2026-12-25 evening; unit-tested, the emulator pass is in 5.3):** the upload's pre-check `GET /v1/web/fs/check` (the page asks before it sends the body, a refusal reaches the person); the PUT end to end in `test_webnet`; copy and move keep the board's screen and its ESC alive between the chunks (`hostapi_set_job_tick`, progress line on the board); the board's F3 reloads its rows when the page changed a file (`hostapi_fs_touched`); `web.menu.add` as a job (`hc_ui_web_add`: the same probe and entry as F3's A); icons `GET /v1/web/icon?id=` with ETag and `If-None-Match` (304); `If-None-Match` in the shared reader; the mock host on the cursor.
The host's own models for the page, read on the UI task through a bridge a network task waits on (at most 6 s, else 503 "busy"): `GET /v1/web/registry` (F5's client and rows, `host_core_dl.cc`: the kept list; it never starts a read of the registries, F5 does), `GET /v1/web/roms?id=` (a core file's ROM rows against `<core>/roms/`, `host_core_web.cc`, the core table), `GET /v1/web/settings` (the declared rows of `hostdecl.cc` with the model's field values). Ops: `web.reg.install|download|remove|all|close` (remove and all ask on the service, the home drive is asked once), `web.sys.power|revoke|update`. The F8 row `Remove all web access` on tab 2 of the board (`SK_WEBREV`, asks, golden row in `hostrows.txt`). The page: `pages.js` (F5, F8, details), 21 KB packed.

**Built since, third pass (state 2026-12-25 night; the emulator pass is in 5.3):** the page is ONE document (`host/web/build.py`: style, font as a data URI and the three modules as one script are written into `index.html`; the generator computes the SHA-256 of script and style and writes `WEBUI_PKG_CSP`, which `webnet.cc` sends as the Content-Security-Policy: `default-src 'none'`, those two hashes, `font-src data:`, `img-src data:`, `connect-src 'self' ws:`; `/w/<version>/` is gone); `clients_max` (4) and the listen backlog (2) of the shared transport are as before the branch; the page never has more than two requests on the way (one queue for data, icons, downloads and uploads) and tries a read again up to three times, a change once; after a change the page waits for the new revision (the service's event, or a look every half second for six seconds for the menu's own revision) and a change on a stale revision is refused, read again and said so; `web.menu.add` hashes a large core in slices (`cor_large_verify`'s progress call is the slice: the job, the board's screen and the service go on, with the part and the percent); F8 by the board's five tabs (`hc_set_kinds_of_tab`, a `tab` in each row of `/v1/web/settings`), a left arrow for the choices that the board steps to the left (new action `set.boot_prev`; `prev` in the row names it); named configs (D4, D6): `/v1/web/configs`, ops `web.cfg.create|rename|delete|auto` (delete asks on both sides; the auto config and the `Last` record follow, as the board's overlay does), limits of 4.11 (32 characters, 64 configs, no patch names); the core settings editor (E, D6): `/v1/web/cset` and `web.cfg.set`, `host_core_webcset.cc` (pure) reads the rows of record 6 through the SDK's `descrec_parse` (the same reader the host already uses in `coremaint.cc`; it links without the core app) and edits `<core folder>/<name>.cfg` or `configs/<name>.cfg` in place with `cfgfile_set`, so mounts, unknown keys, hidden settings and comments stay; the file is written whole beside the old one and swapped (as the core application saves a config).
**Decisions of the coordinating session, not Alex's:** D12 an edit of the settings is one intent per setting (the intent's arguments are 320 bytes), Save sends the changed ones in turn and stops at the first the host refuses; D13 a value that the file lacks shows the setting's default and, for `System Mode`, says that the host's System applies (`hostshare_table`); D14 the settings that the page cannot edit are those with `pick`, `show_state`, `lock_state`, a file or folder, a secret: the reason is in the row.
**Left out, decided here for Alex to confirm:** the maintainer of a registry entry (F5, D7): the registry client (`regclient.h`, the app `registry.u2a`) does not keep it ("The maintainer ... not kept") and a field in its ABI is not a small cost; the details show registry, version, state, package and ROM needs.

**Not built (each a decision with Alex before it is dropped):** the registry list is capped by the response buffer (96 rows); the board's screen shows no question that the page raised during a registry read; the page's own rows of the settings editor for `pick`/`show_state` settings are read only (above); the file and folder settings are picked on the board.

### 5.4 One operation, two displays (D13; state 2026-12-25 night)

**Design (coordinating session, brief of 2026-12-25; D13 itself is Alex's).** The page draws the board's state and sends the board's intents; it keeps no second copy of the tab, the sub-tab, the selected row or the folder.

**Built (host, unit-tested in `test_hostapi`, 2646 checks):**
- The snapshot carries F8's tab (`tab`) and, on F5, `dl`: the board's own row, its question (`ask`: `ask` or `home`), its note, and its bar (`hc_dl_web_live`). `select` and `activate` take a row by position with a check (`item "#12"`, `value` = the row's name) or by name (`item "="`, `value` = name), not only by an id in the snapshot's 24-row window; a row action takes `args {"ident","row"}` the same way (`row_by_ref`). On F5 `select`/`activate` with `reg:<id>` moves the board's own cursor (`hc_dl_web_select`); RETURN installs through the board's own key. `GET /v1/web/registry` is answered while the board is on F5 (the same client, no second read).
- Removed as unused (their code and tests): `web.reg.*`, `web.menu.move|rename|default|boot|remove`, `web.sys.power|revoke`, `web.fs.copy|move|delete`, the page's copy and move job, three kinds of the page's question, `g_revoke_pending`.

**Built (page, `host/web`, 25.8 KB packed, was 23.2):** `syncBoard` takes tab, F8 tab, selected row (F1/F7 by the board's focus index checked against the name, F3 by the focused name, F5 by `dl.sel`) and the folder from every snapshot; a click shows at once as pending (3 s for a tab, 2 s for a row) and the board's next state wins. Tabs are `open` intents, rows `select`, F1/F7 actions the board's `entry.*` rows (rename opens the board's name field, which the page shows and types into with `text` intents; remove asks as the board asks), a drag is the board's move up and down one step at a time, F3 open/up/copy/move/delete/add are `browse.*` (copy and move are the board's pick mode: the page shows Use this folder), F5 select, install, download, remove, update all and read again are the board's keys, F8 tabs are its digit keys, its rows and its power rows are its own actions. Every modal of the board (page with lines and bar, text entry, pick list) is drawn as a dialog of the page (`boardDialog`), answered with `key`/`text`/`activate`/`back`; a question or a job shows as before. Page only, as decided in the brief: upload and download of a file, new folder and rename in F3 (the board has no row action for them), the search field (filters the page, tells the board nothing), the settings editor of a core, host update by upload.

**Built, third pass of D13 (state 2026-12-25 late; unit-tested, not yet run on the emulated board):**
- *Config overlay.* The board's own overlay (F1 RIGHT: "No config", the configs with their `auto` badge, the patches with theirs, the safe and defaults rows, its message line, the armed second DEL) is published as the pick list with `badge`, `msg`, `armed` and `cfg` (`hostapi_pick_cfg`), and the page draws it in its own look with the board's own actions: Start (select, RETURN), Make or Clear auto (key A), Rename (key R: the board's name entry, typed on both sides), Delete (DEL, a second press deletes, as at the board). A start of an entry is the board's own `entry.start`. Removed: `web.menu.start`, `web.cfg.create|rename|delete|auto`, the page's config dialogs and the question kind they used (`g_webq`, `hostapi_webq_*`, the board's confirm page for it).
- *Settings editor (D6).* `web.cfg.edit {id, open}` is the page's heartbeat (every 5 s): while it holds, the board shows the page "Settings of <core> are open in the browser" (`hostui.cc`, `web_hold_poll`, a state of the main loop, not a modal loop), BACK there closes it and the page closes the editor with a note; a browser that stops is released after 20 s; the snapshot carries `hold: "edit"`, so the page does not draw the board's page as a dialog. A save (`web.cfg.set`) goes through while it is held; a second browser with another core's editor is refused.
- *Upload.* While an upload runs the board shows a page with the file name and a bar (`webfile_up_state`, drawn at most every 200 ms); BACK cancels it (the next write answers 423 and the part goes); a finished upload makes the board read the rows again and put the cursor on the new file (`webfile_up_finished`), and the page follows the board's cursor. A board that is in another page already shows nothing over it; the upload goes on.
- *F3 rename and new folder.* `web.fs.rename {path}` and `web.fs.mkdir {path = the folder}` open the board's text entry, the one F7's rename uses (`hc_ui_web_name`, the rename job's cases -3 and -4); the name is committed with the page's rules (`hostapi_name_commit`, `webfs_rename`/`webfs_mkdir`) and a refusal stays in the entry as its message. No new key and no new row in the board's browser. The host update's .txu goes to the drive's root (no folder is made).
- *Dead code removed:* `webfs_delete*`, `webfs_plan`, `webfs_run` and their checks, `hc_dl_web_act`, `hc_dl_web_can_remove`, `hc_dl_web_name`, `hc_dl_web_update_count`, `hc_dl_web_set_progress` and the download hook, the slots `reg_act`, `reg_can_remove`, `reg_name`, `reg_updates`, `reg_progress`, `power` of `HostWebModel`, the page's config, rename and new-folder dialogs. `test_hostapi` 2644, `test_webfsops` 13, `test_webfile` 75, `test_webnet` 242 checks.
- *`web.menu.add`* runs `hc_ui_web_add`, the function F3's A calls, with the SHA-256 in slices and the board's busy line, as a job of the service.

**Page-only after this (the board has no screen or row for them):** upload and download of a file; the search field (filters the page); the settings editor of a core (with the board's hold page); host update by upload; `web.cfg.set`. **Create a config (D6, restored in the fourth pass):** the page's config overlay has a button "New config" (`web.cfg.create`, no arguments, only while the board's overlay is open): the board's own text entry opens for the name (the entry F7's rename uses; `hc_ui_web_name(2)`, the rename job's case -5), both displays show what is typed, either side answers, and `hostapi_name_commit(2)` makes the config from the core's saved settings (`hc_web_cfg_op(HWC_CREATE)`); a refusal (a clash, no saved settings yet, 64 configs) stays in the entry as its hint, the overlay then lists the new config with the cursor on it (`hc_cfgov_created`). The board's overlay has no new key or row for it. `GET /v1/web/configs` and its read kind are removed (nothing used them).

**Overlays and sub pages of the board, and what the published state says about each (D13, scope of 2026-12-25: "the layovers and canvas submenus too"; table written from the call sites of `hostapi_page`, `hostapi_entry`, `hostapi_pick`, `HostModel::overlay` and the contexts `HCX_*` of `host_core.h`, not from comments).** One generic form carries what the declaration's pages do not: `modal` of kind `overlay` (`ov`, `title`, `sub`, `lines`, `typed`, `masked`, `rows[name, value, focused, enabled]`, `first`, `total`, `footer`), filled by `HostModel::overlay()` from the board's own state; the page draws every one the same way and sends only the board's keys (`up`, `down`, `ret`, `esc`, `left`, `find`) and the text intent.

| Overlay or state (context) | Published as | State |
|---|---|---|
| Search (`HCX_FIND`, key `find` = C= SPACE) | `overlay` `search`: query, result window, focused row, reason of a greyed row | built; the page's search field opens it and fills it, the board's typing fills the field |
| Setup wizard, every page and the Setup pick list (`HCX_WIZARD`, `HcWizView`) | `overlay` `wizard`: title, text, rows with the cursor, key legend | built (rows and text; not seen on a screen yet) |
| Picture question with the keep timer (`HCX_PICTURE`, `hv_state()->pending`) | `overlay` `picture` (also the flag `picture_pending`) | built |
| Colour test (`HCV_COLORS`) | `overlay` `colors` (text only: the pattern is the board's picture) | built |
| Config overlay (`HCX_CFG`) | `modal` `pick` with `badge`, `msg`, `armed` | built (third pass) |
| WiFi access point list, authentication list, any `hc_choice_pick` list (network drive, registry source choices) | `modal` `pick` | published before D13 |
| WiFi password and manual entry, Ethernet address entry, F3 name entry, F7 rename, registry add, network drive fields (`hostapi_entry`) | `modal` `entry` with `typed`; a password: `secret` and `masked` (the number of characters), never the characters | built now; the page sends the password once |
| Questions of F3 (replace), power, format, compact, delete core copy, remove a registry or a drive, forget WiFi (`hostapi_ask`, `fm_tell` pages: info, package, restore, convert, format panels) | `modal` `page` / the service question | published before D13; the board's own first DEL / F is now the same question on the page (`HostModel::arm_open`) |
| WiFi, Ethernet, Cores and ROMs, Network state pages (`wm_mode`, `em_mode`, `cm_mode`) | items of the declaration's pages (`settings/wifi`, `settings/eth`, `settings/cores`, `net`) | published before D13 |
| Picture modes page (`HCX_PICMODES`, `pm_mode`) | `overlay` `picmodes`: the modes with refresh and tag, the cursor, the info line, the board's message line, its key legend | built; RETURN uses the mode (the picture question follows) |
| Settings of a core (opened from the page only; `host_core_setov.cc`) | `overlay` `settings`: title, config, group headings, rows (name, value, `tag` saved / default / locked), the focused row, the window, the message line with its tone, the key legend | built; the board draws it as the config overlay (`TrxCfgOv`, `hostui.cc setov_draw`); keys UP DOWN LEFT RIGHT RETURN, ESC closes both |
| ESP32 inspect (`hc_ui_inspect_pick_start`) | the File Browser in `mode: inspect` with the board's note; the page shows the note and the keys RETURN and LEFT; the inspection itself is the board's pages | built |
| Tour and coach steps (`hc_wiz_coach`) | `overlay` `wizard` with the step's place (`tpos`), the marked element (`anchor`) and the board's own message line | built |
| Start panel (name, bar, text; `start_screen_*`) | the flow `start` as a job (`hostapi_flow_begin`, `hostapi_flow_progress`); the page draws it as a panel with the name, the bar and the text and a Cancel (ESC) | built |

**Settings editor (D, sixth pass):** one state in the host (`host_core_setov.cc`: the rows of the core's record in its order with a heading per group, the values read once from the file and written at once through `hc_web_cfg_op(HWC_SET)`, so "saved" means the file holds it); `web.cfg.edit {id, config}` opens it and closes the config list; the page keeps no copy of the values and sends keys. Removed: `GET /v1/web/cset`, `web.cfg.set`, the heartbeat and the hold page. The page's search no longer filters the machine list (the field is the board's search now; Alex confirmed).

**Last step before the owner sees it (2026-12-25 night).** *Look of the generic overlay:* a row of every overlay is a row of F8: name at the left, the value at the right, the focused row with the violet edge and ground of the lists; a click on a row moves the board's cursor (`boardRow`: the board's own UP/DOWN to it); `act` of the row (`HostOverlayRow.act`, from the same tests as `hc_setov_key`) says what it takes: 1 = LEFT/RIGHT step it, the row draws ◂ value ▸ (one click: cursor there, then the board's LEFT or RIGHT), 2 = RETURN acts, a click on the value or a second click on the focused row does it (a locked row answers its reason in the board's message line); headings are section labels; `default` and `locked` stand quiet beside the name; the message line is at the bottom; below the list only Close, Back and OK; the arrow keys of the person's keyboard are the board's keys while an overlay is up. The config list's rows have the same look (a click selects, a second click on a plain choice chooses; Start, Make auto, Rename, Delete and Settings stay buttons). *Closing the settings* returns to where they were opened from: `hc_web_cfg_op(HWC_EDIT)` remembers the config list (path, title, entry, cursor), `hostui.cc web_hold_poll` opens it again when the settings close, on both displays. *Found by reading:* the page did not run at all (a `}` of `boardDialog` stood inside a line comment, `Unexpected end of input`; the pictures of the earlier pass were blank for that reason); a refusal in a WiFi or network-drive entry ("This is needed.") did not reach the page (`we_draw` now publishes the message as the entry's hint); WiFi, Ethernet and Cores and ROMs of F8 showed only their read-only rows: the page now draws the board's sub page from the snapshot (its rows with toggle, Change, the actions of the page as buttons, the lines of Cores and ROMs, Back); the page's upload rows have a Cancel. The proof is `tests/hostweb/emu_web.py`; the report of the run is in the hand-over.

**Run of the last step (2026-12-25 night; the page's looks were checked in `views.py` at 1440 and 390 px, the board with `emu_web.py` in ue2emu):** `test_hostapi` 2669, `test_webcset` (with the new `act` check, run by `dev.sh test`), `tools/dev.sh test` ok, render bench 4159/0, `emu_t355.sh` on the packed image PASS (`hostapp.app` 1124808 bytes packed, 710188 left in the slot). Emulator proof, third run: tabs from the page and by key, selections, folders, rename typed on either side, delete answered on either side, new folder, file rename, upload with the bar and the cancel at the board (the cancelled file and its part are gone), uploads byte-compared PASS; open after the run: the progress of an F5 install is faster than the poll in the emulator (not seen), the registry API answered `closed` after the install (the idle closer closed the board's own F5 client: fixed, `web_call_idle`), the setup wizard does not end with ESC at the board in the emulator (the run stops there), so the scenarios behind it (second browser, closed in a dialog, revoke, start of a core, restart) were not reached in this run; they need one more run.

**D14 (Alex, 2026-12-26, translated): "No. Always only 1 web UI connection, please."** One page at a time, enforced in the host: every `/v1/ui/ws` session claims the page when it opens (`webnet_page_claim`, one counter under the image's critical section); the session that is no longer the newest gets one message `{"t":"taken"}` on its next turn (at most 100 ms) and the transport closes it with 1001 (`webnet_page_next`, `webnet_page_gone`, `UiWsConn::done`). The newest wins, so a sleeping phone or a forgotten tab never locks anybody out. The page (`client.js` `takenOver`) stops: no reconnect, no probe, no request (`call` refuses with status -2), the waiting queue is dropped and **a running upload is aborted**, which the board treats as any cut upload (the `.part` is removed; the simpler and safe way, finishing it would need a request on a taken page). The view says `The page is open on another device` with one button, **Use it here** (`useHere`: a new session claims the page, the other page is told). A page that only lost its network is not told and reconnects as before. HTTP routes (scripts, the page's own requests with the token) keep the slots they have (`clients_max` 4, `ws_max` 2, backlog 2, unchanged: one WebSocket and one request at a time of the page, plus a script, never need more). The earlier idea to raise the limits for three pages is dropped. Proof: `test_webnet` (the claim/taken/again checks), `tests/hostweb/views.py` (a second page takes over at 1440 and 390 px, the first stays taken, Use it here), `emu_web.py` scenario (m). Page code now refuses a script that does not parse (`host/web/build.py`: a bracket check always, `node --check` where node exists; the lint image has no JavaScript engine).

**Run, fourth pass:** RISC-V build ok (`hostapp.app` 1826348 bytes, 8648 left of the 100T slot); `tests/hostweb/views.py` runs every view of the page against the mock board in a headless browser (no console error); the emulator proof with pairs is `tests/hostweb/emu_web.py` (its report and pictures are in the hand-over of the pass); the board holds only a few connections, so the proof uses two browsers at a time (a third one is starved of its WebSocket; the 390 px pictures are the same page session resized).

**Last red points (2026-12-26, from the 112/10 run of D14):** (1) *F5 progress:* the install runs inside the UI task, so nothing built the snapshot while it ran; `dl_paint` now calls `hostapi_progress()` (a revision note plus the pump) at every drawn step and the snapshot's `dl` carries the board's own line (`what`, e.g. "Connecting to ...") besides name, step, bytes and percent; the page draws them with the bar and Cancel. (2) *Menu revision:* every snapshot carries `mrev` (`web_menu_rev()`, the revision of the last published menu); the page reads the list again only when it differs from the one it holds and no longer polls `/v1/web/menu`. (3) *Tone:* the pick overlay's message carries the board's tone (`hostapi_pick_cfg(..., tone, ...)`); the page colours a message by it (3 ok = cyan, 4 and 5 = red, 2 = muted) and keeps a message without a tone as a warning. (4) *Settings of a core* are proven with two release-like large cores (Amiga, Amiga 1200: lists, numbers, groups, a locked row with its reason, "at next reset"), the whole list walked at the board with a picture per window. (5) *Picture row:* F8's Picture row had no activation that opens the page of modes (the board's RETURN does it in `settings_key`); the model's `field_step` now opens it for SK_HDMI, so the page's row opens the same page. (6) *At 390 px* the editor's buttons are inside the aside, which is folded behind the "Details" bar by design; the proof taps the bar and asserts the button is visible; the earlier red was the script (it looked on F1 after the overlay had returned there, and used a page "C" that does not exist). (7) *Restart:* the script sets the boot behaviour to Menu, takes the flash after the last grant, restarts on the same port and expects the page that stayed open to come back by itself. (8) The render bench's "3 checks" is only its last line (lock off); the main bench is the 4159-check line above it. (9) Looked over at 1440 and 390 px: the machine's name wrapped under its icon (now a grid cell), the start-with title touched its first row, the "taken" panel touched the header line.

**Run of the last red points (2026-12-26):** emulator proof `emu_web.py` 143 rows PASS, 6 red: (c) the first click on F1 row 3 is refused by the board (409) once the two large Amiga cores were added (cause: next paragraph), "LEFT leaves the inspect pick" (script: the C64's BACK is `larrow`, fixed), the console errors on `/v1/web/menu` (they happen in the phase of two browsers, not in the steady state; the proof now names the scenario of each error), the restart (the flash kept for it still said boot behaviour Auto, which starts the default core at once; the script now sets Menu and shows the value). `tools/dev.sh test` ok, render bench 4159/0 (all 44 lines 0 failed), `emu_t355.sh` 0 FAIL, `views.py` PASS (1440 and 390). The drive box of F3 now follows the board's folder. These four are to be repeated once with the new script.

**Causes found by reading, and the fixes (2026-12-26):**
- *The refused click (409).* The page on F1 and F7 asks for `/v1/web/registry`, and `hc_dl_web_open` called `load(false)`, which starts a read of the registries when none was kept in this start. While that read runs `owner()` is "download" and every remote intent is refused, for as long as the read takes; at the board the keys of F1 still worked. The rule is right on F5 (the board's own keys are bound there too) and wrong elsewhere. Now the page's read of F1 and F7 opens the kept list only; F5 is the one place that reads.
- *The page kept a selection the board refused.* A refusal is a 409, 404 or 400, so `call()` throws; `board()` and `act()` looked for it in the answer of a success, a branch that never ran, and showed only the toast. The next state of the board did not come (nothing had changed) and the row of the page stayed. Now every intent goes through `board()` or `act()`, and `notDone()` drops what was shown in advance, takes the board's state at once and says why in a sentence; a click that gets no answer or no following state ends after 3 s (`settleLater`). The mock answered refusals with 200, which hid this: it now answers as `uic_http` does, and `views.py` has a refused, a lost and a late select and a refused tab.
- *A request sent twice.* `call()` repeated every request that got no answer; a key, a toggle or a step could be done twice. Reads and the intents that mean the same twice (select, open, set, text, answer) are repeated, the others are not.
- *Empty responses and resets.* `listen_task` answered a connection beyond the four slots with a 503 and closed it with the request unread; lwIP closes a connection with unread bytes by a reset (`tcp_close_shutdown`), so the browser never saw the 503. Two things filled the slots with one page and one script: a browser's spare connections, which held a slot for 5 s without a word, and the next request, which comes the moment the browser sees the end of the last one, before the slot is counted free. Now a connection beyond the slots waits up to 3 s for one, a spare connection (nothing sent for 1 s) gives its slot up when one waits, and a refusal ends in order: answer, FIN, the client's bytes read, close. The same end serves a refused upload and the last message of a WebSocket ("taken" could be lost to a reset, and the page would have taken the board back). The limits stay (4 connections, 2 WebSockets). A client that takes nothing for 10 s is dropped: it held its slot and the shared answer buffer for as long as TCP tried.
- *After a restart.* The token is in the flash and the page's claim is a new session, so both work. A board that loses its power sends no FIN: the page kept its dead socket (`ws` was set, so no new one was opened) and an old picture. Now the socket is closed when the board is found away or offline, opened anew when it answers, and a socket that says nothing is asked every 10 s and given up after 25 s.

**Review of the branch (2026-12-26), fixed:** `Remove all web access` left the open WebSocket alive, which still took intents (`webnet_drop_pages`); an upload that replaces a file removed the old one before the rename, so a failed rename lost both (the old file now stays as `<name>.old.part` until the new one has its name); the menu's revision did not cover the state and the number of configs of an entry, so the page's list stayed old after a config was made; the registry filter of the page moved the page's selection off the board's row; the selected file of F3 had the mark's class but no style; the button "Back (LEFT)" of the ESP32 pick sent the cursor key, which does nothing at the top (it is the board's `<-`); finished uploads stayed on the page in every folder; a toast repeats no line that an open dialog or panel shows. a click on a row of F5 in the page moved the board's cursor in its state but the board did not draw it (`hc_dl_web_select`; the proof compares the state, only the picture showed it); the board's words for its own keys ("DEL again deletes ...") came as a toast under the page's own question.

**Round of 2026-12-26 (`proof-r5`):** all rows PASS but three: (b) F8 at the board while the first F5 of the start still read the registries (the board's own rule; before, the page's F1 had started that read; the script waits now), two empty responses on `/v1/web/menu`, both at the moment one page takes over from another (a silent connection gave its slot up after 200 ms, too short for a request behind a slow link: now 1 s, and the host logs each such close and each refusal; not yet proven by a run), and the last row (a handshake cut while the host left for a core, expected; the script's filter names it now). The restart is proven: the page came back by itself and F7 stayed. The rounds after it are below.

**Round of 2026-12-26, second (`proof-r6` on 519078df3, all scenarios; `proof-r6b` on 2e1e750e2, the red scenario repeated once without `run_pairs2` and `run_overlays`):** `proof-r6` one red row, the consoles; `proof-r6b` 0 FAIL. Every joined picture was looked at. Found in the pictures while all state rows were green, and fixed:
- the board's name entry of a config (new, rename) and of a setting's text was drawn behind the config overlay: the person at the board saw nothing of it (`rn_draw`);
- a click on a row of F5 in the page did not move the cursor the board draws; a new state is not a draw (`ue_dl_select`);
- the upload page of the board had its text and the percentage on top of each other and "%%"; the ROM names of the details were empty: the firmware's printf knows neither `%%` nor `%.*s`;
- page: at 390 px a core without an icon had its name in the icon's column; the search rows showed the reason of a locked row instead of its value and were cut; a WiFi or Ethernet switch stood there twice; the question "Remove all web access?" stayed after the access was gone; rows of an F8 tab were missing when the settings were read while the board was elsewhere; a line of Cores and ROMs was cut; an empty F3 list while it was read.

*Empty responses.* Neither round logged "gave its slot up" or "was refused", so the limit for silent connections was not their cause. They happen only while the page goes from one browser to another (two or three cut requests at the grants of the proof, repeated by the page, nothing to see); one page and one script ran without an error. The cause of the cut in that moment is not known.

**Last gaps (2026-12-26, #507, D13/D14), built:** (1) *F8 Registries.* The page lists every registry as the board does: name, address, official or added, its place, and whether the index was read at the last read or why not (`hc_reg_read_ok`/`hc_reg_read_why`, copied from the client with the tab's list), the board's cursor marked, Show test entries, Add registry by URL (the board's entry field, typed on either side) and Remove with the board's own question (the page selects the row, checks that the board's cursor is there, then sends the board's DEL; the official registry has none). The hidden empty row "Registry" is gone. The board has NO on/off per registry and no move: its Registries tab has the Show test entries switch, the rows, DEL and A, and the page offers exactly these (decided in the brief: "if the board can"). (2) *Order.* `GET /v1/web/settings` carries `order`: for each of the five tabs the board's own list (`hc_set_kinds_of_tab`, so a row that the board does not list in this build is not there) with its divider (`hc_set_divider`); a row is its key, and a field that stands for several carries its place (`settings.source#1`, `settings.drive#0`: `hc_set_key_at`, `hc_set_kind_of` takes both). The page draws these ids in this order and keeps no list; the board's selected row is `sel` of the snapshot (the same key), a click on a row is a `select` of it, and `srev` of the snapshot (a hash of every row's value and the order) makes the page read the list again when the board changed a row, a value or a registry by its own keys. Network drives are listed (name and columns, read only). The data boxes of tabs 1 to 3 are on the page since the closing pass (below). (3) *Revoke race (`webnet.cc`).* The generation of the drops is read before the token is checked and kept for the connection (the serving task) until its socket claims the page (`mark_put`/`mark_take`); a "Remove all web access" between the check and the claim is a later generation, so that socket ends at its first turn (`test_webnet`, 255 checks). (4) *Notes.* A toast the board also shows is bound to the snapshot's status text: it goes, or is replaced, when the board's note goes or changes (`followNote`); a note the board never showed (a refusal, "Saved") keeps its 4 s. Picture proof: `views.py` (the mock board: every tab's rows in the board's order and the cursor, registries add, Show test entries, remove with the question, notes) and the emulator run `proof-r7`.

**Data boxes and the rest of F8 (2026-12-26, D14, closing pass):** the three boxes the board draws above the rows of tabs 1 to 3 are on the page, made by the same functions that fill the board's (`hc_board_texts`, `hc_net_texts`, `hc_fh_view`; `hc_web_set_data`, member `data` of `GET /v1/web/settings`, only for the tab the board has up and only while the board is on F8, so the page never starts the board's drive check or the WiFi poll): tab 1 FPGA, FPGA ID, Flash, Flash ID; tab 2 the Ethernet, FTP and REST box and the WiFi box; tab 3 the drive as a bar (one cell per cell of the board's map, `map`) with its legend and the four lines, each value in the board's tone. `srev` includes the boxes, so the page reads again when a value changes (a stick pulled, a drive mounted). Found by comparing the board's tabs element by element: the key caps B, P, O and A at their rows (`k` of an `order` row) and the info line under the list, the selected row's help (`shelp` of the snapshot, the field's help); both are on the page now. **The two chip identifiers (FPGA ID, Flash ID) are now in a web answer: T53 D4 said "both IDs are on this screen only ... any REST/web answer"; the brief of this pass names them ("with their ids", D14: nothing the board shows is missing). The answer is behind the token; /v1/report and the bug report still have neither. Alex to confirm.** The segments of the bar are one element per cell with a class, not a style attribute: the page's Content-Security-Policy has no `style-src` for attributes. *Proof (final build):* the emulator run with every scenario 182 PASS and one console line (a take-over: the page's socket closed before the handshake, the accepted cut request); F8 alone again after two cosmetic fixes (legend left, warning amber) 57 PASS and the same line; `views.py` 164 PASS; `dev.sh test` ok (test_hostapi 2680); render bench 4159/0; `emu_t355.sh` 0 FAIL; the page is 31.8 KB packed.

**Open:** after a delete the page's list follows about a second later; no run on a real board.

Not from this branch: at 480p the first row of the board's Picture page is cut ("Auto (576p / 480p from the s...", "now  nat..."): the texts of `pm_fill` and the columns of the page are those of `integration`.

### 5.5 The independent review of host 0.4.0 (2026-12-26) and its repairs

Each finding was checked against the code first. What holds now (a second review of the same day: T358 §5, among it F3's and the page's list of a folder that could not be read to its end, `"cut":true` in
`/v1/web/fs/list`, and T373 D4):

| # | Finding | Now |
|---|---|---|
| 1 | The question for a new browser took a key from the network as the yes, stood 5 minutes instead of 60 s, and its RETURN let in whoever asked last | Only a key of the board answers, none in the first second and no key repeat (`grantask.h`); 60 s by the clock; the answer names the code that was on the screen, any other request is not granted (`uic_grant_result(code, yes)`); the question goes when the service does not wait for it any more; a refused device (or one nobody answered) waits 10 s, then twice as long each time, at most 10 minutes. A board that asks never hands out a token unasked, and none is made over a token file that cannot be read |
| 2 | A settings file that could not be read was taken for an empty one and written over | `cfgswap.h`: "not there" is said only when the folder can be read and does not have it. The same in: the added registries (`registries.txt`), the answers about patches (`txp.cfg`), `boot.state`, the network drives and their passwords, the token |
| 3 | An upload replaced a file that something else was writing | The file manager refuses to rename or delete a file that is open for writing (FR_LOCKED, under its lock), every writer of the host opens with `fopen_sole`; the upload answers 423 before its body. No caller of the host, the updater, the registry app, the core copy or the core application renames or deletes a file it has open (read for each call) |
| 4 | `/v1/report%3Fx` reached the report without the token | Routes are told by the decoded path alone; a decoded path with `?` or `#` is 400 |
| 5 | The Host header was not looked at (DNS rebinding) | Answered: an IPv4 address, a name without a dot, `.local`, `.lan`, `.home`, `.internal`, `.home.arpa`, `.fritz.box`. **Limit:** a name in a domain of the person's own is refused (403 with the reason); the address works. The board's question names the address of the device that asks |
| 6 | The page could write over the host's own files | One test (`hostown.h`) for the upload, rename (source and target), new folder, copy and move target, move source and delete, on the page and in F3: `boot.cfg`, `menu.cfg`, `menu.new`, `hostrecovery.app/.stm/.new`, the token and password files, by their short names too, and the folders they lie in |
| 7 | A power cut between the two renames of a replace left no file | The next read of a settings file, the start of the core, and the next look into a folder put it right: the new one (it was whole), else the old one. What is left of an upload that never became whole can be renamed or deleted while no upload runs |
| 8 | An upload destroyed a person's own `<name>.part` | The host's endings are `.trxup` and `.trxold`; `.part` is a name like any other |
| 10 | Two sticks: a refused image on the first hid the good second one | T355 §5 |
| - | An upload while a core starts or the power is switched | It ends before the machine goes: 423 with the reason, the part is removed; a new one is refused in the same way. One that does not end within 8 s stops the start |

**For the SDK** (it holds copies): `uicore/` (1, the token file), `coreapp/src/httpreq.*`, `nettransport.cc` (the address, the reason of a refused upload), `uiapp.cc`, `host-app/software/filemanager/` (3),
`host-app/software/netshare/netdrive_store.cc` (2). A core hands out its first token without a question (P3, as before); there finding 1 is only the token file.

**Tests (2026-12-27):** `tools/dev.sh riscv` ok (`hostapp.app` 1,142,452 bytes packed), `tools/dev.sh test` ok, `emu_web.py --skip=run_f8,run_overlays` with the new scenario (v): 141 rows PASS, one
red: a console line for the listing of the emulator's empty card slot, which the scenario itself opens (the script now names it; not run again after that). Not run: the render bench, a board. Not proven on a
running board or emulator, only by unit tests: the repair after a power cut, the refusal of a file that is being written, a failed read of a settings file, the second stick.

**UX review of 0.4.0 (2026-12-28):** F5 at phone width gives the names the room of the icon the rows do not have (`.machine.noicon`); F5's buttons follow the board's own answer per row (`act`, T379).

**Review of host 0.4.0 (2026-12-28), repaired:**

| Finding | Now |
|---|---|
| The repair of a cut change of a core's settings (row 7) ran for a start from the menu only, not for the direct boot and a core's own Restart Core | It is part of the one start sequence (`HcPlatform::settle_cfg`, `hc_start_sequence`): one look-up when nothing was cut. Unit `test_hostcore`, negative control `hc_cfg_settle_left_out` |
| `Remove all web access` said it was done when the token file could not be deleted, and the next look read the file back | Three answers: removed, nothing there, could not be deleted. After the last one the service does not read the file back, makes no new token and tries again every two seconds; the page's request for access gets the reason. **Limit:** the mark is in memory: a core or a new start before the file is gone reads the old token. Units `uicore`, `test_cfgswap` |
| A settings medium that was out for about 4 s logged out every browser | "No file" is said only when the folder of the file answers (`cfgswap_absent_quick`) |
| `New config` could write over a config after a folder read that failed | The name has to be free for certain (`cfgswap_free`); a folder that cannot be read is refused with the reason. Unit `test_cfgswap`; the route itself has no unit |

**Board, 2026-12-26 (Alex, host 1e7e933c, Board Test page):** PASS for opening the page, in sync with the board, working with it (F3, F7, F5) and the second device. FAIL for a
core started from the page: after a reload the browser shows the core's JSON answer, because a core has no page of its own yet (#515). The host's page itself was not at fault.
The packed host application (T355) started on the board for the first time with the same update: PASS.

**D17, built (2026-12-28, branch `access-key`; not yet on a board, not built for RISC-V, not in the emulator):**

| Part | Built |
|---|---|
| Row | F8, tab Network, `Access key` (`settings.webkey`), in place of `Remove all web access`: the key in full and in one piece (D18), or `none`; at 480p and 576p the value starts right of the row's name, and a key that is still too wide is set in the 14 px font or in the 8 px font of fixed width, in which every key fits (measured in six modes, below). RETURN asks, a held RETURN is no answer. The page has the same row with the button `New key` |
| Key | `trx_` and 36 characters of `A-Z a-z 0-9` (D18; first built with 32 characters of `2345679acdef`), made with SHA-256 from 32 bytes of the host gateware's true random generator (`trng.h`; it takes turns with the TLS client), and beside them timer samples, the old key, the clock and a counter, which count for nothing; a byte of 248 or more is thrown away, so every character is as likely. The worth of a key is that of the 32 bytes: the generator tests itself, its assumed 0.5 bit per raw sample is not measured on a board here (T239.4.2). Where it does not answer (the emulator, a failed health test) the flash's and the FPGA's IDs take the place of the 32 bytes: nobody in the network sees them, but they are fixed and a person with the key or the board can read them on F8, so such a key is much weaker; the board does not say so. MAC, packet counts and key times are not used A key of before (32 characters of `0-9a-f`) is taken by the same rule at every place (`uic_key_len`, `uic.h`): header, Bearer, `t=`, socket, file; upper and lower case are different, the comparison takes the same time. The page says `This is not an access key. It starts with trx_.` for any other text |
| When it changes | Only by that action (`web_key_new`, `hostui.cc`). The file is written first, then the copy in memory (`keyfile.h`): `ui.new` whole and read back, `ui.token` removed, `ui.new` renamed; the load takes `ui.new` when `ui.token` is missing or no key, and ends the swap. A failure up to the removal leaves the old key in the file and says so. After it all pages are dropped (`webnet_drop_pages`) and an answer still on its way for the old key is refused. A key that ends by another way (file exchanged on a PC, settings moved, file gone or without a key for two looks) ends the open pages and a core's sockets too (`UicService.key_gen`), within about four seconds |
| Not readable | No key in memory and the file not readable (settings medium out or slow, or not looked at yet): the closed routes answer 503 in words, `hello` says `key_unread`, the page keeps its key and goes on by itself, F8 shows `cannot be read now` and makes no new key (`uic_key_unread`) |
| Place | `API_TOKEN` of the settings block, class `GUARD` (`setloc.h`): everybody lists and reads it (FTP, web page), only the host's own code writes, renames or deletes it (`FileManager::is_own_path`), by any spelling (the check is made again on the name found), nor renames the folder that directly holds it, nor makes a folder of its name. The host's own file operations and the page refuse it in every folder `trx` of every volume (`hostown.h`); reading and copying away stay free. `API_TOKEN_NEW` (`ui.new`) is the same. A core reads it and never writes it |
| Question | `POST /v1/ui/grant`, `grantask.h`, the core's `grant_tick`, the hand-over of a token made in a core and `file_remove` are deleted. `hello` says `key` instead of `grant` and `asks` |
| Guessing | There was no brake. Now: ten different wrong keys from one address, then 429 for 30 s for that address, the right key too, then the count starts at zero; a wrong key sent before (a page or a script with an old key, also two in turn) does not count. A library's own socket (`token_ok`) has no brake |
| Not told | The key is in no log line, not in the bug report, not in `hello`; the notes and questions of the row do not name it |

**Limits:** whoever reaches the board's FTP reads the key (D17 asks for the file). A card or stick with the settings that is formatted or whose file is deleted on a PC ends the key. A core built with SDK 0.9.0 does not know the form
of D18: to it the board has no key. It keeps its question and hides the file from FTP until it is built anew, and a yes to that question on a board whose settings are on a card writes a key of the old form over the new one. A core built with an SDK older than 0.9.0 keeps a token of its own; a core with the new SDK under a host older than 0.4.0 has no way to make a key
(readme, core page and manual say so). In a core a socket that opens in the very moment the key is exchanged outside F8 can live on under the old key; the host has a mark for that moment. No key travels in the
hand-over page: `struct Handover` has no field for it and is unchanged. In Montserrat `I` and `l` look alike: the key is made to be copied (FTP, page), not to be read off the screen. A person who holds the key can still open the menu of a running core
from the page (T377).

**Proof:** units `uicore`, `test_webui`, `test_webnet`, `test_hostapi`, `test_webfile`, `test_cfgswap`, `test_hostpage`, core units handover, setloc, rest, webpage, webstate, power, tokenfile, `test_filemanager_remote`, diag `diag_uicover`: 0 failed. Main unit of the
render bench: 4238 checks, 0 failed, with the row in all six picture modes. The scripts that took a token with the question (`emu_web.py`, `emu_host040.py`, `emu_t366_restart.py`, `uihost.py`, `tests/ui/emu.py`, `leak.py`, `sdk_measure.py`)
use a key now; they were compiled, not run. The two pages in Safari against `mock_host.py` and `mock_core.py` (a stand-in for the board): too short, wrong letters, wrong key, right key typed with blanks, the row in F8, a board without a key.

**Proof of D18 (2026-12-28):** `uicore` 219 checks, `test_webui`, `test_webnet`, `test_hostapi` (2717 checks), core units handover, setloc, rest, webpage, webstate, tokenfile: 0 failed; main unit of the render bench 4250 checks, 0 failed. A key of
usual width is 384 px wide in 1080p, 720p, 1024x768, 800x600 and 576p (16 px font) and 334 px at 480p (14 px font); the widest key there can be (36 times `W`) is 603 px (14 px font) on the wide canvases and 320 px (8 px font) in 800x600, 576p and 480p: shown in full
everywhere. The emulator scripts carry a made-up key of the new form; they were not run.

**Proof of the repairs after the review (2026-12-28):** `uicore` 275 checks, `test_webnet` 305, `test_hostapi` 2717, `test_webui` 144, `test_webfile` 118, `test_webfsops` 18, `test_cfgswap` 40, `test_keyfile` 41 (a cut after every step of a new key; its control, the old file removed first, goes red), `test_mcmove`, `run_fmt.sh`,
`run_trng.sh`, `test_filemanager_remote` 123 (patterns, the short name, folder rename, `create_dir`), core units handover, setloc 529, rest 1523, webpage, webstate, tokenfile 27: 0 failed. Main unit of the render bench 4263 checks, 0 failed: with the longest path a key can have the info text is 219 characters and ends
inside the page in all six modes (row 434 of 439 at 480p). The short name is tested over a stand-in for FatFs, not over a real FAT volume: a name with `~` that is to be made and opens already belongs to another file and is refused. Not done: RISC-V build, emulator, board, the pages in a browser.

**For the SDK repository:** `uicore/`, `coreapp/src/` (without `grantask.h`), `host-app/` (FileManager, its patches, PROVENANCE), `host/app/lib/`, `app/sdkpkg/`, `tests/coreapp/`, `tests/uicore/`, `tests/netshare/`, `tools/hostapp_vendor.py`, `tests/ui/emu.py` (it calls `tests/updater/fatwrite.py`
and `fatread.py`, which that repository does not have).

**Board, 2026-12-28:** the update to host `afa19fb0` (step `h1_update`) and the access key (step `h1_key`): PASS (Alex, 2026-12-28, Board Test page).

**D19 (Alex, 2026-12-28, translated): "Error in the web UI - with drag and drop I cannot really drag well in F7, it should "come loose", then I drag the row, and when I drop, the view
updates, web and board."** Three causes: only the insertion edge was shown, the row itself stayed where it was; a drop was sent as one `entry.move_up/down` per
place, each waiting for the board; and the list was drawn anew by every snapshot while a row was held, so the held row was lost. Now the row comes loose after 5 pixels and follows the pointer, the others make room, the page
scrolls at its edges, Escape puts it back. A mouse takes the row anywhere, a finger by the handle. The drop is shown at once and is one intent, `web.menu.move {ident, row, to}`
(`HCA_WEB_MOVE`): one change of the order on the board, whose list follows. Up and Down use the same move.

**D20 (Alex, 2026-12-28, translated): "the status of the cores in F7 is not right either" and "I would like it to be cached".** The board read only the rows on its own screen (T223 D2) and
every move made all states unknown, so the page showed `?`. Now a move takes the state, version and icon of both rows along; while a page is connected the board also reads the rows out of view,
and the page gets them with the list's revision. The rows go into the row cache file (T229, the first 32 entries), so the next start shows them at once and checks each with one stat.

**D21 (Alex, 2026-12-29, translated): "PAT for the API, 4 digit PIN for the web UI. Best the USER sets the pin at the first login and it can be changed in F8." and, to a pause after wrong tries: "No. No waiting time. Nobody
wants to hack this."** `POST /v1/ui/pin` (public, never from another site): `{"pin":"1234"}` is changed for the access key, `{"new":"1234"}` sets the first PIN and makes a key when there is none, never over a PIN that is there. The
PIN is the second line of `ui.token` (`pin=1234`), so the safe exchange, the move to the MultiCore folder and the write guard hold for it too; a script that reads the file takes the first line. `hello` says `pin` true or false. F8, tab
Network has the row `Web PIN` (entry field, digits shown). A new PIN lets open browsers in; a new key keeps the PIN and logs them out. A core checks the PIN of the same file and cannot set one; its page asks for it once it is built with
this SDK. The pause for wrong access keys (D17) stays. Proof: `uicore` (`t_pin`), the page in Safari against the made-up board; open: emulator, board.

D21 proofs (2026-12-29): `emu_host040.py --only=pin` at 480p60 and 720p60 PASS (row, entry, two digits refused, stored, twelve wrong PINs refused without a pause, the right one gives the key); UX review PASS, its one wording
finding (how browsers are logged out) built in after that run. Not checked: 1080p, the states "cannot be read now" and "not stored" on a picture, a core's page with a PIN. Open: the board.

**Board (Alex, 2026-12-29, build d60dcb1a): PASS.** D21 (Web PIN: first visit, change in F8, a private window) and the drag of rows in F7.

**Finding (2026-12-30, emulator, host stamped 0.4.0, the real registry with host 0.3.10): open.** F5 of the page shows the older host 0.3.10 as `Host update` with the button **Install**; the board's own F5 says on the same
row `not newer than the host that runs`. The page must take the board's word for the host row. Pictures for the manual, the wiki and the website: `tests/hostweb/release_pics.py`.
