# T359 Q3: what the fixed part holds and costs

Sources: `rep/host/utilization_hier.rpt` (host 0.3.7), the 0.3.0 host (`old_top.v`, `old_build.tcl`), UG909 v2022.1, UG470 v1.13.1, DS181.

## 1. Blocks

| Block | LUT | Mark |
|---|---|---|
| DDR2 controller with calibration (`ddr2_ctrl`: `ddr2_lean` 332, `cal_seq` 408; 26 SRL) | 739 | [M] |
| GTP with its reset machines (`hdmi_gtp`, 7 SRL) and 80 word flops in usrclk | 303 | [M] |
| Loader: read a partial from DDR2, header, CRC-32 over it, 128-to-32 bits, byte bit-swap, ICAPE2, then IPROG as the second command list | 300-400 | [E]; the byte-wise CRC32 in the host is 49-54 LUT [M], a 32-bit one is several times that |
| Reprogramming `mmcm_core` (14 registers from the header), reset of `mmcm_sys` to PAL, the two clock slots | 80-120 | [E], `mode_ctl` with its four built-in tables is 119 [M] |
| Hold every output pin at a safe level during a load (about 100 plain outputs, about 34 tristate pins with O and T; DDR2 pins are not among them) | 100-170 | [E] from the OBUF/OBUFT counts [M] |
| Client switch and gate at the DDR2 port (address, enable, read-valid) | 40-60 | [E] |
| Mailbox core <-> fixed part (start, address, length, result, fixed-part ID) | 50-80 | [E] |
| Resets, watchdog, "button held" -> host, ICAP lock | 60-100 | [E] |
| BSCANE2 (raw JTAG signals handed through), STARTUPE2, USR_ACCESSE2, 5 MMCM, 2 PLL, 16 BUFG, IDELAYCTRL, IO cells | 0 | |
| **Sum** | **about 1,700-2,000**, of it 1,042 measured | |

No block RAM, no DSP: two cores use all 75 block RAM tiles, so the fixed part may not take one. T358 §4 said 1,000-1,500; that left out the pin hold, the check and the way back.
MultiCore's arbiter (`mig_arb`, 132 LUT) and `mode_ctl`, `cdce_mode`, USB, SD, flash stay in the partition: they are the same in every design today, but every line that is frozen is a line that forces a new fixed part when it changes.

## 2. Where it lies and what the partition keeps

Geometry from prjxray's tilegrid of the XC7A50T [M: `grid.py`, `edges.py`, `doc/xray/tilegrid.json`]: 8,150 slices, 75 block RAM, six clock regions; ICAP, BSCAN, STARTUP in X0Y0; GTP in X1Y2; DDR2 bank in X1Y1.

- The partition must use RESET_AFTER_RECONFIG: the designs rely on start values of flip-flops, and without it registers come up at random (`old_build.tcl`, PoC 4: the DMA window's toggle pair). It then has to cover whole clock-region heights, and no static logic may lie in its frames [D: UG909 ch. 3 "Apply Reset After Reconfiguration" p. 43].
- A partition edge must not split a pair of interconnect columns [D: UG909 ch. 6 "Creating Pblocks for 7 Series Devices" p. 140-145]. Three slice column pairs share theirs with a tile that is static anyway: X28-29 (configuration column), X34-35 (clock column), X56-57 of the top row (GTP).
  0.3.x saw the first two trimmed by Vivado (`old_build.tcl:219-223`). They are lost for the partition, but free for the fixed part: 700 slices = 2,800 LUT, with enough SLICEM for its shift registers.
- So the fixed part can live in what the partition loses anyway. **Largest legal partition: 7,450 slices, 29,800 LUT, 59,600 FF, 75 block RAM, 120 DSP** [E, derived from the tile grid; Vivado's DRC decides]. The fixed part fills 60-71 % of its 700 slices, three thin strips; if that does not route, one more column pair in X0Y2 (100 slices) goes to it.
- UG909 warns that a partition across the clock or configuration column can be "very difficult or impossible" to route (ch. 6, checklist, p. 151). Measured against that: `pb_l2` of 0.3.x crossed both and routed.

## 3. Quiet during a load
Partition outputs are undefined while it loads [D: UG909 p. 13, p. 150]. The controller, its refresh and calibration are in the fixed part, so the DDR2 keeps its content. The request lines of the partition are gated; FLASH_CSn, SD_SSn, the transceiver enables of the expansion port, IEC and I2C are held at their idle level.
DONE goes low and STARTUPE2 is blocked during the load [D: UG909 p. 44]; 0.3.x shipped with exactly that. HDMI: the GTPs run on, but there is no picture for the load and the start of the new video timing.

## 4. Check before the load
Necessary, not a luxury: the CRC inside a partial is evaluated only after the frames are written; a bad one can become active and hurt the static part too [D: UG909 ch. 9 "Partial BIT File Integrity" p. 242]. Per-frame CRC excludes compression [D: UG909 v2022.1 p. 258 "cannot be enabled at the same time"].
So: magic, fixed-part ID, length, CRC-32 over the whole partial in DDR2 (about 6 ms), then the load. A digest over the DDR2 content catches a bad copy or DDR2 error, not a file built wrong.

## 5. Way back to the host
The flash then holds the host for good, no core is written there. IPROG through the ICAP (WBSTAR 0) [D: UG470 v1.13.1 ch. 7 "IPROG Reconfiguration" p. 145] brings the host back without reading a file: 0.2 s for the host's configuration [M: T290 5.11, SPIx2 at 33 MHz].
No flash reader in the fixed part is needed, and it also repairs a broken partial. Triggers: request from the core, watchdog without a kick, a board button held. A power cycle does the same. Keeping a host partial in DDR2 is possible but saves only about 0.2 s, and cores use the upper DDR2.

## 6. JTAG
One BSCANE2 in the fixed part, its raw signals go to the core's `jtag_dbg` (570 LUT in the host [M], absent in four cores). Loading a full bitstream by cable always works, it does not need the logic.
