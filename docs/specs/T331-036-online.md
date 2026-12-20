# T331 — 0.3.6: the host gets every core from the registry quickly, and the 0.3.5 board findings are fixed

**Status:** IN PROGRESS (2026-12-20).
**Repo:** TRX64U-MultiCore — the host app (`host/app/`), the registry app (`apps/registry/`, `vendor/mbedtls/`), the host's gateware
(T330), the core app's base (`coreapp/src/`).
**Number:** T331.
**Origin:** Alex, 2026-12-20 (translated): "Create issues and then build, today we push 0.3.6 through, because then MC is finally
"online" and can be decoupled." Before that: "Ok, do all 3 please" (the three handshake levers of #437) and "Yes, that makes sense"
(drop the read-back, #444).
**Depends on:** T284 (the flat host, in integration), T330 (the crypto blocks), T239.4.2 (the registry client).
**Milestone:** release 0.3.6.

---

## §1 The problem

Since T284 and T329 a core comes from the registry (F5 Download), not from the package. On the board (2026-12-20, host `49d76c58`)
one core install takes over a minute: Defender 0.3.3 (3,120,481 bytes) spent about 15 s connecting to github.com, about 35 s on the
bytes and 25 s and more at "100 %". The 0.3.5 board test (2026-12-19) left four more findings.

- **P1 The handshake (#437).** Each github.com connection is a full TLS 1.3 handshake of ~10.7 s (ue2emu): ~8.7 s for three ECDSA
  checks (P-256, P-384), ~2 s for the P-256 key exchange; github.com refuses a kept session. Three levers: (1) mbedTLS's ECC window and
  fixed-point tables (`mbedtls_config.h:54-60` are set for small memory), (2) one connection per F5 visit (#447), (3) the ECC block
  (T330 D6, #446).
- **P2 The read-back (#444).** After the last byte `fetch()` reads the whole file back from the medium and hashes it again in
  software; the box stands at 100 % meanwhile.
- **P3 The progress box (#435).** The F5 box is a hand-made `trx_box` over the list; the list shows around it.
- **P4 The Ethernet panel (#434).** LEFT closes the F8 Ethernet panel only at the next key.
- **P5 NTP (#436).** F8 has no row to switch NTP off; T239.4.2 S5 cannot be tested.
- **P6 The splash (#441).** The host app shows no MultiCore splash at start.
- **P7 The restore box (#395).** The core app's boot screen builds the "Loading" box anew on every progress step (flicker).
- **P8 The DFX cores (#317, #318, #319).** atari800, apple2 and ddt_novic are large cores in their own repositories with releases in
  the registry (T329); their code left this tree with T284. Open: the install from F5 on the board.

## §2 Scenarios

| # | Part | Scenario | Proof |
|---|---|---|---|
| S1 | P1 (1) | The github.com handshake takes less time with the new ECC settings; the registry app's heap still suffices | ue2emu, the time and the heap peak, before and after |
| S2 | P1 (2) | Two downloads in one F5 visit: the second makes no new github.com handshake; a closed connection is opened anew | unit test; ue2emu log |
| S3 | P1 (3) | The handshake runs through the ECC block (T330 S-rows of D6) | T330 bench and unit; board: F5 list and an install |
| S4 | P2 | A download is checked by its stream's SHA-256 only; S17 of T239.4.2 stays green | unit test; board stopwatch: no wait at 100 % |
| S5 | P3 | The F5 progress box lies on the page's solid background, the list is hidden | ue2emu picture, ux-review PASS |
| S6 | P4 | LEFT closes the Ethernet panel at once | ue2emu |
| S7 | P5 | F8 has an NTP on/off row; it is saved in the network settings | ue2emu; board: T239.4.2 S5 |
| S8 | P6 | The splash shows at the host's start | ue2emu picture, ux-review PASS |
| S9 | P7 | A restore's progress changes the box's text only; the box is built once | unit or ue2emu |
| S10 | P8 | atari800, apple2 and ddt_novic install from F5 and start | board (T329 S7) |

## §3 Decisions

- **D1 (Alex, 2026-12-20).** All three levers of P1: "Ok, do all 3 please". P2: "Yes, that makes sense". The whole of 0.3.6 today:
  "Create issues and then build, today we push 0.3.6 through".
- **D2 (2026-12-20).** P6: the splash is the picture of #441, shown from the host app's start until its menu is ready, at least 2 s;
  a key ends it early.

## §4 Out

- The SHA-256 block (T330 D4, the second block) is not one of the three levers; it stays in D4's list after ECC.

## §5 Built

- **P3 / S5 (#435).** F5's progress is the SDK's flow page now, the one the format page draws: `update_download` fills a `TrxFlowData` (title, the step of
  the download, bytes and percent, the step count, bar) and draws it on `fm` (`host/app/lib/hostui.cc:1685-1710`); the hand-made `trx_box` and its
  five labels are gone. `fm` moved up to the F5 declarations (`hostui.cc:1576`). The bench's box hooks read the `box` member of `fm` (`hostui.cc:5480`, `:6347`).
  Pictures (menu simulator, 1080p and 480p): `f5_busy_1080.png`, `f5_busy_480.png` in the coordinator's scratchpad `t331ui/`: the list is hidden,
  the box centred on the solid page. ue2emu picture and ux-review: coordinator.
- **P4 / S6 (#434).** Cause: the redraw of a key is decided by `g_changed` and a fingerprint that does not hold the page flags `wm_mode` / `em_mode`
  (`host_core_ui.cc:199`). The WiFi page's close runs inside `settings_key`, which sets `g_changed` after it (`:627-629`); the Ethernet page's close
  ran from its own case of the key switch (`:1512`), where nothing set it, so the closed page stayed on the screen until the next key. Fix:
  `hc_ui_eth_key` sets `g_changed` when it closes the page (`host_core_ui.cc:755`). The key table is unchanged: in both pages ESC and BREAK (the C64's
  left-arrow key, "<-" in the key line) are BACK, LEFT / RIGHT change the row's value (`host_core.cc:110-115`). The headless simulator draws a frame at the
  end of every key, so it cannot show the missing redraw; the evidence is the code path above. ue2emu check: coordinator.
- **P5 / S7 (#436).** F8 tab 2 has the row "NTP" (on / off) after "FTP service": kind `SK_NTP` (`host_core_rows.h:161`, row on the tab `host_core_rows.cc:947`,
  value and help `:1099-1105`, toggle state `:1202`), LEFT / RIGHT / RETURN flip it (`host_core_ui.cc:392`), a REST `set` takes on / off (`host_core_model.cc:392`;
  declared as `set.ntp` / `settings.ntp`, `hostdecl.cc`). It is bound to Gideon's `CFG_NETWORK_NTP_EN` ("SNTP Enable") in the Network Settings store, the store
  the FTP switch writes: `ntp_state_set` sets the item, writes the store (host.cfg) and effectuates it, so the SNTP client follows at once
  (`host/app/lib/ntpstate.h`, `ntpstate_board.cc`, both in the library `flash` of `host/app/sdk.toml` as `ftpstate_board.cc`). The bench's stand-ins:
  `tests/hostapp/host_rig.h`, `hostcore_stubs.cc`; the golden `render/golden/hostrows.txt` has the new row. Run once: `test_hostapi` (2446 checks) and
  `test_hostcore` (1896) pass. Pictures: `ntp_tab2_on.png`, `ntp_tab2_off.png`, `ntp_tab2_480p.png`. Board: T239.4.2 S5.
- **P6 / S8 (#441, D2).** The splash is the picture of issue #441 (960x540, `host/app/splash/splash.png`), shown first at the host app's start and held until
  the menu is built and at least `SPLASH_MS` = 2000 ms since it came up; a key ends the wait and is not passed on (`host/app/lib/hostui.cc:215-228` state,
  `:4905-4941` `snap_poll_keys` / `splash_show` / `splash_hold`, `:5110-5118` shown in `startup()`, `:5166-5168` held before the first menu frame). It is in the
  format the host already has for pictures, the saved menu's (menusnap.cc: RGB565, RLE, header with length and CRC, key 0), put on the layer as that one is
  (`ms_load` into layer buffer 1, `trx_lv_show_picture`), so no PNG decoder is added. `host/app/splash/make_splash.py` makes `host/app/lib/hostsplash.h` from the
  PNG with the app's own `ms_encode` and checks the round trip (`--check` is the staleness test). Size: 5995 bytes of picture in the app image (read-only data) plus
  the code of the three functions (not measured: no RISC-V build here). The saved menu is not shown at start while the splash is (its header is still read, so an
  unchanged menu is not saved again); the compact canvases (not 960x540 at the start) and a start without layer buffers keep the old text splash. The bench and the
  simulator start without the splash (`hostui_test_splash(true)` turns it on). Checked with a local, not committed driver in the menu simulator (`startup()` with the
  splash on): the layer holds the picture through the three start steps (max channel difference to the PNG 7 of 255, the RGB565 quantisation), a key
  pushed before the start is consumed and the next one comes out. Picture: `splash/step0.png`. The 2 s wait follows the code (`splash_hold`); not timed on a board or in ue2emu.
