# T350 — The VC-20 runs Mega-Cart images and plain cartridge files

**Status:** IN PROGRESS (2026-12-22).
**Repo:** trx64-mc/vc20. A version of the core (0.7.0), independent of the MultiCore releases.
**Origin:** Alex, 2026-12-22, with a 2 MB image: "Can our VIC20 do that?", then "Yes, and build it in right away" (translated). Issue #487.
**Depends on:** T336 (the core's own repository).
**Milestone:** M3.

## §1 Problem

- **P1** The core knows one kind of cartridge: 8 KB at $A000 in the block RAM, written as a program. A Mega-Cart (2 MB, two halves of 128 banks of 8 KB, 32 KB of RAM, 8 KB of battery memory, three registers in $9C00-$9FFF) cannot run.
- **P2** The menu offers no cartridge slot; a cartridge file (.rom, .bin, .a0) is not shown.

## §2 Scenarios

| | Part | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | The registers: high bank at A7, low bank at A8, the battery memory's enable at A7 and A8, the soft reset at A9; the banks after a power-up, a soft reset and the reset keys | simulation against MiSTer's megacart.v and VICE's megacart.c |
| S2 | P1 | Every bank of both halves is read at its place ($2000-$7FFF low, $A000-$BFFF high or low), at the CPU's speed, with the DDR2's worst latency | simulation, an image of our own whose bytes name their address |
| S3 | P1 | The 32 KB of RAM: mapped by the two bank registers, write protected by bit 6 of the high bank | simulation |
| S4 | P1 | The battery memory at $0400-$0FFF and $9800-$9FFF: written, saved on the card, there again after the core was started anew | unit; board |
| S5 | P2 | F1 Home has a slot "Cartridge"; RETURN on a 2 MB file starts it, whatever Memory Expansion says; eject gives the machine back as it was set | unit; board |
| S6 | P2 | Plain files: 4 and 8 KB at $A000, 16 KB at $2000 or $6000 with $A000 by the extension or the load address; a file of another size is refused with a text that says what is wrong | unit |
| S7 | P1 | Without a cartridge nothing changes: programs, disks, all memory expansions | the core's existing tests |
| S8 | P1 | The bitstream meets timing | CI |
| S9 | P1, P2 | Board: the menu of a Mega-Cart, three games from it, the reset back into its menu; a plain cartridge | board (Alex) |

## §3 Decision

- **D1** The image lies in the DDR2 window, the RAM of the cartridge too where the block RAM does not reach. The logic follows megacart.v (Alastair M. Robinson, Alexey Melnikov, GPL v2 or later), kept as a file of its own with its notice.
- **D2** Freeze, reset and "Restart core" treat the cartridge as hardware in the slot: a reset starts it again, an eject is a power cycle of the machine.
- **D3** The battery memory is saved beside the core's other saves, in the core's own `saves` folder, under the name of the image, when it changed and the menu opens, at an eject and before the core is left.
- **D4** Names: "Cartridge" for the slot; the file is what the person picks, no format names in the way.

## §4 Out

- VICE's .crt container, Final Expansion, UltiMem, Behr Bonz and the other flash cartridges.
- Writing to the image itself.
- Images: none is ever in a repository, a release or a test; tests make their own.

## §5 Built
