# T404: a USB stick comes back after a failed transfer (#575)

Status: PROPOSED, 2026-12-31. Asked by Alex for 0.4.1 (#575): "ok, nimm das issue mit auf die 0.4.1 liste, mach einen KOmmentar was wir machen werden und das es mit 0.4.1 besser sein sollte."
Not a hotfix of its own: Alex, the same day: "Ne lass .." / "Nicht druchdrehen wegen eines users". It is part of the normal 0.4.1, and stays small.
The USB code is in sdk-foundation too (every core has it), so the change goes there first.

## 1. The problem in parts

A user's cores and MultiCore folder are on the internal stick `/USB2`. After F5 Download the stick is gone until the next restart: the cores are red, F3 cannot read it, the boot menu is not saved, the new core lies on the SD card.
Read in the code of 0.4.0:

- P1 One failed transfer ends the stick. `UsbScsi::read` and `write` (`vendor/gideon/software/io/usb/usb_scsi.cc`) call `set_state(e_device_failed)` after any error; `poll()` does not test a failed device again and detaches its disk. Nothing resets the
  connection (the mass-storage reset is commented out). 0.3.5 did the same.
- P2 The retry of T376 covers only an unusable answer (-8). A lost status (-1), a stall (-4) and a short OUT end the stick at the first time. `status_transport` turns every error into -1, `bulk_out` never says stall, and after a stall in the data phase the status is not
  fetched, so the next command can be out of step.
- P3 F5 writes more to the stick than before: `registry.idx` and `tls.sessions` follow the settings folder since 0.4.0, and the comparison of 6.5.10 reads whole cores. That makes a short failure likelier. Which transfer failed at the user's is NOT known; the bug report is asked for.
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

- D1 `UsbScsiDriver::recover(lun)`: the recovery of the Bulk-Only standard: mass-storage reset (class request 0xFF to the interface), clear halt on both bulk endpoints, both toggles to 0. It runs while the driver's mutex is held.
- D2 `read` and `write`: a transport error (lost or wrong status, stall, short OUT, command not taken) calls `recover` and repeats the SAME command, at most two more times. A write repeats the same data to the same sectors, so a repeat does no harm. A sense error keeps
  its own way; a "unit attention" (the stick was reset) is repeated once. Only when all tries fail: `e_device_failed`, as today.
- D3 `status_transport` gives a stall back as a stall, so that the clear-halt that is there works, and the status is read once more after it (Bulk-Only standard, figure 2). After a stall of the data phase the status is fetched too.
- D4 `poll()`: a failed device is tried again: `recover`, then TEST UNIT READY, first after 2 s, then 4, 8, 16, at most every 30 s, each try short (one try, no long timeout). When it answers, the present path attaches the disk again.
- D5 `RegClient::home()`: when the auto entry (or the medium most entries are on) names a medium that is not there, the result is a new one: `RCR_HOME_GONE` with the name. F5's note: `USB2 does not answer. Nothing was changed. Check the stick or restart, or make a core on another
  medium the auto core (F7, A).` The question for a medium stays for a menu without entries.
- D6 F7 shows the place of `menu.cfg` as `setloc` knows it.
- D7 The log says `USB WRITE ERROR: Sector ..` in place of `Error ..`, and one line for each recovery with its result.
- D8 No setting, no new screen, no change of the gateware: the bitstreams of 0.4.0 stay.

## 4. Out

- `registry.idx` and `tls.sessions` stay in the settings folder: moving them back would only hide P1.
- `/SD/cores` without a MultiCore folder on the card stays as designed (T358).
- Error injection as a feature of ue2emu: asked for when the unit test is not enough.

## 5. While building
