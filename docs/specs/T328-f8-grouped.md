# T328 — The host's F8 page is grouped: settings, pages and actions in sections instead of one list that grows at the bottom

**Status:** PROPOSED (2026-12-18, Alex).
**Repo:** TRX64U-MultiCore — the host app (`host/app/lib/host_core_rows.cc` `hc_set_kinds`, `hostdecl.cc` the `settings` items, the F8 view).
**Number:** T328.
**Origin:** Alex, 2026-12-18, while deciding T327 (translated): "a UI as a sub-item of F8 (we would have to reorganise that sensibly, at the
moment we slap everything on at the bottom and it slowly gets silly)". Asked whether the regrouping is part of T327 or a spec of its own:
"yes" (its own).
**Depends on:** nothing. T327's page "Flash Health & Maintenance" goes where this spec places it.
**Milestone:** M3.

---

## §1 The problem

F8 is one flat list, built in `hc_set_kinds` (`host_core_rows.cc`); every feature added its row to it, mostly at the bottom. Today, in this order:
Boot behaviour, Core program (T297 D16), Picture, Analogue out, A/V colour, Joystick in menus (T287 D1), Protect Flash from updates (only with
`HOSTAPP_FLASH_LOCK`, T152 D9), WiFi, FTP service, Inspect .cfw/.ue2 for ESP32, Cores and ROMs, Setup (T294 D6), Bug report, Power cycle,
Power off (T305 D1). That is 14 rows (15 with the lock) of three kinds mixed: values that change in place, rows that open a page, and actions.
T327 brings a page more (Flash Health & Maintenance).

- **P1 Kinds mixed.** Settings, pages and actions stand in one list (`ux-review` R10: settings, actions and information do not mix).
- **P2 No groups.** A list longer than one screen at 480p is not grouped in sections (`ux-review` R3).
- **P3 No place for the next row.** A new page or setting has no rule for where it goes, so it lands at the bottom (Alex, above).

## §2 Scenarios

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P1, P2 | F8 shows its rows in sections; each row is in the section of its kind and topic; the selection stays visible while it moves through all sections; `ux-review` PASS at 480p, 720p and 1080p. | menu simulator, ue2emu | by hand |
| S2 | P3 | T327's page "Flash Health & Maintenance" is reached from the section this spec gives it. | ue2emu | by hand |
| S3 | P1 | Every row keeps its declared id (`settings.<id>` in `hostdecl.cc`), so the REST interface and the feature files that use them still work. | `tests/hostapp/run.sh`, the host feature files | `tests/hostapp/run.sh` |

## §3 Decision

Open, for Alex, one at a time:
- **Q1** The sections and which row goes where.

## §4 Out

(nothing decided yet)

## §5 Decisions taken while building

(none yet)
