# T328 — The host's F keys follow the cores' and F8 System is grouped in four tabs instead of one list that grows at the bottom

**Status:** DONE (2026-12-19): D1-D22 decided 2026-12-18 (D1-D20 on the mockups of D4 and of F5); UI-1 and UI-2 built, benches and ue2emu pictures in §5; the board round of 2026-12-19 passed S13 and the keys (§5). Findings that stay open are issues: #434 (closing the Ethernet panel) and #435 (the progress box).
**Repo:** TRX64U-MultiCore — the host app (`host/app/lib/host_core_rows.cc` `hc_set_kinds`, `hostdecl.cc` the `settings` items, the F keys and
views in `hostui.cc` and `host_core_ui.cc`).
**Number:** T328.
**Origin:** Alex, 2026-12-18, while deciding T327 (translated): "a UI as a sub-item of F8 (we would have to reorganise that sensibly, at the
moment we slap everything on at the bottom and it slowly gets silly)". Asked whether the regrouping is part of T327 or a spec of its own:
"yes" (its own). The first proposal of sections (one list with headings: Start, Picture, Input, Network, Storage, System) Alex turned down
the same day (translated): "No, and you are too fast for me ... the redesign please is looked at under the following points and I want you
to use the UX skill: 1. F1 = Boot menu 2. F3 = File Browser 3. F5 = Edit Menu 4. F7 = network 5. F8 = Settings. That breaks with the UX in
the cores. We should change it directly I think... F1 = Boot Menu, F3 = File Browser, F5 = Download Cores, F7 = Edit Boot Menu, F8 = System.
F5 then becomes the Registry Browser, we build that right away too .. I am tired of it. F8: 1: host-menu relevant settings 2: network
settings 3: flash settings. With that let the UX agent make mockups. The registry F5 needs more brainpower ..."
**Depends on:** T324 (the registry client, F5 Download Cores, D1). T327's page "Flash Health & Maintenance" goes where this spec places it.
**Milestone:** M3.

---

## §1 The problem

F8 is one flat list, built in `hc_set_kinds` (`host_core_rows.cc`); every feature added its row to it, mostly at the bottom. Today, in this order:
Boot behaviour, Core program (T297 D16), Picture, Analogue out, A/V colour, Joystick in menus (T287 D1), Protect Flash from updates (only with
`HOSTAPP_FLASH_LOCK`, T152 D9), WiFi, FTP service, Inspect .cfw/.ue2 for ESP32, Cores and ROMs, Setup (T294 D6), Bug report, Power cycle,
Power off (T305 D1). That is 14 rows (15 with the lock) of three kinds mixed: values that change in place, rows that open a page, and actions.
T327 brings a page more (Flash Health & Maintenance).

- **P1 Kinds mixed.** Settings, pages and actions stand in one list (`ux-review` R10: settings, actions and information do not mix).
- **P2 No groups.** A list longer than one screen at 480p is not grouped in sections (`ux-review` R3).
- **P3 No place for the next row.** A new page or setting has no rule for where it goes, so it lands at the bottom (Alex, above).
- **P4 The F keys break with the cores.** The host has F1 Boot menu, F3 File Browser, F5 the boot menu editor, F7 the network page (status,
  read only: `build_net`, `hostui.cc`) and F8 Settings; the core app has F1 Home, F3 Library, F5 the machine, F7 the menu app, F8 System
  (`ux-review` R4). The same key does different things on the two sides (Alex, above).
- **P6 Ethernet cannot be set in the host.** The host's Ethernet takes Gideon's store "Ethernet Settings" (`host-app/software/io/network/
  network_interface.cc:26-36`, `attach_config`: Use DHCP, Static IP, Netmask, Gateway, DNS) as Gideon's or Commodore's firmware left it; no
  host page shows or changes it (Alex, 2026-12-18: "today we rely on the Ethernet settings from the Gideon core").
- **P5 No place to get a core.** Cores come by FTP or by copying the SD card; the registry (T239.4) has no page in the host.

## §2 Scenarios

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P4 | The rail lists F1 Boot menu, F3 File Browser, F5 Download, F7 Edit menu, F8 System, in this order and with today's spelling (D1, D8); the rail stays 137 px wide at 480p and no name is cut. | menu simulator picture at 480p, 720p, 1080p; `tests/hostapp/render` MODES (480p, 720p, 1080p); `tests/hostapp/test_hostcore.cc` (key map) | by hand; `tests/hostapp/run.sh` |
| S2 | P4 | F5 opens Download, F7 opens Edit menu, F8 opens System; F7 no longer shows the network page, F5 no longer edits the boot menu. The foot of every host page names these keys (D1). | `tools/menusim/host_keys_*.txt` walk with pictures; `test_hostcore.cc`; ue2emu `ab_emu.walk` | by hand; `tests/hostapp/run.sh` |
| S3 | P4 | F5 Download shows an empty page with the one line "The registry download comes with 0.3.5" until UI-2 fills it (UI-2 S24). | menu simulator picture | by hand |
| S4 | P1, P2 | F8 System shows a tab strip drawn as the core app's (`coreapp/src/ui.cc`) with 1 Host menu, 2 Network, 3 Flash, 4 Registries; the digits 1-4 pick the tab, the active tab is marked, the selection of the list stays visible on every tab (D4, D14). | menu simulator pictures of the four tabs at 480p, 720p, 1080p; render bench | by hand; `tests/hostapp/run.sh` |
| S5 | P1 | No title and no sub line stand under the tab strip on any tab (D7). | menu simulator pictures (same as S4) | by hand |
| S6 | P1, P2 | Tab 1 Host menu holds today's host-menu rows; Bug report, Power cycle and Power off are the last rows, after a divider, each with its letter B, P, O (D5, D11). | menu simulator picture of tab 1; `tests/hostapp/render` rows dump | by hand; `tests/hostapp/run.sh` |
| S7 | P1 | RETURN on Bug report, Power cycle or Power off and its letter do the same (D5): Power cycle and Power off ask first (RETURN yes, any other key no), Bug report writes at once, as in 0.3.4 and in the core app. | `tools/menusim` key walk (RETURN and the letter, same pictures); `test_hostcore.cc`; render bench of the question | by hand; `tests/hostapp/run.sh` |
| S8 | P1 | The info line under the list stays on every tab and shows the help of the selected row (D6). | menu simulator pictures (S4); render bench MODES (the info text is not cut at 480p) | by hand; `tests/hostapp/run.sh` |
| S9 | P1 | Tab 2 Network shows a box with the Ethernet data and the WiFi data (state, connected to, IP address, MAC) and whether FTP is on, then the rows Ethernet, WiFi, FTP service and Inspect .cfw/.ue2 for ESP32; "Media" is not on it (D9, D10). | menu simulator picture of tab 2 (480p, 720p, 1080p); render rows dump | by hand; `tests/hostapp/run.sh` |
| S10 | P1 | Tab 3 Flash shows today's flash rows, Format flash drive (T327 D10) among them, with the actions after a divider (D11). T327's own page replaces this content in UI-2 (UI-2 S18). | menu simulator picture of tab 3 | by hand |
| S11 | P1 | An option changes in its row with LEFT/RIGHT or RETURN; no option opens an overlay; only Ethernet, WiFi, Picture, Setup and Cores and ROMs open a page (D12). | menu simulator key walk (LEFT/RIGHT/RETURN on Boot behaviour and Joystick in menus); `test_hostcore.cc` | by hand; `tests/hostapp/run.sh` |
| S12 | P6 | The row Ethernet on tab 2 opens the Ethernet page: Status, Active IP address, MAC, Use DHCP and the four rows Static IP, Netmask, Gateway, DNS of Gideon's store "Ethernet Settings"; an address is entered with the WiFi page's text entry; the four rows are dimmed while DHCP is on; ESC returns to tab 2 (D13). | menu simulator pictures (480p, 720p, 1080p) with DHCP on and off; render bench | by hand; `tests/hostapp/run.sh` |
| S13 | P6 | A change on the Ethernet page is written to the store and applied to the running interface (how is found and recorded in §5). | host test with the stubbed network interface: the store holds the value and the interface is re-addressed | `tests/hostapp/run.sh` |
| S14 | P1 | Every row keeps its declared id (`settings.<id>` in `hostdecl.cc`), so the REST interface and the feature files that use them still work. | `tests/hostapp/run.sh`, the host feature files, rows dump against `hostdecl.cc` | `tests/hostapp/run.sh` |
| S15 | P1, P2 | The render bench's MODES check at 480p passes: no object outside or cut on F8, WiFi, and Cores and ROMs. | `tests/hostapp/render/run.sh`: `MODES 480p` without FAIL | `tests/hostapp/render/run.sh` |
| S16 | P4 | `ab_emu.walk`, `tools/menusim/host_keys_*.txt`, `host_coverage.md` and the goldens follow the new keys, tabs and rows. | `tools/menusim/run.sh --host` over the key files; `tests/hostapp/render` golden `hostrows.txt` | by hand; `tests/hostapp/render/run.sh` |
| S17 | P1 | UI-2: tab 3 Flash carries T327 D4's page "Flash Health & Maintenance" (options, then actions after the divider). | menu simulator, ue2emu | by hand (owner UI-2) |
| S18 | P5 | UI-2: tab 4 Registries lists the official registry first (default, not deletable), the user adds one by URL and removes one he added after a question (D14, D16). | menu simulator, ue2emu | by hand (owner UI-2) |
| S19 | P5 | UI-2: tab 4 holds the option "Show test entries", changed in its row (D12, D14). | menu simulator, ue2emu | by hand (owner UI-2) |
| S20 | P5 | UI-2: F5 Download: RETURN and I install or update the selected entry (D15); DEL removes after a question, RETURN yes, <- no (D16). | ue2emu | by hand (owner UI-2) |
| S21 | P5 | UI-2: F5 rows have the columns Name, Version, Registry and the mark at the right, no Maintainer (D17); the host update is the first row, set apart (D18). | menu simulator, ue2emu | by hand (owner UI-2) |
| S22 | P5 | UI-2: a removed registry's cores stay installed, take no updates and are marked `no source` (D19). | ue2emu | by hand (owner UI-2) |
| S23 | P5 | UI-2: when nothing can be downloaded F5 shows the box with Network, Clock, TLS and Random generator, the failing one in the error colour, RETURN tries again (D20). | menu simulator, ue2emu | by hand (owner UI-2) |
| S24 | P5 | UI-2: the placeholder line of S3 is gone once F5 has its content. | menu simulator | by hand (owner UI-2) |

## §3 Decision

- **D1 The host's F keys (Alex, 2026-12-18, above).** F1 Boot Menu, F3 File Browser, F5 Download Cores (the registry browser), F7 Edit Boot
  Menu, F8 System. Today F5 edits the boot menu, F7 shows the network and F8 holds the settings. The names on the rail: D8.
- **D2 F8 System has three sections (Alex, 2026-12-18, above):** host-menu settings, network settings, flash settings. D4 made them tabs; D14 added a fourth, Registries.
- **D3 Mockups first (Alex, 2026-12-18: "With that let the UX agent make mockups").** The UX agent draws the new F keys and F8 System with
  the `ux-review` skill before any code; which row goes where is decided on the mockups. The first set (2026-12-18) drew F8 as one list with
  section headings (core app T209) and, as the alternative, an index of sub-pages; both are replaced by D4.
- **D4 F8 System's sections are numbered tabs (Alex, 2026-12-18, on the first mockups, translated: "Counter-question - what did we establish
  F1 F3 F5 F7 F2 F4 F6 F8 times tab 1, 2, 3 ... 9 for in the basic UX design, and all cores use it?"; on the answer: "Yes, carry on
  please").** The navigation contract (`docs/lvgl_ui_project/NAVIGATION.md`: the F key picks the area, a digit the tab in it) holds for the host
  too: F8 System has the tabs 1 Host menu, 2 Network, 3 Flash (D2), drawn as the core app's tab strip (`coreapp/src/ui.cc`). The Flash tab
  is the page "Flash Health & Maintenance" of T327 D4, no row that opens it.
- **D5 Bug report, Power cycle and Power off are rows of tab 1, each with its letter (Alex, 2026-12-18, on the choice between foot keys and a
  fourth tab "Actions", translated: "I think it should not be a tab of its own. Can it not stand in 1 and then, as in the TRX64U menu, the
  keys AND the cursor selection trigger something?").** The three rows end tab 1 Host menu; RETURN on a row and its letter (B, P, O, the
  mockups' proposal) do the same thing, as the core app's rows with a `key` do (`coreapp/src/menuctl.cc:4149`, `:4260`): a row that
  asks (Power cycle, Power off) asks for both.
  No fourth tab.
- **D6 The info line under the list stays on every tab (Alex, 2026-12-18, translated: "keep the status line at the bottom please, because it
  shows information on what the setting does").** It shows the help of the selected row, as today's F8 does.
- **D7 No title under the tab strip (Alex, 2026-12-18, on the mockups' title "Host menu" and its line "Saved at once." under the strip,
  translated: "that only has to be there once").** The tab strip names the tab; what a row does, saving included, is in the info line (D6).
- **D8 The rail's names change only where D1 needs it (Alex, 2026-12-18, translated: "Why always change so much at once ... the problem was
  only 'Download Cores', and we make that 'Download'").** F1 Boot menu, F3 File Browser, F5 Download, F7 Edit menu, F8 System: today's names
  and spelling, "Edit menu" moves from F5 to F7, F5 "Download" is new, F8 "System" is D1's. The rail keeps its width at 480p (137 px): it holds
  "File Browser" there today (menu simulator, 480p), and "Download" is shorter. What lost: D1's long names "Download Cores" and "Edit Boot
  Menu" (a rail of 164 px), and the core app's one-word names in capitals ("that is too short. Nobody understands it").

- **D9 F7's line "Media" does not move to the Network tab (Alex, 2026-12-18, translated: "Counter-question - what sense does /media have
  under network settings?").** It lists the mounted drives (`g_st.media`, `host_core_rows.cc:854`: /Flash /SD /Usb0), which a PC reaches
  by FTP; the top bar shows SD and USB already, and the File Browser lists the drives.
- **D10 Tab 2 Network shows the data (Alex, 2026-12-18, translated: "2 - show what data Ethernet and WiFi have, gladly also whether FTP is on
  or not").** The Ethernet data and the WiFi data (today's F7: state, connected to, IP address, MAC) and whether FTP is on; the rows that set
  them (WiFi, FTP service, Inspect .cfw/.ue2 for ESP32) stay on the tab.
- **D11 Options and actions are set apart (Alex, 2026-12-18, translated: "3 - there the operations/actions are better set off a bit with a
  divider, in my opinion. The one are options, the other actions").** On tab 3 the actions (compact, free lost clusters, delete the core
  copy, format) stand below the options, after a divider; tab 1 follows the same rule for Bug report, Power cycle and Power off.
- **D12 An option changes in its row; only Ethernet and WiFi open over the tab (Alex, 2026-12-18).** On the mockups of D11 Alex asked
  first (translated): "But one must be able to edit the settings at 1 too ... that is missing. By overlay would be good"; the mockup of a
  pick list per setting he stopped the same hour: "No! Stop! Options simply stay with RETURN or cursor left/right in the row. That is
  exactly one of the lousy UX mistakes of Gideon's UI. So on NO account does every option now get an overlay. Only Ethernet and WiFi."
  An option keeps today's handling: LEFT/RIGHT or RETURN change it in the row. Ethernet (D13) and WiFi open their page over the tab, as the
  WiFi page does today; Picture, Setup and Cores and ROMs keep their pages. What lost: an overlay per option.
- **D13 Tab 2 gets an Ethernet page (Alex, 2026-12-18, translated: "Ethernet too!!! That is a gap, I think; today we rely on the Ethernet
  settings from the Gideon core").** A row "Ethernet" on tab 2 opens a page like the WiFi page: Use DHCP and the four static addresses
  (Static IP, Netmask, Gateway, DNS) of the store "Ethernet Settings", changed as the WiFi page changes its own (text entry for an address,
  D12 for Use DHCP), and the state (Status, Active IP address, MAC). Solves P6.
- **D14 F8 has a fourth tab, 4 Registries (Alex, 2026-12-18, asked how a user adds a source of cores (T239.4.2 Q1), translated: "No, so a 4th tab in F8 (Registries), and there our registry is the default and NOT deletable, but one can add new ones by URL").** The tab lists the
  registries F5 Download reads: the official one (`trx64-mc/registry`, T239.4 D17) first, the default, and not deletable; the user adds one
  by its URL and removes one he added. Its content is T239.4.2's (D16, S21). The tab also holds the option that shows the registries' test
  entries in F5 Download (T239.4.2 D6, Alex 2026-12-18), changed in its row like every option (D12).
- **D15 RETURN on an F5 Download row does I (Alex, 2026-12-18, on the mockup of F5, asked whether RETURN installs or updates as I does,
  translated: "Your recommendation? I think yes"; the recommendation was yes).** RETURN and I install the selected entry, or update it when
  it is installed; the letter and RETURN do the same, as on the action rows of tab 1 (D5). The keys of T239.4.2 D18 otherwise stay.
- **D16 DEL removes, after a question (Alex, 2026-12-18, on the mockups of F5 and tab 4: "Yes"; recommended because DEL is the key for
  deleting and R stays free for the temporary start of phase 2, T239.4.2 D3).** DEL on an F5 Download row removes the installed core
  (T239.4 D18), DEL on a user-added registry of tab 4 removes the registry; each asks first (RETURN yes, <- no). The official registry
  has no DEL (D14).
- **D17 F5 Download shows the registry in a column, and no maintainer (Alex, 2026-12-18, asked: 1 a heading per registry, 2 a registry
  column; translated: "I think 2, and the maintainer does not matter in my opinion").** The rows of F5 have the columns Name, Version and
  Registry, and the mark at the right (installed, update, no source, host, test; not the maintenance state of T239.4 D14); the Maintainer column goes (it changes T239.4.2 S10).
- **D18 The host update is the first row of F5, set slightly apart (Alex, 2026-12-18, asked whether the host update is always the first
  row with the mark "host"; translated: "Yes, and slightly set apart").** The host update (T239.4 D2, T239.4.2 S24) is the first row of
  F5 Download with the mark `host`; a small gap or the divider of D11 separates it from the cores below.
- **D19 Removing a registry keeps its cores (Alex, 2026-12-18, Q: what happens to the cores installed from a removed registry; "1").**
  They stay installed and start as before; they take no updates. F5 marks them `no source`, and I binds them to a source again
  (T239.4.2 D4). The question of D16 names only the registry.
- **D20 F5 names what is missing in a box (Alex, 2026-12-18, on the mockup of the refusal (T239.4.2 S25), asked: 1 the box with four
  lines and RETURN to try again, as drawn, 2 one line with the reason; "1").** When nothing can be downloaded, F5 shows a box with Network,
  Clock, TLS and Random generator, the failing one in the error colour, then what to do; RETURN tries again.
- **D21 F5 updates all cores at once (Alex, 2026-12-18, translated: "F5 needs something like 'update all cores'").** The key U updates
  every row marked update, one after the other, after one question that names the count (RETURN yes, <- no). The host row is not part of
  it: its update restarts the board and stays the row's own (D18). A core that fails is named in a summary at the end, and the others go on.
  The foot names U only while a row is marked update.
- **D22 Every download shows a progress bar (Alex, 2026-12-18, translated: "And downloads must be visible with a progress bar!").** I, D,
  U and the host update show a bar over the list with the name, the bytes done of the entry's size and the percentage; U adds "core 2 of 3".
  <- cancels the download that runs; a cancelled one leaves nothing behind (T239.4.2 S17).
Open, for Alex, one at a time:
- **Q1** The sections: answered, D2; their form: D4 (tabs).
- **Q2** Which row goes in which section, and where the rows go that are no setting (today's F7 status, Setup, Bug report, Power cycle,
  Power off, Cores and ROMs, Inspect .cfw/.ue2 for ESP32): on the mockups (D3); the three actions: D5.
- **Q3** F5 Download Cores, the registry browser: "needs more brainpower" (Alex). Answered: its content is T239.4.2, its screen D15-D20.

## §4 Out

(nothing decided yet)

## §5 Decisions taken while building

- **UI-1 built (2026-12-18, branch `rel035-ui`; S1-S16 are UI-1, S17-S24 are UI-2's):** rail F1/F3/F5/F7/F8 (`HCV_DOWNLOAD` between browser and editor, `HCV_NET` removed; `nav.net` is a keyless name that opens F8 tab 2, so the snapshot of tab 2 lists the items of the page `net` under the screen `settings`); F8 has four tabs (`hc_set_kinds_of_tab`, `nv.stab`; tab 4 is empty until UI-2); Bug report, Power cycle and Power off follow a divider on tab 1 with the letters B, P, O; the colour test is key C on tab 1 (F7's key before); "Media" is gone from the network data (D9); the Ethernet page is the WiFi flow on the store 0x4E657477 (`hosteth.h`, `HcWifiEnv::cfg_get/cfg_set`).
- **Tab persistence rule (read from code).** The core app returns to the tab an area was left on: `go()` stores it in `last_tab_[area]` (`coreapp/src/menuctl.cc:486`, zero at `:89`), and the area's key calls `go(a, a == area_ ? tab_ : last_tab_[a])` (`:5622`: the key inside the area stays on the tab, from another area it returns to the last one). F8 does the same: `nv.stab` is kept when F8 is left, F8 reopens on it, a digit picks another (`hc_nav_set_tab`, `host_core_nav.cc:592`); the cursor of a tab starts on row 1 after a tab change (`:596`). Seen in the simulator: `F8,3,F1,F8` shows tab 3.
- **S13 (Ethernet apply).** Read from code, not run: `ConfigStore::write()` then `effectuate()` calls `NetworkInterface::effectuate_settings()` (`network_interface.cc:364-428`): DHCP starts when it is not running, or DHCP stops and `netif_set_addr` plus DNS are set with the link up. The unit part is `g_e_cfgset`: render bench `T328 S13` (DHCP off, an address, DHCP on = three writes; none for RETURN on a static row with DHCP on, none without a store, the WiFi store untouched). **Board step for Alex's session:** DHCP off, a static address set, the board answers on it (ping or FTP on the new address); then DHCP on again.
- **Notes the benches do not carry.** Bug report has no question: RETURN and B write the report at once, as in 0.3.4 (S7 says "the question first" for all three rows; the code asks for Power cycle and Power off only; the render bench proves what the code does). `net_note` and `ue_note_out` log `[host] ethernet: ...` while the Ethernet page is up, else `[host] wifi: ...` (no test or feature file held the old text). `hostui_test_net_text(99)` is gone. `HC_SET_SLOTS` is `HC_SET_KINDS_CAP` (room for a list of setting kinds: every kind), `HC_SET_ROWS` is `HC_SET_TAB_ROWS_MAX` (rows of the longest tab, what the screen lays out).
- **Found with the pictures (fixed).** (1) A page over a tab (WiFi, Ethernet, Cores and ROMs, Picture) was overdrawn by the tab strip: `trx_tabstrip_set` draws a changed tab again, above the page; the strip is hidden while a page is up (`strip_hide`, `hostui.cc`). (2) The value column of `trx_kvp` was fixed, "Active IP address" ran into its value at 480p; the column now starts after the longest label (`app/view/trxview.cc`, only the host calls it).
- **Evidence.** `tests/hostapp/render/run.sh`: 3345 checks, 0 failed (`PASS T328 S1 ... S13`, MODES per tab at 480p, 576p, 720p, 800x600, 1024x768, 1080p: 21 pages, 0 cut); `tests/hostapp/run.sh` rc 0; golden `hostrows.txt` holds every tab, the Download page and the Ethernet page. The ue2emu walk (`ab_emu.walk`) and the key files are rewritten for the new keys and rows but not played (no emulator in this step).
- **UI-2 built (2026-12-18, branch `rel035-ui2`; S17-S24).** F5 Download is `host/app/lib/host_core_dl.{h,cc}` (headless: the view, the keys, the questions, the bar's
  state) over `reg_open`/`reg_close` and the public methods of `RegClient`; F8 tab 3 is `host_core_fh.{h,cc}` over `flashhealth.h`/`flashhealth_board.h`; tab 4's
  rows are setting kinds (`SK_SHOWTEST`, `SK_SRC0`+i for up to 8 sources, all with the id `source`, `SK_REGADD` with the letter A). `hostui.cc` only draws.
  Where the mockups and the decisions are silent, the closest pattern of the host was taken:
  - The questions of F5 (remove, update all, the home medium) and of tab 4 (remove a registry) stand in the note line with "RETURN yes / <- no" in the foot, as the
    power questions of tab 1 (D5); the home-medium question takes LEFT/RIGHT for another medium (T239.4.2 S16).
  - The mark colours are the menu's tones: installed = the "ok" colour, update = the warning colour, host = the accent, test and no source muted (the mockup had update
    cyan and test amber). Under the list a help line names the selected row's registry and what RETURN, I and D do there (480p shortens the registry column).
  - The bar (D22) is a box over the list: "Downloading <name> <version>", the bar, "<bytes> of <size> bytes, <n> %" and, for U, "core k of n"; the foot is "<- cancels";
    the frame is drawn at most every 150 ms. U ends with "Updated k of n cores" or "... Not updated: <name> (<reason>)" in the error colour (one line: at 480p the reason
    can be cut).
  - The foot of the list keeps "V picture" at its end, as UI-1's F5 foot had it (V is a key of every view); at 480p the foot takes two lines.
  - With no index read at all (every source failed, the gate passed) F5 says "Registry not read" and why, with RETURN to try again, in the place of the D20 box.
  - An empty list says "The registries list no core for this board." and, while Show test entries is off, where to switch it on.
  - The URL entry of tab 4 is the text entry of the WiFi page ("Add registry", prefilled "https://github.com/"); the official registry's DEL gives the note "The official
    registry stays: it has no DEL.".
  - Tab 3 had no mockup: its data box follows tab 2's (the map as a bar of cells: free, slots, files, lost; then the lines of T327 S7), the rows after it; tab 3 has a pitch
    of its own so that the box and seven rows fit at 480p.
- **Read from code, for the reviewer.** The "Menu full (32/32): remove one in F5 first." line is `regclient.cc`'s (not this branch's); F5's DEL removes an installed core,
  F7 removes a menu line. On the bench a key reaches a running download only on the UI task (`hostui_test_ui_task`), as on the board's main loop.
- **Evidence.** `tests/hostapp/render/run.sh`: 3725 checks, 0 failed, with `PASS T328 S17` ... `S24`, `PASS T328 D21` (three lines), `PASS T328 D22`, `PASS T327 S7` and
  `PASS T239.4.2 S10, S13, S15, S16, S21, S25, S27, S28, S29, S30, S32, S33` over `mktree.py`'s tree `_dl` (two registries; a hidden, a test and a field-less entry; an
  update with a changed byte) and the rig's flash drive; MODES draws F5 (list, U question, bar, refusal, empty) and tabs 3 and 4 at 480p, 576p, 720p, 800x600, 1024x768
  and 1080p: 29 pages each, 0 cut. S3 and S10 of UI-1 now check UI-2's content (S3: no placeholder; S10: Protect and Format on T327's page). Pictures (menu simulator,
  480p, 720p, 1080p, looked at): F5 list, update-all question and summary, bar (one core and "core 2 of 2"), remove question, refusal box, empty registry; tab 3 tidy,
  fragmented and its compact question; tab 4, its URL entry and remove question. Key runs: `host_keys_edit.txt` `dl_*`, `host_keys_settings.txt` `set_tab3*`,
  `set_appslot` ... `set_reg_del` (options `fh=`, `gate=` in `same_host.py`); `ab_emu.walk` has the steps of tabs 3, 4 and F5, not played (no emulator in this step).
  `tests/hostapp/run.sh`: red in block `fmt` (`run_fmt.sh`), a link error that is not UI-2's: `hostfs.cc` calls `fh_board_open_slot` since T327's
  `36baa65f6` and `run_fmt.sh` does not link `flashhealth_board.cc`; with that one block left out the suite is green (81 units, rc 0; `test_hostcore`
  1907 passed with the F5 foot).
- **+ / - in F5 (2026-12-18, Alex in ue2emu: "+/- fehlt zum scrollen").** F5's list is a list context like every other host list (`hc_ctx_is_list`), so + / -
  and PGDN / PGUP page it (`listwin_page`). Evidence: `PASS T328 D15: + pages F5's list down (1-8 of 10 to 3-10 of 10), - pages it back (1-8 of 10)`,
  render bench 3728 checks, 0 failed.
- **ue2emu flow (2026-12-18, branch `rel035-emu`).** `tests/hostapp/emu_t328.sh`, run by `tools/dev.sh emu` after `emu_host.sh` (pictures, logs and
  `summary.txt` in `.ci/dev/<branch>/emu/t328/`): the real RISC-V host image, this build's `registry.u2a` put into `/Flash/trx`, `--net user`; F8, 2, RETURN
  (Ethernet page), RUN/STOP, 3, 4, F5, `<-`, F1, a picture after each step, at 480p60, 720p60 and 1080p60 when the emulator has `--screen` (the builder's v0.7.0
  has none: one run at its default monitor, said in the summary). A run fails when `reg_open` refused or a step changed no picture. Played on the Mac only, with
  ue2emu 0.8.0 and `hostapp.elf` of `17a3f5b21` in place of `hostapp_emu.elf` (none was built): `PASS T328 walk 480p60`, `720p60`, `1080p60`. Seen: the Ethernet
  page with "Link up", 10.0.2.15, Use DHCP Enabled (S13's page; the apply is still the board step); F5 shows the D20 box with Network connected, Clock set and
  "Random generator failed its health test" (ue2emu has no random generator, so the list of S20-S22 cannot be pictured there); `<-` on the box changes 0 pixels
  (F5 has no back key, F1 leaves it); the status bar said "no network" while the Ethernet page and F5 said the link is up; the box carries the subtitle "Registry
  not read" (true there too: nothing was read). The header was a fault of 0.3.4 as well (played with integration's image): the start read the interfaces
  after the frame was built and did not draw the chips again, so a network or a medium that was up before the first frame stayed grey (`hostui.cc`, one line
  after the start's `refresh_status`; T184 D5). Played again on `rel035-int` 12d9a4910: `PASS` at the three modes and the repair, the header "LAN 10.0.2.15",
  tab 3's free run "1496 clusters (5.8 MiB), all in one run" (cut at 480p before). Not yet played on the builder; the `ux-review` pass is open.
- **D19 built, D21's summary fixed (2026-12-18, branch `rel035-nosrc`, #237).** An installed core whose source record names a source that lists it no more (a removed registry, or an id
  every index dropped) is an F5 row without an entry: the `.cor`'s name and version, the registry named in its record, mark `no source`, a help line that says
  so; RETURN and I (D15) say "No registry lists this core - add its registry in F8, tab 4", D and U do nothing, DEL asks and removes it as a listed core; a
  core without a record is no row; the line "N entries" counts the entries only. Client side: T239.4.2 §5. D21: UI-2's summary "Updated 1 of 2 cores. Not
  updated: NES (...)" was cut at 480p; the note is now "Updated k of n cores - m not updated", and the row of a core that failed names its reason in the info
  line (D6) while it is marked update ("Not updated by U: <reason>. RETURN or I tries again; ..."). Evidence:
  `tests/hostapp/render/run.sh` 3727 checks, 0 failed, `PASS T328 D19` (TI-99/4A, downloaded with D, after vecfan/registry is removed: the row, the help and
  the RETURN line at 1080p and 480p, no fetch for D and U, DEL removes the `.cor` and its record), `PASS T328 S22` (ZX Spectrum's row as before, TI-99/4A now
  a row), `PASS T328 D21: 480p: the summary "Updated 1 of 2 cores - 1 not updated" is not cut; NES selected, the info line names its reason, nothing cut (R2);
  VC-20's help has none` (`BOUNDS ui2 480p U summary`, `U reason`, `no source line`, `no source help`: 0 outside, 0 cut) and `PASS T239.4.2 S32`; menu
  simulator `tree=dl`, F5,U,RETURN and four DOWN to NES at 480p and 1080p, and the bench's no-source pictures at 480p and 1080p, looked at.
- **Pre-push review of rel035, fixes (2026-12-18, branch `rel035-fix-ui`).** One line per finding of the UI review:
  - Finding 1 (S13, Use DHCP back on did not start DHCP): `effectuate_settings` started the client only when `netif_dhcp_data()` was null, but lwIP's `dhcp_stop`
    (`dhcp_release_and_stop`, `dhcp.c:1325`) only sets the client OFF and keeps its struct. Now `dhcp_start_if_stopped()` (`network_interface.h`, the host app's
    and the core apps' copy under `host-app/software`, and `vendor/gideon`'s, kept identical) starts it when the struct is null or OFF. Native test on the host's
    lwIP core (`tests/hostapp/test_dhcprestart.cc`, block `dhcprestart` of `tests/hostapp/run.sh`): `PASS T328 S13: Use DHCP on after off starts the stopped
    client (lwIP keeps its struct OFF); a running client is left alone; a missing one starts`. It does not run `effectuate_settings` itself (its `net_config[]`
    casts strings to int, which a 64-bit build refuses); the board step of S13 stays.
  - Finding 3 (texts named F5 for the editor, D1 moved it to F7): the browser's hint over a full menu (`ADD_HINT`, `host_core_rows.cc`) and A's note
    (`host_core_flow_fileops.cc`) say "remove one in F7 first"; the menu tour (`host/app/tours/menu.toml`, regenerated `wizflow_default.inc`) says "Press F7." and
    waits for `nav.edit` as before. Found while checking that step: its mark `nav:nav.edit` resolved through a stale list in `co_resolve` (`hostui.cc`) to the rail's
    third item, F5 Download; the anchors now map to the views (`nav.download` F5, `nav.edit` F7, `nav.net` F8). Evidence: `PASS T328 D1: the menu tour's step that
    waits for nav.edit says "Press F7." and marks nav:nav.edit; no step names F5` (`test_wizard`), render bench `PASS T328 D1: a full menu: the browser's hint says
    "Menu full: remove one in F7 first.", A's note "Menu full (32/32): remove one in F7 first.", nothing added` and `PASS T328 D1: a tour's rail anchors mark their
    own item`. Not changed: `regclient.cc`'s own "remove one in F5" (the registry branch's); the ue2emu scripts that still press F5 for the editor
    (`emu_host.sh`, `emu_t271_auto.sh`, `emu/parity.walk`) are named in the hand-over.
  - Finding 5 (D4, some paths changed F8's tab without the tab's read): `hc_ui_set_tab()` (`host_core_ui.cc`) is the one path for every caller - the digits,
    `nav.net`, a coach step's `settings.*`, `nav.net` and `set.cores_open` (`hc_ui_wiz_go`), the model's `field_focus` and `field_step` (`host_core_model.cc`): the
    tab that comes up reads at once while F8 is up, else `hc_ui_go` reads the tab F8 opens on. Render bench: `PASS T328 D4: the service's focus and a coach step that
    bring up tab 3 or 4 read it (the drive, the sources); from F1 F8 reads the tab it opens on, not the one it was left on; the digits as before`.
  - Finding 6 (S10, tab 3 stale after Format): `power_answer` calls `hc_fh_invalidate()` after the format, formatted or failed. Render bench: `PASS T328 S10: after
    Format flash drive, formatted and failed, tab 3 reads the drive again (its data are not the drive before the format)`.
  - Finding 9 (D4, the model's footer without a screen ignored tab 4 and the questions): the fallback is `hc_foot(hc_set_foot())`, the screen's own. Render bench:
    `PASS T328 D4: the model's footer without a screen is the screen's: tab 1, 2, 3, 4 and the question of Power off`.
  - Finding 10 (D14, RETURN on Add registry by URL did not filter its own repeat): RETURN and RIGHT on the row pass their key to `hc_ui_reg_add_open` as A does;
    the service's step still opens it with no key. Render bench: `PASS T328 D14: RETURN on Add registry by URL: the auto-repeat of that RETURN is not the field's
    answer (no "Not added"), <- leaves the field, nothing added`.
  - Finding 8 (D13, "(saved)" when host.cfg was not written): `eth_net_cfg_set` and `wifi_net_cfg_set` (`hostwifi_cfg.cc`, one helper) save with `hostcfg_save`
    and answer its result (`ConfigStore::write` gives none); the interface takes the values either way. Unit `hostcfg` (`tests/hostapp/test_hostcfg.cc`):
    `PASS T328 S13: the Ethernet and the WiFi store are saved in host.cfg; a write that does not land answers false (no "(saved)")`.
  - Finding 12 (wrong comments): `host_core_dl.h`'s `abort_key` names ESC and RUN/STOP only (hostui.cc `abort_key` takes `KEY_BREAK` and `KEY_ESCAPE`, not
    the cursor key LEFT); the empty "F5 Download" section header of `host_core_rows.h` is gone. Comments only, no test: the render bench compiles both.
- **UX review 0.3.5 (2026-12-18).**
  - Finding 1 (the update result page cut its lines): every line of a flow page is one label cut to the box width, so the host's text is written for 56
    characters (480p). `up_result_page_ok` (`host_core_flow.cc`) splits the sentences (`Took N s. Boot menu, cores and settings untouched.` and `The next start shows
    what is new.` on two lines; the rebuild line and `Large cores are not affected.` on two) and wraps the registry warning at 56; the restart failure says `The
    restart did not happen: <reason>.` when that fits and `The restart did not happen.` otherwise (the reason is in the log); the page's hint (`any key
    restarts now`, `any key returns to the File Browser`) is `hint_foot`: the footer only. `N large cores are not affected.` on the first question is
    HCT_INK (it is good news, not a warning). `tests/hostapp/run_hostjobs.sh`: `PASS update result: 27 pages of 'Update written', every line within 56 characters,
    the hint in the footer only`.
  - Finding 2 (the File Browser panel of a large .cor): the full-firmware panel wrote its values in .cfw order under the bundle's labels (Version "full firmware",
    SHA-256 "map identity"). It has its own key column now (`hc_panel_key` mode 2: Version, Contract, FPGA, Core, Application, Map, Status). Version is the manifest
    version of the .cor, the one the boot menu shows (`large_version`), or "not stated" for a .cfw/.ue2 that names none ("packaged firmware" or "backup of this board"
    follow it where that is the origin); Contract stays "none, it replaces the host" (a large core has none); the address map has its own label, Map; there is no
    SHA-256 row (the manifest's bitstream hash is not shown). Render bench: `PASS UX review 0.3.5 finding 2: a large .cor's panel shows its manifest version
    (0.3.0), and its map under the label Map, no SHA-256 row`.
  - Finding 3 (the boot menu kept R's note after the selection moved): `hc_nav_act` (`host_core_nav.cc`, HCX_MENU) clears the note on UP/DOWN/page when the selection
    moves, as the editor, the settings and the File Browser (`browse_cursor`, `browse_page`: already so) do; R's own note shows after R, and the selected row's state
    word shows after the next move. Render bench: `PASS UX review 0.3.5 finding 3: the boot menu's note after R shows after R and is gone after DOWN`.
  - Alex's decisions on the review's open questions (2026-12-18, by phone, translated): Q1 (the rename modal, "Yes, centre it on the right"), Q2 (F5's Registry column stays,
    "meant to show where the core comes from"), Q3 (a no-source row shows "-" when the core has no record) and Q5 (no boot.cfg: "only the hint") are recorded with their
    build in T239.4.2 §5 (UX review 0.3.5); Q4 (the auto entry after the first install: "Yes, leave it.") and Q6 (the T327 row: "No, Format is enough.") build nothing.
  - Seen in ue2emu 0.8.2 on d34c6054 (2026-12-18): the update result page at 480p has six whole lines and the hint in the foot only; the
    panel of amiga1200.cor shows Version 0.6.0 (the boot menu's) and Map identity; after R and DOWN the status line shows the selected row's "changed".
    The rename box no longer covers the rail; it still covers the second line of the Edit menu's info box, as a modal does.
- **Board 2026-12-19 (Alex, integration package 325ce6a7 = merge of PR #421, host update .txu first).**
  - e_static, S13: PASS. A static Ethernet address applies at once, without a restart. Finding: closing the Ethernet panel with LEFT needs a second key press; the WiFi panel closes at the first. Issue #434 (label 0.3.6). S12 names ESC for the way back, so the scenario holds.
  - e_dhcp, S13: PASS.
  - e_keys: PASS. F5 Download, F7 Edit menu, F8 System and its four tabs (S1, S2, S4).
  - F5 finding: the download progress box (D22) is a hand-made `trx_box` over the list (`host/app/lib/hostui.cc:1652`, UI-2) and the list stays visible around it. The SDK's `TrxFlowPage` scrim, as the format page has it, is the fix. Issue #435 (label 0.3.6). D22 asks for a visible bar, which the box gives, so the scenarios hold.
  - The scenarios S3 to S24 that are bench or ue2emu scenarios keep the evidence above; the board round shows nothing against them.
