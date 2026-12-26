# T360 — The host has a web UI of its own, in the design of trx64.org

**Status:** DESIGN SELECTED (2026-12-25).
**Repo:** TRX64U-MultiCore: the design and prototype in `docs/host-web-ui/` (part A), the page's files and the host's routes in `host/` (part B).
**Number:** T360 (registry: `TODO.md`).
**Origin:** Alex, 2026-12-25 (translated): "Host web UI (not such a copy of Gideon's)", and: "Codex made the design of the website, so let it do the
base design of the UI too." Ticket #507.
**Depends on:** T192 (the UI service: state, intents, token), T200 P1 and P2 (host routes and the first token). Release 0.4.0.
**Milestone:** M3.

List design selected (Alex). Part A reference available. Part B starts with T200 P1/P2.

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
| S9 | P4 | Without a token nothing changes on the board; the token is granted with a yes at the board. | T200 S1, S2 |
| S10 | P1 | Keyboard only, and a screen reader: every action can be reached and has a name; contrast at least 4.5:1. | check of the prototype |

## §3 Decision

- **D1 (Alex, 2026-12-25):** a design of its own, not in the manner of the Ultimate firmware's page. Codex makes the base design, as it made trx64.org.
- **D2:** two parts. **A** is a design and a clickable prototype with made-up data, in the browser of a PC. **B** is the wiring, the
  delivery and the access on the board. Alex selected direction 01, List. Keep the table and selection inspector. On narrow screens the inspector expands above the rows.
- **D13 (Alex, 2026-12-25): board and page are one operation with two displays** (translated): "The displays must be in sync." What a person does in the browser happens on the
  board's screen and the other way round.
- **D14 (Alex, 2026-12-25)** (translated): "The layovers / canvas submenus too, please." Every overlay and submenu of the board (search, WiFi, Ethernet, Cores and ROMs, Setup,
  picture, network drives, configs, questions) is in the page and in sync; nothing says "Open on the board".
- **D15 (Alex, 2026-12-25)** (translated): "Take the token per core out! With the next host and the SDK changes, please. It is annoying to death." One access for the whole board: a
  browser or a script that was let in once is let in by the host and by every core. The cores take the host's token (settings block, `API_TOKEN`), no core makes one of its own, and the
  old `ui.token` files in the core folders are not read any more. In force for a core once it is built with the SDK that has it. Replaces "one token per app" of T192 (D4).
- **D16 (Alex, 2026-12-25)** (translated): "Always only 1 web UI connection, please." One page is connected at a time. How (coordinator): the newest takes over, so a forgotten tab locks nobody
  out; the page before says "open on another device" and offers "Use it here". The connection limits of the board stay.
- **D3 (proposed):** the page is a client of the UI service that the host already has (T192). It holds no logic of its own about what is
  allowed: it shows the items and offers the actions that the state names. So a new row in the host shows on the page without a change there.

### 3.1 The brief for part A (Codex)

[Design handoff](../host-web-ui/README.md) · [Layout](../host-web-ui/prototype/index.html) · [CSS](../host-web-ui/prototype/style.css) · [Interactions](../host-web-ui/prototype/app.js)

**D4 (Alex).** F1 runs machines. F7 edits the menu and configs. Keep the selection across both screens.
Use the same entry identity for keyboard, pointer and touch. Search filters the list without changing its order.
A launch with a one-time config, including explicit No config, must leave the saved auto config unchanged.

**D5 (Alex).** Reorder in F7 by dragging a handle or using Up and Down. Show the insertion edge locally.
On drop send one move relative to an entry, with the observed list revision. The host checks both entries
and the revision before saving. A stale list requires a refresh. Cancel, Escape and a drop outside the list
leave the menu unchanged. The default and configs follow the entry. This operation is a part B requirement.
The existing host actions move one row at a time.

**D6 (Alex).** F7 edits core settings and named configs. Offer create, rename, delete, set or clear auto
and Save/Cancel. Respect chapter 4.11 limits and chapter 11.1.13 media semantics. Preserve mounts, unknown
fields and hidden settings when saving. Respect descriptor types, choices, reset timing and runtime conditions.
If a value depends on a running core, explain why editing is unavailable. The host validates every change.

**D7 (Alex).** F1 details and F5 inspection show registry, maintainer, registry version, state, package size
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

- `GET /v1/ui/hello`, `POST /v1/ui/grant`, `GET /v1/ui/state`, `POST /v1/ui/intent`, WebSocket `/v1/ui/ws` with events (`note`, `resync`). The contract is
  `uicore/uic.h` (version `UIC_CONTRACT`), what the host offers is `host/app/lib/hostdecl.cc`, the background is
  `docs/specs/done/T192.1-ui-core-framework.md` and `T192.2-host-app-on-core.md`.
- Intents: `select`, `activate`, `set`, `key`, `back`, `open`, `answer`, `cancel`, `op`, `text`.
- Part A does not talk to a board. Where the state lacks something the design needs (sizes, icons, upload, download of a file, search), Codex lists it in the README as
  "needed from the host", one line each with the reason. That list is the input of part B.

### 3.4 Part B (ours, after the choice)

1. T200 P1 and P2 first: no change without a token, the first token only with a yes at the board.
2. The files are a package of their own (as `registry.u2a`), not part of the host application: the application's slot in the flash is nearly full
   (89 KB left on the XC7A100T). Served packed, with a version in the name, so that the browser keeps them.
3. What the design needs from the host, from the list of part A.
4. The old page of T106 stays as the fallback when the package is missing.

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
