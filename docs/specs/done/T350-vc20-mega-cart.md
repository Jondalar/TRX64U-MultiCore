# T350 — The VC-20 runs every cartridge image that VICE knows

**Status:** DONE (2026-12-23): VC-20 0.7.0 (Mega-Cart) and 0.8.0 (every other type) are released. Board, 2026-12-22: a 2 MB Mega-Cart runs; 2026-12-23, version 0.8.0: Alex, translated: "VIC-20 is ok" (no notes per cartridge type).
**Repo:** trx64-mc/vc20. Versions of the core (0.7.0, 0.8.0), independent of the MultiCore releases.
**Origin:** Alex, 2026-12-22, with a 2 MB image: "Can our VIC20 do that?", then "Yes, and build it in right away" (translated). Issue #487.
The same day, after a look at what VICE has: "rather build everything in at once" (translated). So all ten cartridge types of VICE, the plain images and the `.crt` container.
**Depends on:** T336 (the core's own repository).
**Milestone:** M3.

## §1 Problem

- **P1** The core knows one kind of cartridge: 8 KB at $A000 in the block RAM, written as a program. A Mega-Cart (2 MB, two halves of 128 banks of 8 KB, 32 KB of RAM, 8 KB of battery memory, three registers in $9C00-$9FFF) cannot run.
- **P2** The menu offers no cartridge slot; a cartridge file (.rom, .bin, .a0) is not shown.

- **P3** VICE (`src/cartridge.h`, `src/vic20/cart/`) knows ten more kinds. None of them runs here:

| `.crt` type | Cartridge | Image | What it needs beside a bank switch |
|---|---|---|---|
| 1 | Mega-Cart | 2 MB | 32 KB RAM, 8 KB battery memory |
| 2 | Behr Bonz | 2 MB and more | 16 KB banks |
| 3 | Vic Flash Plugin | 512 KB flash, 512 KB RAM | flash commands |
| 4 | UltiMem | 8 MB flash, 1 MB RAM (and 512 KB with 512 KB) | flash commands, the register block with lock and LED |
| 5 | Final Expansion 3 | 512 KB flash, 512 KB RAM | flash commands, five modes |
| 6 | Rabbit | 4 KB | I/O-3 place |
| 7 | Super Expander | 4 KB (with 3 KB RAM) | |
| 8 | Mikro Assembler | 8 KB | |
| 9 | Write Now | 8 KB | |
| 10 | Minimon | 2 KB | its button |

## §2 Scenarios

| | Part | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | The registers: high bank at A7, low bank at A8, the battery memory's enable at A7 and A8, the soft reset at A9; the banks after a power-up, a soft reset and the reset keys | simulation against MiSTer's megacart.v and VICE's megacart.c |
| S2 | P1 | Every bank of both halves is read at its place ($2000-$7FFF low, $A000-$BFFF high or low), at the CPU's speed, with the DDR2's worst latency | simulation, an image of our own whose bytes name their address |
| S3 | P1 | The 32 KB of RAM: mapped by the two bank registers, write protected by bit 6 of the high bank | simulation |
| S4 | P1 | The battery memory at $0400-$0FFF and $9800-$9FFF: written, saved on the card, there again after the core was started anew | unit; board |
| S5 | P2 | F1 Home has a slot "Cartridge"; RETURN on a 2 MB file starts it, whatever Memory Expansion says; eject gives the machine back as it was set | unit; board |
| S6 | P2 | Plain files: 4 and 8 KB at $A000, 16 KB at $2000 or $6000 with $A000 by the extension or the load address; a file of another size is refused with a text that says what is wrong | unit |
| S10 | P3 | Each type of the table starts from its raw image and from its `.crt`; the type is taken from the `.crt` header, for a raw image from the size, and where two types share a size the person picks one | unit; simulation of each type's registers against VICE's source |
| S11 | P3 | VICE's own test programs pass in the simulated machine: `testprogs/VIC20/fe3test`, `fe3diag`, `ultimem` (banktest, ramtest) | simulation; board |
| S12 | P3 | A flash cartridge writes to itself (Final Expansion, UltiMem, Vic Flash Plugin): the change is written back into the image file as a disk's is, or kept out of it when the image was inserted read only | unit; board |
| S13 | P3 | A cartridge that is not supported, a broken `.crt`, a wrong size: a text that says what it is and why it does not start | unit |
| S7 | P1 | Without a cartridge nothing changes: programs, disks, all memory expansions | the core's existing tests |
| S8 | P1 | The bitstream meets timing | CI |
| S9 | P1, P2 | Board: the menu of a Mega-Cart, three games from it, the reset back into its menu; a plain cartridge | board (Alex) |

## §3 Decision

- **D1** The image lies in the DDR2 window, the RAM of the cartridge too where the block RAM does not reach. The logic follows megacart.v (Alastair M. Robinson, Alexey Melnikov, GPL v2 or later), kept as a file of its own with its notice.
- **D2** Freeze, reset and "Restart core" treat the cartridge as hardware in the slot: a reset starts it again, an eject is a power cycle of the machine.
- **D3** The battery memory is saved beside the core's other saves, in the core's own `saves` folder, under the name of the image, when it changed and the menu opens, at an eject and before the core is left.
- **D4** Names: "Cartridge" for the slot; the file is what the person picks, no format names in the way.

- **D5** VICE decides how a cartridge behaves; MiSTer's module where it does the same. Each type is a small module behind one common port to the machine and one port to the DDR2, so that only the logic of the types costs area.
- **D6** If the FPGA cannot hold all types with timing met, the build stops and the decision which one leaves is Alex's. No type is dropped silently.

## §4 Out

- Hardware that is no image: SID, IEEE-488, MIDI, serial, network, GeoRAM and clock cartridges, the I/O RAM options.
- Images: none is ever in a repository, a release or a test; tests make their own.

## §5 Built
