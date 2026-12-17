# T309 — The FLI picture of Popel Premiere shows no late raster line on the SuperCPU core, or the demo's own code is shown to cause them

**Status:** DONE (2026-12-17): merged into integration with the 0.3.4 bundle (#389); S3 by the reporter and the board, Alex accepted S4 and D3 as answered (12-17). Before: BUILDING (0.3.4 bundle n034-bundle, 2026-12-16): fixed, confirmed by the reporter and on the board 2026-12-15; it moves to DONE after the merge into integration. Before: IN PROGRESS (2026-12-15). The core fix is built on branch `pkg034-c64scpu` (§5, S3's core part); open: the board capture of S3, D3.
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
- **D5 (Alex, 2026-12-15, translated: "I marked it in the screenshots. It is guaranteed a timing problem, either in VIC+CPU+RAM or in our DDR2
  path"):** the cause is searched in the core's timing paths (VIC, CPU, RAM, the DDR2 path); the machine sim is brought to the board's worst case
  until it shows the late write.
- **D6 (coordinator, 2026-12-15; Alex may overturn):** the BA hold goes by the cycle the write lands in: the 6510 may write in the three cycles after BA falls and stops at the fourth (AEC), as the machine sim's probe shows on sprite DMA and badlines; this replaces T208's hold of the third cycle. T208's benches (run_mirror, the nine Metal Dust runs) pass with it.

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
- **2026-12-15, S2 (second pass): the dash rows mapped; the capture's picture is not the part S1 and the first S2 pass ran (branch `pkg034-c64scpu`).**
  - Geometry of the capture (`2026-12-13 20-52-38.mp4`, median of 2:43-2:45): the row-to-row differences repeat with a period of exactly 4 video rows from row 170 to 694
    (no 3.75 drift over 131 lines), so one C64 line = 4 video rows, one C64 pixel = 4 video columns. The picture is rows 170-696 (132 C64 lines) and columns 414-1592
    (295 pixels = 37 characters: X 48-343, the 3 bug characters under the sprites); the scroller is rows 744-840 (24 lines).
  - S4 on 500 frames from 2:43 (`tools/video_linediff.py ... 163 10 405 165 300 540 --rows 188,348,352,400,504`), bands by picture line j = (row - 170) / 4:
    `y188-192 x415-446` (j 4-5, 7 frames), `y343-352` (j 43-45, about 30 frames), `y352-352` (112 frames), `y399-402` (j 57-58), `y498-506` / `y502-506 x447-478`
    (j 82-84, 215 frames). Every dash starts at the picture's left edge (column 409-415, X 48) and is 1 character (`x415-446`) or 2 characters (`x447-478` = the second
    one alone) wide: the FLI bug area reaching 1 or 2 cycles further, as P1 reads it.
  - The median picture itself carries the dashes at j 44-45, 58 and 83 (char 3 of row 502-505 is (216,218,216) against (111,82,53) one line above): those lines are late
    in most frames, not in a few. Row 504 per frame: state A = 1 character, B = 2 characters (frame 0: blocks 409-440 light, frame 30 and 60: 409-472); never 0.
  - The picture is the bitmap at `$6000` of `a0.operating` ("RAYDEN 1998" in the upper 17 character rows); the scroller's text is in the same file (screen codes of
    "FORMAT" at `$A903`, "INVENTED" `$A91D`, "VIDEO" `$A98A`, "MODIFY" `$AA94`) and in no other part. `01.smooth`, which S1 read and the first S2 pass ran, has a black
    bitmap at `$4000` in its depacked image; its FLI covers lines 54-247 (194 lines), and the machine run shows another picture (a face, `+PIXDUMP=9` of image B).
    S1's verdict and S2's first pass therefore say nothing about the dashes yet.
  - `a0.operating` (entry `$2000`): IRQ vector `$FFFE = $0000` (it writes `$EE $15 $00 $4C $00 $22` to `$00-$05`: the CPU port answers the opcode fetch, `INC $0015`,
    then `JMP $2200`), NMI `$21F8`, raster `$31`. Its FLI routine is not in the file as code at its run address: `$2127-$2136` patch 137 `$D011` values (tables of operand
    addresses at `$0820,X` / `$08C0,X`: `$26F2`, `$2716`, ... `$3B25`, 129 of 136 steps 36 bytes, the others 33, 77, 81, 85), first to `$7x` (black) and then the
    template to `$30` (the picture opens line by line). A group of 36 bytes is twice the size of `01.smooth`'s 14-byte group: the cycle budget per line has to be read
    again (S1) before a raster line or a sim cycle can be named for j 4-5, 44-45, 57-58 and 83.
  - Not done in this pass: the DDR2 worst case (the bench's model, `cores/nes/sim/ddr2c_model.v`: read latency 22-52 ui clocks = 293-693 ns, `c_rdy` low in a quarter of
    the clocks, a write taken at once; `tb_c64scpu.v:73`), and the RDY paths (`c64_top_c64scpu.v:670` `rom_hold = rom_miss || rom_wait_q || ram_hold`, `:691` `cpu_rdy`;
    `ram_hold` = the RAM write FIFO at 5 of 8 entries, `c64scpu_ramd.v:188`; at 1 MHz `rdy_in = rdy_latched | wr_cyc`, `cpu65816_c64scpu.v:165`, so a held RDY also
    stops internal cycles and SRAM reads). Both are to be run on `a0.operating`, not `01.smooth`.
- **2026-12-15, S1 and S2 on `a0.operating`: the machine simulation shows the capture's three median dashes; the cause is the core's mirror write buffer (branch `pkg034-c64scpu`).**
  - S1, the routine: the init (`$2000`) depacks the FLI code with `$0A1D` into `$2600-$3FF9` (emu816 run to `$213A`, 92,135 steps). IRQ at raster `$31` (`$0000` -> `$2200`), a
    second at `$32` (`$2228`), `LDA $D012 / CMP $D012` at 1 MHz, then `STA $D07B`: the whole FLI runs at **20 MHz** from `$2600`, 177 `$D011` writes (index 0 at `$261E` ..
    176 at `$3FF1`; the 137 picture lines are index 6-142, `$0820/$08C0` operand tables). One line = `STA $D018 / STX $D016 / STX $D02F`, `LDX #$48` delay (DEX/BNE),
    `LDA # / STA $D02F / STA $D011 / STY $D016`, delay: the timing is the 20 MHz delay loops between I/O writes, every I/O write waits for its PHI2 cycle. Seven groups
    multiplex sprites 2-7: index 48->49, 62->63, 87->88 write 13 sprite pointers (8 screens, mirrored RAM stores) then delay `$1D00,X` / `$1D80,X` / `$1E80,X` (X = frame
    counter `$0F`, period 10); index 49->50, 63->64, 88->89 write 3 pointers, 5 I/O writes (`$D004-$D007/$D010`, `$D008-$D00B/$D010`, `$D00C-$D00F/$D010`) and delay
    `#$28` / `$1E00,X` / `$1F00,X`. Picture line j = index - 6.
  - S2, run: start image = the depacked part replayed into SRAM and C64 RAM (`+PRG_AT=0`, before the VIC slots are swept), init patched `$2128 = $30` (picture open at once),
    `+MS=400 +IOW`: 18 FLI frames, `$D011` cycles `14: 3223`; off cycle 14 every frame: **y103 +1, y117 +1, y142 +2** (+1 in frames 1 and 11: the 10-frame period), plus
    the first two writes (y53/y54, before the picture). y103/117/142 = index 50/64/89 = **j 44, 58, 83**: the median dashes of the capture, j 83 the one that changes width.
  - Mechanism (y102-103, frame 5): `$D018@55 $D016@56 $D02F@57`, 3 mirrored pointer stores, then `$D004@62 $D005@63 $D006@1 $D007@2 $D010@3`, delay 40, `$D02F@14
    $D011@15`. By the code (`scpu_mem.v:300-307` `wb_st`, `:337-356` queue, `:375` `arm_go`): the first store is enabled at ph 5 of cycle 58 and goes onto the bus in 58
    (`go_win`, ph <= 7), but the write buffer is free only at ph 30 of cycle 59 (next `l_ev` + 30); the second store lands in 60 (bus cycle 59 idle), the third in 61, `$D004` in 62.
    VICE (`scpu64cpu.c:138-149` `wait_buffer`, `:244-254`), anchored to the I/O rule both share (lands in cycle c if issued before the PHI2 rise, ph 12; resume after the
    fall, ph 47 here, `0.475` of the next cycle there): a mirrored store issued before the rise of cycle c is on the bus in c and the buffer is free after its fall (ph ~49 of c),
    so the stores land in 58, 59, 60, `$D004` in 61, `$D02F@13 $D011@14`. The core's buffer counts from the next `l_ev` even when the store already went out in this cycle
    (also for ph >= 57): one bus cycle lost, the `$D011` one cycle late. T208 recorded this "1-2 cycle difference at most" as not measured; this is the measurement.
  - Fix (not built yet): the buffer is the queue: a mirrored store and an I/O cycle wait until the previous mirrored store is done on the bus (`mir_busy`), the `l_ev`+30
    timer goes (kept only under `SCPU_MUT_WBALL`). Expected: stores in 58/59/60, `$D004@61`, `$D011@14`.
- **2026-12-15, S3 (core part): the fix is built; in the machine simulation of `a0.operating` no `$D011` write of the picture is late (branch `pkg034-c64scpu`).**
  - Change 1, as planned: the write buffer is the mirror queue (`scpu_mem.v`, `wb_busy = mir_busy`, one store deep). A mirrored 20 MHz store and an I/O class cycle wait while the last
    mirrored store waits or is on the bus; the buffer is free from the clock after `n_d[1]` of its bus cycle (VICE `scpu64_clock_write_stretch`: `buffer_finish = clk + 1`, free at 0.475 of
    the next = ph ~49 here). The `l_ev + 30` timer is kept only under `SCPU_MUT_WBALL` (S5's control of T182).
  - Built alone it made the run worse: `14: 3185`; late y102 +1/+5, y103 +1, y116 +1/+3/+5, y117 +1, y141 +1, y142 +1/+2. New probe `+MIRDBG +MDLO=<y> +MDHI=<y>` in `tb_c64scpu.v`
    (per clk2x with ph: mirrored store enable `mst`, bus drive `mdr`/`mrt`, buffer free `mfr`, I/O arming `arm`, `ba_q`/`aec_q` edges `mba`, every CPU enable `mce`). y101 and y102, frame 5:
    the first store after `STX $D02F` is enabled at ph 8 and drives from ph 0 of the next cycle: `go_win` took only stores enabled at ph <= 6, while VICE puts a store issued before 0.9 of
    its cycle (ph ~12 here, the anchor of the entry above) in that cycle; with the buffer now free at ph 48 (the timer freed at ph 31) the 13-store groups then ended a cycle later.
    Change 2: `go_win = l_ev || ph <= 11` (a store enabled at ph <= 10 drives from ph <= 12, as an I/O address armed at ph <= 12).
  - Then `14: 3273`, late only y142 +1 (frames 2-10, 12-18; 0 in 1 and 11). y141-142 with the probe: `$D00C@61 $D00D@62`, the sprite DMA's BA drops (`ba_q` at ph 53 of cycle 60),
    `$D00E` is held to cycle 5 (`$D00F@6 $D010@7`, `$D02F` armed at ph 22 of 12, so `@14`, `$D011@15`). The probe shows `aec_q` high (ph 15-47) in the PHI2 half of the 3 cycles after
    the BA drop and low from the 4th, on the sprite DMA and on the badline alike (y141: BA drop at ph 53 of 14). The BA hold of T208 (`ba_n`) held the 3rd already (`ba_n == 2'd3` in it,
    `l_ev ? ba_n[1]`), although its own comment says it holds exactly the cycles with AEC low. A test build holding from the 4th: 0 late. Change 3: `ba_n` counts to 4 and `ba_hold`
    goes by the cycle the write lands in (armed at ph <= 12: this cycle, held at 4; armed later or at `l_ev`: the next, held at >= 3).
  - Result, `+MS=400 +PRG_AT=0 +IOW`, 18 FLI frames: `14: 3289`; off cycle 14 in frames 1-18 only y53 +34 and y54 +13 (before the picture, the same as before the fix). **y103, y117,
    y142: 0 late writes in all 18 frames** (before the fix: late in 18, 18 and 18 frames).
  - `01.smooth` image B (`+MS=300 +PRG_AT=20000 +IOW`): `14: 2152`; frames 1-11: the 20 writes before line 54 off cycle 14 as before, 0 at y >= 54;
    `mir|80591 mirror writes driven on the C64 bus, 1236 of them held off by the VIC (repeated)` (before: 80858, 1024).
  - T208's and T182's benches on the fixed machine (once, happy path; `run_mirror.sh` with only the `SCPU_MUT_WBALL` control, `run_mdust.sh` per run with `MDUST_ONLY`, so
    without its controls): `PASS run_mirror`; `cyc| ok S5 mirrored: 1,024 mirrored stores: 1025 PHI2 cycles, VICE model 1025`, `S5 unmirrored: 316 PHI2 cycles, VICE model 315`,
    RAM 333 of 333, picture 1000 of 1000; `ctl| control ctl_wball: fails as it must (RAM PASS, picture PASS, cycles FAIL)` (unmirrored 1025 vs 315). `PASS mdust` for menu20, menu1,
    scroll (`VIC copy: 0 wrong`, `n_wlost 0`), hud and hudx (`23 writes in 23 PHI2 cycles`, 0 of 9 chains slower), stz (gaps all 1, 23 cycles, as VICE), smc, stars (`0 I/O accesses of 27
    handlers complete in the VIC's window`, chain 35 per frame), stars60 (35 per frame). No expectation of a bench changed. No unit of c64scpu touched (`scpu_cache.v` unchanged).
  - Left for S3: the board. The `.cor` of this branch after the pipeline build; Alex plays Popel Premiere, records 2:39-2:56; S4's script on the capture; the criterion is D3 (open).
  - All c64scpu benches that build `scpu_mem.v` on the fixed machine (2026-12-15, each once, the repository's scripts unmodified, with their own controls, machine rebuilt from the committed `scpu_mem.v`): `PASS run_speed` (`PASS speed`, `PASS regs (S11)`; controls nofast, nosync, bastall, lateaddr, nohwgate fail as they must), `PASS run_irq` (controls noreroute, emuonly fail as they must), `PASS run_map` (`PASS s1`, `s1_held`, `s6`; controls nobootmap, novalid, noalias, addr23 fail as they must), `PASS run_mirror` (`PASS+PASS+PASS mirror (RAM PASS, picture PASS, cycles PASS)`; controls nomirror, mirrwin, wball, noretry fail as they must), `PASS run_mdust` (all nine runs `PASS mdust`; control smc_nokill and the cache unit bench `tb_scpu_cache` main PASS, nopgowr and noinvdefer fail as they must). No expectation of any bench changed. Not run: `run_base.sh`, `run_emu.sh` (6502/65816 boot and instruction benches, no store to I/O or BA path of the fix), `run_irqmir.sh` (diagnosis), `run_prgrun.sh`, `run_real.sh`, `run_realscpu.sh` (real ROMs, local only).

### BA guard in the machine bench (2026-12-15, `pkg034-c64scpu`)

`tb_c64scpu.v` (builds without `SCPU_FLATMAP`, no plusarg) counts a failure whenever the registered BA (`smem.ba_q`) falls while `!smem.past_n`, i.e. before the PHI2 fall of its cycle plus 2 clocks (`past_n` rises at `n_d[1]`, `scpu_mem.v:342-343, 368`); shown clean by the runs below, not true by construction: the BA hold at `ba_n == 4` (`scpu_mem.v:379`) is right only if BA never falls earlier. Run on freshly built machines: `PASS run_mirror` (`PASS mirror cycles`), `PASS run_mdust` (scroll, hud, hudx, stz, smc, stars, stars60 all PASS), also `PASS run_map`, `PASS run_speed`, `PASS run_irq`, `PASS run_crt`; no `FAIL ba guard` line in any log.

### Regression found by run_irqmir (2026-12-15, `pkg034-c64scpu`)

`run_irqmir.sh` (T241 S2, a diagnosis) on this branch gave `FAIL irqmir (cycles A0, cycles B0, irq A1, rule 1)`. The line was `FAIL irq A1: vector pulls 130 against 47 underflows (+-1), handler entries 47, handler done 47, jiffy byte 47` (kernal: 244 against 74). On `integration` 9d5f634e0: `ok irq A1: vector pulls 47 against 47 underflows`, `FAIL irqmir (cycles A0, cycles B0, rule 1)`.

- **Cause: the probe, not the RTL.** `tb_irqmir.vh:89` counted every CPU step that reads $FFFE with VPB low as a vector pull, also a step that RDY holds. The 130 pulls are 47 IRQs; two of them (edges at lev 778367 and 975431) give 43 and 42 `irq|` lines, from `irq|2|778367|778378|11` to `irq|2|778367|778420|53`. The step trace of the first one: the third push goes out with BA low (`tr|2|778377|0001fd|W|...|rdyin1|ba_f0 aec_f1`), the $FFFE read is held for the BA-low run (`tr|2|778378|00fffe|R|vda1 vpa0 vpb0|...|rdyin0|ba_f0`, every cycle to 778419), and the CPU takes it at 778420. This is the C64's RDY rule. The phase's counters agree: `read steps kept with BA low 0, stalls with BA high 0, writes on the C64 bus with AEC low 0`, `ok rule 2`; the handler ran 47 times, `lost edges 0`. On `integration` no IRQ entry met a fall of BA, so its count was right by chance. The probe, `check_irqmir.py` and the generator are the same files on both (`cmp`).
- **Why the branch meets it.** Phase 1 starts at lev 1456 on the branch and at 1478 on `integration` (`phs|1|...`, both programs), so every phase sits 22 PHI2 cycles earlier against the badlines. A/B: the branch's machine built with `integration`'s `scpu_mem.v` (no other file changed) gives `integration`'s numbers exactly: `phs|1|1478`, `FAIL cycles A0: ... measured 236390, model 236424 (difference -34)`, `FAIL cycles B0: ... (difference -29)`, `cycles without a step 4`. The shift comes from this spec's `scpu_mem.v` change, before phase 1 (the boot). Which of its three parts (mirror queue, `go_win`, BA hold) moves it was not traced.
- **Fix:** `tb_irqmir.vh:89` counts a pull only at the step the CPU takes (`rdy_in`). The edge-to-pull latency now includes the RDY hold (53 for the two IRQs above). No RTL change.
- **Result** (machine rebuilt, both programs, once): simple `ok irq A1: vector pulls 47 against 47 underflows (+-1), handler entries 47, handler done 47, jiffy byte 47`, `ok irq B1: vector pulls 47 against 47 ...`; kernal `ok irq A1: vector pulls 74 against 74 ...`, `ok irq B1: vector pulls 74 against 74 ...`. Both: `PASS tb_c64scpu`, `FAIL irqmir (cycles A0, cycles B0, rule 1)`, the FAILs of `integration`.
- **The cycle FAILs.** Their numbers move with the 22-cycle shift: simple A0 difference -28 (`integration` -34), B0 -36 (-29); kernal A0 +20 (0), B0 +4 (-3). The model starts at each phase's `phs` lev; after its first deviating pass it computes the badline stalls at another alignment, so the phase-end difference follows the start. The machine's own counts barely change (kernal phase 1: measured 361968, `integration` 361966; stalled 19872 against 19868), and the per-cycle rule holds in all phases (`read steps kept with BA low 0, stalls with BA high 0`). Rule 1 (`cycles without a step` at the start of phase 1): 3 (simple) and 2 (kernal), on `integration` 4 and 4.
- Not re-run: `run_mirror`, `run_mdust`, `run_map`, `run_speed`, `run_irq`, `run_base`, `run_emu`, `run_crt`. The change is inside the probe's `im_on` block (+IRQMIR), which only `run_irqmir.sh` switches on. The RTL is the one those benches passed on (T310 §5, part 4, and the BA guard above).
- Coordinator, 2026-12-15: the moved cycle numbers are accepted as alignment (T309 makes the boot 22 PHI2 cycles faster; the diagnosis bench has no criterion for them); not traced further.

### Board (S3), 2026-12-15

- Board, 2026-12-15 (Alex, `c64scpu.cor` of run 49596433142, branch `pkg034-c64scpu` at ec40c30ef): Popel Premiere (`Popel_Premiere_1999_Cyberpunx.d81`, ROM 1.40 as `scpu64.rom`): translated, "runs well, much better. No sound stutter ... no flickers"; Space Harrier SCPU (`Space_Harrier_scpu.crt`, Magic Desk, 1 MB) from the Library: "it runs and nothing lags"; overall: "So SCPU is green and super for everything".
  S3: the FLI picture shows no flicker on the board. No capture was measured with the S4 script; D3 (the criterion) stays as decided earlier.

### Closed by the reporter and the board (2026-12-16, `n034-scpu`)

- Elrondo46 on #353 (the same comment as on #347, 2026-12-15 20:39, on the test build of run 49596433142, translated): "poppel sound and image problem
  is FIXED". With Alex's board pass of 2026-12-15 (Popel Premiere: no flicker) that is the proof of S3.
- **D3 (what counts as fixed) is answered by the reporter's confirmation:** the image problem is fixed on the reporter's side and no flicker shows on
  Alex's board. No capture needs a criterion in numbers.
- **S4:** the measuring script `tools/video_linediff.py` is in the tree (it produced the measurement of §1) and is not needed for S3 now: the proof of S3
  is the reporter and the board, not a new capture. No further measuring script is built.

### Accepted (2026-12-17)

- Alex, asked whether the S4 measuring step may stay unbuilt and D3 stays answered by the reporter and the board (translated): "It is ok."
  T309 is DONE.
