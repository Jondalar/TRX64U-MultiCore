# T354 — The SDK is a small kernel and a kit of blocks: an application gets only the blocks it uses, and the host is built from them like every core

**Status:** IN PROGRESS (2026-12-23): the cut into kernel and blocks (D5) is agreed and built apart (branch `t354-sdk-kit`); the containers (D8) follow after the measurement.
**Repo:** trx64-mc/sdk-foundation (`app/view`, `coreapp/src`); the host's screens in TRX64U-MultiCore (`host/app/lib`) move with it.
**Number:** T354.
**Origin:** Alex, 2026-12-23 (translated), after the host's 52 KB of free room: "not something beside the SDK again. ... The point is, is this really an abstracted SDK with good classes and containers? Or lots of screens in different variants and
much redundancy." After the answer of section 1: "Yes. That is the spec. And then in the next step we look again whether it pays to work more with libs and so on. Text and so on we can also encode with RLE." Issue #495.
**Depends on:** nothing. T352 needs the room that step 2 of D9 makes (3,840 bytes are free with it). The applications of #404 are better built on it.
**Milestone:** release 0.4.0.

---

## §1 The problem

Read in the code of `integration` on 2026-12-23 (counts by a script over `.cc`/`.h`, comments included):

- **The services are abstracted.** `CoreFs`, `CoreFile`, `CoreIo`, `LibHost`, `OsPort` and others have several implementations; a network drive docks on without a core knowing.
- **The small blocks are shared.** `app/view/trxview.cc` (2,662 lines) has about 60 functions for a row, button, card, chip, the frame and the foot; host and cores draw with them.
- **The page in between is missing:**
  - **P1 Every screen is built by hand.** The host's `hostui.cc` (6,690 lines) has a build function and file-global state per page: `build_menu`, `build_edit`, `build_browse`, `build_download`, `build_settings`, `build_cm`, `build_wm`,
    `build_em`, `build_pm`, `build_rename`, `build_wifi_panels`, `build_colors`, `build_start`. The core application has `screens.cc` and `ui.cc` (4,413 lines).
  - **P2 Lists exist several times.** The core application scrolls and redraws in three ways side by side: `list_window` / `list_signature` / `list_inplace`, `listv_window` / `listv_shape` / `listv_inplace`, and the window of Home (`g_homefirst`,
    `g_homeroom`); `screens.cc` plans its own (`plan_window`). The arithmetic is shared (`listwin.h`), its use is not: the host calls it from seven files.
  - **P3 The drawing library is called past the blocks:** 273 direct calls in `hostui.cc`, 174 in `ui.cc`, 55 in `screens.cc`, 82 in `coach.cc` and `wizpanel.cc`.
  - **P4 What it costs.** A key for every list (SHIFT with + and -, T348) goes into every list by hand. The browser waited at every file while the boot menu did not (T348). A hidden selection, a cut row and a stale panel come back on another screen
    (`ux-review` section 6 to 8).
  - **P5 The SDK is not slim.** Alex, 2026-12-23 (translated): "I want the SDK to deliver as 'slim' as possible, so really only what one needs, and at the same time make sure that one has all the blocks one needs: UI,
    media mount, settings, peripherals and so on." Counted on `integration` (32dea7f9e) by the includes of `coreapp/src`: 17 blocks (8,191 lines) are libraries an application names in its TOML B: pads, mouse, FTP, tempdisk, folder disk and others. The rest,
    115 sources in 21 groups (about 53,500 lines), is linked into every application. There is no way to leave out media, ROMs, saves, hotkeys, freeze or settings.
  - **P6 The rest cannot be left out because it is tied together.** The start (`run.cc`: `coreapp_run`, 770 lines) uses 20 of the groups, the service (`ops_glue.cc`) 16, the loader 14, the menu engine 12: the middle names every block, where a library
    registers itself. Eight sources also hold global objects with constructors, which the linker never drops.
  - **P7 The host does not use the kit.** T239.6 D17 asked for the host from the SDK's blocks, the menu engine included. Built were the small blocks (rows, questions, flow pages, pick lists). The host still has its own main loop (`hostui_run`), its own pages and its own
    list code, and the ten files of `host/app/menu/*.toml` that were to describe its menu are empty ("Empty until step S4 writes it"). Yet it carries 292,356 bytes of a core's code it never runs (menu engine, media, start, settings, REST,
    hotkeys): 1,914,020 bytes with it, 1,621,664 without, measured by a real link (branch `t354-host-dead-code`; the emulator tests pass). An earlier text here said the host runs `run.cc`: it does not.

## §2 Scenarios

| # | Solves | Scenario | Test |
|---|---|---|---|
| S1 | P1, P3 | A page is written as data and actions: no call of the drawing library, no scrolling, no key loop of its own. A lint check is red for a direct call outside the containers and blocks | lint; the count of section 1 is 0 at the end |
| S2 | P2 | One list container in the whole SDK; the other mechanisms are gone from the tree | grep in lint |
| S3 | P4 | A new key for lists is added in one place and works in the boot menu, the editor, the browser, F5, F8, the core's Home, Library, Settings and every pick list | unit, emulator |
| S4 | P4 | For every list: the selection is never hidden or cut, the longest names, 0, 1 and 256 entries, 480p to 1080p | one bench of the container, run with the data of every page |
| S5 | P1 | Every screen of today is still there and looks and behaves as before, or better by a decision written here | emulator pictures before and after, `ux-review` |
| S6 | P4 | A key answers as fast as today or faster in the longest list | the benches' times; board |
| S7 | P5, P7 | The host links no block it does not use: no media, ROM, save, hotkey or freeze code | symbol check in lint; size before and after |
| S9 | P5 | A core without drives, saves and hotkeys builds without these blocks and starts; the same core with one more menu row gets the block that row needs | build of the example core, link map; emulator |
| S10 | P5 | A menu that needs a block the application does not have is refused by the build, with the name of the row and of the block | unit test of `tools/app_build.py` |
| S11 | P6 | The kernel includes no header of a block, a block only those it names under `needs`, and no block holds a global object with a constructor | lint |
| S12 | P7 | Host and cores run the same loop: a key, a job and a redraw take the same path | unit; emulator |
| S8 | all | Every core of trx64-mc and TRX64 Ultimate builds on the new SDK without a change of its own code, or the change is named in the SDK's notes | their pipelines |

## §3 Decision

- **D1 Inside the SDK, not beside it** (Alex). The containers replace code; nothing is added next to it.
- **D2 The old code goes** (D4 says when). Not finished while one screen still scrolls by itself: a fourth mechanism beside the three would be worse than today.
- **D3 Four containers** (Alex, 2026-12-23: "I think that is enough"): *List* (rows from a source, sections, a detail panel for the selected row, keys and foot, find), *Form* (settings: label and value, choices, text entry), *Dialog* (question,
  message, pick one), *Progress* (one bar or steps, cancel). A page is a container with a title, a data source and actions.
- **D4 The host first, then our cores** (Alex, 2026-12-23: "1. first the host. Then our cores."). In the host the list comes first (boot menu, browser and F5 are little else). The cores follow with their next builds; TRX64 Ultimate and the
  cores of other people when they take the new SDK. D2 holds for each application: the host is finished when no screen of the host scrolls by itself, and the old code leaves the SDK when the last of our cores has moved.

- **D5 Kernel and blocks** (Alex's principle, P5). The placements of the discussion page of 2026-11-22 are the starting point and not binding (Alex, 2026-12-23: they need not be right). They ask only "SDK or library"; what counts now is
  "always there or only when used". It is also point 3 of Alex's target picture of 2026-11-23: TOML B names the SDK parts, the libraries and the sub-apps, "CI builds exactly this app".

Agreed by Alex on 2026-12-23 ("I think it can work like that", translated), after the baseline. Sizes: flash bytes in the VIC-20's application.

| | What |
|---|---|
| **Kernel**, in every application | main loop, service (operations, states, events), pages and drawing, the key table, file access, access path to the core, log |
| **Blocks for host and cores** | menu from TOML (124 KB), loader for sub-apps (68), menu record (68), REST and RPC (64), picture (32), file browser (31), network (30), settings (23) |
| **Blocks only a core uses** | media with F1 Home (37), ROMs (27), hotkeys and USB keyboard (18), saves (7), installing files (6), sound (2), freeze (1), the start of a core |
| **As today** | the 17 libraries; the host's boot menu, install, flash, ESP32 and web page |

  Baseline on one SDK state (0.7.5): host 1,914,168 bytes, VIC-20 1,544,444, TRX64U 2,019,400 (it moved from SDK 0.7.1 without a change). By the symbol graph of the linked images the host carries 334,015 bytes of the SDK it does not reach; the two cores use nearly every
  block, so they hardly shrink (estimate: under 1 %). A core without media, ROMs, saves, hotkeys, sound and freeze would save about 100 KB. When the host gets its menu from TOML it needs the menu engine for real; the lasting gain there is estimated at 200 KB.
  The graph does not see an operation looked up by its name at run time: the build has to check every name of the TOML against the blocks (S10).
  Work goes by the GitNexus graph (who is affected, before a change) beside the symbol graph (what lands in the image).

- **D6 A block registers itself** (proposal), as the libraries do today: its operations, states, settings and pages. The kernel names no block. A block says what it `needs`; the build adds that. `ops_glue.cc` is taken apart along the blocks.
- **D7 One loop** (proposal). `run.cc` is split: the loop goes to the kernel, the start of a core becomes a block. The host's own loop goes.
- **D8 Two sources for one page container** (proposal). What is fixed (settings, menus) is TOML, as in every core; that is how the host gets its F8. What is live (boot menu, files, registry list, a running job) is a function that describes the page from the state,
  the useful part of SwiftUI. Left out: stored closures, tree comparison, two-way bindings, automatic layout.
- **D9 Order** (proposal; D4 holds for the screens): 1. the trees of sdk-foundation and MultiCore are brought together, and the sync no longer copies over newer host code (today it would undo T347 and T348). 2. Kernel and blocks are cut (D5 to D7). The host loses the code it does not use here.
  3. The containers. 4. The host, page by page. 5. Our cores.

- **D10 Three applications prove the cut** (Alex, 2026-12-23, translated: "That hits it .. that is also what I mean by a 'declarative app' that then comes into being at build time. Let us test this with TRX64U, VIC-20 and the host."): TRX64U is the most complicated core
  application, the VIC-20 a normal and less complex one, the host has use cases of its own. The cut of the SDK and the three applications are built in isolation and measured before and after; nothing of it is merged or released before that.
- **D11 TOML B stays as it is** (Alex, 2026-12-23, translated: "changes of the TOML B are not a good idea, so ONLY when it is absolutely necessary, because otherwise it becomes a breaking release of the SDK"). So the build derives the blocks. Read on 2026-12-23: the files say
  enough today. `desc.toml` and `menu.toml` have a table per ability (`[freeze]`, `[[rom]]`, `[mount]`, `[[media]]`, `[hotkeys]`, `[video]`, `[pad]`, `[mouse]`), name their operations with the block in front (`drive.`, `video.`), and TOML B names the libraries and what
  they need. What a core's C++ code calls directly, the linker finds. TRX64U is on SDK 0.7.1 (its `integration`, b5bf18ad).

- **D12 The cut must leave room for keys a person defines, valid at run time** (Alex, 2026-12-23, translated: "the goal still stands that people can define their own keys ... which then have to be valid at RUNTIME"). The feature itself is
  [T192.6](T192.6-bundles-safe-mode.md) (bundles, protected keys, safe mode), not this spec. `desc.toml` is compiled at build time into record 6 of the `.cor`, so it can only bring the defaults. What this spec owes T192.6: one key table for host and cores in the kernel (today two:
  `menukeytab.cc` and `KEYMAP` in `host_core.cc`), pages that know actions and never a key, and a foot made from the table that is in force.

- **D13 A key belongs to the action, not to the menu** (Alex, 2026-12-23, translated: "'Load and Run' is a block of the SDK in the middleware, and it brings its letter to the table, 'R'. But I can say 'no, in this case I want L'"; "I only want it to be encapsulated"). The rules below are
  the proposal made from it; T192.6 brings the person's file and, as an idea of Alex's, an editor on the website that makes it.
  - *Where a letter comes from* (the later one wins): the block that owns the action, the core's TOML, the person's file.
  - *Where it holds* (the inner one wins): the open dialog, the selected row, the page, the tab, the area. A dialog is what RETURN on a row opens (Alex: "either the file browser or a menu to read, load, start and so on"): the menu of a file's actions, or the picker.
  - Every key can be overridden (Alex, 2026-12-23, translated: "but the keys must be overridable"), the ones inside the dialogs too. A block or a core does not put an action on a navigation key (F keys, cursor, RETURN, `<-`, `+`, `-`); the person may.
    Only what T192.6 protects stays: RUN/STOP, Freeze, the reset chord, and C= with S as the way out.
  - The dialogs are the SDK's (`menuctl.cc`), what stands in them comes from the core's TOML. So their keys go into the same table: today the picker's and the text field's do not.
  - The same letter twice in one context: the build refuses it. If it only shows at run time (a sub-app), the later action has no letter and is reached with RETURN. A letter is never guessed from the wording of a row.
  - Today every row names its letter by hand: TRX64U does, no other core has one (counted in the `desc.toml` of the repositories of trx64-mc on 2026-12-23), so "Run PRG" of the VIC-20 has no R. The picker and the text field have key handlers of their own beside the table
    (`menuintent.h`: KS_PICK, KS_ENTRY).

- **D14 All our cores move at once** (Alex, 2026-12-23, translated: "all of ours and those under the org we do directly then, and there you will find the bugs, all of them with me as tester at the board"). When the SDK with the cut is released, every core of ours and of the
  organisation trx64-mc is built on it and tested on the board, instead of waiting for its next build. Cores of other people and TRX64 Ultimate follow when they take the new SDK. Nothing of a core's files has to change for it; the tests of the Amiga repository that read
  moved internals are adapted.

- **D15 The cut is SDK 0.8.0** (Alex, 2026-12-23), not 1.0.0: the loop, the containers and the key table still move internals. Before a 1.0.0 the public part is written down (the TOML formats, the API for libraries and sub-apps, the headers a core may use);
  the ZX Next core used a member of `Engines` that was never named as internal.
- **D16 The Ultimate's REST routes can be left out per core** (#505; Alex, 2026-12-24, translated: "issue, in with it ... and then build it in parallel"), in SDK 0.8.0: a flag in the
  core's record leaves out the Ultimate's REST routes (T268) as a block of the SDK: all of `rest_aliases`, `/v1/version`, `/v1/machine:input`, `/v1/drives`, `/v1/apps...:run`. Default: as
  today. What is off answers 404. `/v1/ui`, `ops`, `state`, `events`, `report`, `info`, `ws` stay, and so do all operations (they are registered elsewhere). Watch: a reset from the
  menu or the RPC must still release a library's keys and joystick lines (T333 D7) when the block is not linked. Tell the TRX64U session the flag's name and the SDK version.

## §4 Out

- Moving abilities into libraries and packing text, fonts and pictures. That is the next step, looked at when this one is done and the size is known (Alex). What was measured on 2026-12-23 for it: the host image is 1,914,020 bytes; packed as a whole
  1,129,331 (LZ4), 1,002,126 (gzip), 719,484 (xz); RAM is not the limit (about 14 MB for program and heap), the slot in the flash is. Rule for later (Alex): "Libs, in the heap. Apps only when there is a UI with a function of its own."
  The host has to start and repair itself without any library.
- A new look. The design stays as it is.

## §5 As built

Nothing yet.
- 2026-12-24, D16 (#505) built: 3be3295b9, 7a96c4cd9, 610115190, merged into `bundle-040`. `no_ultimate_rest = true` in `[core]` of a core's `desc.toml` leaves out the block
  `ultimate_rest`: 25 routes answer 404, the smallest application is 31,400 bytes smaller, `/v1/info` then says `"ultimate_rest":false`. TOML B and the base API did not change.
  New for every core: a reset from the menu, the hotkey or the RPC lets go of the keys and joystick lines REST or a library holds; until now only the REST reset did. Unit tests;
  not run in the emulator or on a board.
