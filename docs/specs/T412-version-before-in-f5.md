# T412 — F5 keeps the version a core had before an update, and can go back to it

**Status:** PROPOSED (2027-01-01).
**Repo:** trx64-mc/sdk-foundation first (`host/app/lib`), then the copy here; TRX64U-MultiCore: the registry app, the web page, tests, manual. No gateware, no registry change, no core application.
**Number:** T412 (T410 in #576 until 2027-01-01; that number went to another spec).
**Origin:** #550. The answer there of 2026-12-29, written by Claude on Alex's account: "Keeping the previous version, with a way back to it in F5, comes first." Alex's account on #576, 2027-01-01, signed by Claude: what stays is "keeping the old version and the way back in F5"; "keep the handling of power cuts as small as possible".
**Depends on:** T407 (the core table with the folder's listing). Code read at `9ed7f55cd`; `regclient.cc` is the one in `apps/registry/src`.
**Milestone:** M3.
**Architecture:** PASS with notes (2027-01-01), 5 findings answered in D1, D3, D4, D5 and S7.

First of three: T412 is useful alone; T405 (a core updates itself at power-on) and T411 (a patch and its firmware as a pair) build on it. Each rule stands in one of them and the others name it.

Open (one line, as in the TODO table): PROPOSED (01-01, #550); architect PASS; Q1 answered (01-01); before T405

---

## §1 The problem

**Who:** a person who has updated a core in F5 and finds the new version worse.

**Today:** the replace deletes the old file (`regclient.cc:2358`), and the registry has the address of the newest version only. The person has to find the older release on the author's page and copy it by hand.

- **P1** The old version is gone after an update.
- **P2** There is no way back in F5, and after one, U would bring the same version again.
- **P3** A power cut between the two renames leaves no `<id>.cor`; one before the boot menu is saved leaves a line that does not fit its file. Both stop a direct start, and only F5 repairs the first.

## §2 Scenarios

```gherkin
Feature: F5 keeps the version before an update (T412)

  Scenario: S2 - back to the version before, and the next newer one
    Given the core "demo" version "1.0.0" is installed
    And the registry lists "demo" version "1.1.0"
    When I press F5
    And the registries are read
    And I move to "demo"
    And I press RETURN
    Then the core "demo" version "1.1.0" is the installed one
    And the version before of "demo" is "1.0.0"
    # B goes back to the version before; RETURN answers its question
    When I press B
    And I press RETURN
    Then the core "demo" version "1.0.0" is the installed one
    And the version before of "demo" is "1.1.0"
    And the skipped version of "demo" is "1.1.0"
    # U is F5's "Update all": with nothing to update it asks nothing
    When I press U
    Then no dialog is open
    And the core "demo" version "1.0.0" is the installed one
    Given the registry lists "demo" version "1.2.0"
    When I press R
    And the registries are read
    And I press U
    And I press RETURN
    Then the core "demo" version "1.2.0" is the installed one
    And the version before of "demo" is "1.0.0"
```

The scenarios of T412, T405 and T411 have the form `tests/ui/runner.py` reads. `I press`, `I move to`, `no dialog is open` and `the menu is shown` are steps of `tests/ui/steps.py`. The runner drives the core app only; until it can drive the host (T247), the same steps are functions of the unit tests in `tests/hostapp`. New steps, each written once and used by all three specs:

| Step | What it does |
|---|---|
| `the core "<id>" version "<v>" is installed` | a clean medium with this made-up core from the registry, and its boot menu line |
| `the registry lists "<id>" version "<v>"` | writes the made-up index |
| `the registries are read` | waits until F5 has compared its list with the registry |
| `the core "<id>" version "<v>" is the installed one` | waits until F5 is idle, then reads the `.cor` on the medium |
| `the version before of "<id>" is "<v>"`, `the skipped version of "<id>" is "<v>"` | read from the list `cores` |

| # | Solves | Scenario | Test | Where |
|---|---|---|---|---|
| S1 | P1 | After three updates, by RETURN and by U, there is one `.cor`, one `.cor.old` with the version before, and no `.part`. The core's folder (settings, ROMs, saves) is unchanged | unit | `tests/hostapp` |
| S2 | P2 | As above; the boot menu line keeps its name, place and default config | unit; emulator | `tests/hostapp`; ue2emu |
| S3 | P2 | RETURN on a skipped version installs it and ends the skip. Going back a second time returns to the newer version and ends the skip too | unit | `tests/hostapp` |
| S4 | P2 | No version before, or the skip cannot be written: refused with the reason, no file changed | unit | `tests/hostapp` |
| S5 | P2 | The way back works from board, page and terminal; all three show the version before and the skipped one | operation tests; `ux-review` PASS | `tests/hostapp`, `tests/hostweb` |
| S6 | P3 | The power goes after the first rename, before the menu line is saved, or after the first rename of a way back: the next power-on starts one of the two versions, and the line fits. Negative control: without D4 the direct start stops | unit, three cuts | `tests/hostapp` |
| S7 | P3 | A `.cor` deleted by hand beside its `.cor.old` stays deleted. DEL in F5 and both ways of deleting in F3 (one file, and several as a job) remove both files and the record of D2; the question names the version before | unit | `tests/hostapp` |
| S8 | P1 | Cores and ROMs counts `.cor.old` to its core, not as "belongs to no core" | unit | `tests/hostapp` |

## §3 Decision

Agreed on #576: the old version is kept, F5 has the way back, and power cuts get as little as possible. How, in D1 to D5, is proposed.

- **D1 `<id>.cor.old` stays** after every update of a core from a registry, one per core, whether its `Auto update` is on or not. Alex, 2027-01-01, #576: "Yes, Version n and n-1 makes sense to me." The next update deletes it once its download is checked, just before the renames. So a medium holds a core twice, and three times during an update; the present check for room decides, and without room there is no update, as today. Makers' firmware and patches stay as they are until T411. "Before" means installed before, not known to work.
- **D2 The record `<id>.update`** lies beside `<id>.source`, with one `key=value` per line. This spec writes `skip=<version>`; T405 adds `auto=on`. It is a file of its own because F5 writes `.source` anew at every install. It is written in place: a cut can empty it, and then nothing is skipped and nothing updates itself.
- **D3 The way back is an operation, `cores.previous` with the id.** It asks, writes `skip=` with the version it leaves when that is the newer one (else it takes the skip out), and swaps the two files: `.cor` to `.cor.part`, `.cor.old` to `.cor`, `.cor.part` to `.cor.old`. Then the line follows the file.
  U offers a core's version, and T405 takes it, only when it is newer than the installed one **and** newer than the skipped one. The row of a skipped version has a mark of its own, which U leaves out and RETURN accepts; today `act()` refuses a row that needs no update (`regclient.cc:2743`). Every install takes the skip out.
  Chosen: skip the one bad version, so a fixed release arrives by itself. Lost: a hold until the person updates by hand, a second state beside T405's switch.
- **D4 One repair rule, in one function,** used by F5 for every core and by the host for the core that is about to start:
  1. `<id>.cor` is missing, and `.cor.old` **and** `.cor.part` are there: the old file takes its name again. `.part` is what tells a cut from a deletion by hand.
  2. The line has the size and date of `.cor.old` or `.cor.part` and not of `<id>.cor`: the line follows the file.

  The host asks only when the file is missing or does not fit its line, so a normal start costs nothing. It replaces the part of `clean_cut` that deletes `.cor.old` (`regclient.cc:1608`); a left `.part` goes in F5, after the rule. Not covered: the content is not read again, so a file the medium has damaged is installed again from F5. A cut in a way back can cost the version before, never the one that starts. When a core was deleted by hand on a computer and its new install is cut, the old file comes back; that is harmless.
- **D5 Screen.** The row's help line names the version before and a skipped one. The key is proposed as `B`, which is free in F5; the footer is checked at 480p. The list `cores` gets both values, so page and terminal show the same. Both are kept in the core's row of T407's table, so F5 opens no more files than before.
- **Hosts before this one:** their F5 deletes `.cor.old` and does not read `<id>.update`. Nothing else changes for them.

## §4 Out

- More than one older version, and a choice from the releases on the author's page.
- Patches and makers' firmware: T411.
- A sign from the core that it runs, and an automatic way back: "We would start without the trial count and the automatic fallback" (#550, 2026-12-29).

## §5 Decisions taken while building

(none yet)

## §6 Question for Alex

- **Q1** Does every update in F5 keep the version before, or only those of cores with `Auto update` on? Answered 2027-01-01: every update (D1). It costs the size of the core once more, 3 to 5 MB for most.
