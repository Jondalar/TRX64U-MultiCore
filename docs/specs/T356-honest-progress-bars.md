# T356 — A progress bar counts real bytes, never runs backwards, and is not there when nothing can be counted

**Status:** PROPOSED (2026-12-23).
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

## §4 Out

- **#496** (the page "Loading the registry app" stays on the screen after F5 is left early) is a fault of when the page is hidden, not of its bar: its own fix, also for 0.3.8.
- The bars of the other flows (update, format, backup and restore, ZIP, conversion, ESP32) were not looked at for this spec. D1 is the rule for them too; they move with T354.

## §5 Decisions taken while building

Nothing yet. To settle while building: reading the SD card and writing the flash run at different speeds, so equal weight per byte lets the bar change its pace. The times
are in the start's log lines ("read from the SD card once in", "written in"); weights only if the change of pace is visible on the board.
