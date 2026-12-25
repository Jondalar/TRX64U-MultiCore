# T359 Q5: the smallest trial

Nothing here has been run.

## Stage 0: fences only, no change of the gateware
- **Core:** msx2 (densest, 27,817 LUT, WNS 0.049). From the existing flat build, after `opt_design`.
- **Floorplan:** one pblock over all six clock regions without slice columns X28-29, X34-35 and X56-57 of rows 100-149 (7,450 slices, all 75 block RAM, all 120 DSP), `CONTAIN_ROUTING`, `EXCLUDE_PLACEMENT`. In it everything except `ddr`, the GTP core, clock and IO cells. The two left-out blocks go into the free columns, with about
  900 LUT of dummy logic for loader, pin hold and mailbox. No `HD.RECONFIGURABLE`. The 0.3.x script has this mode already (`T79_NO_DFX=1`, `old_build.tcl:122-126`).
- **Pass:** routed without overlaps, WNS >= 0 in at most the two passes the pipeline uses.
- **Time:** opt 0.5 + place 1.4-3 + route 2.3-6 + reports: about 10 min on the builder; with synthesis 14 min [E from M: msx2 synth 219 s, place 81 s, route 135 s].
- **Then the same for amiga1200, snes, c128, gba:** about 1 hour in all, one after another [E].
- Fails for msx2 and amiga1200 only: the way exists for the other cores and two stay on the flash way or lose functions. Fails for snes too: stop.
- It does not prove the clock spines and the pin paths.

## Stage 1: a real partition
Only if stage 0 passes. Needs the split of `top.v` into fixed part and partition (the real work), the two clock slots, the loader as RTL.
- **Configurations:** 1. fixed part + snes (75 block RAM, worst WNS) placed and routed, fixed part locked; 2. msx2; 3. c128 (both clock slots from `mmcm_sys`); 4. gba (both from `mmcm_core`, overriding clock); 5. host.
- **Pass:** all five routed, WNS and WHS >= 0, no HDPR critical warning, no `[Place 30-410]` (more than 12 clocks in a region), `pr_verify` clean, partial bitstreams written, fixed part identical in all.
- **Time:** about 15-25 min per configuration, 1.5-2 h for five [E, flat runs take 8-12 min; the locked part and the partition checks add].
- **Order matters:** the fixed part is routed once, with the first core, and frozen as it came out. If a later core fails, the first configuration changes and all others again.

## Stage 2: the board
Load msx2 -> host -> c128 over the ICAP 100 times: DDR2 pattern unchanged, picture back, no flash write. By Alex's word only.

## What makes the trial pointless
- The wear of the flash is solved by T358 part A; if 17 s at the first start of another core do not matter, nothing is left to win.
- Functions still to come that change pins, clocks or the DDR2 controller (T322 option 8, new A/V modes): first those, then a freeze.
- A core that must keep the whole chip: at 85 % today every core with new functions goes above 90 % of the partition.
- If the flash gets a second slot that is enough in practice.
