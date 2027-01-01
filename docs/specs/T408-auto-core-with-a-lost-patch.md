# T408 — The auto core starts directly although its patch is gone, and C= stops every automatic start (#585)

Status: PROPOSED, being built | 2027-01-01 | asked for by Alex ("schreib ihm das, dass wir das fixen auch, aber er das mit dem Patch mal testen soll"), reported by dabbler77 | repairs T271 D20

## 1. Problem

An entry's auto config can name a patch (`.txp`). When the host cannot resolve it at power-on (file gone, or made for another bitstream), `direct_phase` sets `in.ask` (`host/app/lib/hostui.cc`, `!hc_txp_defcfg(direct_cfg) || ...`).
The start then goes the way of the ESP32 question: the whole menu comes up, no question is asked, and the core starts plain about 4 s later, at every power-on. T271 D20 made this for a card that is not mounted yet; it also hits a patch that is gone for good.
On that way nothing looks at C= between the end of the key window (about 2.2 s) and the start (about 6.2 s).

Read in the reporter's log: seven starts with `decision: Auto core: ESP32 question due`, a start with an empty config, `C=: never seen`. The same code is in 0.3.0, so it is neither new in 0.4.0 nor a matter of the 100T. Not known: why that patch cannot be used.

## 2. Scenarios

| # | Scenario | Expected | Proof |
|---|---|---|---|
| S1 | The auto config names a patch whose file is gone; nothing pressed | Direct start, plain; the start log names the patch and says that it was not used | unit, emulator |
| S2 | As S1, the patch is there but made for another bitstream | As S1 | unit |
| S3 | The patch's medium is not mounted yet | As today: the menu comes up and starts the core | unit |
| S4 | The patch is there, its ESP32 question is due | As today: the menu asks | unit, emulator |
| S5 | S3 or S4, C= or fire pressed or held while the menu comes up | The menu stays, nothing starts, a note says so | unit, emulator |
| S6 | C= held from power-on | The menu, as today | emulator |

## 3. Decision

- D1 `in.ask` only when the patch resolves and its question is due, or when the medium that holds the patches does not answer yet. A patch that is not there or does not fit while the medium answers: the core starts directly without it, as the start from the menu does today. The setting is not removed.
- D2 The keys are sampled while the menu comes up as well, and the automatic start from the menu looks at C= and fire just before it starts.
- D3 The bug report prints the auto config of an entry, and the config list shows `A` on `No config` when an auto config is set, so that a lost patch can be found and taken out.

## 4. Out

Nothing changes for a start by hand, and no patch setting is removed by the host itself.

## 5. Result

Built 2027-01-01 in the joined 0.4.1 tree (foundation 1d8400b6, 5a4fa637). The review of the joined tree found two faults in it, repaired the same day (foundation f8e6c521):

- The patch was looked for once, before the key window. A card that came up after that made a good patch look lost, and the core started without it. It is looked for again just before the decision.
- On a board without an SD card the host waited for one and took the long way through the menu at every start. The card now has the 2 s it has elsewhere.

Units pass. S1, S4, S5 and S6 pass in the emulator (`tests/hostapp/emu_t271_auto.sh`, f9150f682, 480p). The late card is not proven anywhere: the emulator cannot mount an SD card after the start. Open: the board, and the answer of the reporter whether the patch was the cause.

**Board test, 2027-01-01 (Alex, host c50c1185, XC7A50T): PASS.** An auto config whose patch file was deleted: the core starts directly, without the menu. Not proven: a card that mounts late.
