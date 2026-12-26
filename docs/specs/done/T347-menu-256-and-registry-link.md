# T347 — The boot menu holds 256 cores in a file of its own, and F5 knows a registry core that came another way

**Status:** DONE (2026-12-22).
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
| S15 | P2 | A list write is cut after every single file operation, or the drive is full: the restart has the old or the new whole list, menu.cfg is never half; control: menu.cfg removed first / no read-back / menu.new ignored | unit `hostcore` (`menu_safe`), controls `ml_*` |
| S16 | P2 | A `core=` line of boot.cfg that gives no entry beside a 100-entry menu.cfg: menu.cfg is the menu, nothing is written; a boot.cfg that exists and cannot be read is waited for, no defaults | unit `hostcore` |
| S14 | P1, P5 | Board: the menu of the test board is taken over; more than 32 entries; a ZIP of trx64.org/mc unpacked onto the card shows its cores as installed in F5 | board (Alex) |

## §3 Decision

- **D1 `menu.cfg`.** `/Flash/trx/menu.cfg` (the folder of the files only the host uses, beside `boot.state`; Alex, 2026-12-22) holds `default=` and the `core=` lines, in the format they have today, and as its last line `end=<n>` (n = the number of `core=` lines): a file without it, or with another n, is cut short. It is replaced safely (D3). `boot.cfg` keeps `direct=`, `video=` and `lib_attempt=`, and `default=-1`. `BOOT_MAX` is 256.
- **D2 The buffer of the cores stays 32 entries long.** `BOOT_TEXT_MAX` (read by the core app) becomes a constant of its own; the host's list buffer gets its own name. The SDK does not change.
- **D3 Which list counts:** `core=` lines in `boot.cfg` that give at least one entry win over `menu.cfg` (the parse decides, not a text scan: a cut or broken line gives none). They are there only when an installer, or an older
  host, wrote them. The host keeps a `menu.cfg` that holds another list as `menu.bak` (one copy, a failed copy does not stop it), writes `menu.cfg`, reads it back, and only then writes `boot.cfg` without the lines.
  A `boot.cfg` that exists and cannot be read is waited for (never defaults), only a certainly absent one is gone. **Writing the list:** `menu.new` is written whole (with `end=`) and read back, `menu.cfg` is removed,
  `menu.new` is renamed to `menu.cfg`; a leftover `menu.new` is settled first (a whole one becomes the list when `menu.cfg` is missing or not whole). Loading takes `menu.cfg` when whole, else `menu.new` when whole,
  else the file with more entries (read, never written over; the first later write keeps it as `menu.bak`); a file that is there and cannot be read means wait.
- **D4 No way back:** an older host shows an empty menu (Alex, see Origin). The release notes say it.
- **D5 Writing:** a change of the order is written when the keys have rested for a second, when F7 is left, and before a core starts. Adding, removing, renaming and the default are written at once.
- **D6 Memory:** the arrays per entry grow with `BOOT_MAX`; big ones (icons, texts) go to the heap or to the visible window where the host's memory needs it. The size check of the build is the limit.
- **D7 The registry app** gets the list by the host's ABI. Its version number moves, so a host refuses an old `registry.u2a` with its known message instead of reading a wrong structure.
- **D8 The website** writes the record for every core into the ZIP (`cores/<id>/<id>.source`; live since 2026-12-22, trex64.dev f17d1ef). The installer copies `.cor` files only; unpacked at the root of the
  medium the records are in the right place.
- **D9 F5 links by itself:** a core without a record whose id is in an index, with the same size and version, is hashed, one file at a time, in the idle time of F5. The same SHA-256: the record is written. The result
  is kept with the file's size and date, so a file is hashed once.

## §4 Out

- A core of an older version than the index's cannot be compared (the index names one version): it stays "no source"; I links it, as today. (T363, 2026-12-25: the index now names the earlier files too, and F5 compares by size, then SHA-256; this line holds for a file no registry ever listed.)
- The pause while moving through a folder (#480): a spec of its own.
- Groups, folders or a search in the boot menu: Alex's wishes for the menu come separately.
- **No navigation by letters** (Alex, 2026-12-22, translated: "No letter-based navigation please. The letters have a function in our UI, depending on the context"): no jump to a first letter in any list, however long it is.

## §5 Built

Built 2026-12-22 on branch `t347-menu-256` (S14 and the pictures of S9 are the coordinator's).

- **Formats.** `bootcfg.h`: `BOOT_MAX` 256, `BOOT_CORE_MAX` 32, `BOOT_TEXT_MAX` (core application: 32 x 260 + 128, unchanged value) and `BOOT_LIST_TEXT_MAX` (host). `BootCfg` got `cap`; `bootcfg_init/parse(c, ..., cap)`. `libguard.cc` makes its BootCfg of 32 entries (`offsetof(e) + 32 x sizeof(BootEntry)`), `picture.cc` is unchanged. `bootcfg_format_settings` (boot.cfg: `default=-1`, no `core=`, about 80 bytes), `bootcfg_format_list` (`default=` and the lines), `bootcfg_parse_list`; `bootcfg_format` stays the whole text (the key of the menu picture, older readers).
- **Host core** (`host_core.cc`). `HcPlatform::list_load` (-1 cannot be read, -2 certainly absent) and `list_save` (folder made, written and read back); both null = one file as before (benches). `hc_cfg_try_load`: boot.cfg lines win; menu.cfg that exists and does not read: false, nothing written; boot.cfg gone and menu.cfg readable: loaded. The move (`migrate_write`): menu.cfg, then boot.cfg without the lines; a failure after the first write leaves the lines (they win next time); no room for menu.cfg and 32 entries or fewer: the old text in boot.cfg. A save before the first load writes only where menu.cfg is certainly absent. `hc_entry_move` is in memory (`hc_order_pending`); `hc_order_flush` / `hc_order_tick` (1 s, `HC_ORDER_REST_MS`); flush at `hc_nav_go` out of F7, at the start of `hc_start_sequence`, before a power cycle or power off (hostui, web). Add, remove, rename, default, config: one write of menu.cfg (and boot.cfg only when a setting or old lines need it).
- **Host app.** `core_list_load/save` (hostui.cc; the render bench keeps the one-file platform and flushes the order after every key), `directboot_cfg_absent`, menu digest in place of formatting 256 lines every 250 ms, icons from the heap (`icon_buf`), the menu picture key text and the web snapshot from the heap, `HOST_REPORT_MAX` = 32768 + 256 x 300, `WEB_PAGE_MAX`, the web output buffer is the larger of the two. `host_core.cc`: entry table (`Ent`, 1 KB each), text buffers and the read-back from the heap; `host_core_cfgov.cc` count cache from the heap. The row cache keeps `MR_MAX` 32 rows (the first 32 settled ones). The file browser refuses copy, move and delete of `/Flash/trx/menu.cfg` too; the compaction carries it (test_flashhealth).
- **F5 link** (`regclient.cc link_step`, `RcEnv::file_date / link_seen / link_remember`, `hc_dl_link`, `regclient_board.cc`). A candidate: row with mark no source, version equal to the entry's, size equal, no record file, not compared before (size and date). One slice = `RC_LINK_SLICE` (16 KiB) per pass of the loop when no key is near (200 ms) and F5 shows a settled list. The result "not the entry's" is kept in the host's RAM (16 files, ring), not on the flash drive. Every action, `refresh()` and the destructor end the comparison; the record is written only if the file's size and date are those of the open and no record came meanwhile.
- **ABI.** `REGAPP_ABI` 0x9f5987ac -> 0x369de6e9 (`BootCfg`, `RcEnv`, `RegClient`, `RegApp` changed); an older `registry.u2a` is refused by the stamp (regload.cc).
- **Memory (from the source, `sizeof` measured on the Mac: BootEntry 260, BootCfg 66,728, Ent about 1,050, WebSnapshot 60,816).** Static: `g_cfg` 8.5 -> 66.7 KB; gone from static (now heap): icons 64 KB, `g_ent` 34 KB, texts 8 KB x 6, `g_snap` and the web snapshot 8 KB x 2, report text 32 KB, count cache 8 KB. Heap, worst case with 256 entries: `Ent` 269 KB, icons 512 KB (2 KB each, kept once made), web output buffer 150 KB (was 33 KB), report 110 KB, web snapshot 61 KB (+ 61 KB per web request, 4 clients), text buffer 67 KB, transient 67 KB for the read-back and the picture key. The RISC-V size check was not run.
- **Proof.** S1, S2, S3, S4 (control `hc_menu_boot_first`), S5, S6, S7, S8: `tests/hostapp/test_hostcore.cc` (`menu256`, `lazy256`), `test_listpage.cc` (F7 left), `test_directboot.cc`, `test_bootcfg.cc`; S10 to S13: `test_regclient.cc`. `tools/dev.sh test` green.

### Review fixes (2026-12-22)

- **The files of one list write, in order** (`menulist.cc`; each a call of the drive, a cut can fall after any): 1 make `/Flash/trx` if it is not there; 2 settle a leftover `menu.new`; 3 open `menu.new` for writing (empties it);
  4..n write it in chunks of 4 KiB; read it back; 5 remove `menu.cfg`; 6 rename `menu.new` to `menu.cfg`. A restart finds: cut before 5 - `menu.cfg` as it was (old list; `menu.new` cut or whole, ignored and replaced at the next write); cut after 5, before
  6 - no `menu.cfg`, whole `menu.new`: the new list; after 6 - the new list. Full drive or a drive that keeps less (read-back differs): `menu.new` is removed, `menu.cfg` untouched, the save answers failed and the change stays in memory.
  Test: `menu_safe` in `tests/hostapp/test_hostcore.cc` cuts after every operation (a chunk being written is stored half), controls `ml_unsafe_order`, `ml_no_readback`, `ml_new_ignored` (allow list entry in `ci/controls.allow.d/hostapp.allow`).
- Interfaces: `HcPlatform::cfg_load` answers -1 (there or unknown) / -2 (certainly absent) like `list_load`; `HcPlatform::list_keep` (new, last member); `HcStartHooks::cfg_failed` (new, last member); `hc_ent_alloc_set` (test seam of the entry table);
  `bootcfg_list_complete`, `MENUNEW_PATH`, `MENUBAK_PATH`; `BOOT_LINE_MAX` 278 (the longest `core=` line), `BOOT_TEXT_MAX` unchanged (8448). The web snapshot has a mutex of its own (`webui.cc`; both sides are tasks, a holder only copies memory) and a copy takes the header and the rows in use.
- Not done: nothing of the review is left out. The RISC-V size check and the board are still the coordinator's.

**Emulator (2026-12-22, `tools/dev.sh emu`, rc 0, commit aedea1c90).** S3, S9: `PASS T347 the menu of 0.3.6: 32 entries moved to menu.cfg, 2 more added`, `PASS T347 256 entries: all kept, the moved order written`
(`tests/hostapp/emu_host.sh`, the files read back from the flash image; pictures of F1, F3, F7 and F8 opened). Not in the emulator: F5's comparison (S11-S13 are units only) and the web page with 256 rows. Open: S14 (board).
