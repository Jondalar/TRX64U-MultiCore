# T383 — Everything of MultiCore lies in the MultiCore folder; the flash drive keeps the pointer, the recovery copy and the fast-start copy

**Status:** IN PROGRESS (2026-12-30): released with host 0.4.0 (D6), moved on Alex's board; open: a board look at the bar (D10).
**Repo:** TRX64U-MultiCore: SDK (`coreapp/src/setloc*.h`, `netlib_board.cc`, `corereport.*`), host (`host/app/lib`), `apps/registry`, installer (`vendor/gideon/.../update_u2p`).
**Number:** T383.
**Origin:** Alex, 2026-12-28 (translated): "My point is that MultiCore should largely need only one main folder" and "Only the pointer, the recovery app and the placeholder for the fast boot. Everything else only in
the MultiCore folder."
**Depends on:** T358 (the settings block and the MultiCore folder), T239.4.2 D15, T352 D1.
**Milestone:** M3.

---

## §1 The problem

What lies outside the MultiCore folder today, read from the code on 2026-12-28:

- **P1 Programs in the flash drive.** `/Flash/trx/registry.u2a` (261 KB, F5) and `/Flash/trx/netdrives.u2a` (180 KB, the network drives; the host and every core load it). `unzip.u2a` lies in `cores/apps` already.
- **P2 Settings in the flash drive.** Whoever chose `Flash` in the installer, and every installation from before T358, has `boot.cfg` and `menu.rows` in `/Flash` and the rest in `/Flash/trx`.
- **P3 Three folders in the root of the medium.** `/SD/patches`, `/SD/report` and `<medium>/txu` (`setloc_sd_sub`, `regclient.cc`, `regfix.cc`).

## §2 Scenarios

| # | Solves | Scenario | Test |
|---|---|---|---|
| S1 | P1, P2, P3 | A new installation over a stock firmware: after the first start `/Flash` holds of ours only `trx/settings.ptr`, `trx/hostrecovery.*` and `legacy/`; everything else is below the MultiCore folder | emulator, board |
| S2 | P1 | F5, a network drive in the host and a network drive in a core work with the programs in the MultiCore folder | emulator, board |
| S3 | P2 | An installation with its settings in the flash runs as before after the update. F8 `MultiCore folder` shows what still lies outside the folder and moves all of it in one go; menu, network, passwords and access key are as before; a power cut in between loses nothing | unit (the move of T358), emulator |
| S4 | P3 | Patches, bug reports and `.txu` files go to `<folder>/patches`, `<folder>/report`, `<folder>/txu`; patches and `.txu` files at the old places are still found | unit, emulator |
| S5 | P1 | A core built with an SDK from before this change still reaches its network drives | emulator with a released core |
| S7 | D8 | Installer: a new folder is typed, or a folder on the medium is chosen; its files stay, the host starts from it, `F1` goes back and the name is kept | emulator `s3_other`, `s3_folder`, board |
| S6 | P2 | The medium with the folder is missing at the start: the host starts, says so and writes nothing (T358 D13) | emulator |

## §3 Decisions

- **D1 (Alex, 2026-12-28).** The flash drive holds the pointer, the recovery application and the copy for the fast start (`/Flash/legacy`). Everything else lies in the MultiCore folder only.
- **D2 (proposed).** The installer no longer asks `Where to keep settings?`; `Move settings to the flash` goes from F8. An installation whose settings are in the flash keeps working until its owner moves them (D7).
- **D3 (proposed).** `netdrives.u2a` goes to `cores/apps`. `registry.u2a` goes there too until it is part of the host application (T239.4.2 D15).
- **D4 (proposed).** Cores of an older SDK look for `netdrives.u2a` in the flash only. Until the released cores are rebuilt, installer and update keep a copy in
  `/Flash/trx` as well; the release that has all cores on the new SDK removes it.
- **D5 (proposed).** An old layout (`/cores` in the root, T358 D12) keeps its place: there the root is the MultiCore folder.
- **D6 (Alex, 2026-12-28).** In 0.4.0 ("Yes", to the question 0.4.0 or later, with 0.4.0 recommended).
- **D7 (Alex, 2026-12-28, translated): "Yes, and then the "moving" just goes into the F8 page with everything one needs."** Nothing moves by itself at the first start. The page `MultiCore folder` (T358, F8 tab 3) gets the
  whole move: the settings from the flash, the programs, `patches`, `report` and `txu`, with what lies where, the room it needs and what happens to the old copies.
- **D8 (Alex, 2026-12-28, translated): "In the installer it would be good to be able to make a folder too, on the target device, or to choose one. But I would be for at most 1 folder deep."** The page
  `Which folder?` stands in the place of the settings question: `MultiCore` (preselected, or what is on the medium already), `New folder ...` with a typed name, and the folders in the root of the medium.
  Session's own: names of at most 24 characters (a path in the boot menu holds 95), longer ones are counted and not listed; a medium without a volume serial number is not asked, the pointer cannot name it.

Consequence to know: without the medium the host has no menu, no network settings and no passwords.
- **D9 (Alex, 2026-12-29, translated): "In 0.4.0 the settings must be in the debug log too." and "The start log must go into the MultiCore folder too from 0.4.0. All logs, yes?"** Checked: `startlog.txt`, `menutime.txt` and
  the bug reports of host and cores (cores from SDK 0.9.1) go to `report/` of the MultiCore folder. New, from #539 (a report without a start log; its SD slot was listed but had seen no command): the start log falls back to the SD
  card, then to the first USB medium that takes it. Each start holds the settings of F8, WiFi, the ESP32 module's version, the core started and how, and whether the start asked for by the last power cycle was taken; the report
  holds the settings. Web PIN, access key and registry URLs are never written. The report also holds the lines of the
  flash page (Alex, 2026-12-29, "Yes"); `GET /v1/report` gives them as last read. No read-back of the core copy: T297 D14 stands (it made the start slower).
- **D10 (Alex, 2026-12-29, translated): "It only says working in the popover ... a progress bar should go there please."** On the same medium the move only renames, so nothing reported progress. Now one bar runs over its steps
  (settings, the paths in the cores' folders, patches/reports/updates), each with a line that says what is happening; a copy to another medium keeps its own bar by bytes. The new steps cannot be stopped: the page says
  `Do not switch off`. `McEnv::step`, unit `T383 D10 steps` in `test_mcmove.cc`.

## §4 Deliberately out

Nothing yet. Files of others in `/Flash` are not touched.

## §5 Built

- **D9 (2026-12-29).** Build bacb7a209: RISC-V build, update packages and the fast test tier green. `emu_host040.py --only=pin`, 480p60 and 720p60, on a board with a stick and no card: 17 rows, 0 FAIL
  (`no card: both logs lie on the stick`, `the report has the settings`, `neither the PIN nor the key`). Open: the board.

- **Paths.** `setloc_home`, `setloc_own_sub`, `setloc_app_dir` (`coreapp/src/setloc.h`): patches, reports, `.txu` files and the programs of host and cores are asked for in the folder the pointer names, then at
  the old place. Without a pointer the old places count alone. The host update writes `registry.u2a` into the folder, `netdrives.u2a` into the folder and the flash (D4).
- **F8, `MultiCore folder` (D7).** First row `Put everything into /MultiCore` (old layout) or `Put everything into the folder`; it is there only while something lies outside. `mc_tidy` (`mcmove.cc`) moves what is ours
  by name and leaves other files. While the move runs, nobody else can write to `patches`, `report`, `txu`, `cores` and `trx` of the places involved (`mc_folders`, at most 18 held paths). The setup wizard's question moves the same.
- **Installer (D2, D3, D8).** `Which folder?` with typed name; no settings question; the programs in `<folder>/cores/apps`.

| # | Proof (2026-12-28) |
|---|---|
| S1 | `emu_t351.sh` `s1_default`, `s3_other`, `s3_folder`; `emu_t53_check.py cores` on the XC7A50T and XC7A100T flash: the pointer is there, no menu. Board open |
| S2 | Host: scenario `N` (`tests/netshare/emu`), no library in the flash drive, `[NET] netdrives.u2a loaded` from the stick's folder. Core: the current SDK's application loads it the same way, starts from the NFS drive and opens it in F3. F5: `emu_host040.py --only=moves`, no `registry.u2a` in the flash drive. Board open |
| S3 | `test_mcmove` (a cut after every write, 28,791 checks); `emu_host040.py --only=moves` at 480p |
| S4 | `test_mcmove`, `test_txu`, `run_regclient.sh`; `emu_host040.py --only=moves` |
| S5 | Scenario `N` with the core application of v0.3.10 (SDK 0.8.1), the library in the flash drive: the core starts from the NFS drive and opens it in F3 |
| S6 | `emu_host040.py --only=moves`, "the medium is missing: said, nothing moved" |
| S7 | `s3_other`, `s3_folder` |

Not run: the comparison "a 50T package installs as before T351" of `emu_t53_100t.sh` needs `old50.cfw`, a package built from the code before T351, which no script makes and which is not kept.
- **D10 (2026-12-29).** `test_mcmove` 28,819 checks, 0 failed, its ten controls noticed; `emu_host040.py --only=moves`, 480p60 and 720p60: 26 rows each, 0 FAIL (the bar only goes up, 51 to 94 % seen on a small stick).
  The move itself on Alex's board (2026-12-29, build d60dcb1a, before the bar): 30 menu entries, settings, patches, reports and updates in `/SD/MultiCore`, `settings.ptr` names it.
- **D9, board (Alex, 2026-12-29, build d60dcb1a): PASS** (logs and settings in the report).
- **Cores on the new SDK (2026-12-29).** `tests/hostapp/emu_core_folder.py`: the real host and the rebuilt app of `c264` (720p60), `amiga` (480p60) and `amiga1200` (720p60), SDK 0.10.0 before its release, everything in `/SD/MultiCore`:
  start with ROM folder and settings, web PIN and key, a disk in, Reset, Restart Core with the disk kept, back to the host, a normal start. 21 rows each, 0 FAIL. ROMs are zeros and the gateware is a profile: picture and sound are not tested by it.
- **The other 19 cores with SDK 0.10.0 (2026-12-29),** the `.cor` and `.elf` their pipelines delivered, the same script: 0 FAIL each. 14 run (vc20, c128, atari800, cpc, ddt_novic, msx, msx2, zx, zxnext and, waiting for a
  program with the menu open, 5 cartridge cores: gameboy, gba, neogeo, nes, snes); no disk was put in. c64scpu, pet, apple2, lynx and exelvision check their ROMs, so with the zero files they stop on the ROM page: there only the
  folder, the page and the way back are shown, not the PIN, the key or Restart Core.

## Review of the whole host 0.4.0 before the pull request (2026-12-29)

Three reviewers read the diff against `integration` outside the installer and the flash, one looked at the pictures of the move. Nothing found loses cores or settings in the move, and no route skips the key.

Fixed (units added where marked u):
- the move's question could write one line behind its page (settings in the flash, the registry app, a `host.cfg` in the folder) (u); a move of files only read a plan nobody had filled (u); the question says it when settings in the folder are
  replaced also when the cores move first; after a copy no second bar starts from 0; "Moved and checked" no longer offers to cancel;
- a folder that cannot be read no longer costs the registry app in the flash;
- the page after an update did not open: one line was longer than the 120 characters a page takes (the suite found it; not in 0.4.0-rc1);
- web: a file of 2 GB or more was cut and stored as whole, now refused (u); Cancel of an upload on F3 did nothing;
- "Take over settings" crashed for a version of 17 characters or more (u); a patch in a MultiCore folder with a path of 56 characters or more was offered but did not start.

Left for later, none of them loses data on the usual paths:
- Restart Core after "Boot safe graphics mode" starts with the stored settings again (`coreapp/src/run.cc`; next SDK);
- FTP can write the key file or the drives' passwords by a name with a trailing dot (`filemanager.cc`; not traced to the end);
- a name of many non-Latin characters makes a query of more than 255 bytes, which is refused; the ROM page looks at the first 96 files of a ROM folder;
- `tools/descrec.py` `rom_sums_files` fails for two descriptions that both name `toml_a` (found by TRX64-Ultimate; next SDK);
- after a cut copy the preselected row does not finish it; the question before Compact does not say what a power cut costs (the manual does, 8.16.7).
