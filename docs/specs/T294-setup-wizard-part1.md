# T294 — A first start of the host walks the user through picture, folders, ROMs and the menu (setup wizard, part 1)

**Status:** PROPOSED (2026-12-11), asked by Alex for 0.3.2; scenarios and design written 2026-12-12, building.
**Repo:** TRX64U-MultiCore — the host application (`host/app/lib/`), its manual chapters.
**Number:** T294 (registry: the table in `TODO.md`).
**Issue:** [#308](https://github.com/Jondalar/TRX64U-MultiCore/issues/308) (0.3.2 backlog item, Alex 2026-12-11).
**Origin:** #104 (Alex, 2026-11-19, from a question of DDT on lemon64): a wizard on the first boot after install, and from the menu - folder
structure, where the folders are, where ROMs go, which ROMs are missing, how the boot menu and configurations work. 0.3.0's known issues
promised an onboarding for a screen that stays black at 50 Hz (#248). On 2026-12-11 Alex wanted the wizard split (translated: "I would
like to 'split' the wizard").
**Depends on:** T240 (core folders), T292 P3 (#288, Cores and ROMs), T289 (ROM names); part 2 depends on the registry (T239.4).
**Milestone:** M3.

---

## §1 The problem

- **Who.** A person who has just installed the host (or updated to it) and does not know the layout: DDT's question on lemon64
  (#104), the testers of 0.3.0 with a screen that stays black when a core runs at 50 Hz (#248, T288 D4).
- **What they try to do.** Get from "installed" to "a core starts with a picture" without reading the manual first.
- **What happens today (read in the code, 2026-12-12).**
  - After an install over a foreign firmware the installer writes `/Flash/boot.cfg` with the backup `.cor` as the default and `direct=1`
    (`vendor/gideon/.../update_trx.cc` `write_boot_cfg`), so the first start goes straight into the old firmware (`directboot_decide`,
    manual 3.2.1). The host menu is seen only by holding C=.
  - The menu has no page that says where a core's folder is, what goes into `roms/`, `saves/` and `configs/`, or which ROMs a core lacks.
    F8 > Cores and ROMs (`host_core_cm.cc`, `coremaint.cc` `cm_scan`) lists `ROMs 2/3 missing <first name>` per core, among orphans and
    duplicates, and hashes every same-sized ROM file before it shows anything (about 5 s for 21 cores, T239.6 measurement).
  - A core whose `System Mode` is `PAL` (the default of the C128 and the SuperCPU core, `cores/*/app/desc.toml`) runs every HDMI row at
    50 Hz (T288 §1). A screen that does not take 50 Hz stays black; the fix (`System Mode` = `PAL-60` in the core's menu) needs a picture
    to reach. The host menu itself always has a picture: it picks its mode from the screen's EDID (`hostvideo.cc`, manual 8.4.3).
- **Parts.**
  - **P1** The wizard comes by itself once, at the first start, and from F8 at any time (D6).
  - **P2** Its steps are data: a TOML file the host reads; a file that is missing or broken does not stop the wizard (D3).
  - **P3** Picture: a screen whose EDID names no 50 Hz mode is told so, and `System Mode` = `PAL-60` is offered for every core that has
    the setting (D2).
  - **P4** Core folders: the layout of one core folder is shown and explained; a core without its folders gets them (folder step).
  - **P5** ROMs: every core with its ROM state, the missing files with every accepted name and the folder they go to (D5).
  - **P6** The boot menu and the configs are explained, and the last page says how to start the wizard again (D4, D6).
  - **P7** One overlay page per step, "Setup n/N", the same keys on every page, readable at 480p and 720p (D4).

## §2 Scenarios — what proves it is solved

Unit tests are the host units in `tests/hostapp/` (`run.sh` blocks), happy path only (coordinator brief, 2026-12-12). Pictures come from the
menu simulator (`tools/menusim/run.sh --host`) over its tree (`tests/hostapp/render/mktree.py`, the sibling tree `_wiz` for the wizard).

| # | Solves | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | First start (no mark in `host.cfg`): the direct phase does not start the auto core, the menu comes up with page 1 of the wizard, and the mark is written | `test_directboot` (DB_SETUP case); `test_hostcfg` (the `[Setup]` store: not shown on a new file, shown after the write, read back at the next start); menusim `--first-start` picture of page 1 |
| S2 | P1 | Every later start (mark written): the boot behaviour decides as before, no wizard | `test_directboot` (the same input with the mark: DB_START) |
| S3 | P1 | F8 > Setup starts the wizard at page 1 at any time; the mark is not touched | menusim: F8, the Setup row, RETURN (picture) |
| S4 | P7 | RETURN goes on, LEFT goes back (not on page 1), ESC ends on any page; RETURN on the last page ends; the foot says "ESC ends - F8 > Setup starts it again" | menusim key walk (dump lines and pictures) |
| S5 | P2 | The built-in flow is the six steps of D4; `/Flash/trx/wizardFlow.toml` replaces it; a file that does not parse runs the built-in flow and page 1 says so | `test_wizard` (parser: default, override, broken file with its line) |
| S6 | P3 | EDID without a 50 Hz mode: the picture page names the cores with `System Mode` and the value in force; RETURN on yes sets the host's `System Mode` = `PAL-60` (D7) and a core without its own saved value starts in PAL-60; no changes nothing | `test_coremaint` (the setting read from the C128 record); menusim `--edid` 60-only picture; the D7 write and the core's host layer: open (§3, the go for the core half) |
| S7 | P3 | EDID with a 50 Hz mode, or no EDID: no picture page, the count drops by one (folders is "Setup 2/5") | menusim picture with a 50 Hz EDID |
| S8 | P4 | The folder page shows the layout and the cores without folders; RETURN makes `<name>/`, `roms/`, `saves/`, `configs/` (what exists stays) and the next page says how many | `test_wizard` (folders over a RAM disk); menusim picture |
| S9 | P5 | The ROM page lists every core with a green or red pictogram and the missing count; the selected row's missing files with every accepted name (VICE's included) and its `<core>/roms/` folder are in the foot; a list longer than the page scrolls | `test_coremaint` (`cm_rom_list` with the C128 record); menusim pictures, long list with a missing ROM |
| S10 | P6 | The welcome, menu-and-configs and done pages show the TOML's text; the done page says F8 > Setup | menusim pictures |
| S12 | P3 | D8: a core with its own saved `System Mode` `PAL` and a persisted mount, started from the boot menu's fallback row: it runs with the host's `PAL-60` and no medium; its `.cfg` is byte for byte what it was | coreapp unit (the start with the safe flag over a core with a saved value and a mount): open, with the D7 core half |
| S13 | P3 | D8: the next normal start of that core has its saved `PAL` and its mount again | coreapp unit (the start after it): open, with the D7 core half |
| S11 | P7 | Every page at 480p and 720p: nothing cut at the right, the foot readable | menusim pictures at both modes |

## §3 Decision

- **D1 (Alex, 2026-12-11): the wizard is split.** Asked: part 1 for 0.3.2 (at the first start and from F8: check the picture - a screen
  that stays black at 50 Hz is offered PAL-60 or NTSC; lay out and explain the core folders; a ROM check per core, what is missing and
  where it goes; a short explanation of the boot menu and the configs) and part 2 later with the registry (the ROM download setting
  "ask each time" / "always yes" of T239.4 D11, sources, cores from the registry). Alex (translated): "The cut fits, in my opinion."

- **D2 (Alex, 2026-12-11): the picture step reads the screen's modes and offers PAL-60 to the cores.** The wizard is a host
  overlay, so it is always visible (the host menu picks its own mode from the screen, manual 8.1); the 50 Hz problem is the cores'
  `System Mode` (default `PAL`, e.g. C128 and SuperCPU, manual 11.14.2, 11.20.2). Asked: when the screen names no 50 Hz mode, the
  wizard says so and offers to set `System Mode` to `PAL-60` in every core that has it; or no picture step. Alex (translated): "Yes."

- **D3 (Alex, 2026-12-11): the flow is data, a TOML file.** Alex (translated): "I would like it best 'scriptable' by a config item
  (wizardFlow.toml or so)." The host runs the steps a TOML file lists; the steps and their options are written there, not in code.
  Flow, step types and options are discussed after the scope round, with a picture.

- **D4 (Alex, 2026-12-12): six steps in this order.** Asked with a picture (a step strip, the picture step as an overlay page, the TOML):
  welcome, picture, core folders, ROMs, the boot menu and configs explained, done - the practical steps first, the explanation after; against
  four steps without the welcome and done pages, or the explanation first. Alex: six steps. The default `wizardFlow.toml`:
  `info` (welcome), `picture`, `folders`, `roms`, `info` (menu), `info` (done). Each step is one page of the host overlay with its number
  ("Setup 2/6"); the picture showed RETURN on, LEFT back, ESC later (the keys are settled with the page question).

- **D5 (Alex, 2026-12-12): the ROM step lists every core with its state.** Asked with three pictures: every core with a pictogram (green: all ROMs
  found, red: something is missing, with the count), the selected row's missing files (every accepted name, VICE's included, T289) and its folder
  `<core>/roms/` in the foot; or only the cores that miss something, with the file names under each; or one page per core, paged with +/-.
  Alex: every core with its state. The host reads each `.cor`'s ROM rows and looks for the files in the core's `roms/`.
- **D6 (Alex, 2026-12-12): the wizard comes by itself once.** Asked: only at the host's very first start, ESC ends it and it does not come back by
  itself (the last page and the ESC hint say "F8 > Setup starts it again"); or at every start until it was walked to "Done"; or at the first start
  and once after every host update. Alex: once. The F8 entry starts it at any time.
- **D7 (Alex, 2026-12-12, through the coordinator): the picture step sets the host's setting, the cores follow it.** Alex (translated): "The
  cores read the host setting as their default." The picture step does not write into each core's `.cfg`: it sets the host's own `System Mode`
  to `PAL-60`, and every core that has the setting and no saved value of its own takes it as its default. Known limit: a core that already has
  its own saved `System Mode` keeps it (no per-core write, D24).
- **D8 (Alex, 2026-12-12, through the coordinator): the fallback config of every core.** Alex (translated): "For that, the fallback config in the
  boot menu for every core. Then the core must start with host defaults and without media." The remedy for the D7 limit. The coordinator's
  reading: the existing row "Boot safe graphics mode" of the boot menu's config overlay (RIGHT; `host/app/lib/host_core_cfgov.cc:545`, T224,
  `hc_start_safe_set`, `host_core.cc:690`, the core application's safe flag) becomes this fallback config: this one start of the core uses the
  host's defaults for every setting (`System Mode` included) and mounts no medium (no persisted mounts, no config media). It stays a one-off as
  today (T290 D8); the core's saved values are not changed unless the person changes a setting in that session, and the start itself writes
  nothing. The row's label stays for now; its wording is reviewed with the pictures. This replaces T224 D3 (only the three picture values) for
  this row. It touches the generic core application (`coreapp/src`): D24 applies.
- **Folder step (decided while designing, no question: it changes nothing a person keeps).** The installer makes every core's folder with
  `roms/`, `saves/` and `configs/` since T240 P3; the step shows that layout for one core, says what goes where, and makes the folders of a
  core that has none yet (added by hand after the install), as `make_core_folder()` does: what exists stays.

### Design (under D1-D6, 2026-12-12)

- **The flow file.** The built-in flow is `host/app/wizardFlow.toml`, compiled into the host application as text
  (`host/app/lib/wizflow_default.inc`, made by `tools/gen_wizflow.py`; `test_wizard` fails when the two differ). A file
  `/Flash/trx/wizardFlow.toml` replaces it; it lives where the host keeps its own files (`host.cfg`, `boot.state`, `txp.cfg`, `ui.token`
  are all in `/Flash/trx`) and is read at every open, so an edit takes effect at the next F8 > Setup. No file: the built-in flow. A file that
  does not parse (a line the reader does not take, a `type` it does not know, no step, more than 12 steps, a text longer than the page holds):
  the built-in flow runs, the console prints `[host] wizardFlow.toml line N: <why>; the built-in steps run`, and page 1's note says so.
  The reader takes a subset of TOML: `[[step]]` tables, `key = "string"`, `key = ["line", ...]` (one line per string, over several lines),
  comments; keys it does not know are skipped. Step keys: `type` (`info`, `picture`, `folders`, `roms`), `title`, `text`; the picture step
  also `setting`, `value`, `yes`, `no` - the setting's name and value come from the file, not from the code (D3).
- **The mark.** `host.cfg`, its own section `[Setup]` with the item `Wizard` = `Not shown` / `Shown`: a ConfigStore of the host
  (`hostsetup_board.cc`, store id 0x48535402, as `[Video]` in `hostvideo_board.cc`). hostcfg.cc writes the section like every other store.
  A `host.cfg` without the section (a new file, or one of a host before 0.3.2) reads `Not shown`: a host updated to 0.3.2 shows the wizard
  once too - it had none at its very first start. The mark is written when the wizard opens by itself, so ESC, the last page and a power cycle
  all end it for good; F8 > Setup does not read or write it.
- **The first start.** `directboot_decide` gets `setup_due` (no mark) and a new reason DB_SETUP after `boot=menu` and before the entry rules:
  the menu comes up instead of the auto core (after an install: the backup of the old firmware). A held key or a core's return marker still
  win (they bring the menu anyway). The next start decides as before. The wizard opens over the menu's first frame (the main loop, once).
- **F8 > Setup.** A row `Setup` (value `start`) between `Cores and ROMs` and `Bug report`, declared as `settings.setup` / `set.setup_open`
  like the Cores and ROMs row, so the service reaches it too. RETURN or RIGHT opens page 1.
- **Pages and keys.** One overlay panel (a dimmer over the page, a panel in it; the key bar under it shows the wizard's keys), drawn through
  `TrxPage` when the wizard's state changes. Context `HCX_WIZARD` owns every key while the wizard is open (no F keys, no V); the picture
  question of T164 Q7 still comes first. RETURN goes on (on the last page it ends), LEFT goes back (not on page 1), ESC ends; UP/DOWN move
  the cursor of the page's list, + / - (PGDN / PGUP) page the ROM list. Title `Setup n/N - <title>`; N counts the steps this machine shows
  (the picture step is not counted when it is skipped). The foot: the keys, then `ESC ends - F8 > Setup starts it again`. Each page has a note
  line: what the step before did ("Folders made for 2 cores", "PAL-60 set in 2 cores").
- **Picture step.** Shown when the EDID was read and names no 50 Hz row (`hv_state()`: `have_edid` and none of rows 0-2 of `mask`).
  Otherwise it is skipped: a screen that names a 50 Hz mode needs nothing, and without an EDID the host cannot tell (T288 §1). The page lists
  every `.cor` whose description record (record 6, data sections) has a choice setting `setting` with the value `value` (both from the flow
  file), with the value in force for it. Two choices, UP/DOWN: `yes` (the cursor starts there) and `no`. Under D7, RETURN on yes sets the
  host's `setting` = `value`; no changes nothing.
- **What the code does today (read 2026-12-12) - the host default D7 builds on does not exist yet.**
  - The core application's settings have a host layer: `Settings::load` takes a value from `flash_->get(store, key)` when it has one
    (`coreapp/src/settings.cc:169-171`: the label becomes the item's host value, below the core's `.cfg`, above the record's default). But
    `run.cc` creates the settings with no layer: `new Settings(..., ctx_settings_path(&ctx), 0)` (`coreapp/src/run.cc:683` and `:812`), so
    no core reads a host value for `System Mode` (or any other item). "Reset to host defaults" (`menutree.cc:809`, `Settings::reset_to_host`,
    `settings.cc:379`) only removes the core's `.cfg`: the record's default (`PAL`) is in force afterwards.
  - The one host value a core reads is the picture: `picture.cc:782-807` (`read_host_choice`) reads `[Video]` `Mode` of
    `/Flash/trx/host.cfg` for the Picture item's "Default from Host"; `g_hd_hdmi` (`picture.cc:23`, `:843`) is the mode the host handed over.
  - The host has no `System Mode`: `host.cfg [Video]` holds the host menu's own `Mode` and `System` (`PAL 50 Hz` / `NTSC 60 Hz`,
    `hostvideo_board.cc`), the family of the host picture, not a core's `System Mode`.
  - So D7 needs two halves: the host writes `System Mode = PAL-60` into a section of `host.cfg` that the cores read as their host layer, and the
    core application passes `run.cc:683` / `:812` a layer that reads that section (`FlashLayer::get` over `/Flash/trx/host.cfg`, read only).
    The second half is a change of the core application's base (every core of this repository at its next build, TRX64-Ultimate's
    `trx64u` / `trx64uk` with the next SDK release), outside the host application this branch builds. **Open: the go for that half.** Until
    it is given, the picture step's RETURN on yes writes nothing (the per-core write of the first design is replaced by D7 and is not built).
- **Folder step.** The layout of one core folder, with the first core found as the example (`<core>` when there is none): `<name>.cor`,
  `<name>/` with `<name>.cfg`, `roms/`, `saves/`, `configs/`, and the TOML's text says what goes where. The page names the cores whose folder
  or one of its three sub-folders is missing. RETURN makes them with the paths of `corefolder_dir` / `corefolder_sub` (`coreapp/src/corefolder.cc`,
  the layout the core application uses) through the host's file layer (`FoFs::make_dir`: what exists stays) and goes on; a folder that cannot
  be made is named in the next page's note.
- **ROM step.** `cm_rom_list` (coremaint.cc): the cores of `cm_scan` without its orphans and its hashing - every `.cor` in `cores/` of every
  medium but the flash, its ROM rows from record 6 (`CmFs::core_roms`) or else the compiled table, the files in `<name>/roms/`, and per core
  need/have and the missing rows with all their names. One row per core: a pictogram (green: nothing missing, red: the count of missing
  files), the `.cor` file and the core's name; muted `no folder` when it has none. The foot: `Missing: <role>: a, b or c` for the selected row
  and `Folder: /SD/cores/<name>/roms/`. The scan shows its progress through the hook of the Cores and ROMs page (ESC stops it; the page then
  says the scan stopped).
- **The fallback start (D8), as the code is today (read 2026-12-12).** The host hands the safe flag over (`host_core.cc:690`, the start file /
  hand-over page); the core application sees it at `run.cc:709` (and again after the merge, `run.cc:818`) and calls `picture_safe`
  (`picture.cc`, after `read_host_choice`): `Settings::override_value` for Picture (0, "Default from Host"), Scale (Integer) and Smoothing
  (Off) - overrides that `Settings::build` never writes (T224 D2). The persisted mounts come back in `mounts_restore` (`mediamounts.cc:280`,
  `persist_on`). D8 then means, in the core application: with the flag, every item of the core layer is left out for this start (the host layer
  of D7, else the record's default; nothing removed from the `.cfg`), `mounts_restore` mounts nothing, and the `.cfg` is not written by the start
  itself. Of T224's three values, Picture ("Default from Host") and Smoothing (Off) are the defaults already (`coreapp/base_ui.toml`); Scale's
  default is Fit on the VIC path (`picture_extend`), so the Integer override of `picture_safe` stays. Not built in this branch yet: it needs the
  host layer of D7 to give "host defaults" for anything but the picture (see above).
- **Generic.** No core name in code; the setting and its value are the flow file's, the ROM rows and the setting each `.cor`'s record (D24).
- **RAM.** Static, in the host application: the flow (12 steps, text pool) about 5 KB, the ROM list (64 cores with their missing names)
  about 25 KB, the page about 2 KB; the scan's list buffers are coremaint.cc's (shared with the Cores and ROMs page, never open together).
  Measured in §5.

## §4 Deliberately out

- Part 2 (ROM download setting, registry sources and installs): with T239.4.2 / T239.4.3.

## §5 Building

- **2026-12-12, first agent (hand-over at the context limit; branch `t294-wizard`, not pushed).** Built:
  - The flow: `host/app/wizardFlow.toml` (D4's six steps and their texts), `tools/gen_wizflow.py` -> `host/app/lib/wizflow_default.inc`,
    the reader `wz_flow_parse` / `wz_flow_default` (`host/app/lib/wizard.cc`).
  - `wz_cfg_set` / `wz_cfg_get` (one item in a section of a `.cfg` text; kept for D7's host half), `wz_cfg_read`, the folders
    (`wz_folder_missing`, `wz_folder_make` on `corefolder_dir` / `corefolder_sub`), `wz_cores`.
  - `coremaint.cc`: `cm_rom_list` (the ROM step's scan: every accepted name of a missing row, `CM_MISS` 240 bytes per core),
    `cm_setting_from_record`, `CmFs::core_setting` (board: `HostCm` in `hostfs.cc` reads record 6 for it and for `core_roms`).
  - The model `host/app/lib/host_core_wiz.cc` (pages, keys, the view struct the screen draws), context `HCX_WIZARD` with `wizard.next` /
    `wizard.back` in the key map, routing in `host_core_ui.cc`, the F8 row `Setup` (`SK_SETUP`, `settings.setup` / `set.setup_open`),
    the golden row in `tests/hostapp/render/golden/hostrows.txt`, the sources in `host/app/sdk.toml` and `tests/hostapp/srclist.sh`.
  - The picture step's RETURN on yes writes nothing (D7's two halves are open, §3).
  - Measured: `test_wizard` (tests/hostapp/run.sh block, run once by hand with the same command line):
    `c128 missing: C128 system ROM image: boot0.rom, c128.rom, c128-system.rom or c128_system.rom` / `test_wizard: PASS (0 failed)`.
    The menu simulator builds and links with the change (`tools/menusim/run.sh --host --mode 720p --keys F8,...`).
- **Not built yet (the next agent):** the overlay panel in `hostui.cc` (`wz_root` through `TrxPage` / `trx_page_hide`, drawn on
  `hc_wiz_rev()`, the key bar, the scan's progress note), the wizard environment (`hc_wiz_env`: `hostfs_cm`, `hostfs_fo`, `WZ_FLOW_PATH`
  through `hostfs_load`), the first start (the `[Setup]` store in `hostsetup_board.cc`, `directboot_decide` DB_SETUP, the open over the
  menu's first frame, the rig's stub and `--first-start`), `BenchCm::core_roms` / `core_setting` in `tests/hostapp/host_rig.h`, menusim
  `--edid`, the `_wiz` tree in `mktree.py`, the pictures, the manual chapter, the D7 / D8 core halves (after the go). Until the panel is in,
  F8 > Setup opens a wizard that is not drawn (ESC ends it).
