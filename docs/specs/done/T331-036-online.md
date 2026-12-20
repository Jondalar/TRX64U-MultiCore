# T331 — 0.3.6: the host gets every core from the registry quickly, and the 0.3.5 board findings are fixed

**Status:** DONE (2026-12-20): released as v0.3.6 (tag on 5f0fa5ca3, pre-release `v0.3.6-5f0fa5ca`, GitHub release with 43 files; Alex: "ok, dann mach den 0.3.6 release bitte"); board test 2026-12-20 all PASS (§5.7); S5 and S8 stand on it (Alex, 2026-12-20, translated: "both are done, why test again!").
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

### §5.1 P2 - the read-back is gone (#444, S4)

`RegClient::fetch()` (`apps/registry/src/regclient.cc`, the checks after the stream hash, line 1832) compares only the SHA-256 of the received stream with the
entry; the `file_sha()` pass over the finished `.part` and its `RCR_WRITE` ("does not read back as it was downloaded") are removed, with review A8's sentence in the
comment above `fetch()`. `file_sha()` stays: `load()` still hashes a `.part` left by a cut download with it (line 593, 1389). In `tests/hostapp/`: the A8 checks and
the medium's `part_flips` switch of `test_regclient.cc` and the control `rc_readback_unchecked` of `run_regclient.sh` are removed; S17 is untouched.
Evidence: `tests/hostapp/run_regclient.sh` - `S17 PASS: a wrong SHA-256 leaves the old .cor and no .part; size, status, room, cut and cancel the same; a file that is no .cor is refused; stale .part / .old are cleaned`, `test_regclient: 312 checks, 0 failed`.
Board stopwatch (S4's second half: no wait at 100 %) is the coordinator's.

Board, 2026-12-20 (bundle run 50636047303, host `97527276`, the `.txu` through F3/U; Alex's video, a frame every 2 s): Amiga 0.5.0 (3,329,616 bytes)
from F5: about 2-4 s at "Connecting to github.com" (before: about 15 s), about 35 s of bytes (about 95 KB/s), then about 11 s at 100 % (before: 25 s and more).
The 11 s are a second read-back: `RegClient::act()` hands the new file to `RcEnv::boot_add()`, whose board side (`host/app/lib/regclient_board.cc`) ran
`cor_large_verify()` - the whole `.cor` read from the SD card again and every part hashed in software (`coreapp/src/cor.cc:345`); S1 of T330 gave 84 % of
"last byte to installed" to SHA-256. Both callers of `boot_add()` hand over a file whose whole SHA-256 matched the registry's entry (`fetch()`: the stream;
`load()`: `file_sha()` of a cut `.part`), so the board side keeps only the header checks (`cor_probe()`, `cfw_probe()`: manifest and IDCODEs) and no longer
hashes the parts. A file the File Browser adds keeps the full check (`hc_fo_add_full()`); the stamp `REGAPP_ABI` does not move (a comment of `regclient.h`).
What is given up, deliberately (Alex, 2026-12-20, translated: "you proposed that earlier, no longer doing the SHA256 because the registry does it
for us"): the install no longer finds a `.cor` whose parts disagree with its own manifest (its publisher's `cor_pack` writes both) nor bytes the SD card
did not keep as written; a menu start trusts the entry (`host_core.cc:813`, `verify = false`), so neither is caught before the start reads the file.
Board stopwatch after the change: open.

### §5.2 P1 lever 2 - one connection per host while F5 is open (#447, S2)

`apps/registry/src/https.cc`: the TLS connection to a host stays open after its answer (HTTP/1.1 keep-alive, `Connection: keep-alive` in the request). A pool of at most
`HTTPS_KEEP` = 2 connections keyed by host and port (`g_pool`, `pool_find`, `pool_place`: a third host takes the place of the one used longest ago); `struct Conn` (line 686)
is now the connection and outlives the request, `struct Req` holds what one `https_get` shares over its hops (URL chain, Location, line buffer). `exchange()` reads
the body to its end before the connection may be reused (`read_body()`, line 902: Content-Length or chunked; the body of a redirect or an error answer is read away too);
`Conn::keep` is set only for HTTP/1.1, no `Connection: close`, a framed body read whole, nothing left over, no error. `fetch_try()` (line 1261) reuses the host's connection
or opens one (`conn_open()`, line 1167); a request on a kept connection that gets no answer at all (the server closed it: a failed write, or the first line not read, not a
timeout) sets `stale`, `fetch_one()` (line 1321) connects anew once, transparently. A cancel, an error, a broken body or a failed hop ends the connection (`conn_drop()`),
so the D13 resume asks on a new one (its `Range` header is sent on any connection). `https_close_all()` (line 1124, declared in `host/app/lib/https.h` with `https_handshakes()`,
a counter the test reads) ends all. Hook for F5 closing: `RegClient::~RegClient()` calls it (`regclient.cc:989`); the host's `app_->close(rc_)` in `regload.cc` reaches it through the
app's `t_close`, so no change to `host/app/lib/regload.cc` or `regapp.cc`. The test fakes of `https_get_from` (`test_regclient.cc`, `host_rig.h`) got an empty `https_close_all()`.
Memory: a kept connection holds its mbedTLS context and the 16 KiB + 4 KiB record buffers (`MBEDTLS_SSL_IN/OUT_CONTENT_LEN`) plus 2 KiB of `Conn`: about 24 KiB of registry-app heap per
connection, 48 KiB for two (not measured on the board: the coordinator reads the heap peak in ue2emu); `Req` (13 KiB) is per request as the old `Conn` was.
Evidence: `tests/hostapp/run_https.sh` builds `https.cc` against the self-signed root of `tests/hostapp/https/keepalive_server.py` (a local TLS 1.3 server, one port for github.com, one for the
asset host) and runs `tests/hostapp/https/test_https_keepalive.cc`:
- `PASS K1: index, download 1, download 2 of one visit: 2 handshakes (one per host), the server accepted A=1 B=1`
- `PASS K2: the server closed the kept connection: the download went through on a new one (1 handshake), A=2 B=1`
- `PASS K3: Connection: close ended the connection: the next request made 1 handshake`
- `PASS K4: a chunked body and a 404 with a body were read to their end: 0 handshakes for four requests`
- `PASS K5: a cancel in the body ended the connection and the next download was whole; https_close_all closed them (next request: 1 handshake)`
- `PASS K6: D13 range requests (from byte 5000 and 12000) through the redirect on kept connections: 1 handshake(s)`
- `test_https_keepalive: all passed`; the earlier `test_https` checks (S5, S7, S25, D2, D3, D9, D11) stay green.
Not checked: github.com's own behaviour (a real server may close an idle connection after some time; then K2's path runs), the board's lwIP, the heap on the board.

### §5.3 P1 lever 1 - ECC window and fixed-point tables (#437, S1)

`vendor/mbedtls/include/mbedtls/mbedtls_config.h` (lines 54, 63, 68; the comment of each line has its numbers): `MBEDTLS_ECP_WINDOW_SIZE` 2 -> 4, `MBEDTLS_ECP_FIXED_POINT_OPTIM` 0 -> 1,
`MBEDTLS_MPI_WINDOW_SIZE` stays 2 (exp_mod takes a window only for exponents over 79 bits; the RSA checks are public ones with e = 65537: no gain). Expected cost: heap only during
one multiplication, 1.4 KiB (P-256) / 1.8 KiB (P-384) against 0.3 KiB; image +5.8 KiB of read-only data (the P-256 and P-384 generator tables; the other curves are not enabled).
Expected time (ecp.c cost model, field multiplications): a random-point multiplication -14 % (P-256 4018 -> 3436), G multiplication -20 % (P-256) and -24 % (P-384); a
Mac micro benchmark of the same mbedTLS sources with both settings (64-bit limbs, not the board; the machine was busy, so a quiet pair is quoted): ECDSA verify P-256 0.67 -> 0.44 ms, P-384 1.41 -> 0.88 ms, key pair
(G) 0.31 -> 0.10 ms and 0.63 -> 0.19 ms, shared secret 0.31 -> 0.30 ms and 0.62 -> 0.56 ms; the github.com handshake's ECC work (3 verifies, key pair, shared secret) 3.37 -> 2.23 ms, -34 %. If the ~10.2 s of ECC work
of the 10.7 s handshake in ue2emu scales so, it becomes about 6.7 s: expected handshake about 7 to 8 s (the model alone says -18 %, 8.7 s). The coordinator measures it (S1). `tests/hostapp/run_https.sh` builds
with the new configuration and stays green. The software path stays the fallback when the ECC block (#446) is absent.

### §5.4 P7 - the restore box

`ui_message` (`coreapp/src/ui.cc:1991`) takes a call for the box that stands (same title, same bad flag, same foot, no picture question) as a text change: `lv_label_set_text` on the label, the panel height recomputed, `lv_refr_now`; shell and box are built only when none stands or it is another box (`g_msg_built_foot` remembers the foot). The restore path (`mediamounts.cc` mount_restore -> `BoardUi::message`) is generic and unchanged. Test line: none - no Mac-side unit or render test counts the builds of `ui_message` (menusim only raises one message, `--message`); S9 is checked by the coordinator in ue2emu. Not built or run here (no `tools/dev.sh`).

### §5.5 P3-P6 - the host app

- **P3 / S5 (#435).** F5's progress is the SDK's flow page now, the one the format page draws: `update_download` fills a `TrxFlowData` (title, the step of
  the download, bytes and percent, the step count, bar) and draws it on `fm` (`host/app/lib/hostui.cc:1697-1721`); the hand-made `trx_box` and its
  five labels are gone. `fm` moved up to the F5 declarations (`hostui.cc:1576`). The bench's box hooks read the `box` member of `fm` (`hostui.cc:5533`, `:6401`).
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
  the menu is built and at least `SPLASH_MS` = 2000 ms since it came up; a key ends the wait and is not passed on (`host/app/lib/hostui.cc:216-224` state,
  `:4905-4941` `snap_poll_keys` / `splash_show` / `splash_hold`, `:5110-5118` shown in `startup()`, `:5166-5168` held before the first menu frame). It is in the
  format the host already has for pictures, the saved menu's (menusnap.cc: RGB565, RLE, header with length and CRC, key 0), put on the layer as that one is
  (`ms_load` into layer buffer 1, `trx_lv_show_picture`), so no PNG decoder is added. `host/app/splash/make_splash.py` makes `host/app/lib/hostsplash.h` from the
  PNG with the app's own `ms_encode` and checks the round trip (`--check` is the staleness test). Size: 5995 bytes of picture in the app image (read-only data) plus
  the code of the three functions (not measured: no RISC-V build here). The saved menu is not shown at start while the splash is (its header is still read, so an
  unchanged menu is not saved again); the compact canvases (not 960x540 at the start) and a start without layer buffers keep the old text splash. The bench and the
  simulator start without the splash (`hostui_test_splash(true)` turns it on). Checked with a local, not committed driver in the menu simulator (`startup()` with the
  splash on): the layer holds the picture through the three start steps (max channel difference to the PNG 7 of 255, the RGB565 quantisation), a key
  pushed before the start is consumed and the next one comes out. Picture: `splash/step0.png`. The 2 s wait follows the code (`splash_hold`); not timed on a board or in ue2emu.

### §5.6 Review and checks of the bundle (branch `t331-036`, 2026-12-20)

Three review agents (gateware, host and core app, registry and mbedTLS): no blocker. Fixed from their findings: F8 tab 2 sizes its rows for
five (the NTP row), a canvas change drops a standing message box so the next `ui_message` builds it for the new canvas (P7), the ECC
block's unused `op` register, a watchdog in `tb_menu_ecc.v`; a kept connection idle over 30 s (`HTTPS_IDLE_MS`) or silent at the time
limit is opened anew (one try, a GET), a bad or a second, different Content-Length and the status 204/205/304 leave a connection
unkept; `test_ecc.c`'s software case compares with the count before; T239.4.2 says the stream hash proves a download (A8 gone);
`REGAPP_ABI` 0x9f5987ac (https.h); the keep-alive test ignores SIGPIPE (Linux).
- `host/sim/crypto_ecc/run.sh`: `PASS tb_ecc errors=0 checks=7713`, `PASS tb_menu_ecc errors=0 checks=10`; `host/sim/crypto/run.sh`:
  `PASS tb_aesgcm errors=0 checks=31`, `PASS tb_menu_crypto errors=0`.
- `tools/dev.sh test --branch t331-036` (builder, fast tier): rc 0 (`run_https: ok` with K1-K6).
- `tests/hostapp/emu_t328.sh` (Mac, ue2emu v0.8.2, images of this branch): `PASS T328 walk 480p60/720p60/1080p60: F8 tabs 1-4,
  Ethernet page, tab 3, tab 4, F5, <-, F1; registry.u2a loaded and given back`, `PASS T239.4.2 D9 repair`, heap `5016 KB before load,
  4683 KB after open (min ever 4677 KB)`. Tab 2 at 480p shows its five rows and the help text.
- `tests/hostapp/emu_host.sh` (Mac, the kit made as the matrix's host-emu job makes it: `ci/emu_kit.sh` with the vc20.cor and vc20.elf of the
  integration run's `deliver-vc20` artifact, version `0.5.0-dev+27f8d817`): `PASS host->vc20->menu->host`, the picture, T221, T198, T223, T211 and
  T294 flows. `tools/dev.sh emu` takes this path now: since T284 the build stage links no `vc20.app` (`list-own-app` is empty) and the builder
  has no ue2emu image v0.8.2, so the host's emulator scripts run on the Mac with that kit.
- `tests/hostapp/render/run.sh` (Mac): `PASS T328 S4: rows per tab 11, 5, 7 (6 without the lock) and 3`, MODES 0 pages cut in six modes
  (the first push's integration tier was red here: the bench still counted four rows on tab 2).
- trx64u pin `fw-v0.4.3-70db4608` (Alex 2026-12-20: "Boy ja ... einfach annehmen."): in a pull request of its own into integration; on this branch the
  collect job was red (`no release bit-imp-trx64u-e000248096d09877`): the builder makes an import entry only for the pins of its trusted ref.
- Host run of 3f3df7b71: WNS -0.169 ns in the ECC block (read address, RAM read, 33-bit add, RAM write data in one clock); 828937208 registers
  the result word: the host built (`bit-host-ad4239d9f6e45ff7`), clocks unchanged.

### §5.7 Board test (2026-12-20 evening, Alex, the board test page)

Host `trx64host_update_98ad7d53.txu` (the integration package that went to main as 0.3.6), installed by F3 and U. Ten cards, all PASS, no notes:
update to 0.3.6 and the splash at the start (S8); F5 install of Vectrex twice with no wait at 100 % (S3, S4: the list loads and the core installs
through the ECC and AES blocks; the pause of about 11 s after a6e8d24c9 is gone; times by stopwatch were not written down); the progress box on the
plain background with the list hidden (S5); LEFT closes the Ethernet panel (S6); NTP off survives a restart and a download still works (S7); Atari
800 XL 0.2.0, Apple IIe 0.4.0 and DDT Look Ma, No VIC 0.2.0 install from F5, start, and return to the host menu (S10, T329 S7). S5 and S8 stand on
this board test; no ux-review with emulator pictures is run (Alex, 2026-12-20, translated: "both are done, why test again!").

### §5.8 Release (2026-12-20)

Tag `v0.3.6` on main `5f0fa5ca3`; the tag run 50670681662 took over the main package (pre-release `v0.3.6-5f0fa5ca`, without `diag.cor` and `SD.zip` as every
release build). `tools/release_mc.sh v0.3.6-5f0fa5ca` (dry run): every file against SHA256SUMS, the public tree check, the host key, the .cor checks, the tag. Alex,
2026-12-20, translated: "the outsourced cores still have to go into the release, for this time": the release adds `atari800.cor` 0.2.1, `apple2.cor` 0.4.1 and
`ddt_novic.cor` 0.2.1, the bytes of their own releases (SHA-256 checked against their SHA256SUMS, `tools/cor_pack.py check`: large, the public tree check clean),
with `NOTICE-atari800` and `NOTICE-apple2` from the repositories at their tags; they are in the zip too, and both SHA256SUMS were written again (42 lines;
the zip's own check passes). Published by hand (`gh release create --verify-tag`, draft, then Latest): 43 files.
The registry workflow of the release would have written entries for the three cores from this repository's release (maintainer Jondalar, so the bot merges it):
cancelled (run 50671454556), dispatched again from the one-off branch `rel036-registry` (cac7963f3, `skip` with the three; `[skip ci]`) as run 50671646943.
Closed with commit and evidence: #434, #435, #436, #437, #441, #444, #445, #446, #447, #395, #317, #318, #319.
