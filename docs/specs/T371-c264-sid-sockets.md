# T371 — The C264 core plays the real SIDs in the board's two sockets

**Status:** RELEASED with C264 0.7.0 (2026-12-31, in the registry, #543 closed); open: UX review of the new row, the mode read from the chip, the 100T and the Teensy SIDKick. BUILT for 0.7.0 of the C264 core (2026-12-30): the fault of 0.6.0 is found and repaired (§9), the SIDKick pico is recognised on the board (F2). Open: F3, a tune through the chip, with Alex (S13); §10, the SIDKick's mode, decided 2026-12-31. Ticket #543.
**Repo:** trx64-mc/c264, branch `sid-sockets` (from `28a1f24` of `reseed-sid`, `ac66358` and `72968ce` merged), commits `7b0b2f0` to the head. Nothing in TRX64U-MultiCore.
**Number:** T371.
**Origin:** Alex, 2026-12-26 (translated): the sockets go into 0.6.0, "it works great in trx64u, so it can be copied from there"; as on a real C64: choose, detect the right SID, in the socket and so on.
**Depends on:** T369 (the SID card), SDK 0.8.3 (`api->board->sid_socket`, api.md 4.16.7).

---

## §1 The problem

- P1 The card is played by the emulated reDIP:SID only; the board's sockets are tied off in `layer2_c264.v`.
- P2 The chip has to be found, and its supply set, without ever giving an 8580 12 V.
- P3 A chip needs its own bus cycle and clock; the Plus/4's data phase is 282 ns in double clock, a SID needs about 500 ns.
- P4 The chip's sound comes back through the codec's ADC, not as samples of the core.
- P5 The parts have to fit the C128 and the SuperCPU core later without a change.

## §2 Scenarios

| # | Solves | Scenario | Proof |
|---|---|---|---|
| S1 | P3 | A program's write reaches the chosen chip in one cycle of `slot_port.v`'s schedule: select after the address, never outside PHI2, no two drivers on D | bench of `sid_sockets` with a chip model |
| S2 | P3 | A read returns the chip's byte in the same CPU access, in single and double clock; two accesses in consecutive CPU cycles (INC) both arrive | bench of the whole core |
| S3 | P3 | SID clock Plus/4 / C64, PAL / NTSC: 886.7, 985.2, 894.9, 1022.7 kHz at the socket | bench |
| S4 | P1 | Each address setting reaches the socket; stereo: the second SID at `$FE80` or `$D420`, in socket 2 or in the dual chip of socket 1 | bench |
| S5 | P2 | Models of a 6581, an 8580, a SIDKick pico and an empty socket are named right, in either socket | bench of the sequencer, unit test |
| S6 | P2 | Safety: 12 V comes from type 6581 alone; at start, with an unfinished sequence, a refused supply, no chip, an unknown type, a chip not chosen: off | unit test of its own, every failure path |
| S7 | P2 | A 6581 that was not there at the last start: the row goes to Off, a notice asks for a look | unit test |
| S8 | P4 | The ADC's words are mixed bit exact with the gains, saturate, are 0 in the pause and without a socket | bench |
| S9 | P1 | Reset and switching silence the chip; the pause parks PHI2 | bench |
| S10 | P1 | Settings of 0.5.0 and of the card (Off, 6581, 8580) keep their meaning; the emulated card is as before | the T369 bench, unit `c264` |
| S11 | P1 | F5 Audio: what is in the sockets, what plays, a reason where nothing plays | goldens, pictures at 480p and 720p |
| S12 | P5 | Fits: LUT, block RAM, WNS | pipeline |
| S13 | all | A board with a SIDKick pico in socket 1 and its adapter in socket 2 | board |

## §3 Decision

- **D1 A bus of its own** (`cores/common/sid_sockets/sid_sockets.v`), not cycles of the machine. The cycle is `slot_port.v`'s (PHI2 port ticks 2-17, address and R/W 2-18, select 3-17, read OE 3-17 with the
  sample at tick 15, write data 3-18, the direction turns only with OE off). PHI2 comes from an accumulator, so its rate is free.
- **D2 The machine waits for a read.** The TED clock enable rests until the chip has answered (at most about three SID cycles); the picture goes through a frame buffer and does not break. Writes are
  posted; a third access waits for a place.
- **D3 SID clock** means for a chip what it means for the emulated SID: 886.7 or 985.2 kHz (PAL), 894.9 or 1022.7 kHz (NTSC), all within what a C64 gives a 6581 / 8580. In the pause PHI2 rests low (T37 Q6).
- **D4 The detection** is trx64u's, over a sequencer that runs up to 16 accesses in consecutive SID cycles. It runs once per start of the application, before the machine, and touches no RAM.
- **D5 The safety order** is §3.1.
- **D6 The rows:** SID card gets Socket 1, Socket 2, Sockets 1 and 2 (stereo) behind the three old values; new: Stereo addresses (in the place of SID address while two SIDs play: one address row at a time, the one that counts), Socket volume (only with a socket). DigiBlaster shows
  "Not with a SID in a socket": the DAC goes to the emulated SID's EXT IN, which a socket does not have. Three state rows name both chips and what plays.
- **D7 Stereo:** the first SID is at `$FD40` (and `$D400` when the SID address has it), the second at `$FE80` or, writes only, `$D420`. The second is socket 2's chip, or the second SID of a dual chip in socket 1
  (FPGASID, ARM2SID, SIDKick) through SLOT_SID_ADDR, when socket 2 is empty.
- **D8 Level:** default 0 dB as in trx64u. With one chip both ADC channels go to both sides, because no measurement says which channel belongs to which socket (T37: open); a SIDKick pico with its adapter drives
  both and is 6 dB louder. Stereo uses trx64u's defaults Left 3 / Right 3, but the louder side is the one the name says: in trx64u and
  the firmware socket 1's "Left 3" was measured louder on the right (T37: L 298, R 895). The TED is halved as with the emulated card.

### §3.1 The safety order

1. Before any code of the core: the application's start writes `$00` to the expander (`u64ii_init.cc:128`), and the port lock of `top.v` holds the port's RESET low. This is true at power on, at a core change and
   after every reset of the application's CPU.
2. First use of the SID rows, machine not started: enables 0, both supplies off through `sid_socket`. Refused three times: no detection, both types None.
3. Port lock released, detection mode on, 100 ms for the replacement chips to start, the chips read with the supplies off (as trx64u: `u64cfg.cc:1306` detects before it writes
   a supply; the firmware the same, `u64_config.cc:859`). A 6581 is asked a second time, all probes (`confirm_6581`); two different answers give None. trx64u asks once.
4. A sequence that does not end: both types None, lock set again, nothing is ever supplied in this start.
5. Types compared with the stored ones. A new 6581 in a chosen socket sets the row to Off (`sid_type_change`, `sid_decide.h:32`). The types are stored after that write
   (`sid_sockets_use`), so a stop between the two writes asks again at the next start; trx64u stores them before.
   A start that did not read the stored settings ("Boot safe graphics mode", RESTORE held) keeps nothing about the chips: every 6581 is new to it, no type is stored in the whole run
   (`sid_sockets_start(keep)`), and a row it takes back is Off for this run only (`override_value`). The next normal start asks again.
6. A chosen socket: enable off for sockets that leave, supply (6581: 12 V, shunt on, 470 pF; 8580: 9 V, shunt off, 22 nF; others: 9 V), then the enable. Refused: not enabled, and the supply counts as unknown, so the next use writes it again.
7. An unchosen socket, None, an unknown type: supply off (`write_sid_sockets` of trx64u supplies an enabled empty socket with 9 V; here it stays off).

### §3.2 What the safety does not cover

- The base throws the I2C result away (`libboard.cc` `sid_i2c_write`, `libsvc.cc` `sid_socket`: 0 also when the expander did not acknowledge). A lost write is not seen. It cannot
  bring 12 V to another chip: a socket's nibble is 11 only after its chip was a 6581 in this start. A lost "off" leaves the supply the same chip had. trx64u has the same gap.
- A chip changed while the board is on. The README says not to.
- No real 6581 and no real 8580 was ever in this board with trx64u or this core (T37: no chip there; measured are the SIDKick pico's version bytes, detection and sound). The 6581 / 8580
  test is the published 6502 routine (`STA $D412`, `LDA $D41B`: four cycles, 1 on a 6581, 0 on an 8580), also quoted in the firmware's `u64_config.cc`. An 8580 read one cycle late
  looks like a 6581, so the sequencer's cycle count is what the safety hangs on; the bench counts it at the pins (4 and 9).
- T37 never read the expander back (M8 open): that 00 / 10 / 11 are off / 9 V / 12 V is the firmware's code, not our measurement.

## §4 Out (decided 2026-12-26; the chips' own pages, SIDKick FM and the DigiBlaster with a socket are named in the README as not supported)

- The setting pages of FPGASID, SwinSID, ARMSID, PDsid and SIDKick (trx64u has one per chip). The chips keep what they hold.
- Shunt and capacitors as rows of their own: they follow the detected chip.
- The DigiBlaster with a chip in a socket.
- A detection on request: it runs at the start only, as in trx64u.
- trx64u's rows per socket: a volume, a pan and a free address for each, the split bit A5 to A9. Here one volume, fixed sides, the addresses a Plus/4 card uses.
- trx64u switches a new 8580 or replacement chip on by itself; here SID card stays where the person left it.
- trx64u's notice for every changed chip; here for a new 6581 in a chosen socket.
- FM through the SIDKick's adapter (`$DF40` on the C64).

## §5 Decisions taken while building

- SDK 0.8 has no call for the port lock (`hw_release_expansion_port` went with T284, api.md 6.17.5.2), but the C264's `top.v` still has the lock. The core's TOML A names the register itself (block `port_lock`, `0x10060621`).
- The stored types use one key, `Pad SID sockets`: a key of the settings' extras has at most 23 characters (`svc_settings.h`).
- Area, estimated and not synthesized: about 450-500 LUT, 400 registers, 1 DSP, no block RAM.

## §6 State after the third round (builder, 2026-12-26, content of `7233c8d`, goldens `b707593`)

| What | Result |
|---|---|
| `c264_sidsock` | green, 2618600 checks, 0 failed; new: the fallback start and RESTORE held, each followed by a normal start that asks; the address rows against the decoder's registers |
| All other units of the group `c264`, the render build | green (18 test programs) |
| Goldens | written: `menu_c264.txt` (F5 Audio only), `keywalk_c264.txt` (F5/audio and F5/input), `ids_c264.txt` unchanged. The hashes of F5/input move because its probe keys go on to the Audio tab and the walk keeps one settings object: the rows of Input are the same in the menu golden (by reading, no probe list was compared) |
| `ci/lint.sh tree`, `ci/lint.sh core:c264` | green, the second with the new goldens |
| `tb_sid_sockets` (new: the split line on reads), `tb_sid_sock_audio`, `tb_c264_glue` | green |
| `tb_c264_sock` | green; the dual chip's second SID at `$FE80` reads `$26`, the first `$25`. The red of round 2 was the chip model: `p_sid_a` comes from the access's `req_a` for reads and writes alike |
| `tb_c264_sid` (with the merged repairs of `reseed-sid`, `ac66358`) | 57 checks good, 1 RED, known: the round ran with the old detection check, which wanted a value other than 0. After resets of six lengths OSC3 read `$01` (6581) and `$00` (8580) in either clock, the same after every one. The corrected check (`72968ce`) is merged and has NOT run |
| Implicit nets (Verilator) | none; the missing pins are outputs the benches leave open |
| ue2emu | the pictures of round 2; not made again. Changed since: with fewer than two SIDs playing, "Stereo addresses" is not listed. The row itself was never in a picture (the emulator has no chips) |
| Area, block RAM, WNS (S12), board (S13) | open: pipeline, board |


## Independent review (2026-12-26, on 459c433)

Verdict: safe for the board with the SIDKick pico; safe by reading for a real 6581 or 8580, pin 28 to be measured once before the first real chip goes in. No blocker.
- D8 corrected: the stereo gains are trx64u's bytes of "Left 3" and "Right 3" (79 to the left gain, 243 to the right one for socket 1). T37, 2026-10-15: heard by Alex, socket 1 with them is on the left, on HDMI and on the headphone jack; only the UDP audio stream is swapped.
- Repaired: PDsid left in its command mode, FPGASID register 28 written back masked with 15, the row for a detection that did not end, README on the address wire for both SIDs of one chip.
- Left as it is: after a settings reset or Discard the stored chip types are gone, so a known 6581 is asked about once more at the next start. This is the safe side; writing them again at once would mark the settings changed after every Discard.

## §7 Board, 2026-12-28: the chip is not found; out of 0.6.0

- **S13 FAIL** (0.6.0-dev+45b6a2e5, SIDKick pico in socket 1, its adapter in socket 2): F5 Audio shows `None (00 00 00 00 00 00)` for both sockets; the SIDKick should answer `53 4B 10 09 03 0F`. The same chip works on this board with TRX64U, TRX64UK and firmware 1.2.1 (Alex).
- **Cause not proven.** Candidates: the sequence does not run and the app reads empty result memory; the port is still locked; the chip is not ready, because both supplies are switched off right before the look and the wait after RESET is 100 ms.
- **D9 (Alex, 2026-12-28, translated): "The emulation with reDIP:SID is super. That is ok for a release as it is. Move the rest into an issue of its own. And we do that in the next C264 round."** Ticket #543. 0.6.0 shows no socket rows and does not touch the sockets; the gateware and the library stay in the tree.

**0.6.0 without the sockets, built (2026-12-28):** c264 branch `no-sockets-060`, 3482412, application only, the bitstreams are those of 45b6a2e. `SID card` is Off, 6581 or 8580; a stored socket value becomes Off without a notice. The application
writes nothing to the sockets' registers (unit test), their supply stays off. Run 52359514658 green. Not checked: the board, a picture of F5 Audio.
For #543: the empty socket 2 should answer an unanswered read with the last byte on the bus, not 00 (inference), so read back control, port lock and busy first, then write and read a pattern on the empty socket.

## §8 The probe, a test build for one board session (2026-12-30)

Alex, 2026-12-30: next for the C264 (#543); the coordinator runs it on the board. Branch `sid-socket-probe` of trx64-mc/c264, application only, on the bitstream of 0.6.0.

- **What it does.** Once per start, before the machine runs, it looks at both sockets: port locked (control); port open 0.1, 0.3, 1 and 3 s after RESET with the supply untouched; the way
  0.6.0-dev looked; the other SID clock; 9 V for 0.1 and 1 s; 9 V off again; slow accesses. It stops early once a chip is found. Each look also reads the request registers back and writes A5/3C to the data lines.
- **Safety.** Off or 9 V, never 12 V; a chip that looks like a 6581 is shown and not played. After the looks everything is as before.
- **Result and next step** (`F5` > `SID test`, row `Result`):

| Result | Means | Next step |
|---|---|---|
| 0 | found at once, or only the old way finds it | take the rows back in as they are, look for what differed on 2026-12-28 |
| 1 | the request does not run or does not end | the sequencer in the gateware |
| 2 | port locked or data lines dead | the lock path in `top.v` |
| 3 | the chip needs time or 9 V, or the old way loses it | the order and the waits in `sid_sockets.cc` |
| 4 | only with the C64's SID clock or slow accesses | the clock at the socket during the look |
| 5 | the lines work, no chip answers | chip select and address wires |
| 6 | the lock opens, every read is as locked | the read path |
| 7 | something answers without a name | the detection's list |

- **Way out.** The branch is not merged. Before a release go: `sid_probe.*`, `sidtest.toml`, `test_sid_probe.cc`, the two hooks in `sid_sockets.*`, the calls in `c264.cc`, the README note, and the
  local repair of the bug report (its place is the SDK, #563).

**Run on the board, 2026-12-30 11:20** (`c264_sidtest.cor`, 0.6.0-sidtest, SIDKick pico in socket 1; started and read over the network): **result 6**. The request runs (busy 5 for one access, 83 for 16),
the registers read back right, RESET is low when locked and high when open. Every byte read is 00: both sockets, all waits, 9 V on and off, both SID clocks, slow accesses, and also the A5/3C
pattern. So neither the chip, its supply nor the waits are the cause; the fault is on the way from the data pins to the application. Cause: §9. The board has the released 0.6.0 again.
`F8` > `Bug report` worked in this build (local repair), which confirms #563.

## 9. The cause of #543 and the repair (2026-12-30)

**Architecture:** PASS (2026-12-30, short form), 3 notes answered below.

**Cause:** the memory for the bytes read (`res_m` in `cores/common/sid_sockets/sid_sockets.v`) is missing in the built bitstream, so the application always reads 00. The Verilog is right and passes
its simulation. Vivado's mapping report lists `res_m_reg` (log of `bit-c264-3f20febbb3388f67`, lines 3081, 3218); the final cell list (3576-3577) has 45 RAM32M and 25 RAM32X1D where the report's memories give
46 and 27: exactly `res_m` is missing. The decoded bitstream agrees: the eight SLOT_DATA pads reach only the machine's read register, no memory. Same count in all five builds with sockets, 50T and 100T.
Why Vivado removes it is not known.

**Repair:** `res_m` from flip-flops, protected from removal, all 16 places started with A5: one value everywhere can never look like a 6581 to the detection, which would bring 12 V. After
`synth_design` in `build_mono.tcl` the build stops unless the 128 `res_m_reg` cells exist, all eight `SLOT_DATA` pins are in the fan-in of their data inputs, their clock enables are no constant and their
outputs reach the register read of `c264_regs.v`; for `seq_m` it is enough that the cells exist. Synthesis alone first, then place and route. The 100T is built from the same script. The repair has its own
branch from `main` of trx64-mc/c264; the probe branch (never merged) takes it in for F2. sdk-foundation has no copy of this block.

| # | Scenario | Proof |
|---|---|---|
| F1 | The memory is in the bitstream and the data pins reach it | the check after synthesis, 50T and 100T; the bench `cores/common/sid_sockets/sim/run.sh` |
| F2 | The probe app of §8 finds the SIDKick pico in socket 1 | the board, read over the network: `53 4B 10 09 03 0F` |
| F3 | The socket rows come back and a tune plays through the SIDKick | the board, with Alex: found and scale pass (2026-12-30); a demo plays with much better digis, but its music sounds chopped (Alex suspects the filter): open |

Open: a second fault may hide behind this one; no byte of a chip has been read by this core yet.

**Built, 2026-12-30** (branch `sid-result-memory`, 7a41c9d): `res_m` is one register of 128 bits with DONT_TOUCH, not an array with a RAM style, because for that form the manuals say how start value and
protection work together. The check in `build_mono.tcl` stops the build for missing cells, a missing way from a pad or to a reader, and a clock enable tied to 0; an enable tied to 1 and an unexpected name of
the reader only warn, as both can be harmless. The probe reads A5 A5 when nothing was stored, 00 is now a real 00. Benches pass; Vivado is running.

**F1 proven, 2026-12-30** (run 52733621212 of trx64-mc/c264, commit 7a41c9d): both Vivado logs say `=== #543: SID sockets: 128 flip-flops res_m_reg, 28 cells seq_m_reg`, no `WARNING: #543`. 50T: all timing constraints met, WNS 0.157 ns,
20,054 LUTs (61.5 %), 72.5 of 75 block RAMs. Next is F2, the test build on the board with this bitstream.

**F2 PASS, 2026-12-30 12:28** (board, started and read over the network, the bitstream of 7a41c9d): result 0. Socket 1 answers `53 4B 10 09 03 0F` in every look (supply untouched, 9 V, supply off, the other SID clock, slow accesses)
and the detection says `SIDKick Pico`, the unchanged one of 0.6.0 too. Socket 2 stays `None`: its bytes are 00. With the lock closed every read is FF. No second fault in the read path. The core's own branch has the socket rows
back and is 0.7.0; the bitstream stays the same. Next is F3 with Alex: does it play?

## §10 The SIDKick's emulation mode (Alex, 2026-12-31, for 0.7.0; changes §4's first line for the SIDKick only)

Alex heard a demo's music sound chopped through the SIDKick pico and missed a setting for its filter; asked whether TRX64U's `Emulation Mode` goes into 0.7.0: "Ja bitte." Whether the mode is
the cause is not known; the row lets a person hear it in the core.

Architect review 2026-12-31: FAIL for the first text (the firmware's bytes are stored by the chip and never applied, and a reset loses them); D9 to D13 below are the corrected ones. The facts about the
chip are read in its public source (github.com/frntc/SIDKick-pico, `Source/SKpico.c`), not measured; the version of the firmware in the chip on the board is not known.

- **D9 One row in F5 Audio, `SIDKick mode`,** after Socket volume, shown only while a SIDKick (pico or Teensy) is in a socket: `As in the chip` (default), `6581`, `8580`, `8580 DigiBoost`. TRX64U's fourth
  value `None` is left out (decided while building, for Alex to see): the pico plays it as an 8580, and SID card has Off. `As in the chip` writes nothing, unless this run wrote another mode before: then
  the byte read at the detection goes back.
- **D10 The bytes:** `$1F`=FF, `$1E`=00, `$1D`=mode (0 to 2), `$1D`=**FE**, 20 ms, `$1F`=FD. FE applies the stored bytes without writing the chip's flash. The firmware and TRX64U leave it out, so by the source their
  setting is stored and not applied; this difference is on purpose. FF (writes the flash) is never written. The mode in the chip is byte 0, read once in the detection, and named in the socket's state row.
- **D11 The machine is kept off the sockets, not held:** `sid_sockets.ctrl` b0 masks its accesses while the sequence runs, about 120 ms; a program's writes to the SID are lost for that time.
- **D12 After the release of RESET, not before the start:** a reset of the machine restarts the chip with the mode of its flash. The mode is written in `c264_release` after `mode_reset(false)`, at every start and reset, and
  on a live change. A volume step writes nothing.
- **D13 The port lock stays open while a SIDKick is in a socket,** SID card Off too: RESET low for 4 s with the clock running makes the pico change its bus timing, 8 s its factory settings, both into its flash
  (its README names it as a feature). The host's menu holds RESET low with the clock running as well (`host/host_pins.v`, T135 D6a): not part of this section, a question for Alex.

| # | Scenario | Proof |
|---|---|---|
| M1 | Each mode is applied; `As in the chip` writes nothing, and writes the old byte back after another mode; no other chip gets these bytes; FF never goes to `$1D` | unit `c264_sidsock` |
| M2 | The machine's accesses do not reach the chip during the sequence | bench of `sid_sockets` (exists: "the machine's accesses are ignored"), unit: `ctrl` |
| M3 | The row is there with a SIDKick and hidden with every other chip and an empty socket; the value survives a restart; the mode is there after start, reset, and Off then on | unit, goldens |
| M4 | The state row names the mode; the log has bytes 0, 8 and 54 to 56 of the chip | unit, board |
| M5 | The same tune with 6581 and 8580 sounds different; then the demo with each mode | board, Alex |

Out: DigiBoost strength, volume and the second SID's type of the SIDKick (the mode is SID 1's only); the pages of the other chips (§4).

**Built 2026-12-31** (branch `sid-result-memory`, 8d580a1 and dbf5993, application only, the bitstream unchanged): units `c264_sidsock` 2889287 checks, `c264` 283, `desc` 189, 0 failed; the golden gained this one row.
M1 to M4 proven in the unit, the log line of M4 not yet seen; M5 is Alex's. Decided while building: a byte 0 of 3 in the chip is named `None` in the state row. Known: after the sequence RESET pulses for about 64 us, too short to
restart the pico by its source; in stereo a second chip gets the pulse too and is silent until the program writes again. Open: UX pictures, the 100T, the Teensy SIDKick (same bytes, not checked in its source by us).
TRX64U has the same gap (no FE); its session was told on 2026-12-31. The host menu's long RESET is T402.

**M5, board, 2026-12-31** (Alex, SIDKick pico in socket 1, translated): "The setting definitely does something. Sounds ok to me too. Let us leave it like that." So `$1D` = `$FE` takes the mode into use on the real chip.
Open: before a mode was chosen the state row named no mode of the chip, so byte 0 read at the start was not 0 to 3; the log line with bytes 54 to 56 was overwritten before it could be read (needed for T402 M0).
