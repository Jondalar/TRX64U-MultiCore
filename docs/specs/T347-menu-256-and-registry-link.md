# T347 — The boot menu holds 256 cores in a file of its own, and F5 knows a registry core that came another way

**Status:** IN PROGRESS (2026-12-22).
**Repo:** TRX64U-MultiCore: the host app (`host/app/lib`, `coreapp/src/bootcfg.*`) and the registry app (`apps/registry`). No gateware, no core. The website part is done (D8).
**Number:** T347.
**Origin:** discussion 439 (quadflyer8, OldMan2525: the menu is full at 32), Alex there, 2026-12-22: "the length of the list should be 256 as a limit"; issue #479. Alex, 2026-12-22 (translated),
on the ZIP of trx64.org: "If one clicks that together there, F5 should recognise that this core is from the registry", and: "Whoever goes back to an older host version, it is his own fault."
**Depends on:** T223 (32 entries), T229 (the row cache), T290 (boot.state), T239.4.2 (F5 Download, the source record).
**Milestone:** M3.

---

## §1 The problem

The host keeps two things in `/Flash/boot.cfg`: settings (`direct=`, `default=`, `video=`) and one `core=` line per menu entry. Every core reads the same file for one field, the analogue output, with a buffer for
32 entries (`picture.cc read_host_av`, `BOOT_TEXT_MAX`). A longer file does not load there, and the core takes RGB although the person chose S-Video. So the limit cannot just be raised.

- **P1 The list:** up to 256 entries, and the file the cores read stays small.
- **P2 The move:** an existing menu is taken over once, also after a power cut in the middle, and the list the installer writes is still taken.
- **P3 Speed:** start, moving through the menu and editing do not get slower with a long list. Today every step of a move in F7 writes the whole file to the flash.
- **P4 Everything that holds the list:** the row cache, the menu picture, the web page, the config overlay, the registry app (it gets the list as a structure from the host), the flash check.
- **P5 The link to the registry:** `<medium>/cores/<id>/<id>.source` says where a core came from. A core that came by ZIP, package or FTP has none; F5 shows "no source" until the person presses I.

## §2 Scenarios

| # | Solves | Scenario | Test |
|---|---|---|---|
| S1 | P1 | 256 entries are added, stored, read back; the 257th is refused with "Menu full (256/256)" | unit `hostcore` |
| S2 | P1 | With 256 entries `boot.cfg` holds no `core=` line, is under 200 bytes, and `bootcfg_text_av` of it returns S-Video when S-Video is set | unit `hostcore` |
| S3 | P2 | Start with a `boot.cfg` of 0.3.6 (32 entries, a default, a default config): the menu, its order, the default and the configs are the same; `menu.cfg` holds the list, `boot.cfg` none | unit `hostcore` |
| S4 | P2 | A cut after each single write of the move: the next start has the whole list (control: with the two writes swapped the test finds the lost list) | unit `hostcore` |
| S5 | P2 | An installer writes a `boot.cfg` with `core=` lines beside an old `menu.cfg`: the installer's list is the menu | unit `hostcore` |
| S6 | P2 | `menu.cfg` cannot be read (the flash disk is late): the host waits and shows no empty menu, and writes nothing | unit `hostcore`, `directboot` |
| S7 | P3 | Moving an entry over 100 rows in F7 writes the file once, when the keys rest for a second or F7 is left; a start right after it uses the new order | unit `hostcore` with counted writes |
| S8 | P3 | The start with 256 entries opens no more core files than with 32 (the visible rows only) | unit `startcheck` / `hostcore` with counted opens |
| S9 | P4 | F1 and F7 with 256 entries: scrolling, the paging keys, the counter; F8 and the web page show all entries | render bench, ue2emu pictures (coordinator) |
| S10 | P4 | F5: an install with 40 entries adds the 41st line; a removal takes the right line | unit `regclient` |
| S11 | P5 | A core without a record whose size, version and SHA-256 are those of the index: F5 writes the record and shows "installed" | unit `regclient` |
| S12 | P5 | Same version, other bytes: it stays "no source", and the file is hashed once, not at every F5 | unit `regclient` with counted reads |
| S13 | P5 | The person moves, leaves or installs while a file is being compared: nothing is lost, no wrong record | unit `regclient` |
| S14 | P1, P5 | Board: the menu of the test board is taken over; more than 32 entries; a ZIP of trx64.org/mc unpacked onto the card shows its cores as installed in F5 | board (Alex) |

## §3 Decision

- **D1 `menu.cfg`.** `/Flash/trx/menu.cfg` (Alex, 2026-12-22: "Shouldn't that rather be Flash/trx/menu.cfg?", translated: the folder of the files that only the host uses, beside `boot.state`) holds `default=` and the `core=` lines, in the format they have today. `boot.cfg` keeps `direct=`, `video=` and `lib_attempt=`, and `default=-1`. `BOOT_MAX` is 256.
- **D2 The buffer of the cores stays 32 entries long.** `BOOT_TEXT_MAX` (read by the core app) becomes a constant of its own; the host's list buffer gets its own name. The SDK does not change.
- **D3 Which list counts:** `core=` lines in `boot.cfg` win over `menu.cfg`. They are there only when an installer, or an older host, wrote them. The host then writes `menu.cfg`, reads it back, and only then
  writes `boot.cfg` without them. So the installer stays as it is, and a cut leaves at least one complete list.
- **D4 No way back:** an older host shows an empty menu (Alex, see Origin). The release notes say it.
- **D5 Writing:** a change of the order is written when the keys have rested for a second, when F7 is left, and before a core starts. Adding, removing, renaming and the default are written at once.
- **D6 Memory:** the arrays per entry grow with `BOOT_MAX`; big ones (icons, texts) go to the heap or to the visible window where the host's memory needs it. The size check of the build is the limit.
- **D7 The registry app** gets the list by the host's ABI. Its version number moves, so a host refuses an old `registry.u2a` with its known message instead of reading a wrong structure.
- **D8 The website** writes the record for every core into the ZIP (`cores/<id>/<id>.source`; live since 2026-12-22, trex64.dev f17d1ef). The installer copies `.cor` files only; unpacked at the root of the
  medium the records are in the right place.
- **D9 F5 links by itself:** a core without a record whose id is in an index, with the same size and version, is hashed, one file at a time, in the idle time of F5. The same SHA-256: the record is written. The result
  is kept with the file's size and date, so a file is hashed once.

## §4 Out

- A core of an older version than the index's cannot be compared (the index names one version): it stays "no source"; I links it, as today.
- The pause while moving through a folder (#480): a spec of its own.
- Groups, folders or a search in the boot menu: Alex's wishes for the menu come separately.
- **No navigation by letters** (Alex, 2026-12-22, translated: "No letter-based navigation please. The letters have a function in our UI, depending on the context"): no jump to a first letter in any list, however long it is.

## §5 Built
