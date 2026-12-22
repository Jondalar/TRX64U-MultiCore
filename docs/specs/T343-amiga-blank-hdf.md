# T343 — Both Amiga cores create a formatted hard disk image (.hdf) from the menu

**Status:** IN PROGRESS (2026-12-22).
**Repo:** trx64-mc/amiga (`cores/amiga/app`, `cores/amiga1200/app`); no gateware, no SDK change. The spec stays here with T122 and T128.
**Number:** T343.
**Origin:** @cberthe067 in #232, issue #432. Alex, 2026-12-22 (translated): "432 and 433 specs. Go. Write them, then implement in the Amiga repository. I test the cores on the board once afterwards."
**Depends on:** T122 (create flow, `newfile`), T128 (`amiga_ffs`: RDB, partition, FFS), T336 (the repository).
**Milestone:** M3.

---

## §1 The problem

A person wants an empty hard disk for the Amiga, to install Workbench on it from `install.adf`. The menu creates an empty ADF, but no HDF. An empty file made on
a PC does not work: `nanomig.v` takes the geometry from the Rigid Disk Block in sector 0 and reports "no drive" without `RDSK`. T122 §4 left the HDF out because size
and geometry are the user's choice. Today's way is an empty folder mounted as HD0 (T128), which is no file that can be copied to an emulator or a CF card.

- **P1 The entry:** a task beside "Create blank ADF", offered at the empty HD slots.
- **P2 The choice:** folder, name and size in the one prompt the menu has.
- **P3 The disk:** the Amiga sees a partition that is formatted and takes files at once.
- **P4 The medium:** a big file is made without writing all of it; a full medium, FAT32's file limit and a cancel leave nothing behind; no existing file is overwritten.

## §2 Scenarios

| # | Solves | Scenario | Test |
|---|---|---|---|
| S1 | P1 | HOME, empty HD0: the row's tasks offer "Create blank HDF" beside "Mount folder as HD0" | the description tests of both cores (`desc`, `keywalk`) |
| S2 | P2 | `work 250MB` makes `work.hdf`, 250 MB, volume `work`; `work` alone makes 500 MB; `2GB` alone makes the next free `blank.hdf`; `work 5GB` is refused with the limit named | unit `newhdf` |
| S3 | P3 | The image read back by T128's independent reader rules: RDB and PART checksums, `RDSK` geometry x 512 = file size, boot block, root in the middle, every bitmap block and extension, exactly the metadata blocks in use | unit `newhdf` (20 MB, 500 MB, 4095 MB) |
| S4 | P4 | An existing name is refused and its bytes stay; too little free space is refused before a byte is written; a write error and a cancel remove the partial file | unit `newhdf`, with the write error as the control |
| S5 | P3 | `xdftool` / `rdbtool` (amitools) open the image, list the partition and the empty volume | by hand on the builder, output in §5 |
| S6 | P1-P4 | Create `blank 500MB`, mount it as HD0, boot `install.adf` (A1200, Kickstart 3.x), install Workbench, eject the floppy, boot from the HDF | board (Alex) |

## §3 Decision

- **D1 Formatted, one partition.** RDB + one bootable partition `DH0` over the whole disk, FFS international (`DOS\3`), empty volume: the layout T128 D2 uses (16 heads, 63 sectors).
  An installer can start at once. HDToolBox can still repartition it.
- **D2 One prompt.** "Name and size of the new HDF", prefilled `blank 500MB`. The last word is the size when it is a number with `MB` or `GB` (`0.5GB` too); without one it is 500 MB.
  The menu's task has one text field; a second question would need an SDK change.
- **D3 10 MB to 4095 MB.** Upper limit: one file on FAT32 is smaller than 4 GiB, and Kickstarts before 3.1.4 address 4 GiB. Sizes round down to whole cylinders (504 KB).
- **D4 Only the metadata is written.** The file is extended to its size, then RDB, partition block, boot block, root and bitmap are written in steps with progress. Unused blocks keep what the medium
  held before; FFS never reads a free block. Consequence: the bytes of deleted files can be in the image, as with every quick format.
- **D5 In the repository of the cores.** `newhdf.cc` with the operation `amiga.create_hdf` and the state `amiga.suggest.hdf`, the same file in both cores' `app/lib`.

## §4 Out

- PFS3/SFS, several partitions, RDB only: HDToolBox does it on the created disk.
- Installing Workbench or copying files into the image: T128's folder disk is for that.
- Mounting the new image at once: the person mounts it from the Library, as an ADF.

## §5 Built

- 2026-12-22: `newhdf.cc` in both apps, the task and the drive list. S1 to S4: unit `newhdf` (about 8,800 checks) and both cores' app tests. S5: amitools `rdbtool` and `xdftool` list the disk and
  the empty volume, make a folder and a file on it (20 MB, 500 MB, 4095 MB). `xdfscan` reports the last bitmap long: it expects free bits for blocks behind the end of the partition;
  the folder disk (T128) writes the same layout.
- Review: the free space was asked for the file that does not exist yet, so the check never ran; it asks the folder now, and a file that did not reach its size is an error.
