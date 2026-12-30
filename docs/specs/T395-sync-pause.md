# T395 — HDMI: how long the output stays off when the picture mode changes, as a setting

**Status:** PROPOSED (2026-12-30)
**Repo:** this one (host app); trx64-mc/sdk-foundation (`app/video`, `coreapp`), the cores with their next app build. No bitstream.
**Origin:** board test of the T390 host build with a Game Capture between board and screen, Alex, 2026-12-30, translated: "It does no re-sync ... only unplugging and plugging in again helps".
**Asked by:** Alex, 2026-12-30, translated: "Don't we simply want to make it adjustable? Short sync, defined sync with a default, and free choice?"

## §1 The problem

- P1 On a change of the picture mode the transmitters are off for about 55 ms: `cdce_mode.v` waits 10 ms and writes the synthesizer twice (about 3 ms), then `top.v` holds `gt_rst` for 2^21 clocks of 50 MHz (42 ms). A device that
  looks for the clock less often than that does not see the gap and stays locked to the old mode. Unplugging the cable cures it. That this is the cause is a suspicion from reading the code; S1 tests it.
- P2 How long a device needs is not known and differs, so a fixed value is a guess for everybody else's device.

## §2 Scenarios

| # | Solves | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | With the Game Capture connected, ten changes between 1080p50, 1080p60, 720p and 576p in the host menu: the picture comes back each time without touching the cable | Alex, board; the same with `Short` for comparison |
| S2 | P2 | F8 Video, `Sync pause`: `Short`, `0.3 s`, `0.6 s`, `1 s`, `2 s`; the choice is in host.cfg and used at the next change, also after power off and on | unit test of the host's settings; Alex, board |
| S3 | P2 | A host.cfg without the entry behaves as `0.6 s` | unit test |
| S4 | P1 | A mode change in a core (F5 Picture) keeps the output off as long as the host's setting says | unit test of the shared function; Alex, board with one core |
| S5 | - | The 8-second question after a change starts when the picture is up, not during the pause | unit test |
| S6 | - | A request the gateware refuses is reported at once, without the pause | unit test |
| S7 | - | A terminal and the web page read and set the same setting | the settings operation, as every other row |

## §3 Decision

- **D1** No new gateware. An accepted request on 0x4F00 starts the sequence of P1 again (`mode_req.v`: `take && ok` raises `vm_rst`, also for the same row; `i2c_done` falls and `settle` starts from 0). So the application repeats the
  same request every 30 ms until the chosen time is over, and the transmitters stay in reset. 30 ms lies between the end of the synthesizer's writes (about 14 ms, so none is cut) and the end of the gap (about 55 ms).
- **D2** One function in `app/video/videomode.cc` does it, for the host's path (`coreapp/src/hostvideo.cc` `apply`) and the cores' (`video_gw_apply_io`). It gets the time as a parameter.
- **D3** One setting, in the host: `Sync pause` in host.cfg `[Video]`, a row under the picture mode. Values as in S2, default `0.6 s`. The cores take the host's value and have no row of their own.
- **D4** First a test build of the host app alone, on the branch `hdmi-sync`. S1 decides: if no value helps, the setting is not built into 0.4.1 and the search goes on.

## §4 Out

- A key that syncs again without a change of the mode.
- Hosts without the request register (0x4F04 does not read 0x48): they keep the old path.

## §5 While building
