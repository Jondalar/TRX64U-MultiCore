# 16. Network services and web page

## 16.1 FTP

16.1.1 The FTP server runs on port 21 when the network is up. It gives access to the media that the host has mounted: `/SD`, `/Flash` and `/Usb0`, as far as they are present. The address is on F8, tab 2 (8.13).

16.1.2 Use FTP to copy `.cor` bundles, `.cfw` and `.ue2` files and `.txu` update files to a medium, and to read or write `Flash:/boot.cfg` and `Flash:/trx/menu.cfg`.
Then add the file to the boot menu in the File Browser (5.4) or start it from the web page (16.2).

16.1.3 The host application reads `boot.cfg` once at the start. A change over FTP while the host application runs shows after the next
start.

16.1.4 An interrupted transfer continues: the server answers `REST` for `RETR` and `STOR` and has `APPE`, and a client that resumes (for example `curl -C -`) asks for the size first. An upload continues only at a position that is not beyond the size of the file that is there, and the file keeps exactly the bytes up to that position plus the new data. On a network drive (16.4) an upload continues at the end of the file only.

16.1.5 A file has one writer. While a file is uploaded, a second upload, a delete, a rename and the question for its size are answered with 450; so are an upload, a delete and a rename of a file the machine itself has open for writing, for example a mounted disk image: eject it first. A client that comes back after a broken connection waits for its own old upload to end, about one second, and continues.

## 16.2 Web page

16.2.1 With an address, the host serves a web page on port 80. Open `http://<address>/` in a browser. Any path that is not a
`/v1/` route shows the page. If port 80 is not free, the host tries again.

16.2.2 The page has these parts:

| Part | Content |
|---|---|
| Header | Build of the host application, host key, address |
| Question | A question that the page raised (remove), with `Yes` and `No` |
| Boot menu | One row per entry with name, path and state. The button `start` starts the entry (for a startable entry). The button `remove` asks first: the page shows the question with `Yes` and `No`, and the entry goes only after `Yes` (60 s without an answer cancel). |
| Picture | One list (`from the screen` and the HDMI modes that the screen names) and the button `apply`. A change goes back after 8 s unless a key is pressed on the host (8.4.8) |
| Media | `USB`, `SD` and the media text |
| Also | The text `FTP is open on port 21 for files.` and a link to `/v1/status`. With no entry the Boot menu part reads `empty - nothing starts by itself` |

16.2.3 The page cannot add an entry and cannot make an entry the default entry. It cannot format, copy or update.

16.2.4 After a command the page shows `accepted - the menu applies it in a moment`. The host applies the command when the
menu is idle. During a format, a copy, a package, a restore or an update, the host answers `busy` and drops the command.

16.2.5 A start from the web page asks as RETURN does: a `.cfw` or `.ue2` entry asks `Start full firmware?` on the screen, and nothing starts before the answer is yes (without an answer the start is `no` after 60 seconds). It starts the entry with its auto config when no config is named. A start at power-on asks nothing (4.6.2).

> **WARNING** A start of a full firmware from the web page replaces the host as soon as the question is answered with yes. The way back is a power cycle.

## 16.3 JSON routes

16.3.1 The host answers these routes. A POST takes the fields in the body or in the query string.

| Route | Method | Fields | Effect |
|---|---|---|---|
| `/v1/status` | GET | none | The state as JSON: app, host key, network, address, picture (the mode that is up, the stored default, the list of the modes the screen names), media, boot behaviour (`boot`: `Auto`, `Last` or `Menu`), default, note, and the menu with name, path, state, startable |
| `/v1/report` | GET | none | The text of the bug report (10.4) |
| `/v1/video` | POST | `hdmi` -1 to 5 | Set the picture. -1 is `from the screen`. A mode that the screen does not name is refused. A change goes back after 8 s unless a key is pressed on the host (8.4.8); the answer says so |
| `/v1/boot` | POST | `index`, optional `config` | Start the entry, with the named config (4.11) |
| `/v1/menu/remove` | POST | `index` | Ask to remove the entry; the answer is the page with the question |
| `/v1/answer` | POST | `q`, `choice` (`yes` or `no`) | Answer the question that the page raised |
| `/v1/ui/...`, `/v1/ui/ws` | | token | The UI service (state, intents, WebSocket). A token is granted once by `POST /v1/ui/grant` and kept in `Flash:/trx/ui.token` |
| `/v1/default` | POST | `index` | Make the entry the default entry |
| `/v1/powercycle` | POST | none | Ask the ESP32 control module for a power cycle of the board, as the Power Cycle item of the stock firmware's menu does. The board loses its power and starts again |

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

16.4.3 On the board: a network drive is one more drive in the root of the File Browser and the Library, with the name it was given, in the host, and in every core built with SDK 0.8.1 or newer. The list is kept in `/Flash/trx/netdrives.cfg` (name, kind, server, share or export, user, read only or read and write, connect at start; it holds no password, only the word `set`). The passwords are in `/Flash/trx/netdrives.pw`, a file that only the drive code can open: FTP, the web page, REST, the File Browser's copy and the bug report cannot read, list, rename or delete it. A drive is read only until its entry says `mode=rw`, here and on the server. F8 tab 5 sets the list up and tests a connection (8.18); the file can also be written by hand. Both protocols run from one library file, `/Flash/trx/netdrives.u2a`, which the host loads when the first drive connects and gives back 30 s after the last use; it comes with the host update (.txu) and F5 writes it again from a .txu on the SD card or a stick when it is missing. A drive that is not reachable shows "Offline" in the list of F8 tab 5, and the folder it cannot open says why in the File Browser and in the Library: no network, server not found, login refused, no such share or export, read only.

16.4.4 What to expect: the wire carries about 0.9 MB/s today, so a disk image of 200 KB opens at once, a 3 MB core in a few seconds, a hard disk image is for copying, not for running. SMB with encryption is slower than without because the board does the cryptography in software.
