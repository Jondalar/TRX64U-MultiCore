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
