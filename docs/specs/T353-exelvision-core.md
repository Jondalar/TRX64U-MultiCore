# T353 — The Exelvision EXL 100 and the Exeltel run as a core on the C64 Ultimate, from the person's own ROMs, with keyboard, joysticks, cartridge, tape, disk and Exelmemoire

**Status:** IN PROGRESS (2026-12-24, Alex: "You can have an agent start Exelvision in a repo already, then Elrondo can test it", translated). Own releases, not tied to one of MultiCore.
**Repo:** its own repository `trx64-mc/exelvision` (core `exelvision`, made with `trx64mc-cli init`); this repository only holds the registry row and, for 0.3.8, the release entry.
**Number:** T353.
**Origin:** issue #376 (Elrondo46, "Someone can add this? (Exelvision)", links https://github.com/shaeon/EXL100_MiSTer); Alex, 2026-12-22 (translated): "Send an agent for the research. If it is feasible - spec, and plan it for 0.3.8."
**Depends on:** the SDK/foundation kit in use for 0.3.7 (T334/T342: `trx64mc-cli init`, blocks pin); the author's licence (GPL-3.0-or-later, read; see §3 D1). Nothing else.
**Milestone:** M3 (a showcase core; state experimental in the registry). Planned for 0.3.8 (label of #376); the core has its own releases, independent of the host.

---

## §1 The problem

- **Who:** a person with an EXL 100 (or Exeltel / Amper Exeltel-VX) software collection, ROM dumps and a C64 Ultimate / U64 Elite II.
- **What they want:** switch the board into the French machine and use it: Exelbasic, cartridges, `.k7` tapes, `.fd` disks, the Exelmemoire, joysticks, speech; on the C64 keyboard or a USB keyboard.
- **Today:** nothing. The only FPGA core of the machine is shaeon/exl100 (Verilog, GPL-3, first commit 2026-11-06) for MiST-family boards and its MiSTer wrapper; it is written against Intel parts and the MiST/MiSTer frame (SDRAM, `user_io`/`hps_io`, PS/2, SD block protocol, PLL) and has no host for our board.
- **Why it matters:** the owner wants the platform to carry the C= and 8-bit machines people ask for; this one needs no new chip, only a port.

Parts (MECE):

- **P1 The machine:** both TMS7000 CPUs with their internal ROMs, mailbox, TAL004 decode, 2 KB SRAM, TMS3556 with 32 KB VRAM, TMS5220 speech.
- **P2 Clock and memory:** the core's clocks (dot 7.25 MHz, CPU state clock 2.4576 MHz) and where each memory lives (BRAM or DDR2), within the area left by the host.
- **P3 Picture:** TMS3556 output into the frame buffer; HDMI and the A/V port at 50 Hz.
- **P4 Sound:** speech and the cassette line.
- **P5 Input:** keyboard (infrared protocol of the original, kept) from the C64 keyboard and from USB (AZERTY), two joysticks.
- **P6 Media:** cartridge, `.k7` tape (play and save), EXL135 disk (`.fd`), Exelmemoire battery RAM with its file.
- **P7 The Exeltel / Amper:** TMS7040/7042, paged 64 KB system ROM, speech ROM, internal modem as a data link.
- **P8 ROMs and rights:** the person supplies every ROM; nothing third-party in repository, `.cor` or release; the author's files come with their notices.
- **P9 App and delivery:** menu TOML, settings, logo, `.cor`, registry, documentation.

## §2 Scenarios — what proves it is solved

| # | Solves | Scenario | Test (bench / board step) | Where it runs |
|---|---|---|---|---|
| S1 | P1 | Given the 7020 and 7041 ROMs only, no cartridge: after reset the logo and start-up tune appear; the machine does not start without either ROM and the menu names the missing file. | Verilator bench of the machine alone with the real ROMs (the source core's `test/tb_sistema.sv` is the pattern; ROMs from the private overlay); board step with photo | bench: private overlay, by hand; board |
| S2 | P1, P6 | Given the Exelbasic cartridge: `PRINT 2+2` answers `4`; a 10-line program runs; screen editing (LVDP path) works. | bench `tb_sistema` types the line and compares the VRAM dump; board | as S1 |
| S3 | P6 | Cartridge images of 8 KB, 16 KB, 32256 and 32768 bytes load and start (MAME softlist `exl100`: 193 lines, sizes 8192/16384/32256/32768). | board with one image of each size | board |
| S4 | P3 | The picture is 384 x 288 (borders and 320 x 250 display), 8 colours, 50 Hz, text, bitmap and mixed mode, on HDMI and on the A/V port; the A/V port on Auto counts 288 or more lines. | bench: frame writer output against the VRAM-derived reference frame; board photo | bench; board |
| S5 | P4 | Start-up tune and `CALL SAY` are heard; the cassette line is heard while a tape loads and can be switched off. | bench: audio sample file against the source core's speech test (`test/tb_vsp.sv` pattern); board | bench; board |
| S6 | P5 | Every one of the 61 keys of the EXL keyboard channels (0-61) is typed from a USB AZERTY keyboard by label and from the C64 keyboard by the table in the menu; shift/CTL/FCT/LOCK sequences (one key at a time, the original rule) work. | host test of the key tables in `app/tests` (every channel reachable, no channel twice); bench: key event to the IR frame to the 7041 channel; board | `ci/lint.sh core:exelvision`; bench; board |
| S7 | P5 | Joystick in port 1 and port 2 move and fire in a game; the person chooses which port is the orange and which the white one. | bench: pad word to the MC14497 channel; board with a game | bench; board |
| S8 | P6 | `LOAD "1.NAME"` loads a `.k7` and `RUN` starts it (the source core does this). | bench with a `.k7` from the private overlay; board | bench; board |
| S9 | P6 | `SAVE "1.NAME"` writes a `.k7` file that loads again, and a file made by the original `.k7` rules (255 x `55`, `70`, 9-byte header). This is new work: the source core has no save. | bench: save then load, byte compare; board | bench; board |
| S10 | P6 | EXL135 on: the disk unit boots from a `.fd` of 655,360 bytes (80 tracks x 2 sides x 16 sectors x 256); a file is written and read back after reset; the changed image is written back. | bench with a `.fd` (private); board | bench; board |
| S11 | P6 | Exelmemoire 16 KB: a program is saved in it, the person leaves the core and returns, power-cycles the board by hand; the program is still there. The file is the one the menu names. | board by hand; **negative control**: a build that does not write the file fails the step (persistence rule, T174 D5.4) | board; bench with control |
| S12 | P7 | Machine Exeltel/Amper with the Exelmemoire connected: the system ROM boots to the menu (CONEXION, IBERTEX, TELETEL, PRESTEL, ASCII, CONTESTADOR, FUNCIONES), keys work, speech from the speech ROM works. Without the Exelmemoire the Amper stops with its own message (a fact of the machine). | bench `+EXELTEL=1` pattern; board | bench; board |
| S13 | P7 | The modem link: bytes sent by the machine appear on the link and bytes put on the link reach the machine's ACIA; carrier follows the menu choice. (What it reaches: D14, S17.) | bench `tb_modem.v` pattern; board with a loop-back | bench; board |
| S14 | P2 | Area: the core stage report names LUT, BRAM tiles, DSP and WNS; the budget is the device minus the host (12,090 LUT, 24 of 75 tiles, T284 run 50571363738) and the core must route with WNS >= 0 in its own bitstream run. | Vivado report line of the core's bitstream job | CI `bitstream` |
| S15 | P8 | The `.cor`, the release and the repository hold no ROM, no image, no `.k7`; a missing ROM is named by file name in the menu, a ROM with a wrong size or SHA-1 is refused with the expected SHA-1. | `tools/check_public_tree.py`, host test of the ROM list | lint |
| S16 | P9 | The core appears in the host menu with its logo, its settings (machine, keyboard, joystick ports, tape, disk, Exelmemoire, speech, tape sound), starts from F5-installed `.cor`, returns to the host menu. | `ue2emu` pictures with the `ux-review` skill; board | emulator; board |
| S17 | P7 | The Exeltel goes online over the board's network (D14): the person enters a server in the menu, chooses TELETEL in the machine, the page of the server appears and the keyboard answers it. No network, no such server or a dropped line: the machine loses the carrier and the menu says why, nothing hangs. | test server of our own on the bench network (a Videotex page, echo of keys), emulator with network; board with a public service | emulator; board |
| S18 | P5 | A USB mouse moves the pointer in a program made for the Exelmouse, both buttons work | bench against the source core's mouse test; board | bench; board |
| S19 | P6 | Exeltel with the 64 KB Exelmemoire: the machine recognises 64 KB, files in every part survive a power cycle, the 16 KB card works as before; **negative control** as S11 | bench; board | bench; board |

Rules as in the template: negative control only for S11 and S10's write-back of the image.

## §3 Decision

- **D1 Take the author's machine, not MAME's.** `rtl/` of shaeon/exl100 (read 2026-12-22, main `986a5405`; the MiSTer repository only wraps it as a submodule): `exl100.v`, `tms7000.v`, `tms3556.v`, `exl_ir_tx.v`, `exl135.v`, `fdc1772.v`, `floppy.v`, `exl_k7.v`, `exl_vsm.v`, `exl_modem.v`, `TMS5220.vhd`. Licence: the repository is GPL-3.0-or-later (README "License", LICENSE); `fdc1772`/`floppy` (Till Harbaum, gyurco) and `TMS5220.vhd` (d18c7db) carry GPL-3 notices in their headers; the rest has no per-file header and rests on the repository's licence. We take the files into `trx64-mc/exelvision` with `PROVENANCE.md` rows and the author's notice. Not taken: `exl100_top.sv`, `exl_mem.v`, `exl_sdram.v`, `common/` (MiST modules), `exl_ps2.v` (rewritten, D5), `exl_memoire_sd.v` (SD block protocol, rewritten, D7), and **every ROM and `.hex` in `sd/` and `roms/`** (third-party ROMs the author committed).
- **D2 MAME is the reference for behaviour, not a source.** `src/mame/ti/exelv.cpp` (GPL-2.0+; chips BSD-3-Clause) marks both machines `MACHINE_NOT_WORKING`; the VDP is "guesswork" by its own comment, the Exeltel does not boot, no disk, no Exelmemoire. Used for: ROM names and SHA-1 (D8), the mailbox protocol, the software list. Nothing is copied.
- **D3 Clock.** One core clock of 29.0 MHz from a `PLLE2_BASE` on `cpu_clk` (100 MHz x 29 / 2 = 1450 MHz VCO, /50), reset and lock as the core guide demands; `cen_pix` 7.25 MHz and `cen_cpu` 2.4576 MHz from the source core's accumulators (`CLK_HZ` is a parameter). Replaces Intel `altpll` (`rtl/pll.v`).
- **D4 Memory.** In BRAM: VRAM 32 KB, SRAM 2 KB, CPU ROMs (2+4 KB, Exeltel 4+4 KB), cartridge window 32 KB, Exelmemoire RAM 16 KB and CROS 8 KB. In DDR2 through `c_*`/`e_*`: the `.k7` (128 KB), the Exeltel system ROM (64 KB, paged) and speech ROM (16 KB), the EXL135 RAM and disk image. The CPU reads a cartridge byte each 406 ns state cycle: the cartridge stays in BRAM; reads from DDR2 use the source core's SDRAM idea (CPU held only when the data is not ready), checked by S12 on the board. The source `(* ramstyle = "no_rw_check" *)` becomes the Xilinx attribute; `$readmemh` initial blocks go (ROMs arrive by the app's aperture).
- **D5 Keyboard.** The virtual MC14497 (`exl_ir_tx.v`) and the 7041's own firmware stay: the machine keeps decoding infrared frames. The input becomes a 6-bit channel written by the app from `rawkeys` (USB, layout AZERTY by label, and a second by position) and from the C64 matrix by a table in the TOML; modifier sequencing (modifier sent as its own key about 100 ms before the key) is taken from `exl_ps2.v`'s logic into the app or a small gateware block.
- **D6 Joysticks.** `c64_joy1/2` and the pad words to the two MC14497 channels (orange on INT1 28.4 kHz, white on INT3 20 kHz, as the source core); the menu chooses the port per colour; fire = channel 6 (space) as the source core does; the 12-key pad of the original joystick is on USB/pad buttons as the app allows.
- **D7 Media.** The app reads files. Cartridge: into the 32 KB aperture. `.k7`: into the DDR2 window; save: the core records pulses into DDR2 and the app writes the `.k7` (new, the CPC's `tape_pulses.cc` is the comparable code). `.fd`: through `window_media` like the CPC's disk (the WD1770 block interface of `fdc1772`/`exl135` is replaced by the DDR2 window; the CPC's `cpc_fdc.v` is the pattern). Exelmemoire: a RAM window the app saves to the person's file when it changes (CMOS-style, as the source's block-dirty idea).
- **D8 ROMs the person supplies,** under MAME's file names (the app also accepts the names of the TOSEC/DCexel files the source core lists): `exl100in.bin` (2,048 bytes, SHA-1 `98a07297dcdacef41c793c197b6496dac1e8e744`), `exl100_7041.bin` (4,096, `b71d545664a974d8ad39bdf600c5b9884c3efab6`) — both are needed, the machine does not start without them; for the Exeltel `exeltel_7040.bin` (4,096, `442a852eb68ef78974733d169084752a131de23d`), `exeltel14.bin` (65,536, `2cb4c784fba3aec52770999bb99a9a303269bf89`) or `amper.bin` (65,536, `3bff16542f8ac55b9841084ea38034132459facb`), `cm62312.bin` (16,384, `03863087a071b8f22d36a52d18243f1c33e17ff7`, optional speech ROM); optional: the Exelbasic cartridge (32,256), `exeldisk` boot ROM (8 KB, DCexel) and the Exelmemoire CROS (8 KB, DCexel). The Exeltel's 7042 has never been dumped: see D13.
- **D9 Picture.** TMS3556 `r,g,b` (1 bit each, 8 colours) and its blanking into a frame writer after `example_pixw.v`/`cpc_pixw.v`: 384 x 288 RGB565, rows 768 bytes (a multiple of 16), buffers below 0x02000000, `latest`/`seq` after the last line; fixed raster on `pix_color`/`pix_x`/`pix_y` with 312 lines. 50 Hz only (the TMS3556 module has no 525-line mode, `tms3556.v` header "no implementado").
- **D10 Sound.** `voz` (TMS5220, 14 bit, 8 kHz speech) and the 1-bit cassette line summed as the source core does (`audio_mix`), taken on `audio_sample_en` into `audio_l/r`.
- **D11 App.** Settings by TOML (`desc.toml`, `gateware.toml`, `sdk.toml`); no per-core C beyond the core's own library in its own repository; logo `icon.rgb565`; ROM folder and file names as D8; documentation in engineering-manual style.
- **D12 Vendoring and the author.** The files are a copy with provenance (fork owns its tree). Findings that we fix in the machine (the open pull request shaeon/exl100 #1, TMS3556 read pointer, "Musical A hangs") go to him as pull requests from our side, and he hears about the port when it starts (Alex, 2026-12-22: "yes, of course").

- **D13 EXL 100 and Exeltel together** (Alex, 2026-12-22: "1."), with the 7042 ROM rebuilt from the person's own 7041 ROM as the source core does it (`tools/hacer_7042.py`). The app makes it when the Exeltel is chosen; the menu says
  that this ROM is a reconstruction. Nobody has to run a tool.
- **D14 The modem reaches the network** (Alex, 2026-12-22: "2, over the board as well, so the Exeltel gets out"). The machine's serial side of the modem (TACH06, ACIA) is bridged by the core application to a TCP connection of the
  board. Address and port are set in the menu, with a short list of services to choose from. Before it is built: which Videotex and Minitel services answer today, over plain TCP, telnet or WebSocket, and what the SDK's network
  service offers an application (an outgoing connection that stays open while the machine runs).
- **D15 Exelmouse and the 64 KB Exelmemoire are in** (Alex, 2026-12-22: "Mouse in, memory card in, printer out"). The source core has the mouse; it is fed from a USB mouse. The 64 KB card exists in no emulator and no core:
  first its mapping and bank switching have to be found (documents of the maker, photos of the board, the Exeltel's own system ROM, which addresses it). When the facts are not to be had, that is reported and decided, not guessed.

## §4 Out

Nothing is out silently. Items the source core does not have and this spec leaves out only after the owner's answer:

- The serial printer and the Exeldrums (Alex, 2026-12-22: "printer out").
- The analogue side of the modem and real dialling: the network takes their place (D14).
- 60 Hz output: the machine is 50 Hz.
- A Spanish speech ROM for the Amper (never dumped): it speaks French from `cm62312.bin`.

## §5 Decisions taken while building

- **2026-12-27, first board test of 0.1.0 (Elrondo46, told by Alex): the core cannot be used from its input.** Reproduced in simulation with the real ROMs: a key with SHIFT was sent only when
  it was held longer than the 100 ms the SHIFT went out, and the SHIFT then stuck to the next key. The benches had checked the key path only against our own tables.
- **D16 (Claude) Every press is sent whole:** `exelvision_kbd.v` finds the press (table and modifiers are read when the key goes down), `exelvision_keys.v` sends the modifier and its release, then
  the key and its release, from a queue of eight. A modifier alone is sent when it is let go without a key.
- **D17 (Claude) SHIFT + digit on the C64 keyboard types what the C64's key says** (`"` on 2), like the other punctuation. The EXL's own signs of these keys: tap SHIFT, then the digit.
  e-grave and a-grave were missing in the table.
- **S6:** `sim/type/run.sh` types on both keyboards against the person's ROMs and reads what the 7041 hands to the 7020: ALL PASS 12-27 (short, overlapping and long presses).
- **0.1.1 built 12-28** (trx64-mc/exelvision f9240e8a, run 52197721949, bitstreams of run 52195207935): WNS 0.232 ns on the XC7A50T (72.9 % LUT), 0.433 ns on the XC7A100T (37.5 %). Test package for
  Elrondo46 handed to Alex. Not on a board yet.
- **0.1.2 built 12-28** (branch `del-and-sound`, 71e92a21, run 52299758978; merged and released 12-28 as `exelvision-v0.1.2`, in the registry as a `test` entry for both FPGA parts, Alex, translated: "put the Exelvision core into the registry with test"), after the tester's "Del key is not ok" and "Sound is low volume and not exact" (#376). WNS 0.351 ns (XC7A50T), 0.226 ns (XC7A100T).
  The EXL's DEL takes the character under the cursor: INST/DEL and USB Backspace now send cursor left, then DEL; SHIFT + INST/DEL and USB Delete stay the EXL's DEL. The start-up tune is the speech chip's, mixed at an eighth of
  full scale at most: now ten times instead of twice (tune +14 dB), a CIC filter in front of the 48 kHz rate. Simulated; open: board, and what "not exact" is compared with. Package `exelvision-test-0.1.2.zip`.
- **0.1.3 (proposed 12-28, waits for Alex):** the app of 0.1.2 has no row for the disk unit, the mouse and the Exeltel (bits 2, 3 and 0 of `cfg.flags0`), so S10, S12 and S18 cannot pass with it.
- **D18 (Alex, 12-27, translated: "Yes please")** the public repository `trx64-mc/exelvision`, built on Hetzner. Version 0.1.1, SDK 0.9.0, both FPGA parts, no pre-release from a push.

---
## Feasible, with one condition (research 2026-12-22)

- The EXL 100 is feasible. shaeon/exl100 is a whole machine under GPL-3.0-or-later; its own CI reports 14,823 to 16,357 logic elements on Cyclone IV. Estimated here: 22,000 to 25,000 of 32,600 LUT with the host, 42 to 50 of 75 block RAM tiles
  when the large memories go into the DDR2. Not measured in Vivado.
- The condition: the person needs the two ROMs inside the CPUs (7020 and 7041) from their own source; without them nothing starts.
- The Exeltel is a reconstruction: the ROM of its second CPU (7042) was never dumped, and nobody can say how close the patched one is.
- Risks: the core is six weeks old, by one author, and its video chip is not finished (one open fix, "Musical A hangs"); MAME calls its own driver not working, so there is no good reference.

## Open (Alex, one at a time)

Nothing at the moment.

Settled by the rules we have: tape save is built (a feature is complete); the state stays experimental until a person with real software has tested; ROM files are accepted under MAME's names and the names the source core lists;
writing back a disk image counts as persistence and gets its negative control.
