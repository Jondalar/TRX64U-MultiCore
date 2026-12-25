# T360 · Host web UI

[Spec](../specs/T360-host-web-ui.md) · [Issue 507](https://github.com/Jondalar/TRX64U-MultiCore/issues/507) · [CSS](prototype/style.css) · [Interaction reference](prototype/app.js)

Alex chose **01 · List**. Start in the boot menu. Select a row to inspect the machine, use Start to run it and switch to Edit Menu to change it. Keep the same entry selected. On a phone, tap the machine to expand its details above the list.

## Run locally

From the repository root run `python3 -m http.server 4189 --bind 127.0.0.1 --directory docs/host-web-ui/prototype` and open [the preview](http://127.0.0.1:4189/). No build or board required. Reset demo clears browser changes. Use sample files only. Dropped files stay in memory until reload. No firmware, credentials, real boot list or ROM images are included.

| Screen | Interaction | Phone | Tablet | Desktop |
|---|---|---|---|---|
| F1 Boot Menu | Inspect registry and ROM details, start with Auto | [390](pictures/F1-390.png) | [820](pictures/F1-820.png) | [1440](pictures/F1-1440.png) |
| Start with | Use a config once | [390](pictures/start-390.png) | [820](pictures/start-820.png) | [1440](pictures/start-1440.png) |
| F3 Files | Browse sample drives, drop files | [390](pictures/F3-390.png) | [820](pictures/F3-820.png) | [1440](pictures/F3-1440.png) |
| F5 Download | Inspect before installing | [390](pictures/F5-390.png) | [820](pictures/F5-820.png) | [1440](pictures/F5-1440.png) |
| F7 Edit Menu | Drag, rename, choose default, manage configs | [390](pictures/F7-390.png) | [820](pictures/F7-820.png) | [1440](pictures/F7-1440.png) |
| Config editor | Edit base settings or a named config | [390](pictures/settings-390.png) | [820](pictures/settings-820.png) | [1440](pictures/settings-1440.png) |
| F8 System | Preview settings, export demo state | [390](pictures/F8-390.png) | [820](pictures/F8-820.png) | [1440](pictures/F8-1440.png) |

Append `?state=offline`, `?state=token`, `?state=empty` or `?state=media` to preview [connection loss](pictures/offline.png), [missing access](pictures/token.png), [empty menu](pictures/empty.png) or [removed storage](pictures/media.png).

## Visual contract

Use the CSS variables in style.css. Background #080b13, panel #0e1321, rules #253047, cyan for information, violet for selection and primary actions, green for ready, coral for destructive actions. Keep a text label with every state. Use Sixtyfour only for TRX64, system sans for actions and monospace for metadata. Desktop uses an 1180 px frame, 24 px gap and 315 px inspector. Collapse the inspector at 980 px and trim secondary columns at 620 px. Keep controls reachable by touch and keyboard.

## Part B · needed from the host

Start with T200 P1/P2. Use T192 hello, grant, state, intent and WebSocket events per [§3.3](../specs/T360-host-web-ui.md). Map host actions to controls. Never ship the demo state manager as the authority. Check host/app/lib/hostdecl.cc and uicore/uic.h before extending the contract.

- Stable entry IDs and revisioned move before/after for a single write per drop. A file can have several entries.
- Installed package identity, source record, icon, version and registry metadata for provenance. A matching filename alone proves nothing.
- Per-medium ROM path, requirements and scan results for the selected core, including alternate sets and optional files.
- Base settings, saved config contents, media slots and validated save operations. Preserve fields the client cannot edit.
- Paged directory listing, search and file transfer progress for large folders. Expose actual volumes including network drives.
- Job, question and reconnect events so another client or the board can complete an action. Show the running core while the host is away.

The fixture uses sample entries, a subset of public registry metadata and RGB565 icons from TRX64 core packages (T114), plus ROM rules and representative settings decoded with tools/descrec.py. The font subset is from Sixtyfour under the [SIL OFL](prototype/Sixtyfour-OFL.txt). The demo uses filename keys and simulated readiness. It omits live scans, full file operations, real grants, hardware updates and core communication. See T360 §2 for hardware acceptance.

**Smoke test.** On Amiga 1200 use F7 to save an auto config. Switch to F1 and start with No config. Return and start normally. The saved config must still apply. In F7 move a row, reload, then confirm the order and default. In F5 inspect ROM requirements before installing a core.

## Running core · Amiga 1200 design study

Select **Start** on the Amiga 1200. F1 shows the session, F3 mounts sample media and F5 edits machine settings. Reset applies pending changes. F7 previews app information. F8 returns to the host. Session edits never change a saved host config. All other machines retain the short launch simulation.

| View | Phone | Tablet | Desktop |
|---|---|---|---|
| Home | [390](pictures/core-F1-390.png) | [820](pictures/core-F1-820.png) | [1440](pictures/core-F1-1440.png) |
| Machine | [390](pictures/core-F5-390.png) | [820](pictures/core-F5-820.png) | [1440](pictures/core-F5-1440.png) |

[core-ui.toml](core-ui.toml) proposes presentation hints and mock media. [export-core.py](export-core.py) reads these alongside the existing [Amiga 1200 descriptor](https://github.com/trx64-mc/amiga/blob/0a571b6/cores/amiga1200/app/desc.toml) (GPL-3.0, trx64-mc/amiga). It extracts the machine identity, slot extensions, reset label and setting choices into [core.json](prototype/data/core.json). The checked-in fixture runs without Python. To regenerate from this directory with Python 3.11 or newer:

```sh
python3 export-core.py /path/to/amiga/cores/amiga1200/app/desc.toml
```

[core.js](prototype/core.js) renders this example in the same shell as the host. The five screen layouts and interactions live in JavaScript. Only grouping, page labels, summary fields and example state are presentation data. For an SDK implementation use stable IDs for bindings, runtime state for visible drives and available Kickstarts, and advertised actions for mount, reset and return. The example uses simulated slots, a single reset action and a fixed library. It neither contacts a running core nor adds an SDK dependency to T360.
