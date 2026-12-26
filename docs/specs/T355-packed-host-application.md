# T355 — The host application lies packed in the flash and unpacks itself at the start

**Status:** IN PROGRESS (2026-12-23).
**Repo:** TRX64U-MultiCore (host application, packing tools, CI).
**Number:** T355.
**Origin:** Alex, 2026-12-23 (translated): "Does the host app have to fit into Gideon's limit?" and, after the answer: "We have time. Then start lz4 in parallel now. How fast it is we have to measure. So speed vs space." Issue #497.
**Decision (Alex, 2026-12-25):** "Then we pack the app." (translated) The application is packed in release 0.4.0, together with the web page (T360), which needs the room on the XC7A100T.
**Depends on:** nothing. T352 (network drives) needs the room.
**Milestone:** release 0.4.0.

---

## §1 The problem

- **P1 The slot is full.** The application lies at 0x220000 and may take 1,966,080 bytes with its header; at 0x400000 the flash drive begins. 0.3.7 has 1,914,020 bytes; with the network drives (T352) 3,840 bytes are left, below our own gate of 8,192.
- **P2 Moving the border is no way out.** The flash drive would have to be created anew on every board, and Gideon's firmware would not find it after a way back.
- **P3 The start must not get slower without us knowing.** Reading less flash saves time, unpacking costs time. Nobody has measured either.
- **P4 The image is handled in many places:** build and version stamp, .txu and first installer, release tools, the guard's length and CRC (T265), restore and conversion (T137), JTAG, the emulator.

Packed as a whole (0.3.7, 2026-12-23): LZ4 1,129,331 bytes, Deflate 1,002,102, LZMA 718,604.

## §2 Scenarios

| # | Solves | Scenario | Test |
|---|---|---|---|
| S1 | P1 | The packed image leaves several hundred KB of the slot; the size check counts the packed image and the unpacked size against the RAM | build, lint |
| S2 | P3 | The time from the boot ROM to the application's first line and to the menu: today, LZ4 and at least one stronger packer, split into flash reading, unpacking, cache handling | emulator for the order of size, the board for the decision |
| S3 | P4 | An update from 0.3.7 to a packed host and back to 0.3.7, by .txu and by the first installer | emulator, board |
| S4 | P4 | A damaged packed image never runs: the guard starts the recovery; damage the guard cannot see is caught before the jump | bench with a flipped bit (negative control) |
| S5 | P4 | Version, stamp, bug report and every tool that reads the image work as before | unit, tools' tests |
| S6 | P4 | Power lost during an update: as today, the recovery starts | bench of T265 |

## §3 Decision

- **D1 The image unpacks itself.** It stays an image in today's format {destination, length, start}: a small program, then the packed application. The boot ROM, the guard, the recovery, the installers and older hosts need no change, and no new
  bitstream is needed. A change of the boot ROM only if this fails for a reason named here.
- **D2 Speed against space is decided with numbers** (Alex). LZ4 first; the measurement decides whether a stronger packer pays.
- **D3 Only the host application.** Core applications come from a .cor on a medium and have no such limit.

## §4 Out

- Moving the flash drive (P2). Packing single texts or pictures. The recovery program (it has its own slot and room).

## §5 As built

Nothing yet.
