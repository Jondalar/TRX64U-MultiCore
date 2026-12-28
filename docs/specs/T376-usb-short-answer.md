# T376 — A USB stick's short or shifted answer is never taken for data

**Status:** BUILT (2026-12-28), units pass; open: board, and the reporter's answers.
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

**Not proven:** that this is what happened to the reporter. The code path exists and gives exactly that picture; the stick's answer at that moment is not known. FatFs
itself is ruled out by S1, the changes of the FTP server since 0.3.6 by reading.

## §2 Scenarios

| # | Solves | Scenario | Test | Result |
|---|---|---|---|---|
| S1 | P2 | A folder grows upload by upload on FAT32 and exFAT (six cluster sizes, 3,300 files): nothing is lost | `test_fatdirgrow.cc` | pass |
| S2 | P2 | One read of the folder's sector gives zeros and success: 1 of 41 entries is left (the picture of #540) | `test_fatdirgrow.cc` | reproduced |
| S3 | P1 | Phase error, missing bytes, the status of an earlier command are no data; zero sectors are data; a stick whose residue means nothing goes on working | `test_usbbot.cc` | pass |
| S4 | P1 | Sticks in daily use work as before (mount, listing, upload, core start) | board | open |

## §3 Decision

- **D1** `usb_bot.h` judges the answer to every sector read and write. Unusable = the same command again, at most three times, then an error (the volume is taken out as after
  any other read error).
- **D2** Some sticks send a residue that means nothing. Such a stick is recognised by data in the bytes it calls missing; from then on its residue is ignored. A foreign tag is let
  through unless it is the one of the command before.

## §4 Out

- A reset of the stick after a phase error: the driver never had one, the third failure ends in an error.
- FatFs's own checks of a folder before writing.

## §5 Build notes

- `tools/patches/gideon-app/0011-t376-usb-short-answer.patch` holds the change of the vendor files.
