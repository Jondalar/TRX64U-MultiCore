# T415 — "SD" stands on the screen only when a card is in

Status: PROPOSED (2027-01-01, asked by Alex). Release 0.4.1 (Alex, 2027-01-01, translated: "Yes, but then properly."): every place at once, host, cores, web page, terminal and manual. Architect: asked.

## 1. Problem

Alex (2027-01-01, translated): "SD may only stand anywhere when an SD card is in." And: "F8: Core program must actually say 'flash' or 'core medium', or not?"

Seen on the Ultimate 64, which has no SD slot; a C64 Ultimate without a card shows the same.

- P1 The chip `SD` in the host's top bar is always drawn (`hc_chips`, `host_core_rows.cc`); only its colour says whether a card is in.
- P2 The cores' panel MEDIA always has a row `SD` (`svclists.cc`). The core's file browser is right already: it shows the media that are there (`filemgr.cc`).
- P3 Help texts, notes and errors name the SD card when none is in.
- P4 `Core program` offers `SD card` and `Flash`. The first value is wrong: the host reads the program from the medium the core lies on, also a USB stick. Progress texts and log lines say "from the SD card" too.

## 2. Scenarios

| # | Solves | Scenario | Proof |
|---|---|---|---|
| S1 | P1, P2 | No card: no chip and no row `SD`, in the host and in a core | emulator picture |
| S2 | P1, P2 | A card is put in or taken out: chip and row come and go | board |
| S3 | P3 | No card, MultiCore folder on a stick: no text names the SD card, except one that says a card is missing which the settings need | emulator, list of texts |
| S4 | P4 | F8 shows `Core program` = `Core medium` or `Flash`; a core on a USB stick starts and the progress text does not say SD card | unit, emulator picture |
| S5 | P4 | A `host.cfg` written by 0.4.0 (`Core program=SD card`) keeps its meaning | unit |

## 3. Decision

- D1 (Alex, 2027-01-01) `SD` stands on the screen only while a card is in.
- D2 (Alex, 2027-01-01, as a question; the code confirms it) The values of `Core program` are `Core medium` and `Flash`.
- D3 (proposal) The name `sd` stays valid for `settings.coreapp` in REST and the terminal, and `SD card` in `host.cfg` is still read.
- D4 (proposal) Where no card is in, texts say `USB stick`; where either would do, `SD card or USB stick` only while a card is in.

## 4. Out

- A mark "this board has no SD slot" in the board table: T410. With D1 the screen needs none; the mark would save the wait for the card.

## 5. Record

Nothing built yet.
