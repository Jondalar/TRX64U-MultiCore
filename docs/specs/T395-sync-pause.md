# T395 — HDMI: how long the output stays off when the picture mode changes, as a setting

**Status:** BUILT (2026-12-31): the settings in the host and the cores' reader, SDK and host; board PASS (2026-12-31); no emulator pictures or UX review yet.
**Repo:** this one (host app); trx64-mc/sdk-foundation (`app/video`, `coreapp`, `host/app/lib`), the cores with their next app build. No bitstream.
**Origin:** board test of the T390 host build with a Game Capture between board and screen, Alex, 2026-12-30, translated: "It does no re-sync ... only unplugging and plugging in again helps".
**Asked by:** Alex, 2026-12-30, translated: "Don't we simply want to make it adjustable? Short sync, defined sync with a default, and free choice?"

## §1 The problem

- P1 A change of the picture mode takes about 56 ms, in which no new picture goes out: `cdce_mode.v` waits 10 ms and writes the synthesizer twice (4 ms), then `top.v` holds `gt_rst` for 2^21 clocks of 50 MHz (42 ms). A device that
  looks for the clock less often than that does not see the gap and stays locked to the old mode. Unplugging the cable cures it. That this is the cause is a suspicion from reading the code. It is not even known that the pins
  go silent: `gt_rst` only takes `TXUSERRDY` away from the generated transmitter core, the real reset comes after it and is short, and `TXINHIBIT`, `TXELECIDLE` and `TXPD` are tied to 0. S0 shows it.
- P2 How long a device needs is not known and differs, so a fixed value is a guess for everybody else's device.

- P3 The question `Keep this picture?` waits a fixed time. Behind a capture device whose driver starts anew at a change, the new picture stands on the screen only about 9 s after the question began (Alex's video, 2026-12-30). The host has gone back after 8 s, which is
  the next change, and the person never sees the picture they chose.

## §2 Scenarios

| # | Solves | Scenario | Proof |
|---|---|---|---|
| S0 | P1 | With a pause of 5 s (test build only) and a normal monitor connected directly, the monitor reports that it has no signal. If it does not, the output never goes off and S1 says nothing about the length of the pause | Alex, board |
| S1 | P1 | With the Game Capture connected, ten changes between 1080p50, 1080p60, 720p and 576p in the host menu: the picture comes back each time without touching the cable | Alex, board; the same with `Short` for comparison |
| S2 | P2 | F8 Video, `Sync pause`: `Short`, `0.3 s`, `0.6 s`, `1 s`, `2 s`; the choice is in host.cfg and used at the next change, also after power off and on | unit test of the host's settings; Alex, board |
| S3 | P2 | A host.cfg without the entry behaves as `0.6 s` | unit test |
| S4 | P1 | A mode change in a core (F5 Picture) keeps the output off as long as the host's setting says | unit test of the shared function; Alex, board with one core |
| S5 | - | The 8-second question after a change starts when the picture is up, not during the pause | unit test |
| S6 | - | A request the gateware refuses is reported at once, without the pause | unit test |
| S8 | P3 | F8 Video, `Confirm time`: `8 s`, `12 s`, `20 s`, `30 s`; the question after a change stays up that long, its countdown starts there, also after power off and on; a host.cfg without the entry behaves as `12 s` | unit test of the host's settings; Alex, board, with the Game Capture and OBS at 576p |
| S9 | P3 | A core asks its question (F5 Picture) for as long as the host's setting says, a new core on an old host for 12 s | unit test of the core's reader; Alex, board with one core |
| S7 | - | A terminal and the web page read and set the same setting | the settings operation, as every other row |

## §3 Decision

- **D1** No new gateware. An accepted request on 0x4F00 starts the sequence of P1 again (`mode_req.v`: `take && ok` raises `vm_rst`, also for the same row; `i2c_done` falls and `settle` starts from 0). So the application repeats the
  same request every 30 ms until the chosen time is over, and `gt_rst` stays high. 30 ms lies between the end of the synthesizer's writes (14 ms, so none is cut) and the end of the gap (56 ms). A repeat that comes too
  late gives a short blip, one that comes too early cuts a write; the last request always runs to its end and repairs both.
- **D2** One function in `app/video/videomode.cc` does it, for the host's path (`coreapp/src/hostvideo.cc` `apply`) and the cores' (`video_gw_apply_io`). First request, wait for the answer, return at once if it is refused; then repeat until the time is over; only then the waiting
  that is there today, with its full timeout. `Short` repeats nothing. The core waits with `vTaskDelay` like the host, and throws keys pressed during the pause away before it asks its question. `video_apply_gateware(int, int)` keeps its
  form (the Amiga's tests define it), the time comes through a setter.
- **D3** One setting, in the host: `Sync pause` in host.cfg `[Video]`, a row under the picture mode. Values as in S2, default `0.6 s`. The cores take the host's value and have no row of their own: they read it in
  `read_host_choice` (`coreapp/src/picture.cc`), beside `[Video] Mode`. The list of names and times stands once, in `app/video/videomode`, for both. An old core ignores the entry, a new core on an old host takes 0.6 s. `settings.set` takes it
  by name.
- **D5** The time of the question is a setting too, and the cores inherit both (Alex, 2026-12-30, translated: "Make that adjustable as well. And then the cores inherit all of it from the host."). `Confirm time` in host.cfg `[Video]`, a row
  under `Sync pause`, values as in S8. The default `12 s` is a proposal: 9 s measured plus a margin. It is built as D3 is: the list of names and times once in `app/video/videomode` for both, the cores read it in `read_host_choice` and have no
  row of their own, `settings.set` takes it by name. `HV_CONFIRM_MS` and `PICTURE_CONFIRM_MS` go; the time is taken when the question starts, so a change of the setting does not move a question that is up. A core's service
  question has a clock of its own (`coreapp/src/uiapp.cc`, `timeout_ms = 8000`, default "no"): it takes the same frozen time through a getter, never the seconds left (0 means "for ever" there). No other timer follows the setting.
  Built on T389 and T391: both rows go through `row_set`, `hv_confirm_start` takes the time from the setting. The tab gets 13 rows, so `HC_SET_TAB_ROWS_MAX` goes to 13 (else `Power off` is not drawn); one picture at 480p in the UX check.
  Texts that can print a number take it from the setting; the constant ones in `hostdecl.cc` name no number. A core built before this keeps 8 s, manual chapter 11 says so.
- **D4** First a test build of the host app alone, on the branch `hdmi-sync`. S1 decides: if no value helps, the setting is not built into 0.4.1 and the search goes on. If S0 fails, the cure is gateware: `TXINHIBIT` or `TXELECIDLE` driven while the mode changes, in
  the host and in each core's own copy. `5 s` goes before the release. The branch is not merged for this: it also holds T390's VSync, so `Short` and the other values are compared on the same bitstream.

## §4 Out

- A key that syncs again without a change of the mode.
- Hosts without the request register (0x4F04 does not read 0x48): they keep the old path.

## §5 While building

- 2026-12-30, architect: PASS with notes for the test build of D4, all taken over above. D2 for the cores and the release wait for S0 and S1.
- 2026-12-30, test build of the host app (branch `hdmi-sync`): `tests/hostapp/run_hostvideo.sh` 136 checks, 0 failed (S5, S6 and the length of the pause for every value).
- To decide with Alex before the release: the Amiga's `Frame follow` (its switch does not go through this function), and the longer start of a core whose picture is not 1080p50.
- 2026-12-30, Alex on the board with an old Game Capture HD and `5 s`: the picture comes back by itself ("The pause does help, before I had to restart OBS to see a picture again", translated). It then came in the wrong
  size: the capture's own macOS driver measures the format only when it starts (repository `elgato-gchd`, changed the same day, not proven yet). S0 (a monitor connected directly) is still open.
- 2026-12-30, Alex: "with the capture devices there is a lag in the app, so it would be better to wait 10 or 12 seconds instead of 8" (translated). The question `Keep this picture?` waits 12 s: `HV_CONFIRM_MS` in the host (in the test
  build), and for the release also `PICTURE_CONFIRM_MS` in the cores, the texts of the host and the manual (3.6.2, 8.4, 11, 15, 16).
- 2026-12-30, the capture driver, measured without OBS: 576p, 720p and 1080p of the host are recorded. Its own faults were the format measured only at the start, 576p refused because of a wrong rate, and the OBS player kept over
  the change; all three are changed in `elgato-gchd`. 1080p to 720p and back then followed by themselves (Alex); 576p in OBS is not proven yet.
- 2026-12-30, Alex's video of 576p with four versions of the capture driver: the picture on the screen stands still in all four, also with the driver as it is. The screen goes black only when the driver starts or stops. So the repeated
  loss of the picture at 576p with OBS open was the host's question running out after 8 s, before the picture stood (P3). D5 replaces the fixed 12 s.
- 2026-12-30, two videos of Alex compared, OBS open, the same capture device. Commodore firmware 1.2.1, 1080p to 576p: screen black 1.3 s, picture 3.5 s, black 5.2 s while the capture driver starts anew, steady after 10 s. This host, 1080p to 720p:
  black 6.2 s, picture 3.7 s, black 5 s, steady after 15 s. The host had `Sync pause=5 s`, the test value, in host.cfg: that is the whole difference. The Commodore firmware asks no question, so nothing goes back there.
- Open, before any default is fixed: the pause was found to help while the capture driver still had its fault. With the changed driver `Short` has to be tried again; if it works, `Short` may be the better default.
- 2026-12-30, architect on D5: PASS with notes, taken over above. Manual places that name the seconds: 3.6.2, 4.4.3, 8.1 (the two rows), 8.4.8 and its note, 11, 15 (two), 16; also `docs/generic-app-requirements.md` R61. Not checked: whether a core's menu
  rebuild at 576p uses up part of the time, as the host's did (T391); S9 on the board shows it.
- 2026-12-31, the test build with `0.6 s` works on the Elgato HD60+ (T390 S3), so the default stays. The setting and `Confirm time` are built for SDK 0.11.0 now, so that the cores inherit them with this round. Decided while building, not by
  Alex: the Amiga's `Frame follow` switch has no pause, as today and as in the build the tester confirmed; a core that starts with another picture uses the same pause.
- 2026-12-31, built (SDK and host). Decided while building, for Alex to see:
  - `5 s` is gone and the default is `0.6 s` (D4: the test value goes before the release; a tester's capture device works with `0.6 s`). An old `Sync pause=5 s` in host.cfg counts as unknown and gives the default.
  - The Amiga's `Frame follow` switch gets no pause, as before: a tester confirmed the picture that way. A core that starts in another mode than the host's uses the same pause, through the same function.
  - `settings.set` takes `settings.syncpause` and `settings.confirmtime` with the names of S2 and S8.
  - F8 tab `Host menu` has 16 rows now (the LED rows of T385 came after D3 was written): `HC_SET_TAB_ROWS_MAX` is 16, not 13.
  - At 480p the sixteen rows left no room for the help text (measured in the render bench): tab 1 is drawn there without the Board box (FPGA and flash identifiers, T53 D4). This takes something away that 480p shows today. Other modes keep the box.
  - The cores drop the keys through `CoreIo::keys_drop`, only after a change that had a pause.
- Evidence: `tests/hostapp/run_hostvideo.sh` (S4, S5, S6, S8), `tests/hostapp/run_hostcfg.sh` (S2, S3, S8: saved, read back, defaults), `tests/coreapp` units `gwstatus` (S4, S6) and `picture` (S4, S9), the render unit
  `test_hostops` (S7). S0, S1 and the board steps of S2, S4, S8 and S9 are open. The manual's figure 8-1 does not show the two new rows yet.
- **Board test, 2026-12-31** (Alex, host 3a095712, cores with SDK 0.11.0, XC7A50T, with the Game Capture connected): PASS. The picture comes back at each mode change without touching the cable; `Confirm time` 20 s counts down from 20 in the host and in a core.
