# 4. Boot menu (F1)

## 4.1 General

4.1.1 The host application is the program in the board's flash that runs after power-on. It has five views. Each view has
a key on the C64 keyboard and in the navigation bar on the left of the screen:

| Key | View | Chapter |
|---|---|---|
| **F1** | Boot menu | 4 |
| **F3** | File Browser | 5 |
| **F5** | Download | 6 |
| **F6** | Apps (a page, 5.11; only with an application that asks for it, as the terminal of 5.12) | 5 |
| **F7** | Edit menu | 7 |
| **F8** (**SHIFT** + **F7**) | System | 8 |

4.1.2 The footer line names the keys of the selected view. The footer changes with the selection in the File Browser.

4.1.2a **<-** is the key at the top left of the C64 keyboard; it goes back and cancels everywhere. On a USB keyboard press **ESC**. The screens write it `<-`, as the cores' menus do.

4.1.3 The key **V** works in every view. It opens the Picture page (8.4, 4.4.3).

4.1.4 The host application starts a core without the menu when the boot behaviour is `Auto` and an auto core is set, or `Last` and a last core is recorded (8.2, 4.7). The menu
shows when the boot behaviour is `Menu`, when you hold **C=** or the fire button of joystick port 1 during the start, when a core
asks for it, or when the core to start cannot start.

4.1.5 The header shows up to five chips (a narrow canvas, 480p, leaves the `app` chip out). Left to right:

| Chip | Meaning |
|---|---|
| `app <version>` | Version of the host application: `0.2.0+<commit>` for a build of `main` (SemVer from the file `VERSION`), `<branch>@<commit>` for a test build, `0.2.0` for a release (T172) |
| `host <version>` | Version of the running host bitstream (a release: `0.3.0`). A test build adds the host key: `host <version> / <8 digits>`. There is no separate `contract` chip |
| `SD` | Only while an SD card is in (green); without a card there is no chip |
| `USB` | Green when a USB medium is present |
| `LAN <address>`, `WiFi <address>` or `no network` | The address of the cable (first) or of the WiFi. Green with an address |

## 4.2 Page layout

4.2.1 The page shows as many entries as fit (9 at 960 x 540, 4.10); **+** pages down and **-** pages up through a longer list. The page has the sub line `Pick a core.` The title bar shows the position (`1-5 of 12`) when the list is longer than
the window.

![The boot menu with twenty cores: the first is the auto entry and selected](img/host-boot-menu.png)

*Figure 4-1. F1 Boot menu, the first nine of twenty cores. The first is the auto entry and selected (RETURN starts it). The sub line is `Pick a core.` and there is no countdown line: nothing starts from the menu by itself (4.6).*

4.2.2 Each entry is one line. From the left:

| Part | Content |
|---|---|
| Picture | The 32 x 32 logo of the core. Without a logo: the core's short name (`short` in its `core.toml`, at most 4 characters), else the first four letters and digits of the name, or `FW` for a full firmware |
| Name | The name stored in `menu.cfg` (7.3). A name that does not fit is cut in the middle with `...` |
| `C` | The core has configs (the **RIGHT** key opens them, 4.11). The count shows in the config list, not in the row |
| `auto` | The entry that starts at power-on with the boot behaviour `Auto`. Only that row shows it |
| Pictogram | The state of the file (4.3): a green circle with a check mark, a yellow circle with a question mark, or a red circle with a cross |
| Version | The version of a `.cor` (`0.9.0`, without a leading `v`) or `full firmware`. The pictogram stands directly beside it |

4.2.2a The word of the state of the selected entry (4.3) shows in the status line under the list. When the selected entry has an auto config (a config marked auto, or a patch that fits), the line goes on
with ` - RETURN starts with: <config>`; an entry without one shows the word alone. The path of an entry shows in
the Edit menu (7.1), not here.

4.2.3 The note line shows the result of the last action.

4.2.4 With no entries, the page shows `No cores yet. Press F5 to download one, or F3 to add a .cor or .cfw from a card or stick.` (Figure 4-2).

![The boot menu with no entry: it tells you to download a core (F5) or add one from a card or stick (F3)](img/host-menu-empty.png)

*Figure 4-2. F1 Boot menu with no entry.*

## 4.3 Badges

4.3.1 The state of the file of the entry shows as a pictogram in the row (green: `hash ok`, `ready`, `backup`, `foreign`; yellow: `changed` and `?`, check it with **R**; red: every other badge, including `missing`) and as the word below in the status line. The word is the badge. The host checks the files one entry at a time, in the
background. A badge shows `?` until the host has looked at the entry.

| Badge | Colour | Meaning | Starts |
|---|---|---|---|
| `ready` | green | A large `.cor` or a full firmware (`.cfw`, `.ue2`) that the host can start; for a `.cor` the file is the one that was checked when it was added | Yes |
| `backup` | green | A large `.cor` that is a backup of this board's flash | Yes |
| `foreign` | amber | A large `.cor` made on this board from a vendor firmware (13.5) | Yes |
| `changed` | amber | The file differs from the file that was added (size, date or header). The host checks the file during the start | Yes |
| `missing` | amber | The medium or the file is not there | No |
| `unusable` | amber | The host refused the `.cfw` or `.ue2`. The File Browser says why (5.4) | No |
| `partial core (0.3.x)` | amber | The `.cor` holds a partial bitstream of 0.3.x. This host starts large cores only | No |
| `damaged` | red | The file is not a usable bundle | No |
| `?` | grey | Not looked at yet | Yes |

4.3.2 Press **R** on an entry to run the full check again (4.4.2). A `changed` entry is accepted again by **R**.

4.3.3 An entry that does not start shows the note `this entry cannot be started (see its badge)` when you press
**RETURN**.

4.3.4 A partial `.cor` from 0.3.x does not start on a host of 0.4.x. Install its large version (F5 Download, chapter 6) and remove the old entry (7.2).

4.3.5 The host looks at a `missing` entry again when a medium appears.

## 4.4 Keys

4.4.1 Keys of the Boot menu:

| Key | Action |
|---|---|
| **UP**, **DOWN** | Select an entry |
| **RETURN** | Start the selected entry (4.5); with its auto config when it has one (4.11) |
| **R** | Check the selected entry again (4.4.2) |
| **SHIFT** + **R** | Check all entries that are not green (4.4.5) |
| **RIGHT** | Open the configs of the core (4.11). Only when the core has configs |
| **+**, **-** | One page down, one page up |
| **CLR/HOME** (USB keyboard: **Home**) | The first entry |
| **SHIFT** + **+**, **SHIFT** + **-** | Four pages down, four pages up (to the last or the first row at the end). On a USB keyboard **SHIFT** with the key of **+** or **-**; the bare keys page as before |
| **V** | Open the Picture page (4.4.3) |
| **C=** + **SPACE** | Open the search (4.4.4) |
| **F3**, **F5**, **F7**, **F8** | Other view |
| **F6** | The page Apps, when there is one (5.11) |

4.4.2 **R** reads the whole file, calculates the SHA-256 and stores the size, date and header of the file again in
`boot.cfg`. The result shows in the note line and in the badge.

4.4.3 **V** opens the Picture page (`F8 System > Picture`, 8.4) from every view. The page lists `Auto` and the modes that the screen names, each with its refresh rate and the tags `now` and `native`. Browsing applies nothing. **RETURN** on a mode puts it up and starts the question `Keep this picture?`: **RETURN** or any key keeps the mode and stores it as the default, **LEFT** or **<-** goes back at once, without a key it goes back after the `Confirm time` (12 s by default, 8.4.8). **LEFT** or **<-** closes the page.

4.4.4 **C=** + **SPACE** opens the search over the page (a USB keyboard: the **WIN** / **CMD** key and **SPACE**). It finds the pages, the rows of the pages and the keys of the WiFi page by their names in the menu, each with its place (`F8 System > WiFi`), never a file, a folder or a boot menu entry. Type to search: all words must be in the name or the path, a name that starts with the word comes first, the rows of the page you are on come before equal hits. With nothing typed the search shows the last five rows you opened in this session. **UP**, **DOWN**, **+**, **-** and the page keys move through the hits (8 rows at a time; the footer shows `n of m`), **DEL** takes a letter back. **RETURN** opens the page of the hit and selects its row; for a button or a key it then does what **RETURN** or that key does there, with the page's own question. A row that cannot be used now shows why, and **RETURN** does nothing. **<-**, **RUN/STOP**, the left-arrow key or **C=** + **SPACE** again close the search (**CRSR LEFT** does nothing); while it is open every key belongs to it, its foot is the only key bar, and it does not open in a text field, a question or the Picture page.

4.4.5 **SHIFT** + **R** checks every entry that is not green, as **R** does for one. Use it after an update of MultiCore or after copying cores, when entries are marked for a check. Green entries
are not read again. A bar shows the progress; **<-** stops it. At the end a page says how many of the checked cores are ready and names each other one with the reason. When every entry is green, the note
reads `All cores are ready. Nothing to check.` The web page has the same as a button above the list; it is there only while an entry is not green.

![The Picture page: Auto and the modes that the screen names, each with its refresh rate and the tag now](img/host-picture-page.png)

*Figure 4-1a. The Picture page (V). The screen of this picture offers three modes.*

When the menu opens after a power-on or after a core, the cursor stands on the core that was started last. When that entry is gone, it stands on the first one.
What starts by itself is a different matter: 4.7.

## 4.5 Start an entry

4.5.1 To start an entry:

1. Press **UP** or **DOWN** to select the entry.
2. Press **RETURN**.

4.5.2 For a `.cfw` or `.ue2` entry, the host asks `Start full firmware?`. Press **RETURN** to start. Any other key
cancels. A `.cor` and a large `.cor` start without a question.

> **WARNING** A full firmware replaces the host. The way back is to switch the power off and on. The board then starts
> the host again.

4.5.3 The start screen shows one progress bar for the whole start, its percent, and one line of text that changes with
the phase:

| Phase | Text |
|---|---|
| Check the firmware image or the bundle | `Checking the firmware image...` / `Checking the core...` |
| Read the core from its medium | `Reading the core...` |
| The core is in the flash already | `Checking the flash...` |
| Copy a full firmware to the flash | `Copying core to flash...`, then `Copying core to flash: application` |
| Hand over | `Handing over...` |
| Reload the FPGA | `Restarting...` (a full firmware) / `Starting the core...` |

![The start page of a core: one bar, one line of text](img/host-start.png)

*Figure 4-3. Start of a core.*

4.5.4 While the host can still stop the start, the screen shows `RUN/STOP or <- stops the start`. Press **<-** or **RUN/STOP**
to stop. A stop works until the handover. The host does not hand over after a stop.

4.5.5 If a step fails, the screen shows the reason and `Any key returns to the menu.` For an entry that was refused while the host
read the file (missing, changed, damaged), the text adds `Press R on the entry in the menu to check it again.`

4.5.6 A full firmware (and a large `.cor` of our own with `Core program` = `Flash`, 8.2.6) starts by a power cycle: the host arms a one-shot record and the board starts the
core from the flash drive without the host application. The boot ROM does not apply `Protect Flash from updates` to a core
started this way. Only when the power cycle cannot be done and the host hands over by itself, the host protects the first 4 MiB of
the flash first when the setting is on (8.5). If the protection does not take, the start is refused and the text reads `the
flash could not be protected (...); nothing was started`.

## 4.6 Nothing starts by itself from the menu

4.6.1 The menu never starts a core on a timer. Earlier versions had an autostart countdown; the setting, its delay and the countdown line are gone. A core starts from the menu only when you press **RETURN** (or the web page or the service starts it). The boot behaviour (4.7) decides what the power-on does before the menu is built.

4.6.2 A start at power-on asks nothing (the question of a patch, 4.7.6, excepted). A start from the web page asks as RETURN does: a `.cfw` or `.ue2` entry asks `Start full firmware?` on the screen, and an answer by the service is `no` after 60 seconds.

## 4.7 Boot behaviour at power-on

4.7.1 F8, tab 1 `Host menu` (8.2) holds the boot behaviour `Auto`, `Last` or `Menu`. `Auto` starts the auto core, `Last` the core that was started last, `Menu` brings up the menu. At every power-on the host application runs first. It reads `boot.cfg` (it waits up to
1.5 s for the flash disk), shows `Starting <name>` for 1.5 s while it reads the keys **C=** and fire, then decides in this order. The first rule that applies wins:

| Order | Condition | Result |
|---|---|---|
| 1 | `boot.cfg` or `menu.cfg` exists and cannot be read | Menu with the note `boot.cfg could not be read - menu` (a held key shows no note) |
| 1a | There is neither `boot.cfg` nor `menu.cfg` (a first start) | Menu without a note: the empty menu's hint `No cores yet. ...` stands alone, the sub line is empty and the footer names `F5 download    F3 add` |
| 2 | A core asked for the menu (`Return to host menu`) | Menu |
| 3 | **C=** held | Menu |
| 4 | Fire on joystick port 1 held | Menu |
| 5 | The boot behaviour is `Menu` | Menu |
| 6 | The first start of a new installation: `host.cfg` did not exist, and the mark of the setup wizard could be written (3.2.4) | Menu with the setup wizard |
| 7 | `Auto`: no auto entry. `Last`: no core recorded, or the recorded core is not in the menu any more | Menu with a note |
| 8 | The file of the core to start is missing | Menu with a note |
| 9 | The file changed | Menu with a note |
| 10 | The entry is refused (partial core, no bundle) | Menu with a note |
| 11 | The config to start with is a patch (`.txp`) and its ESP32 question is due (4.7.6) | Menu; the core starts at once with the question |
| 12 | None of the above | The core starts at once, with its patch if its config is one |

`Auto` starts the auto entry with its auto config. `Last` starts the core that was started last with the config it had then (`No config` too). A full firmware (a `.cfw` or a `.cor` made from one) starts through the ESP32 power cycle in both (T290, T297), a large `.cor` of our own only with `Core program` = `Flash` (8.2.6); a core that loads through the ICAP starts without it.

4.7.2 The menu shows a note for the rules 1 and 7 to 10. Under `Last` the notes of the rules 8 to 10 begin with `Last core:` instead of `Auto core:`:

| Rule | Note |
|---|---|
| 1 | `boot.cfg could not be read - menu` |
| 7 | `No auto core is set` (`Auto`), `Last core: none yet or no longer in the menu` (`Last`) |
| 8 | `Auto core: file missing` |
| 9 | `Auto core: file changed (press R to check it)` |
| 10 | `Auto core: refused (see its badge)` |

The rules 2 to 6 show no note, except the keys of rules 3 and 4 during the staging. If **C=** or fire stops a start during the staging, the note reads `Menu: C= was held` or
`Menu: fire on port 1 was held`. If a direct start fails, the note reads `Direct start failed: <reason>`.

4.7.3 The keys are read for 1.5 s from the moment the `Starting` line is up (0.5 s when no core is to start). Hold **C=** or the fire button from power-on. The keys
are read again during the staging up to the jump. A key then stops the start before anything is loaded.
When the menu comes up first and starts the core by itself (4.7.6), **C=** or fire pressed while it comes up keeps the menu; the note says which.

4.7.4 While the host decides, the screen shows the line `Starting <name> - hold C= for the menu` (two lines when the name is long). While the host waits for the medium of the auto file the line reads `Waiting for <medium> - hold C= for the menu`. A direct start
does not start the graphics of the menu. An auto file on SD or USB that is not there yet is waited for up to 30 s
(a USB stick can take that long).

4.7.5 A direct start does not check the file again (SHA-256 and flash compare). It uses the check made when the entry was
added.

4.7.6 A patch as the auto config starts at power-on like any other config. The question `Boot anyway?` (the module's ESP32 firmware is older than the patch needs, or could not be read) comes only when no **Y** was ever given for this patch: after **Y**, the host remembers the patch with the module version (`/Flash/trx/txp.cfg`) and starts it without a question at power-on, from **RETURN** and from the network. A **Y** given while the module's version could not be read is remembered for the patch whatever the version is later. A known module version that was never answered with **Y** and is older than the patch needs asks again. When the question is due at power-on, the menu comes up and starts the auto entry at once: **Y** starts it, **N** stays in the menu.
A patch as the auto config that is gone, or was made for another core, is left out: the core starts directly without it, and the start log names the patch. Only while the medium of the patches (the MultiCore folder
or the SD card) does not answer yet does the menu come up and start the core a moment later.

## 4.8 What the host keeps about the menu

4.8.1 At a start into the menu the TRX64 MultiCore picture shows while the menu is built. Keys pressed meanwhile are kept and handled in order.

4.8.2 The host keeps the rows it has read (name, version, icon and state, 32 at most) in `/Flash/menu.rows`, so the next menu does not open every core file again. It writes the file when the
rows have not changed for 2 s, and only the parts that differ. If the power goes right then, only these rows are lost: the host reads them from the core files again.

4.8.3 The file is not a setting. You can delete it. `/Flash/menu.snap`, the picture that older hosts kept, is not used any more and is removed at the first write of `menu.rows`.

## 4.9 What the host does when it starts a core

4.9.1 For a `.cor` the host checks the bundle (SHA-256), writes the core's bitstream into the flash drive's scratch file when the file differs, stages the application, writes the hand-over page and starts the core with IPROG. The core application then runs.

4.9.2 For a full firmware the host copies the image into the flash drive area, checks it, hands over and reloads the FPGA.

## 4.10 Compact layout (modes narrower than 960 px)

4.10.1 The menu is a canvas of 960 x 540 pixels. A mode that is 960 or more pixels wide shows it at a whole factor, centred in the mode: factor 2 at
1920 x 1080, factor 1 at 1280 x 720, 1024 x 768 and 1280 x 1024. A mode that is narrower than 960 pixels gets a layout of its own, drawn at the width of
the mode and never cut: **576p** (720 x 540, centred with a black band of 18 lines above and below: a PAL TV on the analogue output shows
about 550 of the 576 lines, so all 540 fit), **480p** (640 x 480) and **800 x 600**. The core menus follow the same rule (11.1.8).

4.10.2 What changes in the compact layout:

| Part | Compact |
|---|---|
| Side bar | Narrower, with shorter names (`File Brow...`) |
| Header | A chip that would run into the title is left out |
| Footer | Two lines where the key list is long. The list of keys is not cut |
| Lists | Boot menu 6 entries (480p), 7 (576p) or 9 (800 x 600), 9 at 960 x 540; File Browser 11, 13 or 15 rows, 13 at 960 x 540. Long names are cut in the middle |
| File Browser | The list and the panel have half of the width each. A long value ends in dots |
| Pages (start, question, rename) | Centred in the mode |

4.10.3 Pick a mode on the Picture page (4.4.3). The host draws the menu again for the new mode; the selection, the open page and the note stay.

![The boot menu at 800 x 600](img/host-compact-800-menu.png)

*Figure 4-4. F1 Boot menu at 800 x 600 with three entries. The footer key list fits one line here; where it does not, it wraps to two.*

![The File Browser at 800 x 600](img/host-compact-800-browser.png)

*Figure 4-5. F3 File Browser at 800 x 600. The footer has two lines.*

![The boot menu at 640 x 480 (480p)](img/host-compact-480-menu.png)

*Figure 4-6. F1 Boot menu at 480p. The `app` chip is left out of the header, and a long name ends in dots in the middle (`Amiga 120...A, 68020)`).*

![The System page at 576p: the compact layout with the short value of the Picture row](img/host-compact-576-settings.png)

*Figure 4-7. F8 System, tab 1, at 576p. The canvas is 720 x 540; the 576 lines of the picture have a black band above and below. The value of `Picture` is the short form `screen: 576p / 480p`. A name or a value that does not fit ends in dots.*

## 4.11 Configs of a core

4.11.1 A core can have configs: files `<core folder>/configs/<name>.cfg` (the old media sets `<core folder>/media/<name>.mnt` count too). A name has 1 to 32 characters and no `/ \ : * ? " < > |`, no leading dot and no trailing blank. A core has up to 64 configs. A row that has configs shows the marker `C`.

4.11.2 Press **RIGHT** on a row of the Boot menu, or on a `.cor`, `.cfw` or `.ue2` in the File Browser, to open the list `<name> - start with`. The first row is `No config`; the cursor opens on the auto config of the entry, else on `No config`. **RETURN** on the row of the Boot menu starts the core with its auto config (4.11.4); this list is the way to start it with another config or with none. A firmware file (`.cfw`, `.ue2`) has no configs (the list says `Firmware file`). Its first row is `Start with its settings`: the firmware starts with the settings it had when it last ran, the first time with the settings that are in the flash (4.11.6). The list is read when it opens: a patch (`.txp`) that was deleted or copied by any way, FTP or a PC too, is gone or there.

| Key | Action |
|---|---|
| **UP**, **DOWN** | Pick a row |
| **RETURN** | Start the core with the config (`No config`: without, whatever the auto config is) |
| **A** | Make the config the auto config of the entry. **A** again clears it; on `No config` it takes out an auto config that is set, also one whose patch is gone. `Auto`, `Last` and **RETURN** on the row use it. Not for a core that is not in the menu |
| **R** | Rename the config |
| **DEL**, **DEL** | Delete the config file |
| **N** | New config: type the name, **RETURN**. It is made from the saved settings of the core. Not for a firmware file |
| **S** | The settings of the core (4.11.2a). On `No config` and on a config, for a core that describes its settings |
| **LEFT**, **<-** | Close the list |

4.11.2a **S** opens `<name> - settings` in place of the list: the settings of the core that is not running, those of the config under the cursor, on `No config` the saved settings of the core. **UP** and **DOWN** pick a row, **LEFT**, **RIGHT** and **RETURN** change a choice, **RETURN** on a text opens the text field, **<-** goes back to the list. Each change is written at once. A row that cannot be changed here says why.

![The list of configs of the VIC-20 entry: No config and three configs, the footer with the keys of a config](img/host-config-overlay.png)

*Figure 4-8. RIGHT on the VIC-20 entry opens its configs. The second row, a config, is selected: the footer shows A, R and DEL. The list ends with the row `Boot safe graphics mode` (4.11.5).*

4.11.3 The Edit menu shows the auto config (7.1.3); **RIGHT** opens the same list there (7.2).

4.11.4 A core with an auto config always starts with it: at power-on with the boot behaviour `Auto`, and with **RETURN** on its row (and from the web page and the service when no config is named). The boot behaviour `Last` starts the core with the config it was started with, `No config` included. The core that is started last and its config are stored in `boot.cfg` (`last=`; 8.9).

4.11.5 The row `Boot safe graphics mode`, after the configs and patches, starts the core once as a fallback (T294 D8): every setting has the host's default
(`System Mode` is the host's `System`, 8.4.1; otherwise the default of the core), no medium is mounted and no config is read; the picture is
`Auto`, `Scale` `Integer` and `Smoothing` `Off`. The core's `.cfg` gives no value and no medium, and the start writes nothing into it (the
`Scale` `Integer` of this start included). A setting the person changes in that session is stored at once, as in a normal start; the `.cfg` then
holds the changed value and keeps every other saved value and medium. A `Picture` that you choose and do not confirm goes back to the start's, and the
`.cfg` keeps its saved `Picture`. `Persist medium mounts` set to `Off` in that session removes the stored media, as in a normal start. Without a change
the next start has the saved values and media again. A `.cfg` that could not be read at that start is not written. The core says so in a note. A firmware file (`.cfw`, `.ue2`) has no such row.

4.11.6 Every stock firmware (Commodore, Gideon) keeps its settings in the same area of the flash. The host keeps a copy for each stock firmware. For a `.cor`
(converted or backed up), the copy is in its core folder: `settings/flash_config.bin`. For a firmware file (`.cfw`, `.ue2`), the copy is beside the file:
`<name>.<ext>.settings.bin` (for example `c64u-1.2.1.ue2.settings.bin`; a `.cfw` and a `.ue2` with the same name have a copy each). At each core start, the host first saves the settings that the stock firmware started last left in the flash, as the file of that
firmware. Then it writes the file of the stock firmware that starts into the flash. A stock firmware without a file starts with the settings that are in the
flash, and gets its file at the next core start. While the host saves or writes the settings, the start panel shows `Saving the firmware settings...`. The
last row of the list of a stock firmware is `Start with default settings`. It erases the settings area of the flash before the start: the firmware starts
with its own defaults, and the next core start saves them as its file. No file is deleted. When the stock firmware that started last is not there at the
next core start (deleted, moved, or its medium is not connected), its settings of that session are not saved. Until 30 seconds after power-on, the host first waits
for the medium of that firmware; the start panel shows `Waiting for <medium> to save the firmware settings - RUN/STOP skips`, and **RUN/STOP** or **<-** stops
the wait. A direct start (4.7) shows no such line; there **C=** or fire stops the wait. When the wait is stopped, the settings of that session are not saved.

4.11.7 The row `Take over settings from ...`, above `Start with default settings`, copies the settings of another stock firmware into this one, for example those of
version 1.1.0 into 1.2.1. **RETURN** on it opens a list of the other stock firmwares in the boot menu that have settings, with their versions; the one that ran last stands first. Firmwares with the
same name and version are listed with their medium and file. The list holds 24; when there are more, it says so. Choose one with **RETURN**; the board
names both firmwares and asks (with their files when the names are the same). At the board, **RETURN** counts from one second after the list or the question has opened, so a held key answers nothing. **RETURN** takes the settings over, **<-** leaves everything as it is. The settings that this firmware had are replaced; the other firmware keeps its own.
They are copied once: a later change in one firmware does not reach the other. The firmware uses them from its next start. The settings of the firmware that ran last are
taken as it left them. The board warns when you take settings over into an older version, or between a U64 and a C64U firmware; it says nothing when a file does not name its version. When no other stock
firmware in the boot menu has settings yet, the row says so. The list on the web page has the same row, with the button `Choose`.
