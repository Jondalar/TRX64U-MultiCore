# T355 — The host application lies packed in the flash and unpacks itself at the start

**Status:** IN PROGRESS (2026-12-23).
**Repo:** TRX64U-MultiCore (host application, packing tools, CI).
**Number:** T355.
**Origin:** Alex, 2026-12-23 (translated): "Does the host app have to fit into Gideon's limit?" and, after the answer: "We have time. Then start lz4 in parallel now. How fast it is we have to measure. So speed vs space." Issue #497.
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

### 5.1 What the code says (2026-12-23, read from the tree)

- **RAM.** The application is linked at 0x30000 in a region to 0xE90000 (`host-app/target/u64ii/riscv/coreapp/linker.x`); 0.3.7: image 0x30000-0x203480, .bss to 0x4B6708 (FreeRTOS heap inside), stack top 0xE8FFFC. crt0 clears .bss and sets its own stack and gp; nothing reads RAM before main except its own `.data` (copied onto itself). Reserved: DDR2 below 0x10000 (JTAG mailbox 0xFFF4-0xFFFC, boot ROM blocks 0xFF40-0xFFFF), recovery program 0x1800000-0x1FFFFFF, staging 0x3000000-0x3C00000 (the recovery stages the application file at 0x3000000 and the host reads it from there after a repair), hand-over page 0x3EFF000, trampoline 0x3F00000, kernal and drive areas from 0xEA8000 (boot ROM and application header checks: dest >= 0x10000, end <= 64 MiB).
- **Place of the image (D1).** Fixed `HOST_PACK_BASE` 0x800000: above .bss of the application (0x4B6708) and below its heap end, clear of all of the above. The stub's stack is the 1 KiB below it. The unpacked application may end 1 KiB + 16 bytes below it (the decoder's blind copies write up to 15 bytes past the output) and below 0xE90000; `tools/hostpack.py check_image` and the stub's descriptor check both refuse otherwise. The packed block lies in the heap, which nothing uses before main; crt0 clears what it needs.
- **Boot ROM hand-over.** It copies the image with word stores (write-through data cache, no allocate) and jumps through a function pointer: registers undefined, sp = its own BRAM stack (0x80002000) or, from the recovery program, the recovery's stack; interrupts off (mstatus 0). The stub sets its own stack and interrupt state. The core has no `fence.i`; the instruction cache (8 KiB, direct mapped, 16-byte lines, `host/cache_cfg_pkg.vhd`) is never told about stores. The unpacked application's addresses were not fetched in this run (only an earlier run, after a CPU reset over JTAG, could leave lines there: the same exposure as today's copy by the boot ROM); the stub nevertheless runs 512 lines of scratch code at the packed block's tags after the unpack (SWEEP), and fences and reads back the last output word first.
- **Readers of the image.** (a) flash-side tools see the PACKED form: the boot ROM and the guard CRC (computed while loading from flash), the guard record and recovery copy (`guard.cc`, `fw_flash_app_crc`), `fw_image_seal` (header only: dest/run/length, passes), `.txu` (SHA-256 of the part and header), first installer (`trx_pkg.py` manifest sums over the file), `hostrecovery.bin`, `check_release_flash.py`. (b) tools that need bytes INSIDE the application see the unpacked form through `hostpack.unpack`: `check_bundle.py` (the recovery slot blob carried by the application). (c) the version stamps (`stamp_version.py`): the packer keeps each field in a literal run, so the unchanged byte patch finds and changes it in the packed image; the check words leave those words out. One step everywhere: pack once in `ci/lib.sh link_host_app` right after the link and the first stamp; every later stamp (`ci/package.sh`, `release_promote.py`, `promote_package.py`) stays a byte patch and is re-verified with `hostpack.py check`. (d) not affected: `hostapp.elf`/`hostapp_emu.elf` (symbols, the emulator's loader; never flashed), the running application (reads its own bytes nowhere), the bug report (no image bytes). (e) "is this ours" (`ourfw.h`): the application names TRX64; the stub's text does, `hostpack.py pack` refuses a stub without it. (f) JTAG (`trxdbg.py boot app`) loads a header record as it is, so the packed image loads at 0x800000 and starts the stub like the boot ROM. (g) The emulator's loader takes an `.app` only when it loads at 0x30000; a packed image runs as the app part of a `.txu` (`--firmware x.txu`), or unpacked.
- **Old hosts.** 0.3.7 checks a `.txu` with `txu_probe` + `txu_stage` (SHA-256 per part, bitstream checks) and `fw_image_seal_parts` (`dest & 3 == 0`, `dest >= 0x10000`, `dest <= 64 MiB - len`, `dest <= run < dest + len`, `app_len == 12 + pad4(len)`, `len <= 0x1E0000 - 12`); nothing reads the application's bytes. A packed image passes all of it unchanged (tests: `tools/test_hostpack.py`, `tests/hostapp` seal tests with a packed fixture).
- **Dead-code note (coordinator, 2026-12-23).** The unmerged branch t354-host-dead-code drops 292,356 bytes of dead code (hostapp.app 1,621,664 instead of 1,914,020): the room is no longer urgent. The packed path does not depend on it.

### 5.2 Built
- `tools/hostpack.py` (LZ4 block encoder, decoder, image, check), `tools/test_hostpack.py`, `host/hoststub/hoststub.c` (+ `.ld`), `tools/hoststub_build.sh`, `ci/lib.sh link_host_app` packs, `tools/check_app_size.py` checks both sizes.
- LZ4 decoder: own code (about 60 lines), so no licence to note; the format is the standard LZ4 block format (cross-checked against the `lz4` tool in the unit test).

