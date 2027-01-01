# T406 — The installer lifts a write protection of the flash chip that software can lift, and installs

**Status:** DONE (2026-12-31; proposed the same day; merged with #582, #579 closed).
**Repo:** TRX64U-MultiCore: the installer (`vendor/gideon/software/application/update_u2p/update_trx.cc`), its tests, the manual.
**Number:** T406.
**Origin:** #579 (jusii, 2026-12-31). Alex, 2026-12-31, translated: "Then his installer has to unlock before the write too. Ours must do that then as well." and "Because that has to go into 0.4.1 then."
**Depends on:** nothing. Changes T53 8.3 F2 ("The installer lifts no protection").
**Milestone:** 0.4.1.
**Architecture:** FAIL on D3 (2026-12-31), reworked with the text of the review; 7 findings answered in §2-§5; no second look needed (the review says so).
**Open (one line, as in the TODO table):** Done: merged with #582, comes with 0.4.1; emulator S1-S7, UX, locked 50T board (jusii)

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
| S3 | P2 | SRL is set and the range touches a region of the install | Refused before any question, nothing written. The page says: "The flash is locked until the board" / "has no power. Switch it off and on," / "then start this file again." | emulator |
| S4 | P1 | The chip does not take the unlock | The registers are read again after the write; still protected = refused: "The protection could not be lifted."; bitstream, application, recovery program and record are untouched. A new installation has its files on the medium and its boot menu in `/Flash` already | emulator with a test build that skips the unlock and keeps the reading back (negative control, flash rule) |
| S5 | P3 | Goes back on any page before the last yes | The chip is as it was, still locked | emulator |
| S6 | P1 | Test install on a locked chip | Passes, writes nothing; the report names the range and that Install lifts it | emulator |
| S7 | P1 | Restore of the stock firmware with a bundle made by 0.4.1 or later on a locked chip | As S1 | emulator |

The emulator models `06`, `50`, SRL, CMP and ignored erases. It starts unprotected and never shows BUSY, so it does not prove that the unlock survives a power cycle or that the waiting is right: that needs the board (XC7A50T locked by #1314: install, power cycle, start, one host update).

The cases of `tests/updater/emu_t53_100t.sh` turn over: `f2_prot1`, `f2_prot2`, `f2_prot2_50`, `f2_prot4` and `d6_prot` pass and install. `f2_prot3` stays the control of the first-erase proof (D6); its seam leaves out the lift as well. Seams 1, 2 and 4 lock with `06`, as #1314 does. A new seam sets SRL (S3), another one leaves out the unlock (S4).

## §3 Decision

- D1 (Alex) The installer lifts the protection itself.
- D2 When: at the second check, right before `flash_step`, after the last yes. The check at the start stays, but refuses only what D4 names. The range of #1314 ends at 0x3FFFFF, below `/Flash` on both FPGAs, so what the machine setup writes before is not concerned.
- D3 How: only when the range the registers give is not empty and SRL is 0: `fl->protect_disable()`, the call every stock updater makes at this place (`update_u64ii.cc`). It writes status registers 1 and 2 with 0, non-volatile (`06`), and waits for BUSY after each. No register code of
  our own. SR2 = 0 clears CMP; QE stayed set on the measured board (#579: `02` before and after) and nothing of ours needs it. The function starts with the `ro_refused()` guard, as `prog_page` and `erase_sector_of` do, so a Test install cannot reach it. Then both registers are read
  again; if the range still touches a region of the install, the install stops.
- D4 Refused at the start only when SRL is 1 **and** the protected range touches a region of this install: the chip refuses each write to its registers until the power is removed. No attempt.
- D5 The installer sets no protection at its end. The host has its own (F8, volatile, T283).
- D6 The proof by the first erased sector (T53 F2) stays as it is.
- D7 Only the W25Q128, the chip whose registers the installer reads today.

## §4 Out

- The protection of the upper part of the chip against the flash drive's files (T53 F2, "not checked"): not part of the lock of #1314.
- The host's own update over such a lock: the installer has cleared it before a host is there. On a TRX64 bitstream the flash gate drops the unlock; the reading back refuses.
- A lock wider than 4 MB (BP 110 or 111) without SRL: it covers `/Flash` too, and the machine setup writes there before the unlock, so the boot menu could be missing after the install. No firmware we know sets one; the firmware itself is not at risk (review, 2026-12-31).
- A restore bundle `TRXBK_*.CFW` made by 0.4.0 or older carries that installer's own code and still refuses a locked chip. Way out: install 0.4.1 first, or run the vendor's updater.
- The cable (`tools/board_cable.sh`, manual 14.6.4) uses openFPGALoader without `--unprotect-flash`: one sentence in the manual.

## §5 While building

- Text that changes in the same commit: the header and the F2 comment of `update_trx.cc`, manual 2.4.12 and 14.6.4, T53 8.7 F2, and a new row in manual chapter 15, with: "If it comes again when you start from MultiCore: set `Protect Flash from updates` to `off` in F8, then start again."
- TRX64-Ultimate has its own copy of the installer, which neither reads nor lifts a protection: told to that repository, not part of this.
- Alex, 2026-12-31, translated: "Test in the emulator and then ask Jusii whether they would like to test with a test build."

### Built 2026-12-31

- `update_trx.cc`: `protection_ok` refuses only SRL with overlap, `lift_protection` runs at the second check (`protect_disable`, registers read again). Patch `tools/patches/gideon-app/0014-t406-installer-unlock.patch`.
- Seams (`TRX_PROT_SEAM`): 1/2 lock with `06` at the start, 3/4 after a passed Test install, 5 SRL, 6 unlock left out, 7 QE set on an open chip (S2: the register stays `02`, so no write).
- Emulator (ue2emu 0.8.3, `emu_t53_100t.sh`, the registers read with `monitor flash`), all cases pass after the two harness repairs below:

| S | Cases | FPGA | Read |
|---|---|---|---|
| S1 | `d6_prot`, `f2_prot1`, `f2_prot1_50`, `f2_prot2`, `f2_prot2_50`, `f2_prot4` | 100T, 50T | regions equal the package; registers `34 02` (`24 02`) before, `00 00` after |
| S2 | `t406_s2` | 100T | installed; registers `00 02` kept |
| S3 | `t406_s3`, `t406_s3t` | 100T | the page / `FAILED at step 2`; flash equal; registers `34 03` |
| S4 | `t406_s4` | 100T | "could not be lifted"; firmware regions equal; no write tried |
| S5 | `t406_s5q`, `t406_s5c` | 100T | flash equal; registers `34 02` before and after going back |
| S6 | `t406_s6` | 100T | PASS, report names range and lift; flash equal; registers `34 02` |
| S7 | `t406_s7` | 100T | restore bundle of `d6_prot` on the locked chip: stock bitstream, application, settings back; `00 00` after |

- Harness repairs in the same file: each run ends with `usb-sync --force` (ue2emu refuses to sync back a stick from which the installer moved more than a quarter of the files), and the old installer of `s6_old50` (built from 717c5747e) asks one question, not three.
- Not proven here: the board (power cycle after the unlock, BUSY waiting).

## §6 Open questions

None.

**Test build (2026-12-31):** pre-release `0.4.1-installer-test1` from b9be30be8 (pipeline run 53020319261, green), `.ue2` and `.cfw`; jusii asked in
#579 to install it on the locked board and to read status register 1 after a power cycle.

**Board (jusii, #579, 2026-12-31): PASS** on a C64 Ultimate, XC7A50T, W25Q128, locked by a build of Gideon's master. SR1/SR2/SR3 `34 02 60` locked;
unchanged after F1 back, forward and Cancel; `00 02 60` after the install and 8 seconds without power. All three parts verified, MultiCore starts, the kept
firmware starts, the official 1.2.1 updater went back without trouble. The last reading was taken after our host had run. Not tried: XC7A100T, `.cfw`, a chip
locked until the power goes off. Found on the way: the file check showed "34 %%" (the firmware's printf has no `%%`); fixed after test installer 1.

**UX review (2026-12-31):** FAIL, then fixed and seen in the emulator (S3 test page, S4, S6 run once more, all pass):
- "The protection could not be lifted." now says what to do: "Switch the board off and on, then start this file again."
- The PASS page of the Test install was one line too long: "Install unlocks 000000-3FFFFF" is now one line in place of two. The report file keeps its two lines.
- A failed Test install names only the `.TXT`; the `.BIN` it named does not exist then.
- Left as it is, in the manual only: with `Protect Flash from updates` on in MultiCore (off by default) the lock comes back after the power cycle, and the page does not say so.
- Without a picture: the file check's percentage after the fix, the new pages on the XC7A50T.
