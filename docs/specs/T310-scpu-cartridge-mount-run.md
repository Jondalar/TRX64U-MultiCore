# T310 — The SuperCPU core runs cartridges (.crt) behind the 65816 and starts programs with Mount & Run; the REU leaves the core

**Status:** BUILT, shipped in release 0.3.4 (2026-12-17, core c64scpu 0.3.0). S1 and S2 proven; board: S4 (Magic Desk, 2026-12-15) and S5's EasyFlash with
the turbo (2026-12-17 evening, after Part 8) pass; *Lykia* (Megabyter) is a known fault of 0.3.4 (white screen after its intro). Open on the board: S3 (Normal
16K), the rest of S5 (EasyFlash at 1 MHz, a cold start with the cartridge mounted, Lykia), S6 (write-back with its negative control), S7, S8, S9.
Before: BUILDING (0.3.4 bundle n034-bundle, 2026-12-16): built; board S5-S9 open. 2026-12-17: no EasyFlash starts on the board, fix in Part 8 (branch `scpu-cart-ultimax`). Before: IN PROGRESS (2026-12-15, branch `pkg034-c64scpu`). Proposed 2026-12-14 (Alex); scope decided (T182 D18); design decided by the coordinator (D2-D6, 2026-12-15).
**Repo:** TRX64U-MultiCore — `cores/c64scpu/` (gateware: the REU out, the 65816's hold for the app's DMA), its core app (`cores/c64scpu/app/`:
`sdk.toml` takes the cartridge block, `gateware.toml` describes the cartridge page), the shared cartridge library (`coreapp/cores/c64_cart.cc`),
benches under `cores/c64scpu/sim/`. Program and cartridge data of third parties never go into a repository.
**Issue:** [#331](https://github.com/Jondalar/TRX64U-MultiCore/issues/331) (0.3.4)
**Number:** T310 (registry: `TODO.md`).
**Origin:** Alex, 2026-12-14, with `Space_Harrier_scpu.crt` (translated): "for 0.3.4 SuperCPU things pile up as one topic ... can you look at
them again, also whether we could get basic cartridge support in? I learn that you can actually plug a cartridge into the back of the SuperCPU."
Then, asked about T182 D15: "did the SuperCPU have an REU? ... the thing has the 16 MB RAM anyway" and "Yes, REU out exactly" (T182 D18).
Then: "that is so isolated, you can start it on a branch already, as one SuperCPU branch" (with T308, T309 and T311).
**Depends on:** T182 (the core; its 5.9 found the gaps), T33/T154 (the cartridge descriptors and the flash responder of `c64_cart_desc.h`).
**Milestone:** M3.

---

## §1 The problem

**Who.** A person who runs SuperCPU software on the c64scpu core, and the testers of #331 (Elrondo46: Space Harrier SCPU exists only as a `.crt`,
https://csdb.dk/release/?id=266559).

**What happens today.**
- **P1 No cartridge.** The core app cannot start a `.crt`: the core's `sdk.toml` takes no cartridge block and its `gateware.toml` does not describe the
  cartridge page ("Not described: ... the cartridge page 4"). The gateware has the slot already: `cart_slot_c64u` with the descriptor model (926 LUT),
  `cart_fill_c64u` (206 LUT) and the real port `slot_port_c64u` (139 LUT) are in the routed build of integration run 49303568998
  (`c64scpu_mono.utilization_hier.rpt`), and the 65816's map takes `{~game, ~exrom}` (`scpu_mem.v:116`). Not proven: a cartridge behind the 65816
  (T182 S12 was never run).
- **P2 Mount & Run (corrected 2026-12-15, read from the code).** Programs from the Library already start: T217 (done, 0.3.0-rc3) writes the
  program into the 65816's memory through the SRAM window and types RUN or SYS (`cores/c64scpu/app/lib/c64scpu.cc:367-377`, `c64scpu_prg.h:25`).
  The app's DMA path still starts only while the CPU is held on a read (`c64_top_c64scpu.v:1995`, T182 5.9 gaps (b) and (f)); nothing in the
  c64scpu app uses it.
- **P3 The REU is dead weight.** `c64_reu` (783 LUT, routed) is in the build, the app never switches it on, and it shares the DDR2 block
  `0x01000000-0x01FFFFFF` with the cartridge image. A SuperCPU has no REU (T182 D18).

Measured file of the origin: `Space_Harrier_scpu.crt`, 1,050,688 bytes, CRT hardware type 19 (Magic Desk), EXROM 0, GAME 1, 128 CHIP packets of
8 KiB at `$8000`, banks 0-127 (1 MiB, ROML only).

## §2 Scenarios

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P3 | The routed build has no `c64_reu` cell; 0 routing errors; WNS >= 0 (LUT 24,348, 183 over integration's 24,165 of 2026-12-13, accepted: see §5 "S1 and #331") | the c64scpu bitstream job's reports (`utilization_hier.rpt`, `timing.rpt`, `route_status.rpt`) | CI |
| S2 | P1 | The Library offers Run on a `.crt`; F5/F8 shows the slot "Cartridge" with Remove; Save cartridge writes a `.crt` | the core's desc / uicover units; menu simulator picture | `cores/c64scpu/app/tests`; Mac |
| S3 | P1 | Our own generated Normal 16K `.crt` (code in ROML, data in ROMH, CBM80) starts at 20 MHz and at 1 MHz | machine bench `run_crt.sh` (T182 S12, D6); board by hand | `cores/c64scpu/sim`; board |
| S4 | P1 | Magic Desk, 128 banks: a `$DE00` write switches the bank the next ROML read shows; Space Harrier SCPU runs | the bench with a generated Magic Desk image; `Space_Harrier_scpu.crt` on the board by hand | sim; board |
| S5 | P1 | An Ultimax / EasyFlash `.crt` behaves as on the original (the CMD ROM's boot never reads the cartridge's reset vector; the core restarts the 65816 at the hand-over, Part 8) | generated EasyFlash image; board by hand | board |
| S6 | P1 | EasyFlash write-back: a program/erase from the 65816 reaches the `.crt` on the stick; negative control: the same file without write-back stays unchanged | board by hand (flash = persistence: the negative control is required) | board |
| S7 | P1 | Remove: the port empties and the machine cold-starts to READY without the cartridge | board by hand | board |
| S8 | P2 | Regression: Load and run of a `.prg` (T217) still works with the cartridge library linked | board by hand | board |
| S9 | P1 | A physical cartridge in the C64U's port works behind the 65816 as in the C64 core (pass-through, T182 D6) | board by hand with a cartridge Alex has | board |

## §3 Decisions

- **D1 (Alex, 2026-12-14, T182 D18):** the REU leaves the c64scpu core; step 7 of T182 is the cartridge behind the 65816 and the app's Mount & Run.
- Carried over from T182 until Alex changes them: D6 (the pass-through port as in the C64 core), D13 (every cartridge type of `c64_cart_desc.h`,
  EasyFlash 3 and the flash write-back included), D14 (the cartridge blocks already in the build stay; no new VICE-modelled RTL).
- **D2-D6 (coordinator, 2026-12-15; Alex may overturn; from the read-only design pass, file:line in the session's draft):**
  - **D2:** no 65816 hold for the app's DMA: Mount & Run of programs is T217's (P2 corrected); D1's "Mount & Run" is met by it; S8 guards it.
  - **D3:** the REU leaves by dropping `TRX_REU=1` from the core's build (the `NO_REU` branch exists); S1 proves it.
  - **D4:** the physical port stays pass-through as in the C64 core (T182 D6 carried over); S9 proves it on the board.
  - **D5:** the cartridge code is the core's own app using the unchanged `c64cart` library of the pinned SDK (no SDK release, nothing for the
    D24 ledger); what the library calls and this core lacks (the op `c64.fx_io`) is the core lib's.
  - **D6:** a machine bench `run_crt.sh` (T182 S12) with our own generated images proves S3 and S4 before the board.
- **D7 (coordinator, 2026-12-15; Alex may overturn):** the two questions of part 2.
  - **The physical port:** the core lib gets the C64 core's "Auto" bus setup: the host block `u64_sys` tells whether a cartridge is in the
    port (`cart_detect`), then INTERNAL / EXTERNAL are written, in `c64.fx_io` and in the init hook. That is what D4 ("pass-through as in the C64
    core") needs; S9 proves it on the board.
  - **ROM_WR_EN** is set as trx64u sets it (writes reach a real cartridge's ROM), with the page-7 block in `gateware.toml` it needs: parity with
    the C64 core.

## §4 Out

- The REU (D1).

## §5 While building

### Part 1, D3: the REU leaves (2026-12-15, `pkg034-c64scpu`)

- **The build change.** `cores/c64scpu/mono/core.toml` `mono_env` loses `TRX_REU=1`; `build_mono.tcl:55` then keeps the define `NO_REU` of
  `core_sources.tcl:66`, and `c64_top_c64scpu.v` builds its `ifdef NO_REU` branch: REU registers read $FF, `reu_dma_active` 0, `reu_mem_valid` 0. With that
  `reu_cmd_valid` of `mono/top.v` is a constant 0, so its REU client (`reu_ddr_map`, the arbiter's first arm) has no live input. The sims
  (`sim/build_machine.sh:15`, every `run_*.sh`) and `rtl_check_sources.tcl:67` already built with `NO_REU`; nothing else in the core's descriptors named
  the REU (`desc.toml`, `gateware.toml`, `sdk.toml`: no row, no block).
- **rtl_check.** With the test's exact arguments (`tests/rtl_check/test_rtl_check.py`, the c64scpu row) on this tree:
  `rtl_check: 17 block(s), 76 properties agree with the RTL of .../host` (T308's SID block made the old expectation "16 block(s), 71" stale; the test now
  expects what the tool prints; part 2 changes it again).
- **Comments fixed in the same change:** `core.toml` (the variant line named the REU), `mono/top.v:311-316` (the DDR2 map named the REU as a user),
  `app/lib/c64scpu.cc:7` (REU and "no Run PRG entry": Load / Load + run exist since T217), T182 header (step 7 is T310 since D18) and T182 §5.9 7e (the
  REU settings are void).
- **S1:** pending: pipeline build (the c64scpu flat bitstream job of the coordinator's push; read `utilization_hier.rpt` for no `c64_reu_0`, LUT and
  slices below 24,165 / 7,978, `timing.rpt` WNS >= 0, `route_status.rpt` 0 errors).


### Part 2, D5 and D7: the cartridge in the core's app (2026-12-15, `pkg034-c64scpu`)

- **TOML B** (`cores/c64scpu/app/sdk.toml`): the library `c64cart` as in `coreapp/libs/shared.toml` (`tools/libtab.py samelib ... c64cart`: rc 0), in the
  needs of the library `c64scpu`; `u64_sys` joins `base_blocks` (its `cart_detect`, D7).
- **TOML A** (`gateware.toml`): block `c64cart` (module `c64u_io`, 0x101A4000, size 0x70, map `c64cart`) and block `slot` (module `c64u_sys`, 0x101A7000,
  property `ctrl`, field `rom_wr_en` b1; `c64u_sys.v` op_a 0x1C00, byte 3 commits the word). Its header no longer calls page 4 and page 7 undescribed.
  `tools/rtl_check.py check` with the arguments of `tests/rtl_check/test_rtl_check.py`: `rtl_check: 19 block(s), 91 properties agree with the RTL of
  .../host` (before: 17 / 76); the test expects that line.
- **The core's lib** (`app/lib/c64scpu.cc`): `bus_setup` (D7) writes SLOT_CTRL = ROM_WR_EN (bytes 0-3, byte 3 last) and, while no `.crt` runs, INTERNAL /
  EXTERNAL = 0 / 15 when `cart_detect & 3 != 3` (a cartridge in the C64U's port), else 15 / 0; `CoreIo::read32` reads the board block (a host that cannot:
  empty port). It runs in the init hook (machine held) and as `c64.fx_io` (the op `c64_cart.cc` calls after a remove). Operations `c64scpu.run_crt`,
  `c64scpu.remove_cart`, `c64scpu.save_cart` (`ctx_target_path` + `c64_cart_save`), states `c64scpu.cartridge`, `c64scpu.suggest.cart`; mount slots
  `Drive A` (the drive library) and `Cartridge` (`c64_cart_path` / `c64_cart_run` / `c64_cart_remove`); caps + `cartridge`; the `.crt` action
  `Run cartridge`, the task `Save cartridge`, the medium `Cartridge` (eject `c64scpu.remove_cart`, `eject_closes`), the setting `Save Changed Cartridge`
  (`Off`, `Ask`, `Auto`, default `Ask`, `writeback.mode`). `desc.toml` has the same rows. No file of `coreapp/` or `uicore/` changed; `check_d24.py` rc 0.
- **Units** (once, `CA_GROUP=c64scpu tests/coreapp/run.sh`; goldens `ids`, `keywalk`, `menu` written by `UPDATE_GOLDEN=1` first): `test_c64scpu: 431 checks,
  0 failed` (new: a Normal 8K `.crt` of our own runs, the state and slot 1 name it, `Save cartridge` writes our bytes back, Remove empties the port and
  holds / releases the machine; SLOT_CTRL 0x2; the bus 15 / 0 for an empty port, 0 / 15 with GAME low, 15 / 0 while the `.crt` runs and after its
  Reset, 0 / 15 after Remove), `descgen: 12796 fields compared ... 0 failed`, `uicover: 68 checks, 0 failed`, `tests/coreapp: 19 test programs passed`.
  `toml_a_gen: c64scpu: PASS`. Menu simulator, F1: the row `Cartridge  Empty - RETURN to mount` below `Drive 8:`.
- **S2:** passed (the units above). **S6, S7, S8, S9:** pending: board (Alex). **S3, S4:** part 3 (sim). **S5:** open, the board first (part 3).

### Part 3, D6: the machine bench `run_crt.sh` (2026-12-15, `pkg034-c64scpu-crt`)

- **The bench.** `cores/c64scpu/sim/run_crt.sh` (registered: `ci/sims.txt` `c64scpu_crt`, `ci/sims.deps`, `ci/sims.lane` large:c64scpu). The machine of
  `build_machine.sh` with the SuperCPU map (no `SCPU_FLATMAP`), plus `cart_fill_c64u.v`; `tb_c64scpu.v` adds the cartridge's DDR2 side as `layer2_c64scpu.v:434`
  builds it (cart_fill in ui_clk, `ROM_BASE_BLOCK` word 0x0800000 = byte 0x01000000, the cart_slot's fill clock = ui_clk, a second DDR2 model from 0x00E00000).
- **Loaded as the app loads it.** `tools/c64_cart_sim.cc` runs the unchanged library (`coreapp/cores/c64_cart.cc`, `c64_cart_run`) on the generated `.crt`
  against a recording CoreIo (CAPS 0xD0, XPORT_CAPS 0x03 as `c64u_io.v` answers) and hands the bench CART_TYPE, ROM_SEL, the 43 descriptor bytes, the flash
  registers (`mem/cart_regs.mem`) and every DDR2 byte the library wrote (`mem/cart_img.mem`). Library lines: Normal 16K `CART_TYPE 01|ROM_SEL 1|descriptor
  valid 1|FL_ENABLE 0|81920 DDR2 bytes`; Magic Desk `CART_TYPE 28|ROM_SEL 1|descriptor valid 1|FL_ENABLE 0|4259840 DDR2 bytes` (2 MiB image mirrored to 4 MiB
  plus the 64 KiB cartridge RAM).
- **Our own images.** `tools/gen_c64scpu_crt.py`: a synthetic SuperCPU ROM (boot map -> SRAM tail: $D07E, $D0B6, $D07F, then the KERNAL's "CBM80" test and
  JMP ($8000)); Normal 16K (CRT 0, EXROM 0 / GAME 0, program in ROML, data in ROMH); Magic Desk (CRT 19, 128 CHIPs of 8 KiB, 1,050,688 bytes). No third-party byte.
- **S3 (sim part):** `normal16k_20`: `58 of 58 stored bytes right; markers 0 at PHI2 cycle 949, 1 at 2187, 2 at 3192`, `the RAM loop of 25125 65816 cycles
  took 1238 PHI2 cycles (20 MHz: under a tenth)`, `PASS normal16k_20`; `normal16k_1`: `58 of 58`, `25125 65816 cycles took 25125 PHI2 cycles (1 MHz: within
  2 %)`, `PASS normal16k_1`. 59 requests served by cart_fill_c64u each. Board part: pending (Alex).
- **S4 (sim part):** `magicdesk_20`: `258 of 258 stored bytes right` (each bank's tag at $9F00 read right after its $DE00 write, a second line per bank,
  $80 to $DE00 -> $8000 reads the SRAM's $77), 258 requests, `PASS magicdesk_20`; `magicdesk_1`: `258 of 258`, `PASS magicdesk_1`; `PASS run_crt`
  (four cases, 15 s on the Mac). Space Harrier SCPU on the board: pending (Alex).
- **EasyFlash (S5 groundwork): not built.** The 65816's map (`scpu_cfgtab.txt`, from VICE) has the Ultimax class UM only with boot, dos and hw set (index
  0xF0-0xF7); with the boot map off an Ultimax cartridge's $8000-$9FFF reads R0 and $E000-$FFFF KT, so an EasyFlash (Ultimax at reset) would not see its
  reset vector. What "as on the original" is for S5 needs the board first.

### Part 4: the c64scpu sims on the final branch (2026-12-15, `pkg034-c64scpu`)

Each bench once, `nice -n 15`, one at a time, on the Mac (GHDL through a one-line `ghdl` shim that runs the `a8-ghdl` container on the worktree; `flock` a no-op shim); the scripts unmodified.
`tb_c64scpu.v` had a probe (`+WHOLD`, from T309) that read `smem.wbuf_ok`, which exists only without `SCPU_FLATMAP`: every `SCPU_FLATMAP` build (`run_base`, `run_emu`) failed at elaboration. Not part 3's change; the probe now reads `!(smem.fast && smem.wb_busy && smem.wr_sram0)`, the expression `wbuf_ok` is. Non-FLATMAP builds also carry the BA guard of T309 §5.

| bench | result |
|---|---|
| `run_base.sh` | `PASS+PASS boot`, `PASS run_base` |
| `run_emu.sh` | `PASS+PASS emu`, `PASS the 6510 reference takes the model's cycles in R1`, `PASS run_emu` |
| `run_speed.sh` | `PASS speed`, `PASS regs (S11)`, `PASS run_speed` |
| `run_irq.sh` | `PASS irq`, `PASS run_irq` |
| `run_map.sh` | `PASS s1`, `PASS s1_held`, `PASS s6`, `PASS run_map` |
| `run_mirror.sh` | `PASS mirror cycles`, `PASS+PASS+PASS mirror`, `PASS run_mirror` |
| `run_mdust.sh` | `PASS` for scroll, hud, hudx, stz, smc, stars, stars60; `PASS run_mdust` |
| `run_crt.sh` | `PASS normal16k_20`, `normal16k_1`, `magicdesk_20`, `magicdesk_1`, `PASS run_crt` |
| `run_sid.sh` | `PASS tb_sid`, `PASS run_sid` (T308) |
| `run_avout.sh` | `PASS run_avout` |
| `tests/rtl_check/test_rtl_check.py` | `rtl_check tests: PASS` |
| `run_irqmir.sh` | **FAIL** (rc 1), see below |
| `run_prgrun.sh`, `run_real.sh`, `run_realscpu.sh` | not run: they need real ROM files |

- **`run_irqmir.sh` FAIL.** Both programs (`simple`, `kernal`): `FAIL irqmir (cycles A0, cycles B0, irq A1, rule 1)`, e.g. `FAIL cycles A0: ... difference -28; first deviating pass: #1, ends at lev 1585, model 1584 (+1)` and `FAIL irq A1: vector pulls 130 against 47 underflows`. The bench is a T241 S2 diagnosis (its header: "not a regression bench") and is in no `ci/sims.txt` row. Later, against `integration` (T309 §5, "Regression found by run_irqmir"): `irq A1` was a fault of the probe, which counted a $FFFE read held by RDY once per PHI2 cycle. It is fixed: both programs give `ok irq A1` and `FAIL irqmir (cycles A0, cycles B0, rule 1)`, the FAILs of `integration`. Their numbers move because T309's `scpu_mem.v` starts phase 1 22 PHI2 cycles earlier.
- `run_sid.sh` is registered (`ci/sims.txt` `c64scpu_sid`, `ci/sims.deps`, `ci/sims.lane` large:c64scpu).

### Part 5: the lane's TOML A check (2026-12-15, `pkg034-c64scpu`, pipeline run 49578656396)

- The lane went red at `compare`: `toml_a_list: c64scpu: RED TOML A names slot.ctrl (0x101A7000-0x101A7003), the RTL does not decode it`.
  The block `slot` (D7) is decoded by `c64u_sys.v`, which has no offset constants (`UNCHECKED module c64u_sys`), and `cores/c64u` stays
  untouched. `tools/toml_a_list.py` said in its docstring that a block of such a module is not covered, but `compare` still marked its
  bytes red (the `unchecked` set was computed after `compare` and not used). Fix: `compare` takes the unchecked modules and does not mark
  their blocks' bytes red; the bytes still count as named for the other direction. `toml_a_list.py check --all` before and after: the only
  change is `c64scpu: RED 1` -> `c64scpu: PASS (173 TOML A bytes, 198 decoded bytes)`.

### Part 6: EasyFlash behind the 65816 (S5; 2026-12-15, `pkg034-c64scpu-ef`)

- **Board, 2026-12-15 (Alex, the same `c64scpu.cor` of run 49596433142):** an EasyFlash `.crt` "crashes" (translated; the same file runs on the C64 core);
  then: `wasteland_ef_v1.0.1.crt` and `Lykia.crt` do not start at all. The card's `Lykia.crt` is CRT type 86 (Protovision Megabyter, EXROM 0 / GAME 1),
  not an EasyFlash; `~/Downloads/lykiaptv.crt` (type 19, Magic Desk) is another file, and its sim run does not stand for the board's file (Part 7).
- **The bench.** `run_crt.sh` gets the cases `easyflash_20` and `easyflash_1`: `tools/gen_c64scpu_crt.py easyflash` writes a 64-bank EasyFlash of our own
  (CRT 32, EXROM 1 / GAME 0: Ultimax at reset; ROML tag `$9F00` = b, ROMH tag `$1E80` = b ^ $C0). Its reset code in ROMH bank 0 copies a trampoline into
  the cartridge RAM (`$DF00`) and a routine into the SRAM (`$0200`), reads 16 bytes of `$DF00` back, and jumps to `$DF00`; trampoline and routine each
  write every bank to `$DE00` and read ROML and ROMH right after; then `$07` to `$DE02` (16K: ROML, ROMH at `$A000`, the KERNAL at `$E000`), `$04` (off:
  the SRAM under ROML). Every store in Ultimax goes below `$1000`. 278 bytes are checked, markers 0 (reset code), 1 (trampoline), 2 (end).
- **The synthetic SuperCPU ROM now leaves the boot map as the CMD ROM does.** (Correction, Part 8: the `scpu64.rom` of these sims is VICE's open "SCPU64
  ROM V0.07", sha256 `1ca7732d7d61d1e6...`, not CMD's 1.40; CMD's 1.40 and 2.04 hand over with `JML $00FCE2` and read no `$FFFC`.) ROM 1.40 (`scpu64.rom`, read with `tools/dis65816` outside the repository):
  reset `$FC90` -> `JML $F880C1`; `$F880D7`-`$F880EF` copy the ROM's KERNAL into bank 1 (`MVN`, `$F8:2100` -> `$01:E000`); `$F880F7` `STA $D07E`,
  `$F880FA` `STA $D0B6` (boot map off), `$F8810B` `STA $D07F`; `$F88140` `LDA $FFFC`, `DEC`, `PHA`, `RTL`: it jumps through `$FFFC` of bank 0 as the map
  shows it then. The generator's ROM does the same with one KERNAL page (`$01:FF00`, its reset vector `$FF00` runs the "CBM80" test that the tail ran
  before) and `JMP ($FFFC)`. Normal 16K and Magic Desk start through that page: `PASS normal16k_20`, `normal16k_1`, `magicdesk_20`, `magicdesk_1` on the
  RTL of `pkg034-c64scpu` (0be14498a), stored bytes unchanged (`58 of 58`, `258 of 258`); the markers keep their intervals and move by +595 cycles
  (normal16k_20: 949 -> 1544), the time of the KERNAL copy.
- **Before the fix (0be14498a's RTL):** `FAIL easyflash_20: the bench failed; 5 of 278 stored bytes right; markers [0, 1, 2] not all there in order (the
  program did not run to its end)`, the same for `easyflash_1`; `FAIL run_crt`. With `+TRACE816`: the ROM's `JMP ($FFFC)` reads `c816|5922|00fffc|R|00`,
  `c816|5923|00fffd|R|ff` - the bank-1 KERNAL page (class KT), not the cartridge's ROMH vector `$E000`; the page's "CBM80" test reads `c816|5929|008008|R|00`
  (class R0: the SRAM, not ROML) and stores `c816|5941|002100|W|ee`. The cartridge's code never runs.
- **Cause.** `scpu_mem.v` looks its classes up in VICE's table (`scpu_cfgtab.txt`, `tools/scpu_cfgtab.py` from `scpu64meminit.c`). That table has the
  Ultimax class UM only in row 15 (boot, dos and hw all set: the RAMLink path); with the boot map off an Ultimax cartridge's `$E000-$FFFF` reads KT (bank 1)
  and `$8000-$9FFF` R0, and the CMD ROM's jump through `$FFFC` lands in the SuperCPU's KERNAL, which finds no "CBM80": BASIC starts with the VIC in
  Ultimax. Leads (a), (b), (d) hold in the code: `$DE00-$DFFF` is class IO (`d_rk = RK_BUS`, never the cache) for `$01` with I/O on; a bus cycle waits
  for the mirror queue (`arm_go` needs `!mir_busy`) and its enable waits for the bus, so `$DE00`/`$DE02` writes complete in program order before the next
  read; `$DF00` is read and fetched over the bus (the bench's trampoline runs from it).
- **Fix (a deviation from the oracle; Alex may overturn).** `scpu_mem.v` (`umx`, `cfg_idx`): with the boot map off and the cartridge in Ultimax (GAME
  pulled, EXROM not) the 65816 sees the map the C64's PLA shows the 6510: areas 1-5 and 9 take the UM row (`$1000-$CFFF`, `$E000-$FFFF`: reads and writes
  on the C64 bus, so ROML, ROMH and the flash writes reach the cartridge), areas 6-8 the I/O column whatever `$01` says, area 0 its own row (the SRAM).
  Without an Ultimax cartridge the index is unchanged. No file of `cores/c64u`, `cores/common` or `host/` changed.
- **After the fix:** `crt| 278 of 278 stored bytes right; markers 0 at PHI2 cycle 1240, 1 at PHI2 cycle 2922, 2 at PHI2 cycle 5316`, `PASS easyflash_20`;
  `278 of 278 ... markers 0 at 7281, 1 at 9343, 2 at 13498`, `PASS easyflash_1`; `PASS normal16k_20`, `normal16k_1`, `magicdesk_20`, `magicdesk_1`
  (same markers and bytes as before), `PASS run_crt`. Trace: `c816|5922|00fffc|R|00`, `c816|5923|00fffd|R|e0` (ROMH), then `00e000|R|78`.
  The other benches of the map, once, their happy path (controls not run, agent rule 4): `run_map.sh` `PASS s1`, `PASS s1_held`, `PASS s6`;
  `run_mirror.sh` `PASS mirror cycles`, `PASS+PASS+PASS mirror (RAM PASS, picture PASS, cycles PASS)`; `run_irq.sh` `PASS irq`.
- **A real EasyFlash, outside the repository (evidence only, nothing committed):** `wasteland_ef_v1.0.1.crt` through `tools/c64_cart_sim.cc` behind ROM
  1.40 and the C64 ROMs, 1200 ms at 20 MHz, after the fix: the ROM's vector read `c816|4497212|00fffc|R|00`, `c816|4497213|00fffd|R|ff` (ROMH bank 0:
  `$FF00`), `$87` to `$DE02` (`c816|4499036`), 4 `$DE00` writes, `$04` to `$DE02` (`c816|4710312`), `JMP $0810`; at the end the 65816 loops at `$08EB`
  (`LDA $2614 / BEQ`: the title waits for input, its raster IRQ at `$08FB`). Before the fix (300 ms) the ROM had not reached `$FFFC` yet; not rerun.
- **S5:** sim passed (above); board pending (Alex). **S6:** board pending; before this fix a write in Ultimax never reached the flash (R0: the SRAM).

### Part 7: Megabyter, the board's `Lykia.crt` behind the 65816 (S5; 2026-12-15, `pkg034-c64scpu-mb`)

- **The file (outside the repository, evidence only, nothing of it committed):** Alex's `Lykia.crt`, 1,050,688 bytes, sha256 `83039912c408b7dc...`:
  CRT type 86 (Protovision Megabyter, CART_TYPE `0x0F`), EXROM 0 / GAME 1, 128 CHIPs of 8 KiB at `$8000` (banks 0-127), bank 0 "CBM80" with its cold
  start at `$8009`.
- **How it ran:** `tools/c64_cart_sim.cc` starts it with the library (`cart|CART_TYPE 0f|ROM_SEL 1|descriptor valid 1|FL_ENABLE 1`) behind "ROM 1.40"
  (`scpu64.rom`; in fact VICE's SCPU64 ROM V0.07, Part 8; the board runs CMD's 2.04) and the C64 ROMs, in the machine of `build_machine.sh` with the SuperCPU map, `+TRACE816`, the frame picture with `+PIXDUMP`.
  Runs: 9 s and 30 s at 20 MHz on this branch's RTL (0dadf6a59); 9 s at 20 MHz and at 1 MHz on f3e35dff0's; 1.5 s at 20 MHz on 0be14498a's (the RTL of the
  board's `c64scpu.cor`, run 49596433142, branch at ec40c30ef: no file of `cores/` or `coreapp/` differs). The C64 as the reference: the same machine
  with the 6510 and the flat map (`C64SCPU_CPU6510 SCPU_FLATMAP`; the C64 KERNAL starts the cartridge), 9 s and 30 s.
- **What it does (20 MHz, this branch):** the SCPU ROM's jump through `$FFFC` reads the bank-1 KERNAL (`c816|4497212|00fffc|R|e2`,
  `c816|4497213|00fffd|R|fc`: `$FCE2`), whose "CBM80" test reads ROML (`c816|4497296|008004|R|c3`) and jumps to `$8009`
  (`c816|4497312|008009|R|78`). The cartridge reads its two save slots in banks `$7C` and `$7E` (`$DE00` = `$7C`, `$7E`; the version byte `$81` is
  below `$9A`: no flash update), copies its loader to `$0200-$03FF` and to `$9F00` (the RAM under ROML) and decrunches from banks 0, 1, `$0D` and `$0E`:
  36 `$DE00` writes, the last (`$00`) at `c816|5572155` (frame 47). `$DE02` is never written: mode 0 (8K) the whole run, the cartridge never in
  Ultimax. Every one of the 116,393 reads of `$8000-$9FFF` while ROML was mapped returned the byte of the CRT bank that `$DE00` had selected (a
  checker over the trace, outside the repository: `roml reads 116393 wrong 0`). The screen comes on at frame 93 (`$D011` = `$1B`), a raster-IRQ chain
  multiplexes the sprites (`$FFFE` rewritten in every IRQ), and the intro runs: a planet with three comets (frame 440); 30 s on this branch: the
  Protovision logo screen (the atom, "PROTOVISION" fading in, frame 1480), still 36 `$DE00` writes and no `$DE02` write; the 65816 waits for a
  raster line (`$1A33: CMP $D012 / BNE`).
- **1 MHz:** the same, slower: the last `$DE00` write at frame 110, the screen on at frame 156, the intro at frame 440.
- **Before and after:** 0be14498a (the board's RTL) and f3e35dff0 give the same 65816 trace, all 6,377,189 bus cycles of 1.5 s; f3e35dff0 and
  0dadf6a59 the same for all 12,739,495 bus cycles of 9 s (and the same frame 440). The EasyFlash fix (Part 6) and the review's BA hold touch only
  Ultimax, which Lykia never maps.
- **The C64 (6510 reference):** the same 36 `$DE00` writes in the same order (`$7C`, `$7E`, `$00`, `$01`, 7 x `$0D`, 24 x `$0E`, `$00`), no `$DE02`
  write, the screen on at frame 113, the same intro (frame 380) and the same logo screen (frame 1420, the fade one step further: the boot of the
  SCPU ROM puts the 65816 about 60 frames behind).
- **Result:** in the sim Lykia starts behind the 65816 as on the C64, at both speeds, on the board's RTL too. The board's "does not start at all" is
  not reproduced, and the sim shows no wrong access to point at in `cores/c64scpu`. No code change and no bench case (nothing fails to prove).
- **Not exercised:** Lykia's save (its routine at `$0F00`: `$03` to `$DE02`, Ultimax with flash write; unlock `$AA`/`$55` to `$8AAA`/`$8555`;
  program `$A0`, sector erase `$80`/`$30`; `$8000` polled for DQ7) needs a save in the game; with Part 6 its writes reach the flash responder.
- **S5 (Megabyter):** sim passed; board pending (Alex): `Lykia.crt` from the Library on the next `c64scpu.cor`, at 20 MHz and at 1 MHz: the intro
  (planet, comets) within about 3 s, the Protovision logo by about 30 s; a save in the game, reset, the save is there. If it still does not
  start: what the screen shows and what ran before it.

### Board and CI, 2026-12-15

- Board, 2026-12-15 (Alex, `c64scpu.cor` of run 49596433142, branch `pkg034-c64scpu` at ec40c30ef): Popel Premiere (`Popel_Premiere_1999_Cyberpunx.d81`, ROM 1.40 as `scpu64.rom`): translated, "runs well, much better. No sound stutter ... no flickers"; Space Harrier SCPU (`Space_Harrier_scpu.crt`, Magic Desk, 1 MB) from the Library: "it runs and nothing lags"; overall: "So SCPU is green and super for everything".
- S4 board: Space Harrier SCPU runs behind the 65816, nothing lags. S5 (EasyFlash), S6 (write-back with its negative control), S7, S8 and S9 (a
  cartridge in the port) were not run on the board.
- S1 (run 49596433142, `c64scpu_mono.utilization_hier.rpt`): no REU cell (0 lines naming `reu`); slices 7,897 (below 7,978); WNS 0.021 ns; LUT 24,348,
  above S1's 24,165 by 183: the same build carries T308's SID/CIA settings and this spec's cartridge path, the figure was integration's before both.
- **Pre-push review (2026-12-15), B1: Ultimax writes get the BA hold.** With the fix, writes of class UM (ROML/ROMH/flash in Ultimax) go to the C64
  bus for the first time; the BA hold (`wr_hold`) took only `$Dxxx`, so at 20 MHz a UM write armed in a badline or sprite-DMA cycle was dropped by the
  arbiter (`c64_bus_arbiter_c64scpu.v:531-540` selects the CPU half only with `vic_write_ab` low): a lost flash unlock or data byte. VICE stretches every
  UM store as an I/O store (`scpu64mem.c:1180-1262`, `scpu64cpu.c:193-203`). Fix: `io_wr` in `scpu_mem.v` takes `cls == C_UM` as well. Not benched (no
  bench writes ROML/ROMH in Ultimax during a badline); S6 on the board, with its negative control, proves it. `verilator --lint-only` clean.
- **What the deviation reaches beyond EasyFlash:** every cartridge mode with GAME low and EXROM high while the boot map is off: Megabyter /
  TwoMegabyter mode 3 and GMod2 mode 3 (flash writes), a freezer's Freeze (the NMI vector now comes from ROMH, not the SuperCPU's KERNAL), a physical
  cartridge in Ultimax (S9). `umx` ignores the DOS extension, so configs `0x50-0x57`, `0x70-0x77` take UM too; RAMLink's `0xF0-0xF7` and every
  non-Ultimax index are unchanged.
- **Not benched (review N1, N3):** a GAME change in the middle of a 65816 cycle (C64MegaCart mode 3 pulls GAME only during C64-bus writes to `$8000+`;
  `cls` is read every clock and arming waits on `mir_busy`, no corruption found in the code); `$01` other than 111 in Ultimax; badlines; the speed.
- **The app side is the board's too.** The sim starts the cartridge with the tree's `coreapp/cores/c64_cart.cc`; the board's core app builds against
  the pinned SDK 0.6.3 (`sdk.pin`, `source_commit=4bcf94c0`). `git diff 4bcf94c0 HEAD -- coreapp/cores/c64_cart.cc c64_cart_desc.h c64_cart.h` is empty,
  so library and descriptor are the same on both.

### S1 and #331 (2026-12-16, `n034-scpu`)

- **S1 (Alex, 2026-12-16, translated: "do it, build it, merge it", after the LUT breakdown):** the build stays at 24,348 LUT, 183 over integration's
  24,165 of 2026-12-13. The difference by block: REU -783, reDIP:SID +407 (T308: model, filter and SID 2 at run time), CIAs +117 (T308: model at run
  time), cartridge/flash +79 (this spec), VIC +371 with no VIC code change between the two builds (Vivado's placement; the VIC sources are equal). S1 is
  therefore: no REU cell, 0 routing errors, WNS >= 0. Run 49596433142: WNS +0.021 ns, slices 7,897, no REU cell. The row of §2 says so.
- **#331 (Space Harrier flicker), closed 2026-12-16 by Elrondo46 as solved:** the flicker is the game port's own; VICE shows the same (Elrondo46: "same
  flickering of Vice ... Closing as solved"). Not a defect of the core; nothing to build for it.
- Open on the board, Alex tests after the merge: S5 (EasyFlash, Lykia at 20 and 1 MHz), S6 (EasyFlash write-back and its negative control), S7 (remove),
  S8 (`.prg`), S9 (a physical cartridge).
- `n034-scpu`: `origin/integration` (e417306fa) merged into `pkg034-c64scpu` (1b5a564da) without a conflict; the merge touched no gateware or core file
  (`cores/` differs from the merge base only by an Amiga golden), so no c64scpu sim was re-run; the unit group `c64scpu` ran once: `PASS`, 12 units, rc 0.

### Part 8: the CMD ROM's hand-over, Ultimax at reset (S5; 2026-12-17, `scpu-cart-ultimax`)

- **Board, 2026-12-17 (Alex, package `a06e128b`, which has Part 6's fix):** translated, "None of my EasyFlash cartridges start. I think we do not start
  Ultimax correctly." `Lykia.crt` shows the Protovision intro, then the game does not start. Normal 16K: not clear. On the same board TRX64-Ultimate
  starts all of these cartridges.
- **The ROM.** The board's `c64scpu.cfg` names `scpu64-dos-2.06.bin`; its text says "SUPERCPU DOS 2.04" (sha256 `30314d1ce44a8d26...`, 128 KiB, the
  same bytes as `scpu-dos-2.04.bin`); the board's `scpu64.rom` (`6a13f11188990a5a...`) is CMD's 1.40. The `scpu64.rom` of Parts 6 and 7 (the Mac's ROM
  folder, `1ca7732d7d61d1e6...`, 64 KiB) is VICE's open "SCPU64 ROM V0.07", not CMD's 1.40: the sims ran a ROM the board does not have.
- **Cause (read with `tools/dis65816` outside the repository).** VICE's V0.07 ends its boot with `LDA $FFFC`, `DEC`, `PHA`, `RTL` (file `0x8140`): it
  reads the vector through the map, which Part 6's `umx` makes the cartridge's. CMD's ROMs do not: 2.04's reset `$FE00` -> `JMP $FC90` -> `JML $F800FC`
  -> `JML $F80118`; `$F8019C` `STA $D0B6` (boot map off), `$F8019F` `STA $D07F`, `$F801BF` `JML $00FCE2` (C64: `$D0B0` bit 6 set); the cold path
  (`$D20C` = 0) `$F801F4` `JML $001400`. 1.40: `$F801F2` `STA $D0B6`, `$F801F5` `LDA $D20C`, `BEQ`, `$F801FA` `JML $00FCE2` (no `$D07F` on this warm
  path); cold `$F80212` `STA $D07F`, `$F80218` `JML $001400`. `$00FCE2` with the boot map
  off is the KERNAL's reset routine; with an Ultimax cartridge the map from Part 6 shows ROMH there, so the 65816 runs the cartridge's bytes at `$FCE2`
  (not its entry point) and crashes. The 6510 reads `$FFFC` at reset and takes the cartridge's vector. In VICE's model an Ultimax cartridge does not
  start at all behind the SuperCPU (its table has UM only in the RAMLink rows `0xF0-0xF7`); the 65816 needs nothing here that the 6510 does not, the
  ROM's hand-over is the difference.
- **TRX64-Ultimate (read-only):** nothing to copy. Its trx64u core app takes the cartridge library of SDK 0.4.6 (`6e280710`); `git diff 6e280710 HEAD --
  coreapp/cores/c64_cart.cc` shows only write-back changes. Its `designs/c64_basic/cart_slot.v` is `cart_slot_c64u.v` but the `pk_mask` output, and the
  instances in `designs/c64_basic/c64_core.v` (lines 600-735) match `cores/c64scpu/c64_core_c64scpu.v` (lines 530-620). The difference is the CPU and its ROM.
- **Fix (`scpu_mem.v`, `cpu65816_c64scpu.v`).** The boot lasts from the reset to the first fetch of the program stream (VPA) in bank 0 with the boot map
  off (`ho`); until then the table holds as VICE has it (`umx` waits for `!ho`). That fetch is the warm path's `JML $00FCE2` or the cold path's
  `JML $001400` (`$D20C` = 0); both fire the same restart. At it, with GAME low and EXROM high, the 65816 alone gets its reset for 3 clocks (`restart_o`
  into `rst_q`), the map's registers stay, hwenable goes off (2.04 writes `$D07F` before both `JML`s; 1.40 only on its cold path, `$F80212`, so its warm
  path hands over with hwenable on). The fetch of the hand-over may complete; the CPU is reset before its next enable: `rs_go`, then `rs_hold` keep
  `age` at 0 (and clear the bus arming) until the restart is over, so `settled`, and with it the enable, comes two clocks after `rst_q` falls. The
  fetch reads the SRAM with both CMD ROMs (`scpu_cfgtab.v`, boot map off, Ultimax, port 111: `$FCE2` class KT with hwenable off, KS with it on; `$1400`
  class R0), so completing it changes nothing but the cache. The 65816's reset then reads `$FFFC` through the PLA's map: the cartridge's vector, as on
  the C64. Without an Ultimax cartridge at the hand-over nothing changes (`rs_go` stays 0). `SCPU_FLATMAP` has no restart. `ok` has no term of the
  restart (`ho_q`, `hou_q` registered keep `rs_go`, which clears `age` and the arming beside `core_ce`, short: the boot map changes at an enable, the next
  fetch settles two clocks later).
- **Bench.** `tools/gen_c64scpu_crt.py` now hands over as the CMD ROM does: reset `$8000` -> `JML $F88004` (on in the ROM's bank), the KERNAL page to
  `$01:FF00`, `$D07E`, `$D0B6`, `$D07F`, `JML $00FF00`; no read of `$FFFC`. `run_crt.sh`'s header said the ROM jumps through `$FFFC`; corrected.
- **Before the fix (integration `1147e265e`'s RTL, the new generator):** `PASS normal16k_20`, `normal16k_1`, `magicdesk_20`, `magicdesk_1`;
  `FAIL easyflash_20: the bench failed; 8 of 278 stored bytes right; markers [0, 1, 2] not all there in order (the program did not run to its end)`, the
  same for `easyflash_1`; `FAIL run_crt`.
- **After the fix:** `crt| 58 of 58 stored bytes right; markers 0 at PHI2 cycle 1039, 1 at PHI2 cycle 2276, 2 at PHI2 cycle 3284`, RAM loop 1237 PHI2
  cycles, `PASS normal16k_20`; `58 of 58 ... 4394, 29519, 31071`, loop 25125, `PASS normal16k_1`; `258 of 258 ... 1443, 2340, 2345`, `PASS magicdesk_20`;
  `258 of 258 ... 4893, 8610, 8634`, `PASS magicdesk_1`; `278 of 278 ... 738, 2422, 4833`, `PASS easyflash_20`; `278 of 278 ... 3959, 6021, 10169`,
  `PASS easyflash_1`; `PASS run_crt`. Normal 16K and Magic Desk give the same bytes and markers as before the fix. Trace (`+TRACE816`, easyflash_20):
  `c816|3357|00d07f|W|ff`, the `JML` `c816|3358|f8801f|R|5c` .. `c816|3361|f88022|R|00`, the reset `c816|3362|000000` .. `c816|3365|0001fe`,
  `c816|3366|00fffc|R|00`, `c816|3367|00fffd|R|e0` (ROMH), `c816|3369|00e000|R|78`. The machine was built with the VHDL netlists of an earlier build of
  the same VHDL (no file of `cores/c64scpu/cpu`, `vendor/icepi/6502n` or `iecdrv_via6522.vhd` differs since `0be14498a`); no other bench was run (without
  an Ultimax cartridge at the hand-over the logic is unchanged).
- **Review of `ac54e3cbf` (2026-12-17):** the review read the `core_ce` path at +0.086 ns of slack, 18 levels, ending in the LUT chain that makes `ok`
  (its reading; this branch had no Vivado run). `ok` is again `settled && rom_valid && !flushing && mem_ok && wbuf_ok && bus_go`; `rs_go` joins `rs_hold`
  in the clears of `age` (its always block now follows the declaration of `rs_go`) and of the bus arming; the hand-over's fetch may complete (Fix, above).
  The S1 control `SCPU_MUT_NOVALID` takes `cpu_restart` into `rst_q` as the real design does, so it differs from it only by ROM_VALID. Lint:
  `verilator --lint-only -Wall` of `cpu65816_c64scpu.v` with `scpu_mem.v`, `scpu_pport.v`, `scpu_cache.v`, `scpu_cfgtab.v` and the netlist `s816_cpu.v`
  (plain, `SCPU_MUT_NOVALID`, `SCPU_FLATMAP`): no `IMPLICIT`, no error. Verilator does not report a use before the declaration (a five-line control file
  passed it), so `iverilog -g2012 -Wimplicit` read the same files with the same defines: no output, rc 0 (on the control file: `Unable to bind
  wire/reg/memory 'later' ... Check for declaration after use`).
- **Run after the review** (`nice -n 15 cores/c64scpu/sim/run_crt.sh`, the machine rebuilt from this tree; through the `ghdl` shim the VHDL netlists
  `s816_cpu.v`, `proc_core.v`, `iecdrv_via6522.v` of the earlier build, valid because this change touches no VHDL and no VHDL file differs since
  `0be14498a`): `crt| 58 of 58 stored bytes right; markers 0 at PHI2 cycle 1039, 1 at PHI2 cycle 2276, 2 at PHI2 cycle 3284`, `crt| ok   the RAM loop
  of 25125 65816 cycles took 1237 PHI2 cycles (20 MHz: under a tenth)`, `PASS normal16k_20`; `58 of 58 ... 4394, 29519, 31071`, loop `25125 PHI2 cycles
  (1 MHz: within 2 %)`, `PASS normal16k_1`; `258 of 258 ... 1443, 2340, 2345`, `PASS magicdesk_20`; `258 of 258 ... 4893, 8610, 8634`, `PASS
  magicdesk_1`; `278 of 278 ... 738, 2422, 4833`, `PASS easyflash_20`; `278 of 278 ... 3959, 6021, 10169`, `PASS easyflash_1`; `PASS run_crt`, rc 0:
  every byte and marker as in the run before the review. `+TRACE816` of easyflash_20 on this build gives the same lines as above (`c816|3361|f88022|R|00`,
  then the reset `c816|3362|000000`): no completed read of `$00FF00`.
- **Not covered by the bench:** (a) the generator writes `$D07F` before its `JML`, so hwenable is already off at `rs_go` and the restart's own
  `hw <= 0` is not exercised; 1.40's warm path (hwenable on at its `JML $00FCE2`) is board-only. (b) The hand-over's fetch completes only when the enable
  falls in the clock of `rs_go` (a cache hit and the tick of that clock); the generator's KERNAL page (`$01:FF00`) is written (write-through, no allocate) and not read before the hand-over, so the fetch misses and
  the completed branch is not exercised (the trace above); that it is safe rests on the code: `age` stays 0 from `rs_go` until two clocks after `rst_q`
  falls. (c) The cold path's `JML $001400` is not in the generator.
- **Not explained:** Lykia (Megabyter, 8K mode at reset) does not use the restart; its start through the KERNAL's "CBM80" path is unchanged, and the
  hang after its intro on the board is not explained. Part 7 ran it behind VICE's ROM only; a run behind CMD's 2.04 with JiffyDOS is the next step there.
- **Lykia does not hold 0.3.4 (Alex, 2026-12-17, translated: "And forget Lykia."):** the release ships with Lykia's hang on the SuperCPU core
  as a known fault; the next step above (CMD's 2.04 with JiffyDOS) stays open after the release.
- **Open on the board (Alex):** S5: an EasyFlash (`wasteland_ef_v1.0.1.crt`) at 20 MHz and at 1 MHz with the board's 2.04 ROM; a cold start with the
  cartridge mounted (2.04's cold path, `JML $001400`, takes the same restart); Normal 16K; Lykia. S6 (write-back with its negative control). LUT and
  timing: the pipeline's build.
- **Board 2026-12-17 (Alex, integration package `3027f166`, translated: "SCPU - EF works well now with the turbo! Steel Ranger 2 detects it too,
  etc."):** S5's EasyFlash passes with the turbo, and the game detects the SuperCPU. Lykia is a Protovision Megabyter cartridge; Alex suspects a
  clash between the Megabyter and the SuperCPU (open, after 0.3.4). Not reported: the EasyFlash at 1 MHz, the cold start with the cartridge
  mounted, Normal 16K, S6-S9. Alex's release go: "As far as I'm concerned, ready for release."
- **Board 2026-12-17 morning, the cards (Alex, package `a06e128b`, before Part 8's fix; his notes are in Part 8's first line):** s_16k (S3): no result;
  s_lykia (S5): FAIL; s_wb (S6, a save in Lykia written back): FAIL, no note (the card's step saves in Lykia, which did not get into the game); s_wboff
  (S6's negative control), s_remove (S7, S8) and s_port (S9): "not tested". The evening round on `3027f166` (with Part 8) is the line above.
- **Release 0.3.4 (2026-12-17)** ships the cartridge path with Part 8. Its notes name *Lykia* (Megabyter) as a known fault (white screen after its intro)
  and list as not tested on the board: EasyFlash at 1 MHz, a cold start with a cartridge in the port, Normal 16K, the write-back, Remove, a real cartridge
  in the port. #331 was closed by its reporter on 2026-12-16.
