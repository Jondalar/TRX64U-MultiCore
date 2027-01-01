# T391 — The small faults of 0.4.1 in the host menu, F5 and the installer are gone

**Status:** BUILDING (2026-12-30): D1 and D4-D9 built (§5); open: the question of D3, S6, the emulator and board scenarios.
**Repo:** three places.
- trx64-mc/sdk-foundation, copied here with the next sync: `coreapp/`, `app/`, `host/app/lib/` (D1, the board's part of D5) and the installer in `vendor/gideon/software/` (D8, D9).
- TRX64U-MultiCore: `apps/registry/` (D6, D7), the web page `host/web/` (D5), the tests, the lint check, the manual, and the installer's change as a patch file in `tools/patches/gideon-app/`.
- trx64-mc/gameboy: D4.
**Number:** T391.
**Origin:** Alex, 2026-12-30: issue #565 (576p) and the collection #561.
**Depends on:** T389 (one interface) merged first. The functions named here are the same there; in `hostui.cc` the lines are shifted. Line numbers below are those of `integration` before T389.
**Milestone:** M3, release 0.4.1.
**Architecture:** open.

---

## §1 The problem

**P1 (#565) 576p: a black screen, then the old picture comes back.** The question "Keep this picture?" is drawn after its 8 seconds are over.
- `hv_user_set()` starts the time at the switch (`coreapp/src/hostvideo.cc:250`).
- 576p has another canvas (720 x 540). `canvas_apply()` (`host/app/lib/hostui.cc:2766`) deletes the whole menu and builds it again in one call. No key and no timer runs in that time.
- It builds three things: the shell (header, rail, foot), then through `show_view()` the whole settings area, then through `pq_update()` the whole start area. The question is one single step of the start area.
- The log of the report (XC7A100T, 0.4.0): settings 5275 ms, start panels 2380 ms, "key to screen 10830 ms". Worked out from it: the question was drawn about 2.5 s after the time was over, and was removed at once. The way back built the settings again (4270 ms), so the screen was black for about 6.8 s more.
- The question needs only the shell and its own step.

The settings take 4 to 5 s because the area holds five pages in about 50 steps, and all are built although only `Picture` is seen.

v0.3.10 has the same code in this path and the same 8 s, so the fault is older than 0.4.0. The report that 0.3.10 worked came from another board (XC7A50T).

**P2 (#561) A key was handled only after 7 seconds.** T358 has the cause already: the key waited for the SHA-256 of the core that was just being added. The check of the flash drive ran at the same time by chance.

**P3 (#561) The edges of the menu are cut off on one screen.** All four sides are cut. The menu fills the whole picture (960 x 540 twice is 1920 x 1080, `app/video/trxcanvas.h`), so a screen that enlarges the picture (overscan) cuts every side. This fits, but reading the code cannot prove it.

**P4 (#561) `Cores and ROMs` shows `no ROMs` for the GBA core.** The host shows what the core declares (`host/app/lib/host_core_cm.cc`, `need == 0`). The core's `cores/gba/app/desc.toml` has no `[[rom]]`, but its code refuses a cartridge without `roms/gba_bios.bin` (16384 bytes, `lib/gba.cc`, `bios_load`). The host is right, the declaration is missing.

**P5 (#561) The page's F5 offers a host that is not newer as `Host update`, `Install`.** `host/web/pages.js:4` turns the mark `host` into `Host update` always. The board looks at the flag `RCF_HOST_NEWER` (`host_core_dl.cc`, help text). The page gets the flag (value 4 in `flags`) and does not use it. The board does not refuse it either: its help says that only D (download) does something on such a row, but RETURN and I in `act()` (`host_core_dl.cc:418`) and the operation `cores.install` (`hc_dl_install_start()`) install it.

**P6 (#561) F5 hides an installed test entry when `Show test entries` is off.** `RegClient::refresh()` (`apps/registry/src/regclient.cc:1822`) skips every test entry before it looks whether it is installed. A core that has a source record then comes back through `list_loose()` as a row that no registry lists: it can be removed, but gets no update. A core without a record, and a patch, have no row at all.

**P7 (#561) F5 builds the name of a medium with `%.*s`** (`regclient.cc:2549`). The board's `printf` does not know it and prints foreign memory. `tools/check_board_printf.py` looks for exactly this, but its list `DIRS` does not have `apps`.

**P8 (#561) A new installation names the FPGA nowhere.** `ask()` (`update_u2p/update_trx.cc:401`) gives the right end of the hint row to `F1 back` when the questions can go back, and the summary passes no name either. The hint row is 40 characters: both do not fit.

**P9 (#561) The installer does not know its own new file name.** `is_update_name()` (`update_trx.cc:2236`) knows `trx64host_update`, `trx64_update` and `trxbk`, not `TRX64-MC-Install`. The package that runs is found by its content; another version's installer beside it would be taken for a firmware to copy.

The Lynx points of #561 are not here.

## §2 Scenarios

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P1 | The time is counted from the moment the question stands: a slow build does not use it up; without an answer the old picture comes back after 8 s | `tests/hostapp/test_hostvideo.cc`: the clock moves 11 s between the switch and the start of the time, 8 s are left | unit |
| S2 | P1 | F8, Picture, 1080p to 576p: the question is drawn before the settings page is built, then the page appears behind it and the question has 8 s again; RETURN keeps the mode | emulator: order of the log lines, a picture before and one after the page | emulator |
| S3 | P1 | The same without a key: 1080p comes back with the Picture page and its note; no question is left on the screen | emulator, same run | emulator |
| S4 | P1 | A key pressed before the question is drawn does not answer it; a key pressed while the page is built behind the question does | emulator, same run | emulator |
| S5 | P1 | On an XC7A100T the question can be read and answered at 576p | the reporter of #565, with the log | board |
| S6 | P4 | `gba.cor` without the file shows the missing `gba_bios.bin`, with it "ok" | `Cores and ROMs` with the new `.cor` | emulator |
| S7 | P5 | A host that is not newer: RETURN and I on the board, `Install` of the page and `cores.install` are all refused with the same words, nothing is downloaded; D downloads it. The page shows `Not newer` and `Download only`. A newer host installs as today | `tests/hostapp/test_regclient.cc` (`rc_row_act`), `test_hostapi.cc` (`cores.install`), `tests/hostweb/check_f5.js` with a second host row in `mock_host.py` | unit, page test |
| S8 | P6 | `Show test entries` off: an installed test core with and without a record and an installed patch have their row with update and removal; one that is not installed has none; a core without a record whose id a shown row has already gets no second row | `tests/hostapp/test_regclient.cc` (the block S27-S30 and A6, whose expected row changes) | unit |
| S9 | P7 | The medium of a patch row is `SD` or `Usb0` | `test_regclient.cc`, and `check_board_printf.py` over `apps` | unit, lint |
| S10 | P8 | The summary of a new installation names the FPGA | page dump `tests/updater/pages_dump.cc`, picture from the installer run | emulator |
| S11 | P9 | A `TRX64-MC-Install` file of another version beside the package is not copied as a firmware | installer run with a second file in the bundle | emulator |

P2 and P3 have no scenario: nothing is built for them (D2, D3).

## §3 The decision

**D1 (P1) The question first, and its time starts when it is on the screen.** Made in sdk-foundation, `coreapp/src/hostvideo.{h,cc}` and `host/app/lib/hostui.cc`.
1. New `hv_confirm_start()`: while a change is pending, 8 s from now. The time set at the switch stays, for a question that is never drawn.
2. The question's box gets a build area of its own, so `pq_update()` builds one step and not the start area.
3. Only `picture_set()` changes its order, when the change waits for a key:
   1. build the shell for the new canvas, without `show_view()`;
   2. build the box of the question;
   3. throw away the keys that wait. This is required: any key except LEFT means "keep", so an early key would answer a question nobody has seen;
   4. `hv_confirm_start()`, then draw the question. In this order, because the box prints `hv_seconds_left()`;
   5. `show_view(cur_view())` builds the page behind it, in one go as today;
   6. `hv_confirm_start()` again, because no key was read while the page was built. Keys pressed in that time count now.
4. `hv_confirm_start()` is never called from `pq_update()`: that runs every second and the time would never end.

Everyone else who comes through `canvas_apply()` keeps today's order.

What to expect, from the times in the log (worked out, not measured): the question after about 3 s instead of 10.8 s. It stands at 8 for about 5 s while the page is built, then counts down. Without an answer the old picture comes back about 16 s after the switch.

The way back (`picture_event()`) stays as it is: shell and page are built, then drawn, about 6.8 s black on the large canvas. Nothing is lost in that time, no question waits. It gets no start area either way.

**D2 (P2) No change.** The line in #561 is ticked off with the reference to T358.

**D3 (P3) Ask first, build nothing yet.** (Replaced by T416, 2027-01-01.) The person is asked for the mode in use and to set the screen to "Just Scan", "1:1" or "Screen fit". If the edges are there then, it is the screen, and the manual gets one sentence. If not, it gets a ticket of its own with the bug report.

**D4 (P4)** trx64-mc/gameboy: `[[rom]]` in `cores/gba/app/desc.toml` with the name `gba_bios.bin`, size 16384, required. The core goes on loading the file itself; whether the row also needs a `put_op` is for whoever builds that core to check against `tools/descrec.py`. It reaches people with the core's next release, not with the host.

**D5 (P5) A host that is not newer is not installed, on no way.** `rc_row_act()` (`host/app/lib/regrow.h`) is the one place that says so: it answers empty instead of `install` for such a row.
- `act()` with `what` = 1 and `hc_dl_install_start()` ask it and refuse with the words `Not newer than the host that runs. D downloads it.` That covers RETURN and I on the board, the page and `cores.install`. `hc_dl_install_start()` refuses before it asks about the write lock or starts the job.
- D (download only) stays. Whoever wants the older host downloads it and starts the `.txu` in F3.
- The JSON of the row gets the mark `not newer` or `host update` from the board (`host_core_dl.cc`); `pages.js` shows it and drops its own word. In `regView` such a row gets the button `Download only`, which today only cores have.
The board's part is made in sdk-foundation, the page here.

**D6 (P6)** Made here, `apps/registry/src/regclient.cc`. `refresh()` builds the row of a test entry as any other. With the option off, a second pass drops it unless the core or patch is installed:
- with a source record: the row stays when the record names this registry;
- without a source record: the row stays only if no other shown row has that id. Else a core that another registry lists normally would get a second row.
`list_loose()` asks whether a row with that id is shown, not whether an entry exists. Hidden entries stay as they are. Manual 6.2.6 and 8.17.2 follow in the same change.

**D7 (P7)** Made here. The name is copied by length, as `regclient.cc` does in its other place. `apps` goes into `DIRS` of `tools/check_board_printf.py`.

**D8 (P8)** The summary of a new installation gets the line `Board  XC7A50T` (or `XC7A100T`) in row 5, which is empty today. Made in sdk-foundation, `update_trx.cc` and `trxtexts.h`; the same change is kept in TRX64U-MultiCore as the next patch in `tools/patches/gideon-app/`. The picture of the page is looked at: the block then touches the line below it.

**D9 (P9)** `TRX64-MC-Install` is added to `is_update_name()`, in the same change and patch.

## §4 Out
- The Lynx points of #561: the Lynx core's own repository.
- Building the settings area page by page, or the page in the background: `build_pass()` builds the areas in their fixed order, and the next draw of the settings builds the rest at once, so every path would need a guard. D1 makes the wait harmless.
- Measuring the widths of the setting names once per canvas: a guess at about one second, not measured.
- The core application has the same question with a time of its own that also starts at the switch (`coreapp/src/picture.cc:730`, `:1031`). It exists today and is not touched; no fault is reported there.
- A setting for the size of the menu picture (overscan): only if D3 shows that the screen cannot do it.

## §5 Decisions taken while building
- Built (2026-12-30), sdk-foundation and here on `host-faults-041`: D1, D5, D6, D7, D8, D9. D2: nothing to build. D3 (asking the reporter) and D4 (trx64-mc/gameboy) are open, so S6 is open too.
- D1: the box's area is `A_ASK`. Built before the start panels, those reorder the overlay's children as for every late panel; the coach's box joined that order. The log lines of S2: `[host] picture question drawn`, `[host] page behind the question built`.
- D5: since T389 the dispatcher's tests are `tests/hostapp/test_hostops.cc`, so the proof of `cores.install` is there and not in `test_hostapi.cc`. `Download only` stands in the row's action column and in the details.
- D5: the page's package `webui_pkg.inc` lies in `host/app/lib/`, a synced directory: built here, committed in sdk-foundation, synced back.
- Units run on the Mac (2026-12-30): test_hostvideo 105/0 (S1); test_regclient 546/0 (S7 row, S8, S9); test_hostops 213/0 (S7 operation); check_board_printf ok (S9); pages_dump 0 FAIL (S10, not the installer run); render bench 4294/0.
- Not run: `tests/hostweb/check_f5.js` in a browser (S7 page); every emulator and board scenario (S2-S6, S10, S11).

- D4 built (2026-12-30) in trx64-mc/gameboy, branch `fleet-gba` (`b04c298`), not pushed; it goes out with the core's next SDK. For Alex to see: the row needs a `put_op`, so the base hands the BIOS to the core (`gba.put_bios`) and the core no longer
  reads the file itself. **Changed behaviour:** without the BIOS the core waits on the screen `ROM files` at its start; before, the menu opened and a cartridge was refused. Lint and the app build are green; S6 needs the new `.cor`.

## §6 Questions for Alex
None. All points are repairs.
