# T403 — The host's File Browser has a home folder and F3 opens there, as in the cores

**Status:** PROPOSED (2026-12-31).
**Repo:** TRX64U-MultiCore, host application (SDK foundation first, then the copy), manual.
**Number:** T403.
**Origin:** Alex, 2026-12-31, for the collection ticket #561 (translated): "QoL enhancement ... for the host menu: set a home folder and go there with F3, as in the cores."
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

## §3 Decision (proposed)

- **D1** The words, the key and the order are the cores': `Set as home folder` (M), `Home directory`, `Enter home on startup`, the row on the media level.
- **D2** `Enter home on startup` is `Yes` in the host when a home folder is set: that is the wish. No home folder: F3 as today.
- **D3** One operation for it in the host's list (`OPS[]`, `DESC[]`), named as in the cores (`files.set_home`); board and page call it.
- **D4** The value is kept in `host.cfg`; `/Flash` is no home folder.

## §4 Out

- Several home folders, a home folder per medium.
