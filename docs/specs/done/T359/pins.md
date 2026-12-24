# T359 Q2: pins, IO logic, transceiver

Method: `pins.py` reads the XDC files each build really parsed (from its vivado.log) and compares every property of every port with vc20's; `iob.py` compares the port lists of `top.v` and the IO cells of utilization.rpt; `primsig.py` the parameters.

## 1. Result

| What | Same in all? | Difference [M] |
|---|---|---|
| Ports (133 lines of `top.v`), direction | yes, 20 of 21 compared | c128 has one more input: `IEC_SRQ_I`, ball K14, LVCMOS33, pull-down |
| Ball, IOSTANDARD, DRIVE, SLEW, PULLTYPE (249 port properties) | yes: 0 differences in 18 designs | only `IEC_SRQ_I`. apple2, atari800, ddt_novic: XDC comes from the SDK foundation, IO cell counts equal, files not compared line by line |
| Banks | 14, 15: LVCMOS33; 16, 34: LVCMOS18; 35: HSTL_I/II_18, DIFF_HSTL_II_18, 3 x LVCMOS18, internal Vref 0.9 | none |
| IDELAYE2 18 (VAR_LOAD, 200 MHz), ISERDESE2 18, OSERDESE2 44, ODDR 6, IDELAYCTRL 1 | yes, same parameters | none |
| IOB flip-flops | 35 (26 A/V DAC in sys_clk, 9 ULPI) | amiga1200 and zxnext have 39: their SD block (T149, 25 MHz) keeps 4 more in cpu_clk (`sd_timing.xdc`) |
| GTP | one IP configuration, cache key `5929f78ef718de5e` in all 21 logs; no DRP access; line rate changes only through the external CDCE | none |
| BSCANE2 | 1 | none in c128, c64scpu, gba, msx2 (built without JTAG debug to save area) |
| ICAPE2, STARTUPE2, USR_ACCESSE2 | 1 each | none |
| Bonded IOB used | 195 (msx2) to 222 (c64scpu) | unused pins trimmed; expansion port and tape inputs that a core does not read |

## 2. Pins some drive and others read
`SLOT_ADDR`, `SLOT_DATA`, `SLOT_RWn`, `C2N_*`, `PADDLE_*`, `WIFI_BOOT/DIS`, the I2C lines, `MDIO_DATA`, `ULPI_DATA`: tristate in every top. OBUFT count 39 (most cores) or 52 (host, c128, c64scpu) [M]; why 13 differ was not traced, unused tristates are a likely cause [E].
The fixed part must carry the superset: O, T and I of each bidirectional pin through the partition.

## 3. Answer to Q2: yes
One fixed set of pins, standards, IO cells and GTP settings serves the host and all 20 cores; the superset is the common port list plus `IEC_SRQ_I`. Conditions:
1. The IOB flip-flops lie in the fixed part (IO logic is static [D: UG909 v2022.1 p. 12, p. 139]). For A/V and ULPI that is the same flop in another place, no extra clock. For the SD card, all designs must take the block with IOB flops, as T322 plans anyway;
   cores without it today would else see one more clock.
2. Pins without an IOB flop (RMII, flash, IEC, expansion port, audio) run from a flop in the core through the partition to the pad. RMII is the only one with a timing constraint; its worst slack in the flat builds is 0.196 ns (atari800) to 7.1 ns (c128) [M: ends.py, `rmii_clock`], which is
   the whole 50 MHz domain, not only the pads. If it gets tight, 3 output flops go into the fixed part too.
3. Pull-ups, drive strength and standards are frozen with it. Every pin the board has and may one day need must be in the first version, bidirectional where the board allows it (SD_MOSI/SD_SSn for a native SD mode, for example: T322 option 8).
