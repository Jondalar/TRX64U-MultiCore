# T352 — A shared folder of a NAS or PC is a drive like SD and USB (NFS, SMB)

**Status:** PROPOSED (2026-12-22), a placeholder: scope and design are discussed before anything is built.
**Repo:** TRX64U-MultiCore (host settings) and trx64-mc/sdk-foundation (the file layer every core application uses).
**Number:** T352.
**Origin:** Alex, 2026-12-22 (translated): "A pity that the Ethernet is so slow ... else I would build SMB and NFS into the app", and after the measurement of section 1: "ok, spec and issue as a placeholder for 0.4.0". Issue #491.
**Depends on:** T322 (SD and USB throughput) for copies to the SD card.
**Milestone:** release 0.4.0.

---

## §1 The problem

- **P1** Files get onto the board by USB stick or FTP. The SD card sits inside the case. Who keeps a collection on a NAS copies it first.
- **P2** The network looked too slow for more. Measured on the test board on 2026-12-22, `curl` reading over FTP, two runs each: `/Flash/trx/hostrecovery.app` (1,914,020 B) 926,862 and 923,797 B/s;
  `/SD/cores/pet.cor` (3,219,218 B) 419,047 and 420,660 B/s; ping 3.3 to 5.6 ms. So the network carries at least 0.92 MB/s when the board sends, and the SD card is the slower part.
  Not measured: the direction this needs (the board receives), Ethernet against WiFi, and what limits the 0.92 MB/s. `TCP_WND` is 5 x 1460 bytes (`lwipopts.h`).
- **P3** At 0.9 MB/s: a D64 0.2 s, an ADF 1 s, a core of 3.2 MB 3.5 s (calculated). Hard disk images are for copying, not for running.

## §2 Scenarios (draft)

| # | Solves | Scenario | Test |
|---|---|---|---|
| S1 | P1 | A share set up once appears as a drive in the File Browser of the host and in the Library of a core | emulator, board |
| S2 | P1 | A disk image is mounted from the share and runs; a core starts from the share | board |
| S3 | P1 | A file is copied from the share to SD, USB or Flash, and back when the share allows writing | emulator, board |
| S4 | P1 | The NAS is off, the cable is out, the password is wrong: a clear message, the menu does not hang, the machine runs on | emulator |
| S5 | P2 | Reading and writing speed over Ethernet and WiFi, before and after a larger receive window | board |

## §3 Decision

None yet. What the discussion starts from:

- The File Browser and the Library work on one file layer; a network drive is one more drive there.
- NFS version 3 is the simpler protocol; a NAS has it, Windows usually not. SMB is there everywhere but needs a login with cryptography; `libsmb2` is a library made for small systems.

## §4 Out

Nothing decided.

## Open (Alex, one at a time)

- NFS first, SMB first, or both at once.
- Reading only, or writing too.
- The licence of a library, checked against ours, before it is chosen.
- Where a password is kept, and who may read it (FTP, bug report).

## §5 As built

Nothing yet.
- 2026-12-24, found by Alex at the board: every released host refused the test update as "damaged or incomplete". The `.txu` carried `netdrives.u2a` as a second member before the first
  part, where the hosts 0.3.5 to 0.3.7 take exactly one. It lies between the two parts now, which they pass over (5f6704c0f in `bundle-040`). Checked with the code of the tag
  v0.3.7: the old file is refused, the new one is taken. Such a host writes only `registry.u2a`; the new host fetches `netdrives.u2a` from the `.txu` on the card at the first connection.
- 2026-12-24, board test by Alex: SMB share connected, browsed, copied both ways (host); the same share is there in the VIC-20 core and a program loads from it. NFS was not tried.
