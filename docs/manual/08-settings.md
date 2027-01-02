# 8. System (F8)

## 8.1 General

8.1.1 The System page sets the host. It has five tabs. A tab strip at the top of the page names them: `1 HOST MENU`, `2 NETWORK`, `3 FLASH`, `4 REGISTRIES` and `5 NETWORK DRIVES` (`5 DRIVES` at 480p and 576p, where the strip is narrower). The digits **1** to **5** pick a tab. The page keeps the tab that was open when you left it, and F8 opens on that tab. After a change of tab the cursor stands on the first row. No title stands under the tab strip.

8.1.2 On the C64 keyboard, **F8** is **SHIFT** + **F7**.

8.1.3 A tab shows one row per setting: name and value. Some tabs show data in a box above the rows (8.13, 8.16). A help text for the selected row is at the bottom of the page. The host applies every change at once. The note shows the result in the place of the help text; it goes when the selection moves.

8.1.3a A divider separates the options above it from the actions below it. The actions are the rows that do something: `Bug report`, `Power cycle` and `Power off` on tab 1; `Free lost clusters`, `Compact`, `Delete the core copy` and `Format flash drive` on tab 3; the registries and `Add registry by URL` on tab 4.

8.1.4 Keys:

| Key | Action |
|---|---|
| **UP**, **DOWN** | Select a row |
| **LEFT**, **RIGHT**, **RETURN**, **SPACE** | Change the value. On the rows `Ethernet`, `WiFi`, `Inspect .cfw/.ue2 for ESP32`, `Cores and ROMs`, `Setup`, `Bug report`, `Power cycle`, `Power off` and `Add registry by URL` only **RIGHT**, **RETURN** and **SPACE** act. On the four actions of tab 3 (`Free lost clusters`, `Compact`, `Delete the core copy`, `Format flash drive`) only **RETURN** acts: **LEFT**, **RIGHT** and **SPACE** do nothing there. On `Picture` only **RETURN** acts: it opens the Picture page |
| **1** to **4** | Pick the tab |
| **B**, **P**, **O** | Tab 1: the same as **RETURN** on `Bug report`, `Power cycle`, `Power off`. The letter stands in a small key at the right of the row |
| **C** | Tab 1: open the colour test (8.15) |
| **A**, **DEL** | Tab 4: add a registry, remove the selected one (8.17) |
| **V** | Open the Picture page (4.4.3) |

An option changes in its row. Only the rows `Ethernet`, `WiFi`, `Picture`, `Setup` and `Cores and ROMs` open a page.

8.1.4a The footer names the keys of the tab. Tab 1: `UP/DOWN select    LEFT/RIGHT or RETURN change    1-5 tab    V picture    C colour test`. Tab 2: the same without `V picture` and `C colour test`. Tab 3 on a setting row: the same as tab 2; on an action row (`Free lost clusters`, `Compact`, `Delete the core copy`, `Format flash drive`) `UP/DOWN select    RETURN run    1-5 tab`; while `Compact` runs only `<- stops`. Tab 4: `UP/DOWN select    LEFT/RIGHT or RETURN change    A add    DEL remove    1-5 tab`. Tab 5: `UP/DOWN select    RETURN change    A add    DEL remove    T test    1-5 tab`. While a question stands the footer reads `RETURN yes    <- no`.

Above the rows of tab 1 a box shows the FPGA part and the flash chip with their identifiers. At 480p it is left out: the sixteen rows and the help text need the room.

![F8 System, tab 1 Host menu: the options, then after the divider the actions with their letters B, P and O; the help text of the selected row at the bottom](img/host-settings.png)

*Figure 8-1. F8 System, tab 1 `Host menu`, with the first row, `Boot behaviour`, selected. The row `Cores and ROMs` is the last option; `Bug report`, `Power cycle` and `Power off` follow the divider.*

8.1.5 Rows of the first four tabs (tab 5 is 8.18):

| Tab | Row | Values | Default | Effect |
|---|---|---|---|---|
| 1 | `Boot behaviour` | `Auto`, `Last`, `Menu`; RIGHT and RETURN step forward, LEFT back | `Auto` | 8.2 |
| 1 | `Core program` | `Core medium`, `Flash`; every change key toggles it. The note reads `Core program: Core medium - no fast start for large cores` or `Core program: Flash - later starts are fast starts` | `Core medium` | 8.2.6 |
| 1 | `Picture` | `from the screen: <mode>` or a mode that the screen names; **RETURN** opens the Picture page | `from the screen` | 8.4 |
| 1 | `Sync pause` | `Short`, `0.3 s`, `0.6 s`, `1 s`, `2 s`; RIGHT and RETURN step forward, LEFT back. The note reads `Sync pause: <value> - used at the next change of the picture` | `0.6 s` | 8.4.9 |
| 1 | `Confirm time` | `8 s`, `12 s`, `20 s`, `30 s`; RIGHT and RETURN step forward, LEFT back. The note reads `Confirm time: <value> - used at the next change of the picture` | `12 s` | 8.4.9 |
| 1 | `Analogue out` | `Off`, `RGB`, `S-Video`; RIGHT and RETURN step forward, LEFT back. The note reads `Analogue out: RGB`, `Analogue out: S-Video` or `Analogue out: off` | `RGB` | 8.1.7 |
| 1 | `A/V colour` | `Auto`, `NTSC`, `PAL`; RIGHT and RETURN step forward, LEFT back. The note reads `A/V colour: Auto`, `A/V colour: NTSC` or `A/V colour: PAL` | `Auto` | 8.1.8 |
| 1 | `Joystick in menus` | `Off`, `On`; every change key toggles it. The note reads `Joystick in menus: Off - the menus answer the keyboard only` or `Joystick in menus: On - a core follows at its next start` | `Off` | 8.1.9 |
| 1 | `LED 1` | `Auto`, `Off`, `Power`, `Drive`, `Drive idle`, `Hard disk`, `Audio filter`; RIGHT and RETURN step forward, LEFT back. The note reads `LED 1: <value> - a core follows at its next start` | `Auto` | 8.1.10 |
| 1 | `LED 2` | `Auto`, `Off`, `Power`, `Drive`, `Drive idle`, `Hard disk`, `Audio filter`; RIGHT and RETURN step forward, LEFT back. The note reads `LED 2: <value> - a core follows at its next start` | `Auto` | 8.1.10 |
| 1 | `LED 3` | `Auto`, `Off`, `Power`, `Drive`, `Drive idle`, `Hard disk`, `Audio filter`; RIGHT and RETURN step forward, LEFT back. The note reads `LED 3: <value> - a core follows at its next start` | `Auto` | 8.1.10 |
| 1 | `Setup` | `open` | none | 8.11 |
| 1 | `Cores and ROMs` | `open` | none | 8.7 |
| 1 | `Bug report` (**B**) | `write a file`, or the name of the last report file | none | 8.8 |
| 1 | `Power cycle` (**P**) | none; asks first | none | 8.12 |
| 1 | `Power off` (**O**) | none; asks first | none | 8.12 |
| 2 | `Ethernet` | `open` | none | 8.14 |
| 2 | `WiFi` | `open` | none | 8.10 |
| 2 | `FTP service` | the state of the FTP line of the data box (`on, port 21, no password`, `waiting for the network`, `off`); every change key toggles it. The note reads `FTP service on` or `FTP service off` | on | 8.13, 16.1 |
| 2 | `NTP` | `on`, `off`; **LEFT** and **RIGHT** toggle it. On: the host sets its clock from the time servers when a network is up. Off: no time servers; the host sets the clock once when a download needs it (6.7.2). The note reads `NTP on` or `NTP off` | on | 6.7.2 |
| 2 | `Inspect .cfw/.ue2 for ESP32` | `open` | none | 8.6 |
| 2 | `Web PIN` | the four digits the web page asks for, `not set`, or `cannot be read now`; RETURN opens the entry field for new ones | not set | 8.13.6, 16.2.2 |
| 2 | `Access key` | the key of scripts, `none`, or `cannot be read now`; RETURN makes a new one and asks first | none | 8.13.5, 16.2.2 |
| 3 | `Application slot` | `<n> clusters (<n x 4> KiB)`; LEFT and RIGHT step by 64 clusters, from 256 to 1024 | 512 clusters | 8.16.5 |
| 3 | `Protect Flash from updates` | `on`, `off`. The row exists only in a build with the flash lock | `off` | 8.5 |
| 3 | `Check the core copy` | `Off`, `On`; every change key toggles it | `Off` | 8.16.5 |
| 3 | `Backup while compacting` | `DDR2` or the name of the medium (`SD card`, `USB stick`); every change key toggles it | `DDR2` | 8.16.5 |
| 3 | `MultiCore folder` | where the cores are, with `+ settings` when the settings are in that folder, too; **RETURN** opens the list | - | 8.20 |
| 3 | `Free lost clusters` | none; says at once when there is nothing to free | none | 8.16.6 |
| 3 | `Compact` | none; asks first, or says at once when there is nothing to compact | none | 8.16.7 |
| 3 | `Delete the core copy` | none; asks first; the row is shown only when a core copy is on the drive | none | 8.16.8 |
| 3 | `Format flash drive` | none; asks first | none | 8.16.9 |
| 4 | `Show test entries` | `Off`, `On`; every change key toggles it | `Off` | 8.17.2 |
| 4 | one row for each registry | `default` for the official registry, no value for another | none | 8.17.3 |
| 4 | `Add registry by URL` (**A**) | none | none | 8.17.4 |

8.1.6 The host stores the boot behaviour (8.2) in `Flash:/trx/boot.state` (8.9.6) and, as `direct=`, in `Flash:/boot.cfg` (8.9). It stores `Picture` (8.4), `Core program` (`[Start]`), `Joystick in menus` (`[Input]`), `LED 1` to `LED 3` (`[LED]`), the home folder of the File Browser (`[File Browser]`, `Home directory`, 5.1.3a), `Protect Flash from updates` and `FTP service` in its own
settings store, `Flash:/trx/host.cfg`, not in `boot.cfg`. `Application slot` is the item `Application slot` of the store `[Flash]` and `Show test entries` an item of `[Registry]`, both in the same file. `Analogue out` is the exception: it is the third field of the `video=` line of `boot.cfg` (`0` off, `1` RGB, `2` S-Video), and `A/V colour` the fourth (`1` NTSC, `2` PAL; Auto is not written).

8.1.7 `Analogue out` (T265 D9) puts the host menu and the picture of a frame-buffer core on the A/V port as RGB with composite sync, 15 kHz, progressive, for a SCART cable. The
menu is shown with two lines averaged into one, squeezed to 4:3. The line `Starting <name>` of a start at power-on is shown on HDMI only. The host switches it on at power-on. `S-Video` puts luma on the G pin, chroma on the B pin and composite on the R pin at the same time (T259 P5); a core's `Analog` setting `from Host` takes the value of this row.

8.1.8 `A/V colour` (T259 D32) is the colour system of the A/V port, independent of the rate, for the host menu and for every picture that comes out of the frame-buffer scan-out. `Auto` is PAL at a 50 Hz raster and NTSC at 60 Hz and for the System Mode NTSC-50; `NTSC` and `PAL` force it (a 50 Hz raster in NTSC colour is NTSC-50; an NTSC-only TV such as a Commodore 1702 shows PAL in black and white). The rate is the machine's and does not change.

8.1.9 `Joystick in menus` (T287) says whether a joystick, a mouse or a paddle in a control port may move a menu. `Off` (the default): the menus answer the keyboard only (the C64's own keys, a P7 keyboard, USB). `On`: the host menu and the menus of the cores also take the joystick lines, as before 0.3.4 for the cores; an Amiga mouse in a port then moves a menu too. The host applies a change to its own menu at once. A core reads the value at its start, from the hand-over page and the start file (the host writes it with every start), so a core that is running keeps what it had. The fire button of port 1 at power-on still shows the boot menu (8.2.1) whatever the row says. A diag test that switches the joystick off for its run keeps it off, also with `On`, and gives back the row's value after the test. `trx64u` and `trx64uk` do not read the row yet: their menus take the joystick whatever it says.

8.1.10 `LED 1`, `LED 2` and `LED 3` (T385) say what each of the three LED lines at the P6 header shows. The choice is made once, in the host, for the host and every core. The host applies a change to its own LEDs at once; a core reads it at its start, so a core that is running keeps what it had. From power-on until the application of the host or of a core runs, the LEDs show `Auto`.

| Value | The LED is on |
|---|---|
| `Auto` (default) | as without these rows: LED 1 and 2 as the core sets them (`LED Load Indicator`, 11.1.9), LED 3 off |
| `Off` | never |
| `Power` | while the board runs |
| `Drive` | while a drive of the machine runs or is accessed. Dark on a core that does not connect its drive (11.1.9b) |
| `Drive idle` | when `Drive` is not |
| `Hard disk` | at a hard disk access alone: Amiga 500, Amiga 1200 and Apple II |
| `Audio filter` | while the machine's audio filter is on: Amiga 500 and Amiga 1200. Dark on a core without one |

A value other than `Auto` wins on that LED over `LED Load Indicator`; the keyboard lamp of the C64U stays with `LED Load Indicator`. A core takes the choice from the release in which it was built for T385; an older core keeps its LEDs as before. `trx64u` and `trx64uk` do not read the rows: they have their own LED settings.

## 8.2 Boot behaviour

8.2.1 The row `Boot behaviour` (tab 1) says what the board does at power-on. In every case the host application runs first, shows `Starting <name>` for 1.5 s and reads **C=** and the fire button of joystick port 1; with one of them held the menu comes up. The rules of the decision are in 4.7.

8.2.2 `Auto` starts the auto core (the row with the tag `auto`, 7.2) with its auto config, if it has one. `Last` starts the core that was started last, with the config it was started with. `Menu` brings up the boot menu and nothing starts until you choose. There is no autostart from the menu and no delay any more.

8.2.3 The host records the core that is started (from the menu, from a config list, by the service or at power-on) in `Flash:/trx/boot.state` (8.9.6), and writes the file only when the record differs from the one stored. If that core is no longer in the menu, `Last` shows the menu with the note `Last core: none yet or no longer in the menu`.

8.2.4 The note reads `Auto: the auto core starts at power-on`, `Last: the core started last starts at power-on` or `Menu: the boot menu comes up at power-on`.

8.2.5 A core can ask for the menu with `Return to host menu`. The menu then shows, whatever the setting is, with no note. A full firmware (a `.cfw` or a `.cor` made from one) starts through the ESP32 power cycle with `Auto` and `Last`, as from the menu (T297); a large `.cor` of our own does so only with `Core program` = `Flash` (8.2.6).

8.2.6 `Core program` (T297 D16) applies to the large `.cor` files of our own (Amiga 1200, C128 and the other large cores), not to a full firmware. `Core medium`: the first start of such a core writes only its bitstream to the flash drive (the Amiga 1200 measured 22.9 s against 35.2 s with `Flash`); every start reads its program from the medium the core lies on (a card or a stick) and the host hands over by itself, without a power cycle. A second start of the same core writes nothing. `Flash`: the program goes into the flash drive too, and every start goes through the ESP32 power cycle (4.5.6). A full firmware always takes the way of `Flash`: it needs the power-on to find the keyboard board.

8.2.7 The REST service has one field for each setting: `settings.boot` (`auto`, `last` or `menu`; the action `set.boot` steps it forward) and `settings.coreapp` (`sd` or `flash`; the action `set.coreapp` toggles it) and `settings.joymenu` (`off` or `on`; the action `set.joymenu` toggles it). The fields `settings.direct`, `settings.auto` and `settings.secs`, and the web page's countdown, no longer exist.

## 8.4 Picture

8.4.1 The row `Picture` is the host's default picture. The host puts it up on its own screen, stores it in `Flash:/trx/host.cfg` (section
`[Video]`, items `Mode` and `System`) and hands it to the core it starts. The note reads `Picture: <mode> (saved)`. `System` is `PAL 50 Hz`,
`NTSC 60 Hz`, `PAL 60 Hz` or `NTSC 50 Hz`: the host menu runs its rate (50 Hz or 60 Hz), and every core with the setting `System Mode` and no saved
value of its own takes it as its default (`PAL`, `NTSC`, `PAL-60`, `NTSC-50`; T294 D7). The setup wizard sets `PAL 60 Hz` (3.2.5). A `System` of
`NTSC 60 Hz` therefore makes the C128 and the C64 with SuperCPU NTSC machines when they have no `System Mode` of their own.

8.4.2 The row lists only the modes that the screen names in its EDID (the screen's own list of the modes it takes). A mode that the screen
does not name is neither listed nor applied: the Picture page does not list it, and the web page and the REST route refuse it. The
possible modes are, in this order:

| Mode | Name on the page |
|---|---|
| 0 | `576p / 480p` |
| 1 | `1280 x 720` |
| 2 | `1920 x 1080` |
| 3 | `800 x 600` |
| 4 | `1024 x 768` |
| 5 | `1280 x 1024` |

8.4.3 **RETURN** on the row `Picture` (or **V**) opens the page `Settings > Picture`. The first row is `Auto (<mode> from the screen)`: the host selects the best mode of the screen: `1920 x 1080`, else `1280 x 720`, else `576p / 480p`, else a PC mode (`1024 x 768` first). The other rows are the modes that the screen names, each with its refresh rate (`50.1 Hz`) and the tags `now` (the mode that is chosen) and `native`. The line under the title reads `Your screen offers <n> modes. Nothing changes until you pick one.` **UP**, **DOWN** select and apply nothing. **RETURN** or **SPACE** uses the mode under the cursor and asks as in 8.4.8. **LEFT** or **<-** closes the page. The row `Picture` shows the mode, or `from the screen: <mode>`.

![The Picture page: Auto and three modes, 50.1 Hz, the tag now on Auto](img/host-picture-page.png)

*Figure 8-2a. Settings > Picture (the same page opens with V from every view).*

8.4.4 There is no choice of 50 Hz or 60 Hz. The host uses 50 Hz modes (PAL). Only when the screen names no 50 Hz mode does the host use
the 60 Hz modes of the screen, without a message. A host that started with a `video=` line in `boot.cfg` keeps the system of that
line (8.9.5).

8.4.5 If the screen gives no EDID or an EDID with errors (wrong header or a block whose checksum is wrong), the host lists `576p / 480p`, `1280 x 720` and `1920 x 1080` and
selects `576p / 480p`. The same list and choice apply to a good EDID with a CEA block that names none of the six modes. A good EDID
without a CEA block (a DVI screen) lists the PC modes that its EDID names (`800 x 600`, `1024 x 768`, `1280 x 1024`), or only `1024 x 768` if it names none.

8.4.6 When the stored mode is not in the list of the screen, the host keeps the stored mode, shows `<mode> (not offered, <mode> up)`
and puts up the best mode of the screen. When a screen that names the stored mode is connected, the host puts it up again.

8.4.7 The host checks the HDMI plug and the EDID about every 500 ms, and only while the plug is in and no `Keep this picture?` question is open. If the mode that is up is not in the list of a new screen, the host
puts up the stored mode if the screen names it, else the best mode. It does this once for each EDID. The note reads `The screen
changed: Picture <mode>`.

8.4.8 A change from the Picture page or the web page is not final at once. The box stands on the new picture before the page behind it is built, and the `Confirm time` (8.4.9) counts from then; keys pressed before it is drawn are dropped. A box `Keep this picture?` shows the mode, `In <n> s <mode> comes back.` and `RETURN keeps it      LEFT or <- goes back now`. Any key but **LEFT** and **<-** keeps the mode and stores it; the key does nothing else. **LEFT** or **<-** goes back at once. If no key is pressed for the `Confirm time`, the host goes back to the last mode that was kept, and stores nothing. The question
exists only on a host that drives the mode itself; on an older host the host stores the change at once.

> **CAUTION** A core starts in the stored mode, or in the best mode of the screen when the choice is `from the screen`. If the screen cannot take the mode, the
> core's picture stays black: return to the host menu (3.7) or switch the power off and on, and select another mode with **V** (the page opens at once). A mode that
> you change in the menu of a core (`Picture`) is asked for the `Confirm time` as in 8.4.8 (11.1.8).

8.4.9 **Sync pause and Confirm time** (T395) are set on the host, in the two rows under `Picture`; the cores have no rows of their own and take the host's values at their start. The host stores them in `Flash:/trx/host.cfg`, section `[Video]`, items `Sync pause` and `Confirm time`. A missing or unknown value is the default.

| Row | Meaning |
|---|---|
| `Sync pause` (`0.6 s`) | how long the HDMI output stays off when the picture mode changes. Some screens and capture devices notice a new mode only after a longer gap and else stay black until the cable is replugged. `Short` keeps the gap as short as the board makes it. The screen is dark for this time at every change, also when a core starts in another mode than the host's; keys pressed in a core during it are dropped. A host without the mode request register (8.4.8) has no pause |
| `Confirm time` (`12 s`) | how long the box `Keep this picture?` waits for a key. A question that is up keeps the time it started with |

A core built before this has no sync pause and waits 8 s. The `Frame follow` switch of an Amiga core does not use the pause.

## 8.5 Protect Flash from updates

8.5.1 The setting (tab 3) protects the first 4 MiB of the flash (`0x000000` to `0x3FFFFF`: the host and the host application) against
writes while a full firmware runs. The default is `off` (the row exists only in a build with the flash lock).

8.5.2 With `on`, the host sets the write protection of the flash chip before its own handover to a full firmware (a `.cfw`, a
`.ue2`, or a large `.cor`). That handover happens only when the start by power cycle (4.5.6) cannot be done; a core started by the
power cycle is not protected, because the boot ROM does not set the lock. The lock holds until the power is switched off. A full firmware cannot change the host or the host
application. It can write the rest of the flash.

8.5.3 With `off`, the host sets nothing. A full firmware can write the whole flash, the host and the host application
included.

8.5.4 The host sets the protection for the start of a full firmware only. It is not set for a core (`.cor`) and not for the menu. The update
(9.3) and the restore (9.4) run in the host, which never sets the protection. With the setting `on`, though, no update and no restore starts without asking (8.5.8).

8.5.5 The host reads the status registers back. If the protection did not take, the host refuses the start. The note reads
`the flash could not be protected (<reason>); nothing was started`. This also applies to a direct start.

8.5.6 The host sets the protection only on a Winbond W25Q128JV (JEDEC ID `EF 40 18`). On another chip the host does not touch the
status registers, and the firmware starts without protection.

8.5.7 The help text of the row says what the setting does and that **LEFT** and **RIGHT** switch it. The status registers (`Flash chip <id>: status registers SR1 <xx>, SR2 <xx>`) are in the log when a large core starts. The note after a change reads `Flash protection on: a large core cannot write the host or its app` or `Flash protection off: a large core can write the whole flash`. The reasons in the refusal of 8.5.5 are `status register protect bit would not clear: lock-down not attempted` and `the flash status registers do not read back as set`.

8.5.8 **No update without asking.** With `Protect Flash from updates` `on`, the host asks before every update of the host and every restore of a firmware, before it reads or downloads anything: the update of a `.txu` (**U** in the file browser), the host update of F5, the restore (**R**), and the same actions from the network interface or the web page. There are two cases.

**The flash is locked.** You ran a large core and came back to the host. The protection stays in the flash chip until the board had no power for a moment, and going back to the host does not always switch the power off. The host asks:

`Sorry, the flash is protected. Deactivate and reboot?`

| Key | What happens |
|---|---|
| **RETURN** | The board switches off and on by itself. After that the flash can be written: start the update again |
| **<-** | Nothing changes. You are back where you were |

**The flash is not locked, only the setting is `on`.** A core started by the power cycle (4.5.6) clears the lock of the chip, and the host sets it only before a handover (8.5.2). The setting is still `on`, so the host asks, on two lines:

`Sorry, the flash is protected.`
`Deactivate once and update?`

| Key | What happens |
|---|---|
| **RETURN** | This one update goes on. The board is not restarted. For the F5 host update the download starts after the answer |
| **<-** | Nothing changes. You are back where you were, nothing was read or downloaded |

8.5.9 In both cases the setting stays `on`, and the host protects the flash again the next time it does so (8.5.2). The question deactivates the protection for this one update. To switch it off for good, set the row to `off`; with `off` and an open flash the host does not ask.

8.5.10 The protection cannot be taken away without the restart. This is on purpose: otherwise a core could do it, too. If the board does not restart by itself, switch the power off and on.

> **NOTE** The setting never sets the one-time-programmable lock of the chip. The host clears the bit for it in every write.

## 8.6 Inspect .cfw/.ue2 for ESP32

8.6.1 The function (tab 2) reads a firmware file, shows the ESP32 image set in it and its version, and can write that image set into the ESP32 of the board (8.6.5). The inspection writes nothing.

8.6.2 To inspect a file:

1. Select the row `Inspect .cfw/.ue2 for ESP32`. Press **RETURN**. The File Browser opens in the pick mode. The note reads
   `Pick a .cfw or .ue2 and press RETURN. <- goes back to the settings.`
2. Select the file. **RIGHT** opens a folder, **LEFT** goes up.
3. Press **RETURN** on the file. A file of another type shows `That is not a .cfw or .ue2 file`. While the host reads the file the page `Looking into <file>` shows `Searching the file for an ESP32 image set`.
4. Read the result page `ESP32 in <file>`. For a file without a whole image set any key returns to the File Browser. Press **<-** there to go back to the System page.

![The result of the inspection of a firmware file without an ESP32 part](img/host-inspect-result.png)

*Figure 8-3. Result for a file without an ESP32 part (the file is `plain.cfw`). The page is titled `ESP32 in <file>`.*

8.6.3 Results:

| Line | Meaning |
|---|---|
| `ESP32 firmware <version>` and `Bootloader, partition table and the application <name>; its SHA-256 matches.` | A complete image set. The hint reads `U writes it into the ESP32    any other key returns` |
| `An ESP32 application is in this file, but not a whole image set.` and `ESP32 firmware <version>; the bootloader or the partition table is missing.` | The bootloader or the partition table is missing |
| `The ESP32 application in this file is damaged (SHA-256 differs).` | The file is damaged |
| `This file has no ESP32 part.` | The file has no ESP32 image |
| `Cancelled while reading the file.` | You stopped the read |
| `The file cannot be read.` | The file could not be opened or read |

8.6.4 Every result page ends with the line `Nothing was written.`

8.6.5 On the page of a complete image set, **U** writes the image set into the ESP32. Any other key returns. The write:

1. The host asks `Update the ESP32?`: `Writes ESP32 firmware <version> from <file>.`, `Bootloader, partition table and application. The board's flash is not touched.`, `WiFi and the control module are off while it runs, up to a minute.` and `Do not switch the power off.` **Y** writes. Any other key cancels (`ESP32 not updated. Nothing was written.`).
2. The page `Updating the ESP32` shows the stage (`Starting the ESP32's ROM loader`, `Connecting to the ROM loader`, `Setting up the ESP32's flash`, `Writing the bootloader`, `Writing the partition table`, `Writing the application`, `Starting the new firmware and asking its version`), the blocks of 1 KiB written and a bar. No key stops it.
3. The result page: `ESP32 updated` (the module reports the version of the file: `The module reports V<major>.<minor>, the version in the file.`), `ESP32 written` (the module did not report its version yet, or the file has no version text), `Nothing was written` (the write could not start: `The ESP32's flash is as it was.`) or `The ESP32 may not start` / `The ESP32 reports another version` (the write began and failed or the version differs: `The ESP32's flash holds a part of the firmware. Writing it again repairs that:`). After such a failure **RETURN** writes again and **<-** or **LEFT** leaves. The chip's ROM loader cannot be damaged by a failed write. A successful write ends with `The board's flash was not touched.`

8.6.6 The note after the write reads `ESP32 updated.` or `ESP32 written. It did not report its version yet.`

## 8.7 Cores and ROMs

8.7.1 The page (tab 1) lists the folders of the cores, the ROM files and saves in them, files that belong to no core, and files that are
there twice. It deletes the files that belong to no core.

8.7.2 Press **RETURN** on the row `Cores and ROMs`. The host reads the `cores` folders of the SD card and the USB media (not `Flash`). While it reads, the note of the page names the step (`Reading cores 7 of 21 (<- stops): c128.cor`, then `Comparing ROM files 2 of 5 (<- stops): kernal.bin`). **<-** or **RUN/STOP** ends the reading; the page does not open and the settings stay. Then the page opens.

8.7.2a **The host remembers what it has read**, so a second visit is quick, also after a restart. It reads a `.cor` or a ROM file again only when it is new or its size or date changed (a `.cor` also after the host itself copied, moved, converted or unzipped it). It keeps this in the folder `caches` of the MultiCore folder (6.9), never in the flash; while no card or stick holds that folder, only until the restart. One limit: **a file that you replace from outside (FTP, a PC) by a file of the same size and date is not noticed.** Delete the folder `caches` and restart the host then. Files without a date (1980-01-01) are read again by the ROM import and at a core's start. Before it deletes an old copy of a ROM, the host compares both files byte by byte, whatever it remembers. After you set or clear the ROM folder, the page comes back as it was, without reading again.

![The page Cores and ROMs: one line per core with its ROMs and saves, then the files that belong to no core, then the doubles](img/host-cores-page.png)

*Figure 8-4. Cores and ROMs. The folder `ghost` holds a save and stays. `junk.txt` and `old-notes.txt` belong to no core. `/USB0/cores/roms/kernal.bin` is an old copy of a file that the folder of `vc20.cor` holds.*

![The page Cores and ROMs of twenty cores without ROMs: each row names the missing files](img/host-cores-roms.png)

*Figure 8-4a. The same page before any ROM was copied.*

**The ROM folder.** Put all your ROM files into one folder, on an SD card, a USB stick, the flash or a network drive. Subfolders are searched, too. Set it once: press **R** on the page
`Cores and ROMs`, open the folder and press **RETURN** on `..` or on a file. The head of the page shows `ROM folder: <path>`. The setting is kept in `host.cfg` (`[ROMs] Folder`). When the
folder was on a USB stick and the stick is now in the other port, the host finds it there. On the web page the button is `Set as ROM folder` in the file browser; the operation is
`roms.folder` with `path` (none: the folder shown, `/`: no ROM folder). To have no ROM folder again, press **R** and then **O**; on the web page, `Clear ROM folder` on the list of drives.

**Import ROMs from the folder.** Press **I** on the page `Cores and ROMs`. Without a ROM folder you choose one first, and it becomes the ROM folder. The host shows which core gets which file and what is still missing. **RETURN** copies the files into
`cores/<core>/roms/` and reads each one back; **<-** cancels. The operation `roms.import` takes the ROM folder, or with `path` another folder once; without both it answers `Set a ROM folder or give one`. What a core needs comes from its `.cor`: file names and sizes. A Kickstart is known by its size and by the version in the
file, so its name does not matter; at most 8 Kickstarts go into the folder of a core, copy more by hand. A ROM that several cores need goes to each of them. A ROM that is there already stays, and your files stay where they are. When two different files have the
same name, for example `kernal`, put each into a folder named as the core (`vic20/kernal`, `c128/kernal`). After installing another core, its start finds its ROMs in the ROM folder (12.2.4a), or run the import again. On the web page, drop the ROM
files on the page `Cores and ROMs`. The board keeps them in the folder `trx64-rom-drop` on the first drive until the import ends, then it deletes that folder. When a folder of this name is
there that the board did not make, nothing in it is touched and the page asks you to rename it. When a folder of your ROM files is damaged, the host uses what it could read and says so.

8.7.3 The list has up to three blocks:

| Block | Content |
|---|---|
| `Cores` | One line per `.cor` or `.cfw`: the medium, the file name, then `ROMs <have>/<need>` (with `missing <names>`) and `saves <n>`. `ROMs: none needed` for a core without ROMs. The ROMs a core needs are the ones its `.cor` names in its description record (record 6); a `.cor` without that record is judged by the table of the cores compiled into the application. `no folder yet (made at the first start)` when the folder of the core does not exist. Green: all ROMs are there. Amber: a ROM is missing. A `.cor` without a description record that the table does not know either: `ROMs ?` and `unknown core, can't check ROMs`, in amber |
| `Belong to no core` | The files and folders in `cores` that no `.cor` or `.cfw` accounts for. A `.ue2` or `.cfw` in `cores` is a firmware file (the source of P, 9.5) and is never listed here or deleted; delete one over FTP. `goes` marks an entry that the delete removes. `kept` marks an entry that stays |
| `There twice or more (the same bytes)` | Files with the same content and their places |

8.7.4 A core owns the folder with the name of its `.cor` beside the `.cor` (`cores/<name>/`), and the `.cfg` and `.icon` files with that name. A firmware
file (`.cfw`, `.ue2`) owns the settings file of its name beside it (`<name>.<ext>.settings.bin`, for example `c64u-1.2.1.ue2.settings.bin`, 4.11.6). The host keeps files in a folder `saves` and the folders that hold them (`kept`, reason `saves are kept`). The old places of the ROMs are listed too:
the folder `roms` beside the cores (`cores/roms/`) and the folders `/<medium>/roms/<core>/` (for example `/SD/roms/vc20/`). The host deletes a file in
them only when a core folder holds a copy with the same bytes (12.2.3).

8.7.5 Keys:

| Key | Action |
|---|---|
| **UP**, **DOWN** | Scroll |
| **+**, **-**, **PAGE DOWN**, **PAGE UP** | One page down, one page up (the lines the page shows); the footer names `+/- page` when the list is longer than the page |
| **SHIFT** + **+**, **SHIFT** + **-** | Four pages down, four pages up (to the last or the first row at the end). On a USB keyboard **SHIFT** with the key of **+** or **-**; the bare keys page as before |
| **R** | Choose the ROM folder; **O** there clears it (8.7.2) |
| **I** | Import ROMs from the ROM folder (8.7.2) |
| **DEL** | Delete the files that belong to no core (8.7.6). Without such files the note reads `Nothing belongs to no core: nothing to delete.` |
| **<-**, **RUN/STOP**, **LEFT** | Close the page |

8.7.6 To delete the files that belong to no core:

1. Press **DEL**. The page lists the entries that go, and asks `Delete these <n> entries? Press Y. RETURN or any other key is No.`
2. Press **Y**. The page asks `Really delete <n> entries? No undo. Y again; other key is No.`
3. Press **Y**.

![The first question of the delete: the entries that go are listed, Y continues](img/host-cores-delete.png)

*Figure 8-5. First question of the delete: `junk.txt`, `old-notes.txt` and the old copy `kernal.bin` go.*

8.7.7 Any other key at a question cancels (`Cancelled. Nothing was deleted.`). After the delete the note reads `Deleted <n> entries
(<size>)`, with `, some could not be deleted` when a delete failed.

8.7.8 The page shows 200 lines at most. A longer list is cut and the page shows `More than this page holds: the lists are cut.`

## 8.8 Bug report

8.8.1 Press **RETURN** or **B** on the row `Bug report` (tab 1). The host writes the report (chapter 10). The row shows the file name, and the note reads
`Bug report written: <folder>/<file>` or `Bug report not written: <reason>`.

## 8.9 The file boot.cfg

8.9.1 The host stores the boot menu and its settings in `Flash:/boot.cfg`. The file is text. The host writes it at every change.

8.9.2 Lines:

| Line | Meaning | Default |
|---|---|---|
| `# TRX64 boot menu` | Comment. The host writes it | |
| `countdown=0` | Written as 0 for a host of an earlier version, never read. The old `countdown=` and `autostart_s=` values are ignored | |
| `direct=<0\|1>` | The boot behaviour as far as boot.cfg tells it: 1 for `auto` and `last`, 0 for `menu`. No `direct=` line is `auto`. The host writes the line for a core application and a host of an earlier version, and reads it when there is no `boot.state` (8.9.6) | `1` |
| `default=<n>` | Index of the default entry, from 0. -1 is none. An index above the last entry counts as -1. The host writes -1 in `boot.cfg` and the index in `menu.cfg` (8.9.7) | -1 |
| `video=<system>,<hdmi>[,<av>[,<colour>]]` | System and HDMI are read once (8.9.5): system 0 PAL 50 Hz, 1 NTSC 60 Hz (0 to 5 are read), HDMI 0 to 5 as in 8.4.2, -1 is not chosen, a value out of range counts as -1. A/V (8.1.7): 0 off, 1 RGB, 2 S-Video, missing is RGB. A/V colour: 1 NTSC, 2 PAL, missing is Auto. The host writes the A/V field only when it is not RGB or a colour follows, the colour only when it is not Auto | `-1,-1` |
| `lib_attempt=<n>` | Written by a core application of 0.3.7 and earlier as the crash guard's mark. Nobody writes it now (the mark is the file `lib_attempt` in the core's own folder: made before the libraries of a start load, removed after the start; a file that is still there makes the next start skip the libraries); the host reads the line and leaves it out at its next save | |
| `core=<path>\|<name>\|<sha256>\|<size>\|<date>\|<header>\|<config>` | One entry. The last four fields are optional. The file stores the SHA-256 of the first part for a `.cor` and nothing for a firmware. `<header>` is 8 hex digits. `<config>` is the auto config of the entry (4.11, 7.1.3); it is read only when it is a valid config name (4.11.1) | |

8.9.3 The menu holds up to 256 `core=` lines, in `menu.cfg` (8.9.7). A name holds up to 47 characters and no `|`. A `boot.cfg` of an installer or of an earlier host holds up to 32 of them; they win over `menu.cfg` and move to it (8.9.7).

8.9.6 `Flash:/trx/boot.state` holds the two values that a core application must not lose: a core application rewrites `boot.cfg` from what it knows, and a core application of an earlier version drops every line it does not know. Only the host writes `boot.state`, and only when its text changes. Lines:

| Line | Meaning |
|---|---|
| `boot=<auto\|last\|menu>` | The boot behaviour (8.2) |
| `last=<path>\|<config>` | The core started last and its config (empty = none). The path must be an entry of the menu. The line is missing until a core was started |

Without `boot.state` (the first start after an update, or after a downgrade and an upgrade) the host takes the behaviour from `direct=` in `boot.cfg` (1 is `Auto`, 0 is `Menu`) and writes `boot.state` at the next change. If `boot.state` says `Menu` and `direct=` is 1, or the other way round (a host of an earlier version changed the row), `direct=` wins and `last=` is kept.

8.9.7 `Flash:/trx/menu.cfg` holds the list of the boot menu: the line `default=<n>` and one `core=` line for each entry, in the format of 8.9.2. `boot.cfg` holds the settings, `default=-1` and no `core=` line, so it stays under 200 bytes: the core applications read it for the analogue output (`video=`) with a buffer for 32 entries. When `boot.cfg` has `core=` lines (the updater of 2.4 or an earlier host wrote them), they win: the host writes them to `menu.cfg`, reads the file back and only then writes `boot.cfg` without them. Before the installer's lines replace a `menu.cfg` that holds another list, the host keeps the old one as `Flash:/trx/menu.bak` (one copy, replaced next time). A `core=` line that gives no entry (cut, broken) does not count: then `menu.cfg` is the list.
A list is whole when its last line is `end=<n>` and it has n `core=` lines. The host never writes it in place: it writes the whole list to `Flash:/trx/menu.new`, reads it back, removes `menu.cfg` and renames `menu.new` to `menu.cfg`. A power cut or a full drive at any point leaves a whole list: `menu.cfg` as it was, or the new one (when `menu.cfg` is missing, empty or cut short and `menu.new` is whole, the host takes `menu.new`). When no whole file exists, the host shows the entries it can read, writes nothing at the start, and keeps the damaged file as `menu.bak` when the next change replaces it. A power cut in between loses nothing. A host of an earlier version shows an empty menu: going back is not supported. If `boot.cfg` or `menu.cfg` is there and cannot be read (the flash disk answers late), the host waits, takes no default settings and writes nothing.

8.9.4 The host reads the file once at the start. You can edit it over FTP (16.1) when the host application does not run.

8.9.5 The host reads the line `video=` once. When it finds a choice there (not `-1,-1`) and `host.cfg` holds no mode (`Mode=From the screen`),
it copies the system and the mode to `[Video]` in `Flash:/trx/host.cfg` and sets both to -1 in `boot.cfg` (`video=-1,-1`). After that they have no effect; the A/V
fields after them stay and are read at every start.

## 8.10 WiFi

8.10.1 **RETURN** on the row `WiFi` (tab 2) opens the WiFi page. It shows `State`, `Connected to`, `IP address` and the rows `WiFi` (radio), `Use DHCP`, `Static IP`, `Static Netmask`, `Static Gateway` and `Static DNS` (the static rows count with DHCP off). Keys: **UP**, **DOWN** select, **LEFT**, **RIGHT**, **RETURN**, **SPACE** change a row, **S** list of access points, **M** enter an access point, **L** connect to the last access point, **D** disconnect, **F** **F** forget the stored access points, **<-** back.

![The WiFi page: State, Connected to, IP address, then the radio, DHCP and the static addresses; the footer lists the keys](img/host-wifi-page.png)

*Figure 8-6. F8 WiFi. The radio is on, DHCP is on, the board has no link yet.*

## 8.11 Setup

8.11.1 Press **RETURN** on the row `Setup` (tab 1). A list opens: `Whole setup` runs all pages from page 1 (3.2.4 to 3.2.7); `Core folders` (the folders `roms/`, `saves/`, `configs/` of a core), `ROMs` (which ROM files each core is missing) and
`Boot menu` (boot menu, auto core and boot behaviour) play that tour by itself (3.2.9) and end on the page it showed, without the Done page. The list is a panel over the menu, as the wizard's pages are (3.2.5). **UP**/**DOWN** choose, **RETURN** starts, **<-** ends. This
start does not read or write `Wizard` in `host.cfg` (3.2.4).

## 8.12 Power cycle and power off

8.12.1 Press **RETURN** on the row `Power cycle` or `Power off` (tab 1), or press **P** or **O**. The note asks `Power cycle? RETURN = yes, <- = no` or `Power off? RETURN = yes, <- = no`; the bar at the foot reads `RETURN yes    <- no` while the question stands.

8.12.2 Press **RETURN** again: the ESP32 control module switches the board off and on (`Power cycle`) or off (`Power off`), as the power button does. The note reads
`Power cycle requested` or `Power off requested`. When the module does not answer, the note reads `Power cycle failed: <reason>` or `Power off failed: <reason>` and the board stays on.

8.12.3 **<-**, or any other key, does nothing. The note reads `Not done. Nothing was changed.`. An F key or **V** also ends the question; nothing runs.

8.12.4 Use `Power cycle` to unlock the flash after a large core with `Protect Flash from updates` (8.5): the lock stays until the power goes off.

## 8.13 Network data (tab 2)

8.13.1 Tab 2 shows the state of the network in two boxes above the rows. The first box has the Ethernet link and the services of the host application. The second box has the WiFi: `State`, `Connected to`, `IP address`, `MAC` (the address and the module). The services run in the host application only. A core has its own network functions.

| Line | Content |
|---|---|
| `Ethernet` | `link up, <address>` (green), or `no link or no address yet` (amber) |
| `FTP` | `on, port 21, no password`, `on, port 21, password set`, `waiting for the network` or `off` (the row `FTP service` switches it) |
| `REST` | `on, port 80, access key required`, `on, port 80, no access key yet`, `on, port 80, access key cannot be read now`, `waiting for the network`, or `off` |

![F8 System, tab 2 Network: the two data boxes, then the rows Ethernet, WiFi, FTP service and Inspect .cfw/.ue2 for ESP32](img/host-network.png)

*Figure 8-1a. F8 System, tab 2 `Network`, with the link up. The WiFi box shows a module without a link.*

8.13.2 The rows under the boxes set the network: `Ethernet` opens the Ethernet page (8.14), `WiFi` the WiFi page (8.10), `FTP service` switches FTP, `NTP` switches the time servers and `Inspect .cfw/.ue2 for ESP32` looks into a firmware file (8.6). `Web PIN` shows and changes the PIN of the web page (8.13.6). `Access key` shows the key and makes a new one (8.13.5).

8.13.3 The address shows on this tab and in the header chip.

8.13.4 The tab has no line for the media. The File Browser lists them (5.1.3). FTP gives access to the same media (16.1).

8.13.5 `Access key` is the one key that your scripts need, at the host and at every core (16.2.2a); a browser gets it for the PIN. The row shows it in full: `trx_` and 36 letters and digits, or 32 digits and letters `a` to `f` when it was made by an earlier version. RETURN asks
`Make a new access key? The old one ends at once. RETURN = yes, <- = no`; on a board without a key it asks `Make an access key?`. The key changes in no other way. The help text names the file in which FTP reads it. `cannot be read now`: the card or stick with the settings is out or does not answer; RETURN makes no new key then.

8.13.6 `Web PIN` holds the four digits that the web page asks for once in each browser (16.2.2). RETURN opens the entry field; RETURN there stores the new digits. Browsers that are in stay in; to log them all out, make a new access key.

> **WARNING** FTP and the JSON status ask for no password, and the PIN of the web page goes over the network unencrypted. Use them in a network that you trust only.

## 8.14 Ethernet

8.14.1 **RETURN** on the row `Ethernet` (tab 2) opens the Ethernet page over the tab. The page sets the Ethernet port. The values are Gideon's store `Ethernet Settings`, the same store that the Commodore firmware and Gideon's firmware use.

8.14.2 The page shows three lines of data and five rows:

| Line or row | Content |
|---|---|
| `Status` | `Link up`, `Link down` or `No Ethernet interface` |
| `Active IP address` | The address in use, or `(none)` |
| `Interface MAC` | The MAC address, or `(none)` |
| `Use DHCP` | `Enabled` or `Disabled` |
| `Static IP`, `Static Netmask`, `Static Gateway`, `Static DNS` | The four addresses. The host uses them with DHCP `Disabled` only. With DHCP `Enabled` the rows are dimmed |

Without the store the rows read `(no Ethernet store)`.

8.14.3 Keys: **UP**, **DOWN** select a row. **LEFT**, **RIGHT**, **RETURN** and **SPACE** change `Use DHCP`. **RETURN** on an address opens an entry field, as on the WiFi page (8.10); **RETURN** in the field saves the address. **<-** goes back to tab 2. The footer reads `UP/DOWN select    LEFT/RIGHT or RETURN change    <- back`.

8.14.4 The host stores each change at once and applies it to the running interface: DHCP starts, or DHCP stops and the static address is set. No restart is needed (board test of 0.3.5).

## 8.15 Colour test

8.15.1 The colour test shows the colours that the host draws, to check the HDMI path and the screen. Press **C** on tab 1 of F8 to open it. The page shows 19 colour fields with their RGB values.

> **NOTE** Known defect (open in the code of 2026-11-02): the colour page does not appear on the screen after **C**. The host enters the
> page (`view = V_COLORS`) but does not show its layer, so the screen stays on tab 1, and the patterns of 8.15.2 stay hidden.
> **<-** or **RETURN** leaves the page. The text below describes what the code draws.

8.15.2 Keys:

| Key | Action |
|---|---|
| **R**, **G**, **B**, **K** | Full screen red, green, blue, black |
| **H** | Full screen of horizontal red lines (one line in two) |
| **P** | Write the state of the two screen buffers to the serial console |
| **x** | Use one screen buffer |
| **X** (**SHIFT** + **X**) | Use two screen buffers |
| **<-**, **RUN/STOP**, **RETURN** | Back to tab 1. The full screen pattern ends |
| **F1** to **F8** | Other view |

8.15.3 A pattern stays until you press another key of the table. A key repeat does not end the page.

> **NOTE** The colour page's own text names the key **v** for vertical lines, but the key table of the page has no **V**: **V**
> opens the Picture page in every view (4.4.3), and the pattern of vertical lines cannot be started. This is a known defect.

> **NOTE** The keys **P**, **x** and **X** are for service. They change nothing that is stored.

## 8.16 Flash drive (tab 3)

8.16.1 Tab 3 shows the state of the flash drive `/Flash` and tidies it. `/Flash` holds the boot menu, the settings, the copy of the last large core and the recovery program. Its clusters are 4096 bytes.

8.16.2 Three files need one run of clusters each. A run is clusters in a row with no other file between them. The host reserves one run for each file once, the slot, and then writes the file in place. A start or an update never deletes a slot.

| Slot | File | Size |
|---|---|---|
| `bitstream` | `/Flash/legacy/fullcore.bit` | The bitstream of the FPGA: 536 clusters on the XC7A50T |
| `app` | `/Flash/legacy/fullcore.app` | The `Application slot` setting: 512 clusters by default |
| `recovery` | `/Flash/trx/hostrecovery.app` | The recovery copy of the host application |

The slots are in use for these files. The page never counts a slot as free.

8.16.3 The host checks the drive at every start, before it writes anything to it. The check reads the file system and writes nothing. If a slot is missing, split or too small, the host makes it. When no run of the size is there, the host makes room in this order and stops as soon as the slots can be made:

1. It deletes the core copy in `/Flash/legacy` (8.16.8).
2. It compacts the drive with the backup on the medium, without a question (8.16.7), when the clusters that no file holds can hold the missing slots.

Without a medium for the backup the host cannot compact. The host deletes nothing else. When it cannot make a slot, the boot menu shows a note that names the reason, and the log has it too. The update of 9.3 makes the same check and makes room in the same way before it writes the recovery copy.

8.16.4 The data box above the rows shows:

| Line | Content |
|---|---|
| `Drive` | A map of the drive in one bar over the whole value column. A cell stands for the same number of clusters. A cell shows the class of most of its clusters: `free`, `slots`, `files`; a cell that holds a lost cluster shows `lost`. Free cells are a lighter graphite. The legend stands in the line under the bar |
| `Largest free run` | The largest run of clusters that no file and no slot holds: `<n> clusters (<x> MiB), one run`. When the free space lies in pieces: `<n> clusters (<x> MiB), <k> pieces`. The line does not add the pieces up: a bitstream needs one run. It is in the error colour when a slot has no room |
| `Lost / bad` | `<n> lost, <m> bad`. A lost cluster is marked used in the file allocation table and no file holds it |
| `Slots` | `bitstream <n>, app <n>, recovery <n>` with the clusters of each slot. When a slot is not as it should be, the line names only that slot: `app <n> split`, `app missing`, or, when the setting is above the slot, `app <n> (<m> from the next start)` (a free run of <m> clusters is there) or `app <n> (<m> needs room: Compact)` (none is). With two or more such slots the line reads `bit missing, app split, rec small` |
| `Check` | The most urgent finding (8.16.4a) |

![F8 System, tab 3 Flash: the map of the drive, the numbers, the options and, after the divider, the actions](img/host-flash.png)

*Figure 8-6a. F8 System, tab 3 `Flash`, with three slots and nothing lost. The free space is in several pieces, so the line `Check` advises `Compact`.*

8.16.4a The line `Check` shows the first of these that applies:

| Text | Meaning |
|---|---|
| `Cut rewrite: Compact writes it back` | A compaction did not end (8.16.7). The note reads `Do not power off: Compact writes the cut rewrite back` |
| `FAT damaged: Format or restore` | Files end early. The note counts them: `<n> files are cut short: Format or restore`. Nothing is freed or rewritten |
| `Directory damaged: Format or restore` | Directory entries are erased. The note reads `<n> directory entries are damaged: Format or restore` |
| `Raise the slot: <n> clusters needed` | A large core in the boot menu has an application larger than the setting `Application slot`. The note names the core: `Raise the slot: <name> needs <n> clusters` |
| `Next start makes a slot: <n> clusters` | A slot is missing or split and a free run of that size is there: the host makes it at its next start. Compact has nothing to add and says so |
| `Make room: a slot needs <n> clusters` | No free run makes the slot: delete files or compact |
| `Free lost: <n> clusters unused` | See 8.16.6 |
| `Compact: free space is split` | See 8.16.7 |
| `Nothing to tidy.` | The drive is in order |

When the host cannot read the drive the line reads `There is no flash drive.` or `Cannot read the flash drive: <reason>`. A damaged FAT shows the count of `Lost / bad` in the normal colour: those clusters are not freed.

8.16.5 The options:

| Row | Action |
|---|---|
| `Application slot` | **LEFT** and **RIGHT** change the setting by 64 clusters (256 KiB), from 256 to 1024, and go round at the ends. The host stores it at once. The note reads `Application slot <n> clusters (<x> MiB), from the next start`. The host makes the slot at its next start, and only from a free run of that size (`Slots` says `needs room` when there is none). A slot that exists is never made smaller. When a core is larger than the setting, the page names it in a note when it opens: `Raise the slot: <name> needs <n> clusters` |
| `Protect Flash from updates` | 8.5. The row is only in a build with the flash lock |
| `Check the core copy` | `Off` (the default) or `On`. Every change key toggles. With `On`, every start of a large core reads the core from the medium again and checks it against its SHA-256 (a `.cfw` has none: the host reads it twice). Then the host compares the copy in the flash with it. A wrong copy is written again, at most twice. A core that is read wrong three times is not started, and the menu stays. Starts take longer. Use it when cores freeze at the start. The start log has a line `core check:` with the result |
| `Backup while compacting` | The place for the copy of the files while Compact runs: `DDR2` (fast; lost when the power goes) or the medium that the host runs from, named `SD card` or `USB stick` (slower; a power cut leaves the copy there). Every change key toggles. The note reads `Backup on the <medium>: survives a power cut` or `Backup in DDR2: fast, lost with the power`. Without a medium it reads `Backup: DDR2. No SD card or USB stick is in`. The copy on a medium is the file `flashdrive.bak` |

8.16.6 `Free lost clusters`. **RETURN** gives the lost clusters back. No file changes, and the host asks no question. The note reads `Freed <n> lost clusters. Every file is as it was.` or `Nothing freed: <reason>`. When there is nothing to do the host says so at once, from the check, and runs nothing: the note reads `No lost clusters: nothing to free.`, or, with a damaged drive, `FAT damaged. Format or restore a backup` or `Directory damaged. Format or restore a backup`. The help text of the row names the same reason while it applies. The row stays selectable. The host reads the drive again when **RETURN** is pressed, after it has checked that no job holds the drive: a drive that changed since the page was read (an FTP upload) is judged as it is now, and a busy drive says `Busy (<holder>): try again later`.

8.16.7 `Compact`. When there is nothing to compact the host says so at once, from the check, asks no question and starts no backup: the note and the help text of the row read `Nothing to compact: the free space is one run.`, `Packed already: bad or unfreeable clusters split the free space.` or, with a damaged drive, `FAT damaged. Format or restore a backup` or `Directory damaged. Format or restore a backup`. A cut rewrite or a backup that waits on the backup place is never refused: Compact writes it back. The host reads the drive and the backup place again at **RETURN**, so a stick with the backup that was put in after the page was read counts, and the question then reads `Write the rewrite back (do not power off)? RETURN = yes, <- = no`. Otherwise **RETURN** asks `Compact /Flash, backup in DDR2? RETURN = yes, <- = no`, or `Compact /Flash, backup on the <medium>? RETURN = yes, <- = no`. After **RETURN** the host copies every file of `/Flash` to the backup place, erases the files and writes each one back in one run. The free space becomes one run. The note shows the step and the percentage (`<step> <n> % (<- stops)`, then `<step> <n> % (do not power off)` from the write-back on). **<-** stops it while it copies the files to the backup place, before anything is deleted. From the write-back on (and in the restore of a cut rewrite, in Free lost clusters and in Delete the core copy) the foot reads `Writing the drive: do not power off`, the note `(do not power off)`, and **<-** does nothing. The note at the end reads `Compacted <n> files: largest free run <n> clusters (was <m>)` or `Not compacted: <reason>`. When the drive was emptied and the files could not be written back at once, the note reads `Not compacted. Do not power off: Compact writes the files back` (backup in DDR2) or `Not compacted. Keep the medium in: next start restores files`; the log has the reason. Compact refuses a drive that it cannot copy safely and says why.

> **WARNING** Do not switch the power off while Compact runs. With the backup in DDR2 a power cut loses every file that was not written back. With the backup on a medium, the next start writes the files back from `flashdrive.bak`. Keep the medium in until then.

8.16.7a A compaction that was cut leaves a mark on the drive. The row `Compact` then asks `Write the rewrite back (do not power off)? RETURN = yes, <- = no` and writes the files back from the backup. The note reads `Wrote <n> files back from the backup. Every file is there again.` or `Not written back. Do not power off: Compact tries again`. When the backup was in DDR2 and the power went, the boot menu shows `A rewrite of the flash drive was cut and its DDR2 backup is gone with the power: files it had not written back are lost.`

8.16.8 `Delete the core copy`. The row is shown only when a core copy (`fullcore.bit` or `fullcore.app`) is on the drive; the page reads that with the check, and the selection stays on a row when the row goes. **RETURN** asks `Delete the core copy in /Flash/legacy? RETURN = yes, <- = no`. The copy is a cache: the next start of a large core writes it again. The row deletes `fullcore.bit`, `fullcore.app` and their stamp. Both slots are then missing until the host makes them again at its next start (8.16.3). The note reads `Core copy deleted; the next large core start writes it again`. The host reports success only when a copy was there before and neither file is there afterwards: `The core copy could not be deleted` when a file stays (the drive refused, for instance a read-only file), `There is no core copy on the drive` when none was there. After a successful delete the selection stands on `Compact`, the row before.

8.16.9 `Format flash drive`. **RETURN** asks `Format /Flash? Every file on it is erased. RETURN = yes, <- = no`. After **RETURN** the host formats the drive and keeps nothing. The note reads `/Flash formatted. Copy your files back by FTP.` or `Format failed: <reason>`. The host makes the slots at its next start.

> **WARNING** The format erases the boot menu (`boot.cfg`), the settings (`host.cfg`), the ROMs and every other file on `/Flash`. Use it only when Compact does not help. Copy the files back by FTP afterwards, and start the host again.

8.16.9a A question of Compact, Delete the core copy or Format takes only a new press of **RETURN**. It ignores a **RETURN** within 1 s of the question opening, and a **RETURN** that follows the one before within 0.15 s: that is the repeat of a held key. Holding **RETURN** never answers. Release **RETURN**, then press it again to answer.

8.16.10 A repair does not start while another job writes to the drive. The note reads `A flash job runs already` or `Busy (<job>): try again later`. A file of `/Flash` that FTP has open for writing blocks a repair too.

## 8.17 Registries (tab 4)

8.17.1 Tab 4 sets which registries F5 Download reads (chapter 6). It lists one row for each registry. The official registry, `trx64-mc/registry`, is the first row. It has the value `default`, the host reads it first, and it cannot be removed. You add registries by their address and remove those that you added. The host takes up to 8 registries.

8.17.2 `Show test entries` (`Off` or `On`) says whether F5 Download lists the test entries of the registries, marked `test`. With `Off` an installed test core or patch stays in the list (6.2.6). The row sits above the divider and changes in its row. The note reads `Show test entries: On - F5 Download lists the test entries too` or `Show test entries: Off - F5 Download lists the stable entries`. The test entries are not releases.

8.17.3 The help text of a registry row shows its address. For the official registry it reads `<address> - the official registry, read first. It stays: it has no DEL.` For another one it reads `<address> - added by URL. DEL removes it after a question; its cores stay installed and show as no source in F5.`

![F8 System, tab 4 Registries: Show test entries, the official registry as the default, the row Add registry by URL](img/host-registries.png)

*Figure 8-6b. F8 System, tab 4 `Registries`.*

8.17.4 To add a registry:

1. Press **A**, or press **RETURN** on the row `Add registry by URL`. The entry field `Add registry` opens. The text under it reads `The URL of the registry repository, like https://github.com/owner/registry`. The field starts with `https://github.com/`.
2. Type the address. The field takes the keys of 7.3.2.
3. Press **RETURN**. The note reads `<name> added. F5 Download lists its cores.`

The host takes only addresses of the form `https://github.com/<owner>/<repository>`. The note reads `Not added: <reason>` with `not a GitHub repository address`, `that registry is in the list already`, `the list of registries is full` or `it could not be stored`. The host stores the added registries in `/Flash/trx/registries.txt`.

8.17.5 To remove a registry, select its row and press **DEL**. The note asks `Remove <name>? RETURN = yes, <- = no`. **RETURN** removes the registry. The note reads `<name> removed; its cores stay, marked no source in F5`. The cores that were installed from it stay installed and start as before; they take no updates (6.5.8). **DEL** on the official registry shows `The official registry stays: it has no DEL.`

## 8.18 Network drives (tab 5)

8.18.1 Tab 5 sets up the shared folders of a NAS or PC that appear as drives in the File Browser (chapter 5) and in the Library of every core (chapter 16.4). It lists one row for each drive, in columns: its name, then `NFS` or `SMB`, the server, `read only` or `read-write` (`ro` or `rw` on a 480p or 576p screen), and its state: `Idle` (not used yet), `Ready` (the last contact worked) or `Offline` (it did not; the help text under the list says why). The last row, `Add network drive`, adds one. The host takes up to 8 drives. The list is kept in `/Flash/trx/netdrives.cfg`, the passwords in a file of their own that FTP, the web page, REST and the bug report cannot read (16.4.3).

8.18.2 To add a drive, press **A**, or **RETURN** on the row `Add network drive`. The pages follow one after the other and each stands alone on the screen; the keys that work on it are named in the key bar at the bottom. **RETURN** takes the answer and goes on, `<-` cancels the whole form and nothing is saved.

1. `Network drive: name`: the drive's name in the File Browser, without a slash.
2. `Network drive: kind`: `SMB share` or `NFS export`.
3. `Network drive: server`: the name or the address of the server.
4. `Network drive: folder`: the share (SMB, a folder below it may follow: `Games/roms`) or the export (NFS, like `/volume1/roms`).
5. For SMB only: `Network drive: user` (empty: a guest, when the share allows it), then `Network drive: password`. The password shows as `*` while you type and is never shown again; an empty password means none. For NFS these two pages are left out: NFS has no login here.
6. `Network drive: access`: `Read only` or `Read and write`. A drive is read only until you choose otherwise; the server must allow writing as well.
7. `Network drive: connect at start`: `No` (the drive connects when it is first used) or `Yes` (it connects when the board starts, after the network is up).

The note reads `<name> added. T tests it.`, or `Not saved: <reason>` (`This name is taken by another drive`, `A network drive needs a name without a slash`).

8.18.3 To change a drive, select its row and press **RETURN**. The same pages follow with the drive's values, without the name page (a drive keeps its name; remove it and add it again to rename it). When the drive has a password, the page `Network drive: password` asks first: `Keep the password`, `Type a new password` or `No password`.

8.18.4 To remove a drive, select its row and press **DEL**. The note asks `Remove network drive <name>? RETURN = yes, <- = no`. **RETURN** removes the drive from the list. Nothing on the server is touched.

8.18.5 **T** tests the connection of the selected drive on a task of its own, so the page stays usable. The note reads `Testing <name> ...` and then `<name>: connected.` or `<name>: <what is wrong and what to do>` (no network, server not found, login refused, no such share or export, library missing).

## 8.19 Where the settings live

8.19.1 The settings of the host (`host.cfg`, the boot menu, the keys and passwords) lie in the flash drive, in `/Flash/trx`. A small file there, `settings.ptr`, can name an SD card or a USB stick instead: then the settings lie in the folder `trx` of that medium. The medium is named by its volume serial number, not by its port, so a stick that you move to another port is found again. Without the file everything is as before. The installer (2.4.3) and `MultiCore folder` (8.20) write the file. Written by hand it has three lines (`multicore=sd` or `multicore=usb`, `settings=flash` or `settings=multicore`, `serial=` and the eight hexadecimal digits of the volume serial number; a fourth, `folder=`, names the folder that holds `cores` and `trx` on the medium: `/MultiCore`, or any folder of any depth, `/TRX64/My Cores`; at most 95 characters, no empty part, no `.` or `..`, none of `\ : * ? " < > |`; a line that breaks this is not read. Without it they lie in the root or in `/MultiCore`, whichever holds them).

8.19.2 The host and every core read the file once at the start, before the first settings file. A card is waited for up to 2 s, a stick up to 6 s. The host at power-on waits for a stick up to 15 s in all: the picture is up first, and two rows count down in the text layer, `Waiting for the USB stick: <n> s` and a second row. C= and fire on port 1 are the only keys the host can read at that time. When the settings lie on the stick, holding or pressing C= (or fire) means: the menu instead of the auto core. The host remembers it and goes on waiting, so that the menu comes with your settings and picture mode. The second row reads `C= or fire: menu, no auto start` before a press and `Menu comes next. C= again: do not wait` after it. To stop waiting, let go and press again, for half a second; the menu then comes with the note that the stick is missing. Without a stick the menu comes after 15 s at most, with that note. When the settings lie in the flash drive and only the MultiCore folder is on the stick, the second row reads `C= or fire: go to the menu` and the first press ends the wait at once.

8.19.2a A card or stick with several partitions shows them to the file manager as `/SD/Part0`, `/SD/Part1` ... (a stick `/USB0/Part0`); then `/SD` itself holds no files and cannot be written. MultiCore uses each partition that has a FAT or exFAT file system as a volume of its own, with its own serial number, and names it `SD/Part2`: that is what the media lists, the cores folder, F5, the update, the start file and the bug report use. A partition with another file system, or one that cannot be read, is left out without a word. A card with one partition is the volume `/SD` as always.

8.19.3 When the medium is not there at the start, the host starts on the defaults of a new installation, marks them as not saved and writes nothing, in the flash either: there is no second copy that could differ from the one on the medium. The menu shows the note `SD card with your settings is missing: defaults, nothing saved. Put it in and restart.` (`USB stick ...` for a stick; the note is one line, so it is short). When only the cores lie on the medium and the settings are in the flash, the note reads `SD card with the MultiCore folder is missing. Put it in and restart.` When the medium comes back later, the note reads `The SD card is back. Restart to use its settings and cores.`; nothing that was read at the start is read again under you. When two media have the same serial number (a copy of a stick made block by block), the note reads `Two media have the same serial number. Take one out and restart.`; nothing is written until only one is left.

## 8.20 MultiCore folder

8.20.1 The MultiCore folder holds everything: `cores` (the cores with their ROMs, saves and configs, and in `cores/apps` the programs they load), `trx` (the settings of the host), `caches` (what the host keeps to open faster, 6.9; it may be deleted, and a move does not copy it), `patches`, `report` and `txu` (host updates). The flash drive keeps only `settings.ptr`, which says where the folder is, the recovery copy of the host, the copy for the fast start, and for now `netdrives.u2a` for older cores. An installation from before 0.4.0 stays as it is until you move it here. It can lie on the SD card or on a USB stick, in the root or in any folder.

![The page MultiCore folder with its choices](img/host-multicore-folder.png)

*Figure 8-7. The MultiCore folder. The settings still lie outside it, so the first row offers to put everything in.*

8.20.2 On tab 3 press **RETURN** on `MultiCore folder`. The list offers:

- `Move all to another medium or folder`: choose a medium (the list shows its size and free space) or `Another folder (File Browser)`. The settings go with it when they are in the folder now.
- `Put everything into the folder`: shown when something of MultiCore lies outside it. The line under the title says what: settings in the flash, and patches, bug reports and updates in the root of a medium. All of it goes into the folder, passwords and keys too. When `cores` lies in the root of the medium, the row is `Put everything into /MultiCore`, and the folder is renamed first. Files that are not MultiCore's stay.
- `Remove the unfinished copy`: only when a copy to another medium was cut. It deletes the half copy (`cores.new`). When that medium is not in the board, the row is `Forget the unfinished copy`.

8.20.3 The host says what it will do and how much room it needs. When other settings lie at the new place, it says that they are replaced. **RETURN** starts, **<-** cancels. Every file is read back. **<-** also stops a running copy; then everything is as it was. From the question until the restart nobody else can change these folders: FTP answers `450`, and the web page takes no upload. A file over 4 GB does not fit on a FAT32 medium; the host says so before it starts.

8.20.4 At the end you choose whether the old copy stays (`Keep the old copy` is selected) or goes. A file that is not at the new place, or that changed after it was copied, always stays. The hidden files of `cores` (the `.DS_Store` and `._` files of a Mac, files with the hidden attribute) go along with the rest. Cores made with an SDK before 0.8.0 still read the settings in the flash. The board restarts.

8.20.5 If the power fails during a move, nothing is lost. The next start uses the old place or finishes the move. When a copy was cut, the menu shows `A copy of MultiCore was cut. See F8, MultiCore folder`: start the move again, or remove the unfinished copy there.

8.20.6 To use a MultiCore folder that is there already, for example `/SD/Part2/TRX64`: put the cursor on it in the File Browser and press **H**. It must hold a folder `cores`. When it has settings of its own and your settings are kept in the MultiCore folder, its settings are used.

8.20.7 New patches, bug reports and host updates go to `patches`, `report` and `txu` in the MultiCore folder. Patches and updates at the old places, `/SD/patches` and `txu` in the root of a medium, are still found. Without the medium that holds the folder the board starts, but has no boot menu, no network settings and no passwords (8.19.3).
