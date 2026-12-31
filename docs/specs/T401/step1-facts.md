# T401 step 1: can a trampoline load a complete FPGA image from DDR2? (XC7A50T, on paper)

**Short answer.** No, not for an arbitrary image. Once the feeder's own connections are overwritten, at least a dozen frames, a pad frame and about 125 words of CRC, commands and NOPs are still outstanding. No document names a buffer that could hold them. The epic's "full success" (S4 in T401) is excluded on paper. A weaker form, with a rule for every core, is open, and one evening over JTAG can test its base.

I built nothing and changed nothing in the repository. This is no architecture PASS: I wrote the plan below, so another reviewer has to judge it.

**Missing in T401:** it does not cite T359. Alex decided there on 2026-12-24 not to build a trampoline with a fixed part. T359 already holds the numbers for clocks, pins, room and times.

## 1. Evidence

Sources:
- **UG470** v1.17 (2023-12-05), read as PDF.
- **UG909** v2017.4 (2017-12-20), read as PDF. I could not confirm its 7-series lists in the current edition (2024.1); T359 cites v2022.1 for the same rules.
- **UG953** 2026.2, web pages only, through a page reader.
- **DS181**, from a mirror; I did not note its revision.
- **prjxray** database, third party.
- No fitting XAPP was found. The board schematic was not seen.

| # | Claim | Status | Source |
|---|---|---|---|
| 1 | Frames may be written in any order: FAR can be written directly. The CRC must match the new order. | documented; seen (`amiga.cor` 0.3.5 has 1,226 FAR writes) | UG470 p.102; own parse |
| 2 | After the last frame data come CRC, GRESTORE, LFRM, 100 NOP, START, CRC, DESYNC: about 125 words | documented; seen in a stock and an own bitstream | UG470 Table 5-19; own parse |
| 3 | START takes effect only after a good CRC **and** DESYNC | documented | UG470 p.103 |
| 4 | A full image holds 5,420 frames, the device has 5,408, so 12 are pad frames | seen; pad frames as the reason are inferred | own parse; prjxray `part.json` |
| 5 | Buffers named: a frame buffer (one dummy frame) and a packet buffer flushed with 32 words, both described for readback. None is named for writing through ICAPE2. | documented; the silence on writing is no proof | UG470 p.122 |
| 6 | Both ICAPE2 sites get their inputs from one interconnect column (INT_L_X18, rows 24-33), so from the same frames (base 0x00400900) | derived | prjxray `tilegrid`, `tileconn` |
| 7 | Those input switches lie in frames 0-1 (clock) and 16-25 (data, enable): 12 frames for the ICAP pins alone | derived | prjxray `segbits_int_l.db` |
| 8 | Static logic in a rewritten frame "is guaranteed not to glitch", but not block RAM, LUT RAM or SRL | documented | UG909 p.80 |
| 9 | On the 7 series clocks, MMCM/PLL, I/O, transceivers, ICAP and STARTUP cannot be reconfigured in operation | documented | UG909 p.13, p.83 |
| 10 | IPROG and JPROGRAM clear the configuration memory, pulse GSR and put the I/Os in high-Z. A load without them does not. | documented | UG470 p.81, p.137-138; UG909 p.119 |
| 11 | A partial with SHUTDOWN (masked to its region), GRESTORE, START and DESYNC went through our ICAP while the loader ran on | seen: 1,425,560 bytes in 239 ms | `T84-hostapp.md:164`; parse of `vc20.cor` 0.2.1 |
| 12 | Without that masked reset, flip-flops start at random. Block RAM contents do load. | seen | T79.1, PoC 3 and 4 |
| 13 | DDR2 keeps its contents over an IPROG | seen (2 MiB pattern written, 64 KiB + 16 KiB of it compared) | T115 §3.2 |
| 14 | Our DDR2 start-up and calibration write nothing to memory | code | `host/cal_seq.v:47-58`, `host/ddr2_lean.v:151-156` |
| 15 | ICAPE2: 32 bit, 100 MHz at most | documented | DS181 FICAPCK |
| 16 | JTAG takes over the configuration bus whenever it needs to | documented | UG470 p.145 |
| 17 | Today's cores can only write to the ICAP: `RDWRB` is 0, `O` is open | code | `host/top.v:432`, `cores/diag/mono/host/top.v:662` |

## 2. Verdict per variant

| Variant | Verdict | Reason |
|---|---|---|
| (a) Feeder frames last | **Excluded** for an arbitrary image | The first frame that changes an ICAP pin switch cuts the feed. Up to 11 more frames of that column, those of the feeder's logic and row 2 are still missing. Multi-frame write does not help: each frame still needs about 7 words. |
| (b) Two feeders | **Excluded** | The last-feeder problem stays. On this part the two cannot even have separate frames (rows 6, 7). |
| (c) Tiny feeder in block RAM | **Excluded alone**, useful as a part | It removes the need for DDR2 at the end, but its own routing remains. The contents of the block RAM it reads from cannot be loaded either. |
| (d) Target finishes the job itself | **Open** | The feeder stays alive, so every command arrives. For the demands on the target see below. |
| (e) Small area left unused or identical in every core | **Open**, partial success only | Row 8 covers rewriting identical logic. Row 9 is against the rest of the load. |
| (f) JTAG as the master | **Works by documentation** | JTAG does not depend on the fabric. The ESP32 needs new firmware (out of scope), about 3-4 s (estimate in T358 §4). |
| (g) Whole image over a running design | **Open, outside AMD's support** | See below. |

**(d) asks of every core:**
- A finisher (loader, clock, ICAP path) that uses none of the feeder's tiles. It could be hardware or the boot ROM's software.
- All other clocks held until it is done, because any net through those tiles is cut.
- A local reset for flip-flops in those tiles; they get no start value.
- The missing frames kept somewhere. My rough guess is 90-200 frames, 9-20 block RAMs, and T359 found two cores that use all 75. Otherwise they stay in DDR2, and then CPU and DDR2 paths must avoid the tiles too.
- Commodore's firmware and the pinned TRX64 files cannot follow such a rule, so the flash way stays.

**(e) costs:** roughly 100 LUT and 1-2 block RAM per core (estimate), and a new build of all cores when it changes. That is far less than T359's 1,700-2,000 LUT, but it depends on (g).

**(g) in detail:**
- Outputs stay active while their routing changes. T79.1 needed a decoupler to idle the expansion port for exactly this reason.
- `GTS_USR_B` (UG470, CTL0 bit 0) can switch all I/Os off, but the DDR2 pins too, so only after the last DDR2 read.
- MMCM, I/O and transceivers may not restart cleanly.
- Mixed frames can make drivers fight, inside the chip and at the cartridge port or SID sockets. UG470 and UG909 warn of contention. I found no figure for damage. A load takes about 6 ms.
- DDR2 can lose its contents, not be harmed (assumed).

## 3. Smallest experiment

Everything goes over JTAG into SRAM, with no flash write. The three small designs use no board pins except a clock. Cartridge out. The SIDKick stays only if Alex is fine with it.

**J1 answers the central question.** One design: a block RAM feeder on the ICAP. It writes the frames of the ICAP's own column one at a time and writes a number into the AXSS register after each. JTAG then reads AXSS and STAT. The method of `tools/jtag_stat.py` works; it needs an AXSS row and more leading dummy words, because the engine may be stuck inside a frame.
- *Control:* the frames equal what is already there.
- *Test:* the frames are empty.

**J2 answers (g).** Design A runs. JTAG sends complete image B **without** JPROGRAM. B is placed differently and has an MMCM, a block RAM with contents and flip-flops with start values; it reports each over JTAG. Comparison: B with JPROGRAM. 100 repeats, chip temperature read each time.

| Result | Meaning |
|---|---|
| J1 control reaches the last number | An identical feeder survives; (e) keeps its base |
| J1 control stops | (e) with an identical feeder is dead too |
| J1 test stops within the column (expected) | Central question proven: no |
| J1 test reaches the last number | An undocumented buffer exists; reopen (a) |
| J2 starts correctly every time | (d) and (e) are worth a spec |
| J2 fails or varies | Everything except (f) is dead; stop |

**Risk and recovery:** worst case is a hung or warm chip. The flash is untouched, so Alex unplugs the Blaster and switches off and on. After SRAM loads the ESP32 can be confused; the same power cycle cures it.

## 4. Gain

| | 0.4.0 today | T400 | T401, if it worked |
|---|---|---|---|
| Core already in a slot | no bitstream write | no bitstream write, for two cores | no write, but the bitstream is read from SD each time (about 1.4 s, T359) |
| Another core: bitstream into flash | 10-13 s (board, T358 §5) | 10-13 s | 0 |
| Load itself | 0.2-1.1 s from flash | same | 4.5-6 ms (1.79 MB at 100-75 MHz) plus up to 0.2 s for the trampoline |
| Sectors erased per miss | 412-415, once each | same, spread over two slots | 0 |

- T401 gains 10-13 s only on a start of a **third** core. Against a T400 hit it is slower.
- Wear with T400: 10 misses a day, spread over two slots, reach 100,000 erases (rating as given in T400) after about 55 years. Wear is no reason for T401.

## 5. Recommendation

- **No-go** for SPEC 02-04 as written. Full success is excluded, and S4 should say so.
- **Go for J1 and J2** if Alex wants to try it: small, no flash, a clear end. Expect J1 to confirm the no. J2 is the open one.
- T400 stays the practical answer and does not wait.

**Only Alex can decide, one at a time:**
1. Run J1 and J2 although full success is excluded? yes / no
2. Would a partial success, with a rule in every core and stock firmware still through the flash, be worth anything? If no, J2 is not needed.
3. May the SIDKick stay in its socket during J1 and J2? yes / no

**Not checked:** the XC7A100T; the board schematic (a further configuration source is therefore not ruled out); AMD's forum; the prjxray data against a Vivado build; the size of a trampoline image. The LUT, block RAM and frame counts for (d) and (e) are estimates.

The parsers behind the "own parse" rows: `bit.py` (packets of a bitstream), `geo.py`, `geo2.py` (tiles and frames, `PRJXRAY_DB` = a checkout of prjxray-db). The script behind rows 6 and 7 was not kept.
