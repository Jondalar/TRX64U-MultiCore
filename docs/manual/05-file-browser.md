# 5. File Browser (F3)

## 5.1 General

5.1.1 The File Browser shows the media and the files on them. It adds `.cor` bundles and full firmwares to the boot menu,
starts them once, copies, moves and deletes files and folders (several at once, 5.6 and 5.7), formats a medium, and unpacks `.zip` files (RETURN, 5.10), and starts the update (U), the restore (R) and the
package (P) functions (chapter 9).

5.1.2 The page has two panels. The left panel shows the path and the list: folders first, then files, each sorted as the
file system returns them. A folder has the mark `>`. A file has the mark `*` and its size. The first entry of a folder is
`..` (one folder up). The list holds the whole folder as far as the heap allows (a folder of 1,000 entries on a network drive lists whole). The right panel shows facts about the selected entry (5.3).

5.1.3 The first level (path `/`) lists the media that the host has mounted, for example `SD`, `Flash`, `USB0`, and the network drives of F8 tab 5 (8.18) under their own names. Open a medium
with **RETURN**.

5.1.3a **Home folder.** **O** makes the folder that is shown the home folder. A note names it, and it stays after a power cycle. F3 then opens in that folder,
unless F3 already shows another folder. `..` and **LEFT** lead up to the media as everywhere. The list of media then has the row `[Home]`
behind the media: **RETURN** opens the home folder, **O** on the list of media removes it. When the home folder or its medium is not there, F3 opens on the media and
the setting stays. A choice of a folder or a file (copy, move, import) opens where it always did. The setting is the host's alone; a core has its own home directory
(11.1.5). On the web page the buttons are `Set as home folder` and `Clear home folder`; the operation is `files.set_home` (16.2).

5.1.4 The File Browser lists every file. Only `.cor`, `.cfw` and `.ue2` files can be added to the boot menu or started.

![The first level of the File Browser](img/host-browser-media.png)

*Figure 5-1. F3 File Browser, first level: the media `SD`, `Flash` and `USB0`; the panel names the medium that is selected (here `SD`).* `SD` is listed only while an SD card is in; the picture is from an earlier build, which listed it without one.

## 5.2 Keys

5.2.1 Keys that work on every selection:

| Key | Action |
|---|---|
| **UP**, **DOWN** | Select |
| **RETURN** | Open the selected folder or medium |
| **LEFT** | One folder up, the cursor on the folder that was left (the first row when it is gone or not listed). The same with **RETURN** on `..`. No action at `/` |
| **O** | Make the folder that is shown the home folder (5.1.3a); on the list of media remove it |
| **+**, **-** | One page down, one page up |
| **SHIFT** + **+**, **SHIFT** + **-** | Four pages down, four pages up (to the last or the first row at the end). On a USB keyboard **SHIFT** with the key of **+** or **-**; the bare keys page as before |
| **RIGHT** | Open the configs of the selected `.cor` (4.11). Only when it has configs |
| **SPACE** | Mark the selected file or folder and go to the next row; on a marked row, unmark it. `..` and a medium cannot be marked |
| **C=** + **A**, **C=** + **N** | Mark every row of the folder, unmark every row |
| **V** | Open the Picture page (4.4.3) |

5.2.1a When a folder is damaged and cannot be read to its end, the list shows what was read, and the note says `The folder could not be read to its end`. The files in the list can be used. The web page says the same, and FTP ends the listing with `451`. Copy your files to another medium and format this one.

5.2.2 Keys that depend on the selection:

| Key | Selection | Action |
|---|---|---|
| **A** | `.cor`, `.cfw`, `.ue2` | Add the file to the boot menu (5.4) |
| **A** | `.u2a` | Add the application to the apps folder (5.11.4) |
| **S** | `.cor`, `.cfw`, `.ue2` | Start the file once, without adding it (5.5) |
| **C** | A file or a folder, or the marked rows | Copy (5.6) |
| **M** | A file or a folder, or the marked rows | Move (5.6) |
| **E** | A file or a folder (not `..`, not a medium) | Rename (5.7a) |
| **N** | Any row inside a medium, an empty folder too | New folder in the folder shown (5.7a) |
| **DEL**, **DEL** | A file or a folder, or the marked rows | Delete (5.7) |
| **F** | A medium (first level) | Format as exFAT (5.8) |
| **P** | `.cfw`, `.ue2` | Package as a `.cor` (9.5) |
| **R** | `.cfw`, `.ue2`, a backup `.cor` | Restore the firmware of the board (9.4) |
| **U** | `.txu` | Update the host (9.3) |
| **RETURN** | `.zip` and other files an application takes | Unzip and the other actions of applications (5.10) |
| **H** | a folder that holds `cores` | Use it as the MultiCore folder (8.20.6) |

5.2.3 The footer line shows the keys that work for the selection:

Every footer starts with `UP/DOWN select` (not at 480p, where the room is for the other keys) and ends with `V picture`; on a file or a folder the next words are `SPACE mark`. A list longer than its window adds `+/- PAGE`, and `SHIFT +/- 4 pages` where the line has room for it (it adds no line). A footer that is wider than one line takes two, and the bar grows with it. The panel on the right, the file's foot and its config count are read when the keys have rested for a moment: while you hold a key down the panel shows the name and the size, and no file is opened. A letter key pressed right after a move acts on the selected file at once.

| Selection | Footer between the two |
|---|---|
| A medium | `RETURN open    F format as exFAT    O clear home folder` (a network drive and `[Home]`: `RETURN open    O clear home folder`; `O` only while a home folder is set) |
| A folder | `RETURN open    C copy    M move    DEL delete    E rename    N new folder    H MultiCore folder    LEFT up a folder` |
| Marked rows (any selection) | `C= A all    C= N none    C copy    M move    DEL delete    LEFT up a folder` |
| `..` or an empty folder | `RETURN open folder    N new folder    O set home folder    LEFT up a folder` |
| A `.cor` | `RETURN open    A add    S start    C copy    M move    E rename    N new folder    DEL delete    LEFT up`. With configs: `RIGHT configs` after `S start` |
| A `.cfw` or `.ue2` | `A add    S start    P package    R restore    C copy    M move    E rename    N new folder    DEL delete    LEFT up` |
| A backup `.cor` | `A add    S start    R restore    C copy    M move    E rename    N new folder    DEL delete    LEFT up` |
| A `.txu` | `U update    C copy    M move    E rename    N new folder    DEL delete    LEFT up a folder` |
| A `.zip` (or another file an application takes) | `RETURN actions    C copy    M move    E rename    N new folder    DEL delete    LEFT up a folder` |
| Another file | `C copy    M move    E rename    N new folder    DEL delete    LEFT up a folder` |

## 5.3 Right panel

5.3.1 For a large `.cor` the panel is the one of 5.3.3. For a partial `.cor` of 0.3.x it shows the name of the core and the text `Partial core from 0.3.x: get its large version in F5 Download.`. **A** and **S** refuse it.

5.3.2 A file that is not a usable bundle shows `Not a usable bundle` and the reason.

5.3.3 For a `.cfw`, `.ue2` or a large `.cor` the panel shows:

| Item | Content |
|---|---|
| Title | Name inside the firmware image |
| Version | `full firmware`, `packaged firmware` or `backup of this board` |
| FPGA | Part of the firmware image |
| Core | Size of the bitstream |
| Application | Size and load address of the application |
| SHA-256 | The bitstream map: `map identity` or `map gideon_bl4` (the row label stays `SHA-256`) |
| Status | `in the boot menu` or `not in the menu` |

The panel then shows `A adds it to the boot menu`, `S starts once    back: power cycle` and, for a `.cfw` or `.ue2`,
`P packages it as a .cor in the cores folder`. A file that is not a usable firmware shows `Not a usable firmware image` and the reason. A `.cfw` or `.ue2` with an application and no bitstream shows `P writes a .txp for a core of the menu` instead (9.5.6).

![A .cfw selected in the File Browser: the panel shows the firmware image, the footer offers A, S, P and R](img/host-browser-cfw.png)

*Figure 5-2. F3 File Browser with a `.cfw` selected. The footer shows A, S, P and R.*

5.3.4 For other files the panel shows the size and a text:

| File | Text |
|---|---|
| `.txu` | `MultiCore update <version>: host, host app, or host and host app` and `Press U to install it.` A file that is not usable: `Not a usable update: <reason>.` |
| Another file | `Not a boot menu file: the boot menu takes .cor bundles and .cfw firmware.` |
| A folder, or no file | `Select a .cor bundle or a .cfw firmware to see its manifest.` |

![A .txu in the File Browser: the panel says what the update installs and that U installs it](img/host-browser-txu.png)

*Figure 5-3. F3 File Browser with a `.txu` selected. The footer shows `U update`. The other files in the folder are test files.*

5.3.5a For the row `[Home]` the panel shows `Home folder` and its path.

5.3.6 For a medium the panel shows:

| Item | Content |
|---|---|
| Size | Size of the medium |
| Contents | File system and volume label, or `no volume` |
| Boot menu | The number of boot menu rows with a file on this medium |
| Access | `readable and writable` |
| Format | `one exFAT partition` (the medium can be formatted), `never (internal drive)` for `Flash`, or the reason why the medium cannot be formatted |

For a network drive the panel reads `network drive`, the kind and the server, `read only` or `readable and writable`, and `never (network drive)`.

## 5.4 Add to the boot menu

5.4.1 To add a file:

1. Open the folder with the file.
2. Select the file.
3. Press **A**.

5.4.2 For a `.cor` the host reads the whole file and calculates the SHA-256 of each part. The note line shows
`checking the bundle (SHA-256)...`. At the end it shows `<name> is in the boot menu`. The host stores the name, path, SHA-256,
size, date and header of the file in `boot.cfg`. The first entry becomes the default entry.

5.4.3 For a large `.cor` the host runs the same check. For a `.cfw` or `.ue2` the host checks the image and stores size and
date. The host compares the bitstream with the flash file at every start.

5.4.4 If the file is already in the menu, **A** refreshes the entry.

5.4.5 Refusals in the note line:

| Note | Cause |
|---|---|
| `Partial core from 0.3.x: get its large version in F5 Download.` | The `.cor` holds a partial bitstream of 0.3.x |
| `refused: not a usable bundle` | The file is damaged or not a bundle |
| `refused: <reason>` | The firmware image is not usable, or a large `.cor` failed the check |
| `cannot add: the menu is full or the name has a '|'` | The menu holds 256 entries, or the name has the character `\|` |

## 5.5 Start once

5.5.1 Press **S** on a `.cor`, `.cfw`, `.ue2` or large `.cor`. The host starts the file without adding it. The start runs
as in 4.5. A `.cfw` or `.ue2` asks `Start full firmware?` first. A refused file shows its reason in the note line.

## 5.6 Copy and move

5.6.1 The host copies and moves files and folders. A folder goes with everything in it. To act on several rows at once, mark them with **SPACE**: a marked row shows `*` in the icon column and its name in the accent colour,
and the line of the path says how many are marked (`3 marked`). A marked row has `*` in the icon column (files have no icon there, folders `>`) and its name in the accent colour. **C**, **M** and **DEL** then act on the marked rows; every other key stays with the selected row. The marks belong to the folder shown: another folder drops
them. A cancelled target pick brings back the folder and its marks. After a job, only what was left out stays marked.

5.6.1a The list holds the first 55 characters of a name. A row with a longer name cannot be opened, marked, copied, moved, renamed, deleted or otherwise used from the list: `The name is longer than 55 characters.`
**C=** + **A** marks the other rows. A folder that holds such a file is copied, moved and deleted whole, and the file list of the web page works with full names.

5.6.2 To copy or move a file:

1. Select the file.
2. Press **C** (copy) or **M** (move). The path line shows `Copy to: <folder>` or `Move to: <folder>`. The footer shows the keys of the
   target pick.
3. Select the target medium and folder: **RIGHT** or **RETURN** opens the selected folder, **LEFT** goes up. At the first level, open a medium
   with **RIGHT** first (`Open a medium with RIGHT first, then choose the folder`).
4. Press **RETURN** on `..` or on a file: the file goes into the folder shown in the path line.

5.6.3 Keys in the target pick:

| Key | Action |
|---|---|
| **UP**, **DOWN** | Select |
| **RIGHT** | Open the selected folder |
| **LEFT** | One folder up |
| **RETURN** | On a folder: open it. On `..` or on a file: copy or move into the folder shown in the path line |
| **<-**, **RUN/STOP** | Cancel. Nothing changes |

The other keys of the File Browser (**A**, **C**, **DEL**, **F** and so on) do nothing in a pick. The panel on the right says what **RETURN** does on the
selected row.

![The target pick for a copy: the path line reads Copy to, the footer lists the keys of the pick](img/host-copy-pick.png)

*Figure 5-4. Target pick for a copy. The path line reads `Copy to: /USB0/firmware`. The footer does not list **RIGHT**, which also opens a folder.*

5.6.4 The host writes the data to `<name>.part`, reads it back, compares the SHA-256 of both files, and renames the file.
The note line shows `Copying <name>: <n>%    <- cancels` and then `Reading back <name>: <n>%    <- cancels`. A move to the same medium renames the file. A move to
another medium copies the file as above, then deletes the original.

> **NOTE** The percent sign shows twice (`39%%`). This is a known defect of the display. The copy is not affected.

5.6.5 Results in the note line:

| Note | Meaning |
|---|---|
| `Copied <name> to <folder> (read back, SHA-256 equal)` | Done |
| `Moved <name> to <folder>` | Done |
| `Moved <name> to <folder>. <n> menu entr(y/ies) now point(s) at a file that is not there.` | A move of a file that boot menu entries use. Add the file again in the new folder |
| `Not done. Nothing was changed.` | A file of that name was there and you answered no |
| `<n> copied` (`moved`, `deleted`) | Every one of the list is done |
| `<n> moved, <m> left out: <first reason>` | Some were left where they were; they stay marked |
| `Cancelled. <n> moved, <m> left where they were; no half file.` | You stopped the job |
| `Cancelled. The source is untouched; no half copy is left.` | You pressed **<-** while the host wrote |
| `No room for <name>: <free> free, <needed> needed. Nothing was written.` | The target medium is too small |

5.6.5a In a question of a job or of an application, a **RETURN** of the board counts from one second after the question has opened, and not as a repeat of the last one; a key typed that is no answer starts the second again. So a key typed ahead or held answers nothing. An answer from the web page is taken at once. When a file of the name is at the target, the job stops on the question `<name> is there already. Write over it?`. For one file: **RETURN** writes over it (the new file is written and checked first),
**<-** leaves it. For a list or a folder: **RETURN** yes, **N** no (this file is left out and the job goes on), **A** all (no more questions), **<-** stops the job. While a job runs, one page shows `File <k> of <n>`,
the name and a bar. **<-** or **RUN/STOP** stops the file that runs and leaves out the rest.

5.6.5b A folder:

- A folder of the same name at the target is filled up; each file that is there is asked about.
- A folder is not copied or moved into itself or below itself.
- A move within one medium is one rename. To another medium each file is copied, read back and deleted; a file that fails stays at the source, and so does its folder.
- The room for the whole folder is checked before the first byte.
- Hidden files in a folder (names that start with `.`, such as the `.DS_Store` and `._` files of a Mac, and files with the hidden attribute) are copied, moved and deleted with it and are part of the count, although no list shows them. A copy does not keep the hidden attribute.
- A folder that holds a file of the host (the boot menu, its recovery copy or its passwords), or that cannot be read to its end, is not moved or deleted. A copy leaves the boot menu files and the password files out.
- While the web page uploads into a folder, the folder is not moved or deleted: `An upload goes into that folder now; wait for it.`

A file that is refused does not stop the others. A full or a missing medium stops the job.

5.6.6 Other refusals: `source and target are the same file`, `the target is not a folder`, `cannot read the source`,
`cannot write the target`, `the copy does not read back equal`, `copied, but the original could not be removed` (a move: both
files exist), `the file system refused`.

5.6.7 `Flash:/boot.cfg` is the boot menu. The host does not copy, move or delete it here. The note reads
`Flash:/boot.cfg is the boot menu itself and is not copied or moved here`. The same holds for its list, `Flash:/trx/menu.cfg`, and for `Flash:/trx/menu.new`, the copy the list is written to first (8.9.7).
The recovery copy (`Flash:/trx/hostrecovery.app` and its two side files) is not moved, deleted or replaced here either, and nothing is copied over one of these files.

## 5.7 Delete

5.7.1 To delete a file or a folder, or the marked rows:

1. Select the file or folder, or mark the rows.
2. Press **DEL**. The note line shows `DEL again deletes <name>. Other keys cancel.` (`DEL again deletes <name>. Menu entry <name> points at this file. Other keys cancel.` when menu entries use the file).
   For a folder with content it reads `DEL again deletes <name> (<n> files). Other keys cancel.`, for marked rows `DEL again deletes the <n> marked files. Other keys cancel.`; menu entries that use one of them are named before `Other keys cancel.`. A long name is cut in the middle.
3. Press **DEL** again.

5.7.2 With several entries the question reads `<n> menu entries point at this file (<name>, ...).` (`point at them` for a folder or marked rows). After the delete the note reads `Deleted <name>. <n> menu entry now shows as missing.` (`entries now show`); without entries `Deleted <name>`.

5.7.3 A folder is deleted with everything in it, the hidden files too (5.6.5b). A folder that holds a file of the host, or that the web page uploads into, is not deleted at all. A long name in the question is shortened with `...`.

5.7.4 Any other key between the two **DEL** keys cancels the question.

5.7.5 The web page shows a tick box per row; its marks and the board's are the same. With marks, the page's **Copy**, **Move** and **Delete** act on the marked rows.

## 5.7a Rename, and a new folder

5.7a.1 **E** opens the field `Rename file` with the name of the selected file or folder. Change it and press **RETURN**. **<-** leaves the name as it was.

5.7a.2 **N** opens the field `New folder`. The folder is made in the folder that is shown.

5.7a.3 After **RETURN** the cursor stands on the new name. A name that cannot be used (it exists already, or the file belongs to the host) is refused: the field stays open and says why.

5.7a.4 These are the functions `Rename` and `New folder` of the web page.

## 5.8 Format a medium

5.8.1 The format erases a medium and writes one exFAT partition. It works on SD cards and USB media. It does not work on
`Flash` (the note reads `<name> is the internal drive and is never formatted from here`).

> **WARNING** The format erases all data on the medium. Files of the boot menu on this medium show `missing`
> afterwards. Copy the cores back to make them start again.

5.8.2 The host refuses a medium that is not present (`no medium in <name>`), write protected, smaller than 64 MiB, larger
than 2 TiB, or without 512-byte sectors. The note reads `cannot format <name>: <reason>`.

5.8.3 To format a medium:

1. Go to the first level (path `/`). Select the medium.
2. Press **F**. The red page `Format <name> as exFAT?` shows `ALL DATA ON <name> WILL BE ERASED.`, the size and the file system (`256.0 MiB  -  FAT32  'STICK'`), the number of boot menu rows on the medium
   (`no boot menu row lives here`, or `<n> boot menu row(s) live(s) here; they show 'missing' until their files are copied back.`)
   and the result: `Result: one exFAT partition from 4 MiB to the end. Files of 4 GiB and more fit.` It adds `Until the first write you can leave with <-, and nothing has changed.` and
   `To go on, type the name of the medium (<name>) and press RETURN:`.
3. Type the name of the medium as the list shows it (for example `USB0`). Letter case does not matter. **BACKSPACE** deletes a character.
4. Press **RETURN**. A wrong name shows `That is not the name of the medium. Nothing was written.`, an empty line `Type the name of the medium first.`
5. The page shows `The name is right. This is the last question.` and `Press RETURN once more within <n> s to erase <name>.` (10 s). The second **RETURN**
   counts only 1 s after the first.

![The format question: the page asks to type the name of the medium; a wrong name is refused](img/host-format-ask.png)

*Figure 5-5. Format, first question. The page asks to type the name of the medium; the cursor stands in the field.*

![The last format question: RETURN once more within 10 seconds erases the medium](img/host-format-armed.png)

*Figure 5-6. Format, last question. The page shows the seconds that remain.*

5.8.4 Any other key at the last question cancels the format. The format also stops when you press **<-** or **RUN/STOP**
while you type, when you press no key for 60 s, or when you remove the medium. The note reads
`format of <name> cancelled, nothing was written`.

5.8.5 The page `Formatting <name>` shows the step (`Releasing the old volume`, `Clearing the old partition table`, `Writing the exFAT structures`, `Writing the partition table`, `Flushing the medium`, `Reading it back, mounting it`) with its percent and the bytes written, and `Do not remove the medium.` **<-** or **RUN/STOP** cancels until the partition
table is written. Then the medium is blank. When the table is written, the format cannot be stopped.

5.8.6 The result page `<name> is formatted` shows the size and the file system, `The host has mounted it: <size> free, no files yet.` and the boot menu rows:
`Boot menu: no row points here.` or `Boot menu: <n> row(s) point(s) here, 0 found. Copy the cores back and they turn ready.` A refusal or a failure shows the page `<name> was not formatted`, `Format of <name> cancelled` or `Format of <name> failed`, the reason and
what is left: `Nothing was written. The medium is as it was.`, `The medium is blank now: no partition table, no volume.` (with `Press F in the File Browser to format it again.`) or
`The format was written but could not be checked. Take the medium out and put it in again.` Press any key to return.

5.8.7 The cluster size follows the size of the medium: 4 KiB up to 256 MiB, 32 KiB up to 32 GiB, 128 KiB above.

## 5.9 Notes

5.9.1 The list holds 200 entries. A folder with more files shows the first 200.

5.9.2 While a copy, a format, a package, a restore or an update runs, the host reads no key except the stop keys named on the page.

## 5.10 Unzip and other actions on a file

5.10.1 **RETURN** on a file that an application of the folder `cores/apps` takes runs its action. With more than one action a page lists them: **UP**, **DOWN**, **RETURN** takes one, **<-** cancels. The panel of the file shows its size and `RETURN:` with the names of the actions.

5.10.2 A `.zip` is taken by the application `unzip.u2a`:

| Action | What it does |
|---|---|
| `Unzip to folder` | Unpacks into a folder named after the file |
| `Unzip here` | Unpacks next to the `.zip` |
| `Extract one file` | Lists the files of the archive; the one you take is unpacked |

5.10.3 The questions of the application and its progress bar are pages of the host. A bar says `working    no key stops it`. Without an application for `.zip` files **RETURN** says `No application in the folder cores/apps opens this file.`

5.10.4 On a `.cor`, `.cfw`, `.ue2` or `.txu` **RETURN** does what it did before. When an application takes such a file too, the page lists `Start` or `Install` first.

## 5.11 Apps (F6)

5.11.1 **F6** opens the page `Apps`, a page of the menu like the others (the navigation on the left, the top bar and the key line stay; only an application that runs has the whole screen): the applications of the folder `cores/apps` that have screens of their own, ask to be listed there and run on this host, with name and version. The row `F6 Apps` on the left, the key and the page are there only while at least one such application is in the folder, or while an application with screens is open; otherwise **F6** does nothing. The host looks at the folder every 3 seconds, so the row comes and goes with the file and with the stick. The foot reads `UP/DOWN select    RETURN open    <- back`. **UP**, **DOWN** select, **RETURN** starts one, **<-**, **RUN/STOP**, **F10** or **F6** again go back to the page it was opened from; **F1**, **F3**, **F5**, **F7** and **F8** leave it for their view. When the last application goes, the page closes.

5.11.2 An application that does not ask to be listed starts as before: from a file of its own kind, or with **RETURN** on its `.u2a` in the File Browser.

5.11.2a Closing an application shows `<name> closed.`; one that was started from the page `Apps` returns to that page.

5.11.3 The screens of an application have the picture and the keys until you close it. **<-** goes back a level, **RUN/STOP**, **C= and <-** together, **F10** or **Scroll Lock** close it. On a text screen of an application **RUN/STOP** and **<-** go to the application; close it with **C= and <-**, **F10** or **Scroll Lock**. On a USB keyboard C= is the Windows or Command key and **<-** the key left of **1**. The board's Menu button closes no application.

5.11.4 **A** on a `.u2a` copies it into `cores/apps` of the MultiCore folder. The copy gets the name of the application that is written inside the file, plus `.u2a`, whatever the file is called. A file of the same application that is there (under whatever name) is replaced after the question `<name> <old version> is there already. Replace it with <new version>?`. The closing line says how the application starts: `Start it with F6.`, `It starts with its files, not from F6.`, `It runs in cores only.` or `It does not run under the MultiCore host.`; when an earlier folder holds an application of the same name, it names the file that is used. Refused with one line: a library, a file that is no valid application, a name that is not 1 to 15 of a-z, 0-9 and _, `registry` and `netdrives` (the host's own), an application that needs a newer base, a ninth application (a replacement is always allowed), and no MultiCore folder (without a named MultiCore folder the copy goes to `apps` of the cores folder that the host reads, on the card or a stick; refused only when no medium has a cores folder). In the File Browser the panel of a `.u2a` says `Application. RETURN starts it, A adds it to the apps.` or `A library, not an application.` The web page has the same as `Add to apps` in Files.


## 5.12 Terminal

5.12.1 The application `terminal.u2a` is a command line on the board for what the menu does: files, settings, starting, the machine. It lies in `cores/apps` (the installer writes it there; after an update with a `.txu`, copy it there yourself or press **A** on it, 5.11.4). It asks to be listed on the page `Apps`: **F6**, then **RETURN** on `terminal`.

5.12.2 The screen has panels on top, the log in the middle and the command line at the bottom; the prompt shows what runs and the folder, for example `host:/SD>`. Type a command and press **RETURN**. `/help` lists the commands and `/help copy` explains one; the list comes from the board, so it names what this host or this core can do.

| Command | Does |
|---|---|
| `!ls [folder]`, `!cd [folder]`, `!pwd` | List, change and show the folder |
| `!copy <from> <to>`, `!move <from> <to>` | Copy or move; it asks before it writes over a file |
| `!delete <file or folder>` | Delete; it asks first |
| `!mkdir <name>` | New folder |
| `/get [setting]`, `/set <setting> <value>` | Show and change a setting |
| `/media` | The drives, and what is in the machine |
| `/join <name> [key]` | Join a WiFi, where the board can |
| `/clear`, `/exit` | Empty the log; leave |

A name with blanks is written in quotes. `*` and `?` stand for parts of a file name.

5.12.3 A question (delete, overwrite) comes as the board's own page over the terminal (in a core, as a card over it); answer it there, and the log says `Asked:` and `Answer:`. While a copy, a move or a delete runs, the terminal stays and its panel `JOB` shows it; **RUN/STOP** cancels it. After `/help` the log stands at its first line. `!cd` takes the names as the folder spells them. A password is shown as `****` while it is typed, and a line with a password is not kept in the history.

5.12.4 Keys.

| Key | Does |
|---|---|
| **RETURN** | Runs the line |
| **CTRL** alone, or **TAB** on a USB keyboard | Completes the word |
| Cursor **UP**, **DOWN** | The last 50 lines (kept only while the terminal is open) |
| Cursor **LEFT**, **RIGHT**, **HOME**, **DEL**, **INST** | Edit the line |
| **SHIFT** + **HOME** | Empties the log |
| **CTRL** + **U**, **CTRL** + **D**; **Page Up**, **Page Down** | A page of the log |
| **RUN/STOP** | Cancels a running job, else empties the line; it never closes the terminal |
| **<-** on an empty line, `/exit` | Leaves |
| **C=** and **<-**, **F10**, **Scroll Lock** | Closes, as every application (5.11.3) |

5.12.5 In a core, the terminal is the same application on **F6** of the core's menu, with that core's commands and settings; files and their questions work there too. It needs a core built with an SDK of base 4.7. An older core refuses the file with `"terminal" needs base 4.7, this base is 4.6.` and is otherwise unchanged.
