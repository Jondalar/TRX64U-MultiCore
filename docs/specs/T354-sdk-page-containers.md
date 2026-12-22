# T354 — A screen is data and actions: list, form, dialog and progress are containers of the SDK, and every screen of the host and the cores uses them

**Status:** PROPOSED (2026-12-23). The design of section 3 is discussed with Alex before anything is built.
**Repo:** trx64-mc/sdk-foundation (`app/view`, `coreapp/src`); the host's screens in TRX64U-MultiCore (`host/app/lib`) move with it.
**Number:** T354.
**Origin:** Alex, 2026-12-23 (translated), after the host's 52 KB of free room: "not something beside the SDK again. ... The point is, is this really an abstracted SDK with good classes and containers? Or lots of screens in different variants and
much redundancy." After the answer of section 1: "Yes. That is the spec. And then in the next step we look again whether it pays to work more with libs and so on. Text and so on we can also encode with RLE." Issue #495.
**Depends on:** nothing. T352 (its page in F8) and the applications of #404 are better built on it.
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
  - **P5 The host carries the core's menu.** It runs the core application's main loop (`run.cc`), which pulls in the core's menu, media, start, picture and hotkeys: an estimated 120 to 150 KB of 1.9 MB the host never uses (by function names,
    not by a map file). The host's slot in the flash is 1,966,068 bytes, 52,084 are free (T352 section 5).

## §2 Scenarios

| # | Solves | Scenario | Test |
|---|---|---|---|
| S1 | P1, P3 | A page is written as data and actions: no call of the drawing library, no scrolling, no key loop of its own. A lint check is red for a direct call outside the containers and blocks | lint; the count of section 1 is 0 at the end |
| S2 | P2 | One list container in the whole SDK; the other mechanisms are gone from the tree | grep in lint |
| S3 | P4 | A new key for lists is added in one place and works in the boot menu, the editor, the browser, F5, F8, the core's Home, Library, Settings and every pick list | unit, emulator |
| S4 | P4 | For every list: the selection is never hidden or cut, the longest names, 0, 1 and 256 entries, 480p to 1080p | one bench of the container, run with the data of every page |
| S5 | P1 | Every screen of today is still there and looks and behaves as before, or better by a decision written here | emulator pictures before and after, `ux-review` |
| S6 | P4 | A key answers as fast as today or faster in the longest list | the benches' times; board |
| S7 | P5 | The host links no menu, media, start or hotkey code of a core | symbol check in lint; size before and after |
| S8 | all | Every core of trx64-mc and TRX64 Ultimate builds on the new SDK without a change of its own code, or the change is named in the SDK's notes | their pipelines |

## §3 Decision

- **D1 Inside the SDK, not beside it** (Alex). The containers replace code; nothing is added next to it.
- **D2 The old code goes** (D4 says when). Not finished while one screen still scrolls by itself: a fourth mechanism beside the three would be worse than today.
- **D3 Four containers** (Alex, 2026-12-23: "I think that is enough"): *List* (rows from a source, sections, a detail panel for the selected row, keys and foot, find), *Form* (settings: label and value, choices, text entry), *Dialog* (question,
  message, pick one), *Progress* (one bar or steps, cancel). A page is a container with a title, a data source and actions.
- **D4 The host first, then our cores** (Alex, 2026-12-23: "1. first the host. Then our cores."). In the host the list comes first (boot menu, browser and F5 are little else). The cores follow with their next builds; TRX64 Ultimate and the
  cores of other people when they take the new SDK. D2 holds for each application: the host is finished when no screen of the host scrolls by itself, and the old code leaves the SDK when the last of our cores has moved.

To be discussed:

- **How the main loop is split** into the part everybody needs and the part of a core (P5).

## §4 Out

- Moving abilities into libraries and packing text, fonts and pictures. That is the next step, looked at when this one is done and the size is known (Alex). What was measured on 2026-12-23 for it: the host image is 1,914,020 bytes; packed as a whole
  1,129,331 (LZ4), 1,002,126 (gzip), 719,484 (xz); RAM is not the limit (about 14 MB for program and heap), the slot in the flash is. Rule for later (Alex): "Libs, in the heap. Apps only when there is a UI with a function of its own."
  The host has to start and repair itself without any library.
- A new look. The design stays as it is.

## §5 As built

Nothing yet.
