# T415 — "SD" stands on the screen only when a card is in

Status: BUILT (2027-01-01, asked by Alex; reviewed; merged 2027-01-02 with #591; board: S4 passes). Release 0.4.1 (Alex, 2027-01-01, translated: "Yes, but then properly."): every place at once, host, cores, web page, terminal and manual. Architect 2027-01-01: FAIL for the first text (two premises were wrong), its corrections are worked in here.

## 1. Problem

Alex (2027-01-01, translated): "SD may only stand anywhere when an SD card is in." And: "F8: Core program must actually say 'flash' or 'core medium', or not?"

Seen on the Ultimate 64, which has no SD slot; a C64 Ultimate without a card shows the same.

- P1 The root of the file system names `SD` always: `SdCardManager::init` adds the entry once, card or not (`host-app/software/io/sd_card/sdcard_manager.cc`). Everything that reads that listing shows a card that is not there: the chip in the host's top bar, F3, the web page, FTP,
  the cores' Library and top bar, the bug report. A core without a chosen folder even takes the absent `/SD` as the place for a new file (`ctx_target_path`, `libsvc.cc`).
- P2 The panels have a row with the state `media.sd`: the default one (`svclists.cc`), the host's (`panels.toml`) and the own panels of seven cores.
- P3 Help texts, notes and errors name the SD card when none is in.
- P4 `Core program` offers `SD card` and `Flash`. The first value is wrong: the host reads the program from the medium the core lies on, also a USB stick. Progress texts and log lines say "from the SD card" too.

## 2. Scenarios

| # | Solves | Scenario | Proof |
|---|---|---|---|
| S1 | P1, P2 | No card: no `SD` in the chip, F3, the web page's F3, the core's Library, the panels, the terminal's drives and over FTP | unit, emulator picture |
| S2 | P1 | A card is put in or taken out: the drive comes and goes | unit with the real card manager (`test_sdmgr.cc`) |
| S3 | P3 | No text names the SD card except those of D4 | list of texts |
| S4 | P4 | F8 shows `Core medium` or `Flash`, on the board, the web page and in the terminal, and changes both ways | unit, emulator picture, web page |
| S5 | P4 | A `host.cfg` with `Core program=SD card` keeps its meaning, also after going back to 0.4.0 | unit |
| S6 | P1 | A blank card, and a card that does not answer, are still listed; a blank one can be formatted | unit |
| S7 | P1 | Only a stick is in and no folder is chosen: a core's new file goes onto the stick | unit |

## 3. Decision

- D1 (Alex: the rule; the way is the architect's) `SD` stands on the screen only while a card is in. The card manager hides the drive `SD` from the root listing while the slot is empty; chip, file browser, Library, lists, web page and FTP follow from that one place. USB stays as it is.
- D2 `panels_list` leaves out a row whose state is `media.sd` when it has no value, for host and cores. The state counts, not the label: on the ZX Spectrum Next `SD` is a slot of the machine. No core has to change its TOML.
- D3 (Alex) The values of `Core program` are `Core medium` and `Flash`, everywhere. `settings.coreapp` takes `medium` and `flash`; `sd` and `SD card` still work. `host.cfg` keeps the stored word `SD card`, so an update and the way back both work.
- D4 Texts do not depend on what is in: they say "card or stick" or name no medium. Exceptions: a text about a card that is in, or that the settings name and that is missing; the bug report file (`SD card: absent`); the ZX Spectrum Next's own SD card.

## 4. Out

- A mark "this board has no SD slot" in the board table: T410. It would save the wait for the card and the word "card" on such a board.
- Released cores show the old texts and the row until they are built with the next SDK. Texts in core-c128 and core-sinclair change with their next release.

## 5. Record

Built 2027-01-01 on `t415-sd-only-with-card`: sdk-foundation `9cafb8d7` (taken over with `tools/foundation_sync.py`) and this repository.

**Way.** `SdCardManager::follow` sets the hidden bit of the root entry `SD` from the state and the card detect: hidden in `no_media`, and in `unknown` while no card is
detected; it runs before the first poll, before every event and on every poll. `FileManager::walk_directory(all)` keeps the bit in the root (the listing of all files
showed it otherwise); hidden files of a card are listed as before. `panels_list` leaves out a row of the state `media.sd` without a value. Opening `/SD/...` does not read
the root listing; `medium_wait` lists `/SD` itself, and the waits of T404, T408 and T411 go by the drive and volume, not by the root: none needed a change.
Found while building: the host drew the chip `SD` greyed without a card (`hc_chips`), and it is now drawn only with one; the installer's `Test install` text said `USB/SD`.

| # | Evidence |
|---|---|
| S1 | `test_ftpvfs` (FTP and the all-files listing, host copy), `test_panels389`, `test_sdmgr`; `emu_t415.py` at 1080p60: `drives ['Flash', 'USB0']`, no panel row, F3 without `SD`, no chip. The core's Library and the terminal read the same listing: no picture, no own run |
| S2 | `test_sdmgr` (the real manager): in, out, and the state of the entry when the event arrives |
| S3 | the list below |
| S4 | `test_hostops` (key and call), `render` (keys), `emu_t415.py`: `Core medium` > `Flash` > `Core medium`, and the item the web page's select reads (`choices` `Core medium`, `Flash`, its value one of them). The page in a browser and the terminal were not run |
| S5 | `test_hostcfg` (`Core program=SD card` stays the stored word), `test_hostops` (`sd`, `SD card`, `medium`) |
| S6 | `test_sdmgr`: a card that does not answer stays listed. A blank card is a card in the state ready: listed; its format was not run |
| S7 | `test_svc324`: a root without `SD`, no chosen folder: the new file is on the stick |

**After the reviews (2027-01-01).** Code: NO-GO for one fault, repaired: with the card hidden, `ctx_target_path` took whatever stood first in the root, which could be a network drive or the RAM disk `Temp` (files gone at
power-off). It now takes the card, else the first stick that can be listed, else another drive of the root, never the flash or `Temp`. The panel row of the card asks the card's volume (a card of several partitions had
no row) and says `in` for a card with no room to tell. The three patch files of `host-app/patches` are made again. UX: FAIL for two texts that said "the card" (`wizard.cc`, `txp.cc`), repaired, with the texts of a patch without a place.

**Texts (S3).** What still names the SD card: `setloc.h` (the medium the settings name), the backup of the flash (`flashhealth_board.cc`, the medium that is in), the move of the
settings and the update's question (a card that is in), the recovery block's medium (`host_core_flow_guard.cc`), the bug report file (`SD card: present/absent` and the SD
counters), the installer's row of a card that is in, driver names and log lines, the recovery program's serial console, the ZX Spectrum Next's own card, and the word stored in `host.cfg`.
A patch without a place says what to do: `The patch needs a MultiCore folder. Make one in F8.`

**Manual.** Changed where it quotes or describes a screen (02, 03, 04, 05, 06, 08, 10, 11, 15). Pictures of an earlier build: `host-browser-media`, `host-menu-empty`,
`core-library`, F8 tab 1; none was drawn anew.

**Checks.** `ci/lint.sh host`, `check_d24`, `check_board_printf`, `check_one_interface`, `check_menuctl_gate`, `check_web_pkg`, `check_todo`, `regabi.py --check`: 0.
`tools/dev.sh riscv` on the builder: 0. `tools/dev.sh test` (hostapp, hostapp_render, view, coreapp, coreapp_render): first run red in `panels389` (the test did not
compile), `rpt_ok` (old words) and `render_main` (the longer help text did not fit tab 1 at 480p; shortened); the rerun of the red suites: 0.
After the installer texts: hostapp and hostapp_render once more: 0. The installer itself is built by the pipeline only: not compiled here.

**Open.** core-c128 and core-sinclair texts (§4); released cores (§4); board: a start without a card.
