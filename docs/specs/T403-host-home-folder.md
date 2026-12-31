# T403 — The host's File Browser has a home folder as in the cores, and LEFT goes back to the entry one came from, in host and cores

**Status:** BUILT (2026-12-31), board PASS.
**Repo:** TRX64U-MultiCore, host application (SDK foundation first, then the copy), manual.
**Number:** T403.
**Origin:** Alex, 2026-12-31, for the collection ticket #561 (translated): "QoL enhancement ... for the host menu: set a home folder and go there with F3, as in the cores."
**Origin of P6:** Alex, 2026-12-31 (translated): "When I go into a folder and then back with LEFT, I want to be on the entry where I was, not at the top of the list."
**Depends on:** PR #574 (T389 operations, T393 F3), built on top of it.
**Milestone:** 0.4.1.
**Architecture:** FAIL (2026-12-31, small), 9 findings answered in §3; no second full review needed.

Open (one line, as in the TODO table): 0.4.1; board PASS (12-31); open: UX pictures; key O or HOME: Alex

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
| S1 | P1 | F3, in a folder, `Set as home folder` with its key (D1): a note names the folder; it survives a power cycle | unit, ue2emu |
| S2 | P2 | F3 opens in the home folder; `..` leads up to the media as everywhere | unit, ue2emu |
| S3 | P2 | The medium is not there or the folder is gone: F3 opens on the media, without an error, and the setting stays | unit |
| S4 | P3 | On the list of media the home folder is a row after the media; the key there clears it | unit, picture 480p and 1080p |
| S5 | P4 | The page's file browser and an operation can set, clear and use it; the same rules everywhere | unit of the operation |
| S6 | P5 | A core's own home folder stays as it is; no core gets another folder by this change | unit |
| S7 | P2 | F3 used to choose something (a folder for the cores, a file for an entry) opens where it does today | unit |
| S8 | P6 | Host F3: into the 30th folder of a list, LEFT: the cursor is on that folder and the row is visible; the same with RETURN on `..`, over several levels, and from a medium's top to the media | unit, ue2emu |
| S9 | P6 | The same in a core's Library, out of a disk image too (the cursor is on the image) | unit, ue2emu |
| S10 | P6 | The folder is gone meanwhile, or lies behind the end of a cut list: the first row, as today | unit |

## §3 Decision (after the architect's review, 2026-12-31)

- **D1 The key** sets the folder that is **shown**, as in the cores. `M` is Move in the host's F3 and `H` the MultiCore folder, so it is another one: `O`, one constant (the key is asked: `O` or HOME). It is named in the
  foots of the plain list and of the media only.
- **D2 F3 opens in the home folder** when it would open on the media; a folder that is open already in this session wins, as in the cores. No row `Enter home on startup`: with a home folder that is the wish. The rule sits in
  `case HCA_NAV_BROWSE` (`host_core_ui.cc`) alone, so no chooser is touched.
- **D3 Operation `files.set_home`,** `path` optional: missing or empty = the folder shown, `/` = clear. At most 159 characters, longer is refused; the path rules are `webapi_path_ok`. State `files.home`. Board and page call it.
- **D4 The value** is `Home directory` in a section `[File Browser]` of `host.cfg`; no core reads that section, so S6 holds. Seen and cleared on the list of media: a row `[Home]` after the media, the same key there clears it.
  No row in F8: its tab is full (14 rows), one more costs a line of help at 480p.
- **D5 (P6)** The name of the folder that is left is looked up in the list that was just read; no history is kept. In a core a folder that is still loading keeps the name until its list is complete. The cores' folder and
  file selector (`menuctl.cc`) gets the same. No setting for it.
- **D6 (S3)** A network drive that was tried and does not answer is not asked again by F3: the media are shown at once.

## §4 Out

- Several home folders, a home folder per medium.

## §5 While building (2026-12-31)

- Built in the SDK foundation and here: key `O` sets the open folder as the home folder and clears it on the row `[Home]` of the list of media; F3 opens there; stored in `host.cfg`. The web page has `Set as home folder`,
  `Open home folder` and `Clear home folder`; the operation is `files.set_home`. LEFT and `..` return to the entry one came from, in the host and in every core.
- S1 to S10: units pass (`tests/hostapp`, `tests/coreapp`). Open: pictures from the emulator with the UX review, the page's button in a browser, the board. The key (`O` or HOME) is Alex's.
- **Board test, 2026-12-31** (Alex, host 3a095712, cores with SDK 0.11.0, XC7A50T): PASS. The home folder is set with `O`, F3 opens in it after a restart; LEFT returns to the folder one came from, over two levels.
