# T367 — The FTP server resumes an interrupted transfer (REST, APPE) and reports a failed write as an error

**Status:** DONE (2026-12-26): released with host 0.3.9 and SDK 0.8.3, #498 closed. Board (2026-12-26, host 1532134a, SD card): a 6,144,000 byte file, upload cut at 1,810,400 bytes and download cut at 1,813,112, both resumed with `curl -C -`, the result is identical.
**Repo:** TRX64U-MultiCore: `vendor/gideon` (the server, as a patch), `host-app/` (the host's copy), the manual. Cores take it with the next SDK (§3 D6).
**Number:** T367 (issue #498).
**Origin:** Alex, 2026-12-26: build #498 completely, into host release 0.3.9; small and free of MultiCore code so that it can go to Gideon as a pull request.
**Depends on:** nothing.
**Milestone:** M3.

---

## §1 The problem

The FTP server (`software/network/ftpd.cc`) of the host and of the cores with a network cannot resume.

- **P1 Download:** `REST` is not there; a broken download starts again from byte 0.
- **P2 Upload:** `REST` and `APPE` are not there; the part that arrived stays, but the next `STOR` empties the file and starts at 0.
- **P3 Offer:** `FEAT` lists only MLST and MLSD, so clients do not try to resume by themselves. `SIZE` exists (64 bit); a client needs it to find the position.
- **P4 Errors:** a failed write is answered 452, but a failed `sync`/close was not looked at (the host's copy checks the close for network drives since T352 F4), and the data of a finished transfer could still be in the cache of the file system.
- **P5 Position:** a resumed upload must not go beyond the file that is there, must not empty it, and must leave exactly the bytes up to the position plus what is received.

Which file runs where (read from the Makefiles and `tools/hostapp_vendor.py`, 2026-12-26): `vendor/gideon/software/network/ftpd.cc` is our copy of Gideon's at commit
32e5fd5f (identical to the checkout there). The host and the core application link `host-app/software/network/ftpd.cc` (`host-app/target/u64ii/riscv/coreapp/Makefile`),
the copy `tools/hostapp_vendor.py` makes from the vendor file plus `host-app/patches/network_ftpd.cc.patch`; the only difference was T352 F4 (the close of a file on a
network drive is looked at, vfs_close returns a result). Upstream `FileManager::fclose` returns nothing, so that part stays our patch.

## §2 Scenarios

All in `tests/hostapp/test_ftpresume.cc` (unit: `ftpd.cc` itself against a fake file system and fake sockets; run by `tests/hostapp/run.sh` as `ftpresume`, once with the
host's copy and once with the vendor file), but where a row names another. Positions p: 0, 1, 8191, 8192, 8193, 16384, size-8192, size-1 (buffer 8192, file 25,810 bytes). Emulator: S11.

| # | Solves | Scenario | Test |
|---|---|---|---|
| S1 | P2 | An upload breaks off at p: the part stays (p = 0: no file), `SIZE` says p, `REST p` + `STOR` of the rest answers 226, the file equals the payload byte by byte | unit |
| S2 | P1 | A download breaks off at p (also p = size): `REST p` + `RETR` sends the rest, first part + rest equal the file; `150` names the bytes still to come | unit |
| S3 | P5 | `REST` beyond the size (STOR and RETR) answers 554 and uses no data connection; `STOR` after `REST` on a missing file answers 554 and makes no file; `REST` at the size continues at the end | unit |
| S4 | P5 | `REST` holds for the next transfer command only: `PASV`, `PORT` and `TYPE` in between keep it, any other command (`NOOP`, `SIZE`, a second `STOR`) cancels it; the last of two `REST` counts; `REST` syntax: no digits, a sign, trailing text, 2^64 answer 501 | unit; emulator (`REST 1000`, `PASV`, `RETR`) |
| S5 | P2 | `APPE` on a missing file makes it, on an existing one appends, of no bytes changes nothing, broken keeps the part; `APPE` after `REST` answers 503 | unit |
| S6 | P5 | `STOR` after `REST n` does not empty the file: the file has exactly n + received bytes (the old tail is cut, also after a break and for no bytes); `REST 0` and a plain `STOR` make the file new | unit |
| S7 | P4 | A failed write, a full medium (short count), also on a resumed upload, a failed sync, a failed close (host copy), a failed truncate answer 452, never 226; a failed truncate leaves the file as it was; a failed seek on `RETR` answers 550 | unit |
| S8 | P3 | `FEAT` lists `REST STREAM` and `SIZE`; `SIZE` and `REST` carry 2 GiB + 1, 5,000,000,000 and 2^32 through without a 32 bit cut (seek to 4294967296, `150` of 705032704 bytes) | unit |
| S9 | P5 | A plain `STOR` that breaks off before the first byte leaves the old file; one of no bytes makes an empty file (was: no file) | unit |
| S10 | P2 | `REST` and `APPE` before the login answer 530 | unit |
| S11 | P1, P2 | A real client against the host application image in ue2emu (`--net user`, control and passive ports forwarded): `curl -C -` for a download and an upload that broke by themselves (390,256 and 327,680 of 600,000 bytes), `curl -a`, `STOR` after `REST 100000` over a 200,000 byte file (FatFs `f_lseek`, `f_truncate`: 105,000 bytes), `REST` beyond the size and 2^32 (554), `RETR` from 2047-2049, 4096, 8191, 8192, 65535, 65536, size-1 and size, `APPE`; six refused commands on an open upload, `STOR` and `APPE` of a client that comes back while its old upload is silent and open; the card image read back, eight files equal byte by byte | `tests/hostapp/emu_t367.sh` (+ `emu_t367.py`), PASS 2026-12-26 |
| S12 | P2, P4 | `APPE` never empties a file: `stat` fails, the open fails, the folder does not show the file for once; it continues at the size of the opened file, also when another session made it longer meanwhile | unit; `test_ftpvfs.cc` (vfs.cc and the real FileManager, both copies) |
| S13 | P5 | One writer per file: of an open upload another client gets 450 for `STOR` (also in other case), `REST` + `STOR`, `APPE`, `DELE`, `RNFR`, `RNTO` onto it, `SIZE`, and the upload is whole; another file is free. A second upload of the same client beside a living one: 450. The client that comes back while its old upload is still open: `SIZE` tells the right size, `STOR` after `REST` and `APPE` continue, the file is whole, the old session gets 426 before its 5 s are over. Host copy: a file the machine itself has open for writing: 450 | unit (two sessions at once), `test_ftpvfs.cc`; emulator |
| S14 | P1, P2 | `REST`, `EPSV` (502), `PASV`, `RETR` sends from the position | unit |
| S15 | P5 | Both connections closed before the first byte: `STOR` over a file (plain, after `REST`) leaves it, a new file is not made; an empty upload of a client that is there still makes the empty file | unit |
| S16 | P4 | Upload into a disk image (a file without `sync`): 226; a file whose medium went: 452 | `test_ftpvfs.cc` |
| S17 | P5 | The cut is synced before the first new byte (a failed sync: 452, nothing written); a file that became shorter than the position, or went away, after `REST` was checked: 452, not made longer, not made | unit |
| S18 | P4 | Network drive: after a block that failed nothing more is sent, every later write, sync and close answers the error, no hole; also when the error is not known yet when the next block fills, and when the connection was made again after unsafe writes; truncate is OK only at the end; an open for writing without emptying fails when the server does not tell the size | `tests/netshare/test_netshare.cc`, `test_netdrive.cc` |

## §3 Decision

- **D1** `REST <n>` (digits only, 64 bit) answers 350. The value holds for the next transfer command: `PASV`, `PORT`, `TYPE` and a command the server does not know (`EPSV`, `EPRT`: 502) pass it on, any other command drops it
  (instruction of the coordinating session, 2026-12-26, so that a client that sends `REST` before `PASV` does not get the file from byte 0; to be confirmed with Alex). `dispatch_command` moves it from `rest_pos` to `rest_now` before each command.
- **D2** `RETR` with a position above the size answers 554; else it seeks and `150` names size minus position. `STOR` with a position needs an existing regular file with at
  least that many bytes (else 554); the file is opened without emptying (`vfs_open` mode `"r+b"`), moved to the position and cut there (`File::truncate`, FatFs `f_truncate`),
  on the first received byte, so a refused or never-started upload changes nothing. `APPE` opens without emptying (`"ab"`, D7) and continues at the size of the opened file; with `REST`: 503.
- **D3** After the data of an upload `vfs_sync` must succeed, else 452 instead of 226; a failed write, short count, truncate or open is 452 as before. A broken upload closes the
  file as it is: the part stays. An upload of no bytes now makes (or cuts) the file.
- **D4** `FEAT` adds ` REST STREAM` and ` SIZE`.
- **D5** New in the VFS and file layer, 3 + 1 small functions: `vfs_seek`, `vfs_sync`, `vfs_truncate`, mode `"ab"` of `vfs_open`; `File::truncate` (default: not supported), `FileFAT::truncate`.
  The network drive (`host-app/software/netshare/netdrive.cc`, ours) cannot shorten a file: `NetFile::truncate` is OK at the end only, else FR_NOT_ENABLED (452).
- **D6** Delivery: `tools/patches/gideon-app/0007-t367-ftp-resume.patch` (against the vendored files, applied by `tools/vendor_gideon_app.sh`; checked to reproduce them), the copies
  in `host-app/software/` (`host-app/patches/network_{ftpd.cc,vfs.cc,vfs.h}.patch` renewed, `PROVENANCE.md`). For the cores (next SDK, nothing done in `trx64-mc`): take over
  `software/network/{ftpd.cc,ftpd.h,vfs.cc,vfs.h}`, `software/filesystem/{file.h,filesystem_fat.cc,filesystem_fat.h}`, `software/filemanager/filemanager.{cc,h}`, the host patches that stay on top, and
  `software/netshare/{netdrive.cc,netshare.cc,netshare.h}`; then the manual sentence (16.1.4) is true for the cores.

D7-D13: Claude, 2026-12-26, after the independent review of the first version; for Alex to see, none of them is his decision yet.

- **D7** `APPE` asks no `stat`. `vfs_open` mode `"ab"` opens an existing file, and only when the file system says "no file" it asks for a new one with `FA_CREATE_NEW`, which refuses a file that
  is there after all. No path of `APPE` can empty a file. At the end of the file one byte is asked for: a GEOS file in a disk image reports less than it has, and is refused (452).
- **D8** One writer per file (FatFs runs with `FF_FS_LOCK 0`). `FileClaim` in `ftpd.cc`: `STOR`, `APPE`, `DELE` and `RNTO` (both names) hold their path for their time, the case does not matter; the second gets 450 before the
  data connection is used. This is all the vendor version has and needs nothing of the FileManager. The host's copy also asks the FileManager (`is_open_for_writing`, exactly this path, under its lock)
  and opens with `fopen_sole` (asked and opened under one lock), so a file the machine itself writes (a mounted disk image, the web page's upload) is refused too: **to replace a mounted image over FTP it has to be ejected first.**
- **D9** The reconnect: a session of the same client address waits for the old upload instead of being refused, and marks it; the old one ends after 1 s without data (5 s without the mark, as before), so the client waits
  about 1 to 1.5 s and at most 7 s. An upload that received something after the first second of the wait is alive: 450 after about 1.1 s, it is not ended. The old session closes its file before it gives the path up, so
  its last sector never comes after the new session's data. Another client address is refused at once. `SIZE` waits in the same way and answers 450 for an upload that is alive: the size on the medium is an old one until
  the close, and a client that appends (`curl -C -`) would skip the wrong part.
- **D10** An upload of no bytes whose control connection is closed as well is 426 and changes nothing. The unread rest of the control connection is looked at (`MSG_PEEK`, at most 100 ms).
- **D11** `vfs_sync` takes `FR_NO_FILESYSTEM` of a file that is still valid for success: it is the answer of the files in D64, D71, D81 and DNP, which write in `close`.
- **D12** `open_upload` compares the position with the size of the opened file before it seeks (FatFs makes a file longer that is opened for writing), and syncs after the cut. The checks with the `stat` structure are a function of their own, off the stack
  under `receivefile` (1,600 words). `File::truncate` is the last virtual function: a library built before it finds its slots where they were.
- **D13** Network drives: the first write error of a file stays (`werr` is never cleared), the buffer goes and nothing more is sent. A disk image on a share that had a write error takes writes again only after it is mounted again.

## §4 Out

- Overwriting without losing the old file when the transfer breaks (temporary file and rename): a rebuild of the server's way of storing, not asked for in the list; the old file
  is still gone at the first byte of a plain `STOR`. Resume is the way out: `REST` keeps it.
- Resume on a network drive below the end of the file (the share has no call that shortens a file).
- `MDTM`, `EPSV`, `UTF8` and other missing features.
- The size in `LIST`, `MLSD` and `MLST` while a file is uploaded: it stays the one on the medium (D9 is for `SIZE`).
- A file whose upload runs under its short name (`LONGNA~1.BIN`) in one session and under its long name in the other: the vendor version sees two files; the host's copy sees one.
- The moment between the check and a `DELE` or `RNTO` in which something else than the FTP server opens the file for writing (an upload is asked and opened under one lock).
- `EPSV` and `EPRT` are not offered by the server (curl falls back to `PASV`).

## §5 Decisions taken while building

Found on the way, not changed (Gideon's way of handling things):
- A client that dies with a clean FIN looks like a finished upload (`recv` 0); the client has to check `SIZE`.
- A refused transfer (550, 554, 425) leaves the data connection bound until the next `PASV`/`PORT`.
- `dispatch_command` compares four letters: `STORX f` runs `STOR`.
- The `150` of an `RETR` and the 226/426 of a download do not tell a client that the file changed in between.

Found with D13: `flush_wb` cleared the error with every answer, and a connection that was made again after unsafe writes let `sync` say OK. The patch `host-app/patches/filemanager_filemanager.{cc,h}.patch` was older than the
files (T358); it was made new. `tools/hostapp_vendor.py copy` still does not reproduce `host-app/software` in other places (file_device, hostrecovery, io/c64, io/sd_card): not part of this task.

Second round, 2026-12-26: `ftpresume` 333 checks (host's copy) and 329 (vendor), `ftpvfs` 21 and 14, `test_netdrive` 13, `test_netshare` 1,469, `tools/dev.sh riscv` rc 0, `emu_t367.sh` PASS (the emulator's time runs
faster than the clock, so the 1 s of D9 is not measured there). Stack frames in that build: `upload` 80 bytes, `receivefile` 80, `open_upload` 48, `rest_fits` 224 (gone before the transfer).

Measured in the emulator run: the server's passive ports count up from 51000, one per `PASV`; curl and ftplib took the port from the reply and the address of the control connection.
Not checked: the board, a real network drive (its part ran against the fake server), an upload into a real disk image, and a client that sends a known command other than `PASV`, `PORT` and `TYPE` between `REST` and the
transfer command.
