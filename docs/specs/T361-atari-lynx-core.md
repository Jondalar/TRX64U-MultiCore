# T361 — The Atari Lynx runs as a core of its own repository, made with the gateware kit

**Status:** IN PROGRESS (2026-12-25, Alex, translated: "instead of the Jaguar, build the Lynx with the gateware kit? On the side, by an agent?").
**Repo:** its own repository, planned as `trx64-mc/lynx` (core `lynx`, made with `trx64mc-cli init`); local until Alex says that it may be created. This
repository holds only this spec and the registry row.
**Number:** T361 (registry: `TODO.md`).
**Origin:** Alex, 2026-12-25. The Jaguar was looked at first: MiSTer's core needs two memory modules for all games to run right; the board has one DDR2 chip.
**Depends on:** `trx64mc-cli` 0.2.1, kit 0.1.0, SDK 0.8.1.
**Milestone:** M3 (a showcase core, experimental). Own releases.

Open (one line, as in the TODO table): 0.2.0 in the registry as test entry 12-28; open: board test of 0.2.0, Tetris does not start

**Released, 2026-12-28 (Alex, translated: "put the Exelvision core into the registry with test and he shall test it? The same with the Lynx core please"):** public repository `trx64-mc/lynx`, release `lynx-v0.2.0`, SDK 0.9.0, for XC7A50T (WNS 0.201 ns) and XC7A100T (WNS 0.126 ns), in the registry with `listed = "test"`. The machine's logic is that of 0.1.0. Not on a board yet: 0.2.0 itself, and any XC7A100T build.

**Board, 2026-12-25 (Alex, Board Test page):** first build: Roadblasters and the diagnostic cartridge start with sound, Tetris does not, no input could be set; the second build of the evening: PASS.

---

## §1 The problem

- **Who:** a person with Lynx games and a C64 Ultimate, and we: the kit (T334, #458) has made one core so far (Exelvision, T353); a second one of another
  kind shows whether it holds.
- **Today:** the only FPGA core is `MiSTer-devel/AtariLynx_MiSTer` (VHDL, by Robert Peip, LICENSE file: GPL version 2), for MiSTer's frame and an SDRAM module.

Parts: **P1** licence. **P2** the machine: 65SC02, Suzy (sprites, maths), Mikey (timers, sound, display DMA), 64 KB RAM. **P3** memory: where RAM and
cartridge live. **P4** picture: 160 x 102, 4096 colours, the machine's own rate of about 50 to 79 Hz against the fixed rate of the screen, rotation by 90 and 270
degrees. **P5** sound. **P6** input: pad, joystick, keyboard, with rotation. **P7** media: `.lnx`, `.lyx`, `.o`; EEPROM saves. **P8** the person supplies the boot ROM (512
bytes). **P9** app and delivery. **P10** what the kit lacked.

## §2 Scenarios

| # | Part | Scenario | Proof |
|---|---|---|---|
| S1 | P8 | Without the boot ROM the menu names the missing file, its size and checksum; a wrong file is refused. | app test, emulator |
| S2 | P2 | The boot ROM runs and a program of our own shows a picture of known content. | simulation: the frame against a reference |
| S3 | P2, P7 | A free homebrew cartridge starts; a second one after the first. | simulation, board |
| S4 | P4 | HDMI and A/V port show the whole picture in the right proportion at 50 and 60 Hz, without a torn picture. | simulation of the frame writer, board |
| S5 | P4, P6 | Rotated games: the picture turns, and the directions of the pad turn with it. | simulation, emulator, board |
| S6 | P5 | All four voices are heard at the right pitch. | simulation: samples against the source core's, board |
| S7 | P6 | USB pad, both joystick ports and keyboard reach every Lynx button (A, B, Option 1, Option 2, Pause). | app test, simulation, board |
| S8 | P7 | A game that saves in its EEPROM finds the data again after a power cycle; a build that does not write the file fails the test. | app test with negative control, board |
| S9 | P3 | Fits on the XC7A50T with WNS >= 0; the report names LUT, block RAM, DSP. | Vivado |
| S10 | P9 | Starts from the host's menu with its logo and returns; network drives show in the library. | emulator, board |
| S11 | P1 | Every file has its origin and licence in PROVENANCE and NOTICE; no ROM and no game in the repository, the `.cor` or a release. | lint |
| S12 | P10 | Every place where the kit or the command-line tool did not help is written down, with what would have helped. | the list |

## §3 Decision

- **D1 Source:** the machine's VHDL files of the MiSTer core at a named commit; MiSTer's frame, its SDRAM controller, the overlay, cheats, rewind and savestate user interface stay out. The first
  version has no savestates and no rewind (proposed, for Alex to confirm before a release).
- **D2 Licence (Alex, 2026-12-25, translated):** "As with all provenance: as long as it is an open source licence such as MIT, GPL 2, GPL 3, GPL, CERN, we release, and gladly take it
  offline again when the author writes to us." So the licence does not hold the release. PROVENANCE and NOTICE name origin, commit, authors and licence. Found: LICENSE is the text
  of GPL version 2, the machine's VHDL files have no header, the project's top file says "version 2 or (at your option) any later version".
- **D3** 50T first; the build for the 100T follows the way of T53 (P5).

## §4 Out

Savestates and rewind (D1), ComLynx over the network, the MiSTer menu.

## §5 Build notes

(none yet)
