# T269 — POT X/Y work in the C= cores: a 1351 mouse and paddles on the real port, a USB mouse as a 1351

**Status:** IN PROGRESS (2026-11-28): built on branch `t269`, checks only; the full build (S8) and the board steps (S1-S7) are open.
**Repo:** TRX64U-MultiCore — gateware of the C128, C64SCPU and VC-20 cores plus one shared module in `cores/c64u/` (the VC-20 keeps a copy); the
mouse library of the generic core app (`coreapp/src/mousesink.cc`); no host, no contract change.
**Number:** T269 (registry: the table in `TODO.md`; T268 is taken on branch `fw/u24-ultimate-rest`).
**Origin:** GitHub issue #146 (tester, release 0.2.1, C64 Ultimate, core c128): "POT X/POT Y not recognized, C1351 Mouse not
usable in all related C= cores. Attach the mouse in port 1 as usual, test values with basic, stays 255." Plan of 2026-11-28:
C1. T259 D19 (Alex, 2026-11-28): its gateware goes into the same full build as T259 P6.
**Depends on:** T259 P6 (one full build), T104.1 5.6 (the mouse library), T103 (the paddle ports of the contract).
**Milestone:** M3.

Open (one line, as in the TODO table): BUILT 11-28 (branch t269): c128, c64scpu, vc20 POT + USB mouse as 1351, checks only; open: full build (P6), board S1-S7

---

## §1 The problem

A tester plugs a 1351 into port 1, starts the C128 core and reads `PEEK(54297)` / `PEEK(54298)` ($D419/$D41A): always 255.
Paddles and the 1351 do not work in any of our C= cores.

**Why 255, from the code.** The SID model (`vendor/icepi/c64_redip_sid/reDIP-SID/gateware/sid_pot.sv`) runs a 9-bit counter: 256
cycles discharge (`:41` `discharge = pot_cnt[8]`), then 256 cycles count; the POT register loads the count while `pot_charged` is high (a level, `:64`: a line high from the first count cycle reads $00),
or 0xFF when it never does (`:64-68`). `pot_charged` = the comparator of the port CIA 1 selects (`c64_top_c128.v:1081-1084`), synced
in `layer2_c128.v:612`. But nothing ever discharges the port's lines:
- the reDIP wrapper drops the SID's `pot_discharge` (`vendor/icepi/c64_redip_sid.v:239-260` connects only `pot_charged`, `:257`);
- so the top ties it: `c64_top_c128.v:792` `assign pot_dis = 1'b0`;
- and the pin is released anyway: `layer2_c128.v:617` `paddle_dis_en = pin_ctrl[5]`; the app writes PIN_CTRL only as 0x13 / 0x00
  (`cores/c128/app/lib/c128.cc:415`, the datasette), so b5 is never set. `PADDLE_ADJ` is a tie-off (`layer2_c128.v:302,311`).

A 1351 times its answer from the SID's discharge; with no discharge the comparator never reports "charged" in the count phase and
the SID loads 0xFF. A paddle has the same problem (its capacitor is never emptied).

**The cores today:**

| Core | Chip with POT inputs | POT state today |
|---|---|---|
| c128 (both modes) | SID (reDIP, `SID_REDIP`, `core_sources.tcl:78`) | comparators wired, no discharge (above) |
| c64scpu | SID (reDIP, `core_sources.tcl:63`) | the same: `c64_top_c64scpu.v:745` `pot_dis = 0`, `:1033-1036` select, `layer2_c64scpu.v:578` `paddle_dis_en = pin_ctrl[5]` |
| vc20 | VIC 6561, POTX/POTY at $9008/$9009 (`m6561.vhd:454-455` reads the inputs straight) | constant: `vc20_core.vhd:241-242` `i_potx => x"FF"`, `i_poty => x"FF"`; pins tied off `layer2_vc20.v:394-397` |
| c264 | none (TED) | pins tied off `layer2_c264.v:382-385`; nothing to do |
| pet | none | pins tied off `layer2_pet.v:361-364`; nothing to do |
| c64u | not built (no `core.toml`) | — |

**The board path.** The joystick ports' POT lines (pins 5 and 9) are not FPGA pins. The FPGA has four comparator inputs
`PADDLE_CMP[3:0]` (E14, L6, N5, L4, LVCMOS18) and two outputs `PADDLE_DIS` (N22) and `PADDLE_ADJ` (AA20, LVCMOS33): `host/pins.xdc:289-296`,
Gideon's `host/c64u.xdc:213-217,408,418,470-474`. Every core gets them through the contract (`contract/layer2_ports.txt:112,187-190`) and
drives them through `OBUFT`s released while decoupled (`host/top.v:1635-1636`, `cores/c128/mono/top.v:1646-1647`). Measured on the board
(T175, `docs/todo/T175.md:46`, 2026-11-15): idle every CMP bit reads 1, a pin pulled to ground reads 0; of the six settings
(DIS low/high x ADJ released/low/high) only **DIS low + ADJ high** pulled both pot lines of port 2 low; DIS high never did. What DIS
and ADJ are was a hypothesis (TRX64-Ultimate T47 §4.6: DIS high = discharge); this data point does not support it.

**Gideon's design.** His C64 core's VHDL is not in `vendor/gideon` (124 VHDL files, none names a paddle or pot). His software shows the
interface: "Paddle Override" (`software/u64/u64_config.cc:460`), the override bytes `C64_PADDLE_1_X..2_Y` and `C64_MOUSE_EN_1/2` at
`C64_IO_BASE + 0x32-0x37` (`software/system/u64.h:140-145`), written by `JoystickOutput::apply` (`software/io/c64/joystick_output.cc:132-138`)
from a USB mouse paced by `MousePotPacer` (`mouse_pot_pacer.h`). Measured on his core (TRX64-Ultimate T47, 2026-10-08): a USB mouse moves
$D419/$D41A within $00-$7F.

**The USB mouse here.** The host app has USB mouse support (`host-app/software/io/usb/usb_hid.cc:106` `usb_hid_set_mouse1_position`).
The core app's mouse library takes every report (`coreapp/src/mouse_board.cc:38`); a core without a `[mouse]` record drops it
(`coreapp/src/mousesink.cc:80-82`). Only amiga, amiga1200 and zxnext have one. Its `pot1351` backend hands the position to Gideon's
`JoystickOutput` (`mouse_board.cc:22-25`), which writes `C64_IO_BASE + 0x32/0x33`; our host decodes only 0x30/0x31 there
(`host/ultimate_sys.vhd:1195-1199`, the joystick bits to `app_joy1/2`), so a position never reaches a core. The buttons would (0x30).

**Parts:**
- **P1** A real 1351 in port 1 of the SID cores (c128 both modes, c64scpu): the lines are never discharged.
- **P2** Real paddles in port 1 and port 2 of the SID cores: the same path.
- **P3** VC-20: POTX/POTY are constants.
- **P4** A USB mouse as a 1351 in the SID cores: the position has no receiver.
- **P5** What works today keeps working: nothing plugged reads 255; a USB pad's buttons B/X on the POT lines (`vendor/icepi/c64_keyboard.v:383-384`).
- **P6** Room and timing: the C128 is at Slice 8,122 of 8,150 (99.7 %, `T257` §"Last measured").

## §2 Scenarios — what proves it is solved

Board steps for Alex or the tester (Alex, 2026-11-28: no test benches for this). Alex owns a USB mouse, no paddles and no 1351
(TRX64-Ultimate T47 Q1, 2026-10-03); the real-port steps need the tester's devices (Q5).

| # | Solves | Scenario | Proof (board step) |
|---|---|---|---|
| S1 | P1 | c128 in C64 mode and in C128 mode, 1351 in port 1: `10 PRINT PEEK(54297);PEEK(54298):GOTO 10` shows values that change while the mouse moves, never a constant 255 | board, photo or the tester's report on #146 |
| S2 | P1 | the same on c64scpu | board |
| S3 | P1 | 1351 in port 1, a 1351 program (GEOS with the 1351 input driver) on c128 (C64 mode) and c64scpu: the pointer follows the mouse in both axes without jumps; the left button selects | board |
| S4 | P2 | paddles in port 1 on c128 and c64scpu: the S1 loop runs across the range while each paddle turns; paddles in port 2 read the same from a program that selects port 2 ($DC00 b7, interrupts off) | board |
| S5 | P3 | VC-20, paddles in port 1: `10 PRINT PEEK(36872);PEEK(36873):GOTO 10` follows the paddles | board |
| S6 | P4 | c128 (C64 mode) and c64scpu, a USB mouse and no 1351: the S1 loop changes within $00-$7F; GEOS (1351 driver) moves the pointer; left button selects | board (Alex's USB mouse) |
| S7 | P5 | nothing in port 1: the S1 loop shows a steady value (255 if the empty line stays low, $00 if it rises at once: the level load of `sid_pot.sv:64`, open until measured); a USB pad's B button reads 0 in $D419 while held | board |
| S8 | P6 | the full build of T259 P6: `=== core c128: WNS` ≥ 0, the same for c64scpu and vc20, no `FAILED` | CI build log |

## §3 Decision

- **Scope (Alex, 2026-11-28, translated): "#146 then only into the 8-bit C= cores, please."** That is the c128, the c64scpu and the vc20;
  the c264 and the pet have no POT inputs (§1), the Amiga and the other cores are out.
- **The USB mouse as a 1351 goes into the same build (Alex, 2026-11-28, translated, on Q2): "Right away, yes."**
- Built without benches, wired and parsed, then the builder (Alex, 2026-11-28, translated: "Just build the stuff in, off to the
  builder. Forget this whole test aria.").

The design as proposed:

- **D1 The SID's discharge drives the port.** A copy of the reDIP wrapper, `cores/c64u/c64_redip_sid_pot.v` (module
  `c64_redip_sid_pot`), identical to `vendor/icepi/c64_redip_sid.v` plus the output `pot_dis` from `sid_api`'s `pot_discharge`. The
  vendor wrapper is host-pinned (`contract/host_pin.txt:241`), so it is not edited. c128 and c64scpu instantiate the copy; `pot_dis`
  is no longer tied to 0. The comparators keep feeding `pot_charged` through the existing CIA 1 select.
- **D2 The pins' behaviour is a register, not a build.** New byte `POT_PINS` in `cores/c64u/c64u_io.v` at 079 (free; the file is
  shared by c128 and c64scpu, not host-pinned): for DIS and for ADJ an enable and a level, once for the discharge phase and once for
  the count phase (8 bits). It replaces PIN_CTRL b5. The core app writes it at the core's start from the core's TOML; changing it is a
  `.cor` re-pack, no Vivado run. First value from the only board data (§1): discharge = DIS low + ADJ high, count = both released.
- **D3 A pot generator for the override.** `POT_MODE` (07A, b0 = port 1 override on) and `POT_X1` / `POT_Y1` (07B/07C). While b0 = 1,
  port 1's `pot_charged` comes from a generator, not the comparators: an 8-bit count of phi2 from the end of the SID's discharge
  phase, `charged = count >= value`. The SID then loads the byte itself, in its own 512-cycle window, the way it reads a real line.
  Lost: a mux on the SID's read data at $D419/$D41A (cheaper by a few LUT, but a value would change outside the SID's window).
- **D4 The mouse library writes the core's registers.** The `pot1351` backend (`coreapp/src/mousesink.cc`) paces with
  `MousePotPacer` and writes the pacer's `potX()`/`potY()` to the registers its `[mouse]` record names (`reg_dx` = POT_X1,
  `reg_dy` = POT_Y1, `reg_btn` = POT_MODE), instead of `usb_hid_set_mouse1_position`. Buttons keep their path (`buttons()`, 0x30).
  `desc_check.cc:167` ("the 1351 uses no register of the core") changes accordingly. c128 and c64scpu `desc.toml` get
  `[mouse] kind = "pot1351"`. Generic library code, no per-core C (T192 D24).
- **D5 VC-20.** The same shared module in a counter mode of its own (the 6561 model has none): a 512-cycle counter on the VIC's phi2
  (256 discharge, 256 count, load on `charged` or 0xFF), port 1's comparators X1/Y1, `vc20_core.vhd` takes the two bytes instead of
  `x"FF"`; `POT_PINS` in the VC-20's register page. No USB-mouse override (no 1351 software base on the VIC-20).
- **D6 One shared module** `cores/c64u/pot_port.v`: port select, generator, phase counter (VC-20 mode by parameter), pin drive
  from `POT_PINS`. Per core: the top's wiring, the register bytes, the TOML A rows (T264 check).
- **D7 Built with T259 P6** in one full build (T259 D19).

### Open questions for Alex

1. ~~Q1~~ Taken: DIS low + ADJ high (T175 data); a `.cor` re-pack changes it without a Vivado run.
2. ~~Q2~~ Answered (Alex, 2026-11-28, translated): "Right away, yes." The USB mouse as a 1351 (D3, D4) is in this build.
3. ~~Q3~~ Answered by the scope (Alex, 2026-11-28, translated): "#146 then only into the 8-bit C= cores, please." The VC-20 is one: D5 is in.
4. ~~Q4~~ Taken: on automatically while a USB mouse is plugged, as Gideon's firmware does (`C64_MOUSE_EN_1`); a menu row only if Alex asks.
5. Q5: the real-port steps (S1-S5) need a 1351 and paddles: the #146 tester's devices; Alex checks the USB mouse (S6).

## §4 Out (to decide with Alex)

- c264 and pet: the machines have no POT inputs; nothing is built.
- `trx64u.cor` and `trx64g.cor`: not built in this repository.
- USB mouse on port 2; overriding port 2.
- Scaling a paddle's range: the board's comparator threshold is not the SID's; values are shown as measured.
- A real SID in a socket on the same lines (T37): who discharges then is not handled.
- The diag core's paddle measurement (T175 S4) as a precondition: not needed, D2 makes the pins a register.

## §5 Decisions taken while building

Built on branch `t269` (from `t259-p5`), 2026-11-28, without benches (Alex, 2026-11-28). Checks run, each green: yosys `read_verilog -sv -noautowire`
of every changed Verilog file (with and without `TAPE`) and an elaboration of `pot_port` in both modes; GHDL analyse and elaboration of the VC-20's VHDL
(`--std=08`, `vc20_regs.vhd` also `--std=93c`; `vic20.vhd` does not analyse in 93c before this change either); `c++ -fsyntax-only` with the flags of
`tests/coreapp/run.sh` of `mousesink.cc`, `desc_check.cc`, `mouse_exports.cc`, `engines.cc`, `c128.cc`, `c64scpu.cc`, `vc20.cc` (each app's `drvtab.h`)
and of `mouse_board.cc` (FreeRTOS headers of `vendor/gideon`, `__riscv_xlen` and `reent.h` stubbed); `tools/check_d24.py`; `tools/check_core_names.py`;
`tools/toml_a_list.py check` and `tools/toml_a_gen.py check` for c128 (214 bytes), c64scpu (97), vc20 (42); `tools/sdk_api.py check` (hash unchanged);
`tools/descrec.py compile` of the three `desc.toml`.

Where the two new modules live: not in `cores/common`, which is in the `shared:` section of `host/layers.txt` (a new file there changes the
host pin, T94 D13, and would route the host again). `c64_redip_sid_pot.v` and `pot_port.v` are in `cores/c64u/` (the C64U source tree
c128 and c64scpu read in place, in both cores' keys); the VC-20 keeps its own copy, `cores/vc20/pot_port.v` (T164 3a: copies, not
links; its key covers `cores/vc20`). `tools/host_pin.sh --check`: the host is unchanged. `tests/rtl_check/test_rtl_check.py` still names
17 / 15 / 7 blocks for c128 / c64scpu / vc20; `rtl_check` now reports 20 / 16 / 8 (the c128 count was off before T269), the test is not changed here because its group would run and its vc20 case is red on integration already; its group runs only when `tools/rtl_check.py` or `tests/rtl_check` change.

What was built:
- **D1** `cores/c64u/c64_redip_sid_pot.v`: the vendor text with the output `pot_dis` (`:60`) = `sid_api` `pot_discharge` (`:263`). c128
  `c64_top_c128.v:804-825`, c64scpu `c64_top_c64scpu.v:757-778` instantiate it; `assign pot_dis = 1'b0` is gone. `vendor/icepi/c64_redip_sid.v` is unchanged.
- **D2** `cores/c64u/c64u_io.v:134,255-258,415-418`: POT_PINS 079 (reset 0), POT_MODE 07A (b0, reset 0), POT_X1 / POT_Y1 07B / 07C (reset 0xFF), all
  read back. POT_PINS: b0 DIS driven, b1 DIS level, b2 ADJ driven, b3 ADJ level in the discharge phase, b4-b7 the same in the count phase. The pins
  follow it in layer 2 (`pot_pins`, `pot_port.v:91`; c128 `layer2_c128.v:615`, c64scpu `layer2_c64scpu.v:576`), so PIN_CTRL b5 is no longer read by
  these cores and PADDLE_ADJ left the tie-off (`tie_ff` W 330 -> 328, 337 -> 335). The first value 0x0D (Q1) is a `[[reset_write]]` in each `desc.toml`
  (c128 `:83`, c64scpu `:58`, vc20 `:313`) and `reset_writes` in the compiled descriptors (`c128.cc:1207`, `c64scpu.cc:462`, `vc20.cc:294`).
- **D3** `pot_port.v:40-63` (VC20 = 0) in the tops (c128 `:1090`, c64scpu `:1042`): the generator counts the SID's own strobe
  (`vic_phi2_n && !vic_stall`), held at 0 in the discharge phase; charged = g > value. From the code (`sid_api.sv` `start`, `sid_core.sv` `voice_cycle`,
  `sid_pot.sv`): the SID samples two clocks after the strobe, g is then its count + 1, so it loads exactly the value. Derived, not measured. POT_X1 /
  POT_Y1 are taken in the discharge phase only, so a value never changes while the SID counts. Comparators, CIA 1 PA6/PA7 select and the USB pad's POT
  buttons are as before (P5).
- **D4** The mouse library. A pot1351 record names the three registers or none (`desc_check.cc:167-171`). With registers, `mouse_sink_pace`
  (`mousesink.cc:36` `pot_pace`) asks the board's `MousePotLines` (`mousesink.h:33`) for the two values, writes POT_X1 / POT_Y1 when they change or
  when the override turns on, then POT_MODE b0 = 1 while a mouse is registered (Q4: `usb_hid_get_active_mouse_interfaces`, the rule of Gideon's
  `C64_MOUSE_EN_1`), 0 when none is. The board side `mouse_board.cc:36` holds its own `MousePotPacer` (position x 2, `MOUSE_POT_COUNTS_PER_STEP`) and
  advances it only when the library writes, so two writes a driver can see between two of its reads stay inside one pacing window. A record with no
  register keeps the old path (`MousePots::position` -> `usb_hid_set_mouse1_position`): TRX64-Ultimate's trx64u and the library's existing tests
  (`cores/amiga*/app/tests/test_mouselib.cc`, `test_desc.cc`) see no change. Buttons unchanged (`MousePots::buttons`, 0x30). `mouse_api.h`: comments only.
  `[mouse] kind = "pot1351"` (c128 `desc.toml:89`, c64scpu `:64`) and the same spec in the compiled descriptors; the mouse library in `sdk.toml`
  (c128 `:65`, c64scpu `:60`); TOML A block `pot` (c128 `gateware.toml:125`, c64scpu `:111`).
  - Decided while building: c128 and c64scpu run their own service (`c128.service`, `c64scpu.service`, 20 ms), not `media.poll`, so the service calls
    `mouse_sink_pace(c)` (`c128.cc:1064`, `c64scpu.cc:374`), as `zxnext.cc` does. The values change at most every 20 ms; the pacer allows 63 counts in
    any 24 ms, so two writes in a row share one window: about 63 pot counts per 40 ms, some 60 % of the fastest pointer on Gideon's firmware.
  - What follows from the library: every USB mouse report of these cores goes to the 1351 (the mouse makes no cursor keys there any more), and the base
    adds the F7 rows Mouse Sensitivity and Mouse Acceleration (`baseset.cc` `wanted`: a core with a mouse record).
- **D5** `pot_port.v:64-88` (VC20 = 1) in `layer2_vc20.v:343` on sys_clk: a 9-bit counter on the rising edge of the 6561's phi2 (`vc20_core.vhd`
  `pot_cyc`, `o_p2h` `:241`, `:372`), port 1's comparators X / Y, the values into `i_potx` / `i_poty` (`:250`). POT_PINS at 0x0B4 (`vc20_regs.vhd:154,195`,
  the generated constant `R_POT_POT_PINS`, `gateware.toml:218`); the pin drive `layer2_vc20.v:347`.
- **D6** One file `cores/c64u/pot_port.v`, two modules: `pot_port` in the machine's clock, `pot_pins` in the clock of POT_PINS (the register needs no
  synchronizer; the phase crosses in two flip-flops).
- Source lists: `core_sources.tcl` of c128 and c64scpu (core read and `l2_v`) and of vc20; `rtl_check_sources.tcl` of c128 and c64scpu; the file lists of
  the C128 and C64SCPU machine benches and their regenerated `tb_*_ports.vh` / `tb_*_inst.vh` (the c64scpu generator also added the missing `scpu_fast`).

Not proven:
- Every board step, S1-S7. The generator's exact load value is read from the SID model, not measured.
- S7: with the discharge on, an empty port reads 255 only if its line stays below the threshold for the 256 count cycles. T175 measured idle 1 without
  a discharge; what pulls the line up, and how fast, is not known. If an empty port reads low, the count-phase bits of POT_PINS are the place (a re-pack).
- Room and timing (P6, the C128 at Slice 99.7 %): four register bytes with read-back, the generator and the pin drive; no estimate (Alex: none). S8 is
  the full build of T259 P6.
- `tests/rtl_check/test_rtl_check.py` counts the blocks of c128 (17), c64scpu (15), vc20 (7): each has one block more now. That optional group runs only
  when `tools/rtl_check.py` or `tests/rtl_check` change; not updated, not run.
- Not run (Alex: no tests): the native units, the render bench, ue2emu (the two new F7 rows), the RISC-V build, the benches.
- The `ifndef SID_REDIP` path (trx_sid): its `pot_dis` drives the generator as well; no core builds it.
- 2026-12-02 (T277): the C128 reads its own copy `cores/c128/pot_port.v` (TRX64-Ultimate U29 D8, port 1's two lines crossed on the board,
  #146); the c64scpu still reads `cores/c64u/pot_port.v`, the VC-20 its `cores/vc20/pot_port.v`, both in the old order until their pass.
