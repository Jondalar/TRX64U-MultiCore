# T385 — Three LEDs at the P6 header have a function chosen once in the host, and every core puts its sound on the optical S/PDIF output

**Status:** BUILT (2026-12-31): gateware, host, diag and the F8 rows; board: the LED function `Drive` PASS (2026-12-31), the optical output not heard by anybody yet.
**Repo:** `trx64-mc/sdk-foundation` (large-core host block, menu-host block, base app, host libraries), TRX64U-MultiCore (host, diag, benches, manual), and every core repository (its own copy of the host files).
**Number:** T385 (registry: the table in `TODO.md`).
**Origin:** #430 (a tester on Lemon64: LEDs at P6, a function for each) and #450 (a user on Lemon64: no S/PDIF output). Alex, 2026-12-30, on #450 (translated): "Let us just build it and then ask around who could test it."
**Depends on:** T389 (one interface: `settings.set`, list `settings`), T159 (`LED Load Indicator`), T345 (diag panel "LED lines"), T53 (XC7A100T).
**Milestone:** M3. Release: 0.4.1, both parts together, because both change the host gateware that each core carries as a copy.
**Architecture:** PASS with notes (2026-12-30); the notes are answered in the text (S3, S4, D1, D2, D5-D7, D14, D17, D19, D20, §6).

Paths: `LCH/` = `blocks/host-platform/large-core-host/` in sdk-foundation (SDK 0.10.0), `base/` = `coreapp/src/` there, other paths are this repository's.

---

## §1 The problem

**LEDs.** A user with a two-colour LED or two LEDs at P6 wants to choose what each shows: power, drive, on the Amiga the audio filter.

- The FPGA has three lines, H19, H17, G17 (`host/pins.xdc:35-37`). Lines 1 and 2 follow the two nibbles of one register, `0x1010040E` (`host/case_leds.v:36-57`, `LCH/ultimate_sys.vhd:1270-1274`). Line 3 is tied low (`host/top.v:975`, `LCH/top.v:1470`).
- The only row is `LED Load Indicator` in the cores with a drive. It writes `0x04` (LED 1 drive, LED 2 on) or, when it goes back, `0x00` (`base/ledload.cc:6-16`). The host writes nothing.
- The same register also switches the C64U's power lamp in the keyboard: `lamp_en` is "low nibble = 4" (`LCH/top.v:1078`). A new meaning of that nibble would change the lamp.
- The Amiga's filter bit ends inside the core: `pwr_led` (`cores/amiga1200/rtl/minimig.v:456` in `trx64-mc/amiga`) reaches only a status word (`amiga_core.v:353`).

**S/PDIF.** Commodore's user guide (C64C Ultimate, 1.2, "Rear Connections" 5) says the 3.5 mm audio jack is also an optical S/PDIF output. With our host and cores it is dark.

- The pin is known, H22 (`host/c64u.xdc:481`), but no top level has the port and no build file names it: `AUDIO_SPDIF` occurs only in that reference file, which no build reads.
- In our boundary scan of the stock firmware (2026-09-30, XC7A50T) H22 is a driven output that toggles.

**Parts:** **P1** three LEDs, each with its own source. **P2** set once in the host, used by every core. **P3** the Amiga's filter without core code in the shared app. **P4** nobody's LEDs or lamp change by the update. **P5** a valid S/PDIF stream with the core's sound. **P6** defined behaviour when muted and at a core change. **P7** area and timing on both FPGAs. **P8** proof by users, as nobody here has the hardware.

## §2 Scenarios

```gherkin
Scenario: S1 each LED has its own source
  Given the three source registers and every combination of the source signals
  When  LED n is set to source s, with and without the invert bit
  Then  line n has the level of s (or its inverse), and the two other lines do not move

Scenario: S2 Auto is today
  Given all three registers 0 (reset value)
  Then  lines 1 and 2 follow 0x1010040E as before for all 256 values, before and after its first write, and line 3 is low
  And   lamp_en depends on 0x1010040E alone, whatever the new registers hold

Scenario: S3 the host's rows
  Given F8, tab "Host menu"
  When  LED 1 is set to Drive with the keys, or by name: settings.set("LED 1", "Drive")
  Then  host.cfg holds [LED] LED 1=Drive, the host's own line follows at once, and the row shows Drive after a restart
  And   the list `settings` has the three rows with value and choices; an unknown value is refused with a sentence that names the choices
  And   when host.cfg cannot be written, the row keeps the old value and the note says so

Scenario: S4 a core takes the host's choice
  Given [LED] LED 1=Drive, LED 2=Audio filter in host.cfg
  When  a core starts
  Then  its app writes 0x84 and 0x91 once; no [LED] section or an unknown value writes 0x00
  And   "LED Load Indicator" On or Off afterwards writes 0x1010040E exactly as today

Scenario: S5 the Amiga's filter
  Given the A500 and the A1200 core
  When  a program clears and sets bit 1 of CIA-A port A
  Then  drive_leds_n[2] goes low (filter on) and high (filter off); bits 0 and 1 do not move
  And   in every other core drive_leds_n[2] stays 1

Scenario: S6 the S/PDIF stream decodes
  Given known 24-bit sample pairs, among them 0x7FFFFF, 0x800000, 0 and a ramp
  When  a decoder in the bench reads the pin for three blocks (576 frames)
  Then  it gets every sample back in order, left and right not swapped, 128 cells of 2 mclk per frame, preambles B / M / W in place with B every 192 frames
  And   parity is even, validity 0, and the channel status is 04 00 00 02 0B, then 0, in both channels

Scenario: S7 muted, reset, core change
  Given a running stream
  When  the core is held or muted
  Then  the samples are 0 and preambles, parity and channel status go on without a gap
  And   in reset the pin is low, and the first frame after it is the start of a block
```

| # | Solves | Scenario | Test | Where |
|---|---|---|---|---|
| S1 | P1 | above | `host/sim/tb_case_leds.v`, extended | `ci/sims.txt` tier 1, on demand |
| S2 | P4 | above | the same bench; `host/sim/bling/run.sh` for the lamp | same |
| S3 | P2 | above; negative control for the save: write refused | host unit test (keys and by name); pictures of the tab at 480p and 1080p with `tests/hostapp/emu_f8_tabs.sh`, then `ux-review` | apptests, ue2emu |
| S4 | P2, P4 | above | new unit test beside `tests/coreapp/test_hostlayer.cc`; `test_ledload.cc` of `trx64-mc/amiga` unchanged and green | sdk-foundation, Amiga |
| S5 | P3 | above | `sim/motorwire` and `sim/motorpath` of `trx64-mc/amiga`, extended; the others by `grep` of their `layer2` | that repository |
| S6 | P5 | above | new `host/sim/tb_spdif_out.v` | `ci/sims.txt` tier 1, on demand |
| S7 | P6 | above | the same bench | same |
| S8 | P7 | Every bitstream routed, WNS >= 0, LUT / slices / WNS noted | Vivado reports, both FPGAs | pipelines |
| S9 | P8 | Red light in the audio jack; F8 rows; LED 2 on the line itself; a core with a drive | board, §7 A | Alex |
| S10 | P8 | An LED at P6 follows its row | board, §7 B | tester |
| S11 | P8 | A receiver locks and plays | board, §7 C, both FPGAs | tester |

## §3 Decision

### LEDs

- **D1 Three rows in F8 (Alex, 2026-12-30: "LED 1, LED 2, LED 3", each with its own function, set once in the host, for all cores).** `LED 1`, `LED 2`, `LED 3` on tab 1 `Host menu`, after `Joystick in menus`. No new row in any core. A core takes a change at its next start, the host at once.
  - **One declaration, all displays (T389).** The rows are declared in `host/app/lib/hostdecl.cc` (`ITEMS`), as `Joystick in menus` is, and drawn by `host_core_rows.cc`. `field_set` (`host_core_model.cc:469`) gets their case, so `settings.set` sets them by name. The list `settings` carries value and choices; the host's list has only the value today, so it gets `choices`, as the core's has (`svclists.cc:62`). F8, the web page and the terminal use this and nothing of their own.
- **D2 Values**, the same seven for each row, default `Auto`:

  | Value | Register | Lights |
  |---|---|---|
  | `Auto` | `0x00` | as today: LED 1 and 2 as the core sets them, LED 3 off |
  | `Off` | `0x81` | never |
  | `Power` | `0x80` | while the board runs |
  | `Drive` | `0x84` | while a drive of the machine runs or is accessed; dark on a core that does not connect it (D5) |
  | `Drive idle` | `0x89` | when `Drive` does not |
  | `Hard disk` | `0x90` | hard disk access alone: Amiga 500, Amiga 1200 and Apple II only |
  | `Audio filter` | `0x91` | while the machine's audio filter is on; dark on a core without one |

- **D3 Register.** One new byte for each LED, `0x10100410` to `0x10100412`: bit 7 = the host's choice counts, bit 6 = inverted, bits 4:0 = source. Sources 0 to 15 are today's list of `case_leds.v:36-54`, 16 = hard disk, 17 = machine lamp. Bit 7 = 0 is today's path. The bytes are cleared where `caseled_set_i` is (`LCH/ultimate_sys.vhd:1344`). Nothing in the base's register map uses the addresses (`coreapp/gateware/host.toml`); on older gateware they are plain page RAM (`ultimate_sys.vhd:1283`), so a write there does nothing. *Lost:* more nibbles in `0x1010040E`: that byte also belongs to the C64U firmware's code and to the lamp.
- **D4 `LED Load Indicator` stays**, with its values, default and stored settings. It keeps the keyboard lamp and is what `Auto` shows on LED 1 and 2. A host value other than `Auto` wins on that LED only. Without a new choice nothing changes for anybody.
- **D5 The filter comes through a spare bit.** `drive_leds_n[2]` is 1 in every core we build (for example `drive_leds_map.v:10`, `layer2_amiga1200.v:313`) and the host does not read it. It becomes "machine lamp, low = on". The Amiga cores put `pwr_led` there. No port changes, no core name in shared code (T192 D24). `case_leds` gets bits 1 and 2 through the two flip-flops that bit 0 has (`LCH/top.v:1455-1458`).
  - **One exception in the tree:** `cores/c64u/layer2_c64u.v:435` passes the drive's raw LEDs, where bit 2 is "dirty". That core is never built, but it is a pattern to copy, so it goes through `drive_leds_map` too (also the copy in `blocks/reference-machines/`).
  - **`Drive` is not connected in MSX, MSX2 and ZX Next** (`drive_leds_n = 3'b111`), although they have a drive or an SD card. It is connected when the core is rebuilt for this spec; where that needs more than a wire, the manual names the core as dark.
- **D6 App.** The base reads the three items from `host.cfg` in the one read it already makes (`HostCfgLayer::read`, `base/settings.cc:751`), maps names to bytes with one table that the host uses too (beside `hostshare.h`), and writes them once at every start through a new `CoreIo` call. A safe start is no special case. The library API is unchanged. Until then (power-on to app start) the LEDs show `Auto`.
- **D7 Polarity.** Lines 1 and 2 are active high: measured, stock `On` = high, `Off` = low. Line 3 (G17) is an output at high in the stock firmware's boundary scan; ours is low. What it lights, and at which level, is **not known**; it is taken as active high like the others. If a tester reports the opposite, bit 6 for LED 3 is set in the table of D6: a new app, no new bitstream. LED 2 (H17) can be checked on Alex's board (S9).
- **D8 Two colours.** Commodore's guide (Appendix G, item 23) gives the power LED header four pins, for a two-pin LED, a three-pin two-colour LED (power and disk) or a four-pin RGB LED. That this header is P6 and that the three lines are its three colours is likely, not proved. Two colours side by side: `Power` and `Drive`. Colour changes on access: `Drive idle` and `Drive`.

### S/PDIF

- **D9 Signal.** The encoder takes `snd_l` / `snd_r`, 24 bit, the words that already go to HDMI and to the codec, after tone, volume and mute (`LCH/top.v:978-983, 1397, 1437`). This path is the same text in all our large cores and exists in the host (`host/top.v:676-679`, silent there).
- **D10 Clock: no new PLL.** `mclk` is 1000 / 81.375 = 12.28879 MHz (`host/top.v:201`), 256 clocks per sample. A stereo frame is 128 half-bit cells, so a cell is exactly 2 `mclk`. The rate is 48,003 Hz, +64 ppm plus the crystal's error, inside the 1000 ppm the channel status declares. `mclk` does not depend on the video mode, so a mode change does not break the stream.
- **D11 Our own encoder**, `spdif_out.v`, about 100 lines, GPL-3.0-or-later as the block. *Lost:* Ultra-Embedded's `spdif.v` in MiSTer ([source](https://github.com/MiSTer-devel/Template_MiSTer/blob/master/sys/spdif.v); header: GPL, "either version 2 of the License, or (at your option) any later version"): 16-bit samples. The OpenCores encoder ([project](http://www.opencores.org/cores/spdif_interface/); header: LGPL): needs a sample buffer around it.
- **D12 Channel status**, consumer, both channels: `04 00 00 02 0B` = PCM, copying allowed, no emphasis, category general, 48 kHz, 1000 ppm, 24 bit (values as in Linux `include/sound/asoundef.h`). Validity 0, user bit 0.
- **D13 Muted or held:** zeros, the stream goes on, the receiver stays locked. **Core change:** the FPGA is loaded, the light goes out, the receiver mutes and locks again when the new core's `mclk` runs. The host sends silence. An old core sends nothing.
- **D14 Always on, no row.** A technical decision, no question: the stock firmware drives the pin as well, and the analogue output is not touched.
- **D15 Pin.** H22, LVCMOS33, DRIVE 4, as in `host/c64u.xdc:81, 173, 481`, output flip-flop in the pad. Gideon published that file for "C64 Ultimate / U64 Elite II", and the maker's page says the Elite II's jack supports optical S/PDIF ([page](https://ultimate64.com/Ultimate-64-Elite-MK2)). On an XC7A100T board H22 and the three LED lines are **not measured**: S10 and S11 decide.

### Size

- **D16 Estimate, not synthesised:** LEDs 40 LUT / 35 flip-flops, S/PDIF 70 LUT / 75 flip-flops, together **about 110 LUT and 110 flip-flops**, no block RAM, no DSP, no clock buffer. The encoder runs at 12 MHz and cannot be the critical path; the risk is that a full chip is placed anew.

  XC7A50T (32,600 LUT, 8,150 slices), newest published reports (`utilization.rpt`, `wns.txt`):

  | Core | LUT | Slices | WNS ns | Entry |
  |---|---:|---:|---:|---|
  | C64 with SuperCPU | 24,600 | 7,974 | **0.007** | `c64scpu-4794377b3a08b98a` |
  | SNES | 24,552 | 8,066 | 0.016 | `snes-01236f27d1bab6b7` |
  | MSX2 | **27,817** | **8,139** | 0.049 | `msx2-b69c2be117e2ce22` |
  | Game Boy Advance | 26,578 | 8,100 | 0.063 | `gba-a6c04c1dae2d3757` |
  | C128 | 26,914 | 8,138 | 0.158 | `c128-32eef89731485a53` |
  | Amiga 1200 | 26,371 | 8,076 | 0.248 | `amiga1200-8f57edaab8ad71ff` |

  Tightest by timing: C64 with SuperCPU. Fullest: MSX2.

### Rollout

- **D17 Order.**
  1. sdk-foundation: `case_leds.v`, new `spdif_out.v`, `ultimate_sys.vhd`, `top.v` with its variants, `pins.xdc`, block lists and hashes; base app, `host.toml`, host libraries. New SDK release.
  2. MultiCore: its own `host/` files (`host/top.v`, `host/ultimate_sys.vhd`, `host/pins.xdc`, `host/layers.txt`, `host/build.tcl`), the diag core's copy, `FOUNDATION` and `sdk.pin`, benches S1, S2, S6, S7.
  3. Test build: host, Amiga 500 / 1200 and C64 with SuperCPU (filter, and the tightest timing). S9 on Alex's board before the other cores are built.
  4. All other core repositories (when: question 2) and `core-example`, by `trx64mc-cli update`; a repository with its own edits in `top.v` merges by hand. New files go into `stage.toml`. The Amiga also gets the filter of D5, MSX, MSX2 and ZX Next their drive LED.
- **D18 Builds.** 22 cores in 17 repositories of ours, each for two FPGAs: 44 bitstreams, plus 2 for the host and 2 for diag: **48**. At about 35 minutes for a build (T53 §7) and two at a time that is about 14 hours of the builder (estimate). A core that also has other 0.4.1 work is built once, with both.
  - **A core that no longer meets timing** (WNS < 0) keeps its published bitstream and counts as an old core (D19). Alex is told which one. No area work in this spec.
- **D19 Mixed versions**, all harmless:

  | | LEDs | S/PDIF |
  |---|---|---|
  | old core, new host | as today; the rows act in the host only | dark while that core runs |
  | new core, old host | no `[LED]` in `host.cfg`: `Auto` | works in the core, dark in the menu |
  | community core | as an old core, until its author takes the new block | same |
  | TRX64U, TRX64UK | as an old core, see below (question 1) | same |

  **TRX64U** has two LED rows of its own, `LED Select Top` and `LED Select Bot`, for lines 1 and 2. They stay as they are. The host's rows, LED 3 and S/PDIF do not reach it until its own repository takes the new block.

- **D20 Documents** in the same change. Core guide (`docs/dev/core-guide.md`, `core-app-guide.md`): bit 2 of `drive_leds_n` = machine lamp, low = on, 1 when the core has none; today they name bits 0 and 1 only. The comments in `top.v` that call the bits "activity, motor, dirty" are corrected. Manual: 8.1.5 (three rows), 11.1.9 and 11.1.9a (two-colour LED; which cores have `Drive` and `Hard disk`), 15 (LED rows, "no sound on S/PDIF"), 3 (audio output).

## §4 Out

Proposed; question 3.

- The LED strip lines (`LED_DATA`, `LED_CLOCK`) and the keyboard lighting: other hardware, own spec (T159 §4).
- Brightness, blinking and mixed colours by dimming.
- A value of its own for each core: Alex decided one setting for all.
- Dolby or DTS over S/PDIF, other sample rates, a S/PDIF input.
- An S/PDIF row in the diag core's panel. DDT Mandelbrot is not rebuilt (`pipeline = false`).

## §5 Decisions taken while building

Gateware part (D3, D5, D7-D16), 2026-12-30. All "decided while building, for Alex to see".

- **Hard disk source is not stretched** in `case_leds.v`: the core that has one holds it for 50 ms itself (`motor_hd` of the Amiga).
- **Sources 18 to 31 are off.**
- **`cores/c64u/layer2_c64u.v` ties bits 1 and 2 to 1 itself** instead of instantiating `drive_leds_map`: the module is not in this repository; the values are the same (D5). The copy in `blocks/reference-machines/c64u/` has the same line.
- **The encoder takes the pair at its own frame start**, not on `audio_sample_en`: both are 256 `mclk`, so the phase is constant and no sample is skipped or repeated, and the module needs no third input.
- **`build_core.tcl` (CLI component `repo/stage`) reads `spdif_out.v` only when the stage has it**, so an updated script still builds a core with the older host files. A core that takes the new `top.v` needs `spdif_out.v` in its `stage.toml`, and in its build script if it has one of its own.
- **The reference machines' `build_mono.tcl`** (`blocks/reference-machines/`) are not changed: they are not maintained (T334 D8).
- **The registers** are in TOML A as `case_led_host` (`coreapp/gateware/host.toml`); the byte values the application writes are in `coreapp/src/ledload.h`. The name-to-byte table of D6 is part of D6 (not built here).
- **In the diag core** the pin bank still overrides all three LED lines, and S/PDIF, like HDMI, is muted only when the core is held (T275), not by the application's stop.

Application part (D1, D2, D4, D6, D20), 2026-12-31. All "decided while building, for Alex to see".

- **The value table** is `coreapp/src/ledshare.h` (labels, items, bytes), read by the host and by the base; the `LED_HOST_*` constants moved there from
  `ledload.h`, which includes it.
- **`settings.set` takes a row's title too** (`"LED 1"`, S3), when one item alone has that title; `settings.led1` works as every other row's key does.
  This holds for every host row with a title of its own, not the three alone.
- **Tab 1 has fourteen rows** and a row pitch of its own from its row count; the other tabs keep theirs. At 480p the rows are 1 px apart and the help
  has three lines there, so the help of `Bug report` is shorter.
- **The host writes its bytes** in `hostsetup_board.cc`: when the store `[LED]` registers (every host start) and after a saved change.
- **The values are written with capitals** (`Drive idle`), as the spec's table has them; `settings.set` takes any case.
- **Not built:** the manual's note which level line 3 needs (D7: not known). `docs/dev/core-guide.md` had D20's bit 2 already.

**Vivado (2026-12-31, run 52858539252 of the matrix, built on the builder from 37eecd536), all four routed with their constraints met:**

| Bitstream | Slice LUTs | WNS | WHS | Before (run 52841317330) |
|---|---|---|---|---|
| host, XC7A50T | 15,038 of 32,600 (46.13 %) | 0.123 ns | 0.051 ns | 14,883, WNS 0.061 ns |
| diag, XC7A50T | 15,962 of 32,600 (48.96 %) | 0.163 ns | 0.057 ns | 16,021, WNS 0.146 ns |
| host, XC7A100T | 14,994 of 63,400 (23.65 %) | 0.123 ns | 0.051 ns | not compared |
| diag, XC7A100T | 15,966 of 63,400 (25.18 %) | 0.139 ns | 0.014 ns | not compared |

`spdif_out` takes 48 to 49 LUT and 66 flip-flops in the fabric (D16 estimated 70 and 75). The reports of the bitstream hold no IO table: that H22's flip-flop sits in the pad is not read off a report.

**Proof.** S3: `tests/hostapp/run_hostcfg.sh` (store, register bytes, the refused write), `test_hostops.cc` (keys and by name), pictures from the menu
simulator at 480p and 1080p; the ue2emu pictures and the UX review are open. S4: `tests/coreapp/test_hostlayer.cc`.

## §6 Questions

**Question 2 decided: 2, each core takes it with its next own release** (Alex, 2026-12-30: "Ja, darfst du so starten", to the five assumptions named before the night). Questions 1 and 3 are open.

One at a time, for Alex:

1. **TRX64U and TRX64UK:** 1 = they get the LED functions and S/PDIF too (work in their own repository), 2 = they stay as they are.
2. **The 22 cores:** 1 = all are rebuilt for 0.4.1 (about 14 hours of the builder), 2 = each takes it with its next own release. Until then a core counts as an old core (D19).
3. **The list in §4 stays out:** yes or no.

## §7 Test instructions

**A. Without extra hardware (S9).** Start the host and look into the 3.5 mm audio jack at the back, with nothing plugged in: a red light. Start the Amiga: dark while it loads, then red again.

LED 2: set `LED 2` to `Off`, then to `Power`. The level of the line (H17) changes from low to high; read it with a boundary scan (SAMPLE) over the USB Blaster, no wire needed.

**B. LED at P6 (S10).** Switch the board off and unplug it before you connect the LED, as the Commodore guide shows for the power LED. For a bare LED that was not made for this header, ask first: we have not measured whether the board has a series resistor.

1. F8: `LED 1` = `Power`, `LED 2` = `Off`, `LED 3` = `Off`. Which colour lights?
2. The same with only `LED 2`, then only `LED 3` = `Power`.
3. All three `Off`: is everything dark? If one lights at `Off` and goes out at `Power`, tell us which.
4. `LED 1` = `Power`, `LED 2` = `Drive`. Start the Amiga and load a disk: LED 2 lights while the drive runs.
5. Amiga: `LED 3` = `Audio filter`. A program that switches the filter switches the LED.

Please report: board (C64 Ultimate or Ultimate 64 Elite II), kind of LED, pins used, the answers to 1 to 3.

**C. S/PDIF receiver (S11).** You need an optical cable with a 3.5 mm mini-TOSLINK plug on the board's side.

1. Connect it to the audio jack, choose the optical input on the receiver, start a core that makes sound.
2. Does the receiver show 48 kHz PCM? Is the sound clean for ten minutes, left and right not swapped?
3. `Volume` 0 %: silence, and the receiver stays locked. Then back to the host and into another core: does the sound come back by itself?

Please report: board, receiver model, what its display says, the answers to 2 and 3.

**Board test, 2026-12-31** (Alex, host 3a095712, cores with SDK 0.11.0, XC7A50T): LED 1 on `Drive` follows drive A of the C264: PASS. S/PDIF not tested; Alex (translated): "Let us leave it like this until somebody complains."
