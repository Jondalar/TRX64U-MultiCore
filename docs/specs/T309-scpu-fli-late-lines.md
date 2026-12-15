# T309 — The FLI picture of Popel Premiere shows no late raster line on the SuperCPU core, or the demo's own code is shown to cause them

**Status:** PROPOSED (2026-12-14, Alex). Design decided (D1-D4); nothing built.
**Repo:** TRX64U-MultiCore — the gateware of `cores/c64scpu/` (the 65816 and its memory path, if S1 and S2 find the cause there), a measuring
tool under `tools/`. Program data of the demo never goes into a repository (as T241 S1).
**Issue:** [#353](https://github.com/Jondalar/TRX64U-MultiCore/issues/353) (Backlog, no release yet)
**Number:** T309 (registry: `TODO.md`).
**Origin:** Alex, 2026-12-14, after the analysis of #347 (translated): "I see timing bugs in the FLI picture", with both SuperCPU cores, "but more
with 0.2.1". Then: "that would be worth an investigation, wouldn't it? So a spec of its own, not Elrondo's."
**Depends on:** T182 (the SuperCPU core), T241 (D6: the two changes of core 0.2.1; the Verilator machine of the core; `tools/emu816`,
`tools/dis65816`).
**Milestone:** M3.

---

## §1 The problem

**Who.** A person who runs SuperCPU demos on the c64scpu core and expects the pictures as on a real SuperCPU.

**What happens today.** Popel Premiere (Cyberpunx, 1999; a SuperCPU demo on a 1581 disk) shows an FLI picture ("Rayden 1998") with a text
scroller below it. The demo hides the FLI bug area, the first 3 character columns, under black. On single raster lines a short light dash
(once a black one) shows at the picture's left edge, one line high and 1 to about 2.5 characters wide, and it flickers.

Measured on Alex's capture of core 0.2.1 (2026-12-13, HDMI 1080p50, one video frame per C64 frame; the FLI picture stands from 2:39 to 2:56),
500 frames from 2:43, the picture's left 300 video pixels, each frame against the median of all frames (the script of S4):

```
frames 500, crop 300x540 at 405,165, thr 60
  video y~188: 7 of 500 frames
  video y~348: 28 of 500 frames
  video y~352: 112 of 500 frames
  video y~400: 9 of 500 frames
  video y~504: 215 of 500 frames
```

The picture's top edge is at video row 171, one C64 line is 3.75 video rows: the rows are the picture's lines 4, 47-48, 61 and 89. The state of
row 504 per frame (A and B = the two dash widths seen there) changes in a period of 10 frames whose ratio moves over the seconds:

```
AAAAAAAAAAAAAAAAAAAAAAAAABBBBBBBBAABBBBBBBBAABBBBBBBBAABBBBBBBBAABBBBBBBBBBBBBBBBBBAAAAAAAABBAAAAAAA
ABBAAAAAAAABBAAAAAAAABBAAAAAAAABBAAAAAAAABBAAAAAAAABBBBBBBBBABBBBBBBBBABBBBBBBBBABBBBBBBBBABBBBBBBBB
```

The row at video y~400 carries a dash in almost every frame.

**Parts.**
- **P1 Late lines.** The dashes look like the FLI bug area reaching into the picture: on those lines the write to `$D011` would land 1 to 3 C64
  cycles late (one character per cycle). Which lines, and by how much, changes from frame to frame. S1 and S2 confirm or refute this reading.
- **P2 Cause unknown.** Whether the core puts the write late, or the demo's code cannot put it in the same cycle on a real SuperCPU either, is not
  known.
- **P3 Worse with 0.2.1.** Between core 0.2.0 (MultiCore 0.3.1) and 0.2.1 (0.3.2) only T241 D6 changed the gateware: in emulation mode IRQ and
  NMI are taken after a held last cycle (`cpu/s816_cpu.vhd`, `cpu65816_c64scpu.v`), and the cache prefetches the next line for sequential data
  reads (`scpu_cache.v`).

## §2 Scenarios

| # | Solves | Scenario | Proof |
|---|---|---|---|
| S1 | P2 | The demo's code at the FLI picture is read: the file on the disk, depacked, listed; how it times each `$D011` and `$D018` write (speed mode, raster sync, interrupts, code and data in which memory); the verdict whether a real SuperCPU puts each write in the same C64 cycle on every line | `tools/emu816` (depack), `tools/dis65816` (listing); the addresses and the timing argument in §5; program data only outside the repository |
| S2 | P1, P3 | Only to confirm what S1 leaves open (T241 D1): the core's machine simulation runs the FLI routine and logs, per line and frame, the C64 cycle of each `$D011` write; it names the part of the core that moves the write | the Verilator machine of T241 D6; the log lines in §5 |
| S3 | P1 | If S1 and S2 find the cause in the core: it is fixed; the script of S4 on Alex's capture of the fixed core gives the late lines per frame, measured against the criterion decided after S1 (D3). If the demo's code is the cause: the core is not changed and §5 says why | S4's report lines on the new capture; board: Alex records the part |
| S4 | P1 | The frame-by-frame measuring script is committed (D2): it reads a capture, compares every frame with the median picture and prints per frame the bands of changed rows, per row how many frames, and the state of a row per frame | `tools/` script; its report lines above |

## §3 Decisions

- **D1 (Alex, 2026-12-14): find and fix in one spec.** Asked whether the spec only analyses or also fixes: "Find + fix".
- **D2 (Alex, 2026-12-14, translated: "It flickers, so in my view it makes sense to analyse it frame by frame"):** the capture is measured frame by
  frame (S4).
- **D3 (Alex, 2026-12-14, translated: "you must look at the demo's code at that place in any case, maybe the demo is simply badly
  programmed"):** S1 comes first. What counts as fixed is decided with Alex after S1.
- **D4 (Alex, 2026-12-14): no new capture of core 0.2.0.** The capture of 0.2.1 of 2026-12-13 is the starting measurement; what part D6 has in
  P3 only S2 can tell.

## §4 Out

- Elrondo's report in #347 (slow and crackling sound in SuperCPU demos): not this spec (Alex: "a spec of its own, not Elrondo's").

## §5 While building

- **2026-12-15, S1: the demo's code read (branch `pkg034-c64scpu`; depacked bytes and listings only in a scratch directory).**
  - The part: `01.smooth` of the D81 (load `$0810`, depacker stub at the load address, depacked in `tools/emu816` to `$0334-$BFFF`, entry `$8000`).
    Identified by the capture (`2026-12-13 20-52-38.mp4`, 2:30-3:00: the picture opens, the scroller below it) and by the code: VIC bank 3 / bank 1
    double buffer (`$8449` toggles `$DD00` bit 1), bitmap copied `$4000` -> `$C000`, colour RAM from `$3C00`. `b0.mumu` has the same FLI kernel
    over a dither bitmap (the "AGA plasma"); `00.phat` and the main file have a different 23-cycle FLI loop.
  - Interrupts: `$FFFE = $8400` at line `$2B`. `$8400` writes `$D07A` (1 MHz), `INC $D012`, vector to `$8425` (PAL; `$8424` NTSC, patched at
    `$82B4`), `CLI`, NOPs. `$8425`: `PLA` x3, 19 NOPs, `LDA $D012 / CMP $D012 / BNE *+2`, `$DD00`, delay `LDY #7`, `LDY #$C8 / LDX #$D8`,
    `JSR $8C1C`, then `STA $D07B` (20 MHz) and the music. The FLI routine runs at 1 MHz, emulation mode, code in SRAM bank 0.
  - The routine `$8C1C-$97DD` (PAL; NTSC `$97FE`): 213 unrolled groups `LDA #s / STA $D018 / LDA #v / STA $D011 / STY|STX $D016 / NOP`,
    18 cycles, no branch, no data read, no raster sync inside; groups 1-20 write `$7x` (ECM+BMM: black), the rest `$3x`. `$D016` alternates
    `$C8` / `$D8` (hires / multicolour per line).
  - The 3-character FLI bug is covered by five Y-expanded black sprites at X `$18` (Y `$32`, `$5C`, `$86`, `$B0`, `$DA`: one sprite per line);
    the bitmap's columns 0-2 are 0.
  - Timing by the 6510's rules (BA stops only read cycles): every line gives the CPU exactly 18 cycles in all five sprite zones (sprite 0: 60-63
    and 1-14; sprite 1: 55-56, 62-63, 1-14; sprite 2: 55-58, 1-14; sprite 3: 55-60, 3-14; sprite 4: 55-62, 5-14), and every stall starts at a
    read, so no write in a BA cycle is needed. The `$D011` write lands in cycle 14 on every line, and the stall that ends at a fixed cycle
    re-synchronises every line: a cycle lost in one line moves only that line's write.
  - Verdict: the demo's code puts every `$D011` write in the same cycle on every line and every frame on a machine with the 6510's cycle timing
    and BA stalls in 1 MHz mode. A late write on single lines, changing from frame to frame, means the core withholds 1 to 3 of the 18 CPU
    cycles of that line (or ends a BA stall late). The criterion for "fixed" is Alex's decision (D3).
- **2026-12-15, S2 (first pass): the machine simulation runs the FLI picture; no late `$D011` write and no withheld CPU cycle in it (branch `pkg034-c64scpu`).**
  - Setup: `tb_c64scpu` (Verilator, SCPU map, `SID_REDIP NO_TURBO NO_REU TRX_SIM_ROMS`), a stub SuperCPU ROM of our own, the depacked part replayed into the SRAM
    (`+PRG_AT`). The init waits 385 frames (about 7.7 s) for the music (`$830A` until `$B212 = $18`), the main loop's plasma starts 384 frames later (`$F8 = $B5`);
    both waits are skipped by running the music in `tools/emu816` first and patching the init (`$8302-$8309` NOP, `$8314` `LDA #$18`). Image A: music state at the
    FLI start (main loop idle); image B: at the plasma start. Program data only in the scratch directory.
  - New probe `+WHOLD` in `cores/c64scpu/sim/tb_c64scpu.v`: every 1 MHz tick `scpu_mem.v` withholds while the last opcode fetch is in `$8C1C-$97DD`, with the term of
    `ok` that holds it and the cache state; every line fill there with its request and fill position in the PHI2 cycle.
  - Image A, `+MS=300 +IOW +WHOLD`: `whold|0 ticks withheld in 8c1c-97dd at 1 MHz, 189 line fills there`; 11 full FLI frames, `$D011` writes per cycle
    `14: 2152`; off cycle 14 only the 20 writes of groups 1-20 in lines 46-53 (before the first badline, the same in every frame). Every write of lines 54-248 in cycle 14.
  - Image B (plasma running, `mir|80858 mirror writes`), same plusargs: `whold|0 ticks withheld ...`, `14: 2153`, the same 20 pre-badline writes, nothing else.
  - The 189 fills are all next-line prefetches (`pf`) in the first FLI frame (cold cache, 28-48 clk2x each, inside the PHI2 cycle); none in the frames after: the
    routine's code stays in the cache. Its lines (index `$0C1-$17D`) are evicted only by reads of `$0C10-$17DF`: the music reads none of them over 2000 calls
    (emu816 scan), the main loop reads `$8500-$8BFF`, its code, the zero page and the stack.
  - So far: the core runs the routine as S1 says, in both phases of the part; the handover's suspect (a code-fetch miss whose fill misses the next PHI2 start) does
    not occur in steady state. The dashes of the capture (rasters about 58, 101-102, 115, 143 if the picture starts at raster 54) are not reproduced; what the
    board does differently is open (S2 continues).
