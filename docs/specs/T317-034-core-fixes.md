# T317 — The 0.3.4 core bugs without a spec of their own are found and fixed: the A1200 boots an HDF every time, Willy stands still, the SuperCPU core's sound does not pop, the diag delivery carries its EDID task

**Status:** PROPOSED (2026-12-15, Alex: "lay down the specs and the missing issues with the 0.3.4 tag", translated).
**Repo:** TRX64U-MultiCore: `cores/amiga1200/` (P1), `cores/zx/` (P2), `cores/c64scpu/` (P3), the diag core's delivery (P4). Gateware
or app, wherever the cause is found; no per-core code in `coreapp/` or `uicore/` (T192 D24).
**Number:** T317 (registry: the table in `TODO.md`).
**Origin:** issues #232 (P1), #291 (P2), #347 (P3), labelled 0.3.4 by Alex; P4 from the last comment of #314, its own issue #373 (0.3.4). Sprint planning of 2026-12-15:
the work is cut per core, not per spec (D2), so each part goes to the agent of its core.
**Depends on:** T234 (the Amiga cores' Frame follow); T308, T309, T310 (the other c64scpu work of 0.3.4, same agent); T316 (the other
work on `amiga1200` and `zx`, same agents).
**Milestone:** M3.

Open (one line, as in the TODO table): Proposed 12-15 (Alex): D1-D4; #232 back to 0.3.4 (D4, cause from the traces); one part per core package

---

## §1 The problem

- **P1 The A1200 does not always boot an HDF (#232).** Release 0.2.0 onward. AmigaVision (`.hdf`, about 10 GB) on exFAT, Kickstart 3.1
  (40.068). Ezella-Garnie (2026-12-06): after the core loads with the saved config, the boot starts, stops after about 8 s with a black
  screen; a second reset (C= RUN/STOP R, without the menu) boots. agent725 (2026-12-14): from SD and from USB the core hangs between 40 %
  and 50 % of the boots. Alex boots it every time with his config "AmigaVision" (both HDFs mounted, Chip 2M, Slow 1M, Fast 32M Zorro III).
  Alex asked both reporters on 2026-12-14 for the Kickstart config (bug report from F8), the exact paths and file versions and the
  procedure; no answer yet. The cause is not known: the IDE/HDD path of the gateware, the timing of the app's mount at start, or the
  config's RAM layout.
- **P2 Willy jumps by himself (#291).** Release 0.3.0. Manic Miner and Jet Set Willy (`.sna`, `.z80`): after ENTER Willy jumps
  continuously without input, no joystick plugged in; switching Kempston off in the Input menu does not help. The cause is not known: a key
  of the Spectrum's matrix held (the C64 keyboard's mapping), or a port bit read as pressed.
- **P3 The SuperCPU core's sound pops (#347).** Release 0.3.2, C64U. Elrondo46: the sound stutters and pops in the Popel demos (video
  2026-12-14, near the end of the film); core 0.2.0 does not, 0.3.2 does; SuperCPU ROM 2.04. Alex, ROM 1.40, hears no difference between
  0.2.1, 0.3.1 and 0.3.2. The difference of ROM version is the first lead (a ROM must not change hardware timing; if it does, that is the
  bug). The same core gets T308 (the SID settings) in 0.3.4.
- **P4 The diag delivery lacks its EDID task (#373, from #314).** zildac (2026-12-14) had to copy `edid.toml` from the source into `diag/tests/`
  before "Save the screen's EDID" worked. The task starts the shipped file `tests/edid.toml` (`cores/diag/app/lib/portdiag.cc:425-433`);
  the file is `cores/diag/sd/tests/edid.toml`, and `cores/diag/sd` is a folder of the diag lane's delivery (T260 D6). Which delivery he
  used and why it lacked the file is not read yet.

Parts: P1-P4 above, one per core; each is found and fixed in its core's package.

## §2 Scenarios — what proves it is solved

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P1 | The cause of the hang is named with the evidence (a log line, a register, a trace), then AmigaVision boots to Workbench, none hangs: 5 boots on Alex's board, then the two reporters test the build (D5). | the evidence in §5; 5 boots; the reporters' result | board (Alex, the reporters) |
| S2 | P2 | Manic Miner and Jet Set Willy from `.sna` and `.z80`: after ENTER, without input, Willy stands for 30 s; the keys and a Kempston joystick still move him. | the core's test of the input path; the two games | the core's unit test; board |
| S3 | P3 | The Popel demo with SuperCPU ROM 2.04 and 1.40: no pop or stutter at the place of the video; the cause is named in §5. | an audio capture compared to core 0.2.0 at the same place | capture; board (Alex) |
| S4 | P4 | The diag delivery of the next release holds `tests/edid.toml`; "Save the screen's EDID" works from a fresh unpacked delivery without copying a file. | the delivery's listing; the task from it | CI; board |

## §3 Decision

- **D1 (Alex, 2026-12-15, translated):** "lay down the specs and the missing issues with the 0.3.4 tag." The four parts are one spec; each
  part keeps its issue.
- **D2 (Alex, 2026-12-15, translated):** "Important to me is to bundle the cores, so not 1 agent builds the cores with the setting and then
  another the Amiga and another the zxnext." The work of 0.3.4 is cut per core: one agent per core takes every part of every spec that
  touches that core, and the core's bitstream is built once.
- **D3 (Alex, 2026-12-15, translated):** "and then the label 0.3.5, not 0.3.4" - #232 (P1) moves to 0.3.5: the measurement core went to the
  reporters on 2026-12-15 (issue comment, tester steps of §5), and S1 waits for their traces. What P1 has built for the Amiga package (H2, the
  tag on the hard-disk mailbox) still ships with 0.3.4.
- **D4 (Alex, 2026-12-16, translated):** "yes, back into 0.3.4" - #232 (P1) goes back to 0.3.4 and D3 no longer holds: agent725's traces
  of 2026-12-15 gave the cause (§5), so S1 no longer waits on the reporters; the fix ships with the Amiga package of 0.3.4.
- **D5 (Alex, 2026-12-16, translated):** "20 boots on the board? I do 5 ... then the other two should test the build" - S1's board step
  is 5 AmigaVision boots on Alex's board, then Ezella-Garnie and agent725 test the build (a comment on #232 when it exists, with Alex's go).

## §4 Out

- New features of the three cores (T308, T309, T310, T316 are their own specs, done by the same agents).

## §5 Decisions taken while building

### c64scpu (pkg034-c64scpu)

**P3, 2026-12-15: read from the code; the cause of the ROM-dependent pops is not found; one defect that makes two-SID music scratchy in every
core version is found and fixed with T308.**

- Which core is which release (`cores/c64scpu/mono/core.toml` at the tags): release 0.2.0 and 0.2.1 carry core version 0.1.0, 0.3.0 and 0.3.1
  carry 0.2.0, 0.3.2 and 0.3.3 carry 0.2.1. "0.2.0" in #347 can be either release 0.2.0 (core 0.1.0) or core 0.2.0 (release 0.3.1); the
  reporter has not said which.
- What changed in the audio and SID path, release 0.2.0 to 0.3.2: (a) the SID wrapper became `cores/c64u/c64_redip_sid_pot.v` (T269 D1,
  first in release 0.3.0): `ph = clk_phi || phi2_n` makes `sid_api` latch the live bus access at the `phi2_n` clock instead of the access
  registered one PHI2 cycle before; a write lands one PHI2 cycle earlier, a read returns the addressed register. (b) The HDMI encoder's IEC 60958
  frame counter wraps on the new value (T283 P3, `mono/host/hdmi_enc/packet_picker.sv`, release 0.3.1). Nothing else in the audio path
  (`sid_api.sv`, `dc_blocker.v`, `mono/top.v`'s audio) changed. The SID engine steps at every `vic_phi2_n && !vic_stall`
  (`c64_top_c64scpu.v:761`), and `vic_stall` is the constant 0 (`c64_top_c64scpu.v:1959`, the same at v0.2.0), so no CPU or memory wait
  can stop or slow the SID, the CIAs or the VIC.
- What changed in the 65816's bus timing: release 0.2.0 to 0.2.1 (core 0.1.0 rebuilt): T241 D3 (the RMW write in emulation mode), S2
  (the IRQ decided one cycle before the last; RTI 6 cycles), D4 (cache 8 to 32 KiB, a taken branch in its page decides IRQ/NMI one enable
  earlier). Core 0.2.0 to 0.2.1 (release 0.3.1 to 0.3.2), T241 D6 only: `s816_cpu.vhd` `INT_RDY = RDY_IN_DELAYED or EF` (emulation mode takes
  IRQ/NMI after a held last cycle), the clear of `NMI_SYNC` waits for `GotInterrupt = '0' or EF = '0'` (an NMI during an interrupt
  sequence is kept), `IRQ_N_D`/`NMI_SYNC_D` load at `EN`; `scpu_cache.v` prefetches the next line of sequential data reads (`dstream`,
  `dpf_pend`, `dpgo`). Native mode is unchanged by D6.
- How a ROM can change what this gateware does. It cannot change the SID's or the VIC's clock (above). It changes three things on the
  CPU side, all as on a real SuperCPU or as the cache's known deviation: (1) the optimisation (mirror) mode it leaves (`scpu_mem.v`
  `mir_tab`): the bytes of the two ROMs differ there. 1.40 ends a path with `SEI / STA $D07E / PLP / STA $D076 / STA $D0B6` (file offset
  $0038A: BASIC mode, only $0400-$07FF mirrored); 2.04 has no `STA $D076` and writes `$D0B3` five times (offsets $00753 `#$84`: mode 10, nothing
  mirrored; $00853, $09E3A, $1204A `#$C1`: mode 13, $0200-$FFFF mirrored; $009CA from a table). In a mirrored page every 20 MHz store to bank
  0 is queued for the C64 bus (2 deep, one PHI2 cycle each) and every I/O access, a SID write too, waits until the queue is empty
  (`arm_go`, `!mir_busy`). Which mode each ROM leaves when a program starts is not read yet (it needs the boot run). A demo that sets
  its own mode is not affected. (2) Native-mode IRQ/NMI and, with hwenable/system 1 MHz/dosext, emulation-mode vectors are read from the ROM
  (`scpu_mem.v` `rr`), so the handler that runs first is the ROM's own code. (3) Every SRAM, ROM and SuperRAM byte is in the DDR2 behind the
  direct-mapped 32 KiB cache (index = address bits 14:4): a different ROM puts different kernal and handler code in the lines the demo
  uses, and each miss withholds the CPU about 0.33 PHI2 (T241 §5). (1) to (3) move when the CPU's SID writes land, by microseconds; they do
  not change what is written.
- Found, in every core version since T182: the SuperCPU core runs the reDIP block mono (`C64_FLAGS` bit 2 = 0, `c64_core_c64scpu.v:27`).
  Mono puts both SID engines on $D400, $D420 and $D500 at once (`sid_api.sv:74`, `sid_cs` = 2'b11, `op_all`): a tune for two SIDs (Popel
  Premiere names "add second SID at $d500") writes both register sets into both engines, and the 8580 model (bit 1) plays a 6581 tune.
  This is the scratchy sound Alex hears with ROM 1.40 too (T308 §1). It does not explain a difference between core versions or ROMs.
  Fixed with T308 (D3, D6: SID 2 on, "Stereo (mono until used)", 6581) in this package.
- Measurement (no longer needed, see "P3 closed" below) that would have found the ROM-dependent part: Popel Premiere, the place of the reporter's video (near the end), HDMI
  audio capture of 30 s each, four runs: core 0.2.1 (release 0.3.2) with ROM 1.40 and with ROM 2.04, core 0.2.0 (release 0.3.1) with ROM
  2.04, and this package's core (0.3.4) with ROM 2.04 and the F5 defaults. Same SD card, same demo image, cold start each time. If only
  "0.2.1 + 2.04" pops, D6 is the cause and a Verilator machine run of that place with ROM 2.04 names the line; if "0.2.0 + 2.04" pops too,
  the reporter's "0.2.0" is release 0.2.0 and the span is T241 D3/S2/D4 and the SID wrapper change. Asked of the reporter (#347): which
  "0.2.0" (the core version in the menu or the release), and HDMI or analogue audio.

**P3 closed, 2026-12-16 (`n034-scpu`):** fixed. Elrondo46 on #347, 2026-12-15 20:39, on the test build of run 49596433142: "SID work is great and
fully functionnal" and "poppel sound and image problem is FIXED". The pops came with the two-SID defect that T308 fixed; the four-capture measurement
above is no longer needed and is not taken.
