# TRX64U MultiCore

TRX64U MultiCore is a firmware for the C64 Ultimate (C64U). It runs different FPGA cores.

## [Download: trx64.org/mc/download.html](https://trx64.org/mc/download.html)

Pick your FPGA, the installer and the cores, and get one ZIP. The [guide](https://trx64.org/mc/install.html) shows every step.

> **DISCLAIMER.** This is a hobby project. You install it at your own risk. We give no support. We accept no
> liability for bricked boards or for any other damage.

![The boot menu of the host](docs/manual/img/host-boot-menu.png)

*The boot menu on the screen of the board.*

![The boot menu in a browser](docs/manual/img/web-boot-menu.png)

*The same board in a browser on a PC, a tablet or a phone.*

## 1. Description

The release contains the host firmware; the cores come from the download page or F5 Download. The host starts and shows the boot menu.

A core is a complete machine in the FPGA, a whole bitstream of its own. The host starts it from a `.cor` file on a USB stick or an SD
card. A `.cor` of 0.3.x that holds a partial bitstream is refused: install its large version.

The cores of this project: C64 (`trx64u`, `trx64uk` with the VIC-II Kawari), VIC-20, Commodore PET, Commodore 16/Plus/4,
Commodore 128, C64 with SuperCPU, Amiga 500, Amiga 1200, NES, Super Nintendo, Neo Geo, ZX Spectrum 48K/128K,
ZX Spectrum Next, Amstrad CPC and one demo core from DDT. From 0.3.7 on they live in repositories of their own (most in the
organisation [trx64-mc](https://github.com/trx64-mc), the C64 in [TRX64 Ultimate](https://github.com/Jondalar/TRX64-Ultimate)) and come through the registry: the download page and F5 Download on the board. From 0.4.0 on the release of this repository carries the host only.
Many more cores are in the registry, among them Atari 800 XL, Apple IIe, Game Boy, Game Boy Advance, TI-99/4A, ColecoVision and Vectrex.
The port diagnostics core is in the archives of the release.

ColecoVision, TI-99/4A and Defender belong to their author, OldMan2525, in
the repositories (`OldMan2525/coleco-trx64u`, `ti99-trx64u`, `defender-trx64u`). You install them from the registry with F5 Download.

The C64, VIC-20, PET, C16/Plus/4, C128, SuperCPU and Amiga cores are maintained, the others are experimental. The state of each core is in the
[core table in the wiki](https://github.com/Jondalar/TRX64U-MultiCore/wiki/Cores) and in
[manual chapter 11](docs/manual/11-cores.md). The host, the core application and each core have their own version
number (SemVer). All version numbers are below 1.0. The boot menu shows the version of each core.

The video output is HDMI, and the A/V port (RGB, S-Video, composite) for every core except the Neo Geo
([manual 11.1.8](docs/manual/11-cores.md)).

The original firmware stays available. You start its `.cfw` file from the boot menu
([manual chapter 13](docs/manual/13-full-firmwares-cfw.md)).

The cores Amiga 500 and 1200, Commodore 128, 16/Plus/4, PET, VIC-20, C64 with SuperCPU, Amstrad CPC, Neo Geo, NES, Super Nintendo, ZX Spectrum and ZX Spectrum Next have a repository of their own in
the organisation [trx64-mc](https://github.com/trx64-mc) (`amiga`, `c128`, `c264`, `c64scpu`, `cpc`, `neogeo`, `nintendo`, `pet`, `sinclair`, `vc20`), with their own releases and their entry in the registry
(T336). This repository builds the host, the core application's base and the Port Diagnostics core `diag`.

The source code of the TRX64 bitstream is in the [TRX64 Ultimate project](https://github.com/Jondalar/TRX64-Ultimate).
`trx64u.cor` and `trx64uk.cor` are built and released by their own projects ([TRX64 Ultimate](https://github.com/Jondalar/TRX64-Ultimate),
[TRX64-Ultimate-Kawari](https://github.com/Jondalar/TRX64-Ultimate-Kawari)). The release of this repository carries no file of theirs: you install them
from the registry with F5 Download.

> **NOTE.** The release contains no ROM, Kickstart or disk image. You must supply them
> ([manual chapter 12](docs/manual/12-roms.md)).

## 2. Applicability

> **IMPORTANT.** This project tests the firmware on the **C64 Ultimate (C64U)** and the **C64C Ultimate**. Other boards are not tested by this project.

- **C64 Ultimate (C64U):** tested. It has the XC7A50T FPGA.
- **Ultimate 64 Elite II:** not tested by this project. The MERIDIAN project uses the host 0.2.1 and its own core on an Elite II
  every day ([MERIDIAN_Elite2](https://github.com/Retro-Modern/MERIDIAN_Elite2)). The Elite II has the same mainboard and the same FPGA as the C64U.
- **C64C Ultimate:** it can contain the newer XC7A100T FPGA. Supported from release 0.4.0 on, tested successfully in the team on the C64C Ultimate in beige and Starlight. More cores for it follow.
- **C77 (XC7A100T):** not tested. **The other Ultimate boards (Cyclone based):** not supported.

F8 of the host shows the FPGA. From release 0.4.0 on the installer holds the host for the XC7A50T and
the XC7A100T. It accepts only the W25Q128 flash chip. On any other FPGA or flash chip it stops before it writes anything.

## 3. Installation

Build your ZIP on the [download page](https://trx64.org/mc/download.html): your FPGA, the installer, the cores you want. You can also take the
installer alone and install the cores later with F5 over the network.

![A page of the installer](docs/manual/img/installer-folder.png)

1. Unzip everything into one folder on a USB stick. Use the `.ue2` installer if the board
   has the Commodore firmware 1.1.0. Use the `.cfw` installer if the file browser of the board takes a `.cfw`.
2. Put the stick into the board. Switch the board on.
3. Open the file browser of the firmware. Select the installer. Select **Run Update**.
4. Answer the questions: where MultiCore goes, which folder, what starts at power-on, whether to take the cores.
   RETURN is a safe answer on every page. On the summary select **Install** with the cursor key and press RETURN.
5. The installer saves the old firmware, copies the cores, writes the flash and restarts the board. If the screen stays dark, switch the power off and on.
6. The original firmware starts, unless you chose the boot menu: the boot behaviour is `Auto`, and the default entry is the backup of
   the original firmware.
7. To open the boot menu, hold **C=** while you switch the board on. To show the boot menu at every start, set
   `Boot behaviour` to `Menu` in F8 Settings ([manual 8.2](docs/manual/08-settings.md)). `Last` starts the core that was
   started last.

> **NOTE.** [Manual chapter 2](docs/manual/02-installation.md) shows each step with its screens. Updates come as a
> `.txu` file ([manual chapter 9](docs/manual/09-update-restore-package.md)).

## 4. Risks

> **WARNING.** The installer writes the flash of the board. A power loss during the write can leave the board unable
> to start. Do not remove the power while the installer runs.

- Before the write, the installer saves the flash to the stick. It also keeps the original firmware as a `.cor`
  file. To restore the original firmware, select this file in the file browser of the host and press **R**
  ([manual 14.2](docs/manual/14-recovery-and-way-back.md)).
- If the screen shows no picture, press **V**, **DOWN**, **RETURN**. The host then sets the next video mode
  ([manual 3.6](docs/manual/03-first-start.md)).
- If the host application in the flash is damaged, the board repairs itself at power-on from `hostrecovery.bin` (in the release) on
  a USB stick or the SD card, or from its copy on the board ([manual 14.5](docs/manual/14-recovery-and-way-back.md)).
- If the board does not start at all, you need a USB-Blaster cable ([manual 14.6](docs/manual/14-recovery-and-way-back.md)).
- The updater of the original firmware replaces the host. To get the host back, run the installer of this release
  again ([manual 14.4](docs/manual/14-recovery-and-way-back.md)).
- By default, FTP asks for no password; the web page asks for a PIN that goes over the network unencrypted. Use the board only in a network that you trust.

Read the warnings in [manual chapter 1](docs/manual/01-safety-and-applicability.md) before you start.

## 5. Documentation

- [Manual](docs/manual/00-index.md)
- [Bug report](docs/manual/10-bug-report.md)
- For developers: [The TRX64 SDK, step by step](docs/dev/sdk-guide.md),
  [Writing a core application](docs/dev/core-app-guide.md),
  [Building your own core](docs/dev/core-guide.md). The same pages are in the
  [project wiki](https://github.com/Jondalar/TRX64U-MultiCore/wiki).

## 6. Licence

- Our own code is under GPL-3.0-or-later (`LICENSE`, `LICENSING.md`).
- Third-party parts keep their licences. [PROVENANCE.md](PROVENANCE.md) lists the origin and the licence of each
  part.
- If you hold the rights to a part and see a problem, contact us. We then remove that part.

## 7. More

- Reporting a fault, asking for a function, sending a patch: [CONTRIBUTING.md](CONTRIBUTING.md)
- Thanks: [THANKYOU.md](THANKYOU.md)