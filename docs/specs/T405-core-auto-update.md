# T405 — The core that starts by itself at power-on is up to date, when its registry entry asks for it and the user allows it

**Status:** PROPOSED (2026-12-31).
**Repo:** trx64-mc/sdk-foundation first (`host/app/lib`), then the copy here; TRX64U-MultiCore: the registry app, the web page, tests, manual; trx64-mc/registry: one optional field. No gateware, no ESP32, no core application.
**Number:** T405.
**Origin:** #550 (chrisgleissner, 2026-12-29). Alex there: "The core asks: a flag in its registry entry", "The user allows it: one setting in F8, `Allow cores to update themselves`, off by default", "The host does the update before it starts the core", "Keeping the previous version, with a way back to it in F5, comes first". Written by Christian on Alex's invitation.
**Depends on:** host 0.4.0 (read at `v0.4.0`, `bc311c3b7`; line numbers are of that tag); T389, T391 and T404 of 0.4.1.
**Milestone:** M3.
**Architecture:** FAIL (2026-12-31) on the first draft; PASS with notes (2026-12-31) on the second, 11 findings and 3 notes answered in §3 and §8. D6's rules 1 and 3 were made stricter after that, from a second review that tried to break the design. A third, fresh review (2026-12-31) found 4 major points, answered in D2, D4, D6 and D9. The architecture review has not seen these changes.

Open (one line, as in the TODO table): PROPOSED (12-31, #550); 6 questions to Alex (§6); then M0 (times on the board), registry field, host

---

## §1 The problem

- **Who:** everybody whose board starts a core directly. That person switches the machine on and never opens the menu.
- **Today:** the installed core stays as old as it is until F5 is opened and the update accepted. The cores move faster: in the 14 days up to 2026-12-31 the registry's entries of `vc20`, `zx`, `zxnext`, `amiga`, `c128` and `c264` changed 6 or 7 times each, and `ecru` is released almost every night.

Parts:

- **P1 The update needs a person.** `direct_phase` (`hostui.cc:5603`) decides and starts; only F5 reads the registry.
- **P2 Not every core may be changed unasked.** Neither the user's consent nor the author's wish is stored. A file can be the user's own build, a copy kept on purpose, or the base of a patch: a `.txp` fits by the SHA-256 of the base's bitstream, and when that changes, the core starts without the patch and nothing says why (`host_core_txp.cc:222`).
- **P3 The network takes time or does not answer.** The direct start does not wait for it. TLS needs the time, which the board does not have after power-on. F5's limits are for a person who watches: NTP 25 s, connection 10 s, no data 20 s, no limit for a whole download.
- **P4 Only F5 repairs a cut replace.** `<id>.cor` becomes `.cor.old`, then `.cor.part` becomes `<id>.cor` (`regclient.cc:2320`, `:2326`). A power cut there, or before the boot menu line follows, ends in "missing" or "changed", and the direct start stops. `clean_cut` runs only after F5 has read an index.
- **P5 There is no way back.** The old file is deleted, and the index has no address of older versions. A way back would also be undone at the next power-on.
- **P6 The author cannot ask.** The registry refuses an unknown field, and a core's release job writes its entry anew each time.

What works already: a release gets into the index without a person when the core's job calls `publish-entry.yml`. Measured with three releases of `ecru`: 2 to 9 minutes. The index is not cached.

## §2 Scenarios

| # | Solves | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | Five power-ons without a key, version A installed. The index has A: A starts. B: B is installed and starts. Still B: B starts, nothing is downloaded, no core file, record or menu line is written, and the check writes nothing to the flash. C, but no network: B starts. D, with network: D is installed and starts. The line keeps its name, place and default config. | unit for a core on our SDK, a whole firmware packed as a `.cor`, and a core of a registry the user added; ue2emu with the made-up registry of `emu_t379.py` |
| S2 | P1 | `Auto` updates the core of the default line, `Last` the one started last. | unit |
| S3 | P1 | Two real cores of different kinds that ask for updates: a release gets into the index by its own job and starts at the next power-on, for one of them three times in a row. | board, Christian |
| S4 | P2 | The setting is off, also after an update from 0.4.0, or one of D2's checks without a network fails: no connection, and the start takes as long as today. | unit; start log on the board |
| S5 | P2 | The entry does not ask, or no longer: nothing is downloaded. | unit |
| S6 | P2 | A start from the menu, a core's own restart, `boot=menu`, C= or fire held, the wizard: no check. | unit |
| S7 | P2 | No update for a core without a source record, of a removed registry, on another medium than the line's, under another file name, or with an entry that is hidden, gone, not newer or not comparable. | unit, one row each |
| S8 | P2 | The core starts with a patch, or is a maker's firmware: base and patch stay byte for byte. | unit |
| S9 | P3 | No address, no time, name not found, TLS refused, 404, a server that stops answering, a line that is too slow: the installed version starts within D5's limits. The next power-on with a network updates. | unit with a fake clock; no address and 404 also ue2emu |
| S10 | P3 | C= or fire during the check or the download: the menu comes, the installed core is unchanged. | unit, ue2emu |
| S11 | P3 | The screen names the core, what is being done and the percentage; after a failure the start line says why. | ue2emu pictures, `ux-review` |
| S12 | P3 | M0, before the build: D5's times by cable and by WiFi, 10 cold starts each, without kept TLS sessions. All reach the index within the limits, else the limits change. | board, Christian |
| S13 | P4 | Wrong size or SHA-256, not a `.cor`, the other FPGA part, no room: the installed file is untouched and starts, no `.part` stays. | unit |
| S14 | P4 | The power goes at any file operation of the replace. At the next power-on, without a network, A or B starts, whole, and its line fits; also from a USB stick that comes up late, with an installer's line without a date, when F5 opens first on its kept list, and when the menu could not be saved: then the next update waits until it can. Negative control: without D6's repair the start stops. | unit with a cut after every operation |
| S15 | P4 | Three updates in a row: one `.cor`, one `.cor.old`, no `.part`. The core's folder, other cores and other lines are as before, the host's flash image is not written. | unit |
| S16 | P5 | F5 goes back from B to A. At the next power-ons A starts, although B and then C are in the index; U leaves the core out. RETURN installs C and updates go on. Negative control: without the hold B is back. | unit, ue2emu |
| S17 | P5 | The power goes during the way back, also with a menu that cannot be saved: A or B starts and is held. A `.cor` deleted by hand beside its `.cor.old` stays deleted. | unit with cuts |
| S18 | P5 | The way back works from board, page and terminal. | unit of the operation |
| S19 | P6 | 0.3.5 to 0.4.0 read an index with the field as they read one without it. | `old_readers.sh` (T379 S4) |
| S20 | P6 | The registry takes the field for the kind `core` only; a release job that does not name the core makes an entry without it. | registry tests |

## §3 Decision

Agreed in #550: the author asks, the user allows, the update comes before the start, a failure starts the installed version, the previous version is kept, no trial count and no automatic fallback. The rest is proposed.

- **D1 The subscription is the source record that is there.** `<id>.source` already says that this file follows that entry of that registry, and F5 offers updates only for a file that has one. Lost: a list of subscriptions, a second place that could contradict it; the boot menu line, which knows neither registry nor version.
- **D2 The rule.** A core is updated when all of this holds: the setting is on and the decision is `DB_START`; neither the start nor the line's default is a patch; the file F5 would replace is the one in the line, letter for letter; the entry in the record's registry is a core that F5 lists and has `autoupdate`; the core is not held (D7); `semver_cmp` says "newer".
  What needs no network is checked first: setting, decision, patch, maker's firmware, source record, registry in the list, file of the line, hold, and that the line on the drive fits the file (size and date, or no date). If one fails, no connection is made. The last one keeps two updates from piling up on a menu that cannot be saved: the line would then fit neither `<id>.cor` nor `.cor.old`.
  F5 also offers a version it cannot compare; unasked that is not enough. A core that starts with a patch waits for a later version (§7, Q3): patches "are widely used" (Alex, #550), so nothing here may break one. One function in the registry client, beside `bind_row`; it knows no core by name.
- **D3 `autoupdate = true` in the registry entry.** Optional, kind `core` only, in the index only when set, `format` stays 1. It is the author's wish and gives no permission. `publish-entry.yml` gets a list of core ids as an input, as `maintained` is one. An entry says what its last release said, so leaving the id out withdraws it.
  TLS, the size and the SHA-256 are checked as in F5. New is that nobody looks at an update before it runs: an author who can publish reaches every board that allows it. That is why both sides have to say yes.
- **D4 F5's own code.** A new method of `RegClient` takes the path of the `.cor`, reads the index of its registry only, applies D2 and calls `act()`. It leaves the kept list (`registry.idx`) alone, and it reads the kept TLS sessions (`tls.sessions`) but does not write them, after the download neither: a cut in such a write can cost the files of the drive (T358 D18), and here it would come at every power-on. An update writes the menu once, as F5 does. It runs on a task of its own while `direct_phase` draws the text line and reads the keys; nothing else touches client, menu or files until it has ended.
  For F5 too: the FPGA part is checked before the replace, no longer after it, and the source record is written only when its text changes.
- **D5 Limits,** for this start only, counted from the end of the key window:

  | Wait | Limit | Basis |
  |---|---|---|
  | network address | 8 s | not measured (M0) |
  | address and time together | 15 s | lwIP asks NTP after up to 5 s and again only 15 s later: one lost answer means no update at this power-on; not measured (M0) |
  | then the index | 12 s | connection 2 to 4 s on the board (T330 S6), 42 KB at 95 KB/s 0.5 s |
  | the download | 180 s; from second 20 on, bytes received / seconds elapsed must be at least size / 180 | at the 95 KB/s of T330 the registry's median file takes 35 s for the XC7A50T (3.3 MB) and 48 s for the XC7A100T (4.6 MB), its biggest (5.4 MB) 56 s; calculated |

  Only the lookup of a name cannot be cut: up to about 14 s, calculated from `dns.c`. No second try before the next power-on. Costs, calculated: setting off 0 s; nothing new, or a core that does not ask, 3 to 5 s plus address and time; no network 8 s; a network without internet 15 s.
  A new version costs its download and then, as today, the first copy into the flash: 10 to 13 s for a bitstream alone, 22 to 26 s for a whole firmware (T358 D17).
- **D6 `.cor.old` stays, and a cut replace is repaired before the decision.** One older version of every core of a registry entry that was updated, by F5 or at power-on (not of makers' firmware). The next replace deletes it after the download is checked, just before the renames. DEL removes it and the hold (D7) too. The room is twice the core, three times during an update; the present check for room stays, so a medium without that room gets no update and the start line says so. "Older" means "installed before", not "known to work". The renames and their repair become one shared source for the registry app and the host.
  The host runs the repair each time `directboot_look` looks at the file, with the setting on or off. F5 runs it when it opens, before the rows are made, with or without an index, for every core on the media; `clean_cut` uses the same rules:
  1. `<id>.cor` is missing, `.cor.old` and `.cor.part` are there, and the line, if there is one and it has a date (an installer's line has none), has the size and date of one of the two: the old file takes its name again. Else a person deleted the core, and it stays deleted.
  2. The line has the size and date of `.cor.old` or `.cor.part`, not of `<id>.cor`: the line follows the file.
  3. Once the line on the drive fits (a line without a date does), a `.part` that is left becomes `.cor.old` when it is the file the line named before rule 2 and there is none; else it goes.

  With neither `<id>.cor` nor `.cor.old`, F5 still takes a `.part` that has the entry's SHA-256, as today. When the menu cannot be saved after an update, the new version starts all the same, and rule 2 mends the line at the next start; if it still cannot be saved, the start uses the corrected line in memory. Before F5 or `cores.previous` replaces the file of a line, the line on the drive is made to fit the installed file; if that cannot be saved, nothing is replaced and F5 says so.

  It holds as far as the medium keeps what it has confirmed: FatFs has no journal, and the USB driver sends no flush.
- **D7 The way back holds the core.** `cores.previous` asks, writes an empty file `<id>.hold` beside the source record and swaps the two files by way of `.cor.part`; then the line follows the file. Without a written hold nothing is swapped. A held core is not updated at power-on and not by U, and its row says so. RETURN, or D, installs the version of the index and then ends the hold; when that version is there already, it only ends the hold.
  Lost: skipping only the bad version, because the next release would replace the one the person has just chosen; a line in the source record, because that is written in place and a cut would empty it.
- **D8 One setting,** `Allow cores to update themselves`, Off by default, in F8 beside the boot settings, `settings.set` name `coreupdate`. Alex on a choice per core in the core's config (#550): "if we dont do - they will ask, if we do, one will complain about complexity". Proposed: no second switch now. Only the core that starts by itself is updated, and D7's hold already is a "not this one" per core. The core's config is not the place for it: it is the core's own file, and a whole firmware packed as a `.cor` has none.
- **D9 Screen and keys.** `<name>: looking for an update`, then `<name> <version>: 43 %`; below it `C= or fire: menu`. These keys do what they do in every direct start, until the download is checked; the renames are not interrupted. During the lookup of a name the menu comes when that ends.
  When the setting is on, the second line of the start says why there was no update, without a wait: `No update: ` and `no network`, `no time`, `no answer`, `download failed`, `no room`, `held`, `not from a registry` (no source record, or its registry is gone from F8), `another file` (F5 would replace another one than the line starts), `menu not saved`, `not in the registry` (the entry is hidden or gone), `version not comparable`, `not written` (a write or rename failed) or `registry app does not fit`. A refused TLS connection counts as `no answer`, a wrong size, hash or FPGA part as `download failed`. No text when the core is current or does not ask, starts with a patch, or is a maker's firmware. The list `cores` gets the older version and the hold, so that all clients show the same. Page and terminal are not up during a direct start, as today.

## §4 Out

- Trial count, a core's sign that it runs, automatic fallback (Alex, #550). After two bad releases in a row the older version is a bad one too; a copy under another name keeps the good one.
- Makers' firmware, patches and the host updating themselves; cores that are not about to start.
- Release channels, more than one older version, a way back for patches and makers' firmware.
- A user's own build under the name of an installed core: a newer release replaces it, as U does today; it is kept once as `.cor.old`.
- A core copied by hand (FTP, a ZIP) that has no source record: F5 writes the record when it is opened and knows the file's hash; else the core is installed once from F5. Until then it is not updated. The manual says so.

## §5 Decisions taken while building

(none yet)

## §6 Questions for Alex

- **Q1** After the way back, does the core stay until the person updates it (proposed, D7), or only until the next release?
- **Q2** A choice per core (D8): 1 = none in this version, only the hold after a way back (proposed). 2 = F5 also gets "keep this version" on a row, which sets and ends the same hold without going back. No new setting and no new file, one more key.
- **Q3** Patches (D2): 1 = in the next step, after cores have proved it (proposed). 2 = the patch of the core that starts is updated in this version too, when the new one fits the installed base; the base itself never.
- **Q4** `autoupdate` counts in every registry the user added, not only in the official one (proposed)?
- **Q5** `.cor.old` stays for F5's own updates too, with the setting off (proposed, D6)? It costs the size of the core once more.
- **Q6** No progress and no cancel on page and terminal during the update at power-on (proposed, D9)?

## §7 Later: subscriptions, frozen versions, patches

Alex, #550, 2026-12-30, "not all for now, but maybe to influence the space you design the solution in": "something like a 'subscription'"; users "should be able to define a (frozen) state 'version' they want to keep in parallel, decoupled"; "This should go for cores but also core+patch (e.g. I want Jusii PRKL in a specific version)"; and the question what "frozen" means.

| | Cores (our SDK, or a whole firmware as a `.cor`) | `fw-commodore`, `fw-gideon` | `prkl`, `prkl-next` |
|---|---|---|---|
| Order of versions | `semver_cmp` | any other version is an update | `patch_newer`, each line for itself |
| File, stays over an update | `<id>.cor` | `<id>.cor`, made on the board | `<id>.txp`, chosen as the line's default config |
| This version | updates itself when the entry asks | as today | as today |
| Later | - | only while the new base still has the patch's bitstream | the same field and record; F5's fit check is there |

- **Subscription:** a file with a source record (D1). The subscription belongs to the file, so a core and its patch each have their own.
- **Frozen, in parallel:** a file nobody updates. F5 knows a core or patch by its file name, so a copy under another name is decoupled today (T374 D5, T379 §4): `zx-060.cor` with a line of its own stays beside `zx.cor`, which moves on. The core's folder goes by the name too, so the copy has its own settings and ROMs.
- **Frozen, core and patch:** both files are. PRKL in one version: a copy `prkl-25.txp`, chosen as the default config of the line, while `prkl.txp` moves on. The maker's firmware under it changes only by hand in F5; who wants to rule that out too copies it as well.
- **Frozen, the installed core itself:** the hold (D7).
- **What is missing for later** is comfort, not a new design: a function in F5 that makes the copy and its line, and the update of patches (Q3).
- **Fallback** would use `.cor.old` and the hold as they are, and needs a sign from the core that it runs.

## §8 What the build has to touch (from the reviews)

- Order: M0; the registry (`entry.py`, `indexgen.py`, `publish_entry.py`, both jobs of `publish-entry.yml`); each core that wants it moves its pin and names itself; the host, sdk-foundation first.
- `https_board.cc` and `https.cc`: an end time and a cancel that the NTP wait and the connection look at too. A `registry.u2a` of another build means no update.
- `coremaint.cc`: "Cores and ROMs" counts `.cor.old` to its core, not as "belongs to no core".
- `cores.previous`: runs the repair first, refuses when there is no older version, takes a failed rename back.
- Tests: the sequence and its limits in a module without hardware, as `directboot.cc` (`direct_phase` is empty in the test build); file dates, a cut after operation n and a clock for the RAM disk of `test_regclient.cc`; the direct start of `emu_t135_direct.sh` for the emulator.
- Back on 0.4.0: its F5 deletes `.cor.old` and does not know `<id>.hold`; nothing is updated unasked there, and a core updated there is still held on the newer host.
- Manual: chapters 6 and 8.
