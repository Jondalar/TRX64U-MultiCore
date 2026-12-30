# T377 — Every core has the web UI, in the design of the host's

**Status:** IN PROGRESS (2026-12-30): released with SDK 0.10.0, in all 22 core versions of 2026-12-30; open: S1 on the board. For 0.4.0 (Alex, 2026-12-28, translated: "Candidates without the 0.4.0 label ... all into 0.4.0").
**Repo:** trx64-mc/sdk-foundation (the block), TRX64U-MultiCore (the page's shared parts).
**Depends on:** T360 (the host's page), T192 (the UI service), T366 (Reset, Restart Core). One access for the whole board (#519) is in SDK 0.9.0 already.

## §1 The problem
- **P1** While a core runs, the board's address shows a JSON answer: a core has no page.

## §2 Scenarios
| # | Solves | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | A core with network on is started; the open page of the host becomes the core's page by itself, and back | emulator, board |
| S2 | P1 | F1 session and media slots (insert, eject), F3 library, F5 machine settings with "after reset", F7 app, F8 system, Reset, Restart Core, return to the host: all from the page, the board's screen shows the same | emulator |
| S3 | P1 | A browser that was let in once by the host is let in by the core | emulator |
| S4 | P1 | Every core gets it from its `desc.toml`; no page code per core | two cores of different kind in the emulator |
| S5 | P1 | A core built without network carries neither page nor code | size of the image, symbol check |
| S6 | P1 | Phone width 390 px and 1440 px | pictures |

## §3 Decision
- **D1 (Alex, #515)** the design is the host's; the study is `docs/host-web-ui` (#514). A block of the SDK, linked only into a core with the network on.
- **D2 (T360 D14)** one page at a time, the newest wins.
- **D3 (built so, not Alex's)** One source for what both pages show alike: `uicore/web/` of the SDK holds the document, the style, the font, the client of the UI service and the generator; `host/web/` keeps the
  host's view (`app.js`, `pages.js`), `uicore/web/core.js` is the view of a core. The two views stay apart, because the host draws files, registry and configs from `/v1/web/*`, a core only the state of its service.
- **D4 (built so, not Alex's)** The block is `web`: the server on port 80 (`restsrv.cc`) and the page. Every core takes it but one with `no_network = true` in `[core]` (record flag b7). `NO_NET` of a `core.toml` is not
  the test: it leaves out the Ethernet MAC only, and such a core is still in the network by WiFi.
- **D5 (built so, not Alex's)** `hello` of a core says `page` and `name`. A page that finds the other application at its address loads itself again; a core without `page` (an older SDK) gets the text of today.

## §4 Out
Nothing decided.

## §5 Building
- The state of the service carries what the page needs beside T192: the areas and the places of Reset, Restart Core and Return to host menu (also while the menu is closed), the choices of a setting, the search overlay.
  Rows of a picker take `select` and `activate`. The page is 17,861 bytes packed and goes out in blocks from the image, no buffer holds it.
- Run (2026-12-28, on the Mac): `tests/coreapp` units webpage, rest, restoff, power, tokenfile, corelib, descrec: 0 failed; `tools/test_descrec.py` ok.
- Review by reading (2026-12-28): `"more"` of a tab with too many rows was written inside the row list (no JSON any more), and choices could take the room of the rows after them: repaired, unit `webstate`.
- Looked at in Safari with `tests/coreapp/mock_core.py` and `tests/hostweb/mock_host.py` at 1440 and 390 px: no sideways scrolling in any area of either page. Repaired: a long file name squeezed the slot's name to
  one letter a line; the machine's panel stood before the rows on a phone. `pwrig.py` and `shots.sh` refuse to use ssh unless `HOSTWEB_SSH=1`.
- Proof in ue2emu (2026-12-28, `tests/hostweb/emu_serve.py`: the host, `amiga1200` and `vc20` 0.10.0 linked against the SDK package of the branch `core-web`; the page in Safari). Three starts of the emulator: S2 and S3 in the first, its faults again in the second, the way back (S1) and the pickers with the last build in the third:
  - **S1** the open page became the core's 4.8 s (Amiga) and 4.3 s (VC-20) after Start, the host's again 3.2 s and 5.5 s after Return to host menu in the page, about 7 s after the same at the board's keys.
  - **S2** Amiga: a new ADF named in the page and created, mounted in DF0, ejected; Chip RAM set to 512K ("takes effect at the next reset", kept over Restart Core); search, a question answered no, Reset, Restart Core,
    return to the host. VC-20: a D64 in drive 8, a ROM file chosen in the picker. The board's pictures show the same screen, values and cursor; a key at the board moves the page.
  - **S3** the host asked once (code, RETURN); both cores took the browser without a question. **S4** both pages come from the two `desc.toml`; no page code names a core.
  - Largest state: 5,324 of 12,000 bytes (VC-20 F5, 21 settings, 11 with choices).
  - Repaired by it: only the first row of a picker could be chosen (`MenuCtl::select_index`); a picker had the tab's name instead of its folder; "Actions" stood beside a file while a drive waited for it, and mounted;
    a question stood over "Nothing to show"; the page stayed on the core for minutes when a request met the restart of the board (no answer ever comes).
- **S5** (Amiga 1200, commit 302c60ae of the SDK) with and without `no_network = true`: app.bin 1,682,916 and 1,616,764 bytes (-66,152), .bss 2,288,584 and 2,283,832; none of `webpkg_0`, `listen_task`, `client_task`,
  `rest_serve`, `rpc_handle` is left. The state of the UI service (`CoreDomain::snapshot`, 5,592 bytes) and small helpers of the REST service stay in the image: the menu's own service links them.
- **S6** 390 and 1440 px: host page and core page, no sideways scrolling.
- Runs: SDK CI 52316120653 green; `tools/dev.sh riscv` ok; `test` uicore, coreapp, hostapp ok (loader, coreapp:cross and netshare ok on the commit before the repairs).
- UX review of 0.4.0 (2026-12-28): marked files have a check mark and the tint; Home leaves out the rows Reset and Restart Core, which are the buttons above; terminal and Timewarp say "This screen works at the
  board only."; `tests/coreapp/check_core.js` against the mock in Safari at 390 px: no failure, pictures at 390 and 1440 px.
- **Open:** S1 on the board. The page cannot mark files in the Library (SPACE at the board; it shows the marks and says so); terminal and Timewarp screens are only named, not shown.

### 5.1 Review of host 0.4.0 (2026-12-28), repaired

- **The block lists.** `tools/test_app_build.py` and `tests/sdk_minimal/run.sh` expect the block `web`; a unit test proves that `no_network = true` leaves the server and the page out of the build
  (`test_the_web_block_is_left_out_by_the_flag`); the SDK's readme names the block and the flag.
- **A page of another site, a borrowed name.** A core did not look at `Origin`, `Sec-Fetch-Site` and `Host`; `POST /v1/ui/grant` was public (it is gone since T360 D17, 2026-12-28: a core asks nobody, it takes the board's access key). The host's two tests are in `uicore` now (`uic_cross_site`, `uic_host_ok`), the host
  and `rest.cc gate_of` ask the same two: `Host` for every request, the other site for every route that needs the token and a socket. The page's stream (`open_stream`) and the body plan go through the same gate.
  A script without these headers passes as before; a name in a domain of the person's own is refused as on the host (403 with the reason). Unit `rest`.
- **A password of the stock firmware.** `CFG_NETWORK_PASSWORD` lies in the configuration pages of the flash that the stock firmware writes ("Network Settings"), and a core registers the same store and reads it; no core of ours
  has a setting for it. Whoever set one there got 403 for the core's page. `/` and `/v1/ui/` ask for no password now (a browser cannot send `X-Password` with a page or a socket; the token is the lock), every other route does. Unit `rest`.
- **The medium of the settings out for a moment** ended the token of every browser after two looks. "No file" counts only when its folder answers, or the medium does and has no such folder. Units `tokenfile`, `uicore`.
