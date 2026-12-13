# T305 — Every core app and the host menu power-cycle and power off the board from F8 System and from a hotkey

**Status:** PROPOSED (2026-12-13, Alex, sprint refinement 0.3.3). Design decided (D1-D4); nothing built.
**Repo:** TRX64U-MultiCore — the SDK's core app base (`coreapp/src`, `app/sdkpkg`: F8 System rows, the hotkey list), the host menu (`host/app/lib/`: F8 rows,
hotkeys), every core app (rebuilt with the SDK).
**Issue:** [#327](https://github.com/Jondalar/TRX64U-MultiCore/issues/327) (0.3.3)
**Number:** T305 (registry: `TODO.md`).
**Origin:** issue #327 (OldMan2525, 2026-12-12): "The ability to quickly power-cycle and power-down from all core-app menus. Currently, either operation requires
holding down the power button for many long seconds." zdooder in the same issue: the host menu needs it too, to unlock the flash before an updater after a large core.
**Depends on:** T152 D11 (the power cycle through the ESP32: `host/app/lib/espreboot.h` `esp_power_cycle`, the core app's `u64.power_cycle`), T268 B7 (the
operation `machine.power_off`, REST `PUT /v1/machine:poweroff`), T207 (hotkeys are learned by pressing them), T212 (F8 System holds system actions).
**Milestone:** M3.

---

## §1 The problem

- **P1** A user who wants to restart or switch off the board holds the power button for many seconds; Gideon's firmware has both as menu items.
- **P2** The operations exist (power cycle through the ESP32, `machine.power_off`), but no menu row and no hotkey reaches them, neither in a core app nor in the host.
- **P3** Both end the running machine: a disk write in progress or an unsaved setting is lost if one key does it at once.

## §2 Scenarios

| # | Solves | Scenario | Proof |
|---|---|---|---|
| S1 | P2 | F8 System of every core app shows `Power cycle` and `Power off`; RETURN on one asks "<action>? RETURN = yes, ESC = no"; RETURN runs the operation, ESC returns to the row | core app unit (the rows, the question, the operation called once); ue2emu pictures with the `ux-review` skill (480p, 720p, 1080p) |
| S2 | P2 | The same two rows and the same question in the host menu's F8 | host unit; menu simulator and emulator pictures with `ux-review` |
| S3 | P2 | Both actions are rows of the hotkey list (core app and host), learned by pressing a key (T207), with no key by default; a learned key asks the same question | unit (a fresh hotkey list has no key for them; a learned key raises the question) |
| S4 | P1 | On the board: `Power cycle` restarts the board as the power button does; `Power off` switches it off | board step: Alex, from a core app and from the host |
| S5 | P3 | ESC, or any key other than RETURN, at the question runs nothing | unit |

## §3 Decisions

- **D1 (Alex, 2026-12-13: "Yes, that is good"):** both rows in F8 System, in every core app (the SDK's base, so every core gets them; no per-core code, T192 D24)
  and in the host menu.
- **D2 (same):** both ask before they act: "<action>? RETURN = yes, ESC = no".
- **D3 (same):** both are rows of the hotkey list, learned by pressing (T207), with no default key.
- **D4 (Alex, 2026-12-13, translated: "And yes, for that we rebuild the SDK and all cores once"):** the SDK change rebuilds every core app once; accepted.

## §4 Out

- A new way to switch the board off or restart it: the existing operations are used as they are.

## §5 While building
