# T384 — The Apple IIe has a Mockingboard: programs find it in slot 4 and play their music on it

**Status:** IN PROGRESS (2026-12-30): built on branch `mockingboard`, bitstreams for both FPGAs green, board test on the 50T passed for S9 and the game of S13 (§17). Not tested, accepted by Alex: the music disk of S13, S11 (mouse). Open: the release 0.7.0 with SDK 0.10.1.
**Architecture:** PASS (2026-12-30), notes answered in §16.
**Repo:** trx64-mc/apple2 (gateware, `desc.toml`, bench); the spec lives in TRX64U-MultiCore. Nothing in the host, the SDK or the shared app.
**Number:** T384 (registry: the table in `TODO.md`).
**Origin:** GitHub #562, wish of FredBezies in #553. T89 Q7 (Alex, 2026-10-13): "the Mockingboard A (slot 4) is phase 2".
**Depends on:** nothing. Release: Apple IIe 0.7.0, for the XC7A50T and the XC7A100T; planned with 0.4.1.
**Milestone:** M3.
**Core read:** `trx64-mc/apple2` at `249ed60` (0.6.0, SDK 0.10.0). Paths without a prefix are below `cores/apple2/`.
**Marks:** *measured* = from a Vivado report or read in code; *estimate* = mine; *comment* = only a comment or README says so.

---

## §1 The problem

An Apple IIe owner starts a game or a music program that supports the Mockingboard and hears only the 1-bit speaker, or the program says
it found no card. In the core `$C400-$C4FF` answers with the floating bus: `pd` has legs for slots 6, 7 and the mouse only (`rtl/trx/a2_core.vhd:376`).

- **P1 Card found:** detection routines must see two 6522 with exact timers in slot 4.
- **P2 Music plays:** timer interrupts drive the player, two AY chips make the sound.
- **P3 Sound out:** two chips, left and right, together with the speaker, without clipping.
- **P4 Control:** the user can take the card out, because its presence changes what programs do.
- **P5 Nothing else breaks:** mouse, hard disk, floppy, reset, Freeze, PAL/NTSC.
- **P6 It fits and may be shipped:** both FPGAs, timing, licences.

## §2 Scenarios and their proof

| # | Part | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | A 6502 program reads T1 (and T2) low twice, 8 cycles apart, at `$C404/$C484/$C408/$C488`: difference 8, for both VIAs | new whole-machine bench `sim/run_mb.sh` |
| S2 | P1 | IFR and T1/T2 around underflow, period N+2, one-shot and free-running, T1 latch 0, IER bit 7 reads 1, latches survive reset | same bench, expected values from the mb-audit tables; board: mb-audit |
| S3 | P2 | T1 free-running with IRQ on: the handler is entered once per period, 1000 times, none lost, none double | same bench (first whole-machine IRQ bench of this core) |
| S4 | P2 | AY registers written and read back through the VIA; an address with a high nibble other than 0 selects nothing | same bench; board: mb-audit |
| S5 | P3 | Chip 1 plays a tone: only left has it, frequency = clock/(16 x TP); chip 2: only right | same bench, from `audio_l/r`; board: mb-audit tone keys |
| S6 | P3 | All six voices at maximum plus speaker toggling: no sample reaches full scale at host volume 128 | same bench |
| S7 | P4 | Card Off: `$C4xx` is the floating bus, no IRQ, audio samples identical to today's build | same bench, compared with the bench without the card |
| S8 | P4 | The menu row changes the card at the next cold start and is kept | menu simulator, then board |
| S9 | P5 | Ctrl-Reset during music: silence, no IRQ pending, machine in BASIC | bench + board |
| S10 | P5 | Freeze during music: silence; after it the music goes on in tempo | bench + board |
| S11 | P5 | Mouse in use while music plays; ProDOS volume in slot 7 loading while music plays | board |
| S12 | P6 | Both parts: WNS >= 0, fully routed, LUT/FF/BRAM/DSP recorded | Vivado report of the pipeline run |
| S13 | P2 | A game and a music disk of the user's own play | board, by a person |

## §3 Which card

**Mockingboard "A" class (the Sound II layout): two 6522, two AY-3-8913, no speech chip, slot 4.** mb-audit's display calls this class "C (or MB-A or Sound-II)";
T89 Q7 named the same card.

| Address | Function |
|---|---|
| `$C400-$C47F` | VIA 1 (A7 = 0), 16 registers, mirrored; its AY = left |
| `$C480-$C4FF` | VIA 2 (A7 = 1); its AY = right |
| `$C0C0-$C0CF` | nothing (the Phasor's mode register lives there) |

Decode by A7 and left/right: read in `rtl/phasor/phasor.sv` of Apple-II_MiSTer (mode MB) and in AppleWin `Mockingboard.cpp`.

Per VIA: port A = AY data bus; PB0 = BC1, PB1 = BDIR, PB2 = AY /RESET (BC2 tied high). `{BDIR,BC1}` 00 idle, 01 read, 10 write, 11 latch address. With DDRB = 0 the
pins float high, so the AY is not in reset. AY clock = the machine's 1 MHz cycle. Both IRQ outputs are ORed onto the Apple IRQ line. The card has no ROM.

**Detection.** The common routine (mb-audit `SF_GetTimerL`, "based on Skyfox's detection code") reads a timer low byte twice, 8 cycles apart, and wants the difference 8.
So the timers must count one per CPU cycle, always, from power-on. mb-audit first looks at IER bit 7, which a real 6522 reads as 1.

**Timer interrupts.** Derived from the mb-audit data table `T6522_10_data` and its instruction timing: after the write of T1CH with N, the read N+1 cycles later sees count 0 and
IFR.T1 = 0; N+2 sees `$FFFF` and IFR.T1 = 1; N+3 sees the reloaded latch. (The *comment* beside that loop says IFR is still 0 at `$FFFF`; the row `$00F5` of
the table contradicts it. The table is the test.)

**Left out (D2):** speech (SSI-263, SC-01), Phasor and Echo+ modes, a second card, a choice of slot. Speech: MiSTer's `ssi263.sv` is 2,162 lines
and needs a ROM; few titles use it. The rest of the design does not block any of these later.

## §4 Slots today

| Slot | Card | Where |
|---|---|---|
| 3 | 80 columns / aux RAM, in the machine | `rtl/src/apple2.vhd:262-267` |
| 5 | AppleMouse | `rtl/trx/a2_core.vhd:514-529` |
| 6 | Disk II | `rtl/trx/a2_core.vhd:449-462` |
| 7 | ProDOS hard disk | `rtl/trx/a2_core.vhd:496-505` |
| 1, 2, **4** | empty | - |

- **I/O select** `$Cn00-$CnFF`: `ioselect(n)`, already off while INTCXROM is on: `apple2.vhd:255-261`. **Device select** `$C080+n0`: `apple2.vhd:250-252`. Both leave the machine for all slots
  (`apple2.vhd:69-70`, `a2_core.vhd:388`); index 4 has no user.
- **Bus cycle end:** `CPU_STEP` (`apple2.vhd:483`), one sys_clk pulse; the hard disk card acts on it (`a2_hdd.vhd:134`).
- **Data to the CPU:** `pd`, `a2_core.vhd:376`.
- **IRQ:** `irq_n_m <= mouse_irq_n`, `a2_core.vhd:377`; one source only. **Reset:** `rst_m`, `a2_core.vhd:344`, high for cold and warm reset.

**Missing for slot 4:** the card; one leg in `pd`; `irq_n_m <= mouse_irq_n and mb_irq_n`; a 1 MHz tick that does not stop when the hard disk card holds the CPU; stereo in `a2_audio`; one register.
The tick: `CPU_STEP` is suppressed by `CPU_WAIT`, so the card builds its own cycle end from `CE_14M` and `PHASE_ZERO` as `apple2.vhd:474-481` does (one flip-flop). Register accesses use
`CPU_STEP`; the wait only happens at a `$C0F0` read, so both agree for every slot 4 access.

**Why slot 4:** the usual slot, free here, and the mouse is in 5. MiSTer offers 4 and 5.

## §5 Building blocks

### 5.1 6522

| Candidate | Licence as read in the file | Language, clocking | Findings from the code |
|---|---|---|---|
| **`vc20_via6522.vhd`** (our VC-20 core; same code family as the 1541's `iecdrv_via6522.vhd`), Gideon Zweijtzer; taken there from https://github.com/MiSTle-Dev/VIC20Nano | "GPL 3.0 - Free to use, distribute and change to your own needs" | VHDL, one clock, enables `rising`/`falling` | count, underflow and IFR timing agree with §3 by reading. **Two deviations:** IER reads bit 7 = 0; reset loads both timer latches and counters with `$5550` |
| `via6522.v` (PET core), Thomas Skibo 2011 | BSD-style, 3 conditions | Verilog, slow clock enable | IER bit 7 = 1; also resets its latches (`$FF`); Verilog, so not in the GHDL bench |
| `via6522.sv`, https://github.com/MiSTer-devel/Apple-IIgs_MiSTer | none in the file; repository LICENSE GPL-3, README "v3.0 or later" | SystemVerilog, one clock, `ph0_en`/`bus_ce` | IER bit 7 = 1, latches survive a warm reset; header claims mb-audit was passed (*comment*). Best behaviour on paper, but not usable in the VHDL benches |
| the same file in https://github.com/MiSTer-devel/Apple-II_MiSTer | none in the file, no LICENSE file in the repository | same | take it from the IIgs repository, if at all |
| reDIP-CIA VIA (`vendor/icepi`), Dag Lem | CERN-OHL-S v2 | SystemVerilog | strong reciprocal licence; not established as combinable with GPL-3. Avoid |
| NanoApple2 `mockingboard/via6522.vhd` | "do not copy ... without written permission" | VHDL | **never** (NOTICE); not opened |

The author's own repository, https://github.com/GideonZ/1541ultimate, `fpga/1541/vhdl_source/via6522.vhd` (read 2026-12-30), carries the same GPL 3.0 header, so the permission is the author's own. That header is on the file proposed here; the file with the old
text stays forbidden. The apple2 repository already holds the author's copy in `vendor/gideon/fpga/1541/vhdl_source/via6522.vhd`, entity `via6522`: one more reason for a name of our own.

**The two deviations matter here.** With IER bit 7 = 0, mb-audit takes the path meant for the "MEGA Audio" clone; its reset test wants the T1 latch unchanged (`$0234`) after Ctrl-Reset. Both are
changes of a few lines in our own renamed copy, listed in NOTICE. Do not change the VC-20 or the drive copy for this. A third difference to settle in S2: a read of T1CL in the very cycle the timer
fires clears the flag in Gideon's VIA and does not in MiSTer's.

### 5.2 AY-3-8913

| Candidate | Licence as read in the file | Language | Findings |
|---|---|---|---|
| **`ym2149.vhd`** (our ZX Next core), MikeJ 2005, changed by the ZX Next project, https://gitlab.com/SpectrumNext/ZX_Spectrum_Next_FPGA | BSD-style, 3 conditions; **no "replay only" clause** | VHDL, one clock + `ENA` | AY mode: 16-step volume, unused register bits read 0, as mb-audit wants. Address bits 7:5 must be checked outside. R14/R15/R7 read back as an AY-3-8910 |
| `YM2149.sv` (CPC, ZX; NanoApple2), MikeJ + Sorgelig | BSD-style, same conditions | SystemVerilog | address check inside; not in GHDL |
| JT49 (Neo Geo, MSX), Jose Tejada | GPL-3 or later | Verilog | the Neo Geo copy uses a RAMB18 for its table; not in GHDL |
| `ay8913.sv`, Apple-IIgs/Apple-II_MiSTer | as `via6522.sv` above | SystemVerilog | exact 8913 read-back; not in GHDL |

BSD-style and GPL-3 files can go into this GPL-3 core with their notices kept.

**Why the VHDL pair:** this core's benches run the whole machine in GHDL, which cannot take Verilog; for that reason the mouse is switched off there (`a2_core.vhd:22,281`). An all-VHDL card can be tested
with the real CPU, real IRQ and real program code. That is where the risk is (§9).

Both blocks get new entity names (`a2_via6522`, `a2_ay8913`), as the VC-20 did, and start values for simulation, as NOTICE records for the NanoApple2 files.

## §6 Room

**Source (measured):** run 52160519856 of `trx64-mc/apple2` (2026-12-27, commit `5b570ab`), artifact `logs-vivado-ephemeral`, `utilization.rpt`, `timing.rpt`, `route_status.rpt`, state "Physopt postRoute".
`deliver.json` of the build of `249ed60` names the same two bitstream keys, so these are the numbers of 0.6.0.

| | XC7A50T now | XC7A100T now | Card | 50T after (*estimate*) | 100T after (*estimate*) |
|---|---|---|---|---|---|
| LUT | 16,978 / 32,600 (52.1 %) | 16,986 / 63,400 (26.8 %) | about 1,000-1,150 | about 18,100 (56 %) | about 18,100 (29 %) |
| FF | 22,403 / 65,200 (34.4 %) | 22,409 / 126,800 (17.7 %) | about 1,100 | about 23,500 (36 %) | about 23,500 (19 %) |
| Slices | 7,383 / 8,150 (90.6 %) | 8,651 / 15,850 (54.6 %) | - | denser packing | - |
| BRAM tiles | 61 / 75 (81.3 %) | 61 / 135 (45.2 %) | 0 | 61 | 61 |
| DSP | 33 / 120 | 33 / 240 | 0 | 33 | 33 |
| WNS, whole design | +0.297 ns | +0.184 ns | | | |
| WNS, `sys_mmcm` (the Apple) | +12.163 ns of 31.7 | +9.221 ns | | | |

**Card estimate from measured parts** (synthesis reports of our other cores, 100T builds): two `vc20_via6522` 139 + 148 LUT, 171 + 195 FF (run 52138800558);
two ZX Next `ym2149` about 276-281 LUT and 272 FF each (run 52174462572). Decode, DC filter and mixer: 150-300 LUT, a plain guess. No block RAM.

**Slices at 90.6 % are not the limit they look like.** Vivado spreads out while there is room: our MSX2 core routes on the same XC7A50T with 27,817 LUT (85 %), 8,139 slices (99.9 %), WNS +0.049 ns (run 52181506182).
The tight clock is the host's `cpu_mmcm`; the card is on `sys_clk`, plus one register on `cpu_clk`. A fuller chip can still move the host's 0.297 / 0.184 ns, so only a run proves it.

## §7 Audio

**Now.** `speaker` -> `a2_audio` (`rtl/trx/a2_glue.vhd:310-380`): average over 682 sys_clk, low pass, about +-1.40 M of +-8.39 M full scale, the same value left and right, handed to `mclk` by a toggle -> layer outputs `audio_l/r` ->
host: tone, volume with saturation (`host/top.v:1006-1007`, `host/trx_gain.v`), then HDMI and I2S.

**Proposal.** Per side, sum the three 8-bit channels (0..765) and average over the **same 682-clock window**, which also filters what would alias at 46-48 kHz; take the DC out with a slow first-order filter; add to the speaker sample.
Chip 1 left, chip 2 right, speaker on both.

| Worst case at volume 128 | Value | Of full scale |
|---|---|---|
| Speaker | 1,396,736 | 17 % |
| One AY, three voices at maximum (765 x 682 x 8) | 4,173,840 | 50 % |
| Sum per side | 5,570,576 | 66 % (-3.6 dB) |

No clipping up to host volume 192 of 255; above that, or with a tone boost, the host saturates (it does not wrap). The balance speaker/AY has no true value (a real card has its own output), so it is set by ear once: factor 8 is the start.
Mono = (L+R)/2 on both sides. `mute` (Freeze) forces 0 for the card as well.

## §8 Menu

Rows in `app/desc.toml`, **no C code**: a `[[core_setting]]` can be bound to register bits with `reg_bind` (`tools/descrec.py`; used in `cores/example/app/desc.toml:49`). `CFG` has no free bit, so a new
register `a2_machine.snd` at offset `0x0A3` (unused in `a2_regs.vhd`): in `gateware.toml`, `a2_regs.vhd` and the `report_reg` block.

| Row | Values | When |
|---|---|---|
| `Mockingboard (slot 4)` | Off, On | reset |
| `Mockingboard sound` | Stereo, Mono | live |

The gateware takes On/Off only while the machine is in reset, as it does for PAL (`a2_core.vhd:327-332`). No slot row: the slot is fixed.
To check when building: `app/lib/apple2.cc` also holds a settings table with index names (`S_COUNT`), so new rows go at the end; and that `reg_bind` with `when = "reset"` is written before the machine leaves reset.

## §9 Interaction risks

1. **CPU and interrupts - the biggest risk.** The core's benches contain no whole-machine IRQ test: the only IRQ user is the mouse, tested alone, without the CPU. `R65Cx2.vhd` samples IRQ by its own rule
   (`R65Cx2.vhd:866-885`). A Mockingboard player takes an IRQ 50-60 times a second or more. mb-audit also tests false reads of indexed addressing, which depend on the CPU, and it stops at the first failure.
2. **Hard disk.** While a block is served the CPU stands still and the timers run on, so music stretches while loading. How long depends on the app; not measured. A real card without DMA does not stop the CPU like this.
3. **Mouse.** Two sources on one level-sensitive line, ANDed active low. Sharing is then the software's business, as on a real machine.
4. **Accelerator.** The core has none; the host's `turbo_*` inputs do not reach `a2_core`. If one ever comes, the card must stay on the 1 MHz tick.
5. **Aux RAM wait for the DDR2.** It stops the whole 14M enable (`a2_core.vhd:338`), CPU and card alike: no drift.
6. **Reset.** Both AY must go silent on `rst_m`, not only on PB2, otherwise a tone hangs after Ctrl-Reset.
7. **PAL.** The 1 MHz clock is 0.5 % lower, pitch and tempo follow, as on the real machine.
8. **Presence.** A program that finds a card may stop using the speaker, hence the Off row.

## §10 Proof

**Bench:** `sim/run_mb.sh`, `sim/tb_a2_mb.vhd`, `sim/asm/mb.s` in the style of `run_spk.sh` (own program, own ROM, no Apple code). Run once when the card is complete.

**On the board, downloaded by the person, never in a repository or a package:**
- **mb-audit** by Tom Charlesworth, https://github.com/tomcw/mb-audit, release v1.61, `mb-audit-v1.61.po`, 143,360 bytes = a floppy for `Mount D1: and cold start`. Source headers say MIT. Tests 6522, AY and reset, with tone keys 1-6. Expected: a two-VIA, two-AY card in slot 4
  without speech. The core's AY reads back like an 8910, so the display may flash "0" instead; to be decided in WP1 (mask R7, R14 = `$0E`, R15 = `$0F`).
- **Chiptune player** by Vince Weaver, https://github.com/deater/dos33fsprogs, `music/chiptune_player/chiptune_player.dsk`. His LICENSE: own code GPL v2, other parts vary; so download only.
- Games with Mockingboard music from the user's own collection.

## §11 Proposal

**Build a Mockingboard A in slot 4: two copies of Gideon Zweijtzer's GPL-3 6522 (from our VC-20 core, two small corrections) and two copies of the BSD-style YM2149 in AY mode (from our ZX Next core), in one new VHDL file
`rtl/trx/a2_mb.vhd`, with stereo mixing and two menu rows, for both FPGAs. No speech, no Phasor.**

| Block | Origin | Licence |
|---|---|---|
| `a2_mb.vhd` (decode, tick, AY strobes, sums) | new | GPL-3.0 |
| `a2_via6522.vhd` | `cores/vc20/rtl/src/vc20_via6522.vhd`, sha256 `0f0f8b52...` | GPL 3.0 (header) |
| `a2_ay8913.vhd` | `cores/zxnext/rtl/audio/ym2149.vhd`, sha256 `f08734b7...` | BSD-style, 3 conditions (header) |
| `a2_audio`, `a2_regs`, `a2_core` | changed | as now |

AY strobes: one clock wide, on the change of `{BDIR,BC1}` from idle, so that a long write does not hold the envelope in reset.

## §12 Work packages

| WP | Content | What the user gets |
|---|---|---|
| 1 | The two blocks, `a2_mb.vhd`, decode, IRQ, tick, reset; NOTICE and LICENSING | programs find the card and play |
| 2 | Stereo path in `a2_audio`, levels, Freeze | music left and right with the speaker |
| 3 | Register `snd`, `gateware.toml`, two rows in `desc.toml`, bug report field, README | the card can be switched, stereo or mono |
| 4 | Bench S1-S7, S9, S10, run once over the whole | - |
| 5 | One pipeline build for both FPGAs, numbers into the spec | test cores for 50T and 100T |
| 6 | One board session: S8-S11, S13, mb-audit; set the balance by ear | confirmed card |
| 7 | Release, answer in #562 | the update in F5 |

WP1-WP4 are one delivery; nothing goes to a tester before WP5.

## §13 Decisions

Alex, 2026-12-30, on the proposal as a whole: "Ja, und auch 0.4.1 dann" (yes, and in 0.4.1 too).

- **D1** A Mockingboard A in slot 4, built as in §11; the slot is fixed and has no row.
- **D2** Out: the speech chip, Phasor and Echo+.
- **D3** Two rows: `Mockingboard (slot 4)` Off / On, On at the first start, and `Mockingboard sound` Stereo / Mono.
- **D4** For both FPGAs, in one release.
- **D5** The bench of the whole machine with interrupts (S1-S7, S9, S10) belongs to the delivery and is run once over the finished card.

## §14 Out

The speech chips, Phasor and Echo+ (D2), a choice of slot (D1), a second card, a volume row for the card, real cards on the cartridge port (T89 D10).

## §15 Not established when this was written

- Whether the core's 65C02 passes mb-audit's false-read and IRQ tests: needs a run.
- Whether the timing holds on both parts with the card: needs a Vivado run.
- How long the hard disk card holds the CPU per block.
- When and why Gideon changed the licence text; only today's header was read.
- Whether CERN-OHL-S and GPL-3 may be combined in one bitstream (only relevant for reDIP-CIA, not proposed).

## §16 Decisions taken while building

(none yet)

1. **On and Off act at a cold start only**, not at every reset as §11 says: the sound row writes the same byte at once, so a waiting On or Off would otherwise act at Ctrl-Reset. `F1` > `Cold start` applies it, `Reset` does not; the row is named `Mockingboard (cold start)` for that.
2. VIA: timers and latches run through a reset; bit 7 of IER reads 1. A flag cleared in the very cycle its timer fires stays cleared, as in the VC-20 core.
3. AY: R7 is 0 after a reset; bits 7:6 of R7, R14 and R15 read back as on the AY-3-8913.
4. The card's clock is its own 1 MHz tick, not the processor's step, which stops during hard disk commands.
5. Sound: eight times the sum over 682 clocks behind a 7 Hz high pass, added to the speaker; mono is mixed behind the high pass, so switching makes no step.
6. The register SND is 0 (no card) at power on; the application writes the stored setting, On by default.
7. The two rows stand in `desc.toml` and in the core's own `apple2.cc`, because a descriptor compiled in wins. No shared code changed.

**Bench, 2026-12-30** (`cores/apple2/sim/run_mb.sh`: 52 checks, 0 bad): S1 to S7 and S10 pass; with the card Off sound and bus are identical to 0.6.0 over 1,000,000 steps. S8 (the setting is stored) and S9 (BASIC starts) need
the board, S12 the Vivado report of both FPGAs, S11 and S13 the board with a person who listens.

**S12 proven, 2026-12-30** (run 52733294958 of trx64-mc/apple2, commit 51f98dc0): fully routed, all timing constraints met. 50T: WNS 0.120 ns, 18,013 LUTs (55.3 %), 61 of 75 block RAMs, 33 of 120 DSPs. 100T: WNS 0.255 ns,
18,059 LUTs (28.5 %), 61 of 135 block RAMs.

## §17 Board test, 2026-12-30 (50T, Alex)

From the board test page and the chat; the core is 0.7.0 of branch `mockingboard`.

| Step | Result |
|---|---|
| Total Replay finds the card | pass |
| Music of a game (Ultima V, from a floppy image) | pass; Alex, translated: "music first class" |
| Ctrl-Reset silences it at once (S9) | pass; "off at once after a reset" |
| Card Off and On | pass |
| Music disk (Chiptune Player), stereo and mono | not tested |
| Mouse beside the card (S11) | not tested |

Found on the way: the drive LED stayed dark for floppy and hard disk. Not the card's fault: no core application switched the LED chain on (T290, §5, the T284 note); fixed in SDK 0.10.1.

The two untested steps do not hold the release (Alex, 2026-12-30, translated): "I have no tools to test that with. Let us simply assume it works. Otherwise somebody will open an issue."
