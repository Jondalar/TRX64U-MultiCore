# T387 — The ZX Spectrum Next boots from a normal folder, seen as its FAT32 SD card, and what it saves goes back into the folder without harm

**Status:** PROPOSED (2026-12-30). Built on the branch `zxnext-folder-card` of trx64-mc/sinclair; board test S12 passed with NextZXOS 2.09 on 2026-12-30 (50T), not released; open: a card of another distribution needs a core restart (§5); the fix is planned in §6.
**Repo:** trx64-mc/sinclair, `cores/zxnext/app` only (library `fatcard`, menu rows). No change in the host, the SDK or the gateware.
**Number:** T387 (registry: the table in `TODO.md`).
**Origin:** GitHub #275; Alex approved building it at once as work isolated in the core.
**Depends on:** SDK 0.10.0 (`sectors.mount_folder` and the device table `FolderHdApi`, T128), T116 (the Next core), T352 (network drives: SMB and NFS as drives of the file manager).
**Milestone:** M3.
**Architecture:** FAIL (2026-12-30), 7 findings, answered in D4, D7, D8, D9, D11, D12, D13, S3, S13 and S14; network drives (D14) came in after it. Second look and code review (2026-12-30): answered in D4, D5, D10, D14, D15 and S19 to S24. Third look (2026-12-30): seven findings, answered in D4, D5, D6, D16 and S25 to S31.

---

## §1 The problem

A user of the Next core needs an `.img` file with a FAT file system and NextZXOS in it. To add one game they open the image on a computer, copy the file and bring the
image back. The Amiga core already takes a folder as a hard disk (`Mount folder as HD0`, T128); the Next has no such row, and its card is FAT, not FFS.

- **P1 Seeing the folder.** A folder has to answer sector reads as a FAT32 card, without reading the files at the mount.
- **P2 Limits.** What a card cannot hold (size, number, names, files of 4 GB) has to be refused or left out with a reason.
- **P3 Writing back.** The machine writes sectors, in any order; the folder holds files. A half-written state must never reach the files.
- **P4 Power cut, full or missing medium.** At every moment the folder is the old one, the new one, or a save that was cut off after its journal: that one is completed when a folder on
  that medium is mounted in the Next again, and only then (another core or a computer sees it unfinished; the new content lies in `trx64/card0`).
- **P5 Others change the folder** (FTP, a computer) while it is mounted.
- **P6 A damaged card.** A machine that crashes while it writes leaves broken chains; they must not delete or cut files.
- **P7 The flow in the menu**: same rows as on the Amiga; the machine has to start over with the new card.

## §2 Scenarios — what proves it is solved

Test = `cores/zxnext/app/tests/test_fatcard.cc` (a FAT32 driver of its own plays the machine), in the core lane of the pipeline (`tests/units.sh`).

| # | Solves | Scenario | Test | Result |
|---|---|---|---|---|
| S1 | P1 | Given a folder with sub-folders and long names, when it is mounted, then no file is read; every file reads back byte for byte through FAT | `test_fatcard` S1; `fsck_msdos -n` on the dump | green; 14 objects, fsck without a finding |
| S2 | P2 | Given more than 8,192 entries or 4,096 in one folder, a name of 200 characters, a file of 4 GB, when mounted, then a refusal or "left out" with the reason | S2, S12 | green; the file above 4 GB is a listing entry with such a size, no real file |
| S3 | P2, P4 | Given a folder on an SMB or NFS drive, when mounted, read, written and ejected, then it works like SD and USB, and no block comes later than the machine is held (2.7 s), also during a save | `test_fatcard` `s3_share`: a file system with 4 ms a round trip and 0.9 MB/s; longest wait 100 ms | green in the model; **the real server is for the board** |
| S15 | P4 | Given such a drive, when the server is late once at any look for a file during a save, or the power goes in a save, then nothing is skipped, replaced or lost | `s3_share`: late at each of 19 places, a cut at every seventh change; control `fc_late` | green |
| S16 | P4 | Given such a drive, when the server is away for 1.5 s, then nobody notices; when it stays away, then the card goes out with a message, what was written waits, the eject is refused, and the save is done when it is back | `s3_share`, `test_zxnext` `folder_card()` | green |
| S17 | P2 | Given a drive that is set to read only, when mounted, then a message says that what is saved is lost at eject and where writing is switched on; the folder can be read and does not change | `s3_share`, `s16_server_refuses` | green |
| S19 | P3, P4 | Given a server that answers "no": in the chosen folder, then the mount is read only and says so; in a sub-folder, then the save waits, the message and a refused mount name the path, the machine reads the right data meanwhile, and the save completes by itself when the right is there; to the deletion of an old version, then the save is done | `s16_server_refuses` (refused rename, refused delete, refused probe) | green in the model; **a real server is for the board** |
| S20 | P3 | Given a machine that puts a new entry into the hole of a deleted one, when it renames a file or folder to `.BAK` and writes a new one, then both are in the folder | `s13_new_entry_first` | green; the build before lost the old content |
| S21 | P4 | Given a journal with a damaged header, list or count, when a folder is mounted, then the mount is refused, `trx64/card0` is named and nothing in it is touched; one of zeros, one under 512 bytes and a finished one are cleaned | `s14_damaged_journal` | green |
| S22 | P3 | Given a folder with files the board does not list (`.DS_Store`, hidden), when the machine deletes it, then it stays with them and the save is done | `s15_hidden_files`; the test's file system hides them as the board does | green |
| S23 | P4 | Given a stick on which one look for a file fails, or that is full at any step and has room again, then the folder is what the card says, no work file is left, and the person is told that the save waits and that it is done | `s17_local_hiccups`: 17 looks, 26 steps | green |
| S24 | P3, P6 | Given a sector that was refused and is written again, a folder that cannot be taken over with files in it, a moved file that was removed outside, when saved, then the first is saved, the second is told, the third is skipped | `s18_small_things` | green |
| S25 | P4, P5 | Given a save that was committed and waits (after a power cut at every step, or for a right on a server), when somebody changes a file it replaces, changes in part, renames or deletes, also to the same size, then their file stays whole under its name, the machine's version is beside it and stays known to the card, and it is told | `s19_changed_while_it_waits`: 88 cuts; controls `fc_no_outside`, `fc_unproven` | green |
| S26 | P6 | Given a card that shows its damage only while the changes are put together (two folders of one name), when saved, then nothing is deleted | `s20_doubt_found_late`; control `fc_doubt` | green |
| S27 | P3 | Given a folder with 200, 300 or 4,000 files, when the machine deletes it and makes it again in one save, then the save is done | `s21_full_folder` | green |
| S28 | P5 | Given a folder that is removed outside, or replaced by a file, when the machine writes into it, then it is made again (beside the file) and the save is done | `s22_folder_removed_outside` | green |
| S29 | P5 | Given a name that is taken at the last moment before the rename (file, folder with content, with a power cut), then theirs stays and the index has the name beside it: read, changed and deleted there | `s23_name_taken_late` | green |
| S30 | P5 | Given a file that is removed outside and that the machine changes in part, then this part is saved as `~card1`, the rest is zeros, and it is told | `s24_parts_missing` | green |
| S31 | P4 | Given a work folder with files that are not from this code, or an old version without a journal, when mounted, then they stay; a journal that cannot be read is not called damaged; a save tried often tells `~card1` once, when it is done | `s25_work_folder_and_texts` | green |
| S18 | P2 | Given an FTP folder or an Online result, when chosen, then a refusal that names FTP | `test_fatcard` `s2_limits` | green |
| S4 | P3 | Given a mounted folder, when the machine creates, replaces, patches, renames, moves and deletes, then the folder holds exactly that | S4; `fsck_msdos -n` on the dump | green; 6 created, 3 replaced, 3 moved, 2 deleted. fsck: two findings, both left by the test's own FAT driver (`..` of a moved folder, FSInfo count) |
| S5 | P4 | Given a save, when the power goes or the medium is full or gone after each single host operation, then the folder is old or new, and a committed save is completed at the next mount of a folder on that medium | S5, S7 | green; 304 cuts, 88 completed from the journal |
| S6 | P5 | Given a file changed from outside, when the machine changed or deleted it too, then the outside file stays and the machine's version is beside it | S6 | green |
| S7 | P4 | Given a full medium, when the machine writes, then the folder stays and a notice says so | S7 | green |
| S8 | P6 | Given five kinds of damage (broken chain, cross link, wiped directory, ...), when saved, then no file of the folder is touched | S8 | green |
| S9 | P3 | Given 3 MB and 150 files to save, when the machine writes meanwhile, then the run is dropped before its commit and done later; the menu is not held long | S9 | green; 29 slices, longest 20 ms (on the Mac, simulated medium) |
| S10 | P3 | Given a save being applied, when the machine reads, then it reads what it wrote | S10, S11 | green |
| S11 | P7 | Given the menu, when the folder and the size are chosen, then the machine starts over and the slot shows `<name> (folder)` | `test_zxnext` `folder_card()`; walk in ue2emu with pictures | green; console: `[sectors] unit 0: folder ...`, `[core] cold reset` |
| S13 | P3, P7 | Given a mounted folder, when the restart is refused, then the card comes out, the menu says so with the reason, and no sector was served to the old system; a write that comes before the restart is refused and told | `test_zxnext` `folder_card()` | green |
| S14 | P7 | Given a folder stored by "Persist medium mounts", when the core starts, then the machine is let go once and not restarted by the first service pass | `test_zxnext` `folder_card()` | green |
| S12 | P1 | Given a folder with NextZXOS, when mounted, then the Next boots from it, saves, and the save is in the folder | by hand on the board (the emulator has no Next gateware) | **pass** 2026-12-30, 50T, folder on SD, NextZXOS 2.09 (§5) |

Eleven negative controls for the write paths, each red as it must be: `fc_no_replay` (61 checks), `fc_redo_all` (34), `fc_no_outside` (4), `fc_vanished` (4), `fc_unclear` (1), `fc_no_pin` (4),
`fc_lost` (2), `fc_late` (3), `fc_doubt` (1), `fc_unproven` (20), `fc_in_place` (1).

## §3 Decision

**D1 A library of the core brings the device.** The base's sector engine serves any `FolderHdApi` table given to `sec_set_folderhd`; the TOML B entry `[[library]] fatcard`
binds it. Nothing in it names the Next, so it can move into the SDK.

**D2 The card**: MBR, one FAT32 partition (type 0C) at sector 2048, label `TRX64 CARD`. Every file and folder is one run of clusters, fixed for the life of the mount; boot
sectors, FAT and folders are computed per sector, file sectors read from the file. FAT16 lost: 4 GB at most and a fixed root folder.

**D3 Size**: 64 MB to 128 GB, typed as on the Amiga; it grows when the content needs more. The free space shown is half of the medium's free space less 16 MB, because
written data is on the medium twice until it is saved; the rest is marked as bad clusters.

**D4 Write-back.** Writes go to memory (FAT and folders) or into a scratch file under `trx64/` on the same medium (for a network drive: on SD or USB, D14), never into a file of the folder. One second after the last write
and at eject, reset, restart and core change: read the card's FAT and folders, compare, copy the new content beside, write a journal with a checksum, then rename. Until the
journal is complete the folder is untouched; from then on the save is completed, after a power cut at the next mount. Deletions come last. If the save fails, the eject is
refused and the folder stays mounted. Only a journal of zeros, one under 512 bytes (never committed) or a finished one lets the next mount clean `trx64/card0`; any other may name the only copy of a file: the mount is
refused. A step that finds neither its source nor its target is done only when a listing proves that both are gone. A changed file is always written anew as a whole (D16).

**D5 Deleting.** A file is deleted only when the card's FAT released its clusters. A damaged card deletes nothing: after 10 s only its good files are taken over, with a notice. An object is matched
by name only when the card has let go of its old first cluster: else it was renamed, and its new entry comes later in the folder. A folder with files the board does not list stays.

**D6 Changed from outside** (size or date differ, or a new name is taken): the outside file wins its name, the machine's version becomes `name~card1.ext`.

This is decided when the save is carried out, not before (D16).

**D7 Names**: long names both ways (a plain size check leaves out files of 4 GB and more). Left out: names of 127 bytes and more (the board's file manager cuts at 128) or not UTF-8, files of 4 GB and more (FAT32). Characters the
medium cannot hold become `_`. The hidden files of macOS and Windows and the folder `trx64` are not shown.

**D8 Limits and memory**: 8,192 objects at the mount, 4,096 in one folder, 4,096 new per mount, folders 64 deep. Estimate for the largest folder: index 0.9 MB, names about 0.4 MB (1 MB at most),
what the machine wrote 0.5 MB at most, and one block of 1.75 MB for the save: about 3.6 MB of the 5,921,792 bytes of T128 D9, the menu inside. The block is taken at the mount and given to each save,
so a save does not wait for memory; without it the mount is refused with "Not enough memory for this folder". A second mount makes its index beside the old one (about 1.3 MB more for a moment) and
shares the block; if that does not fit it is refused and the old card stays. In the emulator this core had 8,445,984 bytes free before the menu opened; not measured on the board. More than 4,096 new
files in one mount: the later ones cannot be saved, the menu says so and the eject is refused; switching off loses only those.

**D9 The machine starts over after the mount.** Its system still holds the FAT of the old card. Until it is let go from the reset no sector is served to it. A refused restart ejects the card and says
why; no write is dropped in silence. A folder mounted while the machine is held (the stored media at the start, a config) needs no second restart.

**D10 Read-only medium** (also a network drive that its owner has not opened for writing in the host's F8, `Network drives`, or a chosen folder in which the server refuses a test file): the mount works, a message and the slot say that changes are lost at the eject (as T128 D8).

**D11 Rows**: `Mount folder as SD card and reset` (as `Mount SD image and reset` beside it), `Use this folder`, `Size of the card in GB`.

**D12 What is shared with the Amiga's folder disk** (`folderhd`): the sector engine, the operation, the stored form and the table `FolderHdApi`. Not shared: the size parser (same inputs and results,
`folderhd.cc:1680`, tested with a table) and the scratch file with its runs, because both sit inside `folderhd.cc`, which cannot be linked without the FFS part. They become one when `fatcard` moves into the SDK.

**D13 Compatibility.** The stored mount has the form of T128 (`folder <path>, <size> GB`). A Next core without this library does not mount it: "This app has no folder disk." SDK gap: `FolderHdApi` and
`sec_set_folderhd` are not in the SDK's `api.md`; the library uses them from the headers.

**D14 Folders on SMB and NFS drives.** They are drives of the file manager (T352): `NetFs::open` hands their paths to it (`coreapp/src/netfs.cc:519`), files are read and written at an offset, and the free
space is known (`netshare.h:96`, `:103`). They count as such because no share can be named `SD` or `USB<n>` (`ndcfg_name_ok`).
- *Is it fast enough?* The gateware stops the machine while a block is missing, for 2^28 clocks of 100 MHz = 2.7 s (`zxn_sd.v`, `hold`). A cold block costs one read-ahead of 64 KiB: 71 ms at 0.92 MB/s plus
  the opening of the file (about 6 round trips of 4 ms), so about 0.1 s; the next 127 sectors come from memory. 0.92 MB/s was measured for the sending direction only. A read that met a save waited for the open
  journal, so on a share a journal holds 4 changes, not 64: 1.1 s in the model; since D16 a read does not wait for it (0.1 s in the model). If a block is later than 2.7 s, the machine runs on and its own driver reports a card error; a late answer
  belongs to an old request and is not taken for a new one (`mb_seq`).
- *The server goes away:* a read is tried again until 2.2 s have passed (a share connects again after 2 s). One try can itself take 5 to 6 s with a server that hangs, longer than the 2.7 s the machine is held; the same with a NAS whose
  disks sleep (README). Then the card goes out: the Next sees no card. The first failed block still arrives as zeros, because the sector engine
  has no way to answer with an error; from then on no write is taken, so those zeros cannot be saved. What was written before waits in memory and on SD or USB, is tried again every 30 s, and is lost only when
  the board is switched off; the menu says so. A server that hangs stops the menu for 6 to 12 s per try.
- *Not there, or not answering?* A file counts as missing on a share only when a listing without it was read. Before, a late answer would have skipped a step of the journal, and an NFS rename replaces a file without a word.
- *The scratch file* lies on the SD card or the USB stick with the most free space, the new files and the journal on the share.
- *Names:* what FAT cannot hold (`: * ?` and so on) and a second name that differs only in case are left out and counted.
- *Memory:* two open files instead of six, up to 256 KB of read-ahead each: 0.5 MB more than in D8, the library of the network drives not counted.

**D15 A server that answers "no", and saves that wait.**
- The test file is written in `trx64/card0` and then in the chosen folder (`trx64-write-test<n>.tmp`; a person's file of that name is passed over) and removed again. Refused: read only (D10).
- A step refused in a sub-folder is tried again; the notice and a refused mount name the path and `trx64/card0`. Until it is done, a read follows the renames that are done already.
- A deletion that is refused while the medium answers counts as done: an old version stays in `trx64/card0` and goes at a later mount; its number is not used again.
- A save that fails is told on every medium, once, and once more when it is done ("what waited is saved"; with the card out also "Mount the folder again").

**D16 What is allowed to touch a person's file.** One rule instead of single repairs:
- No file of the folder is written, replaced or deleted in its place. It is renamed into `trx64/card0` as `o<n>`. There one look compares size and date with those the index had, which stand in the step of the journal
  (magic `TRXCARD2`). Only the very file is deleted, at the end; any other goes back to its name before the machine's version comes, which then finds the name taken. The look is made again after each failure and at each mount. A file that is only moved is not compared: nothing deletes it.
- Patching in place is gone. *Cost:* one changed sector writes the whole file (time, wear) and needs its size as free space; if that is missing, the save waits and says so.
- The dates of the new files are read in the work folder before the commit; a rename keeps them. So a change made right after a save is seen.
- A name taken at the last moment changes the rest of the journal: the new list goes behind the old one, then the header points to it (one sector). The index gets the same name.
- One board for each network drive at a time: the work folder is one for the drive (README, no code).
- PLACE and MKDIR make missing folders on their way.
- A folder is removed by a call that refuses one with something in it; nothing in it is removed for that, also not `Thumbs.db` or `._x`.
- The work folder is cleaned of `n`, `g` (an old version that was proven, but could not be deleted), `scratch` and the journal only. An `o` without a journal stays and is told.
- One journal takes 4,352 objects when they need each other's names (a full folder deleted and made again); a read no longer waits for the journal, it follows the renames.

## §4 Out

Proposed; each needs Alex's yes.

- **Folders on FTP and in the Online results**: a file is fetched whole into memory (`FTP_MAX_FILE`, 6 MB, `coreapp/src/ftp_api.h:11`) and stored whole, and the free space is not known. #275 does not ask for them.
- **The original date of a file the Next saves**: the board's file manager has no call to set it; the file gets the date of the save.
- **Outside changes seen while mounted**: a machine keeps the FAT in memory; they show after the next mount.

## §5 Decisions taken while building

- Kept small on purpose (a hobby system): one reserved block and lower limits instead of a memory manager; a refusal instead of handling more than 4,096 new files; no real 4 GB file in the tests; on a share one retry and then "gone", no reconnecting card.
- A journal that is there but cannot be read, or finds no memory, refuses the mount. Before, a lack of memory counted as "no journal" and the clean-up would have removed a committed save.
- The board's C++ library has no `new (std::nothrow)`: the RISC-V link failed; the device is made with `malloc` and placement `new`.
- App for RISC-V: 1,623,872 bytes with the library.
- A journal holds 64 changes on SD and USB. Fewer would shorten the wait of a read during a save on a slow stick, but each journal costs a whole walk of the card (S9: 150 files are 3 journals with 64, 10 with 16), so it stays; for the board.
- A file the Next names with a dot at the start is not in the board's list, so its next
  change goes beside it as `~card1`.
- Limits that stay: size and date tell a changed file, and FAT keeps dates in steps of 2 s; a change in the same 2 s that keeps the size is not seen. The version beside a file that was changed outside before the save
  read it can hold parts of both; it is told. More than 4,352 objects that need each other's names in one save (several full folders deleted and made again at once) are not saved; the menu says that the save waits.
- Time of the longest steps with 4,000 objects in one save, on a Mac: 3 ms with files, 15 ms with sub-folders; not measured on the board.
- Not tested: a file within 511 bytes of 4 GB (by reading only).
- Not measured: a real SMB or NFS server, the start with a stored folder on a share before the network is up, speed on the board, how NextZXOS orders its writes, cards over 32 GB with NextZXOS.
- **Board test 2026-12-30 (S12; 50T, a folder on the SD card, 1 GB card):** NextZXOS 2.09 (295 entries) boots from the folder. From NextBASIC (`cores/zxnext/app/tests/board/t387_card.py`): SAVE of 8,192 bytes, MOVE, ERASE, `.mkdir`,
  `.cp` of 300,001 bytes into the new folder, SAVE of 16 bytes: all in the folder within a minute of the mount; the renamed file, the copy and the three untouched files compared by SHA-256: equal. The firmware's own save (`config.ini`) came back too.
- **Found on the board:** every folder was refused with "An earlier save ... cannot be finished". The board's `printf` has no `%.*s`; two paths were put together with it. Repaired (4ffe692); the Mac tests use the normal `printf` and could not see it.
- **Open, found on the board (cause and fix: §6):** after a mount of another distribution (2.10 after 2.09) the Next says `Version mismatch`: the reset did not load the ROMs of the new card (a mark written into the ROM in the DDR2 was still there after it). After a restart of the core
  2.10 (894 entries) boots. By the code: `zxnext.vhd` enables its boot ROM at a reset only in config mode, which the firmware leaves; our reset does not set it again. `Mount SD image and reset` uses the same reset (not tried).
- Not tested on the board: SMB, NFS, USB, the 100T, a power cut during a save.

## §6 A card with another NextZXOS version: `Version mismatch` after the mount

**The question at the end is decided: `Reset` in F1 always starts from the card, as F1 of a real Next** (Alex, 2026-12-30: "Ja, darfst du so starten", to the five assumptions named before the night).

**Status:** built 2026-12-30 (`a00f181`, 0.6.0, app only), unit test green (S34), not on a board: S32, S33, S35, S36, S37 are open. Architect PASS with four corrections (taken in).
**Decided while building, for Alex to see:** the start program also writes `NEXTREG 0A,01` after `NEXTREG 03,07`. No reset clears the DivMMC automap bit (`zxnext.vhd:1126`, `:5196`), so it stays on after NextZXOS has used it, and the ROM loading of the firmware
could then go into the DivMMC. `01` is the value after power-on.
Line numbers: `rtl/zxnext.vhd`, `trx/*.v` and `app/lib/*` of `cores/zxnext`; "top" and "firmware" are the public Next sources (`zxnext_top_issue5.vhd`, `src/firmware/app/src/boot.c` of tbblue).

### Cause

1. The ROMs of the Next are files on its card. At a real start the boot ROM loads `TBBLUE.FW` from the card, and this firmware copies the ROMs into the memory (`boot.c`, `load_roms`). In our core that memory is the DDR2.
2. The boot ROM is seen by the CPU only while `bootrom_en` is 1 (`zxnext.vhd:1856`). A reset sets it to 1 only when `nr_03_config_mode` is 1 (`:5109`).
3. Both are 1 only as start values of the bitstream (`:1101`, `:1102`). No reset sets `nr_03_config_mode`. The one other way to 1 is a write of 7 to NextReg 3 (`:5147`).
4. The firmware ends with a write of the machine type to NextReg 3. That clears config mode (`:5149`). Then it writes 1 to NextReg 2, a soft reset, and the ROMs in memory start.
5. Our Reset sets the reset bit of `CTRL`, waits and clears it (`zxn_init`, `zxn_release`). In `zxn_core.v` that becomes `i_RESET`, the same input the soft reset of NextReg 2 uses. It empties the caches, not the DDR2.
   So the CPU starts in the ROMs of the old card, and these find the system files of the new card: `Version mismatch`.
6. A real Next has two resets. F4 is the soft reset: it is what our Reset does today. F1 is the hard reset: the top starts `flashboot` (top `:1095`), the FPGA loads its core again, and all start values are back.
   Our wrapper gives `o_RESET_HARD` the same short reset as `o_RESET_SOFT` (`zxn_core.v`, `rsoft_q`).

All three ways are hit: `Mount folder as SD card and reset`, `Mount SD image and reset`, and `Reset` after `Mount SD image`. All call `boot_cold_reset`.
When the machine started without a card and the image comes later, it works: the firmware never ran, so config mode is still 1.

**Why the trial with a small program (NextReg 3 = 7, NextReg 2 = 1) can fail.** Two traps are in the code. Which one it was is not known, because the place of the program is not recorded.
- *DivMMC.* A reset makes address 0 an entry point of the DivMMC (`nr_b8` = 83, valid, delayed). With DivMMC on, only the first byte comes from the Spectrum ROM. From address 1 on the CPU reads the DivMMC ROM at `0x10000`.
- *Config mode moves the ROM.* After NextReg 3 = 7, addresses 0 to 3FFF show the bank in NextReg 4 (`:3044`), and no reset clears NextReg 4. For a +3 type machine the firmware leaves 3 there (four ROM banks, the last is 3).
  Without DivMMC the second instruction is then read from another bank and never runs.

### Can the application do it alone? Yes

- **A, a start program in the memory.** The application can write the whole 2 MB while the machine is held (`ddr_write`, as for the SD sector), and the reset empties the caches. It puts a jump at address 0 and a short program into RAM, where neither trap reaches it.
  The program sets config mode and resets; the boot ROM then loads everything from the new card.
- **B, `Restart Core`.** It writes what is pending, notes the media in `restart.cfg`, loads the bitstream and the application again through the host and mounts the media again. This is exactly F1 of a real Next, and it works today.
  It needs a host that knows the request (0.4.0). The screen goes away and the core starts anew; the seconds are not measured.
- Only clearing the memory does not help: the boot ROM stays off, and the CPU would run zeros.

### The gateware way

- `zxn_core.v`: a flop that is set by `rst_r` and stays set until `rcount` is 0. `rst_r` itself is not enough: the machine has no clock enables while it is on.
- `zxnext.vhd`, as edits in `tools/zxnext_gen.py` (`rtl/` is never edited): a new input; with it a reset sets `nr_03_config_mode`, `bootrom_en` and `nr_02_reset_type` = `100`.
  The registers a reset leaves alone need it too: the port enables 82 to 85, 8C, 80, 8F.
- About 20 lines, then `gen/` made anew and **a new bitstream for the 50T and the 100T**.
- Risk: small in logic, but a new place and route with a new timing result, and a board test on both FPGAs.
- Gain over A: the Next also reads "last reset: hard" in NextReg 2.

### Scenarios

| # | Scenario | Proof |
|---|---|---|
| S32 | Given a Next that runs from card A, when a folder with another NextZXOS version is mounted by `Mount folder as SD card and reset`, then it boots B without `Version mismatch` | board: 2.09, then 2.10, then 2.09 |
| S33 | The same with `Mount SD image and reset`, and with `Mount SD image` followed by `Reset` | board |
| S34 | Given any `Reset`, then the memory is cleared and the start program is in place after the hold and before the release, and no sector is served before the release | `test_zxnext`: order of the writes and the bytes |
| S35 | Given a first start, and a card that comes later, then both start as today | `test_zxnext`; board: one normal start |
| S36 | Given DivMMC off in `config.ini` of card A, when B is mounted, then B boots | board, once |
| S37 | Given the same card and a file saved just before, when `Reset` is chosen, then the file is there, and `autoexec.bas` runs as after a start of the core | board |

### Decision (proposed)

**D17 The application starts the Next as F1 does (way A).** In `zxn_init`, after the hold:
1. Clear the 2 MB of the machine. This is needed, not only tidy: after a soft reset NextZXOS trusts two stored bytes when they fit together (`enNextZX.rom` 2.10, 0xAA46); zeros do not, and it then starts as at power-on, `autoexec` included. That these bytes lie in the cleared memory is inferred; S37 is the proof.
2. Write `C3 00 80` (`JP 8000`) at `0x00000`, `0x04000`, `0x08000`, `0x0C000` (Spectrum ROMs), `0x10000` (DivMMC ROM), `0x18000` and `0x1C000` (Alt ROMs). Whichever is mapped at address 0, the same three bytes are read; the exception is an expansion bus switched on by software, there `Restart Core` helps.
3. Write the program at `0x48000`, which is `8000` for the CPU after a reset:

```
DI
NEXTREG 8C,00   NEXTREG 8F,00    ; Alt ROM, mapping: as at power-on
NEXTREG 85,FF                    ; the next reset sets the port enables 82 to 85 to ones by itself
NEXTREG 03,07                                                  ; config mode
NEXTREG 02,01                                                  ; reset: now the boot ROM is on
JR $
```

- About 30 lines in `zxnext.cc`. No change in the host, the SDK or the bitstream.
- At a first start the boot ROM is on anyway, and the program is never read.
- Every `Reset` does this, not only the one after a mount. So no way is forgotten, and `Reset` is F1 of a real Next. It costs the firmware's start screen each time.
- Difference to a real F1: NextReg 2 says "soft" to NextZXOS, because only the bitstream's start value gives "hard" (`:1736`). With the memory cleared, NextZXOS 2.10 goes the same way as after "hard" (step 1); 2.09 was not read, S37 shows it.
  Banks 5 and 7 (block RAM), NextReg 04, 11, 7F, parts of 05 to 0A and the machine type in 03 also stay; nothing was found there that stops the boot.
- If the board shows that NextZXOS needs "hard", the mounts and `Reset` call `Restart Core` (way B) until the next bitstream has the gateware way.

### Out

- The gateware way, now. It can go in when the core gets a new bitstream for another reason.
- A row for the soft reset (F4). Today's `Reset` is that one; nobody asked for both.

### Question for the owner

What should `Reset` in F1 do when the card was not changed?
**1** = always start from the card, as F1 of a real Next (proposed: one behaviour; it adds the time of the firmware start, not measured, and clears all memory of the Next each time; `Board issue` then works at `Reset`, which it does not today).
**2** = as today, quick, with the ROMs in memory; only a changed card starts from the card (more code: every way of mounting has to note the change).
