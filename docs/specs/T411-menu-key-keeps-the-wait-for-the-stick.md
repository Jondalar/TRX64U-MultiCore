# T411 — C= at power-on no longer ends the wait for the settings stick (#578)

Status: BUILDING (architect: PASS with four changes, worked in) | 2027-01-01 | asked for by Alex for 0.4.1 | host app only, no new bitstream

## 1. Problem

With the MultiCore folder on a USB stick the host waits up to 15 s for it at power-on (T358 D13). `StickWaitUi::tick()` (`host/app/lib/hostapp.cc`) ends that wait as soon as C= or fire on port 1 was seen once, and the keys are latched from
the first sample of the start (`menukeys.h`). So a person who holds C= to get the menu instead of the auto core always gets it without the settings: the picture mode is the default, and nothing is read again later.
The reporter's log: C= down at the first sample, decision at 1,810 ms, `MultiCore folder: medium missing`; the stick is there at 4,630 ms. Result: 1920x1080 instead of the saved 576p.

## 2. Scenarios

- S1 Settings on a stick, auto core set, C= held from power-on, the stick comes after seconds: the wait goes on, then the menu comes with the saved settings and picture mode; the core does not start. Proof: unit test, board.
- S2 As S1 with fire on port 1. Proof: unit test.
- S3 As S1, the key is let go and pressed again during the wait: the menu comes at once, with the notice if the stick is not there yet. Proof: unit test, emulator, board (hold the second press for half a second).
- S4 No stick, key held all the time: the menu comes after 15 s at most, with the notice. Proof: unit test, emulator (`tests/hostapp/emu_t358.sh` scenario G, which demands the old behaviour today), board.
- S5 No key: as today, the auto core starts once the stick is there. Proof: unit test.
- S6 Nothing held at the start, the key is pressed once during the wait: the menu is noted, the rows say so, the wait goes on. A second press ends it. Proof: unit test, emulator picture.
- S7 Settings on the card: no change, there is no such wait. Settings in the flash and only the MultiCore folder on the stick: the wait runs, and the first press ends it as today, with today's rows. Proof: unit tests.

## 3. Decision

- D1 (Alex, 2027-01-01, "ja" to the proposal) C= means "the menu instead of the auto core" and is remembered. It does not end the wait for the stick. Letting go and pressing again ends it. Without a stick the limit of 15 s stays. This holds when the settings lie on the stick (`setloc_medium() != SETM_FLASH`); with the settings in the flash the key costs nothing, so the first press ends the wait as today.
- D2 Fire on port 1 does the same as C=: the two are one key to the host at this point.
- D3 The wait tells a new press from a held key by the level, not by the latch: the key has to be seen up for two samples in a row after the first press, then down again. The latch stays as it is, the decision after the wait reads it. One sample per `tick()` counts (100 ms apart); the sample in `begin()` only sets "noted".
  New: `menukeys_down()`, C= or fire in the last sample. The state machine is pure code in `host/app/lib/directboot.{h,cc}`; `StickWaitUi` only calls it. `setloc.h` and `SetWaitUi` keep their code (SDK), only stale comments change.
- D4 The second row of the countdown says what the key does now. Before a press: `C= or fire: menu, no auto start`. After it: `Menu comes next. C= again: do not wait`. At most 40 characters each. The row is drawn again when the state changes, not only with the second.
- D5 `STARTLOG` (console) at each press. In `startlog.txt` one line by `startrec_event` after `startrec_decide` (which empties the record): how long the wait was, whether the menu key was noted, what ended it (stick, key, limit).
- D6 Manual 8.19.2 says the same.

## 4. Out

- A copy of the picture mode in the flash (the reporter's second idea): a second place for one setting.
- Reading the settings again once the menu is up: T358 S8 tells the person to restart, unchanged.
- The wait for the auto core's own medium (`directboot_look()`): a key ends it as today, the settings are read by then.

## 5. Built

2027-01-01: branch `t411-menu-key`, commit 9b634c676 (joined with the 0.4.1 tree, foundation f8e6c521). RISC-V build green. Units: `test_directboot`, `test_startfile`, `test_setloc`, 0 failed.

| Scenario | Evidence | Open |
|---|---|---|
| S1 | unit: held, stick at 4,600 ms, menu by C= | board |
| S2 | unit, fire | - |
| S3 | unit; emulator G2: ended at 3,955 ms by the second press | board |
| S4 | unit; emulator G: 15,155 ms, then the notice | board |
| S5, S7 | unit | - |
| S6 | unit; both rows read from the emulator's text screen | picture: the emulator draws the box of the countdown without letters |

The joined tree (f9150f682): all scenarios of `emu_t358.sh` pass in the emulator. Not checked: the line in `startlog.txt` of a real start, the look of the two rows on a screen.

**Board test, 2027-01-01 (host c50c1185, XC7A50T): not done.** Alex keeps no MultiCore folder on a stick; S4 on a real board is for the reporter of #578.

## Release (Alex, 2027-01-02)

"If the USB tests bring later repairs or follow-up faults, those go into 0.4.2" (translated). So 0.4.1 does not wait for the answers of #575 and #578.
