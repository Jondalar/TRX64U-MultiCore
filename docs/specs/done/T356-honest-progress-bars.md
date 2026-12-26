# T356 — A progress bar counts real bytes, never runs backwards, and is not there when nothing can be counted

**Status:** DONE (2026-12-25): released in [MultiCore 0.3.8](https://github.com/Jondalar/TRX64U-MultiCore/releases/tag/v0.3.8) (2026-12-25), board test passed. Before: PROPOSED (2026-12-23).
**Repo:** TRX64U-MultiCore, host application (`host/app/lib`): the start panel and F5. The flow page itself is the SDK's (`app/view/trxview.cc`) and
changes in trx64-mc/sdk-foundation if it cannot leave its bar out yet.
**Number:** T356.
**Origin:** #472 (zdooder, 2026-12-21): the bar of a core start goes from 20 to 40 % twice. Alex, 2026-12-23 (translated): "Since the TLS handling happens
in the FPGA and not in the software, the bar is somehow pointless in what it shows. We need it, but it should show what makes sense." and "Would you make a spec for the bars and tie 472 to it?"
**Depends on:** nothing. T354 (the progress container) takes the rule of D1 over.
**Milestone:** release 0.3.8.

---

## §1 The problem

Read in the code of `integration` (b1e18cba1) on 2026-12-23.

**The start of a core** (`hostui.cc` `start_bar_pct`): the bar is five steps of 20 % each, however long a step takes.

- **P1 It goes back.** The copy to the flash is one step, but `legacy_stage` writes two files in it, the bitstream and the application, and each reports
  0 to 100 %. The bar goes 20 to 40 %, back to 20 %, and to 40 % again (#472).
- **P2 It jumps when there is nothing to do.** A core that lies in the flash already reports the first three steps as done at once. The bar stands at
  60 to 80 % while "Saving the firmware settings" runs, which counts nothing.

**F5, the registries** (`host_core_dl.cc` `overlay`, numbers from `apps/registry/src/regclient.cc`):

- **P3 Reading the registries has no amount to show.** The bar counts the bytes of one index file: 0 while it connects, then up at once, then 0 again for the
  next registry. Since the ECC and AES blocks (T330) the full handshake with github.com takes 1.4 s on the board (T330 §5, S6), so what is left is too short for a percentage.
- **P4 A download is the one case where the bar is right:** 3.3 MB took about 35 s on the board (T330 §5, S6). It must stay as it is, also when it resumes.

## §2 Scenarios

```gherkin
Scenario: a core is copied to the flash
  Given a core that is not in the flash
  When  it is started
  Then  one bar runs from 0 to 100 % over everything that is read and written
  And   no value it shows is smaller than the one before

Scenario: a core that is in the flash already
  When  it is started
  Then  the panel shows the text of the step and no bar and no percentage

Scenario: F5 reads two registries
  Then  the page shows "registry 1 of 2", then "registry 2 of 2", with the registry's name, and no bar

Scenario: F5 downloads a core
  Then  the page shows text while it connects, then the bar by bytes, and after a broken connection it goes on from the bytes it has
```

| # | Solves | Scenario | Test (bench / board step) | Where it runs |
|---|---|---|---|---|
| S1 | P1 | Copy of bitstream and application: the values handed to the bar never fall, the last one is 100 | unit test over the progress calls of `legacy_stage`, a `.cor` and a `.cfw` | `tests/hostapp`, apptests |
| S2 | P2 | Core in the flash: text only, from the check to the restart | ue2emu picture, 480p and 720p | `tests/hostapp/emu_host.sh` |
| S3 | P3 | Two registries: the step and the name, no bar | ue2emu picture | `tests/hostapp/emu_t328.sh` |
| S4 | P4 | Download and resume: the bar by bytes, no bar while it connects | unit test of `hc_dl_view`; ue2emu picture | `tests/hostapp` |
| S5 | P1-P4 | A new core from F5, started twice (copied, then from the flash) | by hand: only the board has the real times | board session |

## §3 Decision

- **D1 The rule.** A bar is shown only while bytes are counted and it takes noticeable time. It never runs backwards. Everything else is a line of text that says what runs.
- **D2 The start.** `legacy_stage` adds up what it has to do before it begins (bytes read from the SD card plus bytes written to the flash drive, both files) and
  reports one running sum. The five equal shares of `start_bar_pct` go. If the application comes from the SD card alone, the sum is that file.
- **D3 No bytes, no bar:** a core in the flash, saving the settings, the hand-over and the restart show their text only.
- **D4 F5, reading:** no bar and no percentage; "registry k of n", the name, and the step as today ("Connecting to ...", "Reading the index of ...").
- **D5 F5, downloading:** the bar by bytes as today; while it connects, text only. A resumed download keeps its bar at the bytes it has.
- **D6 The network interface** (`hostapi_flow_progress`) gets the same numbers as the screen; a step without an amount is told as text.

- **D7 #499, the locked flash (Alex, 2026-12-23, translated: "I do not want #499 so complicated. Can the host not ask: sorry, you have the flash lock on, shall we switch it off once?"; the words: "Sorry, the flash is protected. Deactivate and reboot?").**
  When a host update or the restore of a firmware is started, the host first asks the chip whether it is locked (`flashprot_is_locked`, `flashlock_locked`: the status registers read as `flashlock_apply` sets them). Locked: nothing is downloaded, read or checked; one question on the
  flow page, RETURN yes (the board is power-cycled by the ESP32 control module; when it does not answer, the page says "Switch the power off and on."), <- no (back where the person was). The setting Protect Flash is not touched. The check at the first erase (`flashfw.cc`) stays as the last line.

## §4 Out

- **#496** (the page "Loading the registry app" stays on the screen after F5 is left early) is a fault of when the page is hidden, not of its bar: its own fix, also for 0.3.8.
- The bars of the other flows (update, format, backup and restore, ZIP, conversion, ESP32) were not looked at for this spec. D1 is the rule for them too; they move with T354.

## §5 Decisions taken while building

**#496 (built 2026-12-23).** Cause as read in the code: F5's busy page (the registry app loading, the read, a download) is drawn on the flow page `fm` by `update_download` and was
taken down only there. Keys pressed while the registry app loads are all handled in one pass of the main loop before the next draw (`hostui_run`: up to 24 keys, then one
`apply_updates`), so F7 changed the view and `update_download` was never called again. Fix: `show_view` takes F5's page down for every view but F5 (`dl_flow_down`); the flag
`dl_flow_up` says the page on `fm` is F5's, and `fm_draw` (format, copy, update) and `fm_close` clear it, so F5 never hides another flow's page. Neighbours looked at: the
other panels drawn from a view's update (`pq_update`'s picture question is hidden by its own state, not by a view; the WiFi list and entry, the rename page, the wizard and the
coach are modal loops of their own flow and end with it) - no second case. Test: `tests/hostapp/render/render.cc`, F5 block (every mode, 480p and 720p among them): F5, F1, then
`hostui_test_keys({F5, F7})` (one pass, no draw between) and the flow page must be closed. Red without the fix: `FAIL MODES render.cc:4477 strstr(fp, "|open=0|")` in 6 modes,
"render bench: 3794 checks, 6 failed"; green with it: "render bench: 3794 checks, 0 failed". ue2emu: see below.

**The start (D1-D3, D6), built 2026-12-23.** `host/app/lib/legacy_bar.h` is the bar's arithmetic: four phases in the order `legacy_stage` runs them (read the bitstream, read
the application, write the bitstream, write the application's slot unless it stays on the SD card), the percent is the bytes counted so far over the bytes in all, so it never
falls. `core_progress_t`'s percent is now the place on that one bar; `PROGRESS_NONE` (-1, `coreboot.h`) means the step counts no bytes. `legacy_stage` reports NONE for the wait for
the flash drive, the first abort poll and the whole in-flash path; `host_core.cc` reports the hand-over and the restart as NONE, the "ready" step as 100 after a copy and NONE for a
core that was in the flash; the settings seesaw's lines are NONE. `legacy_restage_app` (the application read again for a hand-over from here) has its own bar over its one file. A
failed write reports 0 to `write_prog`; it is ignored there so that it does not pull the bar back. In `hostui.cc` `start_bar_pct` and its five equal shares are gone: the panel
shows `st_pct` as it is, and `trx_start_bar(p, pct < 0)` (app/view, a property of the existing start panel; the panel opens without a bar) hides the number and the bar. Only the host
uses the start panel; the core application's pictures are not touched. `hostapi_flow_progress` gets the screen's number, and for NONE `(0, 0, text)`: total 0 is "no amount"
in the UI service (`uic_job_step`, `uic_job_end`).

**Weights, decided: equal per byte.** The log lines in the repository (T322 §5.3, T297 D16 start #624/#621): the same bitstream took 1,680 ms and 20,938 ms to write on the board
in two starts (a slot that was reserved already against one that was made), and 6,130 ms to read 1.70 MB. Writing is 0.3 to 12 times the cost of reading the same bytes, so no
fixed ratio is right; the pace of the bar changes between the read and the write, and that is what the board session (S5) is to look at. I have no new log lines from the SD block.
If S5 shows a change of pace that is not acceptable, the weights are the two numbers in `LegacyBar::plan`.

**F5 (D4, D5, D6).** `HcDlView` has `pbar`. `overlay()` shows the bytes line, the percentage and the bar only while a download's file is received (the client's step is
`RCS_FILE` with its host set: "Receiving from ..."): not while it connects, not at "Starting the download", not while a resumed try connects (its text carries the bytes: "Resuming
from N bytes, try k of n"), and the bar comes back at the bytes it has when the try is connected. A read of the registries has no bytes line and no bar; its step line is
"registry k of n: name" when there are several registries (one registry: the line above, "Reading the index of <name>", names it and "registry 1 of 1" would say nothing).
`update_download` hands the flow page `bar = -1` (the page already leaves the bar and its row out for a negative value: no new page kind, no change in app/view for F5) and
fills the lines in order, without a gap for an empty one. The F5 page in the UI service's rows (`bar|...`) keeps its format; with no bar its bytes and percent fields are empty.

**Tests built.** S1: `tests/hostapp/test_legacybar.cc` (unit `test_legacybar`): the calls of `legacy_stage` in its order over a .cor, a .cfw, a core with its application on the
SD card and a small bitstream with a large application: first 0, last 100, never falls, bytes counted = reads + writes. It tests the arithmetic and the phase layout; which phase each
call site passes is by the code (`legacy.cc` cannot be built natively: flash drive, FAT, FreeRTOS), `tests/hostapp/test_hostcore.cc` checks the calls `host_core.cc` makes (`progress 2 100|3 -1|4 -1`
after a copy, `2 -1|3 -1|4 -1` for a core in the flash). S2-S4 in the render bench (`tests/hostapp/render/render.cc`, every mode): the start panel's bar after each report of a copy
(no value below the one before, none shown for NONE, the restart has none), `hc_dl_test_overlay` over the watch states of a read of two registries, a connection, a download that connects,
receives, resumes and goes on. The pictures of the real application are in section "ue2emu" below.

**#499 (built 2026-12-23).** Why the person saw the lock at the end: the only check was the first erase of the write (`flashfw.cc` `erase_sector_at`), after the download (F5), the read and SHA-256 check of the file and both questions of the update. Fix: `UpdateJob::run`
and `RestoreJob::run` ask `env.flash_locked` before they open the file (`UnlockSub`, one page, `host_core_flow.cc`); F5 asks in `act()` before it downloads a host entry with I/RETURN (`HcDlEnv::locked`; the screen starts the job `hc_unlock_job`). U (update all) never
touches the host row (`RegClient::update_all` takes `RCK_CORE` only), so it needs nothing; D on the host row only downloads and writes no flash, so it is not held up. A download of cores is never held up. Other flash writes a person starts: the restore of a firmware writes the same
range 0x000000-0x3FFFFF and had the same fault: fixed with the same block. The format of the flash drive, the copy of a core to the flash drive, the compaction and the registry app write the drive (0x400000 and up), which the lock does not cover; the ESP32's flash is its
own chip behind its own flasher; neither is affected. Tests: `tests/hostapp/test_flashlock.cc` (`flashlock_locked` over the chip model: fresh, locked, another chip), `tests/hostapp/test_hostjobs.cc` (`unlock_tests`: the update job with a locked chip: <- leaves, RETURN sends the
power cycle, a control module that does not answer says to switch off and on; in all three no file is opened and nothing is written; not locked: the file is opened as before), `tests/hostapp/render/render.cc` (F5, I on the host row with the chip locked: the question is up,
no chunk is read, <- leaves; red without the check in `act()`: "FAIL MODES render.cc:4543 dl_chunks == 0" in 6 modes). The picture of the question is from the render bench (a real chip lock cannot be set in ue2emu): `download-locked` in each mode.

Still to settle while building: