# T413 — A patch with `Auto update` on is up to date at power-on, together with the firmware it needs

**Status:** PROPOSED (2027-01-01).
**Repo:** trx64-mc/sdk-foundation first (`host/app/lib`), then the copy here; TRX64U-MultiCore: the registry app, the web page, tests, manual. No gateware, no registry change.
**Number:** T413 (T411 in #576 until 2027-01-01; that number went to another spec).
**Origin:** The answer on #576 (2027-01-01), signed by Claude after going through T405 with Alex: "Stage 2: patches such as PRKL. A new patch can need a new base, so both have to be treated as a pair. The details are still open." Alex, #550, 2026-12-30: "This should go for cores but also core+patch (e.g. I want Jusii PRKL in a specific version)". Asked on #576 whether both stages should be specified beforehand, Alex, 2027-01-01: "Absolutely yes".
**Depends on:** T405 (the switch, the check, the limits), T412 (the version before, the skip, the repair), T374 and T379 (makers' firmware and patches in F5), T408 (a patch that does not fit). Code read at `9ed7f55cd`; `regclient.cc` is the one in `apps/registry/src`.
**Milestone:** M3.
**Architecture:** PASS with notes (2027-01-01, second look; the first was a FAIL), 10 findings answered in D1 to D5, S6 and S10 to S12. D7 came after it (Alex's answer to Q1); PASS with notes on the second look, 11 findings answered in D3, D4, D7, S6, S7 and S13.

Third of three: T412, T405, T413. Specified now so that stage 1 does not have to be changed for it; built after T405 has passed on the board.

Open (one line, as in the TODO table): PROPOSED (01-01, #550); architect PASS; both questions answered (01-01); build after T405

---

## §1 The problem

**Who:** everybody whose board starts a maker's firmware with a patch, for example Commodore 1.2.1 with `prkl`.

**What a pair is:** the patch `<id>.txp` names the SHA-256 of the bitstream it belongs to, and the firmware `fw-commodore.cor` or `fw-gideon.cor` has to hold exactly that one. F5 keeps one file per maker (T374 D5) and one per patch (T379 D6), and the registry lists the newest of each.

- **P1** T405 leaves a core that starts with a patch alone, so these people still have to open F5.
- **P2** A new patch can need a new firmware. With only one of the two replaced, the core starts without the patch. F5 has the same gap: RETURN refuses such a patch (`regclient.cc:2661`), and U renews the firmware alone.
- **P3** Two patches can share one firmware (`prkl` and `prkl-next` do). A new firmware for one leaves the other without its base.

## §2 Scenarios

```gherkin
Feature: A patch and its firmware are up to date at power-on (T413)

  Scenario: S2 - the new patch needs the new firmware, and both go back
    Given the core "fw-commodore" version "1.2.1" is installed
    And the patch "prkl" version "1.2.1s2p25" is installed for "fw-commodore" version "1.2.1"
    And the core "fw-commodore" starts by itself
    And the core "fw-commodore" has the patch "prkl" as its default config
    And the network is "up"
    And I switch Auto update of "prkl" to "On"
    And the registry lists "fw-commodore" version "1.3.0"
    And the registry lists the patch "prkl" version "1.3.0s2p1" for "fw-commodore" version "1.3.0"
    When the board is powered on
    Then the core "fw-commodore" version "1.3.0" starts with the patch "prkl" version "1.3.0s2p1"
    When the board is powered on with C= held
    Then the menu is shown
    When I press F5
    And the registries are read
    And I move to "prkl"
    # B goes back to the version before; RETURN answers its question
    And I press B
    And I press RETURN
    And the board is powered on
    Then the core "fw-commodore" version "1.2.1" starts with the patch "prkl" version "1.2.1s2p25"
```

New steps beside those of T412 §2 and T405 §2:

| Step | What it does |
|---|---|
| `the patch "<id>" version "<v>" is installed for "<firmware>" version "<v>"` | a made-up patch with its source record that names the bitstream of that firmware |
| `the core "<id>" has the patch "<id>" as its default config` | sets the default config of the core's boot menu line |
| `the registry lists the patch "<id>" version "<v>" for "<firmware>" version "<v>"` | writes the patch into the made-up index |
| `the core "<id>" version "<v>" starts with the patch "<id>" version "<v>"` | which two files the start hands over |
| `the board is powered on with C= held` | a new start on the same medium that ends in the menu |

Versions and files in the tests are made up.

| # | Solves | Scenario | Test | Where |
|---|---|---|---|---|
| S1 | P1 | The new patch fits the installed firmware: only the patch is replaced | unit; emulator | `tests/hostapp`; ue2emu |
| S2 | P2 | As above | unit; emulator | `tests/hostapp`; ue2emu |
| S3 | P2 | The patch needs a firmware the registry does not list: both files stay and start, and the start line says `No update: see F5` | unit | `tests/hostapp` |
| S4 | P2 | A newer firmware is listed and no newer patch: nothing changes | unit | `tests/hostapp` |
| S5 | P2 | One of the two downloads fails, does not unpack or has no room: both old files start together | unit | `tests/hostapp` |
| S6 | P2 | The power goes after each of the four renames of D3, or after each rename of a way back with both: old with old or new with new starts, never the firmware alone. Negative control: without D4 the firmware starts without its patch | unit, a cut per rename, at power-on and with F5 opened first | `tests/hostapp` |
| S7 | P3 | Another installed patch fits the present firmware and not the new one: both firmware versions are there after the pair update, each starts with its patch and with its settings, and the kept one has a menu line of its own; the hash of the old file was read before the update | unit; emulator | `tests/hostapp` |
| S8 | P1 | Auto update of the patch is Off, or the line starts the firmware without a patch: no connection is made | unit | `tests/hostapp` |
| S9 | P1 | The new patch has an ESP32 question: it is asked as today, before the start | unit | `tests/hostapp` |
| S10 | P2 | In F5, RETURN on the patch's row and U (Update all) replace the pair of S2 as well. U leaves a firmware out when an installed patch fits it and no pair is due | unit | `tests/hostapp` |
| S11 | P2 | After going back with both, F5 shows the old firmware version, and U brings neither the skipped patch nor the newer firmware. A later patch for that firmware brings both | unit | `tests/hostapp` |
| S12 | P1 | The switch, and the versions before, move with the MultiCore folder | unit | `tests/hostapp` |
| S13 | P3 | The last patch that needs a kept firmware is removed, or updated twice (after the first update `.txp.old` still needs it): the kept firmware and its line go. A file that a person renamed, copied or put there is never deleted, nor one that is the default or was started last | unit | `tests/hostapp` |
| S14 | P3 | The power goes before the kept firmware has its name, its settings or its line: the pair that was updated starts, and the next run finishes the rest. Negative control: when `.cor.old` is replaced before the rest is finished, the kept firmware is lost | unit, a cut per step | `tests/hostapp` |
| S15 | P1 | The real `prkl` updates itself; a pair, once the author and the maker have published one | start log | board |

## §3 Decision

Agreed on #576: a patch and its base are treated as a pair. How is proposed.

- **D1 The switch is on the patch's row** and is T405's, in `<patches folder>/<id>.update`. The step that tidies the patches folder takes `.update` and `.txp.old` along (`host/app/lib/mcmove.cc:763`). Switching it on asks once and says that the firmware under the patch is replaced with it when a new version needs that. A maker's firmware has no switch: it never updates itself alone, because that could leave its patch without a base.
- **D2 One function decides what is replaced,** and F5 (`cores.install` on the patch's row, and U) and the power-on call it. At power-on it runs when the line about to start has this patch as its default config and T405 D2 holds for it. It is about an installed patch: a first install stays as today, also without its firmware (T379 D7). The listed version is newer than the installed and the skipped one (`patch_newer`; RETURN ignores the skip, T412 D3), and:

  | The new patch names | Then |
  |---|---|
  | the bitstream of the installed firmware | the patch alone is replaced |
  | the firmware and version the registry lists now | both are replaced; the old firmware stays when another patch needs it (D7) |
  | anything else | nothing; `No update: see F5` |

  The index has the firmware's name and version for a patch, but no bitstream for a firmware's row; D3 compares the bitstream after the conversion. U no longer renews a firmware alone when an installed patch fits the present one; RETURN on the firmware's row still does, as today. Two places refuse a pair today and change: `regclient.cc:2661` and the page's button (`host/app/lib/regrow.h:26`).
  The firmware is replaced only when it is the file F5 installed (`fw-<maker>.cor` with its source record). A renamed copy gets the first case only.
- **D3 Everything is fetched and checked before anything is replaced.** The patch comes as `.txp.part`. The firmware is downloaded, unpacked and converted (T374 D7) into `.cor.part`; its bitstream has to be the one the patch names. Then four renames, the firmware's last one at the end: `.cor` to `.cor.old`, `.txp` to `.txp.old`, `.txp.part` to `.txp`, `.cor.part` to `.cor`.
  The converter (`hc_convert_quiet`) replaces its target itself today; for this it has to stop before that (`host/app/lib/host_core_flow_convert.cc:272`). Then the version in the firmware's `.source` follows, and its `.update` gets `old=<version>` before the first rename, here and at every other replace of a firmware, because the version of a maker's firmware stands in no `.cor`. A cut before `.source` is written leaves the old number, and F5 offers the version once more; taking it then costs the version before.
- **D4 The repair** is T412 D4 for both files, the firmware first. One rule is added: when the patch does not fit the firmware but fits the `.cor.old` or `.cor.part` beside it, and `.txp.old` fits the firmware, `.txp` becomes `.txp.part` and `.txp.old` takes its name again. The host also asks when the patch the line wants does not resolve, not only when the firmware's file does not fit its line, and resolves it again after the repair; so a second cut during the repair is covered too. So a cut anywhere before the last rename gives the old pair, and after it the new one. Left `.part` files go only after both files are repaired, in F5 too. This replaces `patch_clean` (`regclient.cc:2617`), which puts the new patch first and deletes `.txp.old` at every read.
- **D5 The way back** is `cores.previous` on the patch's row. When `.txp.old` fits the present firmware, only the patch goes back; when it fits `.cor.old`, both go back, the firmware first, so that D4 gives the old pair after every cut; else it is refused with the reason. The patch's version is skipped as in T412 D3. When the firmware goes back too, its version in `.source` is swapped with `old=`. The firmware needs no skip of its own: the old patch fits the old firmware, so U leaves it alone (D2).
  For this, `.txp.old` and the firmware's `.cor.old` stay after an update too. This extends T412 D1 to both, in F5 as well.
- **D6 The start** is decided again after an update, because the new patch can have an ESP32 question (`hc_config_asks`). The check and the download keep T405's limits. A pair takes longer: the zip is 6 MB (Commodore 1.2.1) or 13 MB (Gideon 3.16), about 1 to 2.5 minutes with the patch at 95 KB/s (calculated), and the conversion is not measured. The limit for it follows a measurement, as T405 D4.
- **D7 Two patches that need different firmware: both versions stay.** Alex, 2027-01-01, #576: "Why not keep both? The patches define the gateway revision they need, the autoupdate task could do a recursive lookup and only if a gateware revision is not required it can be deleted."
  - **Needed** is a firmware whose bitstream an installed `.txp` or a `.txp.old` names. A patch names its bitstream itself and never another patch, so one pass over the patches folder is the whole lookup.
  - **Keep:** after every replace of a firmware, in a pair or by hand, a `.cor.old` that another installed patch needs gets a name of its own, for example `fw-commodore-1.2.1.cor`. Nothing is kept when a boot menu line has that bitstream already (`bits_in_menu`, `host/app/lib/regclient_board.cc:214`), for example a copy the person made. The host remembers that hash by path (`hc_ebitsha`, `host/app/lib/host_core.cc`), so it has to forget it when the file is replaced. A file that is there is never taken over; the next free name is used.
    The steps: the mark `kept=` with the file's size and date in the `.update` of the new name; the rename; the settings, copied from the old name because a maker's firmware finds them by its file name (T304; T382's copy needs the file to be there); the menu line `Commodore 1.2.1` with that patch as its default config, in one save. A step that is done is skipped, so the next run finishes a cut, at power-on or in F5, and always before a `.cor.old` is replaced.
  - **Delete:** when nothing needs a kept firmware any more, its line goes first and then the file. This is checked after a patch was replaced or removed. Only a file whose size and date match its mark is deleted, not while its line is the default or was started last, and not when the patches folder was not read whole (the host lists 16, `host/app/lib/host_core_txp.h:18`). DEL on a patch removes its `.txp.old` and `.update` too. The settings stay, as after DEL in F5.
  - The way back (D5) takes the kept firmware when `.txp.old` fits that one and not `.cor.old`; its line goes and it gets the name `.cor.old` again first. While that line is the default or was started last, the way back is refused with the reason.
  - A line that starts a kept firmware updates its patch only while the new one fits that firmware; else the start line says `No update: see F5`. When F5 installs such a patch, it says which line starts it.
  - Replaced: no pair update while another patch needs the old firmware. One patch that is no longer maintained would have stopped the updates of all others.
- **Room:** both files twice, each kept firmware once more (about 9 MB), and for the moment the zip with the unpacked firmware (about 22 MB for Gideon 3.16, T374 §5). Without it there is no update.

## §4 Out

- A maker's firmware that updates itself without a patch.
- A choice of older firmware versions in F5. More than one version is there only because a patch needs it (D7).
- **A pair frozen in one version** (Alex's example, PRKL) needs nothing new: with its switch Off the patch stays, and D7 keeps its firmware when another patch moves on. By hand in F5 a firmware can still be replaced, as today.
- Patches for cores that are not a maker's firmware (T379 §4).

## §5 Decisions taken while building

(none yet)

## §6 Questions for Alex

- **Q1** Another installed patch would lose its base: update, or not? Answered 2027-01-01: update, and keep both firmware versions (D7).
- **Q2** Does one switch on the patch cover the firmware too? Answered 2027-01-01: "Agreed" (D1).
