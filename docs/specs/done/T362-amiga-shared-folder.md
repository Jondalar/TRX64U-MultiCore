# T362: a shared folder for the Amiga cores

Status: DONE, 2026-12-26 (released with version 0.9.0 of both Amiga cores), asked by mirkofu (#503), decided by Alex. Core repository: `trx64-mc/amiga` (Amiga 500 and Amiga 1200).

## 1. Problem
A folder mounted as HD0 to HD2 (T128) is read once at the mount and shown to the Amiga as a finished hard disk. A file that arrives later (FTP, a PC on the
network drive) is not in it, not even after a reset. AmigaOS keeps the directory and the bitmap of a hard disk in its memory, so new blocks cannot be put under it
while it runs (T128 C8).

## 2. Scenarios
- S1 The driver is installed on the Amiga once; `mount share:` shows the volume; it lists the chosen folder.
- S2 A file uploaded by FTP while the Amiga runs is in the next listing, without a reset, a new mount or a key.
- S3 Files are read and written from the Amiga, byte for byte; directories made; files renamed and deleted.
- S4 The folder is on the SD card, a USB stick or a network drive.
- S5 No folder chosen, or its medium gone: the volume answers with an AmigaDOS error, the Amiga does not hang.
- S6 A reset of the Amiga in the middle of a request: files are closed, the next start works.
- S7 The hard disks (HDF and folder) work as before.
- S8 Both cores close timing.

Proof: S2 to S6 host test with the driver's own requests, the window in simulation, S8 the build; S1 to S4 and S7 on the board by Alex.

## 3. Decision
- D1 (Alex, 2026-12-25: "Ja. Bau das noch. Dann die Cores nochmal komplett und Releasen."): MiSTer's way. The Amiga runs MiSTer's file system driver, unchanged; the
  core gives it the 8 KB window at `$DD4000` it talks through, and the application answers the requests on its own file services.
- D2 (coordinator) The folder mounted as a hard disk stays as it is (S7); the shared folder is a second way, not a replacement.

## 4. Out
- Protection bits and file comments, as in MiSTer's (its handler answers them without storing them).

## 5. Built
(open)

## Board test, 2026-12-25 evening: not usable as built

- Alex stopped the test of the driver installation, and says why (translated): "I never claimed that I do not want to install anything. I only do not want to put drivers of which I do not
  know whether they work into the only 2 hard disk images I have." The volume was never seen on a real AmigaOS, so the shared folder is unproven.
- **Decided (Alex, 2026-12-25, translated):** "It should work like a Linux guest system in QEMU. So I would expect that there is some kind of disk shown, which then appears in my system. I
  double-click it, install something, and after that this shared folder is there." So: the core brings a driver disk, one action in the menu inserts it, a double-click on Install does the
  rest, Remove takes it away again. Proven in an emulator with a real Kickstart and a copy of a real Workbench before he tests it.
- **Decided (Alex, 2026-12-25, translated):** "Does it have to be called MiSTer? Can it not be called Shared?" The volume is `Shared`. `MiSTer:` stays as an alias without an icon, because
  AmigaVision looks for that name and writes its crop file there.
- HD2 did not show up. It is on the second IDE channel (`gayle.v`, `port_num = addr[12]`); MiSTer's README: 2 IDE devices by default, the secondary ones need IDEFix97 or AtapiMagic.
- HD1 did not show up either: the boot disk `Horst_a600.hdf` was made on 2026-10-19 from a folder with amitools, which writes the RDB flags 0x7 by default (last disk, last LUN, last
  target), so the Amiga stops looking. Any image made with amitools has them. AmigaVision's has 0x2. To build:
  the core clears the "last" flags when the Amiga reads the block and corrects the checksum; the file is not changed.
- MiSTer crop (T364): AmigaVision writes `Amiga_vadjust.dat`, the core looked for `Minimig_vadjust.dat`; corrected in 56295bf. The file reaches the core only through the shared volume,
  so the crop waits for it.

## Built and proven in an emulator, 2026-12-25 night

- F5 "Insert driver disk" puts the disk into the first empty drive; its icon comes up on the running Workbench; Install asks once, writes `L/trxshare-handler`, `Devs/DOSDrivers/SHARE` and
  its icon, and the volume Shared is there at once and after every start. Remove takes the three files away again.
- Proven with FS-UAE, Kickstart 3.1 (40.068), a copy of a real Workbench disk and the application's own `amiga_share.cc` behind the window: files both ways equal, reboot, Remove with all
  13,556 files of the system disk as before, another machine without the window (normal start, nothing written), a full and a write-protected disk (plain message).
- AmigaVision's own `mount-misterfs` and `avs-vadjust` ran with and without a folder: the 1024 bytes of the crop table arrive in both cases.
- Changed against D1: MiSTer's driver program is not used any more. It cannot take its volume away and waits for ever on a machine without the window. `handler.c` is written anew on MiSTer's
  requests (GPL-3.0, named in the NOTICE).
- Needs SDK 0.8.2 (pull request open): "Create folder here" in the picker, the driver disk's file read-only, images made with amitools no longer hide HD1. With SDK 0.8.1 the rest works.
- **Board, 2026-12-26 (Alex, Amiga 1200, 0.9.0-dev+ccb86384, Board Test page): PASS** for the driver disk's icon, Install, files in both directions without a reset, and
  the volume after a reset. AmigaVision's whole image with the driver: PASS with the crop (T364).
- Found in the same session and repaired (trx64-mc/amiga 324b65f): a hard disk changed in the menu kept the old disk's size in the gateware until the core was loaded
  again ("Read 2 Error 173" from AmigaVision). Board, 2026-12-26, 324b65f2 with SDK 0.8.2 (Alex, translated): "Amiga works!"; the disk
  change by hand is not ticked as a step of its own.
- Not proven: a 68000 with Workbench 2.1 or later.

## Review and repairs, 2026-12-26

An independent review of the whole branch, after the board test, found that ordinary commands could lose files; the release was held. All of it is repaired (trx64-mc/amiga `shared-folder`, 809a1e3), no new bitstream:

- A folder renamed into itself, an open file overwritten, deleted or opened by a second writer, and the image of a mounted drive (or its folder) changed through the share are refused, "object is in use"; FAT's upper and lower case count as one.
- A folder change in the menu never gives an old key to a new object; a reset made on the Amiga closes everything (the driver says "started" at its start: a driver installed before needs `Install` once more).
- The close of a written file answers an error; leaving the core, Load config and power off write open files back first; deleting a drawer deletes all of it; `Remove` started again puts the other driver back.
- **D10** (Claude, told to Alex the same day) A folder on an FTP host is read only: the SDK does not say whether the upload arrived. SD, USB, NFS and SMB are written.
- In a folder that is mounted as a hard disk the share changes nothing, because the hard disk keeps its own picture of it.

Proof: `tests/share/run.sh` 857 checks, 0 failed, one case per finding; `tests/share/emu/safe.sh` on a real AmigaOS 3.1 in an emulator, 12 of 12; both cores' own tests green. Open: the board (install again, copy both ways), a real FTP host.

**Board, 2026-12-26 (Alex, Amiga 1200, 0.9.0-dev+cb63e61d with SDK 0.8.3):** the new driver installs, copying works, Pause shows the still (Amiga 500). A file of 7 MB on `Shared` dropped on the Workbench disk's Trashcan took "for ever" and stayed on `Shared`;
likely the Workbench copied it to its own disk (a Trashcan belongs to one volume), not proven. Deleting with Icons, Delete is not tried on the board; in the emulator a drawer with 96 files is deleted.
