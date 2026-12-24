# T359 Q6 and Q7

## Q6: what a switch takes

Inputs:
| Value | Number | Mark |
|---|---|---|
| bitstream of a core | 1.64 MB (neogeo) to 1.86 MB (snes), amiga1200 1.735 MB | [M] rep/<core>/<core>.bit |
| full configuration of the XC7A50T, upper limit of a partial | 17,536,096 bit = 2.19 MB | [D] UG470 v1.13.1 table 1-1 |
| core application | 1.5 MB (`coreapp.bin`, 0.3.7) | [M] |
| SD read, new block, 25 MHz | 1.28 MB/s | given with the task (over FTP), not checked here |
| SD read before | about 0.24-0.28 MB/s | [M] T297, T322 |
| core copied into the flash, A1200, 0.3.2 | 16.3 s (about 106 KB/s if the file had today's size) | [M] T297 start #624 |
| Commodore 1.2.1 copied into the flash | 20.9 s | [M] T297 start #616 |
| the same core again, bitstream in the flash | 0.09 s | [M] T297 start #625 |
| configuration from flash | host 0.20 s (SPIx2, 33 MHz); stock 0.26 s after IPROG; 0.8-1.1 s at SPIx1, 16 MHz | [M] T290 |
| ICAP | 32 bit, 100 MHz max = 400 MB/s | [D] UG909 ch. 9 table p. 244; DS181 F_ICAPCK 100 MHz at -1 |
| ICAP loaded by the RISC-V in 0.3.x | 1.43 MB in 0.239 s | [M] T84 |

A1200 as example (1.735 MB, partial assumed as large as today's file [E]):

| Step | Today, another core | Today, same core again | Fixed part, any core |
|---|---|---|---|
| read bitstream from SD | 1.36 s | - | 1.36 s |
| write it into the flash | 16.3 s | 0.09 s (check) | - |
| CRC in DDR2 + load at 75 MHz x 32 bit | - | - | 2 x 5.8 ms (upper limit 2 x 7.3 ms) |
| reprogram the MMCM | - | - | <= 0.1 ms |
| configuration from flash | 0.2-1.1 s | 0.2-1.1 s | - |
| read application from SD | 1.2 s | 1.2 s | 1.2 s |
| **sum, without the start of the application** | **19.1-20.0 s** | **1.5-2.4 s** | **2.6 s** |

So: a switch to another core becomes about 17 s shorter and writes nothing to the flash. A second start of the same core is no faster, 0.2-1.1 s slower, because the bitstream is read from the card each time.
The load itself is not the cost: reading the card is. The whole gain is "no flash write". The way back to the host is the same as today (IPROG).
Other ways to part of that gain, for comparison only: a second bitstream slot in the flash (T297 Q1, "more flash places") makes alternating between two cores as fast as "same core again".

## Q7: licences, others, versions

- **Tool:** no licence for DFX in any edition since 2019.1 [D: UG909 v2024.1, "Dynamic Function eXchange Licensing"; same text in v2022.1 p. 15].
- **What is handed out:** the locked, routed checkpoint of the fixed part. Abstract Shell, the small hand-out form, does not exist for 7 series [D: UG909 v2022.1, ch. 3 "Unsupported Features" p. 75], so authors get the whole one. It holds our own DDR2 controller and loader and the GTP wizard's netlist; nothing of Gideon's,
  if the blocks stay as listed. GPL sources are ours to ship beside it. Whether AMD's licence allows passing on the wizard's netlist in a checkpoint was not checked.
- **Tool version:** authors must open that checkpoint; an older Vivado cannot, a newer one is expected to [E]. In practice it binds everybody to 2024.1 or later. Today they build a whole flat bitstream with their own copy of the host files.
- **Core author's work:** same sources, other top: partition module instead of `top.v`, two clock slots instead of an own MMCM, the partition's area instead of the chip. `pr_verify` proves that core and fixed part match [D: UG909, "Verifying Configurations"].
- **What would force a new fixed part (= build every core again, a new host in the flash):** a bug in DDR2 controller or calibration; another pin, pull-up, direction or IO flop; a third core clock; GTP rate or lanes; a different partition area; a loader bug. New pins came three times in the
  last ten weeks: tape and paddle pins (T103, decided 2026-10-16), the three buttons (T195 D1, 2026-11-09), the A/V port with IOB flops and a clock output (commit 46a8b530b, 2026-11-26); c128 alone has `IEC_SRQ_I`. Each would have needed a new fixed part.
- **How a core says which one it needs:** a 32-bit ID (hash of the locked checkpoint) in the `.cor` description, in the header the loader reads, and as a constant in the fixed part. Loader and host refuse another ID.
- **Mixed times:** the run that makes the partial also makes a full bitstream (fixed part + core). A `.cor` with both (about 1.7 MB more, 3.2 -> 4.9 MB) runs on any host by the flash way. Without it an old core stops at the first new fixed part, which was the pain of 0.3.x.
- **What stays on the flash way:** the Commodore core and every vendor bitstream (they are whole devices of their own), TRX64U unless it is ported, old `.cor` files. So the flash slot, its record (T358 part A), IPROG from it and the recovery program stay; the new way comes in addition.
- **XC7A100T:** a fixed part and a second partial per core of its own; today's `.cor` files hold one bitstream [M: size].
