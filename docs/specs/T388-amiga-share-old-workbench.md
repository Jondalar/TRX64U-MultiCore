# T388 — The Amiga cores' shared folder works with every Workbench from 1.3 on

**Status:** IN PROGRESS (2026-12-30): built on branch `share-old-workbench`, proven in an emulator with Kickstart 1.3, 2.04 and 3.1; not on the core, not with a real Workbench 1.3, 2.04 or 2.1.
**Architecture:** PASS (2026-12-30), notes answered in the text.
**Repo:** trx64-mc/amiga, branch `share-old-workbench`: `cores/common/share_disk/` (the driver disk, one for both cores), its build `tools/share_disk.py`, tests in `tests/share/`. No gateware, nothing in the SDK or the platform.
**Number:** T388.
**Origin:** GitHub issues #537 (a bug) and #538 (a wish), both from 66dude. Decided by Alex on 2026-12-30: Workbench 1.3 and 2.04 both get the shared folder.
**Depends on:** T362 (the shared folder), T370 (hard disks with Kickstart 1.3 and 2.04; released with 0.10.0).
**Milestone:** M3.

---

## §1 The problem

A person with an Amiga core and a hard disk image picks a folder in the menu, inserts the driver disk and double-clicks `Install`. From then on the folder is the disk `Shared` on the Workbench.

- **P1 Workbench 2.1 on Kickstart 2.04 is refused (#537).** `install.c` asked for `dos.library` 38. That library is in the Kickstart, and Kickstart 2.04 has 37.44. So `Install` always said "This system disk has no
  drawer Devs/DOSDrivers", whether it is there or not.
- **P2 Workbench 1.3 and 2.0 have no `Devs/DOSDrivers` (#538).** The drawer came with 2.1. Before, a device came from a startup file.
- **P3 The two programs use calls that Kickstart 1.3 does not have.** Read in the code:

  | Library | Call (offset) | Used in | In 1.3 |
  |---|---|---|---|
  | exec 36 | `CreateIORequest` (-654), `CreateMsgPort` (-666) | driver | made by hand: `AllocMem`, `AllocSignal` |
  | dos 36 | `LockDosList` (-654), `UnLockDosList` (-660), `AttemptLockDosList` (-666) | driver, Install | `Forbid`, `Permit` |
  | dos 36 | `RemDosEntry` (-672), `AddDosEntry` (-678), `FindDosEntry` (-684), `MakeDosEntry` (-696) | driver, Install | the list itself: `DosInfo.di_DevInfo` |
  | dos 36 | `System` (-606) | Install | not needed (D2) |
  | dos 36 | the result of `Close` | Install | there is none: what was written is read back |
  | intuition 36 | `EasyRequestArgs` (-588) | Install, Remove | `AutoRequest` (-348), with exec's `RawDoFmt` for the text |

  `CreateNewProc` and a notification are not used. The packets the driver answers are the same; 1.3 sends fewer of them.
- **P4 The person's own startup file has to be changed.** A mistake there and the Amiga does not start any more.
- **P5 A system that cannot take the driver gets a wrong or no explanation:** a full or protected disk, a floppy disk, a missing `C:Mount`.
- **P6 The disk is moved.** A hard disk with the driver on it is also started on another core, in another emulator or on a real Amiga.
- **P7 The limits of 1.3 are written nowhere.**

## §2 Scenarios

| # | Solves | Scenario | Test | Result, 2026-12-30 |
|---|---|---|---|---|
| S1 | P1 | Kickstart 2.04 and a system disk with `Devs/DOSDrivers`: Install puts the entry there, the volume is there at once and after a reset, Remove takes it out | `safe.sh` with `MODEL=A600 CTRL=uae` | PASS, 13 of 13, with `C:Mount` and the commands of 3.1; a Workbench 2.1 was not at hand |
| S2 | P2, P3 | Kickstart 1.3: Install, the volume at once and after a reset, files both ways, another folder without a reset, Remove | `old.sh`, Kickstart 34.5 | PASS, 12 of 12, with the files of a Workbench 1.2 disk; a 1.3 one was not at hand |
| S3 | P2 | Kickstart 2.04 without the drawer: the same; the lines go into `S/User-Startup` when the startup sequence runs it | `old.sh`, Kickstart 37.175 | PASS, 12 of 12, with the same files; a Workbench 2.04 was not at hand. The `S/User-Startup` case is a disk made for the test |
| S4 | P4 | Install twice: the lines are there once. Remove: the file is byte for byte as before, with its protection bits and comment | `startup.sh`, `old.sh` | PASS: 1.3 and 2.04 (all files of the system disk compared) |
| S5 | P4 | Every call of the change fails, once or from there on, or the power goes: the old file or the new one, whole | `startup.sh`, with controls | PASS, 1070 checks; 9 controls (the program made worse in one place), all found |
| S6 | P5 | A full disk, a write protected one, a floppy disk, a protected startup file, half a block: a sentence that says what is wrong, nothing changed | `old.sh` | PASS on 1.3 and 2.04: five dialogs, the disks compared |
| S7 | P5 | `Devs/DOSDrivers` is there and `C:Mount` is not: a sentence, nothing changed | `safe.sh` | PASS on 3.1 and 2.04 |
| S8 | P6 | The driver on a machine without the window: it starts, no `SHARE:`, no write to the window | `old.sh`, last start | PASS on 1.3 and 2.04; on the way with `Devs/DOSDrivers` proven in T362 |
| S9 | - | Workbench 3.1 behaves as before | `safe.sh`, Kickstart 3.1 | PASS, 14 of 14, also: lines of an older system go when the entry comes |
| S10 | P7 | The README names the limits of 1.3 that were seen | README | done |
| S11 | P2 | A double click on `Install` from the Workbench of 1.3 | by hand in the emulator | PASS: icon of the driver disk, both dialogs, icon `Shared` at once; its window is empty (P7) |
| S12 | all | A person's own Workbench 1.3, 2.04 and 2.1 on the core | board | open |

## §3 Decision

- **D1 One driver disk.** `Install` looks at the system, not at a version: with `Devs/DOSDrivers` (and Kickstart 2.0 or later) it does what it did before. Without it, it uses a startup file.
  The menu makes the driver disk from the running `.cor`, never from the copy on the card, which stays the old one after an update. An older driver disk on the card or in a drive is replaced.
- **D2 The driver mounts itself; no mountlist and no `C:Mount` on the old systems.** `L/trxshare-handler` started as a command (it then has a CLI, a handler never has one) puts `SHARE:` into the system's list and
  starts itself. Weighed against an entry in the mountlist: the `C:Mount` of 1.2 (read on the disk) knows neither `FROM` nor a word that starts the handler at once, that of 1.3 and 2.04 was not at hand to be read;
  `Mount` ends with an error when the device is already there, and an error of 10 ends a startup file. The driver as a command always ends with 0, needs only the Kickstart, and the person's mountlist stays untouched.
- **D3 Which file:** `S/User-Startup` when `S/Startup-Sequence` names it outside a comment, otherwise `S/Startup-Sequence`. Five lines in the form of Commodore's Installer, `;BEGIN TRX64 shared folder` to
  `;END TRX64 shared folder`, with `If EXISTS` around the command, so that a deleted driver does not stop the start.
- **D4 At the top of the file,** behind lines that begin with a dot. At the end a `Quit`, an `EndCLI` or an `If` of the person's own could keep them from being run.
- **D5 The file is never written in place.** The new text goes into `S/trxshare.new`, is read back and compared, gets the old file's protection bits and comment; then the old file becomes `<name>.trx-old`, the new one takes
  the name, the old one is deleted. If the power goes between the two renames, the next Install or Remove puts the old file back, with `Devs/DOSDrivers` too. When both files are there and differ without our lines (the person made a new one),
  both stay and the program says so. A startup file that is a link is refused. A file protected against writing or deleting is not touched. A file longer than 32 KB is not either.
- **D6 A system started from a floppy disk** is refused on the old way: the driver would fit on some disks and not on others. On the way with `Devs/DOSDrivers` nothing changes: there it goes as far as there is room, as before.
- **D7 Another machine:** the command looks for the window's name first and does nothing at all without it. With `Devs/DOSDrivers` the handler is loaded and is an empty drive, as before.
- **D8 In 1.3 the volume says it is of the old file system** (`DOS\0`), because programs of that time know no other type.
- **D9 A missing `C:Mount`** with `Devs/DOSDrivers` is said before anything is written. Before, the files were installed and the message asked for a reset that could not help.
- **D10 The driver keeps one way for all versions where it can** (ports and requests are made by hand everywhere); only the list of devices has two.

## §4 Out

- Kickstart 1.2: the core has no hard disks there (T370). `Install` says so.
- An entry in the person's mountlist (D2).
- An installation on a floppy disk (D6).
- Workbench 2.04 with a `Devs/DOSDrivers` drawer made by hand: nothing mounts from it at start; the README says to rename it and start `Install` again.

## §5 Decisions taken while building

- A startup file that somebody has open for writing gives "object in use" and not "not found": the first version took it for a missing `S/User-Startup`. Found by `startup.sh`, repaired.
- The protection of the startup file is looked at before the question, not after it: seen in the first emulator run.

## §6 What ran, 2026-12-30

FS-UAE 3.1.66 with the application's own `amiga_share.cc` behind the window (`tests/share/emu`); Amiga 600 (68000) for Kickstart 1.3 and 2.04, Amiga 1200 for 3.1. The hard disks were at the emulator's
controller for 1.3 and 2.04, not at the core's IDE port with `lide.device`. The Kickstarts are the originals; their Workbench program is in the ROM for 1.3 and 2.04.
Also green: `tests/share/run.sh` (857 checks), `ci/lint.sh tree`.

Not run: the core itself (gateware or board); a complete Workbench 1.3, 2.04 or 2.1; Kickstart 1.2 (the refusal); Kickstart 2.05 and 3.0; a startup file the disk has no room for after the check (S5 has it as a unit).

**Review, 2026-12-30:** seven findings; six repaired (commits 86121f7, 944c296, ead806a), the drawer made by hand is a line in the README. The worst: a core updated from 0.9.0 or 0.10.0 kept the old driver disk. After it
`startup.sh` 1788 checks with 12 controls and `run.sh` 858 checks pass. The emulator once more, after the repair:
`old.sh` with Kickstart 1.3 and 2.04 12 of 12 each, `safe.sh` with 3.1 and 2.04 14 of 14 each. By hand on 1.3 and 2.04: with only `Startup-Sequence.trx-old` on the disk both ways of the README bring the system back; with two
different files `Install` and `Remove` say so and change nothing. The sentences for a link and for a name that could not be given back were not seen on a screen.
