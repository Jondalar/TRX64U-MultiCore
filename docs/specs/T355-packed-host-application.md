# T355 — The host application lies packed in the flash and unpacks itself at the start

**Status:** IN PROGRESS (2026-12-23): built on branch t355-packed-host, proven in the emulator; board numbers and the decision whether to pack are open (5.5).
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

### 5.3 Measurements (S2)

Source: `tools/packbench.py run` (committed), 0.3.7 tree of 2026-12-23 plus this branch, emulator ue2emu 0.8.2 (`--board c64u`, `--clocks-per-insn 4` = 25 MIPS).

| image | bytes in the flash | of today's | stub (emulator) | application's first line | first frame of the menu |
|---|---|---|---|---|---|
| today (unpacked) | 1,915,396 | 100 % | 0 | 117 ms | 4,488 ms |
| LZ4 (this branch; 11,116 bytes stub, 1,144,411 packed) | 1,155,540 | 60.3 % | unpack 643 + check 76 + cache 0 = 719 ms (18.0 M instructions) | 837 ms | 5,208 ms |
| Deflate (bit by bit, tinf's design, 4,560 bytes stub; zlib level 9) | 1,007,092 | 52.6 % | unpack 10,027 ms (250 M instructions) | 10,222 ms | 14,602 ms |
| LZMA (Python `lzma`, extreme; not built) | about 719,800 | 37.6 % | not built | not built | not built |

For comparison the same data: `lz4 -9` of the command line tool 1,129,301 (our encoder: 1,143,796, 1.3 % more); `zlib` 1,002,526.

**How far the emulator can be trusted.** It runs the boot flow from the record onward: it has no boot ROM, so the flash is never read by the boot ROM (the copy is free); its flash chip answers at once (BUSY always 0, no 25 MHz SCK); DDR2 has no wait; there is no data or instruction cache (the stub's cache fill costs 0 ms); every instruction takes 4 of 100 MHz clocks, loads and stores too. So: the instruction counts are exact (the stub's `unpack +N ms` x 25,000 = instructions), the milliseconds are not the board's. The application's first-line and menu times in the table add the emulated stub to an emulated start, the first line of today's image is the emulator's own start (117 ms: the ITU timer's offset), and the menu's 4.4 s is an emulator figure of the host app's work (about the same in both rows, +720 ms of the stub).

**The flash on the board, calculated.** `host/ultimate_sys.vhd` i_flash: `g_init_rate => 1`, "25 MHz SCK at 100 MHz", mode 0 (cpol 0, cpha 0 in the instance), opcode 0x03 read (as the boot ROM does). `vendor/gideon/fpga/io/spi/vhdl_source/spi.vhd`: one byte is 16 half-bits of `rate + 1 = 2` clocks = 32 clocks, plus the done and gap states and the idle clock (6): 38 clocks on the wire; the bridge (`spi_peripheral_io`, `flash_gate`: one access at a time, its handshake) adds an estimated 5 to 10 per byte; the boot ROM's loop (read word, store, sum, xrot, CRC-32 of four bytes) is about 45 instructions per word. Model (`tools/packbench.py model`): per byte 43 to 48 clocks of flash plus 11 instructions at CPI 1.0 to 1.5 = 54 to 65 clocks, 0.54 to 0.65 microseconds. Today's 1,915,396 bytes: 1,034 to 1,235 ms. LZ4's 1,155,540: 624 to 745 ms. Saved 410 to 490 ms of reading. The stub's 18.0 M instructions at CPI 1.2 (all in the caches) to 2.5 (stores to DDR2 wait): 216 to 450 ms. Together LZ4 against today: between -279 ms (flash slow, CPU fast) and +36 ms (flash fast, CPU slow), centre about -100 ms. **Error: the bus overhead per byte and the CPI are not measured; the range is +-50 % of the centre, and the sign of the difference is the board's to decide**, which is what the time line in the application is for (BOARD-TEST.md of the hand-over). Deflate: flash 544 to 650 ms, stub 3.0 to 6.3 s: a loss of 2.5 to 5.9 s. LZMA's decoder needs 20 to 40 times the instructions of LZ4's per byte (known figures of the SDK's decoder, not measured here); it cannot win either.

With the unmerged smaller image of branch t354-host-dead-code (1,621,664 bytes; LZ4 about 987,000, not built here): the same model gives flash 876 to 1,046 ms against 541 to 640 ms, the stub about 15.5 M instructions (186 to 388 ms): the same shape, a difference of -230 to +30 ms. Not measured in the emulator (the branch is not part of this one).

### 5.4 Scenarios

| # | Evidence |
|---|---|
| S1 | `tools/check_app_size.py` and `hostpack.py check`: packed 1,155,540 bytes against the slot of 1,966,080 (810,540 left); unpacked 1,915,384 bytes ends at 0x2039F8, 6,275,592 bytes below the stub, RAM end 0xE90000. Refusals with tests: `tools/test_hostpack.py` (packed over the slot, unpacked into the stub, past the RAM, run outside, noise that does not pack). `ci/lib.sh link_host_app` runs it at every link. The "gate of 8,192 bytes" the problem text names is not in the tree (today's gate is only "fits the slot"). |
| S2 | 5.3. Board: BOARD-TEST.md. |
| S3 | `tests/hostapp/emu_t355_update.sh` (ue2emu, the host app with the emulator's chip, the .txu from the stick: F3, U, Y, Y): 0.3.7 image to packed, then packed back to the unpacked image: after each, flash 0x220000 equals the .txu's app part byte for byte and the record at 0x21F000 holds its length and CRC-32. Old hosts: `test_guard.cc packed_image` (seal, guard rule, length and CRC of a record at 0x800000), 5.1 for the rules they apply. The first installer (Commodore's updater running our package) is not run here (no Commodore media): its checks are format blind (the manifest sums over the file's bytes, the word TRX64 in the stub, `trx_pkg_check` in `check_bundle.py`'s selftest on a packed fixture); board step. |
| S4 | `tests/hostapp/emu_t355.sh`: a flipped bit in the packed block: the stub refuses ("does not unpack"), starts the recovery program from the flash slot, which finds `hostrecovery.bin` on a USB stick, starts it, the stub unpacks it and the host application says it was started by the recovery program. Control: the same damage with the check words made to agree: the stub starts it (so the refusal is the check's). No recovery in the flash: "No usable recovery program", waits for JTAG, the application does not start. Host side: `test_hostpack.py test_a_flipped_bit_is_found` (380 of 400 random flips refused; the rest lie in the stamp fields or change nothing), `check_bundle.py selftest` (damaged packed image, unpacked image: both red). Boot ROM bench with a damaged flash image (GHDL, `host/sim/flash_boot`) not run here: the boot ROM is unchanged, and its CRC is over the bytes in the flash, packed or not. |
| S5 | version stamps: `test_hostpack.py` (stamp by the unchanged byte patch, unpacked application shows it, check words hold), `test_promote_package.py` (the promotion of a package re-stamps the packed image and the .txu; every field reads the release's version after unpack), `check_bundle.py selftest` (versions read from the packed image). Bug report and console: `boot timing` lines (5.2 of the hand-over), `test_guard.cc boot_time_block`. |
| S6 | the T265 write order and the record are format blind: `tests/hostapp/test_guard.cc` sweeps (a power cut between application, copy and record; the recovery starts; run in `tools/dev.sh test`), plus `packed_image` above (a record at 0x800000). The boot ROM bench of T265 is the boot ROM's and does not change. |

Whole run (2026-12-23, `tools/dev.sh test` and `integrate`): host tests incl. `test_guard.cc` PASS, `ci/render.sh -f` with every control PASS (21 min), RISC-V build, `emu_host.sh` and `emu_t328.sh` flows PASS on the build with this branch's changes; `ci/lint.sh tree`, `host`, `sdk` rc 0 on a clean export of the branch.

### 5.5 Recommendation and what the repair path is

- **Pack or not.** Speed: neutral within the error (-280 to +40 ms by the model). Space: 810,540 bytes of the slot instead of 50,684; with the dead-code branch's 1,621,664 bytes, about 344 KB are free without packing. **With the room no longer urgent, packing buys nothing the start needs and costs a stub that has never run on silicon, an extra step in the build, the tools and the stamp rule, and a failure that cannot be repaired without the case (below). Recommendation: do not pack for 0.4.0; decide again when the board's two numbers (BOARD-TEST.md) show the packed start faster by 300 ms or more, or when the slot is full again.** Deflate and LZMA are out in any case: 10 s and more of unpacking for 140 to 440 KB more.
- **2026-12-29, first run on `main` (52618395795):** the job Pre-release was red: `tools/check_release_flash.py` looked for the installer's recovery program in the packed application, where it
  cannot be found. A false alarm (the program is in the unpacked one, checked on that run's files); the check now unpacks first, `tools/test_check_release_flash.py` has the packed case. That job runs only for
  `main` and tags, so no earlier run had shown it.
- **Open, after 0.4.0 (review of 2026-12-29):** the private-content check of `ci/prerelease.sh` (`tools/check_public_tree.py --files`) sees the host application only packed, so it can miss a ROM in it. To do:
  scan the unpacked `hostrecovery.bin` too. For 0.4.0 the unpacked application of run 52618395795 was scanned by hand: clean.
- If it is not packed: one flag in `link_host_app` (the pack step), the bundle check (`check_bundle.py` demands a packed image now) and two lines of the promotion tools; the code stays on this branch until Alex decides.
- **The way back from a failed packed host (no board access was used).** A fault the stub detects (damaged block, check words) goes to the recovery program in its slot, which reads the flash copy `/Flash/trx/hostrecovery.app` first, and the update writes that copy from the same packed image: a deterministic failure of the image comes back to the stub, so the recovery does not repair it (it repairs a damaged image whose copy is whole, an absent copy, and a board with a stick holding `hostrecovery.bin` when no copy exists). A stub that hangs is not caught at all. For these two the way back is JTAG (USB Blaster, `tools/load.sh`; the case must be opened). The SD card and the stick do not help while the flash copy exists. An improvement outside this spec (the recovery program is out of it, 4): the stub leaves a "copy rejected" word and the recovery program takes the next medium.
- **Closed (2026-12-26): a refused copy no longer comes back for ever.** When the stub refuses an image that the recovery program started, it marks the recovery block (`RCVX`);
  the recovery program then begins behind the medium that image came from: flash copy, its new file, SD card, USB sticks (always searched). So a stick with a good
  `hostrecovery.bin` repairs a board whose flash copy is damaged too. Proof: `tests/hostapp/emu_t355.sh` scenario s5 (damaged flash and SD card, good stick), `test_guard.cc` for the
  order. A stub that hangs still needs JTAG. Not run on a board.
  With two sticks a refused image on the first one hid the good second one: the recovery program now writes the stick's number into word 6 of the block and goes on with the
  sticks behind it (review of 2026-12-26, `test_guard.cc`).
- **Accepted (review of 2026-12-26): the first start after an update to 0.4.0 has the recovery program of the old host** (the new host writes its own at its first start, `guard_provision`).
  That one takes the drive's copy whenever it is there and does not know `RCVX`: when the screen stays black after the update, `hostrecovery.bin` on a stick or the SD card helps
  only if the drive holds no copy; else the way back is the cable (manual 14.5.3b).
- **Cache.** The fill is nops of the stub's own text (the way the repository does it elsewhere); whether it is needed is not known (a line of an earlier run exists only after a CPU reset over JTAG, as today); it costs 8 KB of image and microseconds.
- **Open.** (1) The boot ROM bench, the board runs and the first installer. (2) `fwrestore.cc` refuses a firmware whose application does not load at 0x30000 before it asks whether it is ours: a backup of a packed host reads "does not load and start at 0x30000" instead of "this is MultiCore's own firmware"; both refuse. (3) The smaller image was not measured. (4) Nothing was run on a board.
- **2026-12-27, a stamp that reached beyond its field (run 52077834944, package job, red as it should be):** the encoder took the 6 characters of the commit id out of a version field as the source of a match for the application's own commit id elsewhere;
  `next_forb()` names the next forbidden range and not the one a source lies in. A new version stamp then changed that second place too, and the check words did not hold. Repaired in `tools/hostpack.py` (a place inside a field is no source); `pack` now
  patches every field for trial and refuses an image in which anything else changes; selftest with the case, the old encoder fails it and fails on the real application of the run. An image that did not pass the check was never packed into an update.
