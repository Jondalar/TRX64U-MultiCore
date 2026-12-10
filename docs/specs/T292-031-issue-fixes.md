# T292 — The small 0.3.1 issues are fixed: drive names follow the bus ID, P packages patches, the cores check reads every core, Atari CAR type 75 runs

**Status:** IN PROGRESS (2026-12-10: P1, P4 merged; P2, P3, D3 built). PROPOSED 2026-12-10, asked by Alex: "read the issues tagged 0.3.1, go through everything, what is missing so you can work
through them". D1, D2 decided; P3 and P4 need no decision.
**Repo:** TRX64U-MultiCore: the generic core app (P1), the host app (P2, P3), the atari800 core's app (P4).
**Number:** T292 (registry: the table in `TODO.md`).
**Origin:** issues #272 (P1), #292 (P2), #288 (P3), #259 (P4), all labelled 0.3.1. The other 0.3.1 issues have their own specs:
#285/#294 = T290 (D8), #278 = T170 F1, #217 = T279.1.
**Depends on:** T180 D2, D5 (the drive slot "Drive A"); T271 (the `.txp`); T148 (the core folder); T192 D24 (no per-core code).
**Milestone:** M2.

Open (one line, as in the TODO table): P1 P4 merged 12-10 (#296), S6 board pass; P2 P3 built (t292-host), D3 in PR #299

---

## §1 The problem

- **P1 Drive names (#272).** A Commodore core's mount options call its drive "Drive A:" (the `name` of the slot in
  `cores/{c128,c264,c64scpu,vc20}/app/desc.toml` and `CBM1541_MEDIA` in `coreapp/cores/cbm1541_desc.h:95`). A Commodore user knows the
  drive as 8. The drive's bus ID is the F5 setting "Drive Bus ID" (8-11), applied by `drive.set_bus_id` (`coreapp/cores/cbm1541.cc:251`,
  `set_bus_id(8 + n)` in Gideon's drive code), so the app always knows it. The internal slot name "Drive A" (`[mount] names`,
  `mount_notify_name`) is not shown and stays.
- **P2 P on a firmware file without a bitstream (#292).** P in the host file browser packages a `.ue2`/`.cfw` as a `.cor`
  (`BROWSE_CONVERT`, `host_core_rows.cc:674`). A file with only an application is a patch for a Gideon bitstream; it must become a
  `.txp` (T271). A `.txp` names the bitstreams it fits (`bits [{idcode, sha256}]`); an application-only file does not say which.
- **P3 Cores and ROMs stops early (#288).** `scan_medium` (`host/app/lib/coremaint.cc:370`) lists at most 64 entries of `<medium>/cores`
  (`list.list(cores, e, 64)`) and keeps at most `CM_CORES` 24 cores (`coremaint.h:14`). The cores folder holds a `.cor` and a folder per
  core: 22 cores of the package fill more than 64 entries, so the cores after the cut are not read and their files are offered for
  deletion as belonging to no core. Read from the code; the tester's count (20) is not reproduced yet.
- **P4 Atari CAR type 75 (#259).** Great Axe (`greataxe-v1.13-atarimax.car`, header type `0x4B` = 75, 1 MiB) is refused: "CAR type 75 is
  not one this core has". Type 75 is the Atarimax 1 MB flash cartridge, new version, which starts in bank 0. The gateware has the mode
  (`cart_mode_atarimax8n` = `"00010000"`, `cores/atari800/rtl/a8core/cart_logic.vhd:87`, bank switch at line 621, no start bank set);
  the app's table `types[]` (`cores/atari800/app/lib/atari_cart.cc:8`) has no row for 75. Other CAR types whose mode the gateware has
  may be missing from the table too (#259: "research if there are any other cart types").

## §2 Scenarios — what proves it is solved

| # | Part | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | A Commodore core with a drive shows "Drive 8" in its mount options; F5 "Drive Bus ID" 9 makes it "Drive 9" at once | emulator (ue2emu, VC-20 and C128 profiles), UX review |
| S2 | P1 | A core whose slot name has no setting in it (CPC "Drive A", Atari "D1") shows its name as before | emulator |
| S3 | P2 | P on a `.ue2`/`.cfw` with a bitstream packages a `.cor` as today | host unit test |
| S4 | P2 | P on an application-only `.ue2`/`.cfw` writes a `.txp` that the host then offers for the core it fits | host unit test, board once |
| S5 | P3 | Cores and ROMs with every core of the package on one medium reads them all and offers no file of a listed core for deletion | host unit test with a folder of 30 cores, board once |
| S6 | P4 | Great Axe (CAR type 75) starts on the atari800 core | board (Alex's eye or a screenshot) |
| S7 | P4 | Every CAR type whose mode the gateware has is in the table; a type the gateware lacks is refused with the message of today | app unit test |

## §3 Decision

- **D1 (Alex, 2026-12-10): a drive's shown name follows its bus ID (P1).** Asked whether the label follows the F5 "Drive Bus ID" (zdooder's
  proposal in #272) or is always "Drive 8"; Alex asked whether the core can tell what the drive is ("with the Commodore drives yes,
  because it is Gideon's application part, right?") - yes, the app holds the setting - then "ja bitte" (yes please). Generic, no
  per-core code (T192 D24): a slot's `name` in `desc.toml` may name a setting, `name = "Drive {Drive Bus ID}"`; the core app puts in the
  setting's current value and redraws when it changes. Earlier (Alex in #272, 2026-12-07): a number instead of a letter for the
  Commodore cores, the core app's TOML holds the name and its rule; the other cores keep what fits them.
- **D2 (Alex, 2026-12-10): a patch's bitstream is the core the person picks (P2).** Asked: (A) P lists the installed Commodore/Gideon
  cores, the person picks the one the patch changes, the `.txp` takes that core's bitstream (IDCODE and SHA-256), name and version
  prefilled from the file name; (B) the `.txp` lists every installed Commodore bitstream. Alex: "A passt" (A fits). Earlier (Alex in
  #292, 2026-12-10): "if file includes bitstream -> .cor; no bitstream -> .txp"; missing fields are asked.

- **D3 (Alex, 2026-12-10): the Library's status after a mount names the drive (P1).** Asked: "In the Library, the status after mounting says only
  'Mount Disk: <file>' and not which drive gets it. A) name the target: 'Mount to Drive 9: <file>', the name following the bus ID as on Home; B) leave
  it". Alex answered "A".

## §4 Out

Nothing decided yet.

## §5 Decisions taken while building

**P1 (#272), built 2026-12-10, branch t292-coreapp.** `coreapp/src/medialabel.h` (`media_label`, header only): a slot name with `{Setting key}` takes that setting's
current value text; no braces, an unclosed brace, an unknown key or a text setting leave the text as written (no crash). Used where the name is shown: the Home/media
row (`MenuCtl::row`), the drive page title, the eject toast, the mount status line, the mount hint, and the bug report's media lines (`corereport.cc`). The internal
slot name ("Drive A": `[mount] names`, `mount_notify_name`, state and REST keys) is untouched. The compiled descriptor of a slot (`CBM1541_MEDIA`, `cbm1541_desc.h`;
used by c264, c64scpu, vc20) and `c128.cc` carry the same name as the four `desc.toml` files: `Drive {Drive Bus ID}:` (the colon stays, as before). Not checked at
compile time: a `{key}` that no setting has is shown as written (a typo shows). Golden files moved: `menu_{c128,c264,c64scpu,vc20}.txt` (the row prints the template),
`keywalk_{c128,c264,c64scpu}.txt` (hashes of the walked rows; `ids_*.txt` unchanged). Also moved: the `.feature` files `t212_vc20`, `t212_c128`, `t170_c128_drive_chip`
(`move to "Drive 8:"`), the manual 11.1.16/11.4.3 row name.

**P4 (#259), built 2026-12-10.** The build reads `cores/atari800/gen/a8core/cart_logic.vhd` (`core_sources.tcl` globs `gen/`, "never the pristine rtl/ copy"); its
`cart_mode_*` constants equal those of `rtl/`. Mode source lines below are `gen/a8core/cart_logic.vhd`; CAR numbers, names and sizes from atari800's `DOC/cart.txt` and
`src/cartridge_info.h` (master, fetched 2026-12-10).

| CAR type | Name | KB | Mode | Gateware line |
|---|---|---|---|---|
| 75 | Atarimax 1 MB Flash (new) | 1024 | 0x10 atarimax8n | 88, bank switch 622 |
| 5 | DB 32 KB | 32 | 0x70 db_32 | 165, 580 |
| 15 | OSS one chip 16 KB (M091) | 16 | 0x04 oss_16k (its bank bits `a0 & !a3` are the M091 table) | 73, 604 |
| 18 | Bounty Bob Strikes Back 40 KB | 40 | 0x73 bounty_bob | 168, 828 |
| 53 | Low bank 8 KB (RD4 only, $8000) | 8 | 0x14 right_8k (RD4, no RD5, same electrical mapping) | 92, 736 |
| 61 | MegaMax 2 MB | 2048 | 0x22 megamax16 | 109, 631 |
| 68 | Atrax 128 KB (interleaved) | 128 | 0x42 atrax_int_128 | 152, 707 |
| 69 / 70 | aDawliah 32 / 64 KB | 32 / 64 | 0x48 / 0x49 dawli | 158-159, 566 |
| 76 | 16 KB Williams | 16 | 0x0F williams_16 | 86, 639 |
| 80 / 160 | JRC64 linear / interleaved | 64 | 0x4A / 0x4B | 160-161 |
| 83 | SIC+ 1024 KB | 1024 | 0x27 sic_1024 | 114 |
| 84 / 85 | Corina 1M+8K EEPROM / 512K+512K SRAM+8K EEPROM | 1032 / 520 | 0x72 / 0x71 corina_1024 / corina_512 | 166-167, 453 |
| 86-93 | XE Multicart 8 to 1024 KB | 8 .. 1024 | 0x68 .. 0x6F xemulti | 141-148 |
| 104-111 | J(atari)Cart 8 to 1024 KB | 8 .. 1024 | 0x18 .. 0x1F jatari | 97-104 |
| 112 | DCart 512 KB | 512 | 0x11 dcart | 89 |

Refused as before ("CAR type N is not one this core has"), no gateware mode: 4, 6, 7, 16, 19, 20, 71-74, 159 (5200 cartridges); 62, 65, 66 (The!Cart); 77 (MIO), 78
(Telelink II), 79 (Pronto), 81 (MDDOS), 82 (COS32); 94-102 (Ram-Cart); 103 (SiDiCar). Gateware modes with no CAR type of atari800: `sdx_side2` 0x4C, `sdx_u1mb` 0x4D.
Not in the table although in the gateware: the commented `oss_034M` (0x07).
Open point, not changed: whether the core backs the Corina 512 SRAM and the EEPROM writes is not proven here. The added rows are a name and size correspondence read from
the code; only type 75 is a requested board scenario (S6). The load of types 3, 45 and 85 and the type 3 mode are in the review fixes below.

**Review fixes (2026-12-10).** MiSTer's loader (`Main_MiSTer`, `support/atari8bit/atari800.cpp`, master): `cart_def` line 146 `{ 3, "OSS 2 Chip 034M", TC_MODE_OSS_043M, 16 }` and 182
`{ 45, ..., TC_MODE_OSS_043M, 16 }`; `atari800_open_cartridge_file` lines 657-689 loads types 3 and 45 as six 4 KB banks: file offsets 0, 8K, 4K, 12K for type 3 (0, 4K, 8K,
12K in file order for 45), then bank 4 = file 0 AND bank 2, bank 5 = (8K for type 3, 4K for 45) AND bank 2; lines 701-706 for type 85: the 8 KB behind the 512 KB are copied to
+1 MB and 512 KB to 1 MB is zeroed.
1. CAR 85: `a8_insert_cart` (`cores/atari800/app/lib/atari_media.cc:163-175`) reads the EEPROM from file offset 512K into +1M (`CART_CORINA_EEPROM_TO`, `atari_cart.h`) and zeroes
   512K to 1M; the gateware reads it at 1M (`cart_logic.vhd:457-463`). Test: `test_atari_media.cc:136-167` (sampled 512 KB, the EEPROM at 1M, zero above 512K).
2. CAR 3: mode 0x04 became 0x06 (`atari_cart.cc:9`), the banks are made by `cart_oss_banks` (`atari_cart.cc:73-87`), called from `a8_insert_cart` (`atari_media.cc:141-152`);
   type 45 (mode 0x06 already) takes the same path, which MiSTer does too (before, its banks 4 and 5 were never written). Test: same block, both types, all six banks.
3. `docs/manual/11-cores.md:98`: trx64u's Home reads `Drive A:` again (its descriptor is in TRX64-Ultimate).
4. `coreapp/src/menuctl.cc:770`: the comment example is now "Drive 8:".
5. `MenuCtl::drive_title()` / `fill_drive_title()` (`menuctl.cc:766-781`, `menuctl.h`): the open drive page's title is worked out from the slot name at every paint
   (`title()`, `tab_name()`). Test: `test_cbm1541.cc:2167-2178` (the title reads "Drive 8", then "Drive 9" after the bus ID changes with the page open).
6. Test: a text setting inside the braces stays as written (`test_cbm1541.cc:2155-2166`, "Drive {Slot Tag}:").
Units: `a8_media` "test_atari_media: 154 checks, 0 failed" PASS; `cbm1541` "cbm1541: 1560 checks, 0 failed" PASS; the c128 group PASS.

**Scenario rows.** S1: unit `cbm1541` (vc20 app, `CA_GROUP=vc20 CA_UNITS=cbm1541`, "cbm1541: 1556 checks, 0 failed", "test cbm1541: PASS"): Home row "Drive 8:", then
Drive Bus ID 9 gives "Drive 9:"; the pictures made while building were temporary, the UX review comes from the coordinator's emulator run. The unit `c128_keywalk`/`c128` pass. S2: same unit (plain names "Drive A", "D1", unknown key, open brace, cut buffer, no core)
(the Atari rows D1: .. D4: are plain names). S7: `a8_media` "test_atari_media: 143 checks, 0 failed" (Great Axe header, every added row, every refused
type). S6: needs coordinator: board.

**S6 on the board (2026-12-10, Alex).** `atari800.cor` of pipeline run 48578452716 (branch `t292-coreapp`, artifact `deliver-atari800`,
`host_key ff29cc74` = the board's host) written over `/SD/cores/atari800.cor` (sha256 `85f3b2b3cf486760...`, read back and compared);
`greataxe-v1.13-atarimax.car` (CAR type 75, 1,048,592 bytes) in `/SD/Atari800/`. Alex (translated): "ok, Great Axe looks good." S6 passes.

**UX review of P1 (2026-12-10, ux-specialist, images of run 48578452716 in ue2emu, 480p/720p/1080p): PASS.** VC-20 Home "Drive 8:", F5 Drive Bus ID 9
gives "Drive 9:" at once and 8 again "Drive 8:"; a 61-character `.d64` at bus 9 is cut in the middle at 480p with the label intact; the drive title
"Drive 9"; the eject toast "Drive 9: ejected"; C128 and C264 at bus 9 "Drive 9:"; S2: CPC "A:"/"B:" and Atari "D1:".."D4:" unchanged. Not rendered:
the SuperCPU (the installed ue2emu refuses `[round]` in `cores/c64scpu/app/ue2emu.toml`, an emulator version gap). Found, older than this change: the
library's mount foot "Mount Disk: <file>" did not name the drive (asked, built as D3 below).

**D3, built 2026-12-10.** `media_action_label()` (`coreapp/src/medialabel.h`) works out the label for the status that `MenuCtl::run_action_inner` sets after a file action:
the slot is the one whose `mount` or `replace` equals the action's label or is its prefix up to a space ("Mount Disk" for "Mount Disk Read Only"); with exactly one such
slot and its shown name (`media_label`, a trailing ':' dropped) not already in the label, the status reads "<label> to <shown name>: <file>". Otherwise as before: Atari
"Mount D1:", CPC "Mount A:", Amiga "Mount DF0" already hold the name; an action no slot takes ("Run Disk") is unchanged. No per-core code. Test `cbm1541` (vc20 app,
`test_cbm1541.cc`, block "T292 D3"): bus 8 "Mount Disk to Drive 8: t.d64", the Read Only variant, bus 9 "... Drive 9: ...", "Run Disk" unchanged, a slot "D1:" with "Mount D1:"
unchanged: "cbm1541: 1579 checks, 0 failed", "test cbm1541: PASS". Groups c128 (19 programs) and atari800 (40 programs) PASS. Manual 11.1.16 names the status.

**D3 review (2026-12-10).** The pre-push review found odd texts where a slot's name is a plain word: "Insert tape to Tape", "Run to Cartridge",
"Mount S7 unit 1 to S7.1" (CPC, PET, ZX, NES, SNES, Neo Geo, Coleco, Apple II). Fixed: the drive is named only when the slot's name follows a setting
(`{...}`, D1), which today are the Commodore drives; every other core's status stays as before. Unit `cbm1541` gained the tape and cartridge cases:
"cbm1541: 1581 checks, 0 failed", "test cbm1541: PASS".

