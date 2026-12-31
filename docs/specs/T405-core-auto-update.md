# T405 — The core that starts by itself at power-on is up to date, when its registry entry asks for it and the user allows it

**Status:** PROPOSED (2026-12-31). A proposal for review; nothing is built.
**Repo:** trx64-mc/sdk-foundation: the host's shared code (`host/app/lib`: `direct_phase`, the port of `https`, the setting, the operations), which comes here by `tools/foundation_sync.py`. TRX64U-MultiCore: the registry app (`apps/registry`), the web page, the tests, the manual. trx64-mc/registry: one optional field. chrisgleissner/ecru: one input in its release job. No gateware, no core application, no ESP32, no change for cores built on the SDK.
**Number:** T405.
**Origin:** #550 (chrisgleissner, 2026-12-29). Alex there: "The core asks", "The user allows it: one setting in F8, `Allow cores to update themselves`, off by default", "The host does the update before it starts the core", "Keeping the previous version, with a way back to it in F5, comes first". Written by Christian on Alex's invitation (2026-12-30).
**Depends on:** host 0.4.0. Read at tag `v0.4.0` (`bc311c3b7`); file and line numbers are of that tag. It is built on what `integration` (read at `22c3d6502`) has for 0.4.1: T389 (one interface for board, page and terminal), T391 D6 (which test entries F5 lists) and T404 (USB recovery, `RegClient`), and after T404.
**Milestone:** M3.
**Architecture:** PASS (2026-12-31, the author's review agent by the skill `architecture-review`; FAIL on the first draft), 11 findings and 3 notes worked into the text. A second, adversarial review: 7 major findings and 1 more at the re-check, worked in too. Not yet reviewed by Alex.

Open (one line, as in the TODO table): PROPOSED (12-31, #550); 6 questions to Alex (§7); then M0 (times on the board), registry field, host

---

**In short.** At power-on the host looks at the registry entry of the one core it is about to start. If the entry asks for updates, the F8 setting allows them and a newer release is listed, the host installs it with F5's own code and starts it in the same
power-on. Anything that goes wrong starts the installed version. The replaced version stays beside the new one, and F5 can go back to it; a core taken back stays as it is until the user updates it by hand. Only cores (`.cor`) update themselves in this version. Makers' firmware, patches and the host stay as they are today.

## §1 The problem

Below, "entry" is an entry of the registry and "line" a line of the boot menu.

Ecru is a C64 core that is released almost every night. Its user has it as the auto core, switches the machine on and never opens the menu. Today that user runs the version of the day it was installed, until F5 is opened and the update accepted. The same holds for every core in the registry that is started directly.

Four versions have to be kept apart: the newest one its author released, the newest one in the registry's index, the newest one this board may take (its FPGA part, the rules of D2), and the installed one. The host can only ever see the last three.

- **P1 The update needs a person.** `direct_phase` (`hostui.cc:5603`) decides and starts; the registry is read only by F5.
- **P2 Not every core may be changed without a question.** Neither the user's consent nor the author's wish is stored anywhere. A core on the medium can also be a build of the user's own, a renamed copy kept on purpose, a core of another registry, or the base of a patch. A patch (`.txp`) fits by the SHA-256 of the
  base's bitstream; when the base changes, an unattended start leaves the patch out without a word (`hc_entry_config_resolve`, `host_core_txp.cc:222`).
- **P3 The network takes time, or does not answer.** The direct start does not wait for the network. TLS needs the time, and the board has none after power-on (`rtc_dummy.cc`). F5's limits are made for a person who watches: NTP 25 s, connection 10 s, no data 20 s, 4 tries, and no limit for a whole download.
- **P4 A cut replace is repaired only by F5.** `fetch` renames `<id>.cor` to `.cor.old`, then `.cor.part` to `.cor` (`regclient.cc:2320`, `:2326`). A power cut between the two leaves no `<id>.cor`; a cut before the boot menu line follows gives "changed". Both stop the direct start, and `clean_cut` (`regclient.cc:1587`) runs only after F5 has read an index.
- **P5 There is no way back.** The old file is deleted after the replace, and the index has no address for older versions. An update at every power-on would also undo a way back at the next one.
- **P6 The author cannot ask for it.** The registry refuses an unknown field (`tools/entry.py`), and a core's release job writes the whole entry anew each time.

What is there and works: the way from a release to the index needs nobody. Ecru's releases with a `.cor`, measured from "published" to "index uploaded": 7:36 (12-31), 8:45 (12-30), 2:13 (12-29, by hand). Most of it is waiting for a runner of GitHub's. The index is not cached (`cache-control: no-cache`).

## §2 Scenarios

"Starts" always means: with no key pressed, in the same power-on.

```gherkin
Scenario: S1 - five days with Ecru, nobody touches a key
  Given the setting is on, Ecru A is installed from the registry and is the auto core, and its entry asks for updates
  When  the board is switched on with A in the index                        Then A starts
  When  it is switched on with B in the index                               Then B is installed and starts
  When  it is switched on with B still in the index                         Then B starts, nothing is downloaded, and no core file, record or menu line is written
  When  it is switched on with C in the index and no network                Then B starts
  When  it is switched on with network again and D in the index (C never seen)  Then D is installed and starts
  And   the line keeps its name, its place and its default config, and `ecru.cor.old` is B
```

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P1 | Above. | the client: unit test; the whole start: emulator, with the made-up TLS registry of `emu_t379.py` | `tests/hostapp`; emulator |
| S2 | P1 | Boot behaviour `Auto` updates the core of the default line, `Last` the one started last. | unit test | `tests/hostapp` |
| S3 | P2 | A new installation, or a host updated from 0.4.0: the setting is off, and a direct start makes no connection and takes as long as today. | unit test; start log | `tests/hostapp`; board |
| S4 | P2 | The entry does not ask, asks no longer, or the field is not `true`: the installed version starts, nothing is downloaded. | unit test | `tests/hostapp` |
| S5 | P2 | A start from the menu, a core's own restart, a core's way back to the menu, `boot=menu`, C= or fire held, the setup wizard: no check, all as today. | unit test of the start's sequence | `tests/hostapp` |
| S6 | P2 | No update for: a core without a source record or of a removed registry; the same id on another medium than the line's; a renamed copy; a version that is the same, older or cannot be compared; an entry that is hidden or gone. | unit test, one row each | `tests/hostapp` |
| S7 | P2 | The core starts with a patch, or is a maker's firmware: base and patch stay byte for byte as they are, also when the index has newer ones. | unit test | `tests/hostapp` |
| S8 | P3 | No address, no time, name not found, TLS refused, HTTP 404, a server that stops answering: the installed version starts within D5's limits. The next power-on with a network updates. | limits: unit test of `https` with its fake port and clock (`https/stub.cc`); sequence: unit test; no address and 404 also in the emulator | `tests/hostapp`; emulator |
| S9 | P3 | A line too slow for D5's limit is given up after 20 s, a download that slows down later after 180 s at the most. | unit test with the fake clock | `tests/hostapp` |
| S10 | P3 | C= or fire during the check or the download: the menu comes, the installed core is unchanged and starts with RETURN. | unit test; emulator | `tests/hostapp`; emulator |
| S11 | P3 | The screen names the core, says that it looks for an update, and shows the percentage. After a failure the start line names the reason in a few words. `ux-review` PASS. | emulator pictures | by hand |
| S12 | P4 | Wrong size or SHA-256, not a `.cor`, a `.cor` for the other FPGA part, no room: the installed file is untouched and starts, no `.part` stays. | unit test | `tests/hostapp` |
| S13 | P4 | The power goes at any file operation of the replace. At the next power-on, without a network, the old or the new version starts, whole, and its line fits; also on a USB stick that comes up late, and when F5 opens before the next direct start. Negative control: without D6's repair the direct start stops. | unit test with a cut after every operation | `tests/hostapp` |
| S14 | P4 | Three updates in a row: there is one `.cor`, one `.cor.old`, no `.part`. The core's folder (settings, ROMs, saves, configs), the other cores and the other lines are as before. The host's flash image is not written. "Cores and ROMs" shows `.cor.old` with its core, not as "belongs to no core". | unit test | `tests/hostapp` |
| S15 | P5 | B replaced A. F5 goes back to A. Two power-ons later A still starts, although B and then C are in the index; U leaves the core out. RETURN on the row installs C, and from then on it updates itself again. Going back and forward again leaves B held, and RETURN then only ends the hold. Negative control: without the hold, B is back at the next power-on. | unit test; emulator | `tests/hostapp`; emulator |
| S16 | P5 | The power goes during the way back, also with a menu that cannot be saved at the next start, or with F5 opened first: A or B starts, its line fits in the end, and nothing updates it by itself. A `.cor` deleted by hand while its `.cor.old` is there, with or without the `.part` of a cut download, stays deleted: "missing", as today. | unit test with cuts | `tests/hostapp` |
| S17 | P5 | The way back works from the board, the web page and the terminal client. | the operation register's tests | `tests/hostapp`, `tests/hostweb` |
| S18 | P6 | The hosts 0.3.5 to 0.4.0 read an index with the field and give the same rows as without it. | `old_readers.sh` (T379 S4) | `tests/hostapp` |
| S19 | P6 | The registry takes `autoupdate = true` in an entry of the kind `core`, refuses another type and another kind, and writes it into the index only when it is set. A release job that does not name the core makes an entry without it. | registry tests | registry CI |
| S20 | P1 | The real way: Ecru releases by itself for three nights, and the board starts the new version each morning. | board, start log | Christian |
| S21 | P3 | M0: the times of D5 on a C64 Ultimate, by cable and by WiFi, 10 cold starts each. Every one reaches the index within D5's limits, else the limits change. Before the build. | board, start log of a test build | Christian |

Tests that need a release use made-up entries and files; none depends on GitHub or on Ecru. What the tests need first:

- `direct_phase` is empty in the test build (`hostui.cc:5723`). The sequence of D4 and its limits go into a module without hardware, as `directboot.cc` is one, and the unit tests run that.
- The RAM disk of `test_regclient.cc` gets file dates, a stop after file operation n, and a clock. Its `boot_add` stores a fixed date today.
- The emulator script takes the direct start from `emu_t135_direct.sh` and the made-up registry from `emu_t379.py`.

## §3 Decision

**What is agreed in #550:** the author asks, the user allows (one F8 setting, off), the host updates before the start, no network or a timeout starts the installed version, the previous version is kept with a way back in F5, no trial count and no automatic fallback. **Everything else below is proposed.**

- **D1 The subscription is the source record that exists.** F5 writes `<cores>/<id>/<id>.source` for a core it installs, and offers updates only for a file that has one. That record already says "this file follows that entry of that registry". An update at power-on is the same update with nobody asking. No list of subscriptions is added.
- **D2 When a core is updated.** All of these hold, else the installed version starts:
  1. The F8 setting is on, and `direct_phase` has decided `DB_START` (not `direct_restart`, not a start from the menu).
  2. The start uses no patch, and the line has none as its default. Changing the base could take the patch away.
  3. The file has a source record, its registry is in the list of F8, and the path F5 would replace is the path in the line, letter for letter (not only the same id).
  4. The entry in that registry's index is a core with `autoupdate`, and F5 would list it (`listed`, "Show test entries").
  5. The core is not held (D7).
  6. `semver_cmp` says the entry is newer. F5 also offers a version it cannot compare; unattended that is not enough. Ecru's `2026.1231.1` compares.

  Skipped versions do not matter: the index has only the newest. The rules are one function in the registry client beside `bind_row`; the screen has none of its own.
- **D3 `autoupdate = true` in the registry entry.** Optional, only for the kind `core`, in the index only when set. It says that the author finds unattended updates right for this core. It gives no permission: without the F8 setting it does nothing. The index stays `format: 1`; released hosts pass over an unknown key (`parse_index`).
  `publish-entry.yml` gets an input for it, a list of core ids as `maintained` is, and hands it to both of its jobs. An entry says what its last release said, so an author withdraws it by leaving it out. Lost: keeping the old value when the input is missing (a second place that decides).
- **D4 The same code as F5, one registry read.** A new method of `RegClient` takes the path of the `.cor`, reads the index of that core's registry only, applies D2 and calls `act()`. It does not write the kept list (`registry.idx`), which F5 needs whole; when there is nothing new it writes only the kept TLS sessions, as F5 does.
  It runs on a task of its own, so that `direct_phase` can draw the text line and read the keys. F5 reads the index that way (`read_task`, `host_core_dl.cc:275`); that `act()` runs there too is new. Until the task has ended, `direct_phase` touches neither the client nor the menu nor a file, and nothing starts and no menu comes before that end.
  A `registry.u2a` that is missing or not of this host's build means no update.
  `act()` changes in two places, for F5 too: the check of the FPGA part that `boot_add` makes after the replace is made on the `.part` before it, and the source record is written only when its text changes, so a cut in an update cannot empty it. If the menu cannot be saved, the new version starts all the same, and D6 mends the line at the next start.
- **D5 Limits.** They count from the end of the key window and apply to this start only; F5 keeps its own.

  | Wait | Limit | Basis |
  |---|---|---|
  | for a network address | 8 s | not measured (M0) |
  | for address and time (NTP) together | 15 s | lwIP waits up to 5 s before it asks (`https_board.cc:22`); not measured (M0) |
  | then for the index | 12 s | github.com 2 to 4 s (#437), the file host 0.4 s with a kept session (T330 S6), up to 4 s assumed without, the index 42 KB at 95 KB/s 0.5 s: 3 to 9 s |
  | the download | 180 s, and from second 20 on its average must be enough to end within them | Ecru 3.5 MB (50T) 37 s, 5.2 MB (100T) 54 s, the biggest core of the registry 5.4 MB 56 s, calculated with the 95 KB/s measured on the board (T330) |

  Today the waits are fixed numbers in `https_board.cc` (NTP, connection) and `https.cc` (head, data), and only the reads can be cancelled. The port of `https` gets an end time and a cancel that the NTP wait and the connection look at too. Name lookup is lwIP's own and cannot be cut: a name that is not answered takes up to about 14 s (4 tries, 2 servers, calculated from `dns.c`),
  and C= waits as long. That case is rare: the time comes from a server found by name, so a dead name server ends at the 15 s.
  Nothing is tried again before the next power-on; within a download the present resume stays. The numbers follow M0.

  What a start costs then, calculated: setting off 0 s. Nothing new: address and time, plus 3 to 9 s. No network: 8 s. A network without internet: 15 s. A new Ecru: about 45 s (50T) or 65 s (100T) plus address and time, and then the copy into the flash that every new core needs at its first start, 22 to 26 s (T358 D17).
- **D6 The replaced file stays, and a cut replace is repaired before the start decision.** `<id>.cor.old` is not deleted any more after a replace, and `clean_cut` leaves it when `<id>.cor` is there. So there is one older version of every downloaded `.cor` that was updated, by F5 or at a power-on. The next replace deletes it first, as today. DEL removes it with the core, and "Cores and ROMs" counts it to its core (`coremaint.cc`).
  The renames and their repair move into one shared source that the registry app and the host both use. The host repairs the core it is about to start each time `directboot_look` looks at it, as soon as its medium is there and before "missing" or "changed" is decided, with the setting on or off. In this order:
  1. `<id>.cor` is missing, `.cor.old` **and** `.cor.part` are there, and the core has no line or its line has the size and date of one of the two: the replace was cut, and the old file takes its name again. Both cuts leave a `.part`, and the line then names one of the two. Where that is not so, a person has deleted the core, and it stays deleted.
  2. The size and date in the line are not those of `<id>.cor`, but those of `.cor.old` or `.cor.part`: only the line is behind, and it follows the file.
  3. A `.cor.part` beside a whole `<id>.cor` becomes `.cor.old` when it is the file the line named and there is no `.cor.old`; else it goes. This waits until the line on the drive fits: when the menu could not be saved, the next start needs the file to see what happened.
  4. Anything else is "missing" or "changed", as today.

  F5's `clean_cut` runs the same rules. It keeps one step of its own: with neither `<id>.cor` nor `.cor.old`, a `.part` whose SHA-256 is the entry's takes the name.
  This holds as far as the medium keeps what it has confirmed: FatFs has no journal, and the USB driver sends no flush (`usb_scsi.cc:927`). "Older" means "installed before", not "known to work": after two bad releases in a row the older version is a bad one too.
- **D7 The way back holds the core.** The new operation `cores.previous` runs D6's repair, refuses with a message when there is no older version, asks, puts an empty file `<id>.hold` beside the source record, then swaps the two files by way of `.cor.part` and refreshes the line. A rename that fails is taken back, as `fetch` does it. A cut in the swap ends in D6's repair, and the hold is already there. A held core is not updated at power-on and not by U; its row says so.
  RETURN on the row (and D) installs the version in the index and then removes the hold; a cut between the two leaves the core held, which RETURN ends. When that version is installed already, it only removes the hold. Used twice, the operation swaps back, and the hold stays. DEL removes the file with the record.
  A file of its own, because the record is written in place: a cut there would empty it, and an empty record ends the updates without a word. Lost: remembering only the bad version. With a release every night the next one would come in the morning, although the user has just chosen the old one.
- **D8 The setting** `Allow cores to update themselves`, Off or On, default Off, in F8 beside the boot settings, stored in `host.cfg`, and set by `settings.set` with the name `coreupdate`. No switch per core: only the core that starts by itself is ever updated, so there is nothing to choose between, and D7 stops a single one.
- **D9 Screen and keys.** The text line of the direct start says `Ecru: looking for an update`, then `Ecru 2026.1231.1: 43 %`; its second line `C= or fire: menu`. C= and fire do what they do in every direct start: they bring the menu, and end the attempt. The key works until the download is checked (D5 has the one exception); the renames are not interrupted.
  If the update did not happen, the second line of the start line says why while the core is prepared (`No update: no network`); the start waits for nobody to read it. A core without a source record or with a hold says so there too, when the setting is on. The start log has the details.
  F5 has the way back on its page, on a key the UX review picks. The list `cores` gets two fields, the older version and the hold, so that board, page and terminal show the same.
  Page and terminal are not up yet during a direct start, today as then: nobody can follow or stop the update from there.

### Alternatives

| Alternative | Why not |
|---|---|
| A subscription as an object of its own (list of subscribed cores, with channel and version) | The source record is that already, one per file. A second place could contradict it. |
| The line carries the subscription | F5 updates files, and also cores without a line. The line knows neither registry nor version. |
| Several installed versions of one entry, managed by F5 | Needs a file name per version and a rule which one a menu line means. A renamed copy does it today (§6). |
| Base and patch as one bundle that is resolved together | Needs a search for versions that fit each other, for two patches in the registry. D2.2 keeps every combination as it is. |
| Update after the start, for the next time | The new version is always one start late, and the core would need a client of its own. |
| Read the index only once a day | Needs a stored time, and misses a release of this morning. The read costs 3 to 9 s and only who switched it on pays it. |
| `previous.cor` in the core's folder (#550) | `.cor.old` is there, is what a cut replace needs anyway, and saves one rename that can be cut. |

### What other versions see

| | |
|---|---|
| Host 0.4.0 or older, new index | as today (S18) |
| Host 0.4.0 after a newer one | does not know the hold: F5 offers the update, nothing is updated unattended. Its F5 deletes `.cor.old` and leaves `<id>.hold`: a core updated there is still held on the newer host, and its row says so. |
| New host, a core with no `autoupdate` | as today, plus the way back in F5 |

Room: a core takes twice its size once it was updated (Ecru 7 MB, on the 100T 10.4 MB) and three times during an update. The present check for room stays; without room the installed version starts.

Trust does not change: TLS, the registry's signed entries and the SHA-256 of the index, as in F5. What is new is that nobody looks at an update before it runs. An author who can publish reaches every board that allows it, at its next power-on. That is why both sides have to say yes.

### Order

1. M0 (S21). 2. The registry's field and workflow (S19); its tools need Alex's review. 3. Ecru moves its pin of `publish-entry.yml` and names itself in the input. 4. The host: sdk-foundation first, then the sync, the registry app, the page and the tests here. Steps 2 and 3 change nothing for users until 4 is out.

## §4 Out

- Trial count, a core's sign that it runs, automatic fallback (Alex, #550). A core that does not start needs C= and F5. Who does not go back after a bad release has lost the last good one at the update after the next; a renamed copy keeps it (§6).
- Updates of makers' firmware, patches and the host by themselves. Updates of cores that are not about to start.
- A switch per core, release channels, a choice of older versions beyond the last one, a way back for patches and makers' firmware.
- A build of the user's own under the name of an installed core: a newer release replaces it, as U does today. It is kept once as `.cor.old`; another file name keeps it for good.
- A release whose file was changed after it was listed fails its SHA-256 at every power-on until the next release. The registry checks the file before it lists it.
- Ecru: a release whose `.cor` could not be packed is published with only a warning, and then does not reach the registry. To be changed there.

## §5 Decisions taken while building

Nothing yet.

## §6 Checked against what may come (not part of this version)

Alex, #550: "something like a 'subscription'", "users should be able to define a (frozen) state 'version' they want to keep in parallel, decoupled", "This should go for cores but also core+patch". What the registry has today, and what this design does with it:

| | Ecru, and cores such as `zx` | `fw-commodore`, `fw-gideon` | `prkl` | `prkl-next` |
|---|---|---|---|---|
| File | `.cor`; Ecru is a whole firmware packed as one, `zx` a core on our SDK | the maker's zip; the board makes the `.cor` | `.txp` for one bitstream, today Commodore 1.2.1 | the same, a line of its own |
| Order of versions | `semver_cmp` | any other version counts as an update | `patch_newer` | `patch_newer` |
| Name on the medium | `<id>.cor`, stays | `<id>.cor`, stays | `<id>.txp`, stays | `<id>.txp`, stays |
| Boot menu | a line | a line | default config `@prkl.txp` of the firmware's line | `@prkl-next.txp` |
| This version | updates itself | unchanged | unchanged | unchanged; never becomes `prkl` |
| Later | - | possible, but only while no patch depends on it | possible with the same field and record; F5's rule "a newer one that does not fit never replaces one that does" is there | the same |

**Frozen means: a file nobody updates.** Three cases, two of which work today:

- **A version in parallel.** Copy `ecru.cor` to `ecru-1231.cor` in the File Browser and add it to the menu. F5 and D2 know a core by its file name, so the copy is never touched. It has its own line and its own folder; settings and ROMs are not copied. A function "keep this version" in F5 would be this copy and a menu line.
- **PRKL in one version.** A copy `prkl-25.txp` is a patch of its own, and a firmware line can start with it while `prkl.txp` moves on. The combination is frozen when the base is too, and nothing updates a maker's firmware by itself. A subscribed patch on a frozen base needs only F5's present fit check; a subscribed base under a frozen patch would need a check that the new base still has
  the patch's bitstream, and else has to stay.
- **The installed version, for now.** D7's hold.

Automatic fallback would use `.cor.old` and the hold as they are. It needs a sign from the core that it runs, and a count.

## §7 Questions to Alex

1. After the way back, does the core stay until the user updates it by hand (proposed, D7), or only until the next release?
2. No switch per core in this version (proposed, D8)?
3. A core that starts with a patch is not updated (proposed, D2.2)?
4. `autoupdate` counts in every registry the user added, not only in the official one (proposed: the user added it)?
5. `.cor.old` stays for every updated core, also with the setting off, so that F5's own updates have a way back too (proposed, D6)? It costs the size of the core once more, and it is one version: two bad releases in a row push the good one out.
6. No progress and no cancel on page and terminal while the update at power-on runs (proposed, D9)?
