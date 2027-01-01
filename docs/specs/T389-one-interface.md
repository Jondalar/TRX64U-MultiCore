# T389 — Every function of host and core is one declared operation, and every screen, page and terminal calls that one

**Status:** in progress: W1 and W2 built (2026-12-30), two reviews, tests, board build and emulator scripts green, not on a board; W3 built (2026-12-30), D9 built (2026-12-31), not on a board; W4 and W5 built (2026-12-31), the page used in a browser against the real host image in ue2emu, not on a board; W6 done with the core releases of 2026-12-31 (SDK 0.11: panels and command words in every core of trx64-mc).
**Repo:** trx64-mc/sdk-foundation first: it owns `coreapp/`, `uicore/`, `app/`, `host-app/`, `host/app/lib/` and `tests/coreapp/` (`tools/foundation_sync.py`). Then this repository: sync, SDK pin,
and what stays here (3.8). Then the core repositories, with the new SDK.
**Number:** T389 (given by the coordinating session).
**Origin:** Alex, 2026-12-30 (translated): "Then we have broken our own design rules in the host again. Actually the agreement was that everything has to go through these
servers, so through the same architecture. That gets straightened out in any case. Completely. I do not want a single function to hang only on the UI. With the web UI that is
a double implementation again." And: "Ideally the core already describes everything in its TOML files. And the terminal UI client just has to be able to access it."
**Depends on:** T192 D21 (declared once, exposure derived, no handler per function) and D23 (the local UI is a client with no path of its own); T360 D13 (board and page are
one operation with two displays). T386 (the terminal clients) builds on this spec.
**Milestone:** M3; release 0.4.1.
**Architecture:** PASS (2026-12-30), findings answered in the text.

---

## §1 The problem

**Who:** Alex at the board, a person at the web page, a person or a script on a computer.
**What they want:** the same function, with the same words, questions and result, from wherever they sit.

**What happens today** (code read on `7e8291867`; no build, no board):

- **A core has a register of operations.** `GET /v1/ops` lists them with their arguments, `POST /v1/ops/<name>` calls one (`coreapp/src/rest.cc:206-227`, `:596-627`).
  Values stand in `/v1/state` (`:229-250`). The menu calls the same register by name.
- **The host has none.** It has a table of 102 actions and 57 rows (`host/app/lib/hostdecl.cc:15-128`, `:131-189`), but an action is a key press with a name: it changes the page, moves the
  cursor and queues the key (`hostdomain.cc:439-493`). A list of 103 intents stands beside it (`host_core.h`, `HC_ACT_LIST`); 44 of them are not in the table, among them all of F5
  (`download.*`), `registry.add`, `registry.remove` and `netdrive.test`. A client can reach these only by pressing keys.
- **The page got calls of its own.** `web.*` runs before the table is looked at (`hostdomain.cc:1361-1442`, `:1446`).
  T360 D13 says these were to be replaced. Some were; the ones in 1.3 are still there.
- **Questions.** An answer can only be `yes` or `no` (`uicore/uic_svc.cc:157`). A name, a password, "which medium" or the page of a flow is answered by single keys (`hostdomain.cc:1675-1693`).
- **A client cannot list the settings of a core.** The snapshot shows the rows of the open page; `settings.get` needs the key (`settings_ops.cc:386`, `:391`).
- **One call runs unasked.** `POST /v1/powercycle` on the host switches the board off and on without a question (`webui.cc:334`, `hostui.cc` `web_pump`, case `WEB_POWERCYCLE`). The row on F8 asks. The access key is needed.

**What is better than expected:** the flows of the host mostly take what they work on as an argument already: `hc_update_job(env, path)`, `hc_convert_job(env, path)`, `hc_restore_job(env, path)`,
`hc_format_job(env, name)`, `hc_inspect_job(env, path)`, `hc_zip_job(env, path)`, `hc_roms_job(env, cm, folder, drop)`, `hc_netdrive_job(env, form, ...)` (their `host_core_flow_*.h`). What ties them to
the screen is the way they ask: they draw a page and read keys (`host_core_job.h:23-50`, `host_core_flow.h` `HcFlowEnv`).

### 1.1 Inventory of the host

A *function* is something a person starts, changes or reads. Not counted: moving the cursor, changing the page, answering a question.
**C** = a call with arguments; the board's page and cursor are not needed. **P** = it has a name, but the call works through the board's page, cursor or a dialog there.
**K** = no name; a client can only press keys. **X** points to 1.3: board and page have separate code.
Files are in `host/app/lib/`. `ui` = `host_core_ui.cc`, `dom` = `hostdomain.cc`, `dl` = `host_core_dl.cc`, `cfgov` = `host_core_cfgov.cc`.

| # | Function | Today | Class | Double | Operation (new) |
|---|---|---|---|---|---|
| H1 | List the boot menu | `webnet.cc:432`, `webapi.cc:93` | C | X11 | `menu.list` |
| H2 | Start an entry, with a config or without | `ui:1659`; `webui.cc:292`, `ui:1574` | C | X1 | `menu.start` |
| H3 | Start with a patch | `cfgov:415`, `ui:1212` | P | | `menu.start` (`patch`) |
| H4 | Start in safe mode | `cfgov:427`, `ui:1212` | P | | `menu.start` (`safe`) |
| H5 | Start a stock firmware with its defaults | `cfgov:428`, `ui:1212` | P | | `menu.start` (`defaults`) |
| H6 | Take the settings of another stock firmware | `cfgov:567`, `ui:1212` | P | | `config.take` |
| H7 | Make an entry the auto entry | `ui:1805`; `webui.cc:323`, `ui:1602` | C | X2 | `menu.default` |
| H8 | Move an entry | `ui:1797-1801`; `dom:1385`, `ui:1611` | C | X3 | `menu.move` |
| H9 | Rename an entry | `ui:1815`, `:2021` | P | | `menu.rename` |
| H10 | Remove an entry | `ui:446-454`, `:1807`; `webnet.cc:355-376` | P | X4 | `menu.remove` |
| H11 | Check an entry | `ui:1682` | P | | `menu.check` |
| H12 | Check all that are not ready | `ui:1687`, `host_core_flow_check.h:9` | P | | `menu.check_all` |
| H13 | Add a file to the menu (core, firmware, patch) | `ui:401`; `dom:1408`, `ui:416` | C | X5 | `menu.add` |
| H14 | List the configs of a core | `ui:1148`, `cfgov:333` | P | | `config.list` |
| H15 | Make a config the auto config | `ui:1199`, `cfgov:581` | P | | `config.default` |
| H16 | Rename a config | `ui:1207`, `cfgov:661` | P | | `config.rename` |
| H17 | Delete a config | `ui:1202`, `cfgov:614` | P | | `config.delete` |
| H18 | Make a config | page only: `dom:1320`, `host_core_webcfg.cc:174` | P | X6 | `config.create` |
| H19 | Read and change the settings of a core that is not running | page only: `dom:1342-1358`, `host_core_webcfg.cc:82`, `:174` | P | X6 | `config.get`, `config.set` |
| H20 | Choose the medium of the settings when two fit | `ui:1674` | P | | `settings.pick_medium` |
| H21 | List the media | `host_core_nav.cc:225`; `webnet.cc:434` | C | X12 | `files.media` |
| H22 | List a folder | `host_core_nav.cc:225`; `webapi.cc:218` | C | X12 | `files.list` |
| H23 | Show what a file is | `hc_browse_probe`, only for the row under the cursor | P | | `files.info` |
| H24 | Upload | page only: `webfile.cc:462` | C | | `files.upload` (stream) |
| H25 | Download | page only: `webfile.cc:534` | C | | `files.download` (stream) |
| H26 | Rename a file | page only: `dom:1207-1248` | P | X7 | `files.rename` |
| H27 | New folder | page only: `dom:1207-1248` | P | X7 | `files.mkdir` |
| H28 | Copy | `ui:1739`, `host_core_flow_fileops.cc:149` | P | | `files.copy` |
| H29 | Move | `ui:1741`, `host_core_flow_fileops.cc:149` | P | | `files.move` |
| H30 | Delete | `ui:291`, `host_core_flow_fileops.cc:452` | P | | `files.delete` |
| H31 | Start a file once | `ui:1779` | P | | `files.start` |
| H32 | Convert a firmware (a file with only an application becomes a patch, `host_core_flow_convert.cc:301`) | `ui:1747`, `host_core_flow_convert.h:32` | P | | `firmware.convert` |
| H33 | Restore a firmware | `ui:1756`, `host_core_flow_restore.h:19` | P | | `firmware.restore` |
| H34 | Install a `.txu` | `ui:1760`; `dom:1259`, `hostui.cc:6188` | C | X8 | `firmware.update` |
| H35 | Unzip | `ui:1773`, `host_core_flow_zip.h:21` | P | | an application's action (T324) |
| H36 | Use a folder as MultiCore folder | `ui:1764` | P | | `folder.use` |
| H37 | Format a medium | `ui:1777`, `host_core_flow_format.h:26` | P | | `files.format` |
| H38 | List the cores of the registries | `dl:748`; `dl:1244` | C | X13 | `cores.list` |
| H39 | Install or update a core | `dl:413`, `:977` | K | X9 | `cores.install` |
| H40 | Download only | `dl:413` | K | X9 | `cores.download` |
| H41 | Remove an installed core | `dl:899` (question `HDQ_REMOVE`) | K | X9 | `cores.remove` |
| H42 | Update all | `dl:490` | K | X9 | `cores.update_all` |
| H43 | Read the registries again | `dl:342`, `:363` | K | X9 | `cores.read` |
| H44 | List the registries | `dl:1063-1069`; `dom:1851` | C | X14 | `registry.list` |
| H45 | Add a registry | `ui:735`, `dl:1111` | P | | `registry.add` |
| H46 | Remove a registry | `dl:1081` | K | X9 | `registry.remove` |
| H47 | List the network drives | `ui:845`; `dom:1851` | C | X14 | `netdrive.list` |
| H48 | Add a network drive | `ui:824` | P | | `netdrive.add` |
| H49 | Change a network drive | `ui:824` | K | X9 | `netdrive.set` |
| H50 | Remove a network drive | `ui:845` | K | X9 | `netdrive.remove` |
| H51 | Test a network drive | `ui:845` | K | X9 | `netdrive.test` |
| H52 | List the ROMs each core needs | `host_core_cm.cc`; `host_core_web.cc:27` | C | X15 | `roms.list` |
| H53 | Import ROMs from a folder | `ui:881`, `host_core_flow_roms.h:11` | P | | `roms.import` |
| H54 | Import ROMs that were uploaded | page only: `dom:1284-1305` | C | X10 | `roms.import` |
| H55 | Delete files that belong to no core | `host_core_cm.cc:344`, `host_core_flow_fileops.cc:588` | P | | `roms.clean` |
| H56-H76 | 21 settings with a value: boot, core program, joystick in menus, picture, analogue out, A/V colour, protect flash, FTP, NTP, check the core copy; WiFi radio, DHCP, IP, mask, gateway, DNS; Ethernet DHCP, IP, mask, gateway, DNS | `host_core_model.cc:469-641`; board: `ui:466` | C | X16 | `settings.set` |
| H77-H79 | 3 settings with a value and no `set`: application slot, backup while compacting, show test entries. `field_set` has no case for them and says "no such setting" (`host_core_model.cc:639`) | `ui:466` | P | | `settings.set` |
| H80 | Web PIN | `ui:64`, row `webpin` | P | | `access.pin` |
| H81 | New access key | `ui:62`, row `webkey` | P | | `access.key_new` |
| H82 | Look into a file for the ESP32 | `ui:437`, `host_core_flow_esp.h:16` | P | | `esp.inspect` |
| H83 | MultiCore folder: gather, move | `ui:327`, `host_core_flow_move.h:20` | P | | `folder.move` |
| H84 | Setup | row `setup`, `host_core_wiz.cc` | P | | `setup.start` |
| H85 | Bug report | file: row `report`; download: `webui.cc:257` | C | X17 | `diag.bug_report` |
| H86 | Power cycle | `ui:955`; `webui.cc:334` | C | X18 | `board.power_cycle` |
| H87 | Power off | `ui:955`, `hostui.cc:4070` | P | | `board.power_off` |
| H88 | Format the flash drive | row `format` | P | | `flash.format` |
| H89 | Free lost clusters | `host_core_fh.cc:569` | P | | `flash.free` |
| H90 | Compact | `host_core_fh.cc:587` | P | | `flash.compact` |
| H91 | Delete the core copy | `host_core_fh.cc:619` | P | | `flash.delete_copy` |
| H92 | State of the board | `webui.cc:257`; snapshot | C | X17 | states |
| H93 | State of the flash drive | `host_core_fh.cc:375`; `host_core_web.cc:159`, only while the board shows that tab | P | X14 | states |
| H94 | WiFi: search | `host_core_flow_wifi.cc:826` | P | | `wifi.scan` |
| H95 | WiFi: connect | `host_core_flow_wifi.cc:826` | P | | `wifi.join` |
| H96 | WiFi: last access point | `host_core_flow_wifi.cc:826` | P | | `wifi.last` |
| H97 | WiFi: disconnect | `host_core_flow_wifi.cc:826` | P | | `wifi.disconnect` |
| H98 | WiFi: forget all | `host_core_flow_wifi.cc:893` | P | | `wifi.forget` |
| H99 | Search over everything | `ui:1401-1445` | P | | a client searches the lists |
| H100 | Colour test | `ui:946` | P | | `picture.test` |

**Host: 100 functions. 39 with a call (C), 61 without: 52 through the page (P), 9 only by keys (K).** Of the 100, six are on the page only (H18, H19, H24-H27); H54 is the page's half of H53.

### 1.2 Inventory of the core: what the base gives every core

Files are in `coreapp/src/`. A single core adds its own operations, settings and slots; they come from its library and TOML and are in the register by construction.

| # | Function | Today | Class | Operation (new, if other) |
|---|---|---|---|---|
| C1-C4 | Reset, cold reset, restart, load the ROMs again | `boot.cc:371-374` | C | |
| C5, C6 | Power cycle, power off | `power.cc:46-47` | C | |
| C7, C8 | Read, write memory (where the core has it) | `memops.h:46-47` | C | |
| C9 | Back to the host | `menuctl.cc:4232` | P | `machine.to_host` |
| C10-C15 | Mount, eject, mount a folder, new disk, write back now, state of a slot | `media_block.cc:52-56`, `newdisk.cc:320`, `writeback.cc:490`; slot states | C | |
| C16, C17 | Save, load a config | `mediamounts.cc:1242-1243` | C | |
| C18 | List the configs (only their number is a state, `:1245`) | menu | P | `config.list` |
| C19 | List a folder | menu | P | `files.list` |
| C20-C22 | Copy, move, delete: no arguments, they take the marked files (`libfiles.cc:626-628`) | menu | P | `files.copy`, `.move`, `.delete` with paths; the old `*_job` ones stay for the menu |
| C23 | New folder: takes a name, in the folder of the menu (`libfiles.cc:636`) | menu | P | `files.mkdir`: a `name` with a `/` is a full path, without one it means what it means today |
| C24 | Rename | `libfiles.cc:635` | C | |
| C25 | Set the home folder: the folder of the menu (`libfiles.cc:637`) | menu | P | `files.set_home`, optional `path`; without it as today |
| C26 | Look at a file (text, hex) | menu | P | `files.download` and the client shows it |
| C27 | Open a file with its action | the action's operation with `path` | C | |
| C28-C54 | 27 rows of `coreapp/base_ui.toml` | `settings_ops.cc:390` | C | |
| C55-C58 | Save, discard, back to the host's values, load a file | `settings_ops.cc:392-400` | C | |
| C59 | List the settings | menu | P | list `settings` |
| C60-C68 | Map a pad, open an application, stream start and stop, WiFi on/off, save log, clear log, save EDID, bug report | `padwiz.cc:253-259`, `ops_glue.cc:58`, `netops.cc:353-366`, `diag.cc:254-257` | C | |
| C69 | List the applications | menu | P | `app.list` |
| C70 | State of the machine and the board | `diag.cc:259-274` | C | |
| C71 | Search | menu | P | a client searches the lists |
| C72 | Tour | menu | P | `tour.start` |

**Core: 72 functions, 59 with a call, 13 without.** No `web.*` exists in `coreapp/src` or `uicore/`: the page of a core uses only the service.

**Together 172: 98 with a call, 74 without.** The old draft (T386, 2026-12-30) said 161, 99 and 62.
Why the host differs: it lists starts with a patch, safe mode, defaults, taking settings over, the settings of a core, network drives and
the state of the flash drive, which the old list left out or merged; and 3 of the 24 settings have no working `set`.
For the core the totals are the same, but not the contents: the old list had a monitor and Timewarp. The base has neither; a core brings them with a library (seen in TRX64-Ultimate, not in the
eight core repositories looked at). It also had upload and download, which no core has today (it gets them, 3.2).
Names that end in `.list` are lists (3.2), not operations. Helpers of the menu that stand in the core's register today (`files.nop`, `settings.noop`, `media.poll`, `pad.poll`, `menu.t64` and the like) are not functions: they get the
mark `internal`, are not listed and not counted.
Actions, rows, intents and settings were counted by a script; the class of each function was assigned by reading. It was not measured by calling.

### 1.3 Board and page: separate code for one function

| # | Function | Board | Page or network |
|---|---|---|---|
| X1 | Start | `ui:1659` | `POST /v1/boot` `webui.cc:292` → `hostui.cc` `web_pump` → `HCA_WEB_START` `ui:1574-1601`, with its own rules for the config |
| X2 | Make auto | `ui:1805` | `POST /v1/default` `webui.cc:323` → `HCA_WEB_DEFAULT` `ui:1602` |
| X3 | Move | `ui:1797-1801` | `web.menu.move` `dom:1385-1407` → `HCA_WEB_MOVE` `ui:1611-1623` |
| X4 | Remove | `ui:446-454` | `POST /v1/menu/remove` and `/v1/answer` `webnet.cc:355-376` with a question id of their own (`:344`, `:382`) |
| X5 | Add | `ui:401` | `web.menu.add` `dom:1408-1438` → `dom:1798` → `ui:416`; its own checks (full, double, not there) |
| X6 | Make a config, settings of a core | none | `web.cfg.*` `dom:1314-1359`, screen `hostui.cc:4328-4470` |
| X7 | Rename, new folder | none | `web.fs.*` `dom:1207-1248`, name by `dom:2288` |
| X8 | Update | `ui:1760` | `web.sys.update` `dom:1259-1283` → `hostui.cc:6188` |
| X9 | F5, registries, network drives | keys | the page presses the same keys: `ret`, `d`, `del`, `u` (`host/web/pages.js:79-84`), `r` (`app.js`, `regread`), `del` (`pages.js:157-160`) |
| X10 | ROM import | `ui:881` | `web.sys.romdrop`, `web.sys.roms` `dom:1284-1305`, `:2008` |
| X11 | List the menu | view of the model | `webapi.cc:93`; a third one in `/v1/status` (`webui.cc:257`) |
| X12 | Media, folders | `host_core_nav.cc:225` | `webapi.cc` volumes, `:218` list |
| X13 | List of F5 | `dl:748` | `dl:1244` |
| X14 | Rows and boxes of F8 | `host_core_rows.cc:1082-1140` ff. | `dom:1851`, `host_core_web.cc:159` |
| X15 | ROMs per core | `host_core_cm.cc` | `host_core_web.cc:27` |
| X16 | Change a setting | step: `ui:466` | by name: `host_core_model.cc:469`; the picture a third way: `POST /v1/video` `webui.cc:280` → `HCA_WEB_VIDEO` `ui:1624` |
| X17 | Report, status | row `report`: a file | `GET /v1/report`, `/v1/status` `webui.cc:257` |
| X18 | Power cycle | `ui:955`, asks | `POST /v1/powercycle` `webui.cc:334`, does not ask |

18 pairs. The page also builds functions from steps: a folder is opened one level at a time (`app.js` `cdTo`), a row of an overlay is found by pressing up and down (`app.js` `boardRow`).

**Routes of the host that no declaration knows:** `GET /v1/status`, `/v1/report`, `/v1/ws`, `/v1/web/menu`, `/v1/web/fs/volumes`, `/v1/web/fs/list`, `/v1/web/fs/check`, `/v1/web/registry`,
`/v1/web/roms`, `/v1/web/settings`, `/v1/web/icon` (`webnet.cc:432-456`, `:483-512`); `GET` and `PUT /v1/web/fs/file` (`webfile.cc:462`, `:534`); `POST /v1/video`, `/v1/boot`,
`/v1/menu/remove`, `/v1/default`, `/v1/powercycle` (`webui.cc:280-334`), `/v1/answer` (`webnet.cc:360`). 19 routes.

### 1.4 The ways into a core

All read in `coreapp/src/`. Most already end in the register; that is the good news.

| Way | Ends in | With this spec |
|---|---|---|
| `POST /v1/ops/<name>` | the register; what is destructive asks first (`rest.cc:613-618`) | stays |
| Intent `op` of page and terminal | the register, in the menu's task; asks (`uiapp.cc:1038`) | stays |
| Menu, keyboard shortcuts, volume keys | the register | stays |
| JSON-RPC | the register; refuses what is destructive (`rpc.cc:127`) | stays |
| The Ultimate's addresses (`restx.cc:27-71`) | the register; with the access key **without a question** (`serve_alias`, `consent`) | stays exactly so: T268 D2, Alex 2026-11-28 |
| The Ultimate's DMA service, port 64 (`dmasvc.cc`) | the register, without a question; a switch and a password of its own (`:53`, `:160`) | stays as it is |
| The same service: read a hardware register, read a page of the flash (`dmasvc.cc:263`, `:271`) | read and write directly | stays: part of the Ultimate's protocol, no function of ours |
| `/v1/machine:input` (`restx.cc:645-658`) | keys for the machine, directly | stays: it is typing, not a function |
| `/v1/apps:run_file`, `/v1/apps/<x>:run` | nothing: they only answer that it runs already, or 404 | stay |

What is missing in the core is not a way in, but what lies behind it: the 13 functions of 1.2 without a call, questions that only keys can answer (`uicore/web/core.js:107-108`), and a file copy that only moves on while the menu is open.

**Parts (MECE):**
- **P1 Calls.** All 172 functions are operations, states or lists; one register class for host and core.
- **P2 Questions.** Any client can answer any question of the base: choice, text, hidden text, file or folder.
- **P3 Jobs.** Any client sees the progress and can cancel, also in a core with the menu closed.
- **P4 One path.** Board, page and terminal call the operation; `web.*` and the 18 pairs are gone.
- **P5 In step.** What is started elsewhere is seen on the board, and nothing interrupts the person there.
- **P6 Description.** A client learns everything from the board: operations with help, settings, media, status panels.
- **P7 Staying so.** A check is red when a function or a client leaves the path.

## §2 Scenarios — what proves it is solved

"unit" = a test on the Mac or in CI with the functions the board runs. Each scenario is walked once; a negative control only in S4, where something is erased.

| # | Solves | Scenario | Test |
|---|---|---|---|
| S1 | P1 | Each of the 172 functions is there by name (operation, state or list); the test holds the list | unit, host and core |
| S2 | P1 | `files.copy`, `cores.install`, `config.set`, `wifi.join` by a call do the same on the medium as the board's keys | unit: same start, once by keys, once by the call; media compared |
| S3 | P2 | Copy onto an existing file asks yes, no, all; `wifi.join` without a key asks for hidden text. Answered at the board, by the page, by `curl`; a second answer gets `gone` | unit |
| S4 | P2 | Delete, format, update, restore, everything of the flash, power off and power cycle ask, from the page, the terminal and `/v1/ops`; no answer is no. Format wants the medium's name. Not meant: the Ultimate's addresses with the key and the DMA service (1.4). Control: with the question taken out the test is red | unit |
| S5 | P3 | An install shows its progress in the page and is cancelled there; the partial file is gone. While the flash is written, cancel is refused with a reason | unit; emulator walk |
| S6 | P3 | **In a core, menu closed:** `curl` starts a copy; the answer is a job; the machine keeps running; the progress is read; cancel stops it | unit in `tests/coreapp`; emulator walk |
| S7 | P1, P3 | A slow medium (every read takes a second): a folder list comes, late; a copy answers with a job at once; the board's keys still work | unit |
| S8 | P4, P7 | The page does everything it does today, without `web.*` and without a key for a function; the board's pictures are as before, except D9. The check of D12 reports a made-up action without an operation | page tests; lint; menu simulator; UX review |
| S9 | P5 | A copy started by `curl` shows its bar at the board. While a name is being typed at the board, a list is answered, a changing call gets `busy`, and the typed text stays | unit; emulator walk |
| S10 | P6 | The SDK's minimal core with one `[[panel]]` and one `[[command]]`: panel, command and help come out. No shared file names the core | unit; `tools/check_d24.py` |
| S11 | P1 | A `.u2a` built with SDK 0.10.0 that registers an operation with four arguments loads and runs unchanged | unit: the image of the SDK's example, as it was released |
| S12 | P6 | A core built with SDK 0.10.0: the client works with operations and states and says once what is missing | unit with recorded answers |
| S13 | P1 | While a core runs, a file goes up and comes down again with the same contents; a cut upload leaves no half file under the right name | unit in `tests/coreapp`; board, with S14 |
| S14 | all | Board: S3, S5, S6 and S9 once, with the page in Safari and `curl` beside it | board session |

## §3 Decision

Proposed. The aim is few new parts: most of what is needed exists in the core already and only the host lacks it.

### 3.1 One register

- **D1 The host uses the core's register.** It gets an `OpRegistry` of its own. The class is part of the host already: F5 and Unzip each hold one (`regload.cc:38`, `host_core_flow_zip.cc:47`). **No file moves.** The two list functions of `rest.cc`
  (`:206-250`) go into `svc.cc`, so that the host can use them.
- **D2 The register does not change.** `ops.h` stays as it is, in its place, with four arguments per operation. So every `.u2a` runs as before, and no version goes up for this. (More arguments would shift the fields of `OpArgs` and break them.)
  - The two operations that need more, a network drive (nine fields) and the fields of a patch, take one text argument `fields` with a line `name=value` for each.
  - An argument may be left out if the description says so; the service fills in an empty text or 0 before it calls.
- **D3 The description stands beside the register,** in a small table by operation name: title, one line of help, short word for the terminal, how many arguments may be left out, and the marks `asks`, `job`, `internal`. The host and the base fill it in code.
  A core writes `[[command]] op, title, help, word` in its TOML. An operation without a description is shown by its name.
  - `asks` of a core is what the base knows today (`uiapp.cc:163-215`); there is no second list.
  - The short word begins with its sign, `/start` or `!copy`; `*` marks the one operation that takes a whole line (a monitor). If two operations have the same word, the first one keeps it; the other is reached by its name.
- **D4 Same function, same name.** The host takes the core's names: `files.rename`, `settings.set`, `diag.bug_report`, `board.power_cycle`, `board.power_off` (`power.h:15-16`). Calls that work today keep working (1.2, C20-C25).

### 3.2 What a client can ask

| Address | Gives |
|---|---|
| `GET /v1/info` | what runs. The number `api` that is there already (`rest.cc:547`) becomes 2 |
| `GET /v1/ops`, `POST /v1/ops/<name>` | operations with their description; the call |
| `GET /v1/state` | named values |
| `GET /v1/list/<name>` | **new:** a list in parts, written straight into the answer as `list_ops` does it: `from` in, `next` out |
| `/v1/ui/ws`, `/v1/ui/state`, `/v1/ui/intent` | as today: events, the open question, the running job; `answer` and `cancel` are intents already (`uic_net.cc:162`) |
| `GET`, `PUT /v1/web/fs/file` | upload and download, as today in the host; **new in a core**, while it runs |

Lists of the host: `menu`, `media`, `files`, `cores`, `registry`, `netdrives`, `roms`, `configs`, `wifi`, `settings`, `panels`. Of a core: `media`, `files`, `configs`, `apps`, `settings`, `panels`. `media` is one list: drives of the board and slots of
the machine, told apart by a field. The writers exist for most of them (X11-X15); of each pair one stays.

An operation still answers with at most a sentence (`OP_MSG_MAX`, 240 bytes) and 256 bytes of data; whoever wants more asks a list.
The arguments of an intent grow from 320 to 640 bytes (`uicore/uic.h:93`). That is what the parser of a call holds: 640 bytes and 8 names (`coreapp/src/svcjson.h:10-12`). Two paths of the length the page allows (220, `webapi.cc`) fit. Longer calls are refused, as today.

The old addresses of the host (`/v1/boot`, `/v1/default`, `/v1/video`, `/v1/powercycle`, `/v1/status`, `/v1/report`) stay as other names for the operations, because scripts may use them. `/v1/powercycle` asks from now on. `/v1/web/*` goes,
except the file address above.

### 3.3 Board, page and terminal are clients

- **D5 A key becomes a call.** The board's screen turns DEL on `a.d64` into `files.delete` with the path. Page and terminal send the same. Only navigation stays with the screen: cursor, tabs, pages, scrolling.
- **D6 `web.*` disappears:** `web_op`, `web_sys_op`, `web_cfg_op`, `web_fs_op`, the four intents `web.*`, `web_apply` and the 18 pairs of 1.3. Of each pair the board's code stays and takes arguments.
- **D7 Three kinds of call,** because a request waits at most 3 s for the UI task (`uic_net.cc`, `uic_submit`):
  - **States, folders and media** are read on the task that asks. They do not wait for the UI. A slow medium makes only this client wait.
    The host's list `files` has 100 entries a page; a later page (`from=N`) reads the folder again for each page before it, so the end of a large folder on a slow medium takes long.
  - **Lists that read a model of the host** (`cores`, `registry`, `netdrives`, `roms`, `settings`, `menu`, `configs`, `wifi`, `panels`) keep the hand-over to the UI task that the page uses today (`hostapi_web_read`, `hostdomain.cc:1956`), with its answer "busy" after 6 s.
  - **Short changes** (a setting, the order of the menu) run in the UI task and answer when done.
  - **Everything that works on a medium, the network or the flash for longer** starts a job and answers `job` at once.
    A core names the job id only in the answer over REST (`POST /v1/ops/<name>`); an intent of the page gets "taken" and finds the job in the state.
  In a core, short calls run as they do today (`rest.cc:626`), so a mount works with the menu closed.

### 3.4 Questions and jobs

**Counted (all flows of the host read, 2026-12-30):** a person has to decide in **67** places after a start. **26** of them ask for something that becomes an argument (WiFi 4, network drive 9, folder 4, patch 2, texts 3, and four single ones). **3** belong to the
setup. **38** are real questions and remain. "Any key returns" is not counted.

- **D8 A question has a kind.** `choice` with up to six answers, a list to pick from, `text` (hidden or not), `file`, `folder`. The intent `answer` carries the id of the answer or a text, never a key. A question that writes or erases takes only an
  answer with its id (`q`). Yes and no stay valid answers, so an open page of today goes on. The first answer closes the question everywhere.
  - **Host:** the flows ask through one function of `HcFlowEnv` instead of drawing and reading keys. An argument that is given is not asked for. A few places stop and wait for a key (`confirm_full`, `start_fail` in `hostui.cc`, the bar of a copy in `fileops.cc:58-85`):
    there the same function looks for an answer or a cancel from outside too.
  - **Core:** the dialogs exist (`appdlg.h:25`: buttons, choose, text, pick file, pick folder). The answer sets the row or the text and confirms. The editable list (`DK_EDIT`) of an application is shown from `/v1/ui/state`, and a client passes on the person's own arrow keys and RETURN, as the page does (`uiapp.cc:575-600`, `:986`).
- **Jobs.** One at a time, as today; a second one gets `busy`. The running job stands in `/v1/ui/state` and in the events, with step, done and total. `cancel` ends it, or says why not.
  - **Host:** the flows are steps already (`HcJob::step`).
  - **Core:** the copy is a chain of steps too (`job_step`, `libfiles.cc:310`), but the menu drives it. The UI service drives it from now on (`uiapp.cc`, `tick`), menu open or closed; the menu only shows it. `cancel` sets `c->job_cancel`, as the menu's key does.

### 3.5 In step with the board (T360 D13)

| At the board | Reading | Changing something |
|---|---|---|
| Menu open, nothing asked | answered, the board does not move; a list of the host's models can answer `busy` after 6 s (D7) | the board shows the page, the row or the job, as if it had been done there |
| A question, a text field or a job is open | answered | `busy`, with the words of what is open. A client may answer the question or cancel the job. What is typed at the board stays |
| A core runs, menu closed | answered | runs, the menu stays closed. Only a question opens it |

- **D9 The board gets what only the page has:** rename and new folder in F3, new config and the settings of a core in the config list. This follows from Alex's "I do not want a single function to hang only on the UI." Upload and download stay without a key: the board has no files of its own to send.

### 3.6 Status panels

- **D10 A core names its panels in its `desc.toml`:**

```toml
[[panel]]
title = "DRIVES"
rows = [
  { label = "Drive 8", state = "drive8.image" },
  { label = "Speed",   setting = "CPU Speed" },
]
```

  A row is a state or a setting. A path is shown as the file's name; `hex = 4` shows a number in hex. The order is the order in the file. Up to six panels with six rows. The list `panels` gives title, labels and values; a client asks for it about once a second. (Names in the example are drafts.)
- **D11 The host has its own** in `host/app/panels.toml`: board, media, network, flash drive. A core without `[[panel]]` gets two from the base: MACHINE and MEDIA.
- **What cores can deliver today:** the base has 64 state names (media, network, WiFi, streams, pads, USB, picture line, uptime), the slots of the core on top. Eight cores were looked at: each adds what is in its slots; none has CPU registers, a raster line, a drive LED or a track.
  A core that can read such a value registers a state for it in its library, as it can today. Where the gateware gives no value, the panel has none.
- **Old and new together.** Host and core never talk to each other; only the client sees both. `api` = 1: the client uses operations and states, shows names instead of titles, and says once `This core was built with an older SDK: lists and settings only in its menu.`
  A host before this release: `This host needs an update for the terminal.` A new core under an old host works as today.

### 3.7 The check, and the memory

- **D12 `tools/check_one_interface.py`** in lint, with one list file. Red when an action or intent of the host is neither navigation nor names an operation; when `web.` stands as an operation name in the code or a page; when an address in `webnet.cc`, `webui.cc`, `rest.cc`,
  `restx.cc`, `rpc.cc` or `dmasvc.cc` is not in the list (1.4 and 3.2). S1 does the rest.

| Image | Now, bytes | Left, 50T | Left, 100T |
|---|---|---|---|
| Host, packed (development build of 2026-12-29) | 1,214,828 | 751,240 | 620,168 |
| Shared core application, same day | 1,723,024 | 243,044 | 111,972 |

Read with `tools/check_app_size.py` from builds that were there; "left" is calculated. More in the host: about 20-30 KB packed (**estimate**: 61 new calls, texts, minus the double code). More in the core: about 10 KB (**estimate**).
Memory while running: about 5 KB for the host's register and 2.5 KB for the longer arguments (calculated, 8 x 320). How much the host has free is **not known**; the heap is 8 MB by default (`configTOTAL_HEAP_SIZE`), and one line in the bug report shows it after W1.
The room of each core repository's own application was not measured; the SDK's size check is red there if it does not fit.

### 3.8 Work packages, in order

Every package is built and merged in trx64-mc/sdk-foundation first and comes here with `tools/foundation_sync.py`. **Only here** are: the pages (`host/web/`), the TOML files of the host (`host/app/*.toml`, `host/app/menu/`), `tests/hostapp/` and the documents.
`tools/descrec.py` (for `[[panel]]` and `[[command]]`) and the check exist in both and are changed in both.

| # | Work | Scenarios |
|---|---|---|
| W1 | The host's register, description, `/v1/ops`, `/v1/state`, `/v1/list` | S1 (lists), S7, S11 |
| W2 | Questions and jobs, in the host and in the core | S3, S4, S5, S6, S9 |
| W3 | The host's 61 functions without a call; the board's keys call operations; the list `configs` gets the patches, through the check of T392 | S1, S2, S8 (board) |
| W4 | The page calls only operations; `web.*` and the pairs go; the check | S8 |
| W5 | Core: the 13 functions, lists, panels, files up and down; a new SDK release | S1, S10, S12, S13 |
| W6 | Every core in trx64-mc built with that SDK, each with its panels: application only, no gateware; the copies of `test_uicover.cc` in the core repositories take the case of the internal operations from `cores/diag/app/tests` (built 12-30), and `units.sh` links `appdlg.cc`. TRX64-Ultimate by its own decision | S10 per core |
| W7 | Board session, manual, SDK documents | S14 |

The terminal (T386) can start after W2.

## §4 Out

Nothing is decided to be out. Proposals:
- **Proposal A, out:** CPU registers where the gateware has no register for them. One ticket per core that wants it.
- **Proposal B, out:** the method table of the C64RE runtime (`rpccontract.cc`) stays as it is.
- **Proposal C, out:** TRX64-Ultimate and stock firmware get nothing from here by themselves (T192 D22 for the stock ones).

## §5 Decisions taken while building

**W1, the host's half (2026-12-30).** `hostops.cc` (10 operations and their description), `hostlists.cc` (10 lists), `hoststates.cc` (16 states), the addresses in `webnet.cc`. Calls go through `HostDomain::do_op`, the one door.

- **Operations:** `menu.start`, `menu.default`, `menu.move`, `menu.add`, `menu.remove`, `firmware.update`, `roms.import`, `settings.set`, `diag.bug_report`, `board.power_cycle`. An entry is named by its id in the list `menu`; after a change of the list the old id gets 404.
- **Lists:** `menu`, `media`, `files`, `cores`, `registry`, `netdrives`, `roms`, `configs`, `wifi`, `settings`. `roms` and `configs` need `entry=<id>`, `files` needs `path=`. `panels` comes with W5.
- **One writer per row:** the list and the page's old address call the same function; the old address keeps its form.
- **A question before an operation** (`hostapi_op_confirmed`): the handler checks its arguments, then asks. The call gets 202 and the question's id; after a yes the same operation runs again. The result then stands as the note at the board, because the call has its answer already.
- **`POST /v1/powercycle` asks,** also through the old mailbox: 202 with the question's id. Nothing in `host/web/` calls this address.
- **Busy (3.5):** the answer names what is open: the question's text, the field's title, the job's title. A page or overlay open over the menu counts too.
- **`menu.add` begins its job with the reply,** so the reply can name it; before, the job began one pass later.
- **`settings.set`** takes the application slot as its number of clusters, the backup place as `ddr2` or `medium`, the test entries as `on` or `off`. A value the setting refuses is 409, an unknown name 404.
- **`flash.free_run`** is empty until F8's Flash tab was opened: reading the drive takes too long for a state.
- **Tests:** `tests/hostapp/test_hostops.cc` runs over HTTP on the rig of the render bench (S7 and the lists and operations of this package from S1); `test_webnet.cc` has the access key.
- **Open from W1:** the line with the free heap in the bug report (3.7).

**W2, questions and jobs in the host (2026-12-30).** 12 more operations, 22 in all.

- **Operations:** `files.copy` and `files.move` (`from`, `to`: a folder or a full path), `files.delete` (`path`), `files.format` (`medium`), `wifi.join` (`ssid`, `key` may be left out),
  `cores.install` (`id` of the list `cores`), `board.power_off`, `firmware.restore`, `flash.format`, `flash.free`, `flash.compact`, `flash.delete_copy`. Each runs the code of the board's keys with arguments instead of the cursor.
- **A page says its answers** (`HcPage`: `hp_choice`, `hp_yesno`, `hp_ok`, input, rows). The service reports them as a question of the kind choice, list or text; an answer presses that choice's key at the board. A client never names a key.
- **No answer is no,** after 60 s, for a question that writes in a flow that an operation started, as long as that flow has written nothing. A text, a list and the page after a write that failed ("Write again") have no clock.
- **`files.copy` onto a file asks yes or no.** One call is one file.
- **`wifi.join` without a key** asks for a hidden text. The key is not in the state, the events or the log. An access point the last scan did not show is taken as WPA2, as the board's manual entry does. The job ends when the module has the order; how the joining went is in the state of the WiFi.
- **`cores.install` needs the registries read** (F5 was open once), else 409. When no medium holds cores, the medium is the question. A locked host update asks for the unlock first.
- **F5's questions, the picture's question and the pages of the setup** are reported too. The settings, picture mode and config overlays are pages with keys of their own, not questions.
- **Main loop:** while a job runs the service is served before each step of it. An operation gets `busy`, a list is read, an answer and a cancel arrive.
- **Page:** it draws a question's own answers. A question that a dialog or F5 shows already is not repeated in the banner.
- **Tests:** `tests/hostapp/test_hostops.cc`, all over HTTP: S3, S4 with its control (unit `hostops_noask` in `tests/hostapp/render/run.sh`), S5, S9.
- **A pick list's rows** can still be chosen with `select` and `activate`, as the page does; the list is a question besides. An operation refused by an open text field answers `busy`, before it was `blocked`.
- **Registry app:** `fileops.h` changed, so its boundary stamp `REGAPP_ABI` is a new one: host and registry app come from the same build.
- **Open:** `tools/check_d24.py` is red: the operation names `diag.*` in `coreapp/src/opdesc.cc` read like the core id `diag`. A ledger line needs Alex's decision.
- **Open:** does `all` belong on the host? T386 D7 resolves `*` in the client, one call per file.
- **Open:** `"yes":true` in a call (§6) is not built.

**W2, the core's half (2026-12-30).** Built in trx64-mc/sdk-foundation, here by the sync.

- **File jobs by path:** `files.copy`, `files.move` and `files.delete` run as jobs with the menu closed; the call names the job, cancel stops it.
- **Questions of all kinds** (choice, list, text) with ids, answered at the board, by the page or by a call.
- **Lists:** `settings`, `configs`, `media`, `apps`, `files`.
- **Copy over a file:** the copy is written beside it (`.part`), synced, and takes its place; the old file waits as `.old` until then and goes last. A cancel, a full medium or a pulled stick leaves the old file.
- **Refused by path:** one file under two spellings (`//`, letter case, a slash or a dot at the end, a FAT short name), a path with `..`, and the host's own files (`hostown.h`, now in `coreapp/src`, one rule for host and core).
- **S11** is proven with the declarations of SDK 0.10.0 compiled against the new base, **not** with an image as it was released.
- **`service.state` over RPC** now comes in parts, because it no longer fits one answer.

**W3, the host's functions without a call (2026-12-30, built; not on a board).**

- **39 more operations** in `hostops.cc`, 61 in all: the entries (`menu.rename`, `.check`, `.check_all`), `config.*`, `settings.pick_medium`, `files.info`, `.rename`, `.mkdir`, `.start`, `.unzip`, `firmware.convert`, `folder.*`,
  `cores.download`, `.remove`, `.update_all`, `.read`, `registry.*`, `netdrive.*`, `roms.clean`, `access.*`, `esp.inspect`, `setup.start`, `picture.test`, `wifi.scan`, `.last`, `.disconnect`, `.forget`.
- **`menu.start` and `files.start`** take `config`, `patch` or `mode` (`safe`, `defaults`, `plain` = without the auto config): an operation has four arguments (D2).
- **Lists:** `configs` has the patches and looks for changed ones first (T392's `hc_txp_changed()`), `config` the settings of a core, `flash` the four lines of F8 > Flash (H93).
- **A key of the board calls `hostops_board()`** (`hostkeys.h`): the same handler, without a second question; the board shows the result in its own way. This holds for the config overlay (auto, delete, rename, take over), F3 (A, C, M, H, F, P
  on a `.txp`), F7 (rename, order), the rows of F8 and its questions, F5 (install, download, remove, update all, read), Cores and ROMs, the form of a network drive, the colour test, the setup and the choice of the settings medium.
- **One implementation:** auto, rename and delete of a config are `hc_config_change()`; the second one in `host_core_webcfg.cc` is gone. The sentence of a changed setting comes from the setting, for the board and for a call.
- **An operation on configs** also takes the path of a file, because the File Browser opens the overlay for a core that is not in the menu; so do the lists `configs` and `config`.
- **`menu.add` with a `.txp`** registers the patch, as P does; a patch of that file name is asked about.
- **`roms.clean`** looks in its job, not in the call: the reply comes at once, the question follows when something was found.
- **`cores.read` outside F5:** the idle timer does not close the registry client while it reads, and counts from the end of the reading.
- **S2:** `test_hostops` does the same action once by keys and once by the call and compares the media, the menu and the rows: configs, copy, move, delete, add, register, convert, unzip, F5's four, F7's five, eleven rows of F8, the form of a
  network drive. The board's `config.set` has no key before D9. `wifi.join` is compared through the module's calls: by the call in `test_hostops`, by keys in `test_hostwifi`.
- **Not carried out by the Mac rig:** the move behind `folder.use` and `folder.move` (only the first page is compared), the settings of a stock firmware (`config.take` ends at a stand-in), the answer of
  `settings.pick_medium` (`test_hostcore` has it).
- **`wifi.forget`** is the operation for an intent of that name too: its question is the operation's own (RETURN or `<-`), no longer the armed F of the WiFi page; it opens over a folder pick or Cores and ROMs, and they are there again afterwards.
- **Not an operation:** the search again inside the WiFi page and a connection picked in its list; they end in the same functions as `wifi.scan` and `wifi.join`.
- **The new keys of D9:** built, see **D9 (2026-12-31)** below.

**D9 (2026-12-31, built; not on a board; decided while building, for Alex to see).**

- **F3:** `E` rename (a file or folder), `N` new folder (in the folder shown). `R` is restore and `C` copy there, so rename has a letter of its own. `SPACE`, `C= A`, `C= N` stay for T393.
- **Config list:** `N` new config (from the saved settings, as the page's), `S` settings (on `No config`: the saved settings; on a config: its own). Intents `browse.rename`, `browse.mkdir`, `config.create`, `config.settings`.
- **One path:** the board's name field calls `files.rename`, `files.mkdir`, `config.create`; the settings list writes through `config.set`. The second path to rename and new folder (`hostapi_name_commit` called by the screen) is gone.
- **What was there and is used:** the name field and the settings overlay, which nothing opened since W4. Its legend says `<-` instead of ESC.
- **Foot:** the File Browser's keys no longer fit one line at 960 (they did not with `+/- page` before either): a foot wider than the line takes two, inside the same bar. While a name is typed the foot says `RETURN saves    <- cancels`.
- Upload and download stay without a key (D9).

**Review of W1 and W2 (2026-12-30).** Repaired, beside the points above:

- **`flash.free` and `flash.compact`** read the drive and give the board's reason (nothing to do, damaged) before they ask.
- **The menu's own operations** (`OD_INTERNAL`) are not there for REST, RPC and an intent: 404, -32601, `gone`. A test of a core repository that calls `settings.reset_defaults` or `files.delete_job` takes `settings.reset_to_host` or
  `files.delete` with its next SDK.
- **Texts:** a question holds 200 characters, a longer file name loses its beginning; the name of an access point is not cut at a slash.
- **A job that can no longer be cancelled** says so with an event of its own. An operation or a state too long for a page stands there by its name with `"cut":true`, and the list goes on.
- **Tests:** `test_jobs389.cc` (control `fj_inplace`), `test_lists389.cc`, `test_uicore.cc`, `test_hostops.cc` (control `hostops_clock`: the repair page waits for minutes, for an update and a restore).

**W4 (2026-12-30): the page calls only operations** (decided while building, for Alex to see).

- **Reads:** the page takes the lists. `/v1/web/menu`, `/v1/web/fs/volumes`, `/v1/web/fs/list`, `/v1/web/registry`, `/v1/web/roms` and `/v1/web/settings` are gone (404): each was a second way to what `menu`, `media`, `files`,
  `cores`, `roms`, `settings` and the new list `f8` (F8's tabs, order and boxes) say. Three stay, because no list can say them: `/v1/web/icon`, `/v1/web/fs/check`, `/v1/web/fs/file`. `/v1/boot`, `/default`, `/video`,
  `/powercycle`, `/status`, `/report`, `/v1/menu/remove` and `/v1/answer` answer as before (`/v1/menu/remove` calls `menu.remove`).
- **Lists say more, for the page and every other client:** `menu` `boot`; `cores` the state of the read, its step, the gate and the sources; `configs` `safe`, `stock` and `from` (whose settings can be taken over);
  `settings` the `choices` of every setting that is picked from a list.
- **New operation `roms.drop {path: <drive>}`** (the empty folder dropped ROM files are uploaded into); `roms.import` of that folder removes it, as the page's own command did.
- **What the board's screen did for the page, the page does itself now** with its own dialogs: rename (menu entry, config, file), new folder, new config, a core's settings, copy and move (folder chosen in the page),
  ROM import and ESP32 inspect from F3. These no longer open on the board's screen; questions (delete, remove) and jobs still show on both.
- **Still mirrored from the board** (they are screens, not functions): the cursor and the tabs, a config list the board opened (pick is an answer; `Manage` closes it and opens the page's dialog), a pick the board started, the
  setup wizard, the picture modes, the colours, the search.
- **`"yes":true`** (§6): a member of the call's arguments (`POST /v1/ops/<name>`, the intent `op`, RPC on host and core) or `"yes":true` beside them. It answers only the confirmation of the call. It does not count for
  `firmware.*`, `flash.*`, `files.format` and any call that names a path on the flash (`/Flash`): the question opens as before. A question of a job is never answered by it.
- **The check:** `tools/check_one_interface.py`, list `tools/one_interface.txt`, in lint (group `sdk`).

**W5, the core (2026-12-30, built; not on a board).** In trx64-mc/sdk-foundation, here by the sync; the host's `panels.toml` is made here.

- **Decided while building, for Alex to see: record 12, not record 6.** Panels and commands go into a `.cor` record of their own (manifest `ui_size`, `ui_sha256`). Reason: host 0.4.0 refuses a description with a section it does not know
  (`descrec.cc` of v0.4.0), and it reads record 6; it skips a record type it does not know. Record 6 is byte for byte what it was.
- **Panels:** `[[panel]]` and `[[command]]` of `desc.toml`; the list `panels` in core and host; the host's four from `host/app/panels.toml`, linked by `app_build.py` as text (`app_panels[]`). A secret setting shows `set`.
- **The 13 functions:** `machine.to_host` and `tour.start` are new operations; `files.mkdir` takes a whole path, `files.set_home` an optional one; the lists were built with W2; C26 is the file route; C71 is the client's.
- **Decided while building, for Alex to see:** `machine.to_host` answers first and leaves half a second later; media that cannot be written back keep the core. `tour.start` opens the menu at the board.
- **Files:** `webfile.cc` moved to `coreapp/src`, one code for host and core; a core serves it by `webcore.cc` (block `web`). A core with `no_network` has none.
- **Also:** descriptions for the operations of `cbm1541.cc`; `size`, `contents` and `free` on the drives of the list `media`; #563: `ops_of` gives every core app the diagnostics.
- **S12:** the board's half is `api` in `/v1/info` (built with W1/W2); the client's sentence is tested in the client's repository, not here.
- **Not done:** no SDK release (with W6 or later). The core repositories take panels and commands with W6.
- **Decided while building, for Alex to see:** the row "Up" of MACHINE reads a new state `machine.uptime`, so that no generic file names `diag` (D24); `tools/core_names_ledger.txt` has three lines for the `diag.*` operation names
  in shared tests; the tests' "unknown record" is type 13 now.
- **Tests (2026-12-30, on a Mac and the builder, not on a board):** `dev.sh test` (fast tier) green, `test_hostops` 498 checks, `dev.sh riscv` green, the `diag` app links from the new SDK package.

**W4, the page run in a browser (2026-12-31)** (decided while building, for Alex to see). Every view walked at 1440 and 390 px against the mock (`tests/hostweb/views.py`, Playwright image on the Mac, `HOSTWEB_LOCAL=1`):
248 checks pass, no console error but the 404 of a core without an icon. The emulator scripts (`emu_web.py`, `emu_host040.py`, `emu_t379.py`) speak the new calls and were not run; `emu_web.py` no longer walks the board's
own settings overlay (its step (k) uses the page's sheet).

- Page fault: "Clear default" was offered and did nothing (`menu.default` only sets); the default entry's button now reads "Default" and is off.
- Page fault: at 390 px the config list squeezed a config's name to one letter a line and cut off "Settings"; its buttons now wrap below the name.
- Page fault: the access points stood side by side in a form with both "Cancel" and "Close"; they are rows with "Join" in a sheet with "Close".
- Page fault: after a reconnect the page still asked the removed `/v1/web/fs/volumes`; it asks the list `media`.

**The page in a browser against the real host image (2026-12-31, ue2emu).** What the walk found and what became of it:
- Tick boxes, the upload field and picking a target folder did not work (wrong place of an argument; a redraw replaced the open file field; opening a folder ended the pick): fixed.
- A core downloaded from the page ended itself after 60 s when the page "Where do the cores go?" had been answered first: the answered page was read as a question again and its
  time ran out to "no". Now a page is no question any more once the work runs (`hostapi_progress` in `hostdomain.cc`), for every flow that asks first and works then. Case in `test_hostops`.
- `folder.use` with a drive itself (`/Usb0`) was refused from the page; now accepted as at the board.
- Left: the revision of the state rises at every pass while nothing happens (cause not found; the page draws only what changed). Not tried: joining a WiFi network, dragging a row.

## §6 Question for Alex

**Decided: yes, a call may bring `"yes":true` along, except for update, restore, format and everything on the flash** (Alex, 2026-12-30: "Ja, darfst du so starten", to the five assumptions named before the night).

1. May a script give the answer with the call (`"yes":true`), except for update, restore, format and everything on the flash? yes/no. Suggested: yes.

### 6.1 Not established

- Free memory of the host while it runs.
- Whether scripts of testers use the old addresses. They stay, so it does no harm.
- The class of each function in 1.1 and 1.2 comes from reading, not from calling.

**Review of W3 (2026-12-30, one review agent, read only; all five findings fixed in the same change).** F8 `MultiCore folder` did nothing: `folder.move` was called with an
empty path, which its argument type refuses; the path is plain text now and may be empty (test in `test_hostops`). A key whose operation refuses before it made a note now
shows the operation's sentence (`key_op` in `host_core_ui.cc`; before, the folder pick, deleting in F3 and a start from the config overlay could end without a word). The list
`configs` names a patch as `config.default` and `menu.start` take it (`@<file>`). A start called from outside runs only when the row still holds the same entry.
**Board test, 2026-12-31** (Alex, host 3a095712, cores with SDK 0.11.0, XC7A50T): the bug report from F8 of a core (#563) is written and its file named: PASS. The cores start with their settings and ROMs.
