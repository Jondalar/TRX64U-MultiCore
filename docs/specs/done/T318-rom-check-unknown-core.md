# T318 — The ROM check says "unknown core, can't check ROMs" for a core it knows nothing about, instead of OK

**Status:** DONE (2026-12-18): S1 and S3 (host units), S2 (menu simulator pictures), S4 (board 2026-12-17, card h_unknown PASS); shipped in release 0.3.4
(2026-12-17). Before: PROPOSED (2026-12-16, Alex, issue #378: his ok for the "unknown core" state); BUILT 2026-12-16 (n034-host), S4 pending the board.
**Repo:** TRX64U-MultiCore — the host's ROM check (`host/app/lib/coremaint.cc`, its two pages `host_core_cm.cc` and `host_core_wiz.cc`, the wizard texts in `wizard.cc`) and the SDK's wizard panel (`coreapp/src/wizpanel.*`, additive).
**Number:** T318 (registry: the table in `TODO.md`).
**Origin:** [#378](https://github.com/Jondalar/TRX64U-MultiCore/issues/378), split from [#377](https://github.com/Jondalar/TRX64U-MultiCore/issues/377) (second point): "ROMs check shows OK in green and 'This core needs no ROM file' for unknown cores which may actually require ROMs. Should mark them as '?' in yellow, and print message 'Unknown core, can't check ROMs' instead."
**Depends on:** nothing.
**Milestone:** M3.

---

## §1 The problem

The ROM check knows what a core needs from two sources: the core's own description record (its ROM rows), or the host's table of cores (`cm_reqs`, by the core's manifest name). A core with neither has `need = 0`, and `need = 0` is shown as "needs no ROM": a green `OK` in the update flow's ROM list, `no ROMs` in F8 > Cores and ROMs, the foot "This core needs no ROM file."

- P1: the check cannot tell "needs no ROM" from "I know nothing about this core". Both end in `need = 0`.
- P2: the F8 > Cores and ROMs page shows the unknown core's line as `no ROMs` (OK colour).
- P3: the update flow's ROM list shows a green `OK` and the foot "This core needs no ROM file.".
- P4: the texts that count ("No ROM file is missing.", "No core misses a ROM file now.") are true only for the cores that can be checked.

## §2 Scenarios

| # | Solves | Scenario | Test |
|---|---|---|---|
| S1 | P1 | A core with no description record whose name is not in the table is `known = false`; a core with a record, or whose name has table rows, is `known = true` (a name without a table row is unknown even if its core needs no ROM: the host cannot tell) | `tests/hostapp/test_coremaint.cc` ("T318 S1") |
| S2 | P2, P3 | F8 > Cores and ROMs shows `ROMs ?` and `unknown core, can't check ROMs` in the warning colour; the update flow's list shows a yellow `?` box and the foot "Unknown core, can't check ROMs." | menu simulator pictures, `scratchpad/n034/host/t318-*.png` |
| S3 | P4 | With an unknown core in the list the count says "No ROM file is missing (a core marked ? is not checked)." and the tour step adds "A core marked ? is not checked." | `tests/hostapp/test_wizard.cc` ("T318 S3") |
| S4 | P2, P3 | On the board with an .cor the table does not know | by hand: F8 > Cores and ROMs (Alex) |

## §3 Decision

- D1: `CmCore::known` and `CmRomCore::known` (`coremaint.h`): true when the description record states the ROM rows (even none) or `cm_reqs` has a row for the core's manifest name (a core that needs no ROM states that in its record); set where `need`/`have` are computed. A `.cor` whose name cannot be read is unknown.
- D2: the F8 page's line `ROMs ?` and `unknown core, can't check ROMs` in the warning colour; the update flow's list a yellow `?` box (`HCW_PIC_UNKNOWN`, the SDK panel's `WIZP_PIC_UNKNOWN` with `WizStyle::pic_warn`) and the foot "Unknown core, can't check ROMs."
- D3: the two count texts of the wizard say that a core marked `?` is not checked, only when one is in the list.

## §4 Out

- No way to teach the host a core's ROMs from outside: a core states its own rows in its description record (T294 D2); the table is for the cores that have none.

## §5 Decisions taken while building

- `WizStyle` and `WizPanel`'s pictogram enum live in `coreapp/src` (the SDK): the change is additive (one colour, one enum value); the host is the only user. It reaches a core app with the next SDK release.
- Alex, 2026-12-17 (translated), on the yellow `?`: "The core does define in its toml which ROMs it needs" - yes: every core of ours states its ROM rows in its description record and the check reads them from the `.cor`; trx64u/trx64uk are in the host's table. The `?` is only for a `.cor` with neither. Accepted.
- Evidence of S1-S3, the run of `tests/hostapp/run.sh` on `n034-host` (2026-12-16, before `4f22facfb`; the run T287 §5 names; its log
  `scratchpad/n034/host/hostapp.log`): S1 `T318 S1: mystery.cor and nes.cor (no record, no table row) unknown, apple2.cor known`, `test_coremaint: 0 failed`,
  `test test_coremaint: PASS`; S3 `T318 S3 ROM tour step 2, an unknown core: No core misses a ROM file now. A core marked ? is not checked.`,
  `test_wizard: PASS (0 failed)`. S2, menu simulator: `scratchpad/n034/host/t318-cores-roms-unknown.png` (F8 > Cores and ROMs: the line `SD mystery.cor`
  `ROMs ?` `unknown core, can't check ROMs` in the warning colour) and `t318-update-rom-unknown.png` (Update 2/3 - ROMs: a yellow `?` box at `Mystery Core`,
  the foot `Unknown core, can't check ROMs.`).
- S4: board 2026-12-17 (Alex, integration package `a06e128b`, card h_unknown: a `.cor` not built with our SDK in `/SD/cores/`, then F8 > Cores and ROMs):
  PASS. #378 closed 2026-12-18.
