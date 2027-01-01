# T405 — A core with `Auto update` on is up to date when it starts by itself at power-on

**Status:** PROPOSED (2026-12-31); reworked 2027-01-01 after the answer on #576.
**Repo:** trx64-mc/sdk-foundation first (`host/app/lib`), then the copy here; TRX64U-MultiCore: the registry app, the web page, tests, manual. No gateware, no registry change, no core application.
**Number:** T405.
**Origin:** #550 (2026-12-29), written on Alex's invitation. The answer on #576 (2027-01-01), signed by Claude after going through the spec with Alex: "The user decides, per core. `Auto update: Off / On` for each installed core, off by default. No global switch, and no flag needed from the author: authors publish, users subscribe." "Stage 1: a core without a patch that starts at power-on."
**Depends on:** T407 (the kept registry and core table), T410 (the version before, the skip, the repair), T408 (C= stops every automatic start). Code read at `9ed7f55cd`; `regclient.cc` is the one in `apps/registry/src`.
**Milestone:** M3.
**Architecture:** PASS with notes (2027-01-01, for the reworked design), 4 findings answered in D1, D3 and D4.

Second of three: T410, T405, T411. This is stage 1; stage 2, a patch and its firmware, is T411.

Open (one line, as in the TODO table): PROPOSED, reworked 01-01 (#576); architect PASS; then M0 (times on the board); after T407 and T410

---

## §1 The problem

**Who:** everybody whose board starts a core directly. That person switches the machine on and never opens the menu.

**Today:** the core stays as old as it is until F5 is opened. In the 14 days up to 2026-12-31 the registry's entries of `vc20`, `zx`, `zxnext`, `amiga`, `c128` and `c264` changed 6 or 7 times each, and `ecru` is released almost every night. So fixes arrive late, and people report faults that a newer release no longer has.

- **P1** An update needs a person: `direct_phase` (`host/app/lib/hostui.cc:5856`) decides and starts, and only F5 reads the registry.
- **P2** Nothing says which core a person wants updated. A file can be a build of their own, or a version kept on purpose.
- **P3** The network takes time at power-on, or does not answer. F5's limits are for a person who watches.

## §2 Scenarios

"Starts" means: no key pressed, in the same power-on.

```gherkin
Feature: A core with Auto update on is up to date at power-on (T405)

  Background:
    Given the core "demo" version "1.0.0" is installed
    And the core "demo" starts by itself
    And the network is "up"

  Scenario: S1 - a new version, nothing new, and no network
    Given I switch Auto update of "demo" to "On"
    And the registry lists "demo" version "1.1.0"
    When the board is powered on
    Then the core "demo" version "1.1.0" starts
    And the version before of "demo" is "1.0.0"
    When the board is powered on
    Then the core "demo" version "1.1.0" starts
    And nothing is downloaded
    And the files of "demo" and the boot menu are unchanged
    Given the registry lists "demo" version "1.2.0"
    And the network is "no address"
    When the board is powered on
    Then the core "demo" version "1.1.0" starts
    And the start line says "No update: no network"

  Scenario: S4 - Auto update is Off until a person changes it
    Given the registry lists "demo" version "1.1.0"
    When the board is powered on
    Then the core "demo" version "1.0.0" starts
    And no connection is made
```

New steps beside those of T410 §2:

| Step | What it does |
|---|---|
| `the core "<id>" starts by itself` | makes its line the default, with boot behaviour `Auto` |
| `I switch Auto update of "<id>" to "<value>"` | the operation `cores.auto`, with its question answered where it has one |
| `the network is "<state>"` | `up`, `no address`, `no time`, `no name`, `no TLS`, `404`, `silent` or `slow` |
| `the board is powered on` | a new start on the same medium, no key held; the counters below begin at 0 |
| `the core "<id>" version "<v>" starts` | which file the start hands over |
| `the start line says "<text>"` | row 2 of the start's text |
| `nothing is downloaded`, `no connection is made` | the counters since the power-on; the question to the registry is a connection and no download |
| `the files of "<id>" and the boot menu are unchanged` | compared with the state before the power-on |

| # | Solves | Scenario | Test | Where |
|---|---|---|---|---|
| S1 | P1 | As above; also for a whole firmware packed as a `.cor`, and for a core of a registry the user added | unit; emulator with a made-up registry, as `emu_t379.py` | `tests/hostapp`; ue2emu |
| S2 | P1 | Boot behaviour `Auto` updates the core of the default line, `Last` the one started last | unit | `tests/hostapp` |
| S3 | P1 | Two real cores of different kinds: a new release starts at the next power-on | start log | board |
| S4 | P2 | Auto update is Off, as it is for every core until a person changes it: the installed version starts and no connection is made | unit | `tests/hostapp` |
| S5 | P2 | The switch changes from board, page and terminal, all three show it, and it survives power off, an update and a move of the MultiCore folder. DEL in F5 ends it. A core without a source record and a maker's firmware refuse it and say why | operation tests; `ux-review` PASS | `tests/hostapp`, `tests/hostweb` |
| S6 | P2 | A start from the menu, a restart asked for by a core, `boot=menu`, C= or fire held, the wizard: no check, all as today | unit | `tests/hostapp` |
| S7 | P2 | The default config is a patch: no check, no file changes (T411) | unit | `tests/hostapp` |
| S8 | P2 | After a way back (T410) the skipped version is not installed; the next newer one is | unit | `tests/hostapp` |
| S9 | P3 | No address, no time, no name, no TLS, 404, silence, a slow line: the installed version starts within D4's limits and the start line has the reason | unit with the fake port and clock of `https/stub.cc`; no address and 404 in the emulator | `tests/hostapp`; ue2emu |
| S10 | P3 | C= or fire during the check or the download: the menu comes and the installed file is unchanged | unit; emulator | `tests/hostapp`; ue2emu |
| S11 | P3 | M0, before the build: times by cable and by WiFi, 10 cold starts each | start log of a test build | board |
| S12 | P1 | Wrong size or SHA-256, not a `.cor`, the other FPGA part, no room: the installed version starts and no `.part` stays | unit | `tests/hostapp` |
| S13 | P2 | The boot menu cannot be saved: the new version starts in the power-on that installed it, and there is no further update until the menu line fits again | unit | `tests/hostapp` |

Power cuts are T410 S6; the update here uses the same replace.

## §3 Decision

Agreed on #576: the switch per core, Off by default, no global switch and no flag of the author; T407 as the base; measure before the limits are set. The rest is proposed.

- **D1 The switch is per core and belongs to the user.** `Auto update: Off / On` on the row of an installed core in F5, Off until a person changes it. Operation `cores.auto` with the id and `on` or `off`; the list `cores` gets the value. The key is proposed as `A`, which is free in F5. `cores.auto` refuses a maker's firmware (T411 D1). It is stored as `auto=on` in `<id>.update` (T410 D2); no file, or an empty one, means Off.
  Lost: the flag in the registry entry and the global setting in F8 of the first draft. With a switch per core neither decides anything more, and the registry stays as it is.
- **D2 When the host looks.** Only when the decision is `DB_START` and, for the core about to start: the switch is on, its default config is no patch, it has a source record whose registry is in the list, it is the file of that row, and its boot menu line fits it. All of this comes from the card. If one fails, no connection is made.
  The help line says that the switch acts at power-on, on the core that starts by itself; other cores keep the setting until they are that core.
- **D3 One question, on T407's cache.** The host loads the registry app, takes the kept index and asks the registry of that core only, with its mark (T407 D4). Only the row of this core is made, not the whole list, and no other core is read, also when nothing is kept yet. 304: the kept index counts. 200: the new one is taken in, and kept as T407 E11 writes it, but not when it lies in the flash. `tls.sessions` is read and not written (T358 D18).
  The version is installed when `semver_cmp` says it is newer than the installed and the skipped one (T410 D3), by the code F5 uses (`act()`), on a task of its own while `direct_phase` draws the line and samples the keys. Then the core starts.
  For F5 too, the FPGA part is checked before the replace and no longer after it (`regclient.cc:2209`, `fetch`).
- **D4 The limits follow M0.** Nothing is fixed before the board is measured. M0 starts with these values, counted from the end of the key window:

  | Wait | Start value | What is known |
  |---|---|---|
  | address and time | 15 s | not measured; lwIP asks NTP again only 15 s after a lost answer |
  | the question | 12 s | 4.7 s with a 304 (T407 M2, from F5, so with the network up) |
  | the download | 180 s, given up after 20 s when it is too slow for that | 35 s to 56 s for 3.3 MB to 5.4 MB at 95 KB/s (T330), calculated |

  A switch that is on therefore costs about 5 s per power-on, plus address and time, when nothing is new; loading the app is 0.56 s of it (T407 M1). Off costs nothing. The lookup of a name cannot be cut and can add up to 14 s (calculated from `dns.c`). There is one try per power-on.
  The client needs an end time and a cancel for this: today the wait for the time is up to 25 s without a cancel and a connection takes up to 10 s (`host/app/lib/https_board.cc`). After C= the menu comes at once; F5 waits until the task has left the registry app.
- **D5 Screen and keys.** `<name>: looking for an update`, then `<name> <version>: 43 %`; below it `C= or fire: menu`. The keys act as in every direct start (T408 D2) until the download is checked; the renames are not interrupted. When an update was not possible, row 2 of the start line says so: `No update: ` and `no network`, `no time`, `no answer`, `download failed`, `no room`, or `see F5`. The start log has the exact reason. A current core gives no text.
- **Hosts before this one** ignore the switch; going back to one means no updates by itself.

## §4 Out

- A core that starts with a patch, and makers' firmware: T411.
- Cores that are not about to start, the host itself, release channels.
- **Frozen versions** (Alex, #550, 2026-12-30: users "should be able to define a (frozen) state 'version' they want to keep in parallel"). Off is the frozen state of the installed core. In parallel works today: F5 knows a core by its file name, so a copy `zx-060.cor` with a line of its own stays while `zx.cor` moves on. A function that makes such a copy is not part of this.
- Progress on page and terminal during the start: they are not up during a direct start, as today.

## §5 Decisions taken while building

(none yet)
