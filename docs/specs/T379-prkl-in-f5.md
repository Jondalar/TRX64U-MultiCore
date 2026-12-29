# T379 — A patch (.txp) in the registry: install and update prkl with F5

**Status:** IN PROGRESS (2026-12-28, #531, for 0.4.0; built, listed by its author and passed on the board 2026-12-29; open: the release). Alex, 2026-12-28, translated: "Candidates without the 0.4.0 label ... all into 0.4.0". The author (jusii) agreed in principle on 2026-12-27.
**Repo:** trx64-mc/registry (entry, workflow, index), TRX64U-MultiCore (registry app, F5).
**Depends on:** T374 (the makers' firmware in F5), T271 (`.txp`).

## §1 The problem
- **P1** A `.txp` has to be found and copied by hand; the registry knows cores and hosts only.

## §2 Scenarios
| # | Solves | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | F5 has a row for prkl; RETURN downloads and checks it and puts it where the boot menu's entry finds it | host test, emulator |
| S2 | P1 | A newer version is an update, also with U; DEL removes it | host test |
| S3 | P1 | The patch names the firmware it belongs to; when that is not installed, or another version is, the row says so | host test, emulator |
| S4 | P1 | Hosts 0.3.5 to 0.3.10 read the new index as before | the readers of the tags over the index |
| S5 | P1 | The author's release job calls the registry's workflow; pre-releases (`nN`) are left out; versions `1.2.1s2pNN` are ordered by the number after `p` | registry tests with made-up releases |
| S6 | P1 | Cancel, no room, wrong checksum: the installed patch stays | host test |

## §3 Decision
- **D1 (#531)** the registry holds link, size, SHA-256 and version, the file stays at the author's. The author sees the entry and the workflow before anything goes live.
- **D2.** A patch is an entry of a new kind, `patch`, in `cores/<id>.toml`: the fields of a core, `firmware` and `firmware_version` (a firmware of T374's list), and per FPGA part `bitstream`, the SHA-256
  the `.txp` names in its `bits`. Both parts name the same file. The registry compares all of it with the file; the firmware comes from the bitstream, never from the file's name or text.
- **D3.** `firmware.json` holds the bitstreams' SHA-256 and a growing list `known`, so a firmware stays known after its maker has moved on. A patch for an unknown bitstream is refused with that reason; a firmware
  that came out today is known from the next daily run on.
- **D4.** The index carries the patches in a list of their own, `"patches"`, as T374 D3 did with the firmware: a released reader skips the key without a trace.
- **D5.** Versions are `x.y.z` or `x.y.zsApB`. The order is the firmware's number, then the number after `p`, then the one after `s`. `...n1` is no version: such a release gives no entry, and the board skips such a
  row. The registry refuses a release older than its entry.
- **D9 (Alex, 2026-12-28).** An author's second line is an entry of its own: `prkl-next` (Gideon's newest code as a patch on Commodore 1.2.1) beside `prkl`. (Translated) "Why not prkl-next as a release, too?" and "Yes, and then he can push onto it,
  that is, link his releases." So the rule "full releases only" stays; the author publishes that line as full releases without "Latest". Its versions end in `nC` (`1.2.1s2p24n1`), read by the registry and by the host from 0.4.0 on; this
  replaces D5's "`...n1` is no version". The registry refuses a release of one line for the other's entry.
- **D6.** The board keeps a patch as `<patches folder>/<id>.txp` with its record `<id>.source` beside it, always on the SD card, where T271 looks. The name stays over an update, so a boot menu entry that starts
  with the patch starts with the new one. DEL clears that default, as the delete in F3 does.
- **D7.** Whether a patch fits is the comparison of bitstreams T271 makes. The row's mark is `needs fw` (its firmware is not installed, or not in the boot menu) or `no fit` (another version of it is installed);
  the help line names the versions and what helps. RETURN installs a patch without its firmware too, and says so. A newer version that does not fit never replaces an installed one that does, and U leaves it out.
- **D8.** The author's side is one workflow with the secrets of a core. `publish-entry.yml` takes a `.txp` only when the caller sets `patch-id`, so nothing changes for a core. A signed patch entry merges by itself.

## §4 Out

- An installed patch that no registry lists any more has no row in F5; F3 deletes it. A patch a person registered under another file name stays a second patch beside the registry's.
- Older versions of a patch, and patches on anything but a maker's firmware.

## §5 Built

- Registry, branch `patch-entries` (not pushed): `tools/txpcheck.py` (reads a `.txp` without code of the SDK), `tools/patchver.py`, `publish_entry.py` and its workflow (`patch-id`), the pull request check, the
  merge rule, the index, the README's table, `docs/patch-authors.md` and `docs/patch-registry.yml` (what the author gets), `cores/prkl.toml` made by `publish_entry.py` from `v1.2.1s2p24`.
- `firmware.json` with the bitstreams of Commodore 1.2.1 and Gideon 3.16. The two SHA-256 in prkl's `.txp` are those of Commodore 1.2.1 for the 50T and the 100T.
- S4: `tests/hostapp/old_readers.sh`, `regclient.cc` of the tags v0.3.5 to v0.3.10 over the list with and without the key: 45 entries, 42 rows, 0 skipped, the same rows each time.
- S1 to S3 and S6 on the host: `t379()` in `tests/hostapp/test_regclient.cc`, with one negative control (an unfit patch replaces a fitting one). S5: `tests/test_patch.py` in the registry.
- 2026-12-28, GitHub, `tools/dev.sh test`: `apptests ok (tier fast)`, `test_regclient: 483 checks, 0 failed`, `control rc_patch_unfit_taken: fails as it must`.
  Run again on the final tree with the rebuilt web package: ok, and so is the board build (`riscv`).
- 2026-12-28, emulator, `tests/hostapp/emu_t379.py` at 480p and 720p: `17 rows, 0 FAIL`. The board read a made-up registry over TLS from a server on the same machine, with a copy of `registry.u2a` whose addresses
  and one root certificate were replaced; F5 installed `1.2.1s2p9`, updated it with U to `1.2.1s2p24`, kept that when the list went on to `1.3.0s2p1`, and removed it; RIGHT in the boot menu listed the patch. The
  file on the card has the SHA-256 of the list. Repaired from the first pictures: at 480p the row cuts `1.2.1s2p24` to `1.2.1s...`, so the help line names the version.
- UX review of 0.4.0 (2026-12-28), `host/app/lib/regrow.h`: a row marked installed shows the installed version, also when the list has a newer one that does not fit or is behind; the web page has a button only
  where `RegClient::install` acts, else the reason. A patch that is not installed keeps **Install** with `needs fw` and `no fit`: the board takes it (S3). `test_regclient: 485 checks, 0 failed`; the page seen in
  Safari at 1440 and 390 px against the mock (`tests/hostweb/check_f5.js`: no failure).
- Not done: a download of the real file by a board, a start of the installed patch from F5's copy, and the author's workflow on GitHub (nothing is public yet).

## Open (Alex)

- The registry's pull request is merged (#134, 3035b01, 2026-12-28), and `prkl` 1.2.1s2p25 is listed for both FPGA parts by its author (#149, 2026-12-29).
- **Board pass, 2026-12-29 (Alex, host 0.4.0-rc1), translated:** "prkl works! I installed the patch, can choose it at the config", and it starts. #531 closed. `prkl-next` follows as `experimental`, `test` with its next version.
- The version column at 480p: wider for every row, at the cost of the registry's name, or as it is with the version in the help line.
