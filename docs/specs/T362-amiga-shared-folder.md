# T362: a shared folder for the Amiga cores

Status: IN PROGRESS, 2026-12-25, asked by mirkofu (#503), decided by Alex. Core repository: `trx64-mc/amiga` (Amiga 500 and Amiga 1200).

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
