# T372: the boot menu opens on the core started last, and SHIFT R checks all cores that are not ready

**Status:** DONE (2026-12-30): host 0.4.0, board PASS, #510 and #380 closed. The state before the release is in §5.
**Repo:** TRX64U-MultiCore: host application, one line of the web page.
**Number:** T372 (registry: `TODO.md`).
**Origin:** #510 (host 0.4.0) and #380 (tester dabbler77: "Can we have a \"Check all\" option").
**Depends on:** T290 (the record of the core started last), T360 (board and page are one operation).
**Milestone:** M3.

## §1 The problem

- **P1.** The menu opens on the default entry. With many cores the person walks back to the core they use, after each start. The host already keeps the core started last (`boot.state`).
- **P2.** From far down the list there is no way to the first entry but page by page.
- **P3.** After an update or a copy every entry has to be checked with R, one by one.

## §2 Scenarios

| # | Solves | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | A core was started: the next menu has the cursor on it and shows its row, also far down the list | `test_hostcore`, emulator |
| S2 | P1 | That entry is gone: the first entry. No core was started yet: the default entry, as before | `test_hostcore` |
| S3 | P1 | What starts at a power-on is unchanged for Auto, Last and Menu | `test_hostcore` boot_behaviour |
| S4 | P2 | CLR/HOME, with or without SHIFT, and Home on a USB keyboard go to entry 1; Home on the page does the same | `test_listpage`, emulator |
| S5 | P3 | SHIFT R in the boot menu: each entry that is not green is checked as R does, a green one is not read; a changed file that is complete is ready again; the menu is saved once | `test_txp_host` |
| S6 | P3 | The end page says how many are ready and names every other core with its reason; the list scrolls | `test_txp_host`, emulator at 480p and 720p |
| S7 | P3 | <- or Cancel on the page stops it, also inside a large file; what was checked counts | emulator |

## §3 Decision

- **D1 (ticket #510):** "When the boot menu opens, at power-on or after coming back from a core, the cursor stands on that entry and the list is scrolled to it. If the entry is gone, the cursor
  stands on the first one." "CLR/HOME moves the cursor to entry 1. On a USB keyboard this is the Home key." "What starts by itself does not change". No jump by first letter: letters are actions.
- **D2 (accepted by the coordinator as built, 2026-12-27):** the saved picture of the menu (T146) is shown only when its cursor is on the right row (the row is part of its key). A start after another core shows the logo instead.
  Changed 2026-12-27 (T358 D18): every start shows the logo since T331, and this key made the host write the picture again after each change of core. It is not written any more.
- **D3 (ticket #380):** one row in F8, "Revalidate all registered cores". Name, accepted as built: `Check all cores`, on tab 1 below `Cores and ROMs`.
- **D5 (Alex, 2026-12-28), replaces D3's row.** (Translated) "Do that in F1 with SHIFT+R" and "in #380 ONLY cores that are not green are validated, not all". Green is the state `ES_OK` (`ready`, `hash ok`, `backup`, `foreign`).
  My reading: the row in F8 goes (one place per action); with every entry green the note says so and no page opens; the web page has a button in F1 while an entry is not green.
- **D4 (accepted by the coordinator as built, 2026-12-27):** the menu is written once at the end, and only when an entry changed (the flash is spared, T358).

## §4 Out

CLR/HOME in the other lists: the ticket names the boot menu only.

## §5 Built

- 2026-12-26: `hc_nav_sel_home` (`host_core_nav.cc`), intent `list.first`, `host_core_flow_check.cc` (the job and `HcLines`, a page of lines that scrolls), rows and declarations, the page's Home
  key. The full menu (256 entries) no longer refuses R for an entry it already holds. Syntax checked on the Mac; units, RISC-V build and emulator are open.
- 2026-12-27, test round, first half: the branch builds for the board; `test_hostcore` and `test_txp_host` pass. `tests/hostapp/emu_host040.py` (the walk of T372, T373, T374 and T358 part B, board and page):
  S1, S2, S4, S5 and S7 pass at 480p and 720p, S6 but for the scrolling. Found and changed: the reasons on the end page were cut at 480p, a long line now goes on in the next one.
- 2026-12-27, second half: the end page is whole at 480p and 720p, on the board and on the page (S6), the page's buttons scroll it. Tab 1 has 12 rows at every mode, each label inside its box
  (`tests/hostapp/render`: row pitch 20 px at 480p, 23 px at 1080p).
- 2026-12-28 (D5): intent `entry.check_all` on `R` (the C64 keyboard's SHIFT R), `CheckAllJob` takes the entries that are not `ES_OK` when it begins, the row and `set.checkall` are gone. A row that was never on the screen gets its state first (stat and header), and every checked row its new state at the end: the emulator walk had shown them checked again each time.

**Board (Alex, 2026-12-29, build d60dcb1a): PASS.** D5, SHIFT R checks only what is not green, also stopped on the way.
