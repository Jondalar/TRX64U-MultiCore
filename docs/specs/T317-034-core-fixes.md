# T317 — The 0.3.4 core bugs without a spec of their own are found and fixed: the A1200 boots an HDF every time, Willy stands still, the SuperCPU core's sound does not pop, the diag delivery carries its EDID task

**Status:** BUILT, shipped in release 0.3.4 (2026-12-17): P1 (the IDE reset answer, both Amiga cores), P3 (#347, closed), P4 (#373, closed). Board
2026-12-17: S1's five AmigaVision boots, S2 (Willy stands, `.sna` and `.z80`) and S4 (the delivery's `tests/edid.toml`) pass. Open: the reporters' retests,
#232 (S1, D5) and #291 (P2: its cause was not found in the code), asked on 2026-12-18. Before: BUILDING (0.3.4 bundle n034-bundle, 2026-12-16): P1, P3,
P4 built; P2 and S1 on the board. Before: PROPOSED (2026-12-15, Alex: "lay down the specs and the missing issues with the 0.3.4 tag", translated).
**Repo:** TRX64U-MultiCore: `cores/amiga1200/` (P1), `cores/zx/` (P2), `cores/c64scpu/` (P3), the diag core's delivery (P4). Gateware
or app, wherever the cause is found; no per-core code in `coreapp/` or `uicore/` (T192 D24).
**Number:** T317 (registry: the table in `TODO.md`).
**Origin:** issues #232 (P1), #291 (P2), #347 (P3), labelled 0.3.4 by Alex; P4 from the last comment of #314, its own issue #373 (0.3.4). Sprint planning of 2026-12-15:
the work is cut per core, not per spec (D2), so each part goes to the agent of its core.
**Depends on:** T234 (the Amiga cores' Frame follow); T308, T309, T310 (the other c64scpu work of 0.3.4, same agent); T316 (the other
work on `amiga1200` and `zx`, same agents).
**Milestone:** M3.

Open (one line, as in the TODO table): In 0.3.4; board 12-17: S1 5 boots, S2 Willy, S4 diag pass; open: the reporters' retests of #232 (D5) and #291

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

### zx (pkg034-zx)

- Merged into `n034-cores` (2026-12-16) on today's integration; unit group passed there; pipeline bitstream (LUT, WNS) and board rows still pending.

**P2 (#291), 2026-12-15: cause not found from the code; the board decides.**
- The games' jump test (SkoolKit disassemblies, no image read): Manic Miner 35927-35961 jumps on any key of half-rows A8 or A15
  (`LD BC,32510; IN A,(C); AND 31; CP 31`), on '0' or '7' (`LD B,239 ... AND 9`), or on Kempston fire (`IN (31)` bit 4) when its Kempston
  indicator (33881) is 1; Jet Set Willy 36717-36749 the same. Both set the indicator by reading port 31 256 times (1 when bit 5 is never set).
- With no input the core answers "no jump": the half-row AND over `zx_mat | inj_l | joymat(...)` (`cores/zx/trx/zx_core.v:262-269`), port FE
  `{1, tape_level, 1, kbd}` (`:312`), Kempston gated by the mode register, 0x00 with "None" (`:270-274`); port 0x1F is an exact low-byte
  match, FE is A0 = 0, nothing else answers (`:312-313`). `cores/zx/sim/tb_zx.v:922-960` (mode `keys48`) covers keys = 0, both modes None with
  every joystick line pressed, and inject. `tools/zxcpc_keys.py --check` passes; no jump key is set unless its C64 key is down.
- Ruled out: INJECT is written only on page 0 (`zx_regs.v:183, :198`) and the app never writes it; the joystick mode registers cross into the
  machine clock correctly (`zx_core.v:117, :124-125`); the joystick pins have pull-ups and are inverted to active high
  (`mono/host/pins.xdc:126`, `mono/host/top.v:948`); the keyboard path in `mono/host` equals `host/` apart from the T181 hotkey mask.
- One way a key stays held untouched: SHIFT LOCK. `bling_keyboard.v` holds `keys[15]` while locked (`assign keys = down | lock<<15`); SHIFT
  alone becomes CAPS SHIFT (`zx_keys.v`, `shift & ~other`), which is a jump key. Unproven.
- Port 0x1F answers bits 7:5 = 000 in every mode (`zx_core.v:273`), so both games always see a Kempston interface (MiSTer does the same);
  harmless while no fire bit reaches the core.
- Side finding (not P2): the 48K extended mode (CAPS + SYM together) cannot be typed: SHIFT + C= gives SYM only (`tools/zxcpc_keys.py:140`).

**Board measurement (Alex):** (1) Manic Miner `.sna`, ENTER: does Willy jump; with both joystick ports None; is the SHIFT LOCK LED lit?
(2) While he jumps, the host debug registers 3/4 (`keys_s2`) and 5 (`pins_s2`) over JTAG (`cores/zx/mono/host/top.v:1142-1144`): a set bit is a
held key (col*8+row) or pin. (3) In 128K BASIC:
`10 FOR r=0 TO 7: PRINT AT r,0;IN (254+256*(255-2^r));"   ": NEXT r: PRINT AT 8,0;IN 31;"   ": GO TO 10` — a correct core shows 191 on all
eight rows and 0 for port 31 with nothing touched. Clean reads while Willy jumps: the cause is not input (look at the snapshot and CPU path,
RAM 33881, 32875, 32878).

### diag (pkg034-diag)

- Merged into `n034-cores` (2026-12-16) on today's integration; unit group passed there; pipeline bitstream (LUT, WNS) and board rows still pending.

- **P4, read 2026-12-15.** The delivery zildac used is the pre-release `main-eaf3714b` of `Jondalar/trx64mc-builds` (the link of the #314 answer: "Download `diag.cor` ... copy it into the folder with your other cores"). That pre-release holds `diag.cor` (3176624 bytes) and `SD.zip` (22930 bytes); `SD.zip` lists 24 entries `cores/diag/...`, among them `cores/diag/tests/edid.toml` (343 bytes). `unzip -Z1` of that `SD.zip` against `find cores/diag/sd` of the source tree: the same 24 paths. `main-4bcf94c0` (the commit of 0.3.3) carries the same `SD.zip` (22930 bytes, `cores/diag/tests/edid.toml` listed). The release bundles `trx64mc-0.3.2.zip` / `0.3.3.zip` and their `v0.3.x-<sha8>` pre-releases hold no diag file at all (0 entries; by design, `tools/make_release_mc.sh`, T239.5 D21).
- **Cause:** not the delivery step. `diag.cor` does not contain `tests/` (`cores/diag/mono/core.toml` excludes `cores/diag/sd`); the files are only in `SD.zip`, and the answer in #314 named `diag.cor` alone and not `SD.zip`, so the card had no `cores/diag/tests/edid.toml` until he copied it from the source. No file is missing from the delivery; nothing in `ci/` or `tools/` changes.
- **S4:** the listing of the current delivery's `SD.zip` above shows `tests/edid.toml`; the unpacked-delivery task run is board (Alex): unzip `SD.zip` at the card root beside `cores/diag.cor`, run "Save the screen's EDID".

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

- **P1, traces of agent725 (2026-12-15, issue comment 7747323177, measurement core `dbg232-amiga1200` at 53025fea0, host 0.3.0).**
  Six files of one session (each ends at the next reset): 000 core start with no config, 001 config load (cold), 002 after the 68020's
  own RESET, 003 and 004 menu "Reset Amiga", 005 Kickstart reload. Boots that end at the Kickstart screen: 000, 002 (after 001), and the
  boot after 005.
  - 000: no HDF configured at start (no MOUNT, FILE or LINKMAP before 17.39 s); the Kickstart reads status $FFFF (`ide.v:86`, no drive).
    No race; H3's verdict is true in the letter only.
  - 001 and 005: the cold boot reads the same first 395 requests as a good boot, then the startup writes and executes a RESET
    (26.433752: `cpu_reset minimig_reset`, no reset_req, ctrl_hold or kbd_reset; 005 the same at 183.913286). After it (002) all 131
    status reads over 33 s return $80 (BSY), no command is written, the driver gives up: Kickstart screen.
  - 003 and 004 (menu resets keep RAM, the driver is resident, no RESET instruction): boot. POST-to-DONE median 4.6-5.0 ms, max 16 ms
    outside the one LINKMAP (1.5 s in 001, waited out); no late DONE, no request open at any reset: H1, H2 not the cause.
  - Cause, from the code: the CPU's RESET reaches Gayle (`minimig.v:448` `reset = sys_reset | ~_cpu_reset_in`), the IDE goes busy
    (`ide.v:163` `status <= 8'h80`); the nanomig IDE engine is reset only by `hold | reset_kbd` (`amiga_core.v:228`), not by
    `cpu_nrst_out`, so `ide_reported` stays equal to `ide_present` and the pass that writes status $40 (`nanomig.v:938-954` at
    0acdd2ef8) never runs. C= RUN/STOP R (`reset_kbd`) resets the engine, which matches Ezella-Garnie's "a second reset boots". Same
    wiring in 0.3.3.
- **P1, the cause read end to end and fixed (2026-12-16; ships with 0.3.4, T317 D4).** At 0acdd2ef8:
  - The chain holds. The TG68K drives `nResetOut` low while it executes RESET (`rtl/tg68k/TG68KdotC_Kernel.vhd:443`); nanomig gives it
    to minimig as `_cpu_reset_in` (`rtl/nanomig.v:1560`), whose reset goes to Gayle (`rtl/minimig.v:448`, `:858`). Gayle resets both
    IDE channels for one clock at the rising edge of its reset (`cores/amiga/rtl/src/minimig-aga/gayle.v:74-76`, `:143`, `:177`):
    status $80 and request 110 (`ide.v:163`, `:194`), and both stay until the engine writes the channel's register 5 (`ide.v:164`,
    `:195`). `present` has no reset, so the Amiga reads $80, not $FF. The engine (`nanomig.v:859`, reset by `hold | reset_kbd`) uses a
    110 only to end an open transaction (`:890`); its presence pass, the only writer of status $40 outside a command, waits for
    `ide_reported != ide_present` (`:852-853`), which a CPU RESET does not change.
  - The fix (`rtl/nanomig.v`): a channel with a drive reported and request 110 (`ide_rr0`, `ide_rr1`) also starts the presence pass
    (`ok0_cfg`, `ok1_cfg`): the config word, then the registers with status $40 and the task file and multiple count of the engine's own
    reset (error 0, size 1, sector 1, count 0, cylinder 0, drive 0, 16 sectors per block), the values a menu reset gives the channel. The
    register 5 write of the pass ends the 110. This and not a reset of the engine by `cpu_nrst_out`, because: the 110 is Gayle's own
    report that the channel was reset, whatever reset reached it; it stays until it is answered, so an idle engine cannot miss it; a
    command written meanwhile (100) replaces it, so the pass never overwrites the answer to a command written after the reset (a 110
    that the last register write of a transaction in progress ends is kept owed, see the RESET during a transaction below); a transaction
    in progress is not cut (an engine reset during a write would stream Gayle's register 0 into the sector). A menu reset and C= RUN/STOP R do what they did: the engine's reset clears `ide_reported`, `ide_rr0`/`ide_rr1` are 0, and
    the pass runs as before.
  - A RESET while the engine works on a command transaction of that channel (left out at 2433b7615, built after the review). Gayle's
    reset sets `ide_rst_seen`, but the transaction's own register 5 write at the end of its SET_REGS ends the 110, so `ide_rr0`/`ide_rr1`
    never saw it: the channel kept the transaction's status ($48, DRDY and DRQ, after a block of a read multiple), task file and
    multiple count. The fix (both copies, line numbers of `cores/amiga1200/rtl/nanomig.v`; the shared file is one line less):
    `ide_rst_pend[1:0]` (`:670`) is set for the transaction's channel at the end of its SET_REGS when `ide_rst_seen` is set and the
    activity is a command transaction (`:1293`); it is ORed into `ide_rr0`/`ide_rr1` (`:862-863`), so the reset pass (status $40, the
    reset task file and multiple count) runs right after the transaction. The pass clears it (`:972`, `:987`); a command taken on the
    channel clears it too (`:911`) and takes the pass's place, as a 100 does. `ide_cfg_regs` is now cleared when a command is taken
    (`:910`), so SET_REGS tells a command transaction (0) from a presence pass (1). A presence pass does not set the latch: after a menu
    reset or C= RUN/STOP R it runs with Gayle's 110 still posted, `ide_rst_seen` is set during it, and that 110 is the one the pass answers;
    those resets still give one pass. The ide3 logs of the old and the new RTL differ only in the new lines below (the M2, L1, B1 and M-A
    lines, their times and clock counts included).
  - Bench for it: MODE=ide3 case M1 (the RESET during a read multiple of 20 sectors on channel 1; `gen_testrom.py`): after channel 0's
    command, which waits for that transaction, the ROM reads channel 1's status, sector number and sector count ($DA101C, $DA100C,
    $DA1008 to $140-$144, flag $D16E); `tb_l2.sv` wants $40, 1, 0. The block of 16 sectors from sector 1 ends on the next track, so the
    sector number is 1 either way; the status and the count (4 against 0) tell the two apart. The pass of channel 1 is the `ide_rr1`
    path, which no bench ran before. MODE=ide (the review's second point): the ROM reads Gayle's sector number register before the RESET
    and after the poll (to $13A, $13C); 7 before (the read of sector 6 advanced it), 1 after (Gayle's own reset and the engine's pass,
    which needs Gayle's 110, both set 1), so the pass of the check proves that the RESET reached Gayle.
  - On the RTL of 2433b7615 (the engine files of that commit, the new bench), A1200 (`TG68K=1 CHS_INIT=16 MEM_INIT=3 HDF_SECT=1
    FRAMES=60 IDE=1 IDE2=2 MODE=ide3`) and A500 (`FRAMES=60 IDE=1 IDE2=2 MODE=ide3`) the same, 41 `ok`:

```
IDE M1: channel 1 after the transaction the RESET came into: status 48, sector number 1, sector count 4
FAIL: M1: channel 1 after that read: status $40, sector 1, count 0
PASS tb_l2 errors=1
```

  With `ide_rst_pend`, both cores, 42 `ok`:

```
IDE M1: channel 1 after the transaction the RESET came into: status 40, sector number 1, sector count 0
ok  : M1: channel 1 after that read: status $40, sector 1, count 0
PASS tb_l2 errors=0
```

  MODE=ide with `ide_rst_pend`, A1200 (`TG68K=1 CHS_INIT=16 MEM_INIT=3 HDF_SECT=1 FRAMES=14 IDE=1 MODE=ide`) and A500 (`FRAMES=14
  IDE=1 MODE=ide`) the same, 14 `ok`:

```
IDE RESET: status before 40, after 40, polls 1 (-1: all 4096, still not ready)
IDE RESET: sector number before 7, after 1
ok  : before the RESET instruction HD0 is ready (status $40)
ok  : after the RESET HD0 reports ready again within 4096 polls
ok  : the RESET reached Gayle: sector number 7 before, 1 after
ok  : after the RESET a read of HD0 LBA 6 is served
PASS tb_l2 errors=0
```

  `cores/amiga1200/rtl/nanomig.diff` written again (its hunks moved), `check_wrapper_fork.sh`: 12 lines `ok`.
  - Bench: `cores/amiga/sim/run_l2.sh` MODE=ide (`gen_testrom.py`: after the read of LBA 5 the ROM reads the rest of the sector,
    executes RESET while HD0 is ready, polls $DA001C at most 4096 times for DRDY without BSY, then reads LBA 6; `tb_l2.sv` `rst_check`;
    `run_l2check.sh` runs the mode for both cores in the tier-2 run). The A1200 (`TG68K=1 CHS_INIT=16 MEM_INIT=3 HDF_SECT=1 FRAMES=14
    IDE=1 MODE=ide`) on the RTL of 0acdd2ef8 (the bench prints `PASS` with the error count; `errors=1` is a failure):

```
IDE RESET: status before 40, after 80, polls -1 (-1: all 4096, still not ready)
ok  : before the RESET instruction HD0 is ready (status $40)
FAIL: after the RESET HD0 reports ready again within 4096 polls
ok  : after the RESET a read of HD0 LBA 6 is served
PASS tb_l2 errors=1
```

  With the fix (the status is ready at the first poll after the RESET instruction):

```
IDE RESET: status before 40, after 40, polls 1 (-1: all 4096, still not ready)
ok  : before the RESET instruction HD0 is ready (status $40)
ok  : after the RESET HD0 reports ready again within 4096 polls
ok  : after the RESET a read of HD0 LBA 6 is served
PASS tb_l2 errors=0
```

  - The resets the engine already handled, on the fixed RTL (`FRAMES=60 IDE=1 IDE2=2 MODE=ide3`, A1200 build): the machine reset
    while HD1's sector 0 is parsed (M2), C= RUN/STOP R in the clock a probe is accepted (L1), the RESET instruction during a read
    multiple on channel 1 (M1): 41 checks `ok`, `PASS tb_l2 errors=0`.
  - Board (S1, Alex): AmigaVision as in the traces, cold boot after a core start with the saved config: the boot after the startup's
    RESET reaches Workbench; then the 20 boots of S1.

### amiga (pkg034-amiga1200)

P1 H2 in the Amiga 500 (the same request and DONE code as the A1200 had; one agent builds both Amiga cores in 0.3.4, T317 D2): the
A1200's fix is repeated in the shared files the A500 builds, `cores/amiga/rtl/trx/amiga_sdc.v`, `amiga_regs.v` (the register names
`R_AM_MBOX_*`) and `amiga_core.v`; `cores/amiga/app/desc.toml`, `app/lib/amiga.cc` (`hard_disks`) `done_tag_mask = 0xF0`;
`app/gateware.toml` names b7:4 of MBOX_STATUS and MBOX_DONE. The shared `amiga_sdc.v` is now the A1200's text: its
`cores/amiga1200/rtl/amiga_sdc.diff` is empty, `amiga_core.diff` and `amiga_regs.diff` hold the A1200's own changes and the register names (the tag lines differ
from the shared ones only there); `cores/amiga1200/tools/check_wrapper_fork.sh`: 12 lines `ok`, rc 0. `cores/amiga/sim/tb_l2.sv` answers with
`status & 0xF0` for both cores.

Bench `cores/amiga/sim/run_sdc.sh a500` (`tb_sdc.sv` is now the A1200 bench's text on the A500's `amiga_regs`, which has no display or
crop window; cases H2 a-c). The before-fix run against the A500 gateware (origin/integration c0f484869, tag port connections
removed) was not made; the A1200's own before-fix result is in `### amiga1200` above (same request and DONE code, same bench cases).

After the fix, both size units (bytes and sectors), every check `ok`:

```
ok  : H2 a: the next read gets lba 41, not the staging sector of the read given up
ok  : H2 a: and the read after that gets lba 42
ok  : H2 b: the read posted after the reset gets lba 51, not lba 50
ok  : H2 c: the write of HD0 lba 61 reaches the application
ok  : H2 c: the image gets the machine's data for lba 61, not the read data of lba 60
PASS tb_sdc errors=0
PASS run_sdc (a500)
```

Units (`CA_GROUP=amiga`): `test amiga_descgen: PASS` (2586 checks: the record compiled from `desc.toml` against the descriptor),
`test amiga_sectors: PASS` (94 checks), `test amiga500: PASS` (54 checks). `amiga_l2` (tier 2, `tb_l2.sv` with the IDE modes) runs in
the nightly or on demand, not here. Board: the A500 with an HDF, one boot by C= RUN/STOP R during disk activity, then the next boot.

P1 (#232) in the Amiga 500: the same IDE engine (`cores/amiga/rtl/src/nanomig.v`; the A1200's copy differs only in the video and
fast RAM lines, `cores/amiga1200/rtl/nanomig.diff`), the same Gayle, and the same reset into it (`minimig-aga/minimig.v:424`
`reset = sys_reset | ~_cpu_reset_in`; fx68k drives `oRESETn` from its microcode for RESET, `fx68k.sv:381-391`): a 68000 RESET
(ColdReboot) leaves the IDE at BSY in the same way. The same change as in `### amiga1200` is in the shared `nanomig.v`;
`cores/amiga1200/rtl/nanomig.diff` is written again (its hunks moved), `cores/amiga1200/tools/check_wrapper_fork.sh`: 12 lines `ok`.
Bench `cores/amiga/sim/run_l2.sh` with `FRAMES=14 IDE=1 MODE=ide` (the A500's fx68k), on the RTL of 0acdd2ef8:

```
IDE RESET: status before 40, after 80, polls -1 (-1: all 4096, still not ready)
ok  : before the RESET instruction HD0 is ready (status $40)
FAIL: after the RESET HD0 reports ready again within 4096 polls
ok  : after the RESET a read of HD0 LBA 6 is served
PASS tb_l2 errors=1
```

With the fix:

```
IDE RESET: status before 40, after 40, polls 1 (-1: all 4096, still not ready)
ok  : before the RESET instruction HD0 is ready (status $40)
ok  : after the RESET HD0 reports ready again within 4096 polls
ok  : after the RESET a read of HD0 LBA 6 is served
PASS tb_l2 errors=0
```

The same ide3 run on the A500 build with the fix (`FRAMES=60 IDE=1 IDE2=2 MODE=ide3`: M2, L1, M1): 41 checks `ok`, `PASS tb_l2 errors=0`.

The RESET during a command transaction (`ide_rst_pend`, after the review) is in the shared `nanomig.v` too; the A500's runs (MODE=ide3
on the old and the new RTL, MODE=ide with the sector number check) are recorded with the A1200's in `### amiga1200`.

### amiga (n034-amiga)

The Amiga package of 0.3.4: branch `n034-amiga` = `pkg034-amiga1200-ide` (T317 P1 with `ide_rst_pend`) + `pkg034-amiga1200-fetch` (T316 D9 fetch margin) + `origin/integration`. The two sibling branches touch disjoint files (the IDE branch the engine, `nanomig.v`/`amiga_sdc.v`/`amiga_regs.v` and their benches; the fetch branch `pix_layer.v`, `tb_fbload.sv` and the `FROM` stamps), so both merges were clean: no conflict line, no resolution. The merge of integration kept D4 and D5 as they stand above. `a06e2233b` (the Amiga's opt-in to the SDK's table) is not applied; the libs keep `sysmode_picture` until the SDK release.

- **H1 (the fast-seek link map, shared code `coreapp/src/fastseek.cc`): not needed for #232.** The traces of agent725 (§5, `### amiga1200`) show the cold boot reading the same first 395 requests as a good boot, the one LINKMAP (1.5 s in 001) waited out by the mailbox, no late DONE, no open request at any reset; the failing boots (002, after the 68020's RESET) sit at status $80 on all 131 reads with no command written, which `ide_rst_pend` / the 110 pass now answers (MODE=ide: status before 40, after 40, polls 1; without the fix after 80, polls -1). The link map's cost on a first read is real (up to 1.5 s, more on a 313k-cluster exFAT) but is not the cause the machine measured, so no change to the app package is requested for #232. A latent slow first read stays H1's own matter, not built, not needed for S1.
- **Benches on the merged tree (`n034-amiga`, nice -n 15, one after the other), A1200 and A500 `run_l2check.sh`:** `PASS amiga_l2 (a1200)` and `PASS amiga_l2 (a500)`, every `tb_l2` line `errors=0`; MODE=ide `IDE RESET: status before 40, after 40, polls 1`, `IDE RESET: sector number before 7, after 1`; MODE=ide3 `IDE M1: channel 1 after the transaction the RESET came into: status 40, sector number 1, sector count 0`, `ok  : M1: channel 1 after that read: status $40, sector 1, count 0`. `run_sdc.sh a500` `PASS run_sdc (a500)`, `cores/amiga1200/sim/sdc/run.sh` `PASS amiga1200_sdc`. Fetch margin (`cores/amiga1200/sim/fbload/run.sh 3 1 340 0 0 5 <scale>`, LOAD 3, A/V on), the same numbers as T316 §5: row 5 Fit `HDMI underruns 0 | A/V late 0 of 328`, writer line avg 2096 max 4081, queue 1 of 3, `AVLINES whole 658 of 658 requested, paused by an HDMI line 228, words out of place 0`; row 5 Integer `HDMI underruns 0 | A/V late 4 of 327`, writer avg 3105 max 8274, queue 2 of 3, `AVLINES whole 656 of 658 ..., paused 366`; both `PASS tb_fbload`. Unit groups `CA_GROUP=amiga1200` (26 test programs passed) and `CA_GROUP=amiga` (43 test programs passed, 49 controls failed as they must).
- **Pending:** pipeline bitstream of both Amiga cores (LUT and WNS: the IDE branch adds `ide_rst_pend` and the second presence pass to `nanomig.v`, the fetch branch the `cur_tight` priority in `pix_layer.v`; neither was built yet, no Vivado here); board S1 (5 AmigaVision boots by Alex, then Ezella-Garnie and agent725, D5).

### Board 2026-12-17 and release 0.3.4

- **S1 (P1, #232), card f_hdf: PASS** (Alex, integration package `a06e128b`): five cold boots as the reporters had them, `AmigaVision.hdf` as HD0 only - three
  starts of the core from the host menu with that config (leave and start again), one Config load in the core, one Reload Kickstart: all five reach the
  Workbench, none stops at the Kickstart screen or black after about 8 s. By D5 the reporters test next: asked on #232 on 2026-12-18 (open).
- **S2 (P2, #291), card f_willy: PASS**, translated "works, I also put a .z80 there now": Manic Miner and Jet Set Willy from `.sna` and `.z80`, ENTER, no input
  for 30 s: Willy stands; the keys and a Kempston joystick move him. No fix of P2 is named here (§5 zx: the cause was not found in the code); the reporter
  is asked to retest on #291 on 2026-12-18 (open).
- **S4 (P4, #373), card f_diag: PASS**: "Save the screen's EDID" saves the EDID with the delivery's `tests/edid.toml`, no file copied by hand. #373 closed
  2026-12-18.
- P3: #347 closed 2026-12-18 (fixed with T308's second SID, §5 c64scpu).
