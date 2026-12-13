# T307 — A pick screen opened from Home (Load config...) is drawn with its window: the selected row is always on the screen

**Status:** BUILT (2026-12-13) on branch `t307-pick-scroll`: D1, D5, D6 built; S1-S4, S6 (every core's render build), S7 green; D4 runs as its own branch after
T305 and T299 (§5); board step S5 open.
**Repo:** TRX64U-MultiCore — the generic core app (`coreapp/src/menuctl.cc`, `coreapp/src/ui.cc` draws by it; `coreapp/src/configlist.h` the limit of D5, shared
with the host's `host/app/lib/host_core_cfgov.cc`), the render bench (`tests/coreapp/render/render.cc`, every core's render build) and the Amiga 1200's render build
(`cores/amiga1200/app/tests/render.h`).
**Number:** T307 (registry: the table in `TODO.md`).
**Issue:** [#307](https://github.com/Jondalar/TRX64U-MultiCore/issues/307) (0.3.3)
**Origin:** #307, reported by toby01019 on 2026-12-11 after 0.3.2: "With 15 saved profiles, only the first 13 are visible on my HDMI monitor. The remote interface
correctly reports that Wing Commander (entry 15) is selected, but the actual screen still ends at Starglider 1 (entry 13)." Amiga 1200, F1 > Home > Load config.
Closed by mistake with the 0.3.2 issues (no fix went in); reopened by Alex for 0.3.3 on 2026-12-13.
**Depends on:** T209 (one-line rows, the window of a list), T212 (Home is the session panel with its rows), T296 (+ and - page every list), T198 (configs).
**Milestone:** M3.

---

## §1 The problem

A person with more configs than Home's panel holds opens "Load config..." from Home and moves down: the selection goes on, the screen does not follow.
Read from the code (line numbers of integration `abc534664`):

- **P1 The pick screen of Home is drawn by Home's panel, without a window.** `MenuCtl::is_home()` (`coreapp/src/menuctl.cc:397`) returned `cur().home`, the
  open tab's flag, also while a pick screen covered the tab. `ui_menu_render_page` (`coreapp/src/ui.cc:1043`) therefore drew the pick of "Load config..."
  (`begin_set_load`, `menuctl.cc:2175`, title "Load config") with `ui_home` (`ui.cc:1150`): it lays every row, `for (int i = 0; i < n; i++)` (`ui.cc:1199`), into
  the session panel below the core chip, the session line, the video line and the machine line. There is no window: no `trx_window_h`, no `note_first`, no
  `set_page_rows`; the panel clips what lies below its edge. Measured (§5): the panel holds 12 whole rows at 1080p, 720p, 1024x768 and 1280x1024 (the 13th is cut:
  the tester's "ends at entry 13"), 14 at 576p, 10 at 480p, 17 at 800x600. `MenuCtl::selected()` (what REST and the remote UI read) moves to row 15 all the same.
  `ui.cc:874` also told the foot `note_paged(false)` ("Home has no list"), so the foot named no paging keys.
- **P2 + and - on that pick page by a row count the screen never set.** `pick_page_` (`menuctl.cc:2276`) pages by `page_rows_` (`menuctl.h:415`) from `win_first_`.
  Only the list paths set them (`ui.cc:390` `list_window`, `ui.cc:669` `listv_window`, `screens.cc:1862` and `1910`); for the pick of Home neither ran, so a page
  moved by the last value of another list (10 from the constructor, `menuctl.cc:67`), and `ui_home` ignored `page_first` anyway.
- **P3 More configs than the list holds.** `configs_list` keeps at most `CONFIGS_MAX` = 16 names (`coreapp/src/configlist.h:16`, T198 D11); a folder of 40 configs
  gives a pick of 16 rows. The pick has to be right for that length too.
- **P4 Home's own rows have no window either (D6).** `ui_home` lays every row of the Home tab (reset, drives, configs, the tasks) into the session panel; a Home
  with more rows than the panel holds cuts its last rows, and a selection there is not on the screen. Measured (§5): today every core's Home fits in 480p, 720p
  and 1080p; the A1200's and the Amiga's 11 rows fill the 480p panel to its border.

The other pick screens and lists of the core app were checked for the same cause: the Picture page (`pick_modes_`), the run-time lists (`pick_dyn_`: a `list` node
by `listv_window`, the rest by `list_window`), the search form (`pick_form_`), the file and folder picker, the configs opened from a Media tab and the sheet of a file's
actions (`chooser_`, `screens.cc` `lib_rows`) are each drawn by a list path that takes its window from the room it really has and tells `set_page_rows` the rows it
draws. Only a pick screen opened from a tab whose `home` flag is set went to `ui_home`: "Load config..." on Home, and a pick list of a task on Home, on every core
with a Home tab. The dialogs (`appdlg.cc:621`) and the search overlay (`find.h`) page with `listwin` over their own fixed rows.

## §2 Scenarios

The unit is the Amiga 1200's render build: `RENDER_CORE=amiga1200 tests/coreapp/render/run.sh <out>` (unit `render_coreapp_amiga1200`, step 9 of the core's lane),
case `t307_load_config` in `cores/amiga1200/app/tests/render.h`. It builds the board's descriptor (`board_desc`), the core folder of the hand-over's .cor
(`corefolder_cfg`), N config files in `configs/`, the start (`config_start`), the picture (`picture_start` in the mode), then F1, tab 1, the row "Load config...",
RETURN - the same functions and keys the board runs. It runs in all seven HDMI modes: 1080p, 720p, 576p, 480p, 800x600, 1024x768, 1280x1024.

```gherkin
Scenario: S1 (P1) the selected row of Home's Load config is always drawn
  Given an Amiga 1200 with 15 configs, the menu on F1 > Home, any HDMI mode
  When  RETURN on "Load config...", then DOWN to the last config, then UP back to the first
  Then  after every key the pick is drawn as a list with a window (title "Load config"), the selected row is one of the rows drawn,
        it lies whole inside the rows' room and inside every box that holds it, the rows drawn fit the room
  And   a list longer than its window says what is hidden ("... above/below") and the foot names the paging keys exactly then
```

```gherkin
Scenario: S2 (P2) + and - page by the rows the screen draws
  Given the pick of S1 at its first row
  When  + until the end, then - until the top
  Then  each page moves the window by exactly the rows it draws (clamped to the end), no row is skipped,
        + at the end selects the last config, - at the top the first, and S1's checks hold after every key
```

```gherkin
Scenario: S3 (P3) a folder with 40 configs
  Given an Amiga 1200 with 40 config files
  When  the walk of S1 and S2
  Then  the pick has 40 rows (CONFIGS_MAX = 64, D5), its window is shorter than the list in every mode, the position says what is hidden,
        the foot names "+/- PAGE", + pages to the end and - back, and S1's and S2's checks hold after every key
```

```gherkin
Scenario: S4 (P1) <- goes back to Home's panel
  Given the pick of S1 or S3
  When  LEFT (<-)
  Then  the pick is closed and Home's panel is the page again: no list is drawn, Home's rows are, the row "Load config..." is on the screen
```

```gherkin
Scenario: S6 (P4) Home's own rows keep the selected row on the screen, on every core with a Home tab
  Given any core of the build, the menu on F1 > Home, at 480p, 720p and 1080p, and on a canvas of 640 x 400 (a fixture 80 lines shorter than 480p, where a Home of
        more than six rows is longer than its panel)
  When  DOWN to the last row, then UP back to the first row that takes the focus
  Then  after every key the selected row is one of the rows drawn, whole inside their room in the session panel and inside every box that holds it, the rows drawn
        fit the room and are the model's rows of the window; a window shorter than the rows says what it hides right of the title, a window move writes the kept
        rows in place, and the foot names no paging (the bare + and - stay the volume on Home, T296)
```

```gherkin
Scenario: S7 (P3) a core keeps up to 64 configs, loading and saving
  Given a core folder with CONFIGS_MAX + 24 = 88 config files, and one that is saved full config by config
  When  the core app lists them (Load config..., the state config.count), the host's config overlay counts them, and a save asks for one more
  Then  both lists hold 64 (the rest is counted, not listed), the save of a 65th is refused and the refusal names 64, a save over an existing one is not one more
```

```gherkin
Scenario: S5 (P1) the tester's case on the board
  Given the Amiga 1200 core on the board, 15 configs in its folder, HDMI 1080p
  When  F1 > Home > Load config..., DOWN to entry 15
  Then  entry 15 is on the screen and selected; the REST state names the same entry
```

| # | Solves | Test | Where it runs |
|---|---|---|---|
| S1 | P1 | `t307_load_config` (`t307_frame` after every DOWN and UP), 15 configs, 7 modes | `render_coreapp_amiga1200` (amiga1200 lane) |
| S2 | P2 | `t307_load_config`, the + and - loops | `render_coreapp_amiga1200` |
| S3 | P3 | `t307_load_config`, 40 configs, 7 modes | `render_coreapp_amiga1200` |
| S4 | P1 | `t307_load_config`, the last check of each run | `render_coreapp_amiga1200` |
| S5 | P1 | by hand on the board: the real HDMI picture is what the tester saw | board session |
| S6 | P4 | `home_rules` (`home_state` after every DOWN and UP), every core with Home, 480p, 720p, 1080p and the 640 x 400 fixture | every render build (`render_coreapp`, `render_coreapp_<core>`) |
| S7 | P3 | `test_configs` (D11 and S15, `amiga_configs`) and `test_cfgov` (the cap) | `amiga_configs` (amiga lane), `test_cfgov` (hostapp) |

The case writes the pick at its end (480p, 720p, 1080p; 15 and 40 configs, `t307-load-config-<mode>-<n>-end.png`) and the shared Home walk (S6) Home with its last
row selected (`t307-home-<core>-<mode>-end.png`): regression output only. Review pictures come from ue2emu (the A1200 profile, configs in its core folder) after the
coordinator's RISC-V build. The menu simulator cannot show this page: its rig sets no `cfg_path`, so "Load config..." answers "This core has no folder, so no configs".

## §3 Decision

- **D1** `MenuCtl::is_home()` is false while a pick screen covers Home (`menuctl.cc:400`: `tb.home && !pick_`). `ui_menu_render_page` then draws the pick by the
  list path every other pick takes: `list_window` (`trx_window_h` over the room the rows really have below the title and above the status line), `note_first`,
  `set_page_rows(w.count)`, the position label, and `note_paged` from the same window, so the foot names + and - when the list is longer. One window function,
  the rows that are really drawn. Lost: a window inside `ui_home` (a second window code beside `list_window`, the thing ux-review's learning "a list that scrolls on
  its own bypasses listwin_fix" warns about); the same test in `ui.cc` only at its five `is_home()` calls (the method is the one place; `ui.cc` is its only caller).
- **D2** A busy page, the name prompt of "Save as config..." and a wizard on Home stay in Home's panel (one row each, T212); `is_home()` keeps them.
- **D3** The proof is a case of the Amiga 1200's own render build (§2), not a new unit or harness.
- **D4 (Alex, 2026-12-13, translated: "<- everywhere"; question from the UX reviews of T305 and T307):** every foot of the core app names the back key
  `<-`, the C64's left-arrow key that the core app takes as ESC: lists and pages too ("<- BACK" instead of "ESC BACK"), as picks and questions already do
  ("<- CANCEL", "RETURN yes  <- no"). One wording pass over every foot and key hint of the core app (SDK base, every core gets it; no core name in code). The host
  menu is not part of it.
- **D5 (Alex, 2026-12-13, translated: "Raise the limit"; the question named 64 as the example):** `CONFIGS_MAX` goes from 16 (T198 D11) to 64, for
  loading and saving alike; the save refusal names the new number. Every list that holds a core's configs (the core app's pick, the boot menu's config
  overlay of the host) takes the same limit. With 40 configs the pick is longer than its window in every mode, so the render case proves the scrolling.
- **D6 (Alex, 2026-12-13, translated: "Build it in T307"):** Home's own rows (reset, drives, configs, the tasks) get the same list window as every other
  list (one window function, `list_window`/`listwin_fix`); a test proves for every core with a Home tab at 480p, 720p and 1080p that the selection stays visible.

## §4 Out

- The host menu's feet (D4 is the core app's).

## §5 Decisions taken while building

- **Measured (render.log of the unit, 2026-12-13), before the fix** - the rows Home's panel holds below its session lines, where `ui_home` laid the pick's rows:
  `T307 HOME 1080p: rows from y 259, panel to y 501: a list there held 12 rows`; the same 12 at 720p, 1024x768, 1280x1024; `576p ... held 14 rows`;
  `480p: rows from y 235, panel to y 443: a list there held 10 rows`; `800x600 ... held 17 rows`.
  The pitch count is conservative: the last row needs no 1 px gap under it, so 11 rows fit the 480p panel (T212's own check, same log:
  `HOME 480p: 11 rows, last row "Load config..." y 425..442, panel y 104..443`).
- **D1, after the fix, with D5:** 15 configs fit the list path's room in every mode (`T307 PICK 1080p 15 configs: 15 rows, the window draws 15 (canvas 960x540)`);
  40 configs are longer than the window in every mode: `T307 PICK 1080p 40 configs: 40 rows, the window draws 19`, 720p, 1024x768 and 1280x1024 the same 19,
  `576p ... draws 20`, `480p ... draws 17`, `800x600 ... draws 23`; the pages: `T307 PAGE 1080p 40 configs: 2 pages forward to the end, 2 back to the top`
  (720p, 480p, 1024x768, 1280x1024 the same; 576p and 800x600 1 and 1).
- **D5 built:** `CONFIGS_MAX` 64 (`coreapp/src/configlist.h`). The host's config overlay holds a `ConfigList` of the same header (`HcCfgOv::l`,
  `host/app/lib/host_core_cfgov.h`), so one constant serves both; the save refusal is made from it (`mediamounts.cc` `config_save`: "A core has at most 64 configs
  - delete one first."). New beside it: `CONFIG_DIR_ENTRIES` = 2 x `CONFIGS_MAX` = 128, the entries one listing of `configs/` or `media/` reads, in both apps: the
  core app's listing had 128 already (`list_dir`), the host's had 64 (`g_ents[64]`), which cannot hold 64 configs and a save's `.bak`/`.tmp` beside them. Manual
  2 and 4 say 64; T198 D11 points here.
- **RAM of D5** (sizes from the native compiler, the same layout on RV32: no pointer in either struct): a `ConfigList` grows from 552 to 2,184 bytes (+1,632);
  `CmEntry` is 72 bytes.
  - Core app: `.bss` +1,632 (`s_cache`, `mediamounts.cc`); heap +1,584 per `MenuCtl` (`sets_` 16 x 33 -> 64 x 33 bytes: the core's menu, `run.cc:735`, and one more
    while an application's screens are open, `apphost.cc:318`); stack +1,632 during a save (`config_save`'s `ConfigList`, on the "Core ops" task of
    6 x 1,600 words = 38,400 bytes); the listing buffer stays 128 entries. Static growth 1,632 bytes, peak heap 3,168.
  - Host: `.bss` +12,768: five `ConfigList`s (`g_ov.l` and the static lists of `hc_cfgov_count`, `hc_cfgov_recount_step`, `hc_cfgov_exists`, `hc_cfgov_cycle`)
    +8,160, `g_ents` 64 -> 128 entries +4,608.
  - Not measured on the RISC-V images (no RISC-V build on this branch): the packer's region check (`tools/cor_pack.py` `app_heap`: image end + heap + stack reserve
    within the application region) runs in the coordinator's build.
- **D6 built** (`coreapp/src/ui.cc` of this branch): `list_window` takes the room of rows that stand elsewhere and a first row (`room_have`, `first_have`,
  :373-398); `home_rows_y` is the one geometry of Home's rows (where they start below the session lines, their room down to the panel's foot) and `home_window`
  is `list_window` over that room (:427-451); `ui_home` lays the window's rows and the position right of the title, as a list does (:1245-1327); the cheap path
  restyles two rows while the selection stays inside the window, the in-place path writes the kept rows again when the window moved (and, as before, when a job's
  text moved) (:973-1033); `ui_home_probe` is the bench's view of it (:661-707, `ui.h`). Home keeps `note_paged(false)`: the bare + and - stay the volume (T296).
  `menuctl.cc` is not touched by D5 or D6.
- **The room ends at the panel's inner foot; the last row may end on the border.** That is how Home's rows stood before the window (above); a gap above the border
  would have cut the 11th row of the A1200 and the Amiga at 480p, a row that was whole before.
- **Home's window starts from the first its tab keeps** (`MenuCtl::first_hint`, stored by `note_first` while Home is the page, not while a pick covers it), not
  from the list path's `g_first`: Home leaves the window state of the lists alone, and after <- from a pick Home comes back with the window it had.
- **Measured with D6:** in 480p, 720p and 1080p every core's Home holds all its rows (`T307 HOME <core> <mode>: n rows, the window draws n (first 0)`; the
  most: the A1200 and the Amiga, 11 rows, room 209 px at 480p = 11 rows exactly; Atari 800 XL 10, Apple IIe 9, PET 8). The window's moves therefore run on a
  fixture canvas of 640 x 400 (not an HDMI mode; the same code, the room from `trx_content_h`): `T307 HOME Amiga 1200 (AGA, 68020) 400-fixture: 11 rows, the
  window draws 6 (first 5), room 129 px, last selected 10, position "6-11 of 11 (5 above)"; 5 keys restyled, 5 written in place`; the A1200's render build checks
  that the walk cut a window (`render.h` `render_core_late`: `hw_cut >= 1`). The Port Diagnostics core's Home starts with seven lines that take no focus: on the
  fixture its window ends at row 1 after UP (the first row that takes the focus is row 7, two rows of margin above it, `trx_window_h`), so the walk checks that UP
  ends on that row with the window holding it, not that the window starts at row 0.
- **D4 is not built on this branch** (coordinator, 2026-12-13): the "<-" pass over every foot of the core app runs as a branch of its own after T305
  (`t305-power-rows`) and T299 (`t299-wizard-part2`) are merged, so the three branches do not conflict in the same feet and goldens. T307 is not done until it is.
- **Review of 2d9948d26, answered:** the A1200's pictures are drawn whole (`lv_obj_invalidate` before `png_out`, as `render.cc` does); with 40 configs S1's
  "above/below" and "+/- PAGE" and S2's pages run (checked, not assumed); S4 checks Home's panel after <-; the ux-review learning and §2 say where review
  pictures come from.

| # | Evidence |
|---|---|
| S1 | `render_coreapp_amiga1200` (Mac, 2026-12-13, render log): `coreapp render (amiga1200): 31686 checks, 0 failed`, `test render_coreapp_amiga1200: PASS 12s`; `t307_frame` after every DOWN and UP, 15 and 40 configs, 7 modes (`T307 PICK 1080p 15 configs: 15 rows, the window draws 15 (canvas 960x540)`); the foot names "+/- PAGE" exactly when the window is shorter (checked per key) |
| S2 | same run: `T307 PAGE 1080p 40 configs: 2 pages forward to the end, 2 back to the top` (720p, 480p, 1024x768, 1280x1024 the same; 576p, 800x600 1 and 1); each page moves the window by the rows it draws, + ends on the last config, - on the first |
| S3 | same run: `T307 PICK 480p 40 configs: 40 rows, the window draws 17 (canvas 640x480)`, 1080p 19, 576p 20, 800x600 23; the check "window shorter, position says below" holds in all 7 modes |
| S4 | same run: after <- `!ui_list_probe && ui_home_probe` and the label "Load config..." on the screen, in every run of the case (0 failed) |
| S5 | open: board session |
| S6 | every render build (Mac, 2026-12-13, `RENDER_CORE=all`): 21 of 21 `test render_coreapp*: PASS`, 0 FAIL lines; per build `T307 Home window: 1 cores with Home, ... 0 failed`; on the fixture 8 cores' windows were cut and moved (Amiga, A1200, Apple IIe, Atari 800 XL, C264, CPC, Port Diagnostics, PET), e.g. `T307 HOME Atari 800 XL 400-fixture: 10 rows, the window draws 6 (first 4) ... "5-10 of 10 (4 above)"; 5 keys restyled, 4 written in place` |
| S7 | `amiga_configs` (Mac, `CA_GROUP=amiga CA_UNITS=amiga_configs tests/coreapp/run.sh`): `D11: A core has at most 64 configs - delete one first.`, `S15: 88 files, list of 64, 2 directory reads for 50 state polls and 30 keys`, `test_configs: 264 checks, 0 failed`, `test amiga_configs: PASS 5s`; `test_cfgov` (built with `tests/hostapp/run.sh`'s command line): `test_cfgov: 57 checks, 0 failed` |
