# T412 — F5 keeps the version a core had before an update, and can go back to it

**Status:** IN PROGRESS (2027-01-02): agreed on #576; built on T407 (§5); tested on a C64 Ultimate; not merged.
**Repo:** trx64-mc/sdk-foundation first (`host/app/lib`, `apps/terminal`, `uicore/term`), then the copy here; TRX64U-MultiCore: the registry app, the web page, tests, manual. No gateware, no registry change, no core application.
**Number:** T412 (T410 in #576 until 2027-01-01; that number went to another spec).
**Origin:** #550. The answer there of 2026-12-29, written by Claude on Alex's account: "Keeping the previous version, with a way back to it in F5, comes first." Alex's account on #576, 2027-01-01, signed by Claude: what stays is "keeping the old version and the way back in F5"; "keep the handling of power cuts as small as possible".
**Depends on:** T407 (the core table with the folder's listing). Code read at `9ed7f55cd`; `regclient.cc` is the one in `apps/registry/src`.
**Milestone:** M3.
**Architecture:** PASS with notes (2027-01-01), 5 findings answered in D1, D3, D4, D5 and S7.

First of three: T412 is useful alone; T405 (a core updates itself at power-on) and T413 (a patch and its firmware as a pair) build on it. Each rule stands in one of them and the others name it.

Open (one line, as in the TODO table): built and tested on a C64 Ultimate (01-02, §5), not merged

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

The scenarios of T412, T405 and T413 have the form `tests/ui/runner.py` reads. `I press`, `I move to`, `no dialog is open` and `the menu is shown` are steps of `tests/ui/steps.py`. The runner drives the core app only; until it can drive the host (T247), the same steps are functions of the unit tests in `tests/hostapp`. New steps, each written once and used by all three specs:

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

- **D1 `<id>.cor.old` stays** after every update of a core from a registry, one per core, whether its `Auto update` is on or not. Alex, 2027-01-01, #576: "Yes, Version n and n-1 makes sense to me." The next update deletes it once its download is checked, just before the renames. So a medium holds a core twice, and three times during an update; the present check for room decides, and without room there is no update, as today. Makers' firmware and patches stay as they are until T413. "Before" means installed before, not known to work.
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
- Patches and makers' firmware: T413.
- A sign from the core that it runs, and an automatic way back: "We would start without the trial count and the automatic fallback" (#550, 2026-12-29).

## §5 Decisions taken while building

Built on 2027-01-01, on top of T407 (`c50c11851`).

| Part | Where |
|---|---|
| D1 | `fetch()` in `apps/registry/src/regclient.cc` keeps `.cor.old` of a core; of a maker's firmware and a patch it is deleted as before |
| D2 | `update_read`, `skip_get`, `skip_set` there. Lines of other keys stay. A record over 511 bytes is neither read nor written |
| D3 | `RegClient::previous()`, the mark `RCM_SKIPPED`, the result `RCR_NO_BEFORE`; the operation `cores.previous` in `host/app/lib/hostops.cc` |
| D4 | `core_repair()` in `host/app/lib/corerepair.cc`, compiled into the host and into the registry app |
| D5 | `host_core_dl.cc`: key **B**, mark `skipped`, help lines, questions, `before` and `skipped` in the list `cores`; `host/web/pages.js`; `coretable.cc` (`CT_FORMAT` 2: an older table is read anew once) |
| S7 | `core_rests_remove()` in `corerepair.cc`, called by DEL in F5 and by both ways of deleting in F3; the questions in `host_core_dl.cc`, `hostops.cc` and `host_core_flow_fileops.cc` |
| S8 | `scan_medium()` in `host/app/lib/coremaint.cc` |

- **The footer names B only on a row that has a version before,** as it names U only while there is an update. The line is full with both, so `V picture` gives way there.
- **The terminal** shows both versions in `/list cores`, as `(before 1.0.0)` and `(skipped 1.1.0)`.
- **The table row** holds the version before, the skipped version, and the size and date of the `.cor.old` they were read from. They are read again when that size or date changes, in the steps T407 reads new files in. F5 opens no more files than before when nothing changed.
- **F5 repairs what the folder listing of T407 shows,** not what the index lists: when it shows the kept list, when it takes up a parked client, and after the registries were read. So a core no index lists, a core in a medium's second cores folder, and F5 without a network but with a kept list are covered. A `.cor` whose line fits costs no access. It deletes nothing; a left `.part` goes as before, for a core the index lists. The page's read of the list `cores` shows the kept list too, so it also repairs.
- **Rule 2 asks for the source record.** Without `<id>.source` the files are the person's own, and the line of a changed file waits for R, as today. A cut in the first bind of a core without a record therefore also waits for R.
- **A `.part` stays** when the old file could not take its name.
- **When both renames of a replace fail,** RETURN, B, U and DEL change nothing on that core and say that F5 sorts it out when it opens. The next opening repairs it. `core_cut()` in `corerepair.h` is the one check for such a cut; Cores and ROMs uses it too.
- **Deleting a core also deletes its `.part`,** else a whole download left by a cut would install the core again.
- **`.cor.old` and `.cor.part` without a `.cor`** are a cut update. Cores and ROMs does not offer them or the folder of that core for deletion. The files are looked at again right before each delete, as the report can be older.
- **A skip that cannot be written** leaves the record as it was: when the write fails after the file was opened, its other lines are written back. A medium that refuses that second write too loses them.
- **A version that is no SemVer** counts as newer when it is another one, as for an update. A second way back ends its skip too.

- **Memory and older hosts.** The two versions cost 48 bytes for each row of F5 and about 60 for each row of the table. A host before T412 reads a table of format 2 anew once.

Known limits:

- A download that is cut, and then a `.cor` deleted by hand on a computer before the next start: the old file comes back. Its line does not fit, so the menu comes. This is the other order of the case D4 names.
- A way back is cut, or its last rename fails, and its core is then deleted in F3: when the power goes before that delete has removed the `.cor.part`, F5 can install the version in it again.
- A way back is cut after its second rename, and the medium then refuses to store the line: the line may have to be accepted with R. After a cut update the next look repairs it.
- Without a network and without a kept list F5 repairs nothing at its first opening; the start still repairs its own core.
- A `.part` beside the `.cor` of a core that no index lists stays until the core is deleted or the file is removed in F3.
- The repair reads no file (D4). When a person swaps the files of a core with a source record by hand, renaming the old one to `.cor.old`, the line follows the new file unchecked.
- A board without a clock can give the old and the new file the same date. With the same size as well, the line counts as fitting and the core starts, but the line keeps the SHA-256 of the old file. F5 can also show the two versions the other way round, and the search for a missing ROM can go by the other version, until the table reads the core again.
- When the line of a cut update follows only in memory, because the medium refuses to store it, the core starts, and the start log has no line of the repair.
- An `<id>.update` that is changed by hand on a computer shows in F5 only when the `.cor` or the `.cor.old` changes, or the table is made anew.

Proof, in `tests/hostapp` where no other folder is named:

| Scenarios | Test |
|---|---|
| S1, S3, S4, S6, S7, S2 without the emulator, D5's table row | `test_regclient.cc` |
| S5: help line, question and mark at 480p, nothing cut | `render/render.cc` |
| S5: key and operation do the same; list, questions, a refusal without a version before | `test_hostops.cc` |
| S5: the terminal's list names both versions | `apps/terminal/tests/test_terminal.cc` |
| S5: the page's row, both versions and the button | `tests/hostweb/check_f5.js`, `tests/hostweb/views.py` |
| S7, both ways of F3 | `test_txp_host.cc` |
| S8 | `test_coremaint.cc` |

Negative controls in `run_regclient.sh`: `rc_no_repair` (without D4 the direct start stops) and `rc_deleted_comes_back` (the repair does not ask for the `.part`).

S6 on the real host image in the emulator, 2027-01-01 (a stick with the core of a direct start, its files as the cut leaves them, one power-on each; run by hand, no script in the tree):

| Files | The host's log | Started |
|---|---|---|
| no cut, `.cor.old` beside it | no line of the repair | yes |
| `.cor.old` and `.cor.part`, no `.cor` | `was cut in a replace; the version before is back` | yes |
| the new `.cor`, its line not saved | `was cut in a replace; its menu line follows the file` | yes |
| a way back cut after its first rename | both lines | yes |
| Control: only `.cor.old` (deleted by hand) | `decision Auto core: file missing` | no, the menu |
| Control: a changed `.cor` without a source record | `decision Auto core: file changed (press R to check it)` | no, the menu |

S2 and S5 on the real host image in the emulator (ue2emu v0.8.2 with its network, the registry on GitHub), 2027-01-01, run by hand, no script in the tree:

| Run | Steps | Seen |
|---|---|---|
| PET, 480p60 and 1080p60 | 0.5.0 installed; RETURN; B; U; `/previous pet` in the terminal | 0.6.0 with 0.5.0 before; 0.5.0 and the mark `skipped`; U asks nothing and changes nothing; the board's question, then 0.6.0 and no skip |
| NES, 480p60 and 720p60 | 0.4.0 installed, 0.3.0 before, the registry has 0.5.0; B; U | 0.3.0 and the mark `update`, because 0.5.0 is newer than the skipped 0.4.0; then 0.5.0 with 0.3.0 before |

In each run the menu line kept its name and place, and the save stayed. The 720p60 run used the build before the last changes of wording.

`ux-review` of S5 on these pictures: the footer said `B go back` also when B changes to the newer version; it says `B change` now. The second look passed. The page with the selected row is judged by `check_f5.js` only.

On a C64 Ultimate (XC7A50T), 2027-01-02, by hand: this host and its `registry.u2a`, the host loaded over JTAG into RAM, the registry on GitHub, one stick with 15 installed cores. Only the PET was changed. The folder was listed over FTP after each step. These steps ran on the build before the last change, which moves the line `a cut update: repaired` of the start log behind the start of its record.

| Steps | Seen |
|---|---|
| PET 0.2.0-dev installed; RETURN | 0.6.0, with 0.2.0-dev before; `pet.cor.old` is the old file byte for byte |
| B, answered with no | `Not done. Nothing was changed.` |
| B, answered with yes | `pet.cor` is the old file byte for byte; the mark `skipped`; `pet.update` holds `skip=0.6.0`; the menu line keeps its name and place |
| U | asks for 13 cores, as many as rows with the mark `update`; the PET has the mark `skipped`. Answered with no, so the update of the others did not run |
| RETURN on the skipped row | 0.6.0, no skip |
| DEL | the question names both versions; both files, the source record and the menu line are gone, the five ROMs stay. There was no `pet.update` at that point |

The starts, on the same day with the final build, by a load over JTAG, not by a power-on. 0.2.0-dev and 0.6.0 stand for the files of the PET; they were renamed over FTP into the state a cut leaves.

| Files before | Line before | The start log | Files and line after |
|---|---|---|---|
| S6, an update cut after its first rename: 0.2.0-dev as `.cor.old`, 0.6.0 as `.cor.part`, no `.cor` | 0.2.0-dev | `a cut update: repaired`, `start from here` | `.cor` is 0.2.0-dev, the line fits it |
| S6, an update cut before its line is saved: `.cor` 0.6.0, `.cor.old` 0.2.0-dev | 0.2.0-dev | the same | files unchanged, the line follows 0.6.0 |
| S6, a way back cut after its first rename: `.cor.old` 0.2.0-dev, `.cor.part` 0.6.0, no `.cor` | 0.6.0 | the same | `.cor` is 0.2.0-dev, the line follows it |
| A way back cut before its line is saved: `.cor` 0.2.0-dev, `.cor.old` 0.6.0 | 0.6.0 | the same | files unchanged, the line follows 0.2.0-dev |
| No cut: `.cor` 0.6.0, `.cor.old` 0.2.0-dev | 0.6.0 | `start from here`, no line of a repair | unchanged |
| Control: as the fourth row, without the source record | 0.6.0 | `decision Auto core: file changed (press R to check it)` | unchanged, the menu |

In the five starts of a core, a core answered over the network afterwards. Nobody looked at its picture.

A download that is interrupted, the same day with the final build: Game Boy 0.4.0 as the auto core on a second medium, an SD card (FAT32) in a USB reader, beside the stick of the other tests.

| Step | Seen |
|---|---|
| RETURN for 0.5.0; at 45 % (1,542,144 of 3,390,500 bytes) the FPGA was configured anew over JTAG, which stops the host | `gameboy.cor.part` is on the card with a size of 0 bytes |
| The host loaded again | it starts `gameboy.cor`, which is 0.4.0 byte for byte; no line of a repair |
| F5 | the `.part` is gone after the registries were read; the row still offers the update |
| RETURN | 0.5.0 is the file of the release, `.cor.old` is 0.4.0 byte for byte, the line follows |
| The button `Change to 0.4.0` on the page, then yes | 0.4.0, the mark `Skipped`, `skip=0.5.0` |

Real power cuts, the same day with the same card and the final build: the outlet of the board was switched off while the files were in the state named. For the second and the third cut `registry.u2a` was a test build that waits 40 s between the renames; it was replaced by the normal one before the next start.

| Power cut | Files after it | Next start of the host over JTAG | F5 |
|---|---|---|---|
| During the download, at 40 % | 0.4.0 byte for byte, the `.part` with a size of 0 bytes | `START the core` with 0.4.0, no line of a repair | removes the `.part`; the update to 0.5.0 works |
| In the update, after `.cor` became `.cor.old` | no `.cor`; `.cor.old` and `.cor.part` | `a cut update: repaired`, 0.4.0 byte for byte, then `START the core` | the update to 0.5.0 works |
| In the way back, after its first rename | no `.cor`; `.cor.old` and `.cor.part` | the same | the same |

From this card reader the Game Boy core itself did not run: its application stopped with `This core cannot be started`. That is not T412: the released host 0.3.10 shows the same with the same file after a power-on, and the same file runs when it is started from the USB stick. `medium_root()` in `coreapp/src/mediumwait.cc` knows `/USB1`, but not the name `/USB1L1` of a slot in a reader, so the core does not wait for it.

Also on the board: `/previous gameboy` in the terminal changes back after its question. Cores and ROMs does not list `gameboy.cor.old` among the files of no core. Deleting the core with the operation of the File Browser names the version before in its question; no keeps both files, yes removes both.

Not tested on a board: U with an update to install; a board with an XC7A100T. The card's file system was not checked after the power cuts. T412 and T419 (#593) together were built and ran their unit tests only.

## §6 Question for Alex

- **Q1** Does every update in F5 keep the version before, or only those of cores with `Auto update` on? Answered 2027-01-01: every update (D1). It costs the size of the core once more, 3 to 5 MB for most.
