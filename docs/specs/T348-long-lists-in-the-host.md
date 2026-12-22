# T348 — Long lists in the host: SHIFT jumps, and the selection never waits for a file

Status: BUILT 2026-12-22 on branch t348-long-lists (S1-S7 by unit, no ue2emu run, S8 on the board: open). Proposed 2026-12-22 (Alex). Issue #480. Part of 0.3.7. Built after T347 (the same files).

## §1 Problem

- **P1** With 256 entries (T347) `+` / `-` pages 9 rows at a time: 28 pages from top to end.
- **P2** Moving through the file browser pauses at every file (#480). It is not the SHA-256: the page reads synchronously, per selected row, the package's head for the panel, whether the file is a
  backup for the foot, and the core's folder for its configs.

Alex, 2026-12-22, translated: "We can put 'jumps 4 pages', or whatever makes sense, on SHIFT+'+' and SHIFT+'-'." And: "No letter-based navigation please. The letters have a function in our UI, depending on the context."

## §2 Scenarios

| | Part | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | 256 entries in F1, C64 keyboard: SHIFT and `+` moves the selection 4 pages down, SHIFT and `-` 4 pages up, and stops at the last and the first row | unit; ue2emu |
| S2 | P1 | The same in F3, F5 and the lists of F8; a list shorter than 4 pages goes to its end | unit |
| S3 | P1 | F7: SHIFT and `+` / `-` moves the selection, never the entry; the order on the drive does not change | unit |
| S4 | the USB keyboard: the sink (`hostui.cc` `host_usb_report`) hands each report with its time to `hc_usb_report` (`host_core.cc`), which keeps the modifier and the SHIFT of the latest press with the press's own time (400 ms from the press, not from the UI task's ask), as the core menu does (`menuctl.cc` `sample_shift`). `on_key` takes the SHIFT only for a key that came from the USB keyboard's queue: `host_getch_nowait` / `host_getch` set `g_key_usb` when the key came out of `system_usb_keyboard.getch()` and is the key `hostapi_pop_key` returned; the C64 keyboard, the web page, REST and the snapshot keys never see it (`hc_input_key`). Every USB key takes the latch, so it is served to the press's own key only; a report with nothing held (also a keyboard that goes away: `usb_hid_remove_keyboard_source` submits one) clears the modifiers. A C64 `{` `}` jumps also while a USB SHIFT is held. `hc_jump_key` is `menu_volume_key`'s table for these five characters | `test_listpage`: C64 `{` `}`, USB `+` `-` `_` with SHIFT, the bare keys, `[` `]` with the USB SHIFT; a capital letter minutes ago then `+` / `-` of another source; the window from the press; the latch served once; the keyboard gone; SHIFT held and released. The sink and the `g_key_usb` flag are board code (S8) |
| S5 | P1 | In a core's menu SHIFT and `+` / `-` stays the volume | unit (unchanged) |
| S6 | P2 | F3, a folder of 80 cores: a key moves the selection with no file read before the row is drawn; the panel fills when the keys rest | unit (reads counted); ue2emu |
| S7 | P2 | Fast through the folder and back: the panel never shows another file's data; an action right after a move (A, S, U) uses the selected file | unit |
| S8 | P1, P2 | Board: the USB stick and the SD card with many cores | board (Alex) |

## §3 Decision

- **D1** Two actions of every host list, "4 pages down" and "4 pages up", beside the page actions. The keys: SHIFT and `+` / `-` by the physical key and SHIFT, as the core menu reads its volume keys (`menu_volume_key`), so the C64
  keyboard and a USB keyboard behave alike. No letter is used.
- **D2** The panel, the foot's backup state and the config count are read when the selection has rested, one step at a time, as the boot menu reads its rows; what was read is kept per file (path, size, date).
  Until then the panel shows the name and the size from the folder.

## §4 Out

- Navigation by letters (Alex, above).
- The core menu's lists: SHIFT and `+` / `-` is the volume there.

## §5 Built

2026-12-22, branch `t348-long-lists` (from `t347-menu-256`). Units: `tests/hostapp/test_listpage.cc` (174 checks) and the new `tests/hostapp/test_browse_read.cc` (130 checks), run once with `tools/dev.sh test` (rc 0).

| | Built | Proof |
|---|---|---|
| S1 | `hc_jump_key` / `hc_logical_key` (`host_core.cc`) make the codes `HC_KEY_JUMP_DOWN` / `HC_KEY_JUMP_UP` (`host_core.h`), the key map binds them in `HCX_LIST` (every list context), `hc_list_pages` pages `hc_page_n` = 4 times (`HC_JUMP_PAGES`); `hostui.cc` `on_key` hands every key through `hc_logical_key` | `test_listpage`: F1 with 256 entries, F3 with 300 files |
| S2 | the same intent in every page handler: F1/F7/F3 (`host_core_nav.cc`), F5 (`host_core_dl.cc`), F8 rows and WiFi (`flat_page`), Cores and ROMs lines (`host_core_cm.cc`), the config overlay and the picture modes (`host_core_ui.cc`), the wizard's ROM list (`host_core_wiz.cc`); a list shorter than 4 pages goes to its end | `test_listpage`: F1 with 20 entries, F8, WiFi, F3 pick; F5, Cores and ROMs, the overlay, the picture modes and the wizard go through the same `hc_list_pages` and are not run by a unit of their own |
| S3 | in F7 the jump is a page intent: no `ENTRY_MOVE_*`, so no `hc_entry_move`; the bare + / - still move an entry | `test_listpage`: the order and `hc_order_pending` unchanged after jumps |
| S4 | the USB keyboard: `usb_hid_set_keyboard_sink` (`hostui.cc` `host_usb_report`) keeps the modifier and the SHIFT of the latest press as the core menu does (`menuctl.cc` `sample_shift`); `hc_jump_key` is `menu_volume_key`'s table for these five characters | `test_listpage`: C64 `{` `}`, USB `+` `-` `_` with SHIFT, the bare keys, `[` `]` with the USB SHIFT; the sink itself is board code (S8) |
| S5 | nothing changed in `coreapp/` or `uicore/`: the core menu keeps `menu_volume_key` | `tests/coreapp/test_listpage.cc` unchanged |
| S6 | `host_core_brread.{h,cc}`: a move reads nothing (the panel and the foot ask `hc_brread_manifest` / `hc_brread_backup` (with the list generation) / `hc_brread_configs`, which never read); `hostui.cc` `browse_pass` calls `hc_browse_settle` when no key is near (`LAZY_QUIET_MS`), one step per pass: the entry (path, size, date), the head, the backup state, the config count; `host_core_rows.cc` panel, foot and `.txu` text | `test_browse_read`: 80 rows moved over with 0 reads, then one read per step |
| S7 | results are kept per file (6 slots, key path + size + date) and handed out only for the path asked; an action reads for itself (`hc_browse_probe` -> `hc_brread_need`, `hc_is_backup_cor`, `hc_is_full`) | `test_browse_read`: back and forth between two files, a new date, `need`, the data is the file's own name; a file replaced at the same path after the list was loaded again (the getters take the list generation and say not read until the file was looked at again; an unchanged path, size and date is not read twice); a failed read (`probe` false, `backup` -1: the open fails, an I/O error) is not kept, not retried while the row stands, retried when the row is selected again or the list loaded again; an action's own read of an unreadable file is handed out and not kept. The config count is the platform's cache (`hc_cfgov_peek`, per its own generation) and is listed once per selection |

The legend (`hc_foot_page`): `SHIFT +/- 4 pages` follows `+/- page` when `hc_foot_set_fit` (`hostui.cc` `foot_fits_line`, measured in the canvas that is up) says it fits the line the foot has; in 480p's two-line foot it must stay in the two lines. The F7 foot names no paging keys (T296 D3) and gets none.

The foot's height does not change when the data arrives: the frame (`app/view/trxview.cc`) gives the compact foot a fixed 40 px box and a label of two line heights (WRAP), the 960 x 540 foot one line (DOTS), whatever the text; only the wrap changes with the text (`HCF_BROWSE_PLAIN` -> `HCF_BROWSE` / `HCF_BR_BACKUP` / `HCF_BR_CFW`), inside those lines. `hostui_test_foot_overflow` measures every foot id against the two lines (compact) or the one, and `foot_fits_line` adds the jump legend per foot only where it still fits. Nothing to fix.

**Emulator (2026-12-22, `tools/dev.sh emu`, rc 0).** S1: SHIFT and `+` in the boot menu of 256 entries moves the window from 1-9 to 37-45 (picture `t347-256-jump.png`); the foot names the keys. S6 in the emulator: the panel fills after the move; the pause itself is for the board (S8).
