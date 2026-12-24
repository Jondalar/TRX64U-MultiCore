# T359 Q1: clock generators

Marks: **[M]** measured (file), **[D]** documented (source), **[E]** estimated.
Reports: `rep/<core>/{utilization.rpt,timing.rpt,vivado.log}` = the assets of the newest `bit-<core>-<key>` release of each trx64-mc repository (list: `rep/list.txt`), host = 0.3.7.
Method: `primsig.py` reads every clock and IO primitive with its parameters from the synthesis log; `clk.py`, `ends.py` read the timing reports.

## 1. What every design has (host and all 20 cores, identical parameters) [M: vivado.log of all 21]

| Generator | Input | VCO | Outputs | Switched at run time |
|---|---|---|---|---|
| `mmcm_sys` (MMCME2_ADV) | 50 MHz pin | x56.75 / 3 = 945.8 MHz (fractional) | O0 /30 = 31.528 MHz, O1 /15 = 63.056 MHz (`sid2x`) | yes: `mode_ctl.v` writes 14 DRP registers (PAL, NTSC, PAL-60, NTSC-50), clocks stopped by BUFGCE meanwhile |
| `mmcm_ref` | `sys_free` | x31.25 = 985.2 MHz (fractional) | /26 = 37.894 MHz to the CDCE synthesizer | follows `mmcm_sys` |
| `mmcm_ddr` | 50 MHz pin | x20 = 1000 MHz | /81.375 = 12.289 MHz (audio), /5 = 200 MHz, /10 = 100 MHz (CPU) | no |
| `mmcm_pix` | GTP TXOUTCLK | x14 | /7 = 2 x usrclk (92-149 MHz) | input changes with the video mode (external CDCE), settings do not |
| `pll` in `ddr2_lean` | 200 MHz | x6 = 1200 MHz | /4 = 300 MHz, /16 = 75 MHz | no |
| `pll_usb` | 50 MHz | x24 = 1200 MHz | /50 = 24 MHz | no |

`mode_ctl.v`, `ddr2_lean.v`, `cal_seq.v`, `usb_phy.v`, `hdmi_gtp.v`, `tmds_rep.v` have one and the same md5 in all 18 designs whose host files lie in their repository
[M: src/]; apple2, atari800 and ddt_novic take them from the SDK foundation by a lock and show the same primitives in the log. No phase settings, no BUFR, BUFIO, BUFMR, no PHASER. One BUFH (GTP reference clock, X0Y24).

## 2. One row per design [M: utilization.rpt, vivado.log, timing.rpt]

"Real" extra clocks: sid2x and c64_gclk have only a dummy flop in gameboy, gba, msx, msx2, ddt_novic (`ddt_clk_load`, `msx_clk_load`), so they need none.

| Design | MMCM | PLL | BUFG | Extra beyond section 1 | Real extra clocks into the core |
|---|---|---|---|---|---|
| host | 4 | 2 | 14 | - | 0 |
| vc20, amiga, amiga1200, nes, snes, cpc, zx, zxnext, pet, c264, apple2, atari800 (one row each, all equal) | 4 | 2 | 14 | - | 0 |
| ddt_novic | 4 | 2 | 16 | - | 0 (dummy) |
| c128 | 4 | 2 | 16 | sid2x (BUFGCE), c64_gclk (BUFGCE, machine pause) | 2 |
| c64scpu | 4 | 2 | 16 | sid2x (BUFGCE), c64_gclk (BUFGCE) | 2 |
| neogeo | 5 | 2 | 15 | 100 MHz x48 /5 /20 = 48.000 MHz, VCO 960 | 1 |
| gameboy | 5 | 2 | 17 | 100 MHz x58.5 /7 /99.625 = 8.389 MHz, VCO 835.7, fractional | 1 |
| gba | 5 | 2 | 18 | 100 MHz x31.625 /4 /42.875 = 18.440 MHz, VCO 790.6, fractional; second BUFGCE (`aud_ce`) | 2 |
| msx | 5 | 2 | 18 | 100 MHz x47.25 /5 /44 = 21.477 MHz, VCO 945, fractional; second BUFGCE (`run`) | 2 |
| msx2 | 5 | 2 | 18 | the same as msx | 2 |

The XC7A50T has 5 MMCM and 5 PLL [M: utilization.rpt "Available"]. So the generators suffice: four are common, the fifth is the only one that differs, always one output from the 100 MHz clock.

## 3. The rules

- BUFG, MMCM, PLL cannot be reconfigured on 7 series, they are static. [D: UG909 v2022.1, ch. 1 "Design Considerations" p. 12 and ch. 6 "Design Elements Inside Reconfigurable Modules" p. 139]
- Everything section 2 needs can be changed by DRP: multiply, divide, fractional CLKFBOUT and CLKOUT0, phase, duty, filter, lock. The MMCM is held in reset meanwhile. [D: XAPP888, "Introduction" and "Fractional Group"]
  Proven on the board for a fractional setting by `mode_ctl.v` (119 LUT [M: rep/host/utilization_hier.rpt]). DCLK up to 200 MHz, lock <= 100 us, VCO 600-1200 MHz at -1 [D: DS181 table MMCM]. All VCOs above lie inside.
- **The tight number is not the MMCM but the clock spine.** Vivado routes every global clock that enters the partition into every clock region the partition covers; 12 per clock region in all, static clocks included.
  [D: UG909 v2022.1 ch. 6 "Global Clocking Rules" p. 139; UG472 v1.14 ch. 1 "each clock region can support up to 12"]. The partition covers all six regions here.

  This project ran into it twice: 13 clocks (run 352) and 14 of 12 (run 687, `[Place 30-410]`), both in X1Y0 [M: `old_build.tcl`, notes on trial A2/A3].

## 4. Answer to Q1: one fixed set serves the host and all 20 cores

| Clock into the partition | Source | |
|---|---|---|
| cpu 100, ui 75, mclk 12.3, clk50, ulpi 60 | fixed | 5 |
| sys, pix | `mmcm_sys`, `mmcm_pix` | 2 |
| slot A | BUFGCTRL: `mmcm_sys` O1 (sid2x) or `mmcm_core` O0 | 1 |
| slot B | BUFGCTRL with enable from the core: `mmcm_sys` O0 (c64_gclk) or `mmcm_core` O0 (gated) | 1 |
| **sum** | | **9** |

Static only: sys_free, ref, clk200, clk300, ref24, usrclk, pfb. They load few places. Per region by pin bank [M: package_pins.csv, tilegrid.json of prjxray]: X1Y1 (DDR2 bank 35) clk200 + clk300 = 11 of 12;
X1Y0 (bank 34: C64 synthesizer and ULPI reference outputs) ref + ref24 = 11 of 12; X0Y2 (bank 16) ref + the BUFH of the GTP reference = 11 of 12, 12 if `mmcm_ref` or `mmcm_pix` sits there. **[E, by hand; the CMT places must
be chosen for it; only the DFX DRC proves it.]** One clock is spare, not more. A core that wants a third clock of its own does not fit.

At a switch the fixed part: stops both slots, holds `mmcm_core` in reset, writes its 14 DRP registers from the core file's header, waits for lock (<= 100 us), sets the two muxes, loads, releases. `mmcm_sys` is left to the core's own `mode_ctl` through the
partition, and is put back to PAL by the fixed part at each switch.

Constraints a core is built against: the locked checkpoint of the fixed part; `create_generated_clock` of its own on `mmcm_core/CLKOUT0` (the checkpoint knows only the start value); everything else as today's `pins.xdc`. That Vivado takes the overriding
clock in a locked static is **not verified** here, it is a check of the trial.

No core breaks the set. What each must change: gameboy, gba, msx, msx2 and neogeo give up their own MMCM and BUFG cells (`gb_clk.v`, `gba_clk.v`, `msx_clk.v`, `neo_clk48.v`) and take slots A and B.
TRX64U (own repository, own clocking since 0.4.0) was not compared: its reports are not in its releases.
