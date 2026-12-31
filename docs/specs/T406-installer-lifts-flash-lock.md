# T406 — The installer lifts a write protection of the flash chip that software can lift, and installs

**Status:** PROPOSED (2026-12-31).
**Repo:** TRX64U-MultiCore: the installer (`vendor/gideon/software/application/update_u2p/update_trx.cc`), its tests, the manual.
**Number:** T406.
**Origin:** #579 (jusii, 2026-12-31). Alex, 2026-12-31, translated: "Then his installer has to unlock before the write too. Ours must do that then as well." and "Because that has to go into 0.4.1 then."
**Depends on:** nothing. Changes T53 8.3 F2 ("The installer lifts no protection").
**Milestone:** 0.4.1.
**Architecture:** open.
**Open (one line, as in the TODO table):** 0.4.1; architect, then build; emulator, then a board with a locked chip

## §1 The problem

- **Who:** a person who installs MultiCore over a stock firmware.
- **Today:** the installer reads the chip's status registers, finds the protected range over the bitstream and the application, and stops: "The flash is write protected. The installer does not lift it." There is no way on from that page.
- **Why now:** GideonZ/1541ultimate#1314 (merged 2026-12-31) repairs `W25Q_Flash::protect_configure`. The updaters always meant to lock the flash at their end; on Winbond chips a wrong comparison skipped it. A firmware built from that source leaves
  status register 1 at `34` (0x000000-0x3FFFFF) and it stays without power (jusii, measured, XC7A50T). So far only own builds are concerned; the next official release with this change concerns every new installation.
- **The stock updaters unlock first:** the official 1.2.1 updater, run over the locked chip, leaves `00` (jusii and #1314, measured).

- P1 The installer must lift this protection before its first write.
- P2 A protection that cannot be lifted by software (SRL set: until the next power-up; the host's own lock, T283/#499) must be told apart and named with the way out.
- P3 Nothing may be changed on the chip before the person has said yes to the install.

## §2 Scenarios

| S | Part | What a person does | What happens | Proof |
|---|---|---|---|---|
| S1 | P1 | Installs over a firmware that left `34`/`02` | The pages are as on an open chip; after the last yes the installer lifts the protection, writes, and MultiCore starts | emulator, 50T and 100T; board |
| S2 | P1 | Installs with an open chip | As in 0.4.0: no write to a status register | emulator |
| S3 | P2 | SRL is set | Refused before any question, nothing written. The page says: switch the board off and on, then start the installer again | emulator, if it models SRL; else unit test |
| S4 | P1 | The chip does not take the unlock | The registers are read again after the write; still protected = refused, nothing written | emulator with a test build that skips the unlock (negative control, flash rule) |
| S5 | P3 | Goes back on any page before the last yes | The chip is as it was, still locked | emulator |
| S6 | P1 | Test install on a locked chip | Passes, writes nothing; the report names the range and that Install lifts it | emulator |
| S7 | P1 | Restore of the stock firmware with our bundle on a locked chip | As S1 | emulator |

## §3 Decision

- D1 (Alex) The installer lifts the protection itself.
- D2 When: right before the first write of the flash step, after the last yes. The check at the start stays, but refuses only what D4 names.
- D3 How: write enable `06`, then status register 1 with SEC, TB, BP2:0 and SRP cleared; status register 2 is written only when CMP is set, with CMP cleared and every other bit as read. Not Gideon's `protect_disable()`: it writes 0 to status register 2 and so
  clears QE as well. The write is not volatile, as the lock is not. Then both registers are read again; the range must be empty, else the install stops with nothing written.
- D4 SRL set (status register 2, bit 0): the chip refuses each write to its registers until the power is removed. The installer says so. No attempt.
- D5 The installer sets no protection at its end. The host has its own (F8, volatile, T283).
- D6 The proof by the first erased sector (T53 F2) stays as it is.
- D7 Only the W25Q128, the chip whose registers the installer reads today.

## §4 Out

- The protection of the upper part of the chip against the flash drive's files (T53 F2, "not checked"): not part of the lock of #1314.
- The host's own update over such a lock: the installer has cleared it before a host is there.

## §5 While building

Nothing yet.

## §6 Open questions

None.
