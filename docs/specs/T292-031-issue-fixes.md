# T292 — The small 0.3.1 issues are fixed: drive names follow the bus ID, P packages patches, the cores check reads every core, Atari CAR type 75 runs

**Status:** PROPOSED (2026-12-10, asked by Alex: "read the issues tagged 0.3.1, go through everything, what is missing so you can work
through them"). D1, D2 decided; P3 and P4 need no decision.
**Repo:** TRX64U-MultiCore: the generic core app (P1), the host app (P2, P3), the atari800 core's app (P4).
**Number:** T292 (registry: the table in `TODO.md`).
**Origin:** issues #272 (P1), #292 (P2), #288 (P3), #259 (P4), all labelled 0.3.1. The other 0.3.1 issues have their own specs:
#285/#294 = T290 (D8), #278 = T170 F1, #217 = T279.1.
**Depends on:** T180 D2, D5 (the drive slot "Drive A"); T271 (the `.txp`); T148 (the core folder); T192 D24 (no per-core code).
**Milestone:** M2.

Open (one line, as in the TODO table): PROPOSED 12-10 (Alex, 0.3.1 issues): D1 D2 decided; nothing built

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

## §4 Out

Nothing decided yet.

## §5 Decisions taken while building

### P3 (#288) cause and fix
- **Cause (read from the code, not reproduced on a board).** `scan_medium` read `<medium>/cores` with `list.list(cores, e, 64)`
  (`coremaint.cc:373`, and the same 64 in `cm_scan`'s step count, `:418`) and `HostCm::list` capped it again at 64
  (`hostfs.cc:250`, `static HostDirEntry tmp[64]`). A core is a `.cor`, a folder and often a `.cfg`/icon, so 22 cores are well over 64
  entries; entries after the cut were never seen. The folder-of-a-core test (`has_cor`, `c.folder`) and the `.cfg` test run against that
  list, so a core whose `.cor` lay behind the cut had its folder and `.cfg` judged "belongs to no core" and offered for deletion. `CM_CORES`
  24 (`coremaint.h:14`) cut the core list the same way (22 cores fit, 24+ did not), the ROM and saves listings were cut at 64 too. The
  only sign was `rep->truncated`, which the page printed as a line but which did not stop the deletion offer.
- **Fix.** The cores folder is read into `CM_DIR` 256 entries, `CM_CORES` is 64, every other folder `CM_SUB` 64. Every listing goes through
  `lst()`: a buffer that comes back full sets `incomplete`, so does a core list over `CM_CORES`. An incomplete scan marks no entry
  deletable (`ndelete` 0) and the page says "A folder was too large to read to its end: nothing is offered for deletion." `HostCm::list`
  allocates its temporary buffer for the caller's `max` (heap, freed at once) instead of a static 64. The page's line buffer is 320 lines
  (64 cores, 80 orphans, dups), a line that does not fit sets `truncated` (it was dropped silently).
- **RAM.** Static: `le0`/`le2` 23,040 against `le[3][64]` 13,824 = +9,216 B; `CmReport` 27,080 -> 37,160 = +10,080 B (`g_rep` in
  `host_core_cm.cc`); page lines 200 -> 320 x 113 B = +13,560 B; the static `tmp[64]` of `HostCm::list` (5,120 B) is gone, a transient
  20,480 B heap block during a 256-entry listing replaces it. Net static about +27.7 KB.
- **Proof.** `tests/hostapp/test_coremaint.cc`, S5 block: 30 cores with folder, `.cfg` and icon (150 entries): 30 cores read, only the junk
  file after them is offered; a cores folder of 256+ files: `incomplete`, `ndelete` 0. Run by hand: `test_coremaint: 0 failed`.
