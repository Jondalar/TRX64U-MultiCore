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

Open (one line, as in the TODO table): Proposed 12-15 (Alex): D1-D2; causes not found yet; one part per core package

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
| S1 | P1 | The cause of the hang is named with the evidence (a log line, a register, a trace), then 20 boots of AmigaVision from the reporters' setup boot to Workbench, none hangs. | the evidence in §5; 20 boots | board (Alex) |
| S2 | P2 | Manic Miner and Jet Set Willy from `.sna` and `.z80`: after ENTER, without input, Willy stands for 30 s; the keys and a Kempston joystick still move him. | the core's test of the input path; the two games | the core's unit test; board |
| S3 | P3 | The Popel demo with SuperCPU ROM 2.04 and 1.40: no pop or stutter at the place of the video; the cause is named in §5. | an audio capture compared to core 0.2.0 at the same place | capture; board (Alex) |
| S4 | P4 | The diag delivery of the next release holds `tests/edid.toml`; "Save the screen's EDID" works from a fresh unpacked delivery without copying a file. | the delivery's listing; the task from it | CI; board |

## §3 Decision

- **D1 (Alex, 2026-12-15, translated):** "lay down the specs and the missing issues with the 0.3.4 tag." The four parts are one spec; each
  part keeps its issue.
- **D2 (Alex, 2026-12-15, translated):** "Important to me is to bundle the cores, so not 1 agent builds the cores with the setting and then
  another the Amiga and another the zxnext." The work of 0.3.4 is cut per core: one agent per core takes every part of every spec that
  touches that core, and the core's bitstream is built once.

## §4 Out

- New features of the three cores (T308, T309, T310, T316 are their own specs, done by the same agents).

## §5 Decisions taken while building

### amiga1200 (pkg034-amiga1200)

P1 (#232). Three causes read in the code (H1-H3); H2 is fixed here, H1 is shared code and goes to the app package.

- **H1 (the most likely cause of "the first boot after a core load or a config load hangs"; not fixed here).** The first sector read
  after a mount that does not continue the previous one builds the fast-seek link map, inside the Amiga's IDE command
  (`coreapp/src/fastseek.cc:68-71`; the probe reads sector 0, so the Kickstart's read of the RDB at block 0 is out of order).
  `f_lseek(CREATE_LINKMAP)` calls `get_fat` once per cluster (`vendor/gideon/software/chan_fat/ff14/source/ff.c:4431-4449`); on exFAT each
  call does a 64-bit division in software (`-mno-div`, `host-app/target/u64ii/riscv/coreapp/Makefile:308-309`). 10 GB are 78k (128 KiB)
  to 313k (32 KiB) clusters. Meanwhile the IDE command waits in `S_MBOX_WAIT` and the machine runs. A config load opens the file again
  (`coreapp/src/sectors.cc:70-76`, `coreapp/src/mediamounts.cc:583-625`) and the map is built again. The fix (build the map at the mount,
  while the machine is held) is shared code: the coordinator gives it to the app package with T312.
- **H2 (a defect in the gateware; fixed here): a late DONE answers the next hard disk request.** At 4ef564251: a reset (HOLD, or the
  keyboard reset C= RUN/STOP R) during a hard disk request puts `amiga_sdc` back to idle and does not tell the mailbox
  (`rtl/amiga_sdc.v:252`); `mb_pend` in `amiga_regs` stays set (`rtl/amiga_regs.v:370-374`), so the application serves the old request
  after the release. Its DONE sets the sticky `md_seen` (`amiga_sdc.v:121-123`); the next post clears it one clock later
  (`:187-188`), but `S_MBOX_WAIT` takes the stale flag in the clock after the post when ce28 is high there (9 clocks of 10)
  (`:192-195`). A DONE that comes after the next post answers that post and clears `mb_pend`, so the application never serves it. Either
  way the next request gets the staging sector of the request given up, and the next one after it the same (case a). The A1200 had no
  request tag (`app/desc.toml` `done_tag_mask = 0x0`). The poll does not run while the menu is open (`coreapp/src/service.cc:5-8`), so a
  request posted when the menu opens stays pending through the menu's Reset, Reload Kickstart and Config load. This agrees with PFS3
  errors ("Wrong index block id"), a boot that starts and then hangs, and a later reset that boots.
- **H3 (unlikely; no change).** The Kickstart can probe Gayle before the application announces the drive at core start
  (`cores/amiga1200/rtl/nanomig.v:731`; `coreapp/src/run.cc:858` against `:901-908`).

The H2 fix (in `cores/amiga1200/` only):

- `rtl/amiga_sdc.v`: each post (read and write) counts the 4-bit request tag `mb_req_tag` on. The DONE brings back the tag of the request
  it answers (`mb_done_tag`, taken at the toggle into `ans_tag`). A request is open while `ans_tag != mb_req_tag`; `S_MBOX_WAIT` ends only
  at the DONE of its own tag (`md_seen` and `md_clear` are removed). A reset does not close an open request. A hard disk request waits in
  `S_ACC` until the open request is answered, before it uses the staging sector: the staging sector holds one request at a time, so the
  tag cannot wrap onto an open request. Without the wait, a write that is the first request after the reset puts its data into the
  staging sector while the application writes the read data of the request given up into the same sector (case c).
- `rtl/amiga_regs.v`: MBOX_STATUS b7:4 is the request's tag (`tg_q`, taken at the post with the LBA). MBOX_DONE counts only while a
  request is pending and only with that request's tag in b7:4; then it gives the tag and the toggle to `amiga_sdc`. Pending is
  `tg_q != mb_done_tag`: no flag that a toggle clears one clock late.
- `rtl/amiga_core.v`: the two tag buses between `amiga_regs` and `amiga_sdc` (taken at their toggles, as the LBA is).
- `app/desc.toml`, `app/lib/amiga1200.cc` (`hard_disks`), `app/tests/golden/desc_sections.toml`: `done_tag_mask = 0xF0`. The generic
  application writes `status & done_tag_mask` to MBOX_DONE (`coreapp/src/sectors.cc:359`), as it does for the ZX Spectrum Next.
- `rtl/amiga_sdc.diff`, `amiga_regs.diff`, `amiga_core.diff` written again; `tools/check_wrapper_fork.sh`: 12 lines `ok`, rc 0.

Bench `cores/amiga1200/sim/sdc/run.sh` (`tb_sdc.sv`, the A1200's own copy of `cores/amiga/sim/tb_sdc.sv`): the mailbox runs through
the A1200's `amiga_regs`, and the application is a model of `serve_one` (status, LBA, staging sector, DONE = status & 0xF0). Case a: a
read posted, the application has its status, reset, the late DONE while the machine is idle, then two reads. Case b: the next read is
posted before the late DONE. Case c: the next request is a write. Before the fix (the bench against the gateware of 4ef564251 with its
two tag port connections removed, sectors):

```
      32 of 512 bytes wrong, 32 bytes are lba 40's sector
FAIL: H2 a: the next read gets lba 41, not the staging sector of the read given up
      48 of 512 bytes wrong, 48 bytes are lba 41's sector
FAIL: H2 a: and the read after that gets lba 42
      512 of 512 bytes wrong, 512 bytes are lba 50's sector
FAIL: H2 b: the read posted after the reset gets lba 51, not lba 50
FAIL: H2 c: the write of HD0 lba 61 reaches the application
FAIL: H2 c: the image gets the machine's data for lba 61, not the read data of lba 60
PASS tb_sdc errors=5
```

(The model writes the staging sector at once; on the board the file read takes longer and more of the 512 bytes are stale.) After the
fix, both size units (bytes and sectors), all 37 checks of each:

```
ok  : H2 a: the next read gets lba 41, not the staging sector of the read given up
ok  : H2 a: and the read after that gets lba 42
ok  : H2 b: the read posted after the reset gets lba 51, not lba 50
ok  : H2 c: the write of HD0 lba 61 reaches the application
ok  : H2 c: the image gets the machine's data for lba 61, not the read data of lba 60
PASS tb_sdc errors=0
PASS amiga1200_sdc
```

Shared files this needs (the coordinator's): `cores/amiga/sim/tb_l2.sv:241` answers the mailbox with `cw_write(17'h1A8, 8'h01)`
(b7:4 = 0), so the A1200's IDE modes of `amiga1200_l2` wait for ever at the first request; it must read MBOX_STATUS when it starts a
request and write `status & 0xF0`. `ci/sims.txt:81` and `ci/sims.deps:124` (`amiga1200_sdc`) name `cores/amiga1200/sim/sdc/run.sh`;
`cores/amiga/sim/run_sdc.sh a1200` calls it (the shared bench has no `mb_done_tag`, the A1200's `amiga_sdc` would wait for ever).

Board measurement (Alex; S1, with this package's build): the reporters' setup, AmigaVision.hdf as HD0 only, on exFAT. Capture the
application's console of the first boot after power-on and core load, of the first boot after a Config load, and of one boot by
C= RUN/STOP R. The lines: `[core] fast seek: <name>, link map of N fragment(s)` and `[sectors] unit 0: sector X read took Y ms`
(20 ms and more, at most 20 lines, `coreapp/src/sectors.cc:351-357`). Y of hundreds of ms or seconds on the boot that fails = H1; no slow
line, and the failure after a reset during disk activity = H2 (fixed in this build). Then the 20 boots of S1.

### P1 measurement core (dbg232-amiga1200, debug build, never merged as is)

For issue #232 the cause of the hang is not yet proven (H1 vs H2 vs something else), so this branch builds a core that records what the hard disk path
does and writes it to a file the tester sends back. Gateware in `cores/amiga1200/rtl/amiga_trc.v` (only under `A1200_TRACE`, set in `TRX_DEFS` of
`cores/amiga1200/mono/core.toml` on this branch only), app side `cores/amiga1200/app/lib/amiga1200_trc.cc`, decoder `cores/amiga1200/tools/a1200trc.py`.

**Design.**
- Records: 72 bit = type 6, time 32 (microseconds of one counter, so gateware and app events share one order), payload 34. Types: ACC (a Gayle
  access other than data), DSUM (a run of data-register words: count and checksum), REP (repeats), IRQ, POST (a hard disk request: tag, write, lba),
  DONE (tag, microseconds since the POST), MNT (a mount: unit, size in sectors), ENG, MACH (video off, Minimig reset, sys_rst, CTRL hold, reset_req,
  keyboard reset, CPU reset, pause, paused), HEART (every 25 frames: frames, lost), CPU (every 100 ms: the address of the last opcode fetch), and
  APP (32 + code 0-31, 32-bit argument).
- Ring: 1024 records, 2 RAMB36, sys_clk to cpu_clk. Sources never stall the machine: each has a one-deep holding register, a fixed-priority arbiter
  moves one record per clock into the ring; a source whose register is full is counted in `lost`. The app's events come through an 8-deep queue; an
  event the full queue refuses is counted in `lost` too (review 1). `lost != 0` is registered in sys_clk before the cpu_clk synchroniser of the status bit.
- Block RAM (figure of review 1, 2026-12-15; its report line is not in this tree, the pipeline's utilization report of this branch gives the real one): the
  A1200 stood at 71.5 of 75 tiles; the ring's 2 RAMB36 make 73.5, so 1.5 tiles stay. AW stays 10 (1024 records); if place fails, AW = 9 (1 RAMB36,
  512 records) is the fallback, and the ring then overflows in half the time while the poll is stopped.
- Page 2 of the core window (`2000-2003` "T232", `2004` status: b0 a record is there, b1 lost; `2005` write clears `lost`; `2010-2018` the oldest
  record, the read of `2018` takes it; `2020-2023` microsecond counter; `2030-2034` app event).
- Lost flag (this change): `lost` counts what the ring lost since the last clear. The app reads the flag into the file header and writes `2005`
  right after, and again at each machine reset (a new boot's records); so a file never carries an old overflow. Not at the reset that wrote an R4 file
  (review 1): the file took 1-2 s without a drain, and what the ring lost then are the new boot's first records (the Gayle probe of H3), so the flag
  stays for the new boot's file. Records lost between the read and the clear are not counted (a few clocks). The file's own gaps (circular buffer) are shown by the decoder from the record sequence numbers, independent of
  this flag.
- App events: at the mailbox (SVC, LBA read by the Amiga's request, STAGED_BE/LE checksum of the staging sector after the read, DONE_WR, MOUNT_BEGIN/END,
  CTRL), LINKMAP (the fast-seek link map was built, microseconds) and SLOW (a file access over 2 ms), ALIVE, FILE, START. The poll drains the ring into a
  1 MiB heap buffer (65536 records: the first 16384 after the last reset are kept, the rest is circular, oldest first), drain bounded to 8192 per call.
- Triggers: R1 a POST without its DONE for 5 s (only the DONE with the POST's tag closes it, so a late DONE of an earlier request does not hide an
  H2 hang; review 1); R2 15 s without ACC/DSUM/REP within 180 s of a boot with HD0 mounted; R3 the task "Save IDE trace" (op
  `amiga.trace_save`); R4 a machine reset that ends a boot of at least 2 s that has no file yet. The 2 s rule (decision of the coordinator): the short
  hold and reset sequences of `am_init` are not boots and must not write a file. R1 and R2 count running time only: the time the machine is held
  (CTRL hold, pause, paused) is subtracted. R1, R2 and R4 write at most 20 files in one run of the app (a reset after every boot of 2 s would otherwise
  leave about 1 MiB per reset); R3 is not counted. R3 over REST: the op runs on the executor under the core lock (`coreapp/src/exec.cc` execute) and
  the poll under the same lock (`coreapp/src/service.cc`), so the two never run at once.
- File: `a1200trc-NNN.trc` beside HD0's image (same folder, on the medium the tester can take out); if that folder refuses it, `/SD/debug/`. Header 32
  bytes, the first part, the circular part, then the tail of the console log (16 KiB). A file is written only when 64 MiB stay free on its medium after
  it (`CoreFs::free_bytes`; a medium that cannot tell is written); else the notice says `IDE trace: not saved, less than 64 MiB would stay free`.
- Budget: gateware about 2 RAMB36 plus an estimated 1500-2500 LUT and 1500 FF (estimate from the code only; the real figure comes from the pipeline's
  utilization report). App: 1 MiB + 16 KiB of heap, taken only when the core answers "T232" on page 2 (a normal build leaves the app untouched); the default
  heap is 0x7A0000.

**Evidence.**
- Bench `nice -n 15 sh cores/amiga1200/sim/sdc/run.sh`: both size units `PASS tb_sdc errors=0`, `PASS amiga1200_sdc`; the decoder on each dump:
  `H1 SUPPORTED: ... LINKMAP 60 us ran inside the first out-of-order read`, `H2 NOT SUPPORTED: 4 late DONEs after a reset; each next request waited for its own DONE`,
  `H3 SUPPORTED: Kickstart probed Gayle ... before HD0 was announced`. Lost case t4: `ok  : t4: the ring overflowed: lost flag set (file 1)`,
  `ok  : t4: after the clear and a drain the flag is down`, `ok  : t4: a clean stretch: the next file (file 2) reports no loss`. After review 1 (the
  refused app event): `ok  : t5: cleared while the ring is full: nothing lost yet`, `ok  : t5: an event the full queue refused: lost flag set`, both
  size units `PASS tb_sdc errors=0`, `PASS amiga1200_sdc`, the three verdicts unchanged.
- Unit `CA_GROUP=amiga1200 CA_UNITS="a12trc" nice -n 15 tests/coreapp/run.sh`: `a12trc: 65946 checks, 0 failed`, `test a12trc: PASS` (S1 three reads, R3 and
  decoder verdicts; S2 R1 and R2; S3 70000 records with first part and circular part, header flag 1 once and cleared; S4 R4 with the 2 s rule, the flag
  cleared by the reset, the next file flag 0). Earlier in the same step the a12, a12_desc, a12_descgen (2328 fields), a12_descsec units passed.
  `tools/check_d24.py` rc 0, `tools/check_todo.py` ok.
- After review 1, `CA_GROUP=amiga1200 CA_UNITS="a12 a12trc" nice -n 15 tests/coreapp/run.sh`: `a12trc: 66420 checks, 0 failed`, `test a12trc: PASS`,
  `test a12: PASS` (S5 a late DONE of tag 4 leaves POST tag 5 open: R1; S6 the ring loses records while the R4 file is written: the flag survives the
  reset, the next file says 1; S7 15 more R4 files make 20, the next reset writes none and says so, R3 still writes, below 64 MiB free nothing is
  written, on HD0's folder or on `/SD/debug`). The render build's compile line for the A1200 (its own build, `-idirafter cores/amiga1200/app/tests`, so
  `ff.h` is found) compiled by hand, `-c` only: `nm -m` shows `weak external` definitions of `diag_log_tail`, `fastseek_table`, `fm_fs_set_fastseek`, no
  undefined reference; the shared render build does not compile the A1200's library.

**Not proven.**
- The lane build and the board: the weak references (`diag_log_tail`, `fastseek_table`, `fm_fs_set_fastseek`) and `__has_include("ff.h")` are proven only
  by the lane build (on the Mac, where Mach-O links no undefined weak reference, the lib defines them weak under `__APPLE__`). If `ff.h` is not on the lib's include path there, the link map event (LINKMAP, SLOW) is compiled out silently: check
  the lane log for `fm_fs_set_fastseek`. Without it the file still shows requests, DONEs and the mount, not H1's 60 ms (on the board H1 is then read from
  the POST to DONE time).
- The ops golden (`cores/amiga1200/app/tests/golden/ops_amiga1200.txt`) is edited by hand (`op amiga.trace_save` after `amiga.pad2_type`): its own tool needs
  ue2emu (RISC-V build). The pipeline's check shows whether it matches.
- Timing and area of `amiga_trc` in the bitstream; the gateware ring (1024) overflows when the menu is open for more than about 100 s (CPU record 10 per
  second); the flag then says so, once.
- Events from a FastSeek access on another task (RPC) could interleave with the poll's event writes; the poll is stopped while the menu is open.
- The real taps (minimig `trc_g`, nanomig `trc_e` and `trc_c`, cpu_wrapper `trc_addr`, wired in `amiga_core.v` under `A1200_TRACE`) are in no bench:
  `tb_sdc` drives `amiga_trc` from bench registers. Only synthesis (the pipeline) and the board prove them.
- An R4 file is written at the reset, inside the poll, so the mailbox service stops for its length (1-2 s) at the start of the next boot: a request the
  Amiga posts then waits. This can change what is measured; the file of that boot shows it (FILE, then the request's POST to DONE time).
- The fallback to `/SD/debug/` when HD0's folder refuses the file: the unit sees it only refused as well (S7, both below the floor), never written there.

**Tester steps (Alex).**
1. Install the `amiga1200.cor` you were given over `/SD/cores/amiga1200.cor` (a test build overwrites the core file, no separate name). A feature-branch
   run makes no package: the .cor is the run's artifact `deliver-amiga1200`, which Alex hands to the tester. The console line `[a1200trc]` and the F1 row
   "Save IDE trace" tell it apart from the release core (the version stays 0.5.0). Load the core as usual.
2. Boot AmigaVision as usual (HDF as HD0). The console prints `[a1200trc] the IDE trace is on`.
3. On a hang: wait 20 s (R1 fires after 5 s of an open request, R2 after 15 s without Gayle traffic); the notice `IDE trace saved: <path>` appears. If no
   notice comes within 20 s, open the menu (F1 Home) and pick "Save IDE trace" (the row below HD2) before anything else; it works at any time, also on a
   boot that works. Never reload the core or power off before a file is saved: the trace is in RAM only. A reset after a boot of at least 2 s without a
   file saves the boot that just ended (R4).
4. Send the newest `a1200trc-NNN.trc` from the folder of the HDF (or `/SD/debug/` if the notice says so). Mac: `python3 cores/amiga1200/tools/a1200trc.py
   --verdicts <file>` prints H1/H2/H3.
5. Back to the normal core: copy the release package's `amiga1200.cor` over `/SD/cores/amiga1200.cor` again and reload the core.
