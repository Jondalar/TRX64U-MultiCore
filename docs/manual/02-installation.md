# 2. Installation

## 2.1 What is in the release

2.1.1 **Get your files on [trx64.org/mc/download.html](https://trx64.org/mc/download.html).** Choose your FPGA, the installer and the cores: the page packs them into one ZIP.
The release on GitHub holds the host without cores. `<version>` is the version of the release (for example `0.4.0`).

| File | What it is |
|---|---|
| `TRX64-MC-Install-<version>.ue2` | The installer, one file for both FPGAs. Use it on a board that runs the Commodore firmware 1.1.0 |
| `TRX64-MC-Install-<version>.cfw` | The same installer, with a pre-header. For a board whose file browser takes a `.cfw` |
| `trx64host_update_<version>_50T.txu`, `trx64host_update_<version>_100T.txu` | The update of a host that runs already (2.1.4), one file per FPGA |
| `unzip.u2a`, `registry.u2a`, `netdrives.u2a` | Applications: unpack a `.zip` (File Browser **RETURN**, core menus), F5 Download, network drives. The installer copies them to `apps` in the cores folder (2.4.6) |
| `hostrecovery.bin` | The host application for the recovery (14.5) |
| `TRX64-MC-<version>-cable.zip` | The script for the USB-Blaster (14.6) |
| `SHA256SUMS` | The checksums of the files above |
| `INSTALL.md` | The guide that belongs to this release |
| `ROMS.txt` | What each core needs in its own folder and where the files can legally come from (chapter 12) |

`trex_crt.u2a` (cartridges in `trx64u`) is not a file of this release. It comes with the
TRX64U core (F5 Download, version 0.4.5 or later).

2.1.1a The release also has two archives with the installer, for an installation without cores. Take the one for the FPGA of your board:

| The FPGA of the board | Archive |
|---|---|
| XC7A50T (the C64 Ultimate) | `TRX64-MC-<version>-50T.zip` |
| XC7A100T (a C64C Ultimate can have it) | `TRX64-MC-<version>-100T.zip` |

An archive holds the installer, the applications, `hostrecovery.bin`, `INSTALL.md` and the Port Diagnostics core (11.18) of its FPGA with its tests (`SD.zip`). Install the other cores with **F5** Download (chapter 6).

2.1.1b How to find the FPGA of your board: if the host runs already, press **F8**. The box **Board** shows it. If not, choose
the XC7A50T. The installer does not name the FPGA during a new installation, but it picks the right host by itself, and the page about the cores says when files are for the other FPGA (2.1.1c).

2.1.1c The wrong archive does no harm. The installer holds the host for both FPGAs and writes the one that fits the board. It does not copy a core that is for the other
FPGA, and says so (2.4.13). Get the right cores with **F5** Download (chapter 6) or from the download page.

2.1.1d For the XC7A100T there are fewer cores for now. There is no `trx64u` core for it yet: the `trx64uk` core (F5) and the Commodore firmware, which the installer keeps as a core, are the C64 there.

2.1.2 The installer writes two things to the flash. Nothing else in the flash changes.

- Flash `0x000000`: the bitstream. It holds the host as one flat bitstream (no machine).
- Flash `0x220000` (XC7A100T: `0x3C0000`): the host application. It is the program that shows the boot menu and starts the cores (chapter 4).

2.1.3 The cores are not written to the flash. The installer copies them to a stick or a card (2.4.6).

2.1.4 A `.txu` file (`trx64host_update_<version>_50T.txu` or `..._100T.txu`) updates a board that runs the host already. It is not an installer. Use it as in 9.3. The host refuses the
file for the other FPGA.

## 2.2 The procedure in short

2.2.1 The installation has these steps.

| Step | Action | Result |
|---|---|---|
| 1 | Put the `.ue2`, the `.cor` files and a medium with free space together (2.3) | The medium is ready |
| 2 | Open the file browser of the firmware that runs on the board. Select the `.ue2`. Pick **Run Update** | The installer starts |
| 3 | Answer the questions: medium, folder, power on, cores (2.4.3). RETURN on every page is a safe choice | The summary shows what will be done |
| 4 | Read the summary, select **Install** with the cursor key, press RETURN (2.4.4) | The installer saves the old firmware, copies the cores and writes the flash |
| 5 | Wait for `Installed` | The board restarts by itself |
| 6 | Wait for the start. Does the board not restart, switch it off and on | The old firmware starts, or the boot menu if you chose it (2.6) |
| 7 | Hold **C=** at the next power-on | The boot menu of the host shows (chapter 3) |

## 2.3 Prepare the medium

2.3.1 Use a USB stick or an SD card, formatted FAT32 or exFAT. The medium must have free space for the backup, the restore
bundle, the `.cor` of the old firmware and the files that you copy. The installer shows the free space of each medium and says how much it needs when none has enough (2.4.3).

2.3.2 Have the update file of your present firmware (Commodore or Gideon) on the medium too. You need it only if the write of the flash fails (2.5.2).

2.3.2a Unzip the ZIP of the download page to the medium. The `.ue2` and the `.cor` files must lie in the **same folder**.

2.3.3 The installer searches the media for the `.ue2` or `.cfw` of this very package (the root of each medium and up to three folder levels). It copies every `.cor`, `.cfw`
and `.u2a` that lies in the same folder to the chosen medium (up to 256 files in all): `.cor` and `.cfw` to the cores folder, `.u2a` to `apps` in it, and a `<name>.source` record that lies beside the `.cor` it copied to the folder of that core (2.4.6). `registry.u2a` and `netdrives.u2a` go to `apps` too, also when you copy no cores; `netdrives.u2a` goes to the board's own drive as well, for cores built with an SDK before 0.9.1. It does not copy the installer itself, whatever its name is, and no file whose name starts
with `TRX64-MC-Install`, `trx64host_update`, `trx64_update` or `trxbk`.

## 2.4 Install the host

> **WARNING** The installer writes the flash of the board. A power loss during the write can leave the board unable to start.
> Do not remove power while the page **Writing the flash** shows. The installer verifies each part after it writes and repeats a failed write up to three
> times.

2.4.1 Put the medium in the board. Switch the board on. Open the file browser of the firmware that runs. Select the `.ue2`. Pick
**Run Update**.

2.4.2 The installer shows one page after the other. The logo, the bar with the version (`MultiCore <version>`), the heading with the step (`Step 1 / 9`) and one progress bar for the whole installation stay on the screen.
A step that does not apply to your board is not shown and not counted. A page with a choice and without `F1 back`, the update of a MultiCore for example, shows the FPGA of the board (`XC7A50T` or `XC7A100T`) at the lower right.

| Key | Effect |
|---|---|
| Cursor keys, joystick in port 2 | Select an answer. The selected row is a green bar with a check mark |
| RETURN, SPACE, fire | Take the selected answer |
| RUN/STOP, the menu button | Cancel: back to the menu of the firmware |
| The menu button while the backup is made or the cores are copied | Cancel after the file in work: nothing is in the flash yet, what is on the medium stays |

Nothing is written, neither to the flash nor to a medium, before you select **Install** on the summary.

![The first page: where MultiCore goes](img/installer-medium.png)

*Figure 2-1. The first question. It is asked only when two or more media have room.*

2.4.3 The questions, when the installed firmware is not ours (a vendor firmware, or a self-built one without the word `TRX64` in its application):

| Page | Question | Answers (the first is preselected) |
|---|---|---|
| **Where to install?** | Where the backup and the cores go. Each SD card, USB stick or partition with room for the backup is a row with its name, its drive and its free space | The medium that holds the `.ue2` is preselected. With one medium the page is not shown |
| **Which folder?** | The folder that holds everything of MultiCore: cores, ROMs, saves, settings, patches | `MultiCore`, or the folder that holds a MultiCore already. `New folder ...`: type a name of up to 24 characters (RETURN takes it, F1 goes back). Below that the folders in the root of the medium; the files in the one you choose are not touched. A folder inside a folder cannot be chosen here. Not shown for a medium without a volume serial number, a stick with a GPT partition table for example: it gets the folder `MultiCore`, and the settings go to the board's own drive |
| **What starts at power-on?** | What starts when you switch the machine on | `Your old firmware`: as before; hold **C=** for the boot menu. `Boot menu`: the boot menu every time. You can change this later (8.2) |
| **Copy the cores?** or **Move the cores?** | Take the cores found beside the `.ue2`? The page names them. On another medium they are copied and compared. On the medium of the `.ue2` they are moved into the folder, which is much faster; `moved-cores.txt` beside the `.ue2` says where they are, so the same `.ue2` finds them again. Not shown when there are none | `Yes, all of them`, `No` |

The settings of your old firmware are not touched. They are in the backup.

If no medium has room, the page says how much is needed and how much is free: insert another medium and select **Try again**. If the old firmware cannot be packed as a core, or if the folder of the `.ue2`
cannot be read to its end, holds more than 256 files or holds files whose names have more than 63 letters, the installer says so and asks whether to go on.

![Which folder?](img/installer-folder.png)

*Figure 2-1a. The folder that holds everything of MultiCore.*

![What starts at power-on?](img/installer-power.png)

*Figure 2-1b. What starts when you switch the machine on.*

2.4.4 The summary **Ready to install** shows the medium, the folder, what starts at power-on, the cores, the backup and the FPGA of the board (`Board  XC7A50T` or `XC7A100T`). **Cancel** is selected. To install, press cursor right (**Install**) and RETURN. **F1** goes back to the questions.
Leave the medium in its place. If it is gone when the work starts, or another one is in its place, the page `The medium that you chose is gone,` comes and nothing is written: put it in and run the file again.

![The summary](img/installer-ready.png)

*Figure 2-2. The summary. Installing possibly ends the warranty of your device.*

2.4.5 The installer makes the folder you chose (`/MultiCore` as a rule) on the medium, with `cores` and `trx` in it (the host adds `caches` when it first keeps something there, 6.9). If a folder `/cores` is already in the root of the medium and no `/MultiCore`, the installation stays in the root.

2.4.6 It writes into the cores folder (`<medium>/MultiCore/cores/`), before it writes the flash:

| File | What it is |
|---|---|
| `TRXBK_<date>_nnn.BIN` | The raw backup: bitstream, application and the configuration pages of the flash |
| `TRXBK_<date>_nnn.CFW` | An installable package of the previous state: bitstream, application and the configuration pages (14.3) |
| `<vendor>-<version>.cor` | The previous firmware as a large `.cor` (for example `commodore-110.cor`). The boot menu shows it with the badge `backup` |
| The `.cor` and `.cfw` files from the folder of the `.ue2` | The cores you chose (2.3.3). A file that exists with the same content is skipped |
| `<name>/`, with `roms/`, `saves/` and `configs/` | The core folder (2.7.1) of every `.cor` the installer copied, and of the backup `.cor`. A folder that exists stays as it is. A `.cfw` file gets none |
| `<name>/<name>.source` | The record of a core of the registry (6.5.12), copied from the folder of the `.ue2`, for every `.cor` the installer copied that has one beside it. A record that exists stays when the `.cor` on the card was the same file already; when the installer replaces the `.cor`, it replaces the record too. F5 then lists the core as installed from the registry and offers its updates |
| `apps/*.u2a` | The applications from the folder of the `.ue2` (`unzip.u2a`). They are not menu entries |

If a file cannot be copied, the page **Not every core was copied** names the first one. **Cancel** leaves the flash as it was; **Go on** installs without the missing files.

2.4.7 `<date>` is the date of the board's clock (`YYYYMMDD`). With no valid date, the names are `TRXBKnnn.BIN` and `TRXBKnnn.CFW`. The name of
the `.cor` is the vendor and the version of the old firmware without dots (for example `commodore-110.cor`, `gideon-315.cor`; a version that starts with another digit gives `firmware-<version>.cor`). If the
installer cannot read the version, the name is `backup<date>.cor` (`backup20261113.cor`; `backup.cor` with no date) and the entry shows `Backup <date>`. `nnn` counts up from 000, so a new backup never replaces an older one. After each file the installer reads it back and compares it.

2.4.8 It writes the boot menu where you put the settings: `menu.cfg` with the old firmware first (the default) and one entry for every copied core, up to 256 entries, and `boot.cfg` with the choice of **What starts at power-on?** (8.9). An old `boot.cfg` is kept as
`boot.cfg.bak`, an old `menu.cfg` with another list as `menu.bak`. If they cannot be written, the installer says why and asks whether to go on. The next power-on then brings the MultiCore menu, whatever you chose on the page **What starts at power-on?**; add the cores there (3.3).

2.4.9 If the backup cannot be written, the page **Not installed** says why, for example `DISK IS FULL` or `WRITE PROTECTED` and the file. Nothing is written to the flash. No backup, no installation.

2.4.10 If the installed firmware is ours, the installer has one page before the work, **Ready to update**: it copies no core and does not touch the boot menu. It makes the backup (`TRXBK_<date>_nnn.BIN` and `.CFW`) in the root of the first medium that has room. **Cancel** is selected; press cursor right (**Update**) and RETURN.
If no medium has room, it says so and offers **Try again** and **Cancel**. A firmware is ours when its bitstream carries the stamp and its application in the flash holds the word `TRX64`.

2.4.11 If the host started the installer (a `.cfw` or `.ue2` started from the boot menu, chapter 13) and the flash holds this firmware, the installer makes no backup; the summary says `Backup  none: the flash has MultiCore`. A backup of the host cannot bring the running firmware back.

> **NOTE** The raw `.BIN` and the `.CFW` hold the configuration pages of the flash. Keep the medium safe.

2.4.12 A test package (for example the first package for the XC7A100T) opens with three buttons: **Test install**, **Install** and **Quit**. **Install** is locked until a **Test install** has passed in the same run.

**Test install** writes nothing to the flash. It shows the FPGA, the flash chip and its size, the part and the stamp of the bitstream that is installed, and (on the XC7A100T) whether it is the bitstream of the Commodore firmware 1.2.1. It checks the package and lists the regions that **Install** would write. Then it copies the whole flash (16 MiB) to `TRXFL_<date>_nnn.BIN` on a USB stick or SD card, reads the file back from the medium and compares it with the flash. If no medium has room, it asks `No card or stick with x.y MB free. Insert one. Retry?`. **No** ends the test with `FAILED at step 6`.

Step 2 also reads the write protection of the flash chip (`flash protection: none` or the range). A protection that software can lift is no reason to fail: the step shows `Install unlocks` with the range, the report says `Install lifts the protection`, and the test writes nothing. **Install** lifts such a protection after your last yes, right before its first write; it reads the registers again, and if the range is still protected it stops with `The protection could not be lifted.` The firmware regions are then unchanged. It sets no protection at its end. Only a lock that stays until the power goes off (the chip's SRL bit) stops the installer at the start, with `The flash is locked until the board has no power. Switch it off and on, then start this file again.`, and fails the Test install at step 2. **Install** also checks with the first erased sector of each region that the erase took. A package with a bitstream for the XC7A100T that has no test menu is refused: `Nothing written.`

The screen shows `PASS` or the number of the step that failed. A short text report, `TRXFL_<date>_nnn.TXT`, is saved next to the backup. It holds no settings, names, serial numbers or addresses.

> **WARNING** The `.BIN` holds your settings, the WiFi password included. It is private. Do not publish it. The cable script (14.6) can write it back.

> **WARNING** Keep the `TRXFL_<date>_nnn.BIN`. It is the way back by cable (14.6). The `TRXBK_<date>_nnn.BIN` and `.CFW` that **Install** writes are not for the cable: the installer restores them (14.3).

2.4.13 A package holds a bitstream for the XC7A50T, for the XC7A100T, or for both. The installer writes the one for the FPGA that runs. If the package has none for it, the page says `This file is for another board.` and nothing is written. A `.cor` in the folder of the update file that is for the other FPGA is not copied. When one of them has no file for your FPGA beside it, the page **Copy the cores?** says `Not copied, for another FPGA:` and their number.

Cores for both FPGAs may lie in one folder. On a board with the XC7A100T `<core>_100T.cor` goes to the card as `<core>.cor`, and the file for the XC7A50T is not copied. In the same way `<core>_50T.cor` goes to the card as `<core>.cor` on a board with the XC7A50T. If two files for your FPGA would get the same name, the one with the FPGA in its name is taken.

## 2.5 The write

2.5.1 The installer writes the application, then the bitstream, then the recovery program (14.5). The page **Writing the flash** shows `DO NOT SWITCH OFF!`, the sectors written and, for each part, `waiting`, `writing`, `checking` or `verified`. After each part it compares the flash with the package.

![Writing the flash](img/installer-flash.png)

*Figure 2-3. The flash is written. Do not switch off.*

2.5.2 A failed write is repeated up to three times. If it still fails, the page `Flash NOT complete` names the part. **Do not switch off.** The installer has kept your old firmware in memory:

1. Select **Start it now** and press RETURN. The old firmware starts from memory. The flash is still not complete.
2. Do not switch off. Open the file browser and run the original update file of Commodore or Gideon (2.3.2).
3. Answer **Yes** when it asks `Reformat Flash Disk?`.

![The flash is not complete](img/installer-failed.png)

*Figure 2-4. A part of the flash could not be written.*

If the flash held MultiCore before, the page says `MultiCore starts from memory.` instead: run this file again then, or the backup `.CFW` that the page names. No vendor's update file is needed.

**Try again** writes the part once more. If the old firmware (or MultiCore) cannot start from memory, the page says so, names the backup and offers only **Try again**: go on with chapter 14. Report the screen (15.4).

2.5.3 At the end the installer shows **Installed** (or **Updated**, **Restored**), what the next power-on brings, and restarts the board after five seconds. If something is not complete, yellow lines say what (they change between yellow and white), and the page stays for 20 seconds. `The recovery program is missing.` (14.5): the board works; the MultiCore menu writes the program at its next start.

![Installed](img/installer-done.png)

*Figure 2-5. The end.*

2.5.4 After an update of a host that has started before, the installer writes `Wizard=update` into the section `[Setup]` of its `host.cfg` and shows `The next start shows what is new.`: the next start of the host plays the update
flow once (3.2.4). It looks for `host.cfg` where the settings pointer `/Flash/trx/settings.ptr` says the settings lie (8.19). When the medium of the settings is not in the machine, it writes nothing there and says `The card with the settings is gone.` (or `The stick ...`; `Two media could hold the settings.` for two with
one serial number). The update itself is complete; only the update tour is lost.

## 2.6 The first start

2.6.1 The installer restarts the board. If the board stays dark or does not restart, switch the power off, wait a few seconds, then switch it on.

2.6.2 The host starts. At this first start of a new installation the host menu comes up with the setup wizard (3.2.4); after an update of an installed
host it comes up with the update flow once (2.5.3, 3.2.8). If you chose `Your old firmware` on the page **What starts at power-on?**, the boot behaviour is `Auto` and the default
entry is the backup of the old firmware (2.4.8). From the next power cycle on, the board therefore starts the old firmware, as before the install,
and the host menu does not show. With `Boot menu` it shows every time. At its first start the host writes the bitstream of the old firmware once into the flash drive (`/Flash/legacy`, 13.2.6); later starts only check that file. Without a backup `.cor` the boot menu shows, and its default is the first core that the installer added.

2.6.3 To see the host menu: switch the power off. Hold **C=** (or the fire button of joystick port 1) and switch the power on. The rules
are in 4.7.

2.6.4 The menu shows the entries of 2.4.8. Continue with chapter 3.

## 2.7 The medium

2.7.1 The layout of a medium after the install:

```
/MultiCore/cores/        the .cor files you chose, the backup .cor, TRXBK_*.BIN and TRXBK_*.CFW
    trx64.cor  vc20.cor  amiga.cor  ...
    apps/                unzip.u2a: the application that every core and the File Browser can start
    <name>/              one folder per core, made by the installer for every `.cor` it copies, else by the core at its first start; never part of a release
        <name>.cfg       its settings
        roms/            its ROM files (chapter 12)
        saves/           what it saves
        configs/         its named configs, <config>.cfg, up to 64
anywhere                 your media: .adf .hdf .atr .xex .d64 .prg .nes .dsk ...
```

2.7.2 **Cores.** The host lists the cores that are in `boot.cfg` (chapter 4). You add a `.cor` or `.cfw` with **A** in the File Browser (5.4).
The File Browser shows every folder of a medium, so a core can lie anywhere. Keep them in the cores folder for a clear layout.
The cores folder of a medium is `/cores` (the layout of 2.7.1, an existing installation) or `/MultiCore/cores` (a new installation, which keeps everything of MultiCore in the folder `/MultiCore`).
The host finds the cores in both on every medium, and hides none of them; when both are there (a medium in the middle of a change of layout), it lists both. A core in either layout can be added to
the menu, started, updated and removed with F5, repaired and made from a firmware (9.5); it has its ROM files, saves, configs and applications in the folders beside its `.cor`. A new file goes into
the cores folder that the medium has; a medium with none gets `/cores` from the host and `/MultiCore/cores` from the installer. Where this manual says `cores/`, read the cores folder of the medium in question.

2.7.3 **ROMs.** A core reads its ROM files from `roms/` in its own folder and nowhere else (12.2). The C64 cores use the ROMs that are in the
board's flash. The installer does not write them.

2.7.4 **Media.** Disks, games and images can lie anywhere. You browse to them from the core's menu.

2.7.5 **Settings.** A core keeps its settings in `<name>.cfg` in its own folder (`cores/<name>/<name>.cfg`). A config is a named copy of the settings and of the media that were mounted. It lies in `configs/` of the folder of the core.

2.7.6 **Update of the cores.** Use F5 Download (chapter 6), or copy the `.cor` files of the download page over the old ones. The folders of the cores are not touched.

## 2.8 Check the result

2.8.1 The boot menu lists the backup entry (badge `backup`) and one entry for every core that the installer copied.

2.8.2 Continue with chapter 3.
