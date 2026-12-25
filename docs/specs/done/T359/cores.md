# T359 Q4: which cores fit

Numbers: newest bitstream release of each core, host 0.3.7 [M: rep/<core>/utilization.rpt, timing.rpt]. "LUT in the partition" = LUT minus the 1,042 LUT that move to the fixed part (DDR2 controller, GTP). 29,800 LUT = largest legal partition (fixedpart.md, [E]).

| Design | LUT | of 32,600 | LUTRAM/SRL | FF | BRAM (75) | DSP (120) | WNS ns | LUT in the partition | of 29,800 [E] |
|---|---|---|---|---|---|---|---|---|---|
| msx2 | 27,817 | 85.3 % | 1,108 | 26,807 | 62.5 | 41 | 0.049 | 26,775 | 89.8 % |
| amiga1200 | 27,614 | 84.7 % | 875 | 28,470 | 67.5 | 51 | 0.248 | 26,572 | 89.2 % |
| c128 | 26,860 | 82.4 % | 638 | 26,985 | 73 | 35 | 0.197 | 25,818 | 86.6 % |
| gba | 26,578 | 81.5 % | 1,047 | 23,204 | 65.5 | 66 | 0.063 | 25,536 | 85.7 % |
| amiga | 26,354 | 80.8 % | 883 | 29,411 | 66 | 41 | 0.187 | 25,312 | 84.9 % |
| pet | 26,021 | 79.8 % | 3,373 | 24,801 | 73 | 33 | 0.178 | 24,979 | 83.8 % |
| msx | 25,800 | 79.1 % | 1,103 | 28,332 | 36 | 42 | 0.175 | 24,758 | 83.1 % |
| neogeo | 25,666 | 78.7 % | 2,349 | 25,300 | 75 | 31 | 0.193 | 24,624 | 82.6 % |
| snes | 24,552 | 75.3 % | 540 | 22,946 | 75 | 53 | 0.016 | 23,510 | 78.9 % |
| c64scpu | 24,487 | 75.1 % | 817 | 24,529 | 70 | 39 | 0.178 | 23,445 | 78.7 % |
| zxnext | 23,211 | 71.2 % | 776 | 24,306 | 55.5 | 33 | 0.191 | 22,169 | 74.4 % |
| nes | 20,525 | 63.0 % | 461 | 20,961 | 33.5 | 32 | 0.088 | 19,483 | 65.4 % |
| cpc | 19,747 | 60.6 % | 560 | 22,399 | 72 | 33 | 0.376 | 18,705 | 62.8 % |
| gameboy | 19,173 | 58.8 % | 739 | 22,133 | 49 | 48 | 0.080 | 18,131 | 60.8 % |
| atari800 | 19,070 | 58.5 % | 552 | 23,591 | 54 | 35 | 0.125 | 18,028 | 60.5 % |
| vc20 | 19,012 | 58.3 % | 660 | 21,891 | 46.5 | 33 | 0.148 | 17,970 | 60.3 % |
| c264 | 17,945 | 55.0 % | 676 | 20,380 | 68.5 | 33 | 0.172 | 16,903 | 56.7 % |
| zx | 16,997 | 52.1 % | 519 | 20,252 | 67.5 | 33 | 0.113 | 15,955 | 53.5 % |
| apple2 | 16,978 | 52.1 % | 588 | 22,403 | 61 | 33 | 0.297 | 15,936 | 53.5 % |
| ddt_novic | 14,665 | 45.0 % | 520 | 17,238 | 26.5 | 44 | 0.296 | 13,623 | 45.7 % |
| host | 14,159 | 43.4 % | 670 | 16,384 | 28.5 | 37 | 0.270 | 13,117 | 44.0 % |

All 21 are met in the flat flow in the first implementation pass (place 0.6-2.9 min, route 0.6-4.3 min) [M: vivado.log], so none of them is at its routing limit today.

## Block RAM
snes and neogeo use 75 of 75, c128 and pet 73, cpc 72. They fit only because the fixed part takes none and the partition contains every block RAM column. The same holds for any later core. DSP (max 66 of 120) is no limit.

## What density is proven
- In a partition with RESET_AFTER_RECONFIG on this device: 85.1 % routed (A500 core, 14,298 of 16,800 LUT, ADR-0063); not routed: host at 79.9 % (T133) and 81.5 % (T283 D4), c64u at 81.2 % and 83.7 % (skill fpga-gateware §2). So between 80 and 85 % it was luck in partitions of half the chip and awkward shape.
- Flat on the whole chip: 85.3 % (msx2) routes in 2.3 min.
- The new partition is 91 % of the chip and nearly the whole width, so it should behave more like the flat case than like the old half [E]. msx2 (89.8 %) and amiga1200 (89.2 %) would be above everything ever routed here, c128 (86.6 %) and gba (85.7 %) just above.

## The three tightest
| Core | Why | Critical path [M: timing.rpt, crit.py] | Depends on |
|---|---|---|---|
| msx2 | most LUT, 89.8 %, WNS 0.049 ns, already built without network and JTAG debug | RISC-V instruction cache tag -> tag, 9.90 ns, 12 levels, 65 % route | placement of the CPU block, inside the partition; density |
| snes | 75 of 75 block RAM, WNS 0.016 ns | 65C816 path at 100 MHz, 9.81 ns, 16 levels, 75 % route | distance to block RAM columns, the real clock limit of the core |
| amiga1200 | 89.2 %, 67.5 block RAM | instruction cache tag 0.248 ns; TG68K 29.6 ns, 44 levels, 0.544 ns | density |
Next: gba (85.7 %, 0.063 ns), c128 (86.6 %, 73 block RAM, needs both clock slots).

No worst path ends at a block that would move to the fixed part, except in the 75 MHz domain (`pll_75`: core or arbiter <-> DDR2 controller, slack 0.9 to 2.5 ns of 13.3 ns). There the partition border adds route; a register at the port is the fix if needed.

## Answer to Q4
13 designs lie at or below 80 % and should fit without trouble [E]: host, vc20, c264, cpc, zx, zxnext, nes, gameboy, apple2, atari800, ddt_novic, snes (LUT; its timing is the question), c64scpu. pet, msx, neogeo, amiga (82.6-84.9 %) are likely; c128, gba, amiga1200, msx2 (85.7-89.8 %) are open.
The dense cores lose 3.5 to 4.5 points of density against today, and with it room for later features.
TRX64U was not measured (no report in its releases).
