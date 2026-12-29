# T376 — A sector read that a USB stick calls incomplete is not taken for data

**Status:** BUILT (2026-12-28), units pass, board PASS (Alex, 2026-12-28); D3 (the FTP answer) built, unit passes. **It is not the fix of #540** (§1).
**Repo:** TRX64U-MultiCore, `vendor/gideon/software/io/usb` and its copy `host-app/software/io/usb`; the same files in trx64-mc/sdk-foundation (cores).
**Number:** T376 (registry: the table in `TODO.md`).
**Origin:** #540 (M4RCCR4FT, 2026-12-28, host 0.3.10): after an FTP upload into `/USB0/cores` only the uploaded file was left in the folder. Alex, 2026-12-28,
translated: "and then please do whatever else belongs to a clean 0.4.0, just work through it".
**Depends on:** nothing.
**Milestone:** M3.

---

## §1 The problem

- **P1** After every command a stick sends 13 bytes: the command's tag, the residue (how many bytes of the transfer are missing) and a status (0 ok, 1 failed, 2 phase
  error). `UsbScsiDriver::exec_command` looked at status 1 only. A stick that delivered less, filled the rest up and said so, a phase error, and the status of an
  earlier command all counted as success.
- **P2** What it costs: a folder's sector read as zeros is an empty folder for FatFs. The next file written there takes the first entry and the sector goes back to the
  stick with that one file: every other name in it is gone, and the zero behind the new entry ends the folder. This is the picture of #540.

**Not the cause of #540** (reporter's answer, 2026-12-28): the old folder was found complete as `/USB0/Curated/cores`. A bad sector read cannot move a folder. Most likely it was
dragged onto `Curated` in FileZilla's server pane (`RNFR`/`RNTO`, which our server carries out) and the upload made a new, empty `cores`; not proven, the client's log is gone.
Open there: `update_1.2.1.cor` has no date; a move of the folder does not touch the entries in it. The ticket waits for a log or is closed by the reporter. P1 and P2 are
a fault found by reading on the way; the change stays as a safeguard.

## §2 Scenarios

| # | Solves | Scenario | Test | Result |
|---|---|---|---|---|
| S1 | P2 | A folder grows upload by upload on FAT32 and exFAT (six combinations of format and cluster size, 3,300 files): nothing is lost | `test_fatdirgrow.cc` | pass |
| S2 | P2 | The folder's sector reads as zeros with success until it is written: 1 of 41 entries is left (the picture of #540) | `test_fatdirgrow.cc` | reproduced |
| S3 | P1 | A phase error and missing bytes are no data, a late status is not this command's; zero sectors are data; sticks whose residue, tag or write status means nothing go on working | `test_usbbot.cc` | pass |
| S4 | P1 | Sticks in daily use work as before (mount, listing, upload, core start) | board | PASS (Alex, 2026-12-28) |
| S5 | #540 | An FTP upload whose name is that of a folder gets `553 <name> is a folder`, not 452 | `test_ftpresume.cc` | PASS |

## §3 Decision

- **D1** `usb_bot.h` judges the answer to every sector read and write. A read with missing bytes or a phase error = the same command again, at most three times, then an error
  (the volume is taken out as after any other read error). A status with the tag of the command before is a late one: the driver waits for this command's own.
- **D2** (after the review, 2026-12-28) **A stick that works today goes on working.** Some answer with a residue or a tag that means nothing. The residue is ignored once READ CAPACITY (always
  exactly 8 bytes, before the first sector) or a read shows that the "missing" bytes were there. A stick that is always one tag behind is found out by one wait. A write that comes back
  short with status 0 in all three tries counts, as it did before: the damage of P2 comes from reads.

- **D3** (Alex, 2026-12-28, "yes please", asked whether the FTP answer goes into 0.4.0) The second log of #540 shows `STOR update_1.2.1` answered with 452: `cores/update_1.2.1/` is the core folder of
  `update_1.2.1.cor`, a file cannot have the same name. The server now asks after a failed upload whether a folder of that name is there and answers 553 with that reason. A good upload is asked nothing.
  Files: `ftpd.{cc,h}` in vendor/gideon (patch 0012) and host-app.

## §4 Out

- A reset of the stick after a phase error: the driver never had one, the third failure ends in an error.
- FatFs's own checks of a folder before writing.
- A stick that fills up with something else than zeros: it looks like a residue that means nothing. A stall in the data phase: an error at once, as before.

## §5 Build notes

- `tools/patches/gideon-app/0011-t376-usb-short-answer.patch` holds the change of the vendor files.
