# T332 — Every Commodore core has the 1541, the 1571 and the 1581, from one drive in the gateware and one drive library in the app

**Status:** DONE (2026-12-22): built in all four cores, board passed for S3 and the start of each; S1, S2, S5 on the model only, S7 with the testers (Alex's decision, §5).
**Repo:** `trx64-mc/c128`, `c264`, `vc20`, `c64scpu` (T336) and `trx64-mc/sdk-foundation`. The gateware drive is the same files in each core's `cores/common/`. The app side lives in the drive library `app/lib/cbm1541/`. Each core
gets a few lines in its `desc.toml` and its `layer2_<id>.v`.
**Number:** T332.
**Origin:** Alex, 2026-12-20, on #449 ("C264: add 1571", a Lemon64 report: "I noticed that I could not mount D71 images"), translated: "didn't we want
to do the same for the floppy in every Commodore 8-bit core? So Gideon's drive logic + app library with 1541/71/81?" He asked for the spec, with #449
as the first case and the build after 0.3.6: "Yes, and if issues are missing -> create them, one per core". The goal was decided on 2026-11-19 in
T239 D10: "Things like 1541/71/81 benefit the other Commodore cores ... as a library with source. The VIC-20 then uses it to build its app."
**Depends on:** T284 (every core is a large core). The build starts after 0.3.6 (T331).
**Milestone:** M3.

---

## §1 The problem

Testers want a .d71 or a .d81 on every Commodore core, and they want to choose the drive model the way a real machine owner chooses a drive. What a
core offers today depends on which drive its gateware was given, not on what the machine could use. Read from the tree on 2026-12-20:

| Core | Gateware drive | Media | Drive model in the app |
|---|---|---|---|
| C128 | Gideon's `mm_drive` (1541/1571/1581), own copy `cores/c128/drive/` (`c128_drive_l2.vhd`, `mm_drive.vhd`, `drive_registers.vhd`) | d64 g64 d71 g71 d81 | 1571 when its ROM is there, else 1541 (`want_1541`, `c128.cc:1019`); cannot be chosen (#424) |
| C64 SCPU | Gideon's `mm_drive`, the copy in `cores/c64u/gideon/` (`c64u_drive_l2`) | d64 g64 d81 | 1541 and 1581 ROM rows (`c64scpu.put_drive_rom`, `c64scpu.put_drive_rom1581`); no 1571 |
| C264 | `cores/common/drive_l2.vhd` -> `drive_unit.vhd` -> Gideon's `c1541_drive`: a 1541 only | d64 g64 | 1541 only (#449) |
| VC-20 | the same `drive_l2` / `c1541_drive` | d64 g64 | 1541 only |

On the app side the drive library `app/lib/cbm1541/` already knows the three drives: `CbmDrive::type_name()`, `set_prefer_1541`, the WD177x of the
1581 (`d1541_wd.cc`), the .d71 geometry (`d64_geom.h`) and the 1541/1581 file system (`d1541_fs.cc`). The choice of ROM and model is per core:
`drive_rom_pick.h` exists three times (c128 119 lines, c64scpu 120, vc20 119), and the ROM rows and their operations carry the core's name
(`c128.put_drive_rom1571`, `c128.use_jiffy_1571`, `c64scpu.put_drive_rom1581`).

Parts:
- **P1 Gateware:** one shared drive wrapper around Gideon's `mm_drive` in `cores/common/`, used by C128, C64 SCPU, C264 and VC-20. The two private
  copies and the 1541-only `drive_l2`/`drive_unit` go.
- **P2 Area:** the 1581 adds a WD177x and a CIA, and the 1571 adds the drive's own RAM and ROM size. Measure what C264 and VC-20 gain in LUT, FF and
  BRAM, and check that they still route and meet timing.
- **P3 ROMs:** the 1541, 1571 and 1581 ROM rows (stock and JiffyDOS, VICE's names as T289 says) come from the library. Each core names in its
  `desc.toml` only which models it offers. The three `drive_rom_pick.h` copies go.
- **P4 Model choice:** one "Drive model" row from the library: Auto, 1541, 1571, 1581, so the user can choose (#424). What Auto picks: D3.
  A model without its ROM says what is missing.
- **P5 Media:** every core in scope mounts and creates d64, g64, d71, g71 and d81 for the models it offers (T122 creates blank images), and the
  library refuses an image the chosen model cannot read with a message that names the model to choose.
- **P6 Per core:** one issue per core (#424 C128, #449 C264, #451 VC-20, #452 C64 SCPU). A core is done when its own scenario passes on
  the board.

## §2 Scenarios

```gherkin
Scenario S1: C264 loads from a .d71 (#449)
  Given the C264 core with 1571.rom (a VICE name) in its folder, drive model Auto or 1571
  When  a .d71 is mounted on drive 8 and LOAD"$",8 runs
  Then  the directory of side 1 and side 2 lists, and a program from side 2 loads and runs
  # board step, Alex or a tester; first the emulator round of the core (tests/coreapp/emu/core_round.sh)

Scenario S2: VC-20 loads from a .d81
  Given the VC-20 core with 1581.rom in its folder, drive model 1581
  When  a .d81 is mounted and LOAD"$",8 runs
  Then  the 1581 directory lists and a program loads

Scenario S3: C128 lets the user choose the drive (#424)
  Given the C128 core with 1541, 1571 and 1581 ROMs in its folder
  When  the drive model is set to 1541 and the machine starts in C64 mode
  Then  the drive reports as a 1541 (the status line names it) and a C64 game that fails on the 1571 loads
  And   Auto in C128 mode gives the 1571, in C64 mode the 1541

Scenario S4: C64 SCPU loads from a .d71
  Given the C64 SCPU core with 1571.rom, drive model 1571
  When  a .d71 is mounted
  Then  both sides list and a program from side 2 loads

Scenario S5: a model without its ROM
  Given a core with no 1581 ROM in its folder
  When  the drive model is set to 1581
  Then  the row says which file is missing (with its VICE name) and the drive stays on the last model that has a ROM

Scenario S6: area (P2)
  Given the Vivado runs of C264 and VC-20 with the shared drive
  Then  both route with WNS >= 0, and the report lines (Slice LUTs, Block RAM Tile) against the last green run are in §5
```

## §3 Decisions

- D1 (Alex, 2026-12-20): one gateware drive (Gideon's `mm_drive`) and one app library for 1541/1571/1581 in every Commodore 8-bit core, as T239 D10
  said. One issue per core.
- D2 (Alex, 2026-12-20): the build waits until 0.3.6 is out.
- D3 (Alex, 2026-12-21, on Q1; translated): "Exactly. 1. The machine sets it at first, and otherwise the medium." Auto starts with the drive that belongs
  to the machine: the C128 in 128 mode the 1571, in C64 mode the 1541; C264, VC-20 and C64 SCPU the 1541. A mounted `.d71`/`.g71` moves Auto to the 1571, a
  `.d81` to the 1581, when its ROM is there; a missing ROM is named (S5). A fixed choice (1541, 1571, 1581) stays.

- D4 (Alex, 2026-12-21, translated: "Then just do that along with it, as proposed"): the RESET line of the IEC port. Read from the code: C128, C264, VC-20 and
  C64 SCPU pass ATN, CLK and DATA through to the port (the C128 SRQ too) and read RESET, but `top.v` ties `IEC_RESET_O` to 0, so a real drive never sees a reset
  of the machine. Each of the four cores drives it during a reset of the machine, as the original does.
  Scenario S7: with a real 1541 on the port, Reset in the menu makes the drive reset (its motor and LED start as at power-on). Board step.

## §4 Out

- The PET: its drives are IEEE-488 (2031, 4040, 8050), a different drive. It keeps its d64.
- `c64u` (Gideon's C64 core, his application) and `trx64u` / `trx64uk` (TRX64-Ultimate's): not built here.
- Real drives on the IEC port: T170.

## §5 Built

- 2026-12-21, trx64-mc/c128 `ad73c3e`: a first part of P4 (#424), the setting `Drive A model` = `Auto` | `1541` (app only; Auto is still the old rule).
  Open: Auto as D3, 1571 and 1581 as fixed choices, the shared gateware drive (P1) in C264 and VC-20. The cores are now in repositories of their own (T336),
  so the build goes there.
- 2026-12-22, P1: `cores/common/cbm_drive/` (Gideon's `mm_drive` with all three models, the C128's state; `cbm_drive_l2.vhd` with flat ports) replaces `drive_l2`/`drive_unit`
  in C264 and VC-20 and the private copies of C128 and C64 SCPU. The same bytes in all four repositories, with `PROVENANCE.md`. Bench `cores/c128/sim/run_drive1571.sh`: PASS (type
  register, side, 2 MHz, burst in and out).
- D4: `cores/common/iec_reset.v`. A reset of the machine pulls the port's RESET low for at least 10.5 ms. The built-in drive does not hear our own pull, so
  `Reset drive with C64` stays its own setting.
- P2, S6 (Vivado 2024.1 on the builder, 2026-12-22; before = the last green run of the same core):

  | Core | WNS before | WNS | Slice LUTs before | Slice LUTs | Block RAM Tile (unchanged) |
  |---|---|---|---|---|---|
  | C264 | 0.091 ns | 0.172 ns | 17,494 | 17,945 | 68.5 of 75 |
  | VC-20 | 0.275 ns | 0.079 ns | 17,358 | 17,821 | 44 of 75 |
  | C64 SCPU | 0.009 ns | 0.178 ns | 24,450 | 24,487 | 70 of 75 |
  | C128 | 0.361 ns | 0.197 ns | 26,843 | 26,860 | 73 of 75 |

- P3-P5, SDK 0.7.5 (foundation #21): `drive.set_model` and `CbmDrive::set_home` (D3), the row `Drive model` (Auto, 1541, 1571, 1581; it replaces the C128's `Drive A model`), the ROM
  rows of the 1571 and the 1581, `.d71`, `.g71` and `.d81` to mount, create and (GCR) save. A model changes only after the head has written its track.
- The C128 starts in 128 mode, so Auto is the 1571; the service sees C64 mode in the status register and makes it the 1541, a reset makes it the 1571 again. A `.d71` or `.d81` in the
  drive keeps its model over the change.
- Changed with D3: under the ROM set JiffyDOS with a JiffyDOS 1541 ROM only, a `.d71` was refused; now it brings the 1571 with its stock ROM.
- Not built, P3: `drive_rom_pick.h` stays three times (C128, C64 SCPU, VC-20: the pair of stock and JiffyDOS ROM); only the models without a JiffyDOS row use the library's rows.
  The C64 SCPU and the VC-20 have no JiffyDOS 1571 row, the VC-20 no JiffyDOS 1581 row either.
- Proof so far: the library's test `d1541_model` (81 checks) and the app tests of the four cores, S1, S3, S4, S5 against the model of the drive hardware. No board run, no ue2emu pictures
  of the new row.
- Board, 2026-12-22 (Alex): S3 passed on the C128 (Auto: 1571 in 128 mode, 1541 in C64 mode; the fixed choice stays). The C264, the VC-20 and the C64 SCPU run. S1, S2 and S5 were not
  tried with an image: "no disk, we leave it like that" (translated); S7 has no hardware here, testers are asked in #424. #424, #449, #451, #452 closed.
