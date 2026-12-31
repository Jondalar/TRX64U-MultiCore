# 14. Recovery and the way back

## 14.1 The ways back

| You want | Use | Needs |
|---|---|---|
| The vendor firmware back in the flash, as before the install | R in the File Browser (14.2) | The host starts. A backup `.cor` of the install, or an official `.cfw` or `.ue2` |
| The previous flash content with the settings | The restore bundle `TRXBK_<date>_nnn.CFW` (14.3) | A firmware whose file browser offers **Run Update** and takes a `.cfw` (the Commodore firmware 1.1.0 takes only a `.ue2`, 2.1.1) |
| The multi-core host again, after a vendor updater replaced it | The installer of the release (14.4) | A firmware whose file browser offers **Run Update** |
| The old firmware, after the installer could not write the flash (`Flash NOT complete`) | The page itself: **Start it now** (14.3a) | The original update file of Commodore or Gideon |
| Back from a full firmware that you started from the host | Power off and on (13.2.7) | Nothing |
| The host again, after its application in the flash was damaged or replaced (the screen stays dark) | The recovery program (14.5) | `hostrecovery.bin` on a stick or the SD card, or the copy on the board's drive |
| A board that does not start | The cable (14.6) | A USB-Blaster |

## 14.2 Restore the vendor firmware from the host (R)

14.2.1 The installer (2.4.6) writes the old firmware as a large `.cor` to the cores folder of the medium (`/MultiCore/cores`, or `/cores` of an older installation). The boot menu shows it with the badge `backup`.

14.2.2 To restore it: open the File Browser, select the backup `.cor`, press **R**. The pages, the questions and the refusals are in 9.4.

14.2.3 An official `.cfw` or `.ue2` on the list of 9.4.3 is restored the same way.

> **WARNING** The restore removes the host from the flash (9.4.1). The way back to the host is the installer of the release (14.4).

## 14.3 The restore bundle

14.3.1 The installer writes two more files to the same folder (2.4.6):

| File | What it is |
|---|---|
| `TRXBK_<date>_nnn.BIN` | The raw copy of the flash: bitstream, application and the configuration pages |
| `TRXBK_<date>_nnn.CFW` | An installable package of the same state: bitstream, application and the configuration pages |

> **NOTE** The two `TRXBK` files are for this installer (14.3.2), not for the cable. The `.BIN` is not a flash image: it has a header and holds the bitstream, the application and the configuration pages only. The cable script (14.6) takes the `TRXFL_<date>_nnn.BIN` of the Test install (2.4.12), and nothing else.

14.3.2 Start the `.CFW` with **Run Update**. It opens the pages of the installer (2.4.2) with the word `Restore` in the bar under the logo, and checks the package first.

14.3.3 The page **Restore the settings?** asks whether the settings of the backup come back too. `No` is preselected.

- `No`: the settings of the board stay as they are now. The bitstream and the application are restored.
- `Yes`: the saved configuration pages are written back too, after the bitstream and the application.

![The summary of a restore](img/installer-restore.png)

*Figure 14-1. The summary names the backup and what comes back. **Cancel** is selected.*

14.3.4 The page **Ready to restore** shows what will be done. Select **Restore** and press RETURN. Before it writes the flash, the installer takes a **fresh backup** of the present state to the root of the first medium that has room.
If no medium has room, it says how much it needs and offers **Try again** and **Cancel**. If the host started the installer and the flash holds MultiCore, it makes no backup (2.4.11).

14.3.5 It writes the application, then the bitstream, then (with `Yes`) the settings. It verifies each part and repeats a failed
write up to three times. At the end it shows **Restored** and switches the board off.

14.3.6 Switch the power off and on. The restored firmware starts.

> **CAUTION** A power loss while the settings are written leaves default settings. The board still starts.

## 14.3a The installer could not write the flash

14.3a.1 When a part of the flash cannot be written three times, the installer shows `Flash NOT complete` and the name of the part. The flash then holds neither the old nor the new firmware. **Do not switch off.**

![The flash is not complete](img/installer-failed.png)

*Figure 14-2. The old firmware is still in memory.*

14.3a.2 Select **Start it now**. The installer checks the copy of the old firmware that it keeps in memory and starts it. The board works as before, but only until it is switched off.

14.3a.3 In the file browser start the original update file of your firmware (Commodore or Gideon). Answer **Yes** when it asks `Reformat Flash Disk?`. After that update the board is as the vendor delivers it, and you can switch it off.

If the flash held MultiCore before the failed write, MultiCore starts from memory with its menu. Run the same file again there, or the backup `TRXBK_<date>_nnn.CFW` that the page names. Do not use a vendor's update file: that one removes MultiCore.

14.3a.4 If the copy in memory is damaged, the page says that the old firmware (or MultiCore) cannot start from memory and names the backup. **Try again** writes the flash once more. If that does not help: leave the board on if you can and ask for help (15.4). After a power-off the ways are the recovery program (14.5), if it was
written, and the cable (14.6). The same page comes when the application in the flash does not belong to the bitstream that runs: when MultiCore started the installer, and when another firmware runs than the one in the flash.

## 14.4 After a vendor updater

14.4.1 The updater of a vendor firmware replaces the host, if the flash is not protected (8.5, 13.2.7).

14.4.2 To get the host back: run the installer of the release (`TRX64-MC-Install-<version>.ue2` on the Commodore firmware 1.1.0) with **Run Update**
as in chapter 2.

## 14.5 The recovery program

14.5.1 Below the host application the flash holds a recovery program. The installer and every update write it, together with a record of the
host application.

14.5.2 At power-on the boot ROM compares the host application with this record. If the application is damaged or is not the host's own (for
example after a flash patch of another firmware that was started from the host), the boot ROM starts the recovery program instead.

14.5.3 The recovery program looks for the host application in this order:

1. its copy on the board's own drive, `/Flash/trx/hostrecovery.app` (the installer and every update write it when the drive has room);
2. `hostrecovery.bin` in the root of the SD card;
3. `hostrecovery.bin` in the root of each USB stick.

14.5.3a A copy that does not unpack is left out: the recovery program goes on with the next one in this order. With more than one stick it goes on with the next stick.

14.5.3b **The first start after an update to 0.4.0.** The host writes the recovery program with its first start, so until then the recovery program of the host
before is in the flash. It starts `/Flash/trx/hostrecovery.app` if that file is there, also when it does not unpack, and then reads no stick. If the screen stays
dark after the update: switch the power off and on, and wait two minutes. If it is still dark, `hostrecovery.bin` on a stick or the SD card helps only when the
board's drive has no copy (the update says so when the drive has no room for it). In every other case use the cable (14.6).

14.5.4 It keeps looking until it finds one. You can insert the stick while it looks. The screen stays dark while it looks: the recovery
program has no picture. When it finds a file, it starts the host application from it, and the host writes the application back to the flash.
The host then shows the page `Host application repaired`. This takes about a minute.

14.5.5 Get `hostrecovery.bin` from the release:

- the latest release: [hostrecovery.bin](https://github.com/Jondalar/TRX64U-MultiCore/releases/latest/download/hostrecovery.bin);
- an older release: the same file on its page in [the releases](https://github.com/Jondalar/TRX64U-MultiCore/releases), and in its archives.

Take the file of the release that is installed. Copy it to the root of the stick or the SD card, not into a folder (the zip has a top
folder: take the file out of it).

14.5.6 `hostrecovery.bin` is the host application (the RISC-V program at `0x220000`), byte for byte the application that the installer
writes. It is not the bitstream.

14.5.7 If the recovery program finds nothing because no copy is left, or the board shows no sign of life at all, use the cable (14.6).

## 14.6 The cable

14.6.1 You need a USB-Blaster. The cable is the way back when the board does not start. The board has an XC7A50T or an XC7A100T. The script `board_cable.sh` is in `TRX64-MC-<version>-cable.zip` of the release (in the repository: `tools/board_cable.sh`); keep `trx_pkg.py` beside it. It reads the type from the FPGA, because the two parts have different flash maps:

| Part | IDCODE | Bitstream | Recovery program | Application | Flash drive | Settings |
|---|---|---|---|---|---|---|
| XC7A50T | `0x0362C093` | `0x000000` | `0x1E0000` | `0x220000` | `0x400000` | `0xFE8000` |
| XC7A100T | `0x03631093` | `0x000000` | `0x380000` | `0x3C0000` | `0x580000` | `0xFE8000` |

14.6.2 The script has four commands. Add `--dry-run --part 50t` (or `100t`) in front of a command to see the commands without a cable. Nothing runs then.

| Command | What it does |
|---|---|
| `board_cable.sh detect` | Shows the part and the IDCODE of the FPGA |
| `board_cable.sh load <bitstream>` | Loads a bitstream into the SRAM. The flash does not change. Power off and on to go back |
| `board_cable.sh backup <file>` | Copies the whole flash (16 MiB) to a new file. It never overwrites a file |
| `board_cable.sh restore <file>` | Writes a whole-flash backup back. You must type `RESTORE XC7A50T` or `RESTORE XC7A100T` |

14.6.3 The script refuses a bitstream or a backup when the IDCODE inside the file is the IDCODE of the other part. It refuses before it writes anything. A backup file has exactly 16 MiB. The `TRXFL_<date>_nnn.BIN` of the installer's Test install (2.4.12) is such a file. It is the way back by cable: keep it, on a medium you can read with another computer, until the board runs for good. The `TRXBK` files of **Install** (14.3) are not for the cable.

> **WARNING** A backup holds your settings, the WiFi password included. Keep it private. Do not publish it.

14.6.4 The flash holds the bitstream at `0x000000` (the host, one flat bitstream) and the host application behind it. The release has no separate files for them: they are the two parts of the installer, `TRX64-MC-Install-<version>.ue2`. If you have no backup, write them with `openFPGALoader`. Use the addresses of your part (14.6.1):

```
openFPGALoader -c usb-blaster --fpga-part xc7a50tfgg484 -f <bitstream>
openFPGALoader -c usb-blaster --fpga-part xc7a50tfgg484 -f --offset 0x220000 --file-type bin <application>
```

For the XC7A100T use `--fpga-part xc7a100tfgg484` and `--offset 0x3C0000`. If the flash chip is write protected, add `--unprotect-flash` to both commands: without it `openFPGALoader` does not lift the protection.

14.6.5 `--fpga-part` loads a bridge into the FPGA first. After the write the FPGA runs this bridge until the next power cycle. Unplug the cable, then switch the
power off and on after the write.
