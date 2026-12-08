# T289 — Every Commodore core finds its ROMs under VICE's file names

**Status:** BUILDING (2026-12-08, Alex).
**Repo:** TRX64U-MultiCore: the ROM name lists of the core apps (`cores/<core>/app/desc.toml`, the `RomSpec` tables in
`cores/<core>/app/lib/*.cc`, the shared 1541 list `coreapp/cores/cbm1541_desc.h`), the host's ROM table
(`host/app/lib/romreq_table.inc`), the manual (`docs/manual/12-roms.md`).
**Number:** T289.
**Origin:** DDT in #251 (2026-12-07): with `1571.310654-05.bin`, `1571cr.318047-01.bin` and `1570.315090-01.bin` in
`/cores/c128/roms/`, the C128 kept drive 8 a 1541 (Home "C128 1541") and rfovdc2 loaded at 1541 speed. Alex, 2026-12-08
(translated): "So yes, still fix it [for 0.3.0]. RULE: we support VICE's ROM names, please. Always. Because that is what the
C= fans have and know."
**Depends on:** T170 (the 1571 ROM row), T258 (VICE's six C128 parts).
**Milestone:** M3.

---

## §1 The problem

- **Who:** a tester with a C128, VC-20, C16/Plus/4, PET or SuperCPU core and the ROM files he has, most often VICE's own `DRIVES/`,
  `C64/`, `C128/`, `VIC20/`, `PLUS4/`, `PET/`, `SCPU64/` folders.
- **What happens today:** a core takes a ROM only by one of the names in its list. The C128's 1571 row
  (`desc.toml:326`, `c128.cc:1074`) holds `dos1571-318047-02.bin` and `dos1571-310654-03.bin`; VICE names the file
  `dos1571-310654-05.bin` (VICE 3.7.1, 3.8, 3.10, folder `DRIVES/`). A VICE user's 1571 ROM is not found and drive 8 stays a 1541
  without a message. The same holds for VICE's 1541-II and 1581 ROMs in every core, and for VICE's SuperCPU ROM `scpu64`.

Parts:
- **P1** The 1571 ROM of the C128 under VICE's name (DDT's case).
- **P2** Every other ROM a Commodore core loads, under VICE's name where VICE ships the file.
- **P3** The rule stays: a new or changed ROM row of a Commodore core takes VICE's name.

## §2 Scenarios

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P1 | Given only `dos1571-310654-05.bin` (the stock 1571 ROM, 32 KiB) in `/SD/cores/c128/roms/` and ROM set Standard, when the C128 starts, then Home shows `C128  1571` and drive 8 loads with fast serial | board (Alex), the card's 1571 ROM under VICE's name | board session |
| S2 | P2 | For every ROM row of c128, c64scpu, c264, vc20 and pet whose part VICE ships, VICE's file name is in the row's names (desc.toml, the `RomSpec` table, the host table) | the existing unit tests of each core app, one assertion per VICE name | apptests |
| S3 | P3 | The rule is written where a session reads it before it adds a ROM row | `CLAUDE.md` § ROM names | review |

## §3 Decision

- **D1 (Alex, 2026-12-08):** every Commodore core accepts VICE's file name for each ROM it loads, always. The names VICE 3.10 ships
  (`share/vice/<machine>/`) are the reference. Other names already in a list stay.
- **D2:** the C128's 1571 row takes `dos1571-310654-05.bin` (VICE) and `1571.310654-05.bin` (DDT's file, #251).
  `dos1571-318047-02.bin` leaves the list: 318047 is the part number of the 1571CR ROM of the C128DCR, no `-02` of it exists.
- **D3:** VICE's 1541-II ROM `dos1541ii-251968-03.bin` joins every 1541 row, VICE's `dos1581-318045-02.bin` every 1581 row,
  VICE's `scpu64` the SuperCPU row.

## §4 Out

- VICE's `dos1571cr-318047-01.bin` (the C128DCR's internal drive) and `dos1570-315090-01.bin`: VICE runs them as drive types of
  their own (1571CR, 1570), which our 1571 does not model. Not accepted as the 1571 ROM until one is tried on the board.
- JiffyDOS ROMs: VICE ships none; their rows keep their names.
- Non-Commodore cores: VICE has no ROMs for them.

## §5 Build

- 2026-12-08: spec, rule in `CLAUDE.md`.
