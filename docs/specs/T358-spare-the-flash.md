# T358: the flash is spared: one erase per sector at a core switch, and our folder /trx can live on SD or USB

**Status:** IN PROGRESS: part A, D15, D17 and the settings block are released in [MultiCore 0.3.8](https://github.com/Jondalar/TRX64U-MultiCore/releases/tag/v0.3.8) (2026-12-25), board test passed; the F8 move (D9, D14, D16) is built on `host-features-040` for 0.4.0, its emulator pass is open; the installer's questions are 0.4.0. Before: IN PROGRESS (2026-12-24, Alex: "Good. Spec/todo. Start with it.", translated).
**Repo:** TRX64U-MultiCore: host application (part A, B), SDK and core application (part B).
**Origin:** tester PARALAX (Lemon64), #422 (wear at a core switch) and #423 (settings on the stick); the pointer is Alex's idea (2026-12-24).
**Depends on:** part A: nothing (built on `bundle-040`, whose `legacy.cc` differs from `integration`). Part B: the SDK the cores are built with (T354, 0.8.0).

## §1 The problem

Measured in the emulator, every erase command counted per 4 KiB sector, host 0.3.7 (`tests/hostapp/emu_t422_wear.sh`, #422):

| Start | Erases in all | Most erased sector |
|---|---|---|
| host restart, nothing changed | 0 | - |
| the same large core again | 0 (program on SD) or 1 | - |
| another core, program on SD | 418-421 | directory `/legacy`, 4 times |
| another core, program in the flash | 791-801 | directory `/legacy`, 4-5 times |
| a vendor core (synthetic) after another core | about 1000 | directory `/legacy`, 4-5 times |

- **P1.** The core's own sectors are erased once per switch, but the stamp `fullcore.stm` ("which core lies in the flash") is deleted before the copy and
  created after it, and each step rewrites the directory sector. At the rated 100,000 erases and 10 switches a day the core's sectors last about 27 years,
  the directory 5 to 7.
- **P2.** All settings of the host lie in `/Flash/trx`. A person cannot take them along or save them by copying a folder, and a format of the flash drive
  deletes them.
- **P3.** `host.cfg` and `boot.cfg` are read by the core applications too, with the path compiled in (`coreapp/src/hostcfg_io.cc`, `picture.cc`,
  `hostshare.h`, `hostwifi.h`). A released core finds them only in the flash.

`hostrecovery.app` is not written at a core switch (measured, 0.3.4 and 0.3.7), only after the host itself changed.

## §2 Scenarios

| # | Part | Scenario | Proof |
|---|---|---|---|
| S1 | A | A switch to another core erases no sector more than once, with the program on SD, in the flash, and for a vendor core | the wear measurement of §1 |
| S2 | A | The same core again erases nothing (program on SD) | the wear measurement |
| S3 | A | The power goes at any point of a copy: the next start copies again and never starts a half core | unit test that cuts after every flash operation; mutants |
| S4 | A | First start after an update: the old `fullcore.stm` is taken over or the core is copied once; nothing else changes | unit test |
| S5 | A | An older host ran in between and copied another core: the note is not believed | unit test |
| S6 | A | The flash drive's check, compaction and "delete core copy" keep the note and the slot in step | unit tests of flashhealth |
| S7 | B | F8 has "Settings: Flash / MultiCore folder (name of the medium)". A change moves the files, reads them back, and only then writes the pointer | emulator |
| S13 | B | The old layout becomes the new one on the same medium; cut after every rename: every core and setting is still found, menu entries start | unit test with cuts, emulator |
| S14 | B | MultiCore in the only usable partition of a card with three (#504): boot menu, F5, installed cores, bug report and settings work | unit test, emulator; the reporter |
| S15 | B | MultiCore in a subfolder two levels deep: named once in the File Browser, then boot menu, F5, settings, cores and update use it, after a restart too | unit test, emulator |
| S12 | B | "Move all to": the other medium holds everything, the next start uses it; stopped, cut or full at any point: the old place still counts | unit test with cuts, emulator |
| S8 | B | The card or stick is missing: the host says so, starts, and writes nothing that would make a second truth | emulator |
| S9 | B | Auto start works with the settings on SD without delay, on USB after the stick is there, with a limit | emulator, board |
| S10 | B | Every core, built with the new SDK, finds the picture, WiFi and menu settings wherever they lie; lint is red for a path of its own | emulator, lint |
| S16 | A | The power goes while the host writes something it can make again (the rows of the menu): the menu and the settings are whole | unit test with cuts, mutants; emulator |
| S17 | B | After an update the host asks once whether the settings leave the flash: yes moves them and restarts, no is kept, a board without a card is not asked and not marked; a new installation is not asked | unit test, emulator |
| S11 | A, B | A person at the board: switch cores, restart, pull the card, put it back | board, Alex |

## §3 Decision

- **D1 (part A).** The note which core lies in the flash moves to the end of the bitstream slot. The slot is 536 sectors; the largest bitstream of the XC7A50T
  (2,192,012 bytes) leaves 3,444 bytes free in the last one (XC7A100T: 935 sectors, 3,972 bytes). Order of a copy: erase the last sector (the core is
  invalid now), write the rest, write the last sector with the note. `fullcore.stm` goes.
- **D2 (part B, Alex: "only store where the rest is, so just a pointer, and our /trx folder with everything there", translated).** The flash holds a pointer to the
  medium; the host's settings, menu and state live in `/trx` there. Flash stays the default, so a board without a card works.
- **D3.** In the flash stay in any case: the bitstream with its note, `hostrecovery.app`, a vendor core's program.
- **D4 (part B, Alex: "All cores. Settings into the SDK, please!!!", translated).** One block of the SDK knows where the settings lie, reads and writes them.
  The host and every core use it; no other code names a path below `/Flash/trx`. All our cores move with SDK 0.8.0 (T354 D14).
- **D5 (part B, Alex, 2026-12-24: "No, 2.").** Keys and passwords (`tls.sessions`, the API token, `netdrives.pw`) move with the settings: everything in one place.
- **D6 (part B, Alex, 2026-12-24).** The first installer asks two things (T351 D13): where MultiCore is installed (SD or a USB medium), and whether the settings
  live in the flash (`/Flash/trx`) or in the MultiCore folder. So the pointer in the flash names one medium and one choice; settings on a third medium do not exist.
- **D7 (part B).** The flash drive holds, in the smallest case: the pointer, the bitstream slot with the note of its core at the end (D1), and
  `hostrecovery.app` with its stamp; plus the program slot when a vendor core needs it. Outside the drive, as today: the host's bitstream and application,
  the recovery program, the start record.
- **D8 (part B, Alex, 2026-12-24: "USB 0, 1, 2" was his short form; the stick itself is shown).** The pointer names a medium by its identity (volume serial number),
  not by USB0/1/2, because the number can change with the port. A person always sees the medium by its name, size and free space (installer and F8).
- **D9 (part B, Alex, 2026-12-24).** F8 offers the move as an overlay of its own with two rows, "Move all to:" (the MultiCore folder to another medium, the settings
  with it when they live there) and "Move settings to:" (flash or MultiCore folder), with a progress bar that counts real bytes (T356). Order: check the free space,
  copy, read back, write the pointer, and only then the old place. A cut or a stop before the pointer leaves everything as it was.
  Proposed: at the end the overlay asks whether the old copy is deleted; the answer selected is "keep".
- **D10 (part B, Alex, 2026-12-24: "Good").** A core that loads libraries writes `/Flash/boot.cfg` twice at every start (`coreapp/src/libguard.cc`: the mark "a library is
  loading"), also when it is the same core; the measurement of section 1 does not hold it, its test core loads none. The mark moves into the core's own folder on
  the card or stick. Until then S2 holds only for cores without libraries.
- **D11 (part B, Alex, 2026-12-24).** No extra work for cores built with an older SDK: there are fewer than five authors outside, and Alex tells them in the
  discussions. Our own cores are built again with SDK 0.8.0 anyway. With the settings in the flash an older core works as before; after a move it sees the last
  state in the flash.
- **D12 (part B, Alex, 2026-12-24: "Can't we do both? New systems 1 and old ones 2", translated).** A new installation puts everything into one folder of the medium,
  `/MultiCore/cores` and `/MultiCore/trx`. An existing installation keeps `/cores` and `/trx` in the root. The pointer names the folder too; without a pointer the
  cores are searched in both places. One block answers both folders, no other code chooses. "Move all" (D9) makes the new layout on the other medium.
- **D14 (part B, Alex, 2026-12-24: "Then we offer a migration from 2 to 1", translated).** An existing installation can change to the one folder on the same medium: a third row in the
  F8 overlay of D9, "Put everything into one folder (/MultiCore)", there only while the old layout is in use. Nothing is copied, the folders are renamed on the same
  volume. Order: make `/MultiCore`, rename `cores`, rename `trx`, write the pointer. A cut in between loses nothing: both places are searched (D12), and the next start
  finishes or offers it again. Entries of the boot menu and of the cores' settings must still be found afterwards (paths relative to the folder, D9).
- **D15 (part B, #504, 2026-12-24).** "The root of a medium" (T135: MultiCore lies in the root, Alex) means the root of a volume. A card with several partitions shows them as
  `/SD/Part0`, `/SD/Part1` ...; `/SD` itself is then no volume and cannot be written. The block lists volumes, each with its own serial number, and everything that searches
  or writes uses that list.
- **D16 (part B, Alex, 2026-12-24: "then adapt it so that it works in subfolders too", translated).** MultiCore may lie in any folder of a volume, for example `/SD/Part2/TRX64/cores` and
  `/SD/Part2/TRX64/trx`. This ends the rule of T135 that it must lie in the root. The pointer's folder is any path, not only the root or `/MultiCore`. Without a pointer the
  host looks in the root and in `/MultiCore` of each volume, not through the whole medium. Ways to name another folder: the installer, "Move all to" (D9), and a key in
  the File Browser on a folder that holds `cores` ("Use as MultiCore folder"). The documentation never said clearly where MultiCore must lie; it gets a section.
- **D13 (part B, details; told to Alex 2026-12-24, he can change them).** Auto start waits up to 15 s for a stick, with a countdown, then the menu with a notice. Two media with the
  same serial number: the host asks once. `registry.u2a` and `netdrives.u2a` stay in the flash: they belong to the host's version and are written only by an update (adds to
  D7). The updater follows the pointer when it marks the first start in `host.cfg`. "Move all" is there also when the settings stay in the flash. The exceptions a core
  has for writes to the flash change with base API 4.6, released with SDK 0.8.0. The host's three places that show the library mark drop it.
- **D17 (part A, Alex, 2026-12-24: "Yes, do that", translated).** The copy into the flash erases 64 KiB at a time where a whole block belongs to the slot, 4 KiB at its edges. Every sector is still erased once.
  Measured before, at the board: 17 to 22 s for the bitstream, 13 to 20 s for the program.
- **D18 (2026-12-27, found by the pipeline).** What the host only keeps to be faster is written without touching the FAT or a directory. The flash drive has one FAT, and a sector of it (and of a directory)
  is erased and written in place. A power cut inside that write loses the chains or the names of every file in the sector, whichever file was being written.
  `/Flash/menu.rows` has a fixed size (76 KiB) and only its data sectors that differ are written. The saved picture of the menu (`menu.snap`, T146) is not written any more: since T331 every start
  shows the logo and nothing read it.
- **D19 (part B, Alex, 2026-12-27).** After the update to 0.4.0 the host asks once: "move the settings to the card?". Asked between that and "only the row in F8, no question", Alex: "Yes, we do 1" (translated).
  Before it he pointed out that the flash was meant to hold only the pointer (D2). So keeping menu and settings twice in the flash is not built: who moves them no longer has the weakness of D18.
  - **When.** A page of the update flow before `Done`. It comes only when the settings are in the flash, a MultiCore folder exists, and the plan of the move (the same check F8 makes: room, readable, names what is
    replaced) says yes. Otherwise nothing is asked and nothing is noted. A later start then asks with the same page by itself, while the untouched menu is at most 15 s old (a stick needs seconds to appear);
    a key ends that chance until the next start, so no page opens under a person who works.
  - **Cost.** The state is an item of `host.cfg` that is read anyway (`[Setup]` `Settings question`: none, open, answered). An update opens it. A new installation, and an update that finds the settings on
    a medium, write "answered". With a state other than open a start pays one comparison. Open and no medium: the list of volumes in memory is counted twice a second for 15 s, no medium is read. A
    medium is looked at once per start, after the menu is up. A board that starts a core at power-on is never held up: it asks when its menu comes.
  - **Selected is "Leave them in the flash".** A person who only presses RETURN through the pages must not change anything: the move restarts the board, puts saved passwords on a medium that can be taken out, and
    makes the card necessary at every start. Leaving costs nothing, F8 does the move any time.
  - **No** is RETURN on that answer or **<-** on the page, and is kept for good. Ending the pages before this one is no answer. When the drive is busy (the recovery copy after an update is written in the
    background), the answer is written as soon as it is free. **Yes** runs the job of F8 without asking a second time, but its own question still comes when there are several MultiCore folders, or when
    settings at the new place have appeared since. A move of the settings started in F8 counts as an answer.

## §4 Not in it

The bitstream cannot leave the flash: a full reconfiguration (IPROG) removes the CPU, the boot ROM and the DDR2 controller, and the FPGA then loads itself only from the flash.
Considered with Alex on 2026-12-24, not part of this spec:

- **A small fixed part ("trampoline") that loads host and cores as partial bitstreams from DDR2.** The fixed part would be far smaller than the host of 0.3.x (our DDR2 controller has 739 LUT;
  in all about 1,000 to 1,500, estimated), so the routing trouble of that time would not simply repeat. But on the 7 series all pins and clock generators must lie in the
  fixed part, the same for every core, the densest cores would have to close timing around it, and any change of it means building every core again. Not tried. Alex
  had it analysed (T359): feasible with limits, not built.
- **The ESP32 loads the bitstream over the FPGA's JTAG lines.** It needs a firmware of our own for the ESP32 and 3 to 4 seconds over the serial line (estimated); ADR-0055.

With part A the wear is no longer a reason for either; what they would still give is a faster core switch.

## §5 Built

- 2026-12-24: the measurement.
- 2026-12-24, part A built on `t358-flash` (8fe2d4cf6, 6405cb242, e6e0028f4, 68be597c7), not merged, not on a board. The note is a record in the last 512 bytes of
  the bitstream slot (`host/app/lib/corerec`, `corecopy`); a slot that exists is written by sector, past FatFs. Same measurement as in section 1:

  | Start | Erases in all | Most erased sector |
  |---|---|---|
  | the same core again | 0 (program on SD) or 1 | - |
  | another core, program on SD | 412-415 | 1 time |
  | another core, program in the flash | 784-795 | 1 time |
  | a vendor core (synthetic) after one of ours | 991 | directory `/trx`, 2 times |

  S1-S6: units and mutants of `tests/hostapp/run_flashhealth.sh` (a cut after every flash operation). S1 does not hold for a vendor core: `seesaw.state` (T304, which
  stock firmware ran last) is still a file that is made again; about 14 years at 10 such switches a day. It leaves the flash with part B when the settings do.
- 2026-12-24, part A after the independent review (8cea87b65, 2bd1920f6): every page is read back and tried again, the in-place write only inside whole sectors of its slot, a restore
  of the flash drive drops the record. In `bundle-040` with `tools/dev.sh riscv`, `test` and `emu` green; test update 2bd1920f on the board, the board pass (S11) is open.
- 2026-12-24, part B step 1 built on `t358-settings` (f92f07fa2, 7e69cf78d, 80ad5f9c2), not merged: the block `coreapp/src/setloc.h` (24 files, the pointer's format, the states of
  the medium, load and safe save), the host, the core application and the registry app go through it, lint (`tools/check_settings_paths.py`) is red for a path beside it. No
  change of behaviour: nothing reads the pointer yet. Host application +2,232 bytes, core application +2,480; base API 4.5 unchanged.
- 2026-12-24, part B step 2, first half on `t358-settings` (2ec4151ca, 5c77446d8, 857600bb3, 68ab725b0), not merged: the serial number of FAT12/16, FAT32 and exFAT media, the medium found
  by it on any port, the pointer read once at the start of host and core, the missing medium with its notice and nothing written (S8), both folder layouts for the settings.
  Proof: units and `tests/hostapp/emu_t358.sh`. Being built: the cores folder everywhere, auto start, the pick between equal media; the library mark (D10) and the updater.
- 2026-12-24, board test of part A by Alex with the update 5f6704c0: passed (switch between cores, large files, F5, bars, WiFi, SMB, the VIC-20 with the new SDK). "Core in flash (checked 34 ms)" at the second
  start of the same core. Failed: "Protect Flash" (#499), see T152 and the ticket.
- 2026-12-24, D17 built (2b5cec0ad, `host/app/lib/flasherase.h`), in `bundle-040`, not on a board yet. A switch between two of our cores takes about 33 erase commands in place of some 413 (emulator); every sector
  is still erased once. The wait holds the scheduler and no longer the interrupts, so the clock no longer loses time. The host update and the recovery copy use it too. Times from the data sheet of the W25Q128JV
  (64 KiB: 150 ms typical, 2 s at most): about 7 to 9 s for the bitstream, expected, to be measured.
- 2026-12-24, #499 (6311ea9cf): the question also comes when only the setting is on: "Sorry, the flash is protected. Deactivate once and update?", without a restart. The lock itself is not set when a core starts by
  the power cycle: the host's boot ROM would have to do it. Possible in a new bitstream after making room in the boot ROM (about 130 bytes are left, 200 to 300 needed). Open, for Alex.
- 2026-12-24, part B: an independent review found five weaknesses (volume list made anew at every listing and without protection, a stranger's card taken for the missing one, the registry app's own copy of the
  pointer, long paths cut, no check value in the pointer); being fixed on `t358-settings`.
- 2026-12-24, part B: the five findings are fixed (c021f1097, 62584832e, 7b08cde2d, 0a6760ace, bee3a6fb9, 31642eb9e) and in `bundle-040` with D17 and #499. On the whole bundle green: `tools/dev.sh riscv`, `test`, `emu`,
  `tests/hostapp/emu_t358.sh` (23 passes, among them a core started from `/SD/Part2`) and the updater's 16 scenarios. The updater did not build after the fixes (90c3a18ec); no regular run builds it, so before a
  release `tools/make_update.sh` belongs to the checks. Test update daf51ca3 on the board. Not built: the F8 overlay (D9, D14, S15) and the installer's questions (T351), both 0.4.0.
- 2026-12-24, second board test by Alex with daf51ca3: all passed (update, faster copy, protection question, cards and sticks, and the VIC-20 built with the whole SDK 0.8.0, which shows the SMB drive set up in the
  host). Copy into the flash, bitstream and program: 22 to 26 s in place of 35 to 41 s; the bitstream alone 10 to 13 s in place of 17 to 22 s (start log, starts 787 to 789).
- 2026-12-27, part B, F8 side (D9, D12, D14, D16; #423) built on `host-features-040`. F8 tab 3 has the row `MultiCore folder` (where it is, where the settings are). RETURN opens a list, the same on the board
  and on the page: move all to another medium or folder (each medium with size and free space, or a folder picked in the File Browser), move the settings to the folder or to the flash, and, with the old layout,
  put everything into `/MultiCore`. A question with the numbers, a bar that counts real bytes, the question about the old copy ("Keep" is selected), then a restart. F3: H on a folder that holds `cores` uses it.
  - Order of a copy (`host/app/lib/mcmove.cc`): a note in the flash (`settings.move`), the cores into `cores.new`, each file read back, the name `cores`, the settings, the pointer, the paths in the settings that
    stay in the flash, the note goes. On the same medium the settings are copied first and the cores folder is renamed after that, so the settings are never without a place. `mc_resume` finishes at
    the next start what was cut after the pointer or after the rename, before the boot menu is read.
  - Paths below the old cores folder follow: the boot menu (with the file's new date, because the content was read back), the core started last, and the `.cfg` files of the cores (mounted media, home folder).
  - The host does not go back to the menu after a move: it would save settings at the old place. The page ends in the restart.
  - Refused before a byte is written: no room, a path that gets too long, another MultiCore folder at the new place, a folder inside the old one, a missing medium.
  - Not moved: `/patches`, `/report` and `/txu` of the card. They never were in the MultiCore folder.
  - Also fixed: F3 took two partitions of one card for one volume and tried to move a file by a rename (`hostfs.cc` `same_volume`).
  - Proof so far: `tests/hostapp/test_mcmove.cc`, 27,656 checks: seven moves, each cut after every single write, rename and delete (448 cuts), a start after each cut, a second try; seven controls are noticed.
  - 2026-12-27, emulator pass (`tests/hostapp/emu_host040.py`, 480p and 720p, board and page): S7, S12, S13 and S15 PASS, each with a restart after it. All to the card (37 files, every file the same bytes) with the
    old copy kept and with it deleted, the power cut at 35 % of the copy, no room, the card taken out, the settings into the folder and back, the rename into `/MultiCore`, H on `/SD/Part2/TRX64`.
    Found and repaired: the question "Keep the old copy" stood under the bar on the board and could not be read (the page had it right), and the list was made in memory that was not cleared, so it was drawn as the
    config overlay with two empty badges (`test_hostwifi` asks for that; the picture after this last repair is open); the lists of the move were cut after 15 characters; long lines of
    the question and the end page were cut at 480p; the help of tab 3 had no room at 480p with eight rows (rows of 19 px now); the row showed "SD/MultiCore, settings: ..." and now says
    `SD/MultiCore + settings` when the settings are there, too.
    Open: the board (ue2emu has no power cycle: the end page then says to switch the power off and on).
- 2026-12-27, part B, a second independent review of 0.4.0 and its repairs:
  1. The page's folder for dropped ROM files could be a person's: T373 D4.
  2. A folder that breaks in the middle (a damaged entry, a card taken out) counted as read to its end, so a move could leave files out and then delete them. Now `get_directory` and `walk_directory` give the
     error on every drive. What decides by it (a move, a delete, "is this file there") stops. What only shows a list shows what was read and says that it is not all: F3, the web page, the Library of a core,
     the ROM import; FTP ends the listing with 451. A card with one damaged entry stays usable. `Cores and ROMs` offers nothing to delete when a folder was read in part (`CmFs::list_cut`): the core of a
     folder may be behind the damaged entry. `boot.cfg` counts as absent only when its folder was read to its end.
     The medium of a core gives the sentence through `CoreFs::why()`, which exists already. A new virtual function in `CoreFs` would have moved the call table that the released libraries (base API 4.6) use.
     The installer compiles vendor/gideon's own file manager, which still answers "read". It copied the cores it saw and said nothing about the rest. It now reads the folder of the package to its end itself
     and asks before it goes on (`update_trx.cc` `read_to_end`, patch 0009). The same fault in its search for a medium has no effect on files.
  3. An upload could write into the old folder while it was moved, and be deleted with it. From the plan to the restart only the task that moves may change the folders of the move (`FileManager::hold_paths`,
     FR_LOCKED for everybody else; FTP 450; the page takes no upload). A file that is open for writing at the start refuses the move. The job's destructor and its refusal page release the folders; a restart
     ends them. When the old copy is deleted, a file goes only if its size and date are those it had when it was copied.
  4. A cut copy made each later start wait for its medium. Now the start waits for nothing, the menu says it, and the list of F8 removes the copy or forgets it.
  5. The start finishes a move in a task of its own with the stack of the UI task (the walk did not fit the first task's stack). The start waits for its end, which always comes: its waits are counted.
     When the task cannot be made, or the move cannot be finished, the start goes on. When the pointer was written and only paths are left, the pointer is read again, so no setting is saved at the old place.
  6. A rename is checked for paths that get too long, as a copy is.
  7. A read error of a settings file is no longer "not there".
  8. The question says when settings at the new place are replaced.
  9. A folder `cores.new` or `cores` of a person at the new place is never taken for the move's own (`settings.moved` in the flash says when the copy got its name). A file over 4 GB is refused for a FAT medium.
     The question about the old settings says that cores with an older SDK read them. After a rename whose pointer could not be written, the end page says that the next start finishes it. H in F3 asks the
     same locks as the row of F8.
  - A question that closed by itself (time over, answered in the browser) let the RETURN pressed for it act on the screen behind it. Keys of the board are dropped for 0.8 s after it: the access
    question, a full firmware started from the web (after 60 s its question answered "no", and the RETURN started the entry under the cursor), and every flow that was asking (format, restore, update).
  - Tests: `test_mcmove` 28,122 checks and ten controls; `test_filemanager_remote` (a folder that breaks in the middle, on a local and on a network drive; the folders of a move from another task),
    `test_ftpvfs`, `test_ftpresume` (451, 450), `test_browser_n`, `test_webnet`, `test_cfgswap`, `test_coremaint`. `emu_host040.py --only=damaged,moves` at 480p, board and page: a FAT folder whose cluster chain
    is broken (F3 and the page list what was read and say it, the rest of the card is as before), a cut copy (note, row, removed), the power cut after the new name (the start finishes the move, once).
    Installer: `emu_t512.sh` with the new build 0 FAIL; its question about a folder read in part was not seen on a screen.
  - Open, on the board: a card taken out while it is read, FTP during a move, a FAT32 stick and a file over 4 GB, a real power cut after the rename, the time of a start with an unfinished copy.
- 2026-12-27, D18: the pipeline's run of `tests/hostapp/emu_host.sh` ended with 36 of 256 entries in `menu.cfg` (run 52047481471).
  - **Cause.** The script's `quit` came while the host wrote `menu.rows`, 2 s after the last key, in the middle of the FAT's first sector. The FAT12 entries behind the pages already written were blank (0xFFF reads as
    "end of the file"), so the file was cut after its first cluster: 4,096 bytes, exactly what the image held. Without a cut the menu is whole at rest, with 0.3.9 and with 0.4.0.
  - **Old, not new.** The same flow with every erase and page program logged, and the image rebuilt after each of them: 0.3.9 writes 72 sectors, 37 of them the FAT or a folder, 0.4.0 wrote 71 and 37. A cut
    inside any of the 13 writes of the FAT's first sector or the 8 of `/trx` or of the root loses the menu in both. The end of the test was 40 ms after that write (0.3.9: 80 ms).
  - **New in 0.4.0** was how often it could happen. Since T372 the picture of the menu depends on the cursor, so each start after another core wrote it again: 23 sectors, 4 of them the FAT and the root, 2 s after the menu
    came up. 0.3.9: none.
  - The measurement stays in the tree: `tests/hostapp/t358_cuts.py` with `t358_ue2emu.patch`.
  - Built: `fh_board_cache_save` (`flashhealth_board.cc`), `hostfs_save_cache`; the picture is neither read nor written while the logo is shown, and an old `menu.snap` is removed.
  - Proof: `tests/hostapp/test_flashhealth.cc` t358r (cut in every sector write, both models of the cut, every other file byte for byte and the FAT and folders unchanged; two controls are noticed).
    Units of the host application and render bench on the builder: all green but the ledger of `check_host_cut`, corrected and green after it.
    `emu_host.sh` waits for the end of the writes and has the cut as a case of its own (whole run: all scenarios passed; the host before the repair fails the new case, its FAT and folder changed).
  - Measured in the emulator, 25 entries, erased sectors at a host start (FAT and folders among them), menu opened:

    | Start | 0.3.9 | 0.4.0 before | 0.4.0 now |
    |---|---|---|---|
    | the first | 48 (15) | 48 (15) | 26 (12) |
    | after the same core | 0 | 0 | 0 |
    | first time after a core on another page of the menu | 0 | 38 (8) | 7 (0) |
    | each later change of core | 0 | 23 (4) | 0 |

    The flow with 256 entries: 72 (37), 71 (37), 58 (29). A start of 0.4.0 on a drive of 0.3.9 removes `menu.snap` and makes `menu.rows` anew once: 12 (6).
  - **Decided 2026-12-27 (D19): not built, who moves the settings to the card is rid of it.** Files a person changes (`menu.cfg`, `boot.state` at the start of another core, `host.cfg`) and F5's `registry.idx` and `tls.sessions` still go through the FAT and the folder, as in every
    release so far: a cut inside one of those writes (expected 50 to 100 ms per sector, data sheet) can lose the drive's files. Ending that needs a place where a sector of the FAT or of a folder is written before it is
    erased, and a repair at the start; it takes room in the flash.
- 2026-12-27, D19 built: the page is a step the host adds to the update flow itself (`WZT_SETMOVE`, `host_core_wiz.cc`; no flow file names it), `hc_move_offer` asks the plan of the move, `[Setup]` `Settings question` in
  `hostsetup_board.cc`, the later start `move_ask_pass` in `hostui.cc`. The page in the browser is the same one.
  - Proof: units of `test_hostcfg` (opened by an update, open until the answer landed, a write that fails, the next update, a new installation, settings on a card) and `test_coretable` (the page, RETURN alone, yes, a
    busy flash, ended before it); suites `hostapp` and `hostapp_render` green. `tests/hostapp/emu_host040.py --only=ask`, the released 0.3.9 run on the flash first, 480p and 720p, page at 480p: 27 rows, 0 FAIL
    (S17 in every case). `emu_host.sh` whole: all scenarios passed.
  - The host's own notices at the start (missing medium, cut copy) are drawn on F1 of the board: no gap as in the core application, nothing changed. At 480p the longest ones end in "..." on the note line;
    with the boot menu on the missing medium the page itself has the whole sentence.
  - Not seen in the emulator: several MultiCore folders, a stick that appears after the menu, and an answer while the recovery copy is written. Open: the board.

**A menu save the busy drive refused (2026-12-28, #528, from the tester's log in #511).** The check of the flash drive holds its lock for some seconds after the start. A core added in that time was in the menu, but `menu.cfg`
was refused ("Not saved: the flash drive is busy"), the line was covered by "is in the boot menu", and nothing wrote it later: a power cut before the next change of the list lost it. Now `hostui.cc` keeps
such a refusal in mind (`save_kept`) and writes list and settings once the drive is free (`save_held_pass`, `hc_cfg_save_all`). The key that took 7 seconds in the same log waited for the SHA-256 of the core that was just
being added; that is the work of the add, not a fault.
