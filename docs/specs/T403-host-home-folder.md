# T403 — The host's File Browser has a home folder as in the cores, and LEFT goes back to the entry one came from, in host and cores

**Status:** PROPOSED (2026-12-31).
**Repo:** TRX64U-MultiCore, host application (SDK foundation first, then the copy), manual.
**Number:** T403.
**Origin:** Alex, 2026-12-31, for the collection ticket #561 (translated): "QoL enhancement ... for the host menu: set a home folder and go there with F3, as in the cores."
**Origin of P6:** Alex, 2026-12-31 (translated): "When I go into a folder and then back with LEFT, I want to be on the entry where I was, not at the top of the list."
**Depends on:** PR #574 (T389 operations, T393 F3), built on top of it.
**Milestone:** 0.4.1.
**Architecture:** open.

Open (one line, as in the TODO table): 0.4.1; architect, then build on top of #574

---

## §1 The problem

- **Who:** everybody whose games or files lie some folders deep.
- **Today:** the host's F3 opens on the list of media. The cores have `Set as home folder` (key M in the Library's actions), the settings `Home directory` and `Enter home on startup`, and the home folder as a row
  after the media (T180 D10; `coreapp/src/home.cc`, `filemgr.cc`, `libfiles.cc` `files.set_home`). The host has none of it.

Parts: P1 set it; P2 F3 opens there; P3 see and clear it; P4 the web page and every other client (T389); P5 what the cores take from the host's settings.
P6 one level up (LEFT or `..`) puts the cursor on the first row: `hc_browse_up` (`host/app/lib/host_core_nav.cc:412`) and `FileMgr::parent_dir` (`coreapp/src/filemgr.cc:327`) set it to 0.

## §2 Scenarios

| # | Part | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | F3, in a folder, `Set as home folder` with the key of the cores (M): a note names the folder; it survives a power cycle | unit, ue2emu |
| S2 | P2 | F3 opens in the home folder; `..` leads up to the media as everywhere | unit, ue2emu |
| S3 | P2 | The medium is not there or the folder is gone: F3 opens on the media, without an error, and the setting stays | unit |
| S4 | P3 | On the list of media the home folder is a row after the media; F8 shows it and can clear it | unit, picture 480p and 1080p |
| S5 | P4 | The page's file browser and an operation can set, clear and use it; the same rules everywhere | unit of the operation |
| S6 | P5 | A core's own home folder stays as it is; no core gets another folder by this change | unit |
| S7 | P2 | F3 used to choose something (a folder for the cores, a file for an entry) opens where it does today | unit |
| S8 | P6 | Host F3: into the 30th folder of a list, LEFT: the cursor is on that folder and the row is visible; the same with RETURN on `..`, over several levels, and from a medium's top to the media | unit, ue2emu |
| S9 | P6 | The same in a core's Library, out of a disk image too (the cursor is on the image) | unit, ue2emu |
| S10 | P6 | The folder is gone meanwhile, or lies behind the end of a cut list: the first row, as today | unit |

## §3 Decision (proposed)

- **D1** The words, the key and the order are the cores': `Set as home folder` (M), `Home directory`, `Enter home on startup`, the row on the media level.
- **D2** `Enter home on startup` is `Yes` in the host when a home folder is set: that is the wish. No home folder: F3 as today.
- **D3** One operation for it in the host's list (`OPS[]`, `DESC[]`), named as in the cores (`files.set_home`); board and page call it.
- **D4** The value is kept in `host.cfg`; `/Flash` is no home folder.
- **D5 (P6)** The name of the folder that is left is looked up in the list that was just read; no history is kept, so it holds over any number of levels and after a start in the home folder. No setting for it.

## §4 Out

- Several home folders, a home folder per medium.
