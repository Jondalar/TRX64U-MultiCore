# 15. Troubleshooting

## 15.1 How to use this chapter

15.1.1 Find the symptom. Do the action. If the action does not help, report the problem (15.4).

## 15.2 Symptoms

| Symptom | Cause | Action |
|---|---|---|
| After the install the old firmware starts, not the host menu | The boot behaviour is `Auto` and the auto entry is the backup of the old firmware (2.6.2) | Hold **C=** from the power-on (4.7.3) |
| No picture at all | The screen cannot take the mode | Press **V** (the Picture page opens), **DOWN**, **RETURN**. Press a key within the `Confirm time` (12 s by default) when a picture shows. The host saves the mode that you keep (3.6) |
| The edges of the menu are cut off: the top line, the key line, the sides | `Picture` still holds a value set by hand for another screen, or the screen enlarges the picture (overscan) | **F8**, `Picture`, `Auto`. If the edges are still missing: set the picture size of the screen to `Just scan`, `Screen fit`, `1:1`, `Full pixel` or `PC`. If it has no such setting: `Picture`, `1280 x 720`. The menu then has a black margin |
| No picture on composite or S-video | The host's `Analogue out` is `Off` (host menu), or the core's `Analog` row is `Off`, or the core is the Neo Geo (HDMI only, 11.16.5). The menu of `trx64u` has the row `Analog video mode` (3.6.5) | Set `Analogue out` (8.1.7) or the core's `Analog` (11.1.8). Use HDMI for the Neo Geo |
| `Sorry, the flash is protected. Deactivate and reboot?` when you start an update | `Protect Flash from updates` is on, and the board had no power cut since the last core | **RETURN**. The board restarts. Then start the update again. The setting stays on (8.5.8) |
| `SD card with your settings is missing: defaults, nothing saved. Put it in and restart.` (or `USB stick ...`) | `settings.ptr` names a medium that is not in the board (8.19) | Put the card or stick back, restart. Nothing was saved in the meantime |
| `Sorry, the flash is protected.` and `Deactivate once and update?` when you start an update | `Protect Flash from updates` is on; the flash is not locked (a core started by the power cycle) | **RETURN** lets this one update go on, **<-** leaves. The setting stays on (8.5.8) |
| Installer: `This file is for another board.` | The package has no host for the FPGA of the board. A release from 0.4.0 on holds the host for the XC7A50T and the XC7A100T, an older one only for the XC7A50T | Take a release from 0.4.0 on |
| Installer: `This board has another flash chip:` or `This board has an unknown FPGA.` | Another board | Do not install. Nothing was written |
| Installer: `The flash is locked until the board has no power. Switch it off and on, then start this file again.` | The flash chip takes no change of its write protection until the power goes off. Nothing was written | Switch the board off and on, then start the file again. If it comes again when you start from MultiCore: set `Protect Flash from updates` to `off` in F8, then start again (8.5) |
| Installer: `The protection could not be lifted.` | The flash chip kept its write protection. The firmware was not written; a new installation may have its files on the card or stick and its boot menu already | Switch the board off and on, then start the file again. If it comes again, report the screen (15.4) |
| Installer: `This file is damaged:` | The file is damaged | Copy the file again. Compare it with `SHA256SUMS`. Nothing was written |
| Installer: `Backup: no room on /...` or `No card and no stick found.` | No medium has room for the backup and the old firmware | Free space or insert a medium. Select **Try again** |
| Installer: `The backup could not be written.` | The medium is not writable, is full or was pulled | Use a medium that is writable and has room. Nothing was written to the flash |
| Installer: `The medium that you chose is gone,` | The card or stick was pulled or changed after you chose it | Put it in and run the file again. Nothing was written |
| Installer: `The boot menu could not be written.` on the last page | The flash drive or the medium of the settings took no file | The menu comes up. Add the cores there (3.3) |
| Installer: `Flash NOT complete:` | A part did not verify after three tries | **Do not switch off.** Select **Start it now** and run what the page names: the original update file of your old firmware, or over MultiCore the same file again (2.5.2, 14.3a). Report the screen (15.4) |
| Installer: `Cancelled` and `Nothing was written.` | RUN/STOP or the menu button on a question, or **Cancel** on the summary, which is preselected | Nothing changed. Run the installer again when you want it (2.4) |
| Installer, over MultiCore: `No room for the backup` | No medium has room for the backup of the flash | Insert a medium with room. Select **Try again** (2.4.10) |
| Menu: `No auto core is set`, `Auto core: file missing`, `Auto core: file changed (press R to check it)`, `Auto core: refused (see its badge)` | The rules 6 to 9 (under `Last` the notes begin `Last core:`) of the boot behaviour (4.7.2); with `Last`: `Last core: none yet or no longer in the menu` | Set the auto entry (7.2). Plug in the medium. Press **R** (4.4.2) |
| Boot menu lists no core | The cores are not in `menu.cfg` | Add them with **A** in the File Browser (3.3) |
| Badge `missing` | The medium or file is gone | Plug the medium in. Press **R** |
| Badge `changed` | The file is not the one that was added | Press **R** to check it. Or remove the entry (7.4) and add it again |
| Note: `Partial core from 0.3.x: get its large version in F5 Download.` | The `.cor` holds a partial bitstream of 0.3.x | Install its large version: F5 Download |
| Note: `refused: routed against host <key>, this host is <key>` | The `.cor` is built against another host image | Install the core again with F5 Download |
| Core stays held, the screen names a missing file | A required ROM is not there | Put the file in `roms/` in the folder of the core (12.2). The core starts by itself |
| VIC-20 stays held and names the KERNAL | `roms/` holds only an NTSC KERNAL (`kernal.901486-06.bin`, `kernal-ntsc.bin`): it is no PAL KERNAL | Put the PAL KERNAL (`kernal.bin` or `kernal.901486-07.bin`) in `cores/vc20/roms/` (12.4.4) |
| VIC-20 or C16 / Plus/4 in System Mode NTSC: the picture sits right of and below the centre, a notice names the NTSC KERNAL | The NTSC KERNAL is missing, so the PAL KERNAL runs | Put the NTSC KERNAL in the core's `roms/` and reset (11.4.1, 11.5.1) |
| A ROM row of F5 shows `chosen file missing, Auto used` in yellow | The chosen file is gone, has the wrong size or another content | Choose the file again, or `Auto` (12.2.8) |
| A joystick or a mouse does not move the menu | `Joystick in menus` is `Off`, the default since 0.3.4 | Set it `On` in F8, tab 1 (8.1.9) |
| F3 **RETURN** on a `.zip`: `No application in the folder cores/apps opens this file.` | `unzip.u2a` is not in `cores/apps` on the card or stick | Copy the file from the release into `cores/apps` on the card or stick |
| Core says a file has the wrong size | Wrong ROM | Use the file with the size that the screen shows |
| Amiga: `Kickstart not found` | No `.rom` in the `roms/` folder of the core | Put a 256 KB or 512 KB `.rom` in `cores/amiga/roms/` |
| ZX Spectrum Next: `Error initializing SD card!` | No `next.img` yet | Put the image in `cores/zxnext/roms/` or mount one (11.12). The core looks again every second and starts over when the image is there |
| Header: `no network` | No link or no address | Check the cable. F8, tab 2, shows the link state (8.13) |
| After a direct start the core is not the one you want | The auto entry | Change it on **F7** with **A** (7.2) |
| Cannot get back to the host: F8 System has no `Return to host menu` | The core cannot give the FPGA back to the host (the TRX64 core) | Switch the power off and on. Hold **C=** (3.7.2) |
| The menu of a core is cut at the right | The screen mode is narrower than 960 px and the core is an older build | Use the `.cor` of the current release: it has the compact layout (4.10) |
| After a change of the picture the screen goes back by itself | The host and the cores ask for the `Confirm time` (12 s by default, 8.4.9; a core built before T395: 8 s): any key keeps the mode. **LEFT** and **<-** go back at once | Press a key (not **LEFT** or **<-**) in that time (8.4.8), or choose a longer `Confirm time` |
| The picture stays black after a change of the mode until the cable is replugged | The screen or capture device did not see the short gap | Choose a longer `Sync pause` in F8 (8.4.9) |
| ZX Spectrum Next: `wrong board revision` | The `Board issue` is higher than the `TBBLUE.FW` on the image takes | Set `Board issue` to `Auto` (the default: the core reads `TBBLUE.FW`) or to a lower issue (11.12.3a) |
| The case LED does not flicker with the floppy | The row `LED Load Indicator` is `Off`, or the core has no such row (it has one in the Amiga, CPC and the cores with a 1541), or the host's row `LED 1` is not `Auto` | Set the row to `On` (the default) and the host's row `LED 1` to `Auto`, or set `LED 1` to `Drive`. See 11.1.9 and 8.1.10 |
| An LED at P6 does not follow the F8 row `LED 1`, `LED 2` or `LED 3` | The core is older than these rows, or it runs since before the change, or it does not bring out the signal (`Drive`, `Hard disk`, `Audio filter`) | Start the core again; take a newer release of the core. See 8.1.10 and 11.1.9b |
| No sound on the optical (S/PDIF) output | The core was built without the output (no red light in the audio jack while it runs), or the receiver is on another input | Look into the jack with nothing plugged in: a red light means the output runs. Take a newer release of the core. See 3.5.4 |
| A two-colour LED shows the drive and power colours the other way round in the C64U firmware | The cores use LED 1 for the drive and LED 2 for power (11.1.9). The firmware's default is the opposite: `Output 1` is `On`, `Output 2` is `Drive A Act`. This is a setting, not a fault | Connect the drive colour to LED 1 and the power colour to LED 2. In the firmware's `LED Lighting` settings, set `Output 1` to `Drive A Act` and `Output 2` to `On`. See 11.1.9a |
| Start refused: `the flash could not be protected (...); nothing was started` | The write protection of the flash did not take | Read 8.5.5 |
| The screen stays dark after a power cycle; the host does not come | The host application in the flash is damaged or was replaced | Put `hostrecovery.bin` in the root of a stick or the SD card and wait about a minute (14.5) |
| Board does not start after a power cycle | The flash is damaged | Use the cable (14.6) |

## 15.3 The network

15.3.1 The web page is at the address on F8, tab 2 (8.13), port 80. The JSON is at `/v1/status` (16.3), the text of the bug report at `/v1/report`. FTP is on port 21. None of these asks for a
password (16.1, 16.2). The remote-control routes `/v1/ui/...` need a token (1.4).

## 15.4 Report a problem

15.4.1 Send:

- a **photo of the screen**,
- the **core and its version** (the boot menu shows them; the Home page of the common menu shows core, version and
  application build) and the id of the release,
- the bug report of the host, if the host starts (chapter 10). For a start that went wrong: the file `startlog.txt` in the folder `report` on the SD card,
- what you did, step by step, and what you expected,
- for a ROM problem: the message on the screen, and the file name and size on your stick.
