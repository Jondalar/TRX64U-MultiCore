# T295 — The Amiga cores mount a third hard disk (HD2), from an image or a folder (#289)

**Status:** PROPOSED (2026-12-11), asked by Alex for 0.3.2; scenarios and design not written yet.
**Repo:** TRX64U-MultiCore — `cores/amiga/`, `cores/amiga1200/` (gateware glue and app).
**Number:** T295 (registry: the table in `TODO.md`).
**Origin:** #289 (Alex, from #283): a third `.hdf` on the bus, mounted from a folder, so files move between the Amiga and the host's
file system (by FTP). Alex (2026-12-11, translated): "Basically it is *only* a third hard disk. If the core can do it already -> easy,
otherwise a gateware extension. A normal SCSI can do more than 2."
**Depends on:** the folder mount of HD0/HD1 (`Mount folder as HDx`, `cores/amiga/app/lib/amiga.cc:135-136`).
**Milestone:** M3.

---

## §1 The problem

Read from the code on 2026-12-11 (to be completed):

- The bus is Gayle's IDE, not SCSI: two channels (`ide0`, `ide1` in `cores/amiga/rtl/src/minimig-aga/gayle.v`), each with master and
  slave (`present[1:0]` in `ide.v`). Gayle can take four drives.
- The TRX glue wires two: `amiga_regs.v` has `hdf_present[1:0]`, `hdf_size0`, `hdf_size1` (mount registers at `R_AM_HDF_MOUNT` and
  `+8`); `amiga_sdc.v` has six slots (four ADF, two HDF); `gateware.toml` block `am_hdf` has `count = 2`; the app lists HD0 and HD1.
- So a third disk is a gateware extension of the glue (a third mount and size register, a seventh slot, its IDE place), the app row
  HD2, in both cores (`amiga`, `amiga1200`): two Vivado builds.

## §2 Scenarios — what proves it is solved

(to write)

## §3 Decision

- **D1 (Alex, 2026-12-11): built for 0.3.2.** Asked: "Does #289 go into 0.3.2?" (after the reading above). Alex (translated): "Yes please."

## §4 Deliberately out

(to decide with Alex)

## §5 Building

(empty)
