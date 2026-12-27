# T374: F5 offers the current firmware of Commodore and of Gideon

**Status:** IN PROGRESS (2026-12-26, #508, for 0.4.0). Built, units and emulator pass done (2026-12-27); open: the registry's branch, the board (S7: the `.cor` starts).
**Repo:** `trx64-mc/registry` (the list) and TRX64U-MultiCore: the registry app, the host's F5.
**Origin:** Alex, #508, 2026-12-25.
**Depends on:** T239.4.2 (F5), T137 (P's converter), T355 (the packed host application).

## §1 The problem

- **P1.** The official firmware of the machine lies on two websites. A person has to find it there, unpack a zip, choose among up to six files and convert one with P in F3.
- **P2.** The list F5 loads knows only `.cor` and `.txu` files on GitHub. Released hosts (0.3.5 to 0.3.9) read the same list.

## §2 Scenarios

| # | Part | Scenario | Proof |
|---|---|---|---|
| S1 | P2 | The daily job finds the newest version on both pages and writes link, size, SHA-256 and the place of the machine's file in the zip; a second run downloads nothing | registry `tests/test_firmware.py`; one run against the real pages |
| S2 | P1 | RETURN on the row: download, unpacking and conversion under one bar that names the step; the `.cor` is in the boot menu | `test_regclient` (T374), emulator |
| S3 | P1 | A newer version is an update (also with U); DEL removes the `.cor` and its menu line | `test_regclient` |
| S4 | P1 | Cancelled in any step, no room, another file at the maker's, a power cut: the installed `.cor` stays, nothing half is left | `test_regclient` |
| S5 | P2 | 0.3.5 to 0.3.9 read the new list as they read the old one | the readers of the five tags, compiled and run over both lists |
| S6 | P2 | A page that is down or was changed: the old row stays, the job is red | `tests/test_firmware.py` |
| S7 | P1 | Commodore's and Gideon's servers are accepted, the `.cor` starts | board |

## §3 Decision

- **D1 (Alex, #508, 2026-12-25, translated in the ticket):** "the registry's job reads the websites. After the download the host converts the firmware into a `.cor` at once, with the converter it already has for `.cfw` and
  `.ue2` files, so that it can go into the boot menu like any other core. One progress bar covers download, unpacking and conversion, with the step named."
- **D2 (Alex, #508):** "links and version data only, no copy of the firmware on our side, a name of its own when it asks the sites, at most once a day"; of a zip "only the one for this machine is unpacked".
- **D3 (accepted by the coordinator as built, 2026-12-27).** The rows are a list of their own in the index, `"firmware"`, beside `"entries"`: the released readers skip an unknown key without a trace, while an entry of a new kind would show up in their
  count of skipped entries. The board takes it from the official registry only, and only with an address on `github.com` or `downloads.commodore.net`.
- **D4 (accepted by the coordinator as built, 2026-12-27).** The list names where the file for this machine lies in the zip (offset, packed and real size). The board needs no zip reader for that, only the inflater (`miniz_tinfl.c`, in `registry.u2a`); the
  whole zip was compared with its SHA-256 before a byte is unpacked. The job finds the file by the FPGA's IDCODE inside the `.cfw`, not by its name.
- **D5 (accepted by the coordinator as built, 2026-12-27).** The ids are `fw-commodore` and `fw-gideon`, so there is one `.cor` per maker, `<cores>/fw-commodore.cor`, and a new version replaces it. A person who wants to keep an old one renames it in F3.
  `fw-` ids are refused for cores in the registry.
- **D6 (accepted by the coordinator as built, 2026-12-27).** "Installed" is the version the list named when the `.cor` was made (`version=` in the source record). The makers' versions ("3.15a") are no SemVer, so another version is an update.
- **D7.** The registry app does download, check and unpacking, the host the conversion (`RcEnv::fw_make`, `hc_convert_quiet`): the converter (`fwconvert.cc`) is called, not changed. It writes the new `.cor` beside the old
  one and compares it before it takes the name.
- **D8.** The column Registry shows the maker's site for these rows.

## §4 Out

- Older versions of a firmware and files for other machines. Beta versions: the job takes only links of the form both makers use for releases.
- Writing a firmware into the flash as the machine's own: that is the makers' updater, and F3 as before.

## §5 Built

- Registry, branch `firmware-list` (not pushed): `tools/firmware.py`, `.github/workflows/firmware.yml` (04:23 UTC daily; the job that reads the pages holds no secret, the job with the deploy key takes one validated file),
  `firmware.json`, the key in `tools/indexgen.py`, `fw-` reserved in `tools/entry.py`, 8 tests. Client name `firmware-link-check/1.0`. The zip is asked for with its ETag, so an unchanged file is not downloaded.
- One run against the real pages, 2026-12-26: Commodore 1.2.1 (5,945,809 bytes), Gideon 3.16 of 2026-12-25 (12,576,150 bytes). Both `.cfw` files hold a bitstream for the XC7A50T and one for the XC7A100T, so both parts
  get both rows. `cfw_probe` of the host accepts both files for both parts.
- S5: `regclient.cc` of the tags v0.3.5, v0.3.6, v0.3.7, v0.3.8 and v0.3.9 with today's list with and without the key: 43 entries, 40 rows, 0 skipped each time, no error; the empty t100 list the same.
- `downloads.commodore.net` (measured 2026-12-26): WE1 <- GTS Root R4, a fifth root certificate in `https_roots.h`. Gideon's files are redirected to `raw.githubusercontent.com`: ISRG Root YR, there already.
- On the medium, for the moment: the zip and the unpacked file, then the unpacked file and the new `.cor` (about 22 MB for Gideon 3.16); F5 says the number when there is no room, and clears what a power cut left.
- 2026-12-27, emulator pass: both makers' zips were downloaded by the emulated board from their own addresses over TLS (Gideon 3.16 in the first run, Commodore 1.2.1 in the second), unpacked, made into a `.cor`
  and put into the boot menu; the box named the three steps. The files were deleted with the run. Repaired: the title of the box was cut at 480p and said "Downloading" during all three steps, now it is the name
  of the firmware; the web page lost its rows while the board installs (it now keeps the last ones). Not repaired: at 480p the row shows `Ultimate firmware (Gi...`; a shorter name in the registry's
  list would fit.

## Open (Alex)

- **Q1.** U ("update all") also renews an installed maker's firmware, as it does a core. Accepted as built (coordinator, 2026-12-27): yes.
- **Q2.** D5: one `.cor` per maker, a new version replaces the old one. Accepted as built (coordinator, 2026-12-27).
- **Q3.** Do Commodore and Gideon hear from you before the list goes online? The board only downloads from their own sites. Proposed: a short word to both.
