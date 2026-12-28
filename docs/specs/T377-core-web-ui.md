# T377 — Every core has the web UI, in the design of the host's

**Status:** IN PROGRESS (2026-12-28, #515, for 0.4.0). Alex, 2026-12-28, translated: "Candidates without the 0.4.0 label ... all into 0.4.0".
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
  Rows of a picker take `select` and `activate`. The page is 17,294 bytes packed and goes out in blocks from the image, no buffer holds it.
- Run (2026-12-28, on the Mac): `tests/coreapp` units webpage, rest, restoff, power, tokenfile, corelib, descrec: 0 failed; `tools/test_descrec.py` ok.
- Review by reading (2026-12-28): `"more"` of a tab with too many rows was written inside the row list (no JSON any more), and choices could take the room of the rows after them: repaired, unit `webstate`.
- Looked at in Safari with `tests/coreapp/mock_core.py` and `tests/hostweb/mock_host.py` at 1440 and 390 px: no sideways scrolling in any area of either page. Repaired: a long file name squeezed the slot's name to
  one letter a line; the machine's panel stood before the rows on a phone. `pwrig.py` and `shots.sh` refuse to use ssh unless `HOSTWEB_SSH=1`.
- **Open:** S1 to S4 in the emulator, S5 (image size and symbols), the full test suites, the RISC-V build.
