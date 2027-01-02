# T404: a USB stick comes back after a failed transfer (#575)

Status: BUILDING, 2026-12-31 (architect: FAIL with fixes the same day, all worked into §3; D5 decided by Alex, §6). Asked by Alex for 0.4.1 (#575): "ok, nimm das issue mit auf die 0.4.1 liste, mach einen KOmmentar was wir machen werden und das es mit 0.4.1 besser sein sollte."
Not a hotfix of its own: Alex, the same day: "Ne lass .." / "Nicht druchdrehen wegen eines users". It is part of the normal 0.4.1, and stays small.
The USB code is in sdk-foundation too (every core has it), so the change goes there first.

## 1. The problem in parts

A user's cores and MultiCore folder are on the internal stick `/USB2`. After F5 Download the stick is gone until the next restart: the cores are red, F3 cannot read it, the boot menu is not saved, the new core lies on the SD card.
Read in the code of 0.4.0:

- P1 One failed transfer ends the stick. `UsbScsi::read` and `write` (`vendor/gideon/software/io/usb/usb_scsi.cc`) call `set_state(e_device_failed)` after any error; `poll()` does not test a failed device again and detaches its disk. Nothing resets the
  connection (the mass-storage reset is commented out). 0.3.5 did the same.
- P2 The retry of T376 covers only an unusable answer (-8). A lost status (-1), a stall (-4) and a short OUT end the stick at the first time. `status_transport` turns every error into -1, `bulk_out` never says stall, and after a stall in the data phase the status is not
  fetched, so the next command can be out of step.
- P3 F5 writes more to the stick than before: `registry.idx` and `tls.sessions` follow the settings folder since 0.4.0, and the comparison of 6.5.10 reads whole cores. That makes a short failure likelier. Which transfer failed at the user's is NOT known: the bug report (12-31) shows the stick still enumerated and only its
  block device given up; the failing transfer had rolled out of the log.
- P6 The clear-halt after a stall on IN goes to the wrong endpoint: `initialize_pipe` drops the direction bit (`usb_base.cc:404`), `usb_scsi.cc:432` and `:463` send `DevEP & 0xFF`, so 0x01 in place of 0x81. The IN endpoint stays halted. One stall on a read can
  therefore lose the stick: a candidate for the root cause.
- P4 F5 then asks for another medium (`RegClient::home`), as if there was no core yet, and the core lands on the SD card in `/SD/cores`.
- P5 F7 says "Menu: on the flash disk" always, also when `menu.cfg` is in the MultiCore folder on a medium (`host_core_rows.cc`, `hostui.cc` sub title).

## 2. Scenarios

| S | What a person does | What happens | Proof |
|---|---|---|---|
| S1 | A read fails once (lost status, stall, short data) | The host resets the connection, repeats the read, the person sees nothing | unit test with a fake USB host; board with a test build that makes transfers fail on purpose |
| S2 | A write fails once | As S1; the same sectors are written again, the file is whole | as S1, file compared by SHA-256; negative control (flash and persistence rule): without the repeat the file is refused |
| S3 | The stick fails for longer (several transfers in a row) | It is dropped as today, and comes back by itself when it answers: F1 marks, F3 and the settings work without a restart | unit test; board test build |
| S4 | The stick is pulled out | As today: gone, and there again when it is put in; no delay of the menu, keyboard and network | board |
| S5 | A stick or card reader that is broken for good | The host does not hang and the menu does not stutter; tries get rarer | unit test of the times; board where possible |
| S6 | F5 install while the medium of the auto entry is not there | Nothing is downloaded. The note names the medium and what to do. No question for another medium | unit test regclient, emulator picture |
| S7 | F5 on a board with an empty boot menu | The question for the medium as today | unit test |
| S8 | F7 | The line says where the menu really is: on the flash disk, or in the MultiCore folder with its path | unit test, emulator picture |
| S9 | A healthy stick, card reader, hub | As before, same speed | board: copy a core, start a core, F5 install |

## 3. Decision

- D1 `UsbScsiDriver::recover()`: the recovery of the Bulk-Only standard: mass-storage reset (class request 0xFF to the interface; it resets the whole device), clear halt on both bulk endpoints, IN with `ep | 0x80` (P6, also at the two places that are there), both toggles
  to 0. It runs while the driver's mutex is held. `control_exchange` returns 0 even when the status stage got no answer, so a recovery is judged by the next command.
- D2 `read` and `write`: a transport error (lost or wrong status, stall, short OUT, command not taken) calls `recover` and repeats the SAME command. One loop of three tries in total, shared with the -8 of T376. No new try after 10 s. "Unit attention" is repeated once only for
  sense 0x29 right after our own `recover`; never for 0x28 (the medium may have changed) or 0x3A. No recover and no repeat once `device->disabled` is set (the stick was pulled). -9 (the mutex was not free) means busy: no recover, no failed state, in `test_unit_ready` too.
  `bulk_out` gets a `retries` argument, default 5 (other callers stay as they are); tries after a `recover` use about 1 s and one retry. When all tries fail: `e_device_failed`, as today.
- D3 left out: reading the status again after a stall. `recover` covers it for reads and writes.
- D4 `poll()`: a failed device is tried again: `recover`, then TEST UNIT READY, short as in D2, first after 2 s, then 4, 8, 16, at most every 30 s. `c_intervals` gets the entry for `e_device_failed` (today the read is past the array). The waiting time goes back to 2 s only after
  a minute without a failure, so that one bad sector does not make an endless change of gone and back. When a disk goes: `invalidate`, then `release_volume()`, then `detach_disk()` (as `host/app/lib/mediaglue.cc` does), or each return costs one of the ten drive slots.
  `FileFAT::close()` skips `f_close` for an invalidated file: its old buffer and directory entry must not reach the returned or a changed medium.
- D5 (Alex, §6) `RegClient::home()`: when the auto entry (or the medium most entries are on) names a medium that is not there, the result is `RCR_HOME_GONE` with the name: nothing is downloaded, no question for another medium. The note: `USB2 does not answer. Nothing was
  changed. Check the stick or restart.` The question stays for a menu without entries. The new value changes the stamp of the registry application; host and application come in one update file, so nobody meets a mixed pair by the normal way.
  A person who retired the stick: when the boot menu is in the flash, F7 makes another core the auto core; when the menu was on the stick, it is gone after a restart, the menu is empty and F5 asks as for a new board.
- D6 F7 shows the place of `menu.cfg` as `setloc` knows it; `menu[40]` (`host_core_rows.h`) is too short for a long folder name. The note "The USB stick is back. Restart to use its settings and cores." comes only when the stick was missing at the start.
- D7 The log says `USB WRITE ERROR: Sector ..` in place of `Error ..`, and one line for each recovery with its result. The last USB error (command, sector, code) and the number of recoveries are kept and stand in the bug report beside "SD counters": the log line alone rolls out.
- D9 (Alex, 2026-12-31: "Können wir den Treiber re-initialisieren ? damit der Stick dann wieder da ist ?") Second stage: when D4's tries at 2, 4 and 8 s did not bring the stick back, the port it is on is reset and the stick is enumerated anew. Read in `usb_hub.cc`: after a port
  reset the hub only takes a device away that is still in `children[]`, it installs one only into an empty place, and `reset_port` does not set `reset_busy`. So the hub first gives the old device up as at a disconnect (`queueDeinstall`, `children[j] = NULL`), then resets the
  port with the same state as at a connection (`port_in_reset`, `reset_busy`, `reset_timeout`), not while another port is in reset. It is done in the hub's `poll`, after the child's `poll` has returned, never from inside the driver that is taken away, as if it had been pulled and put in again. Then again at each later try of D4. Only the port of that stick; a stick that sits on no hub keeps to D4.
- D10 (Alex, 2027-01-01, asked "1 = yes, always into the MultiCore folder, 2 = no, where the auto core lies": "Ja bitte !") F5 always installs into the MultiCore folder, also when the auto core lies on a stick. An update of an installed core goes to where
  that core lies. The refusal of D5 is about the medium that is the target: the MultiCore folder's. Without a named folder (root layout) today's rule stays. Built with T407, which changes the same code.
- D8 No setting, no new screen, no change of the gateware: the bitstreams of 0.4.0 stay.

## 4. Out

- `registry.idx` and `tls.sessions` stay in the settings folder: moving them back would only hide P1.
- `/SD/cores` without a MultiCore folder on the card stays as designed (T358).
- Error injection as a feature of ue2emu: asked for when the unit test is not enough.

## 5. While building

- 2026-12-31: P6 checked in the code by the coordinator. Order: SDK first (0.11.1: the cores link the prebuilt base), then the sync into MultiCore; the cores take it with their next release. The vendor copy changes too, with a patch in `tools/patches/gideon-app` (as T376).
- 2026-12-31: D1, D2, D4, D5, D6, D7, D9 built (SDK branch `t404-usb`, not on a board). Units: `test_usbrecover` 109 checks, `test_fatclose` 14, `setloc` 537, `test_regclient` (S6, S7), 0 failed; negative control `SCSI_TRIES=1` red as required.
- 2026-12-31, review: the transfer, the reset and the repeat are right; the teardown is not: the volume and the driver could be freed under a running file call (a crash when the stick goes during a copy), and each failed enumeration kept one of the 127 USB addresses. Eleven
  findings, being fixed before the merge. A failed TEST UNIT READY gets one reset and a second try too.
- A real stick may hang so that no reset helps (a power dip): a return in every case is not promised.
- The board test build that makes transfers fail on purpose is not merged.

## 6. Decided

F5 when the stick of the auto entry does not answer, asked with two choices (1 the question for a medium stays with a line above it, 2 F5 changes nothing and says to check the stick or restart). Alex, 2026-12-31: "Auf jeden Fall 2!"

**Board test with a real stick, 2027-01-01 (Alex, 50T, test host 578ff9b7): all six steps PASS.** Update; copy a core to the stick and start it from there; pull the stick and put it back without a restart; pull it during a copy (`Cannot write the target`
at once, the copy ends); F5 with the auto core on the pulled stick (`USB1 does not answer ...`, nothing changed); F7 names the folder. Still not proven: a stick that fails by itself (S1-S3).

**Found in that test, to be decided by Alex:** the MultiCore folder is on the card, the auto core on the stick. F5 installs to the medium of the auto core (`RegClient::home()`), so D5 refuses although the folder on the card is there. Alex expected the
installation to stay in the MultiCore folder. Proposal: F5 installs into the MultiCore folder and refuses only when its medium is away.

**Board test of D10, 2027-01-01 (Alex, host c50c1185, XC7A50T): PASS.** F5 installs into the MultiCore folder on the card; a stick pulled and put back is there again without a restart, and F5 shows the right installed cores. S1-S3 (a stick that fails by itself) stay unproven.

## Release (Alex, 2027-01-02)

"If the USB tests bring later repairs or follow-up faults, those go into 0.4.2" (translated). So 0.4.1 does not wait for the answers of #575 and #578.
