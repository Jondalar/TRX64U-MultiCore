# T307 — A pick screen opened from Home (Load config...) is drawn with its window: the selected row is always on the screen

**Status:** BUILT (2026-12-13) on branch `t307-pick-scroll`: render unit S1-S4 green in every HDMI mode; board step S5 open.
**Repo:** TRX64U-MultiCore — the generic core app (`coreapp/src/menuctl.cc`, `coreapp/src/ui.cc` draws by it), the Amiga 1200's render build (`cores/amiga1200/app/tests/render.h`).
**Number:** T307 (registry: the table in `TODO.md`).
**Issue:** [#307](https://github.com/Jondalar/TRX64U-MultiCore/issues/307) (0.3.3)
**Origin:** a tester on #307, after 0.3.2: "With 15 saved profiles, only the first 13 are visible on my HDMI monitor. The remote interface correctly reports that
Wing Commander (entry 15) is selected, but the actual screen still ends at Starglider 1 (entry 13)." Amiga 1200, F1 > Home > Load config. The issue was closed by
mistake with the 0.3.2 issues, no fix went in; reopened for 0.3.3 (2026-12-13).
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
  Then  the pick has CONFIGS_MAX = 16 rows and S1's and S2's checks hold
```

```gherkin
Scenario: S4 (P1) <- goes back to Home's panel
  Given the pick of S1 or S3
  When  LEFT (<-)
  Then  the pick is closed and Home's panel is the page again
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

The pictures of the list at its end (480p, 720p, 1080p; 15 and 40 configs) come from the same case (`png_out`, `t307-load-config-<mode>-<n>-end.png`) for the
ux-review. The menu simulator cannot show this page: its rig sets no `cfg_path`, so "Load config..." answers "This core has no folder, so no configs".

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
- **After the fix** the window draws every row in every mode: `T307 PICK 1080p 15 configs: 15 rows, the window draws 15 (canvas 960x540)`,
  `T307 PICK 480p 40 configs: 16 rows, the window draws 16 (canvas 640x480)`, the same for the other modes and counts. With `CONFIGS_MAX` = 16 the list path's room
  holds the whole pick in every mode, so this pick no longer scrolls at all; the walk still proves R1 and the paging at both ends.
- Unit: `coreapp render (amiga1200): 25064 checks, 0 failed`, `test render_coreapp_amiga1200: PASS 11s`.
