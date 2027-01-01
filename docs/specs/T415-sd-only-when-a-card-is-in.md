# T415 — "SD" stands on the screen only when a card is in

Status: BUILDING (2027-01-01, asked by Alex). Release 0.4.1 (Alex, 2027-01-01, translated: "Yes, but then properly."): every place at once, host, cores, web page, terminal and manual. Architect 2027-01-01: FAIL for the first text (two premises were wrong), its corrections are worked in here.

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

Nothing built yet.
