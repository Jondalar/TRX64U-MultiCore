# 17. Glossary

| Term | Meaning |
|---|---|
| Host | The boot ROM, the boot menu and the loader in the board's flash. One full bitstream with no core in it |
| Core | One machine and its application. A `.cor` file |
| `.cor` | A core bundle: the core's full bitstream, the core's application and a manifest |
| `.cfw` | A full firmware file: bitstream and application. Also the format of the installer with a pre-header and of the restore bundle |
| `.ue2` | The same package without the pre-header. The Commodore firmware 1.1.0 takes this form. Also an official firmware file that the host restores (9.4) |
| `.txu` | A MultiCore update file. The host installs it with **U** (9.3) |
| Full firmware | A complete firmware that replaces the host until the next power cycle |
| ICAP | The port inside the FPGA through which the host starts a core by IPROG |
| Partial core | A `.cor` of 0.3.x that holds a partial bitstream. A host of 0.4.x refuses it. Its large version replaces it |
| Large core | A `.cor` that holds a full bitstream and its application. The host starts it like a full firmware (no question, 13.5.2). It carries its own copy of the host |
| `.u2a` | An application file that a core or the File Browser starts: `unzip.u2a`. They lie in `cores/apps` (2.7.1). The registry client `registry.u2a` lies in `/Flash/trx` (6.1.5) |
| Config | A named copy of the settings of one core and of its mounted media, a file in `cores/<name>/configs/` (2.7.1) |
| Common application | The one application that runs most cores: file browser, settings, menu |
| `boot.cfg` | The settings of the boot menu, stored in `/Flash` |
| `menu.cfg` | The list of the boot menu (up to 256 cores), stored in `/Flash/trx` |
| Backup `.cor` | The old firmware as a large `.cor`, written by the installer. The boot menu shows the badge `backup`. **R** restores it (9.4) |
| Backup (`TRXBK_<date>_nnn.BIN`) | The raw copy of the flash that the installer writes before it writes the flash (2.4.4) |
| Restore bundle (`TRXBK_<date>_nnn.CFW`) | The installable package of the state before the install (14.3) |
| Boot behaviour | What the power-on does: `Auto` starts the auto entry, `Last` the core started last, `Menu` brings up the menu (4.7, 8.2) |
| Host key | The identity of the host bitstream. No core is bound to it |
| Kickstart | The Amiga's system ROM |
| AGA | The Amiga's advanced graphics chipset (Amiga 1200) |
| OCS/ECS | The Amiga's original and enhanced chipsets (Amiga 500) |
| ROM | A file with the firmware of a machine. Not part of this release |
| JTAG | The programming cable port (USB-Blaster). The FPGA configures from the flash with the cable plugged in. A core that the cable loaded stays until the next power cycle |
| W25Q128 | The flash chip of the board |
| XC7A50T, XC7A100T | The two FPGAs a board can have. A core file is made for one of them (2.1.1b) |
| HDMI | The video output of the host and of every core. The C128 core has an analogue output as well, with its board check open. The menu of `trx64u` has the row `Analog video mode` |
| Compact layout | The layout of the host menu and the core menus in the modes narrower than 960 px (4.10) |
| Cores folder | The folder that holds the `.cor` files of a medium: `cores` in the root of a medium of an existing installation, `MultiCore/cores` in a new one. The host finds both on every medium (2.7.2) |
| Core folder | `cores/<name>/` beside `<name>.cor`: the settings `<name>.cfg`, `roms/`, `saves/` and `configs/` of one core (12.2) |
| EDID | The list of modes that the screen names. The host offers only these (8.4.2) |
| Registry | A list of cores on GitHub that F5 Download reads. The official one is `trx64-mc/registry` (6.1.2, 8.17) |
| Home medium | The medium that F5 Download puts a core on: the medium of the auto entry (6.5.3) |
| Slot | A run of clusters on `/Flash` that the host reserves for one file: the bitstream copy, the application copy and the recovery copy of the host (8.16.2) |
| Tab | One of the four parts of F8 System, picked with the digits 1 to 4 (8.1.1) |
