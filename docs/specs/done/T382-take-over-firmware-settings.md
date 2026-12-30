# T382 — The settings of one stock firmware are taken over into another one

**Status:** DONE (2026-12-30): host 0.4.0, board PASS, #545 closed. The state before the release is in §5.
**Repo:** TRX64U-MultiCore, host application.
**Number:** T382.
**Origin:** Alex, 2026-12-28 (translated): "Copying the user settings with the C= and Gideon cores has 2 catches. When I want the same settings on purpose, how do I do that? How do I take the settings of the 1.1.0 over into the 1.2.1?
I think that should be under [config] in F1 and F7 ... an item 'take over settings from other vanilla core' and then one can pick it."
**Depends on:** T304 (each stock firmware keeps its own settings).
**Milestone:** 0.4.0.

## §1 The problem

- **P1** A stock firmware (Commodore, Gideon: a `.cor` of origin foreign or backup, a `.cfw`, a `.ue2`) has a settings file of its own (T304). Only its very first start takes what is in the flash, the settings of the one that ran last;
  nothing says so, and later the only way is to copy the file by hand.
- **P2** The settings of the firmware that ran last are newer in the flash than in its file until the next core start.

## §2 Scenarios

| # | Part | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | The config list of 1.2.1 (F1 and F7), "Take over settings from ...", 1.1.0, yes: 1.2.1 starts with the settings of 1.1.0; those of 1.1.0 are unchanged, and a later change in one does not reach the other | host unit, emulator, board |
| S2 | P2 | 1.1.0 ran last and changed a setting: the change is in what 1.2.1 gets | host unit, board |
| S3 | P2 | 1.2.1 itself ran last: its next start has the settings of 1.1.0, not the store it left in the flash | host unit |
| S4 | P1 | The list shows every other stock firmware that has settings, by name and version; none there: the row says so and does nothing | host unit, emulator |
| S5 | P1 | The question before it names both and says that the settings of this one are replaced; to an older version or between a U64 and a C64U firmware it warns, and still allows it | host unit, emulator |
| S6 | P1 | A power cut or a failed write at any point leaves the old settings whole, or the new ones; never a mix | host unit with cuts and one negative control |

## §3 Decision

- **D1 (Alex, 2026-12-28):** an item in the config list of a stock firmware, in F1 and in F7; the source is picked from a list.
- **D2 (Alex, 2026-12-28)** (translated): "No, 1 is enough": it is copied once. Two firmwares do not share settings for good.
- **D3 (coordinator):** the row stands above "Start with default settings". The web page has the same row and list (T360 D13).

## §4 Out

- Settings that two firmwares share for good (D2).

## §5 Built

- 2026-12-28, the copy (`cfgseesaw.cc`, `cs_take_over`, `cs_has`):
  - The settings come from the flash store when the source ran last (P2). They are there even when its medium is out. When the store cannot be read, the copy is refused; the older file is not taken instead.
  - The target's file is written as T304 writes it: temporary file, read back, rename. The store in the flash is not written and the source is not touched.
  - When the target ran last, the record of the firmware that ran last (`seesaw.state`) is removed after its new file is whole. Its next start then writes the file into the store and saves nothing over it (S3). A cut before the
    record is gone leaves the old settings: the next start saves the store, with the last session in it, as the file again. The other order would lose that session.
  - When the write fails in its last rename only, the old file is gone and the next start takes the whole temporary one. So what the next start would load is what counts: when that is the new settings, the copy goes on
    as written, the record included, and says so. "The old ones stay" is said only when they do.
  - Refused, with nothing changed: the target's firmware file is not there (its medium is out), the source has no readable settings, the recovery copy is being written (T265; it can take two minutes, the person is not held).
- The row, the list, the words (`host_core_cfgov.cc`; the job in `host_core_flow_move.cc`, with that file's list and page):
  - The list has the entries of the boot menu that have settings: the firmware that ran last (first in the list), or a settings file of the right size. No firmware file is read for the row itself, and its note stops
    looking at the first one with settings; the versions are read when the list opens.
  - The list holds 24 (`HC_TAKE_MAX`, what the web page shows of a list). With more, the line under the title says `Only the first 24 are shown. Copied once.`
  - A row is the entry's name and the version the file gives itself (T254). A long name is cut, the version is not: it is left out only when the name says it and fits whole. Rows that would read the same show the version, the medium and
    the end of the path (`/Usb0/...c64u-1.1.0.ue2`), and a number when these are the same, too. Every row of a list on the web page has an id of its own, also with equal labels (`hostdomain.cc`).
  - The question shows the path of the chosen one when another row has its name and version, and both paths when From and To would read the same. Each fits two lines of the page.
  - A RETURN of the board answers the list and the question by the rule of `fmtconfirm.h` (`ReturnGuard`): not in the first second, not within 150 ms of the previous one. An answer from the web page counts at once.
    The lists and the question of the MultiCore folder's move (T358) have the same rule.
  - Keys pressed during the copy are thrown away before the result shows.
  - The same list opens from the File Browser (F3) on a stock firmware, because it is the same config list.
- The warnings of S5 come from the version line in the firmware's application (`cfw_read_self`): 1.x is Commodore's line for the C64U, 3.x Gideon's for the U64. "Older" is said only for two versions of the same line that compare.
  Nothing is said for a file without a version, TRX64 Ultimate, any other line, or a pre-release suffix (`1.2.0-rc1` and `1.2`).
- The web page draws the board's list. Its button on the row says `Choose`, and the page does not expect a start after it (`app.js`).

Proofs:

| # | Evidence |
|---|---|
| S1 | `test_cfgseesaw` "T382 S1" (a third firmware ran last; each keeps its own afterwards; a target that never had settings). Emulator: `emu_host040.py --only=take`. Board: PASS (Alex, 2026-12-28, Board Test page) |
| S2 | `test_cfgseesaw` "T382 S2", also with the source's medium out. Board: PASS (Alex, 2026-12-28, Board Test page) |
| S3 | `test_cfgseesaw` "T382 S3", also with another core started in between |
| S4 | `test_cfgov` `take_over()`: none, not itself, not twice, no core that is no stock firmware, labels. Emulator written, not run |
| S5 | `test_cfgov` `take_over()`: both names, older, other board, and what it does not say. Emulator written, not run |
| S6 | `test_cfgseesaw` "T382 S6": 91 power cuts (nobody, the source, the target ran last), a failed write, a record that cannot go. Control `cs_take_record_stays` is red as it must be (8 checks) |

After the review (2026-12-28): `test_cfgseesaw` (the last rename fails, two cases), `test_cfgov` (equal labels, the paths in the question, the version of a long name, `1.2.0-rc1`, the order and the limit of the list, the
note's look), `test_txp_host` `take_job()` (the job itself: early and doubled RETURNs in the list and the question, the page's answer, 24 of 26, keys during the copy; the move's question) and `test_hostapi` (ids of equal labels).

`test_cfgseesaw` 8163 checks and its 4 controls, `test_cfgov` 124, `test_txp_host` 226, `test_hostapi` 2730, `test_cfw` 41068, `run_fmt.sh`: 0 failed (Mac, 2026-12-28). Not run: RISC-V build, emulator, board.

**UX review, 2026-12-28 (ue2emu 480p, 720p, 1080p):** S1, S4, S5 pass; the texts at 480p did not. Repaired: a cut name ends in `...`, the note after the copy fits one line, the line under the list's title is `Copied once. The one you choose keeps its own.`, the warning is `U64 to C64U firmware: some settings may not fit.` The pictures after the repair are not taken again. Open, not this spec's: a long pick list shows no position (`1-11 of 24`).
