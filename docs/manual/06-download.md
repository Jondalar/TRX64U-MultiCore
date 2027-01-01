# 6. Download (F5)

## 6.1 General

6.1.1 The page Download lists the cores that the registries offer. It installs a core, updates it and removes it. It also offers the update of the host (6.8).

6.1.2 A registry is a list of cores on GitHub. The official registry is `trx64-mc/registry`. F8, tab 4 `Registries`, lists the registries and adds more (8.17).

6.1.3 The host reads the list of each registry over the network. It downloads a file only from GitHub. It checks the size and the SHA-256 of each file against the list before it uses the file.

6.1.4 The manual way stays as it is: copy a `.cor` to a medium by FTP, with a USB stick or with an SD card, then add it in the File Browser (3.3, 5.4). None of the checks of 6.7 applies to the manual way.

6.1.5 The host runs the registry client as an application of its own, `registry.u2a`. The host loads it from `cores/apps` in the MultiCore folder (from `/Flash/trx` when it is only there) when F5 opens for the first time, and keeps it until the host restarts.

## 6.2 The list

6.2.1 The page shows:

| Part | Content |
|---|---|
| Title | `Download`. At the right: the position (`1-8 of 25`) when the list is longer than the window |
| Sub line | `<n> entries from <registry>, read <date and time>` (with installed cores that no registry lists: `<n> entries from <registry>, <m> more on the media, read ...`; the position counts them too), or `<n> entries from <k> registries, read <date and time>` |
| Column heads | `Name`, `Version`, `Registry`. The cell of a row marked `no source` is the registry the installed core's `.source` record names, `-` when it has no record; every other row names the registry that offers it |
| Rows | One line for each entry. The mark stands at the right of the line (6.2.3) |
| Help line | What the selected row is and what **RETURN**, **I**, **D** and **DEL** do on it (6.2.5) |
| Note line | The result of the last action, or a question, in the place of the help line |
| Footer | The keys of the page (6.3) |

![F5 Download: the host row first, then the cores of the registry; the footer names the keys](img/host-download-list.png)

*Figure 6-1. F5 Download. The first row is the host, set apart from the core rows. `installed` marks the cores that are on the medium. The help line names what **D** does on the selected row.*

6.2.2 The time in the sub line is the time at which the host read the list. After a restart the page shows the list that the host read last (6.9.2) and reads the registries again behind it (6.6.1).

6.2.3 The mark of a row:

| Mark | Meaning |
|---|---|
| none | The core is not installed |
| `installed` | The core is installed from this registry, at this version or a newer one |
| `update` | The core is installed from this registry. The registry has a newer version |
| `host` | The entry is the host (6.8). It stands in the first row |
| `test` | A test entry that is not installed. The page lists it only when `Show test entries` is `On` (8.17) |
| `skipped` | You went back from the version the registry offers, or from a newer one (6.5.5a). **U** leaves the row out, **RETURN** or **I** installs the version the registry offers |
| `no source` | A core of this name is installed, and no registry is recorded as its source (6.5.4) |
| `needs fw` | A patch (6.12). Its firmware is not installed, or not in the boot menu |
| `no fit` | A patch (6.12). Another version of its firmware is installed |
| `...` | The host is still reading the `.cor` of this row (6.6.6). The row has no version yet |

6.2.4 The host row is the first row, with a gap under it. The core rows follow, sorted by name.

6.2.5 The help line under the list names the selected row. For example:

| Row | Help line |
|---|---|
| Not installed | `From <registry>. RETURN or I installs it and adds it to the boot menu; D only downloads it to the core folder.` |
| `installed` | `Installed <version> on <medium> from <registry>. DEL removes it; its folder (ROMs, saves, configs) stays.` |
| `update` | `Installed <version> on <medium>; <registry> has <version>. RETURN or I updates it; its folder (ROMs, saves, configs) stays.` |
| `installed`, with a version before | `Installed <version> on <medium> from <registry>. B changes to <version>, the version before. DEL removes both; its folder stays.` |
| `update`, with a version before | `Installed <version> on <medium>; <registry> has <version>. RETURN or I updates it, B changes to <version>, the version before; its folder stays.` |
| `skipped` | `Installed <version> on <medium>. You went back from <version>, so U leaves it out. RETURN, I or B installs it again.` |
| `no source` | `On <medium> without a source. RETURN or I binds it to <registry>: the .cor is replaced by <version>, its folder stays.` With a version before: ` B changes to <version>.` at the end |
| Installed from another registry | `Installed on <medium> from another registry: <registry> does not replace it.` |
| `host`, newer | `Host update <version>. RETURN or I downloads and checks it, then the update asks before it writes. D only downloads it.` |
| `host`, not newer | `The host of <registry>, <version>: not newer than the host that runs. D downloads it.` **RETURN** and **I** install nothing and say `Not newer than the host that runs. D downloads it.` |

6.2.6 A registry entry can carry the flag `hidden` or `test`. The page does not list a `hidden` entry. It lists a `test` entry with `Show test entries` `On`. With `Off` a `test` entry has a row only when its core or patch is installed, so that it can be updated and removed: with a `.source` record the row of the registry that the record names, without a record only when no other row has that name.

6.2.7 An empty list shows `The registries list no core for this board.` With `Show test entries` `Off` the line goes on: `F8, tab 4: Show test entries lists the test entries too.`

## 6.3 Keys

6.3.1 Keys of the list:

| Key | Action |
|---|---|
| **UP**, **DOWN** | Select a row |
| **RETURN**, **I** | Install the selected core, or update it when it is installed (6.5). On the host row: download the host update and start the update (6.8) |
| **D** | Download the core to the core folder, without a boot menu line (6.5.2) |
| **B** | Change the installed core to the version before, after a question (6.5.5a). The footer names **B** in the place of **V** while the selected core has a version before |
| **DEL** | Remove the installed core after a question (6.5.5). Not on the host row, and not on a row that is not installed |
| **U** | Update every row that is marked `update`, after one question (6.5.6). The footer names **U** only while such a row is there |
| **R** | Read the registries again (6.6) |
| **+**, **-** | One page down, one page up. The footer names them when the list is longer than the window. **PAGE DOWN** and **PAGE UP** do the same |
| **SHIFT** + **+**, **SHIFT** + **-** | Four pages down, four pages up (to the last or the first row at the end). On a USB keyboard **SHIFT** with the key of **+** or **-**; the bare keys page as before |
| **V** | Open the Picture page (4.4.3) |
| **F1**, **F3**, **F7**, **F8** | Other view. The page closes the registry client |

6.3.2 The footer reads `UP/DOWN select    RETURN or I install or update    D download    DEL remove    U update all    R read again    V picture`, with `+/- page` at the end for a long list. Without a row that is marked `update` the footer has no `U update all`. On a core that has a version before, `B change` follows `DEL remove`, and `V picture` is left out; **V** works as before.

6.3.3 **<-** or **RUN/STOP** stops a read or a download that runs (6.6.4, 6.4.3). While one runs, no other key acts, and the F keys do nothing.

## 6.4 The progress box

6.4.1 A read of the registries and each download show a box in the middle of the page. The list stays behind it. The box has:

| Line | Content |
|---|---|
| Title | `Reading the registries`, or `Downloading <name> <version>` |
| Step | What the host does now (6.4.2) |
| Bar | The bytes that came of the bytes that the entry names |
| Bytes | `<done> of <total> bytes, <n> %`, with a thousands comma (`1,234,567`) |
| Count | At the right: `registry <k> of <n>` for a read of several registries, `core <k> of <n>` for **U** |
| Footer | `<- cancels` |

![F5 while the host reads the registries: the box names the step and shows the bytes](img/host-download-reading.png)

*Figure 6-2. F5 while the host reads the registries. The box shows the step (`Reading the index of trx64-mc/registry`) and the bytes that came (`5,512 of 11,640 bytes, 47 %`).*

6.4.2 The steps, in the order in which they come:

| Text | Meaning |
|---|---|
| `Loading the registry app` | The host loads `registry.u2a` from the flash drive. The box has no `<- cancels` |
| `Checking the network and the clock` | The four checks of 6.7 run. The clock can ask the NTP server once (up to 25 s) |
| `Connecting to <host>` | The TLS connection is made. The first connection after a start takes about 30 s |
| `Reading the index of <registry>` | The list of one registry comes in |
| `Starting the download` | A download begins |
| `Receiving from <host>` | The bytes of the file come in |
| `Resuming from <n> bytes, try <k> of 4` | A download broke off and goes on where it stopped (6.4.4) |
| `Starting again, try <k> of 4` | A download broke off and the host asks for the whole file again |
| `Stopping ...` | **<-** was pressed. The host stops at its next read or write |

6.4.3 **<-** or **RUN/STOP** cancels the download. A cancelled download leaves no file behind. The note reads `<name>: cancelled, nothing was kept`.

6.4.4 A download that breaks off keeps its file `<core>.cor.part`. The host asks GitHub again and requests only the bytes that are missing. It tries up to 4 times: the first try and 3 more. If GitHub answers with the whole file, the host starts the file again. At the end the host checks the size and the SHA-256 of the whole file. A file that does not match is deleted, and the installed core is as it was.

## 6.5 Install, update, download, remove

6.5.1 To install a core:

1. Press **F5**. Wait for the list.
2. Select the core. Press **RETURN** or **I**.
3. Wait for the box (6.4). The note reads `Installed: <path>, in the boot menu`.

6.5.2 **RETURN** and **I** write the file `<medium>/cores/<name>.cor`, add a line to the boot menu and write the source record `<medium>/cores/<name>/<name>.source`. **D** writes the file and the record and adds no line to the boot menu. The note reads `Downloaded: <path> (not in the boot menu)`. A new file goes to the home medium (6.5.3); an update of an installed core goes to where that core lies.

6.5.3 **The home medium.** Every new file (a core that you install or download, a patch, a host update) goes to the medium of the MultiCore folder (8.20), also when the auto core lies on another medium.

While no MultiCore folder is named, the host takes the medium of the default entry of `boot.cfg` (the auto entry). Without a default entry it takes the medium that most entries are on. When the boot menu has no core yet, the host asks once:

| Part | Content |
|---|---|
| Note | `No core yet: put the cores on <medium>? RETURN = yes, <- = no` |
| Footer | `LEFT/RIGHT medium    RETURN yes    <- no` |

**LEFT** and **RIGHT** pick another medium (`SD`, `Usb0`). **RETURN** takes it, and the install goes on. **<-** or any other key does nothing; the note reads `Not done. Nothing was changed.` The answer holds until you leave F5. The host never uses `Flash`. Without an SD card and without a USB stick the note reads `No SD card or USB stick is in: a core has nowhere to go.`

When the home medium does not answer (the medium of the MultiCore folder, or without a folder the medium that the boot menu names: a stick that is pulled out or hangs), F5 installs and downloads nothing and asks for no other medium. The note reads `<core>: USB1 does not answer. Nothing was changed. Check the stick or restart.` (for the SD card: `Check the card or restart.`). A stick that holds only the auto core does not matter while the MultiCore folder's medium answers.

6.5.3a **A USB stick that fails.** After a failed read or write the host resets the connection to the stick and repeats the access. A stick that still fails is given up: files on it are closed, and its cores are marked as missing. The host tries it again after 2, 4, 8 and 16 seconds and then every 30 seconds, and connects it anew as if you had pulled it and put it in. When it answers, its cores, files and settings work again without a restart. A stick that hangs for good comes back only when you pull it and put it in again. The bug report (8.8) counts the errors in the line `USB counters`.

6.5.4 **Update.** **RETURN** or **I** on a row marked `update` writes the new `.cor` under a temporary name, checks it and then replaces the old file. The folder of the core stays: `<name>.cfg`, `roms/`, `saves/` and `configs/`. The note reads `<name> updated to <version>`. If a step fails, the old `.cor` stays.

6.5.5 **Remove.** **DEL** on an installed core asks `Remove <name> from <medium>? RETURN = yes, <- = no`. **RETURN** removes the boot menu lines of the core, the `.cor` and the source record. The folder of the core stays. The note reads `<name> removed; its folder stays`. When the core has a version before, it goes too, and the question names it: `Remove <name> and its version before (<version>) from <medium>? ...`. So does a delete of the `.cor` in the File Browser.

6.5.5a **The version before.** An update of a core keeps the version that was installed, one per core. **B** asks `Change <name> from <version> to <version before>? RETURN = yes, <- = no`. **RETURN** swaps the two: the version before is installed, and the one you leave is now the version before. The boot menu line keeps its name, its place and its default config, and the folder of the core does not change. The note reads `<name> is <version> now`. A core without a version before says `There is no version before.`

When you leave a newer version this way, the host remembers it as skipped: the row is marked `skipped` and **U** does not install that version again. A version that is newer than the skipped one shows as `update`. **RETURN** or **I** installs the version the registry offers, and a second **B** returns to the skipped one; both end the skip. The host keeps the skipped version in the record `<name>.update` (6.9.4).

6.5.6 **Update all.** **U** asks `Update <n> core(s)? RETURN = yes, <- = no` and updates the rows marked `update` one after another. The host row is not part of it. The box shows `core <k> of <n>`. A core that fails does not stop the others. The note at the end reads:

| Note | Meaning |
|---|---|
| `Updated <k> of <n> cores` | All went well |
| `Updated <k> of <n> cores - <m> not updated` | The help line of a failed row names the reason, and **RETURN** or **I** tries again |
| `Stopped: <k> of <n> cores updated` | **<-** stopped the run |

6.5.7 A core without a source. A row marked `no source` has a `.cor` of the same name and no source record. **RETURN** or **I** replaces the `.cor` by the one of the registry and writes the source record, so that the core takes updates from then on. The note reads `<name> bound to <registry>: its updates come from there`. A core installed from another registry is not replaced.

6.5.8 A core whose registry is removed (8.17) stays installed and starts as before. The page lists it with its own name and version, the registry of its record and the mark `no source`. **RETURN** and **I** say `No registry lists this core - add its registry in F8, tab 4`. **D** and **U** do nothing on it. **DEL** removes it.

6.5.9 The boot menu holds up to 256 entries. With a full menu the install writes nothing. The note reads `Menu full (256/256): remove one in F7 first.`

6.5.10 A core that came another way (a ZIP of the website, a package, FTP, a copy by hand) has no source record and shows `no source`. When its id is in a registry's list and the size of the file is the size of the entry's file or of one of the earlier files the list names for it (6.5.11), the host compares the file with them in the background while the page is open: one file at a time, in small steps, and not while a key is pressed. A file of any other size is not read. When the file is one of them (the same size and SHA-256), the host writes the record and the row shows the installed version, `installed` or, when the registry has a newer one, `update`. A file that is none of them stays `no source`; the host does not read it again until its size or date changes (until the next start of the host), and overwrites nothing without your question: **I** binds it (6.5.7).

6.5.11 The earlier files. The list of a registry names, for each core, the size and the SHA-256 of the earlier files of the core (up to 8 of them, the newest first), beside the file of the entry. An older host skips that part of the list. The registry's own list is kept at 64 KiB or less: when it would be longer, the oldest earlier files of the cores with most of them go first. The cores of a release bundle need none of this: the bundle carries a record for each core (6.5.12).

6.5.12 **The records of the download page.** The ZIP of [trx64.org/mc/download.html](https://trx64.org/mc/download.html) holds a `<core>.source` file beside every `.cor`: two lines, the registry's address and name, as F5 writes them when it installs. The installer copies it to `<core>/<core>.source` in the cores folder of the medium (2.4.6); a record that is there stays when the `.cor` on the card was the same file already, and is replaced together with a `.cor` that was another file. A core copied by hand has no record until F5 compares it (6.5.10) or you copy the `.source` file into the core's folder.

## 6.6 Read the registries

6.6.1 The page shows the list that the host read last, and the time. It reads the registries again at the first F5 after each start of the host. It does this behind the list (6.6.7), without the box. Without a kept list the page shows `Reading the registries ...` and the box of 6.4.

6.6.2 **R** reads the registries again. A new list replaces the old one and the time changes.

6.6.3 If one registry does not answer, the page lists the others. The note names the registry and the reason: `<registry> was not read: <reason>`.

6.6.4 **<-** stops a read. The page keeps the list that it showed. The note reads `Not read anew: <reason>. R reads again.`

6.6.5 If a read ends without a list and without a kept list, the page reads `Registry not read` and shows the reason. **RETURN** tries again. The reasons:

| Text | Cause |
|---|---|
| `<registry>: <reason>.` on one line and `Check the network, then press RETURN.` on the next (for a name that does not resolve the reason reads `github.com was not found`) | The network or GitHub did not answer |
| `Not read: cancelled. Press RETURN to read the registries.` | **<-** stopped the first read |

6.6.6 **Cores that are new or changed.** The host keeps what it read from each `.cor`. When F5 opens it looks at the names, sizes and dates in the core folders and reads only the files that are new or changed, for example a `.cor` that you copied by FTP. Their rows show `...`, and the sub line reads `reading core <k> of <n>` with a bar under it. The rows fill one after another; the keys answer meanwhile. **RETURN**, **D** and **DEL** on a row that shows `...` say `Still being read. One moment.` A change that you make in F5 (install, update, remove) shows at once and needs no second read; what is not read yet is read on afterwards. **U** says `Still being read. One moment.` until every row is read.

6.6.7 **A registry that has not changed.** The host asks each registry with the mark of the list that it keeps. A registry with nothing new answers so, the host takes nothing in and writes nothing, and the page shows the new time. While the host reads behind the list, the sub line reads `reading the registries ...` and **UP** and **DOWN** move the cursor.

## 6.7 When nothing can be downloaded

6.7.1 Before the host reads a registry or downloads a file, it makes four checks:

| Check | Passes with | Fails with |
|---|---|---|
| `Network` | `connected` | `no network` |
| `Clock` | `set` | `not set` |
| `TLS` | `ready` | `the root certificates did not load` |
| `Random generator` | `ok` | `not in this gateware`, `did not start` or `failed its health test` |

6.7.2 The clock must be set, so that the host can check the certificates. When the clock is not set and the network is up, the host asks the NTP server once, also when NTP is off in the settings. Without an answer the check fails. The row `NTP` of F8 tab 2 switches the setting (8.1).

6.7.3 The random generator of the host gateware gives the TLS connection its random bytes. The host tests it before each use. A generator that fails its health test gives no connection.

6.7.4 When one check fails, the page reads `Registry not read` and shows a box with the four checks. The failing checks are in the error colour. The line under the box reads `Nothing can be downloaded.` and the advice for the first failing check:

| Check | Advice |
|---|---|
| Network | `No network: connect the cable or Wi-Fi, then try again` |
| Clock | `No time: NTP gave no answer; check the network, then try again` |
| TLS | `No TLS: the root certificates did not load; update the host` |
| Random generator | `No random generator in this host's gateware; update the host`, `The random generator did not start TLS; restart the board` or `The random generator failed its health test; restart the board` |

When several checks fail the line reads `Missing: <names>.` and `Connect the network, then try again` or `Try again`. The footer reads `RETURN try again`. **RETURN** makes the four checks again.

![F5 when a check fails: the four checks, the failing one in the error colour, RETURN tries again](img/host-download-checks.png)

*Figure 6-3. F5 with a failed check. Here the emulator has no network: `Network` (`no network`) and `Clock` (`not set`) fail, `TLS` and `Random generator` pass. The line under the box reads `Missing: network, clock.`*

6.7.5 The registry app can be missing or not match the host. F5 then reads `Registry not read` and one of these lines. **RETURN** tries again:

| Line | Cause |
|---|---|
| `Registry app missing - copy the host update (.txu) to txu/ on a card or stick, then open F5 again` | `registry.u2a` is neither in `cores/apps` nor in `/Flash/trx`. The folder `txu` in the MultiCore folder is searched too |
| `Registry app does not match this host - copy the host update (.txu) to txu/ on a card or stick, then open F5 again` | The file is from another host version |
| `Not enough memory for the registry app - restart the board, then try again` | The host has no room for the app |

When a `.txu` of the matching update is on an SD card or a USB stick, the host writes the app from it by itself.

## 6.8 The host update

6.8.1 The first row is the host: its name, the version that the registry offers, the registry and the mark `host`. **RETURN** or **I** downloads the `.txu` file to `txu/<name>-<version>.txu` in the MultiCore folder, checks size and SHA-256 and starts the update of 9.3 on that file. The note before that reads `Host update <version> checked: <path>`. The update asks before it writes (9.2). A host that is not newer than the one that runs is not installed: **RETURN**, **I**, the web page and the operation `cores.install` refuse it with `Not newer than the host that runs. D downloads it.` The web page shows it as `Not newer`, with `Download only`.

6.8.2 **D** downloads and checks the `.txu` and does not start the update. The note reads `Downloaded and checked: <path>`. Install it later with **U** in the File Browser (9.3).

6.8.3 If the flash is still protected from the last core, the host asks before the download: `Sorry, the flash is protected. Deactivate and reboot?` **RETURN** restarts the board, then start the update again. If `Protect Flash from updates` is `on` and the flash is not locked, it asks `Sorry, the flash is protected.` and `Deactivate once and update?` **RETURN** starts the download and the update, nothing is restarted; **<-** leaves (8.5.8).

> **WARNING** The update of the host writes the flash of the board and restarts the board. Read 9.1 before you answer the questions.

## 6.9 What the host keeps

6.9.1 `registry.idx` and `cores.tbl` lie in the folder `caches` of the MultiCore folder. While no card or stick holds that folder (the settings in the flash), `registry.idx` lies in `/Flash/trx` and what is known about the cores is kept in memory only: after a start, F5 reads the `.cor` files once more (6.6.6). The other files lie where the settings live (8.19), in the folder `trx`; `registry.u2a` lies in `cores/apps`:

| File | Content |
|---|---|
| `registry.u2a` | The registry application (6.1.5) |
| `registry.idx` | The list of every registry as the host read it last, with the time and the mark of each (6.6.7) |
| `cores.tbl` | What the host read from each `.cor`: name, version, bitstream, source |
| `registries.txt` | The registries that you added, one address in a line |
| `tls.sessions` | The TLS sessions of the host names that the host connected to. A later connection resumes with it and is faster |
| `host.cfg` | The setting `Show test entries` in the section `[Registry]` |

6.9.2 The host shows `registry.idx` at once when F5 opens, with the time of the read (6.2.2). The list and what is known about the cores stay valid over an update of the host.

6.9.2a **`caches` may be deleted.** Everything in it is made again: the next F5 reads the cores and the registries once more, which takes the time that it took the first time. A move of the MultiCore folder (8.20) does not copy it.

6.9.3 `tls.sessions` holds keys. The host uses a session for at most 7 days and for no longer than the server allows. It deletes an older one unused. The file stays on the flash drive: no copy goes to an SD card or a USB stick, no bug report holds it, and Compact of F8, tab 3 leaves it out of its backup (8.16).

6.9.4 On the medium of the core, in `<medium>/cores`: `<name>.cor`, the folder `<name>/` with the records `<name>.source` (the address and the name of the registry) and `<name>.update` (the skipped version, 6.5.5a), `<name>.cor.part` during a download and `<name>.cor.old`, the version before the last update. It stays until the next update or until the core is deleted, so a core that was updated takes its space twice. Of a maker's firmware `<name>.cor.old` is there only for the moment of a replace.

## 6.10 The empty boot menu

6.10.1 An empty boot menu shows `No cores yet. Press F5 to download one, or F3 to add a .cor or .cfw from a card or stick.` (4.2.4). The page stays on the boot menu.

## 6.11 The firmware of Commodore and Gideon

From 0.4.0 the list also has the current official firmware of the machine's makers: `Commodore firmware` and `Ultimate firmware (Gideon)`. The column Registry shows the maker's site. The registry looks on both
sites once a day; the board downloads from the maker's site.

**RETURN** or **I** does three steps, and the progress box names the one it is at (`step 1 of 3`): it downloads the zip, unpacks the file for this machine and makes a `.cor` of it (`fw-commodore.cor` or `fw-gideon.cor` in the
cores folder). The core is then in the boot menu and starts like any other. **D** does the same without the line in the boot menu. **DEL** removes it. A new version shows as `update` and replaces the old `.cor`.

| Message | Meaning |
|---|---|
| `It needs <n> MB free for the moment, the medium has <m> MB` | The zip and the unpacked file lie on the medium until the `.cor` is made. Make room, then try again |
| `<site> has another file there now; the list is renewed once a day` | The maker changed the file. Try again the next day |

When something goes wrong or you stop with **<-**, the `.cor` that was there stays.

## 6.12 Patches

6.12.1 From 0.4.0 a registry can also list patches (`.txp`) for the firmware of 6.11. A patch replaces the application of that firmware and starts with it (4.7). The file stays at its author's; the registry names its address, size and SHA-256.

6.12.2 **RETURN** or **I** installs the patch into the folder `patches` of the MultiCore folder. Without a MultiCore folder it needs the SD card and goes to `/SD/patches`. Patches that lie in `/SD/patches` from before are still found. To start it, select the firmware in the boot menu (F1), press **RIGHT** and pick the patch.

6.12.3 A patch belongs to one version of its firmware. The host compares the bitstream the patch names with the firmware in the boot menu. The help line names the version of the patch and says what is missing. A patch marked `needs fw` or `no fit` can be installed; it cannot be picked before its firmware is there.

6.12.4 **RETURN** or **I** updates a patch, and so does **U**. When the maker has a new firmware and the author has followed, the new patch does not replace the installed one as long as the installed one fits the firmware on this board. Update the firmware first, then the patch.

6.12.5 **DEL** removes the patch and its record. The firmware then starts plain.
