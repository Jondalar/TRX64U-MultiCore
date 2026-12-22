# T348 — Long lists in the host: SHIFT jumps, and the selection never waits for a file

Status: PROPOSED 2026-12-22 (Alex). Issue #480. Part of 0.3.7. Built after T347 (the same files).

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
| S4 | P1 | USB keyboard: SHIFT with the key of `+` / `-` does the same as on the C64 keyboard; the bare keys page as before | unit |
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
