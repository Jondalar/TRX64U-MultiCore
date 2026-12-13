# T305 — Every core app and the host menu power-cycle and power off the board from F8 System and from a hotkey

**Status:** IN PROGRESS (2026-12-13): built on `t305-power-rows` (core app rows, operations and hotkeys; host F8 rows), review fixed; open: S4 board. Proposed 2026-12-13 (Alex, sprint refinement 0.3.3), D1-D5 decided.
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
| S3 | P2 | Both actions are rows of the core app's hotkey list, learned by pressing a key (T207), with no key by default; a learned key asks the same question (the host has no hotkeys, D5) | unit (a fresh hotkey list has no key for them; a learned key raises the question) |
| S4 | P1 | On the board: `Power cycle` restarts the board as the power button does; `Power off` switches it off | board step: Alex, from a core app and from the host |
| S5 | P3 | ESC, or any key other than RETURN, at the question runs nothing | unit |

## §3 Decisions

- **D1 (Alex, 2026-12-13: "Yes, that is good"):** both rows in F8 System, in every core app (the SDK's base, so every core gets them; no per-core code, T192 D24)
  and in the host menu.
- **D2 (same):** both ask before they act: "<action>? RETURN = yes, ESC = no".
- **D3 (same):** both are rows of the hotkey list, learned by pressing (T207), with no default key.
- **D4 (Alex, 2026-12-13, translated: "And yes, for that we rebuild the SDK and all cores once"):** the SDK change rebuilds every core app once; accepted.
- **D5 (Alex, 2026-12-13, translated: "Host without hotkeys"):** in the host both actions are only the F8 rows with their question; the host half of D3 is dropped.

## §4 Out

- A new way to switch the board off or restart it: the existing operations are used as they are.
- The host's hotkeys (D5): the host has no hotkey list, and none is built for these two actions.

## §5 While building

Open (one line, as in the TODO table): Built 12-13, review fixed; host without hotkeys (D5); open: S4 board

**2026-12-13, built on `t305-power-rows`.**

- **The operations (core app).** No core library of this repository registers `u64.power_cycle` or `machine.power_off`: only TRX64-Ultimate's trx64u library
  does (`u64.power_cycle`, `u64.power_off`, `machine.power_off`, its `lib_trx64u.cc`). A base registration of `machine.power_off` would refuse that library
  (`OpRegistry::add_op` refuses a second owner, `LibLoader` then refuses the library). The base therefore registers `board.power_cycle` and `board.power_off`
  (`coreapp/src/power.cc`): `media_writeback` (`WB_WHY_POWER`; a medium that cannot be written back fails the operation, the board stays on), then the
  ESP32 command through the function `run.cc` attaches (`power_attach(hw_esp32_rpc)`): 0x13 reboot, 0x0F power off, timeout 0 (no answer is waited for).
  These are the commands of the board service (`svc_board.h` `esp32_rpc`) and of trx64u's own operations; no new way to switch the board (§4).
  `POST /v1/ops/board.power_*` asks first (`uiapp.cc` `dest_refresh`).
- **F8 System (core app, S1).** `EK_POWER_CYCLE`, `EK_POWER_OFF` (appended to `EntryKind`, so the numbers of the goldens' other kinds stay) are fixed
  entries of the TW_SYSTEM tab after `Restart core` / `Return to host menu`, before the nodes a core anchors to `F8/expert/actions` (`menutree.cc`).
  `FixedDef::confirm` asks `Power cycle?` / `Power off?`; the core app shows every question with its standing hint `RETURN yes   <- no` (<- is the C64
  keyboard's ESC). ESC cancels, an F key leaves, every other key is ignored while the question stands (S5).
- **Hotkeys (core app, S3).** `Hotkey power cycle`, `Hotkey power off` (labels `Power cycle`, `Power off`, default `Off`) are rows of `coreapp/base_ui.toml`
  after `Picture mode`. They are not in the descriptor's record (section 5 unchanged): `HkMap::nsys` / `HkMap::sys`, bits `HK_SYS_BIT + s`
  (`hotkeys.h`). A learned key sets `CoreCtx::want_ask`; the run loop opens the menu (`run.cc`, as for `want_screen`); `MenuCtl::take_ask` selects the F8
  row and runs it as RETURN does: the same question. Found on the way: `hk_learn_value` matched an action with no key against a one-key modifier
  preset's empty second key (`key_say` on `HK_NONE`: a crash in `a8_hotkeys`); fixed with `ak != HK_NONE`, as `hk_value_refused` has it.
- **Host (S2).** `SK_POWER_CYCLE`, `SK_POWER_OFF` are the last rows of F8 (`host_core_rows.cc`, `hostdecl.cc`). RETURN or RIGHT asks with the note
  `Power cycle? RETURN = yes, ESC = no` (context `HCX_SET_ASK`, its own key map rows and foot); RETURN runs `esp_power_cycle` or the new `esp_power_off`
  (`espreboot.cc`: `wifi_detect`, then Gideon's `wifi_machine_off()`, CMD_MACHINE_OFF, the call of Gideon's U64 II updater, `update_common.h`); every other
  key ends the question with `Not done. Nothing was changed.` (S5). The F8 row pitch floor is 19 instead of 20 so 14 rows and the help fit at 480p.
- **The host's hotkey list (S3, host half): out (D5).** The host has no hotkey list: its key map is one fixed table (`host_core.cc` KEYMAP), with no
  learned keys, no modifier and no stored keys. Alex decided the host half of D3 out (D5, §4).
- **trx64u.** TRX64-Ultimate's `software/trx64u/base/menu.toml` has nodes `Power cycle` and `Power off` under `F8/expert/actions` (`u64.power_cycle`,
  `u64.power_off`, CTRL B / K). The pinned `trx64u.cor` is not changed; a trx64u built against this SDK shows the base's rows and its own (contract change,
  both sides).
- Goldens: every core's `menu_*`, `ids_*`, `keywalk_*` (two F8 rows), `tests/coreapp/golden/menu_test.txt`, `ops_amiga1200.txt`; the 21 copies of
  `test_desc.cc` take the two rows as the base's (`Power` was a forbidden word of the C64 machine).

| # | Evidence |
|---|---|
| S1 | `tests/coreapp/test_power.cc` (unit `power`): F8 Actions order, RETURN asks `Power cycle?`, ESC and other keys send nothing, RETURN sends 0x13 once (timeout 0), Power off 0x0F: `test_power: 80 checks, 0 failed`, `test power: PASS 4s`. Every core's F8 has both: the 20 `<core>_desc` units (`CHECK(pcy == 1 && poff == 1)`); with the `_hotkeys`, `_keywalk`, `_uicover` units 76 of 76 `PASS` (goldens rewritten once, UPDATE_GOLDEN). Menu simulator pictures (C128, A1200; 480p, 720p, 1080p): `scratchpad/t305/core-*-f8-power-cycle-*.png`, `core-*-ask-power-*-*.png`; ux-review pending |
| S2 | `tests/hostapp/render/render.cc` block "T305 S2, S5": `T305 host: power rows checked, fails so far 0`, `render bench: 2780 checks, 0 failed`; `test_hostcore: 1551 passed, 0 failed`, `test_hostapi: 2146 checks passed, 0 failed`. Pictures `scratchpad/t305/host-*.png` (480p, 720p, 1080p); ux-review pending |
| S3 | core app: `test_power` (fresh map: no key, rows `Off` on the Hotkeys page; F and O learned by pressing, kept in the .cfg; CTRL + F fires `HK_SYS_BIT`, the menu opens on the row with `Power cycle?`, ESC sends nothing, CTRL + O then RETURN sends 0x0F); pictures `scratchpad/t305/core-*-hotkeys-power-*.png`. Host: out (D5) |
| S4 | open: Alex at the board, from a core app and from the host |
| S5 | core app: `test_power` (ESC, `x`, DOWN, LEFT, SPACE, F1 at the question send nothing); host: render block (ESC, LEFT, a letter call nothing) |

**2026-12-13, review (coordinator, 2026-12-13, review): the findings of the code and UX review, each fixed or answered.**

- **Host foot during the question (bug).** `cm_update` (`hostui.cc`) and the page dump `dump_settings` (`host_core_rows.cc`) always took `HCF_SET`; the
  question's foot `HCF_SET_ASK` was dead and missing from `foot_all` (the overflow check). Both take `hc_foot(pw_ask ? HCF_SET_ASK : HCF_SET)` now, `foot_all`
  has it, and the key map has ESC as the named no (`K(HCX_SET_ASK, KEY_ESCAPE, SET_POWER_NO)` before the any-key row), so the foot reads
  `RETURN yes    ESC no`. Render block "T305 S2, S5": the screen's foot and the page dump's foot during the question.
- **Host F8 rows clipped at 480p.** With fourteen rows the pitch at 480p is 19 and the box was `pitch - 3` = 16, below montserrat_16's line of 18: the
  descenders of every row were cut. The floor is now the font's line height plus 1, and the box is `pitch - 1` where `pitch - 3` would be below the line
  (`build_settings`); 720p and 1080p keep pitch 23, box 20. The page stays flat (no "Power" group, coordinator decision). S9 block: every row's box is at
  least the line height, in every mode (`MODES 480p ... 0 with an object outside or cut`). Pictures: `scratchpad/t305/host-f8-power-cycle-{480p,720p,1080p}.png`.
- **Manual.** 11.1.4a written (the question, the module check, the media written back first, the board stays on when a medium cannot be written back, a
  core's own row of the same name). 8.1.4's figure caption reads 14 rows; 8.12.1 names the question's foot. `img/host-settings.png` is not made again here:
  the manual's pictures are emulator shots (T290 D10, commit 4cbe1f6ec), not menu simulator pictures, and the picture is older than this change (10 rows,
  before `Core program` and `Setup`). Open: shoot it again in the emulator.
- **trx64u would show both pairs.** Coordinator decision: a generic rule in the base. Every fixed row of the System tab (`Restart core`, `Return to host
  menu`, `Power cycle`, `Power off`, `WiFi`, `Bug report`, `Keys and help`, `Reset to host defaults`, the three status rows) is added through `add_fixed`
  (`menutree.cc`): it is left out where a node of the core's own tree has the same label in that tab (not on one of its pages; case does not matter). No core
  name in code (`check_d24`: ok). api.md 6.15.1a says the rule. No core of this repository has such a node: the 20 cores' `_desc` and `_keywalk` units pass
  with their goldens unchanged. `test_power`: a library node `Power cycle` at `F8/expert/actions` gives one row of that label (the node), no
  `EK_POWER_CYCLE`, the base's `Power off` and `Restart core` stay. The hotkey rows follow the same rule (coordinator, 2026-12-13, review, the wart of
  this item): one function decides it, `menu_fixed_stands` (`menutree.cc`, over `core_has_row`, which `add_fixed` uses too). Where the core's own row
  replaced a fixed row, `menu_build` drops the base's hotkey row of that action from the tree (`hk_sys_of`, `hk_sys_kind`), and `hk_map_of` gives the
  action no key, a stored one included, so no key opens the menu without the question. `test_power`: with the fixture, no `Hotkey power cycle` row, the
  `Hotkey power off` row kept, a stored F for Power cycle is no key, a stored O for Power off counts; a fresh core (nothing contributed) has both rows and
  both keys count.
- **The core app sent blind.** `hw_esp32_rpc` with timeout 0 returns 0 with no module there. `power_cmd` (`power.cc`) now asks CMD_IDENTIFY (0x02) with
  a wait of 2.5 s first, as `hw.cc`'s link report does (an answer of at least 9 bytes); no answer: nothing is written back or sent, the operation answers
  `OPE_FAILED` with `Power cycle not sent: the ESP32 control module did not answer`, shown in the status line. `test_power`: the module asked once before
  each command; with no module, RETURN RETURN sends nothing and the status line (bad) says so.
- **The core app's question screen.** The question is the shared confirmation of every destructive operation (`begin_confirm`, `MenuCtl::row` while
  `confirm_node_`, `footer_legend_keys`): the row's value `RETURN yes   <- no`, the status line `RETURN confirms, <- cancels` and the foot `RETURN  YES
  <-  NO`. Its layout and words are not changed here. It has no slot for a consequence line: the row's second line (`Nothing happens until you answer`) is
  not drawn by the list, and the status line's text is the shared hint that `begin_confirm` sets. So the two power questions get no consequence line; the
  consequence stands in the host's help text and the manual (11.1.4a). The triple key hint is a finding older than T305 (every confirmation of the core
  app), recorded here, not fixed. On the Hotkeys page the foot's `<- ->` means LEFT/RIGHT, on the question `<-` means the C64's ESC key (see the foot
  word below).
- **The foot's word for ESC (Alex, 2026-12-13, T307 D4, translated "<- everywhere").** Every core app foot names the back key `<-`; the host keeps
  `ESC`. That pass is its own branch after T305 and T299 merge, so T305 keeps the words as they are. Input for that pass: the Hotkeys page's foot
  `<- ->  CHANGE` uses `<-` for LEFT; with `<-` as the back key everywhere it has to say `LEFT/RIGHT` (or the like).
- **Hotkeys page `Off`.** Every hotkey row takes its values from the same list (`hotkey_keys`, `make_vals`: value 0 is `Off`), so an action with no key
  reads `Off` on every row; the power rows already match. No change.
- **Nits.** api.md 4.16.4.5 named `media.flush_for_core`; the code calls `media_writeback(WB_WHY_POWER)`: corrected, with the module check,
  `OPE_UNSUPPORTED` (no ESP32 function attached) and the REST answer. The blank line at the end of this file is gone. The SDK readme has "What is new
  since 0.6.3 (T305)" (no SDK_VERSION change: the release raises it once, T303). `test_power` (now linked with `uiapp.cc` and the service, its line moved
  after `SVC` in `tests/coreapp/run.sh`): `POST /v1/ops/board.power_cycle` and `board.power_off` through `rest_serve` with the UI service's real list
  answer 202 `"r":"asked"`, the screen asks `Power cycle?` / `Power off?`, nothing is sent and the module is not asked, ESC still sends nothing.

| Check | Report line |
|---|---|
| core app unit | `test_power: 109 checks, 0 failed`, `test power: PASS 5s`; with the hotkey rows' rule `test_power: 123 checks, 0 failed`, `test power: PASS 4s` |
| shared units (menutree) | `test desc: PASS 4s`, `test contrib: PASS 8s`, `test baserows: PASS 3s`, `test hotkeys: PASS 3s` |
| every core's menu | 20 cores, `<core>_desc` and `<core>_keywalk` (vc20, amiga1200: `_desc` only): 38 of 38 `PASS`, goldens unchanged; with the hotkey rows' rule `<core>_desc` and `<core>_hotkeys`: 40 of 40 `PASS`, and `test desc`, `test hotkeys`, `test baserows`, `test contrib`: `PASS` |
| host render bench | `T305 host: power rows checked, fails so far 0`, `MODES 480p canvas 640x480 at 0,0 size 640x480: 17 pages, 0 with an object outside or cut`, `render bench: 2782 checks, 0 failed` |
| host units | `test_hostcore: 1554 passed, 0 failed`, `test_hostapi: 2147 checks passed, 0 failed` |
| lint | `check_d24` exit 0, `gen_base_ui --check`: current, `check_todo: ok` |
| pictures | `scratchpad/t305/`: `host-f8-power-cycle-*`, `host-ask-power-{cycle,off}-*`, `core-{c128,amiga1200}-{f8-power-cycle,ask-power-cycle,ask-power-off,hotkeys-power}-*` (480p, 720p, 1080p) |

## §6 Open questions

- None of T305's own. The foot's word for ESC is decided (T307 D4, §5) and is built by its own pass.
