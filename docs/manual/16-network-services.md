# 16. Network services and web page

## 16.1 FTP

16.1.1 The FTP server runs on port 21 when the network is up. It gives access to the media that the host has mounted: `/SD`, `/Flash` and `/Usb0`, as far as they are present. The address is on F8, tab 2 (8.13).

16.1.2 Use FTP to copy `.cor` bundles, `.cfw` and `.ue2` files and `.txu` update files to a medium, and to read or write `Flash:/boot.cfg` and `Flash:/trx/menu.cfg`.
Then add the file to the boot menu in the File Browser (5.4) or start it from the web page (16.2).

16.1.3 The host application reads `boot.cfg` once at the start. A change over FTP while the host application runs shows after the next
start.

16.1.4 An interrupted transfer continues: the server answers `REST` for `RETR` and `STOR` and has `APPE`, and a client that resumes (for example `curl -C -`) asks for the size first. An upload continues only at a position that is not beyond the size of the file that is there, and the file keeps exactly the bytes up to that position plus the new data. On a network drive (16.4) an upload continues at the end of the file only.

16.1.5 A file has one writer. While a file is uploaded, a second upload, a delete, a rename and the question for its size are answered with 450; so are an upload, a delete and a rename of a file the machine itself has open for writing, for example a mounted disk image: eject it first. A client that comes back after a broken connection waits for its own old upload to end, about one second, and continues.

16.1.6 A file cannot have the name of a folder that is there. The server answers `553 <name> is a folder: a file cannot have the same name.` The folder `cores/<name>/` belongs to the core `<name>.cor` (8.7.4).

## 16.2 Web page

16.2.1 With an address, the host serves its web page on port 80. Open `http://<address>/` in a browser. The page is part of the host application (it needs no file and no internet) and
works on a phone, a tablet and a PC. A browser without JavaScript gets a short text that names the JSON route and the FTP port instead.

16.2.2 The first visit asks you to choose a **PIN**: four digits, typed twice. Until then anybody in your network can choose it. Every other browser asks for the PIN once and keeps the access. A wrong PIN gets
`This is not the PIN of this board`. The PIN stands on the board: F8, tab 2 (Network), row `Web PIN`; RETURN there sets a new one (8.13.6), also when you forgot the old one. Browsers that are in stay in. The PIN goes over plain HTTP in
your own network: use the board only where you trust the network (1.4).

16.2.2a Scripts use the **access key** instead: F8, tab 2, row `Access key`, or the file `ui.token`. It starts with `trx_`; upper and lower case are different letters. Send it as `Authorization: Bearer <key>` or `X-Trx-Token: <key>`. The
first PIN makes a key when the board has none; else RETURN on the row makes one.

16.2.2b One key opens the host and every core. It stays until you make a new one with that row: no restart, no update and no start of a core changes it. A new key ends the old one at once: open pages lose their connection, every
browser asks for the PIN again and every script needs the new key. The key lies as the first line of `ui.token`, the PIN (`pin=1234`) as the second, beside the other settings (`Flash:/trx/ui.token`, or `trx/ui.token` in the MultiCore folder of the card or stick that holds the settings), and FTP reads it there:
whoever reaches the FTP server of the board can read the key. The web page can read the file, too; no service of the board writes, renames or deletes it. If the key cannot be stored (the card or stick with the settings is out),
the board says so and the old key stays: the new key is whole on the medium before the old one goes. When that card or stick is out for a moment, nobody is logged out. When it is out while the board starts, the board cannot know the key:
the page says `The board cannot read its PIN now`, scripts get `503`, F8 makes no new key, and all goes on when the medium is back; the browser keeps its key. If the file is exchanged or deleted on a PC, open pages lose
their connection as well. Ten different wrong keys from one device make the board refuse that device for 30 seconds; a wrong key sent again is not counted. A core built with an SDK older than 0.9.0 keeps a token and a question of its
own until it is built anew. A core built with the SDK of host 0.4.0 under an older host has no way to make a key: update the host first. A core built with the
SDK 0.9.0 does not know the form with `trx_`: until it is built anew its page has no key, it still has the earlier question at the board, and it hides the file from FTP. If the settings are on a card, answer that question with no:
a yes replaces the key of the board.

![The page asks for the PIN](img/web-pin.png)

*Figure 16-1. The PIN, asked once in each browser.*

16.2.2a The board serves one page at a time. When you open the page in a second browser, tab or device (with its access), that page takes over and the page before shows `The page is open on another device` with one button, **Use it here**, which takes the page back (the other one is then told the same). The page that was taken over stops: it does not reconnect, sends no request and cancels a running upload (the board removes the unfinished file as for any cancel). The newest page wins, so a phone that went to sleep or a forgotten tab never locks you out. A page that only lost its network and comes back while nobody else took over goes on by itself. Scripts and other programs that use the JSON routes (16.3) are not pages and are not affected. A program that opens the event connection as `/v1/ui/ws?client=terminal` stands beside the page: neither takes the other's place; a second such program takes over from the first one.

![F1 Boot Menu in a browser, with the details of the selected core at the right](img/web-boot-menu.png)

*Figure 16-2. F1 Boot Menu in a browser.*

![F5 Download in a browser](img/web-download.png)

*Figure 16-3. F5 Download: the version in the registry beside the installed one.*

![F1 Boot Menu on a phone](img/web-phone.png)

*Figure 16-4. The same page on a phone.*

16.2.3 The page has the screens of the board and the keys F1, F3, F5, F7 and F8 switch between them:

| Screen | Content |
|---|---|
| F1 Boot Menu | The entries with the core's icon (from its `.cor`; the tag of the file type when it has none; icons load two at a time), state, the number of configs and the default; **Start** (with the auto config) or **Start with**: the list of the core's configs by name, or no config at all, for this start only. A start never changes the auto config. A search filters the list and leaves its order. The details of an entry show its registry (name, installed and registry version, state, package size, when the registries were read: from the list the host kept, no download; the maintainer of an entry is not shown, the registry client does not keep it) and the ROMs the core needs with the ones the drive has and the ones that are missing. |
| F3 Files | All drives (SD, USB, Flash and network drives), folders in pages, upload by drop or file chooser with progress, download, rename, copy and move (a job with progress and **Cancel**; an existing target asks before it is replaced), delete (the board asks), new folder, **Set as home folder** (on the list of media **Clear home folder**; 5.1.3a, operation `files.set_home` with `path`: none sets the folder shown, `/` clears). An upload goes to a file `<name>.trxup` and gets its name only when it is complete; the file it replaces stays as `<name>.trxold` until then, and if the power goes in that moment the host puts it right when the folder is opened next. A left-over `.trxup` file can be deleted or renamed while no upload runs. One upload runs at a time; the flash drive takes files up to 64 KB. A file that the board is writing at that moment (a mounted disk image, an FTP upload) is not replaced, renamed or deleted. The host's own files (`boot.cfg`, `menu.cfg`, `menu.new`, `hostrecovery.*`, the token and the passwords) are not written over, renamed, moved or deleted here or in F3. When a core starts or the board is switched off, an upload that runs ends with a message and is not kept: send it again. **Add to boot menu** on a `.cor`, `.cfw` or `.ue2` runs as a job (the check of a large core's SHA-256 runs in slices, part by part, so the page and the screen go on and show the progress); the board's screen follows the progress and its F3 list reads the folder again when the page changed it. A refusal of an upload (a name that exists, a full drive, a file too large for the flash drive) comes back before the file is sent. |
| F7 Edit Menu | Drag a row (by touch: its handle) or use Up and Down to move an entry; the board's list follows the drop; Escape puts the row back; rename, remove (the board asks), set or clear the default, the boot mode. After a change the page waits for the new list (the board's event, or a look every half second for six seconds) instead of reading at once; a change made on a list that has moved on is refused, and the page reads the list again and says so. **Configs and settings** opens the configs of the core (4.11): **New config from them** copies the core's saved settings into `configs/<name>.cfg` (1 to 32 characters as 4.11.1, at most 64, a name that exists is refused), **Rename**, **Delete** (asks on the page and at the board; the auto config and the `Last` record follow a rename and are cleared by a delete), **Make auto** and **Clear auto**. **Settings** edits the saved settings of the core or of a config: the rows are the core's own description (record 6 of the `.cor`) in its groups, each choice with its values, a text with its length. The host checks every value; a setting is written as the record spells it and every other line of the file (mounts, keys the page does not know, comments) stays. A setting whose choices come from the running core, one the core shows only while its state allows it, one a running core may override, a file or folder and a secret are shown and cannot be edited here; the row says why. A setting that applies at the next reset says so. |
| F5 Download | The registries as on the board: the list with search and a filter (all, new, updates, installed), the details of a row, **Install**, **Update**, **Download only**, **Remove** (asks), **Update all** (asks, with the count), **Read again**. A row the board would refuse has no button; the reason stands there (`Up to date`, `Other registry`, `New one does not fit`). The first open of a visit reads the registries (a progress line names the source); later opens show the list the host kept. Without a network the four checks say which is missing. A download runs as a job with progress and **Cancel**; the first install asks which drive new cores go to. Not while the board shows F5 itself.. A core that the board still reads shows `...`, with `Reading core k of n` and a bar over the list (6.6.6) |
| F8 System | The rows of the board's F8, on the board's five tabs (Host menu, Network, Flash, Registries, Network drives) in the order and with the divider the board draws them (the page takes the list from the board, it keeps none of its own); the row the board's cursor is on is marked, and a click on a row moves the board's cursor there. Above the rows the page shows the data boxes the board draws there, with the board's words: Host menu the board (FPGA, FPGA ID, Flash, Flash ID), Network the Ethernet, FTP and REST lines and the WiFi state, network, address and MAC, Flash the drive as a bar with its legend and its four lines; the key caps B, P, O and A stand at their rows, and the selected row's help stands under the list. The two chip identifiers are on the page for a browser that holds the token, as on the board. The tab Registries lists every registry the board lists: its name, its address, whether it is the official one or an added one, its place in the order, and whether its index was read at the last read (or the reason it was not); Show test entries switches, **Add registry by URL** opens the board's entry field (type the address on either side), and **Remove** on an added registry asks the board's question on both displays (the official registry has none). The board has no on/off per registry and no way to move one, so the page has neither. The Network drives tab lists the drives as the board does, with the row that adds one. A toggle flips; a choice has a left and a right arrow where the board steps it to the left too (Boot behaviour, Analogue out, A/V colour, Application slot), else one button that steps on; Core program and Joystick in menus flip. **Power cycle** and **Power off** ask on the page and at the board. **Update the host** takes a `.txu` file to a drive and starts the host's own update, which asks at the board before it writes. **Bug report** downloads `/v1/report`. **Access key** (tab Network) shows the key, and **New key** makes a new one; it asks on the page and at the board, then every browser, this one included, needs the new key. The board's F8 tab 2 has the same row. |

16.2.4 A question that the board asks (a remove, a delete, a full firmware) shows on the page and on the screen; a question the page raised (a remove, a delete) shows on the screen as well (RETURN yes, any other key no); an answer at one place closes it at the other. A running job shows with its progress and a **Cancel**.
A key at the board that changes something shows on the page without a reload.

16.2.5 A start from the page asks as RETURN does: a `.cfw` or `.ue2` entry asks `Start full firmware?` on the screen, and nothing starts before the answer is yes (without an answer the start is `no` after 60 seconds).
When a core runs, the host is away: the page says so, names the core and links to the core's own page at the same address, and returns by itself when the host is back.

16.2.5b The page and the board's screen are one operation with two displays: change the tab or the selection in the browser and the board moves along, and the other way round; a dialog, a question, a text entry, a pick list or a progress bar of the board shows in the page and either side can answer it, the first answer closes both. When the board does not take what you did in the page (it reads the registries, a job runs, a dialog is open on it), the page says why and goes back to the row and the page the board shows. The page's start with a config is the board's own list of configs (RIGHT on a core); a new folder and a rename in the File Browser open the board's text entry. While an upload runs, the board shows its file name and a bar, and BACK there cancels it. **Settings of a core:** the button Settings in the config list opens the same list on the board, in the manner of the config list: the settings with their group headings, each value, the row the cursor is on, and whether the file holds the value (saved) or the core's default applies. UP and DOWN move, LEFT and RIGHT (or RETURN) change a choice, RETURN on a text opens the board's text entry, ESC or RUN/STOP closes; every change is written at once, shows on both displays, and a setting that depends on the running core shows its reason and cannot be changed on either side. It opens only from the page: the board's menus have no row or key for it. The rows of every overlay in the page look like the rows of F8: the name at the left, the value at the right, the row the cursor is on marked; a click on a row moves the board's cursor, a choice has its own arrows, a click on a value (or a second click on the row) does what RETURN does, and the keyboard's arrow keys are the board's keys while the overlay is up. Closing the settings returns to the config list they were opened from, on both displays. In F8 the WiFi, Ethernet and Cores and ROMs pages of the board show in the page with their rows, their actions and a Back button. The search, the setup wizard (and a tour step with its place and the element it marks), the Picture page of F8 with its modes, the picture question, the colour test and the pick of a `.cfw` or `.ue2` for the ESP32 show in the page, and so does the start panel (the core's name, the bar and the text) while a core is copied and started. The page's search field is the board's search. A note of the board ("Reading cores ...", "Config made") stands on the page as long as it stands on the board and is replaced with it.

16.2.5c While the board installs a core from F5 the page shows the same progress line, bar and Cancel as the board; a message of the board takes its colour on the page (a success is cyan, a refusal is red); the Picture row of F8 opens the board's page of modes from the page, too. F1 and F7 show the registry's facts from the list the host kept; only F5 reads the registries.

16.2.5d When the board is switched off or restarted, the page says that it is offline or away, and comes back by itself when the host answers again: it opens its connection anew and keeps its access. After a new access key (F8, tab 2) an open page loses its connection at once and asks for the key.

16.2.6 The page is one document that comes with the host application (gzip, `Cache-Control: no-cache`): its script, its style and its font are inside it, so a browser makes one request for it. The host sends a Content-Security-Policy that names the SHA-256 of that script and that style and allows nothing else to run or load. The page has one request on the way at a time beside its connection for the board's state (data, icons, downloads and uploads share one queue). A read that got no answer is tried once more after a short wait; a key or a step is not, because the board may have done it. No file comes from another server. The font of the name is Sixtyfour (SIL Open Font License 1.1, `host/web/Sixtyfour-OFL.txt`).

> **WARNING** A start of a full firmware from the web page replaces the host as soon as the question is answered with yes. The way back is a power cycle.

## 16.3 JSON routes

16.3.1 The host answers these routes. A POST takes the fields in the body or in the query string.

| Route | Method | Fields | Effect |
|---|---|---|---|
| `/v1/status` | GET | none | The state as JSON: app, host key, network, address, picture (the mode that is up, the stored default, the list of the modes the screen names), media, boot behaviour (`boot`: `Auto`, `Last` or `Menu`), default, note, and the menu with name, path, state, startable |
| `/v1/report` | GET | none | The text of the bug report (10.4) |
| `/v1/video` | POST | `hdmi` -1 to 5 | Set the picture. -1 is `from the screen`. A mode that the screen does not name is refused. A change goes back after the `Confirm time` unless a key is pressed on the host (8.4.8); the answer says so |
| `/v1/boot` | POST | `index`, optional `config` | Start the entry, with the named config (4.11) |
| `/v1/menu/remove` | POST | `index` | Ask to remove the entry; the answer is the page with the question |
| `/v1/answer` | POST | `q`, `choice` (`yes` or `no`) | Answer the question that the page raised |
| `/v1/ui/...`, `/v1/ui/ws` | | access key | The UI service (state, intents, WebSocket) with the access key (16.3.1a) |
| `/v1/default` | POST | `index` | Make the entry the default entry |
| `/v1/powercycle` | POST | none | Ask the ESP32 control module for a power cycle of the board, as the Power Cycle item of the stock firmware's menu does. The board loses its power and starts again |

16.3.1a Access (T360, T200 P1/P2). Every route that changes the board needs the access key: `/v1/boot`, `/v1/menu/remove`, `/v1/default`, `/v1/video`, `/v1/answer`,
`/v1/powercycle` and every `/v1/ui/` and `/v1/web/` route but `GET /v1/ui/hello`. `GET /v1/report` needs it too (the log). The page, `/v1/status` and
`GET /v1/ui/hello` stay open: hello says that a MultiCore host is here, the contract version and whether the board has an access key (`key`, true or false; never the key), or `key_unread` when the board cannot read it now (then the closed routes answer `503`).
Send the key as `Authorization: Bearer <key>` or `X-Trx-Token` (or `t=<key>` in the address, as the WebSocket needs it). Without it the answer is `401` with a text that says where the key stands; a request that a page of another site sent
(`Origin` other than `Host`, or `Sec-Fetch-Site: cross-site`) is `403`, with or without the key. The host answers to its address, to a name without a dot and to names that end in
`.local`, `.lan`, `.home`, `.internal`, `.home.arpa` or `.fritz.box`; any other name in `Host` is `403` (a page of the internet can give the board's address a name of its own).
If you gave the board a name in a domain of your own, use the address. A running core answers by the same rules when it was built with the SDK of host 0.4.0 or later; an older core does not look at these headers.
A `Network Password` that the stock firmware left in the board's settings is asked by a running core as `X-Password` for its routes, but not for its page and `/v1/ui/`: there the access key is the lock.

16.3.1b A call that asks for a confirmation may bring the answer: add `"yes":true` to its arguments (`POST /v1/ops/<name>`, the operation sent to the page's service, RPC) and nothing
is asked. It does not count for firmware update, restore and conversion, for anything on the flash (the `flash.*` operations and every path under `/Flash`) and for formatting:
there the question opens as before and is answered on the board or with its own call. A question that a running job asks is never answered this way.

16.3.1b The key for a script: read it once on the board (F8, tab 2) or by FTP from `ui.token` (16.2.2b) and give it to the script. The key is `trx_` and 36 characters of `A-Z a-z 0-9`; a key of an earlier version (32 characters of `0-9a-f`) stays valid until you make a new one.
Ten different wrong keys from one address are answered with `429` for 30 seconds, the right key too, then the count starts again; a wrong key sent before does not count, a request without a key does not either. `POST /v1/ui/grant` of the versions before 0.4.0 is gone:
no request makes the board ask for access or open its menu.

16.3.2 Answers of a POST:

| Code | Meaning |
|---|---|
| 200 | The page, with the note `accepted - the menu applies it in a moment` (`202` for the routes that raise a question) |
| 400 | A field is missing or out of range (`{"error":400}`) |
| 409 | `/v1/boot`: the entry is in the menu but cannot be started (`{"error":409}`) |
| 404 | Unknown route |

16.3.3 The HDMI modes in `hdmi`: 0 `576p / 480p`, 1 `1280 x 720`, 2 `1920 x 1080`, 3 `800 x 600`, 4 `1024 x 768`, 5 `1280 x 1024`.


16.4 Network drives (NAS or PC folder as a drive; since 0.3.8)

The board reaches a shared folder of a NAS or PC as one more drive beside SD, USB and Flash, over NFS (version 3) or SMB (2 and 3). What the server must offer, in general words:

16.4.1 On the server, for SMB: switch the SMB service on (Synology: Control Panel, File Services, SMB; QNAP: Network and File Services, Win/Mac/NFS; TrueNAS: Services, SMB; Windows: share the folder, with a user that has a password; macOS: System Settings, General, Sharing, File Sharing, Options, SMB). Create a user for the board with its own password and give it the share. The share name is the name the server lists, not the folder path. A server that requires signing or encryption works; a server that only speaks SMB 1 does not. Guest access works when the share allows it and the user is left empty.

16.4.2 On the server, for NFS: create an NFS export (Synology: Shared Folder, NFS Permissions; QNAP: Shared Folders, NFS Host Access; TrueNAS: Shares, NFS; macOS and Linux: /etc/exports) and allow the address of the board. NFS version 3 over TCP must be on. Leave "secure" or "privileged port" on, the board uses a source port below 1024. The board sends a user and group number (settings of the share, 0 and 0 unless you set them); a NAS that maps "root" to a guest user, or that checks the numbers against the folder's owner, has to be told the same numbers or to map all users to one user. Windows has no NFS server in the standard editions: use SMB there.

16.4.3 On the board: a network drive is one more drive in the root of the File Browser and the Library, with the name it was given, in the host, and in every core built with SDK 0.8.1 or newer. The list is kept in `/Flash/trx/netdrives.cfg` (name, kind, server, share or export, user, read only or read and write, connect at start; it holds no password, only the word `set`). The passwords are in `/Flash/trx/netdrives.pw`, a file that only the drive code can open: FTP, the web page, REST, the File Browser's copy and the bug report cannot read, list, rename or delete it. A drive is read only until its entry says `mode=rw`, here and on the server. F8 tab 5 sets the list up and tests a connection (8.18); the file can also be written by hand. Both protocols run from one library file, `netdrives.u2a` in `cores/apps` (a copy in `/Flash/trx` serves cores built with an SDK before 0.9.1), which the host loads when the first drive connects and gives back 30 s after the last use; it comes with the host update (.txu) and F5 writes it again from a .txu on the SD card or a stick when it is missing. A drive that is not reachable shows "Offline" in the list of F8 tab 5, and the folder it cannot open says why in the File Browser and in the Library: no network, server not found, login refused, no such share or export, read only.

16.4.4 What to expect: the wire carries about 0.9 MB/s today, so a disk image of 200 KB opens at once, a 3 MB core in a few seconds, a hard disk image is for copying, not for running. SMB with encryption is slower than without because the board does the cryptography in software.
