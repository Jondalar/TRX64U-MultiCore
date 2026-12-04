# T275 — The diag core tells why a screen plays no HDMI sound: it reads what the screen takes, shows what is sent, plays a test noise, and switches the stream's audio variants until the screen plays it

**Status:** DONE (2026-12-04, Alex: "ist bewiesen. zu das ding und ab nach integration" - "it is proven. close the thing and off to integration"; board S1, S3 at 50 Hz, S4, S6 passed 2026-12-04; S2 by three real EDIDs on the board; BUILDING since 2026-12-01; PROPOSED 2026-11-30).
**Repo:** TRX64U-MultiCore — the diag core (`cores/diag`: its gateware, with its own copy of the HDMI encoder, and its app).
**Number:** T275 (TODO.md table).
**Origin:** Alex, 2026-11-30, after issue #189 (translated): "Plan an audio diag part in the diag core per spec, please".
**Depends on:** T175 (the diag core), T260 (tests as TOML on the SD), T164 (the HDMI encoder and the EDID read).
**Milestone:** M3.

---

## §1 The problem

Issue #189 (Mikey351AU, 2026-11-30): a Sony KDL-22S5700 plays no sound from the MultiCore cores (Atari 800, Amiga, NES, CPC), at 100 % and
200 % volume. The same cable on an LG LF5900 plays it. On the Sony, the Commodore firmware started as a core plays sound. Alex's Samsung and
Sony play the cores' sound. The Commodore firmware brings its own bitstream and HDMI encoder; the MultiCore cores send through copies of the
host's encoder (`host/hdmi_enc`, from hdl-util with our changes; a large core carries its own copy under `cores/<id>/mono/host/`). So the
Sony takes the Commodore stream's audio and not ours, and nothing today tells which part of ours it refuses.

What there is (read 2026-11-30):

- The app reads the EDID over the HDMI DDC lines (`app/video/videomode.cc` `video_read_edid`, 128 or 256 bytes) and parses its video part
  (`app/video/edid.cc`); it neither keeps the bytes nor reads the audio part (the CEA block's audio and speaker descriptors).
- The encoder measures the CTS of the audio clock regeneration packet in pixel clocks (`audio_clock_regeneration_packet.sv`, T164 WP4) and
  sends N for 48 kHz; the AVI InfoFrame carries the VIC set at run time. None of it can be read by the app.
- The diag core (`cores/diag`) has its own copy of the host files, the HDMI encoder included (`cores/diag/mono/host/FROM`): a change there
  touches no other core.

Parts:

- **P1 What the screen takes:** the EDID read, kept on the SD, its audio part shown.
- **P2 What is sent:** the stream's video and audio parameters shown live.
- **P3 A test sound** that does not depend on a machine.
- **P4 Variants:** the audio parts of the stream switched one at a time, to find what a screen refuses.
- **P5 The report:** one file to attach to an issue.

## §2 Scenarios

Agreed with Alex 2026-11-30 ("ja").

| # | Solves | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | the diag core reads the EDID of the attached screen and writes it to the SD; the bytes are the screen's | board, Alex's two screens |
| S2 | P1 | the audio part of the EDID is shown: formats, channels, sample rates, speakers | unit test with two real EDIDs |
| S3 | P2 | shown live: the mode, the VIC, HDMI or DVI, the measured sample rate, N and CTS (now, minimum, maximum) | sim bench: the panel's values equal the packets'; board at 720p60 and 1080p50 |
| S4 | P3 | the noise plays left, right or on both channels | board, Alex's screens |
| S5 | P4 | V1 to V4 each change exactly their part of the stream, and the noise still plays | bench decoding the packets; board |
| S6 | P5 | a test run walks V0 to V4 and asks each time "Do you hear the noise? Y/N"; at the end one report is on the SD: the EDID, the values sent, the answer per variant | app test |

## §3 Decisions

- **D1 (Alex, 2026-11-30, translated: "Include it, white noise or so as the sound").** P4 is part of this spec: the variants are switched at
  run time in the diag core's own encoder. The test sound (P3) is a noise.
- **D2 (Alex, 2026-11-30: "passt", to the list).** The variants; each changes one part against what every core sends today:
  V0 today's stream (CTS measured, 48 kHz, audio InfoFrame on); V1 CTS fixed, computed from the pixel clock of the mode; V2 44.1 kHz;
  V3 32 kHz; V4 audio InfoFrame off.

## §4 Out

- **The fix of the cores (Alex, 2026-11-30: "Eigene Spec", own spec).** What the diag finds is carried into the host's encoder
  (`host/hdmi_enc`) and every core's copy by a spec of its own, once the result is known; T275 changes only the diag core.
- **Exception (Alex, 2026-12-02, see §5 "Board answer and the first fix").** The NES carries the 192-frame fix of #189 as the test
  core for the reporter (with the diag core); the host and the other 14 copies stay with that spec of their own.
- **60 Hz on the board and in the bench (Alex, 2026-12-04: "geht nicht, der Punkt ist in keiner Auswahl", "Ich kann keine HZ einstellen im
  DiagCore" - "it does not work, the item is in no selection", "I cannot set any Hz in the diag core").** The diag core offers only the 50 Hz
  family; the app's report table names the 60 Hz rows (`diagtest.cc` `ha_mode_name`) but nothing selects them. S3 is proven at 1080p50 and
  720p50; 720p60 and the other 60 Hz rows are run neither on the board nor in the bench (`HDMIAUDIO_MODES`: 720p50, 1080p50).

## §5 Build notes

Built 2026-12-01 on the branch `t277-diag-pot`, in the one diag build with T277 (T277 D6: the diag core is built once). Nothing outside `cores/diag/` and the CI lists (`ci/sims.*`) changed; the host's `hdmi_enc` and every other core are untouched (§4; the NES fix of 2026-12-02 is §4's exception).

### Added to the plan (Alex to veto)

- **V5 "CTS of the standard pixel clock"** (`aud_cfg` bit 4, `cts_nom`): the CTS the HDMI 1.4 tables give for the mode's CEA / VESA clock (74.25 MHz: 74250), not for the C64-locked clock the row really runs at. D2's V0-V4 are all there and all as D2 says; V5 is one more row of the same test, ~25 LUT. Reason: `host/hdmi_modes.vh` `hm_rate` rows are 0.25-0.3 % off the standard clocks (below); a sink that checks N/CTS against its table instead of regenerating the clock would refuse exactly that.
- The test is walked with the noise on **both** channels (V0), then V0 **left only** and **right only** (S4), then V1-V5: eight questions.
- **The field-by-field comparison with Gideon's encoder was not built.** His FPGA is a binary (`vendor/gideon/fpga` holds the 1541 and some IP; the U64 / U64-II top, its HDMI gateware and constraints are not public). The coordinator's replacement: our packets are decoded and checked against HDMI 1.4 / CEA-861 / IEC 60958 rules (the bench below); what Gideon's *software* says about the original stream is in the last part of this section.

### What was built (file:line)

Gateware, diag core only (register page and build as for T277 part 1; no change to `mono/host` files that the checker compares with `host/`: `tools/check_large_copies.py` ok, the difference is documented in `cores/diag/mono/host/FROM`):

- `cores/diag/mono/host/hdmi_enc/hdmi.v`: input `aud_cfg[4:0]` = {cts_nom, ainfo_off, cts_fix, rate[1:0]} and `rate_nom` (:59-61), `fs_sel` and `cts_fix_calc` (:187-189), the sample tick runs at 48 / 44.1 / 32 kHz (`fs_hz` :278, :286-289); outputs `acr_sent`, `acr_n`, `acr_cts`.
- `.../packet_picker.sv`: V4 = the audio InfoFrame branch is skipped (:169), `sampling_frequency` for the channel status (:64), `acr_sent` (:136, :150).
- `.../audio_clock_regeneration_packet.sv`: N = 6144 / 6272 / 4096 and the samples per CTS measurement 48 / 49 / 32 (:33-34), the CTS sent is the fixed one when asked (:78).
- `.../audio_sample_packet.sv` (own copy of `vendor/icepi/hdmi/`; `SAMPLING_FREQUENCY` became the input `sampling_frequency`, :117), `.../cts_fix_calc.sv` (new: CTS = rate / 1000, / 900 for 44.1 kHz, rounded; a restoring divider on the pixel clock), `mono/host/aud_mon.v` (new: what the encoder sends, as a snapshot in the pixel clock: CTS now / min / max, N, samples per second from the SID side and sent, mode row, VIC, flags), `mono/host/hdmi_out.v` (the ports `aud_*`, the synchronised config, `nom_rate`, `aud_mon`), `mono/build_mono.tcl` (reads the new files, no longer the vendor `audio_sample_packet.sv`).
- Test noise: `mono/layer2_diag.v` (`nz`, 32 bit LFSR in mclk, -18 dBFS, left = low 16 bits, right = high 16; it is the core's audio, so the master volume (F5) applies), registers `0E0-0F5` of `rtl/diag_regs.v` (`AUD_CFG`, `AUD_NOISE`, `AUD_SNAP` (a write takes a snapshot, b0 busy), `AUD_CLR`, the snapshot bytes), wired through `mono/top.v` (`mono/top.v.diff` renewed), declared in `app/gateware.toml` block `aud`, DCAPS b6 (0x7F).
- Cost (yosys `synth_xilinx`, generic, per block): see below.

App, `cores/diag/app/` and `cores/diag/sd/` only (`coreapp/` and `uicore/` unchanged, `tools/check_d24.py` ok):
- `lib/edidaudio.cc` (new): monitor name, the short audio descriptors, the speaker allocation, the HDMI vendor block, from the bytes `video_read_edid` returns (the reader of the bug report, `coreapp/src/corereport.cc` `put_edid`).
- `lib/diagtest.cc`: kind `edid` (S1: `results/edid_<time>.bin` raw + `.txt` hex and decoded), kind `hdmiaudio` (S6: saves the EDID, plays the noise, walks the variants, YES / NO / ESC, writes `results/hdmiaudio_<time>.toml` and `.txt`; the variants are switched off at the end), live page of the question = the snapshot (S3: mode, VIC, HDMI, N, CTS now / min / max, samples per second).
- `lib/portdiag.cc`: two tasks on the home page, "Save the screen's EDID" and "HDMI audio test"; `desc.toml`; `sd/tests/edid.toml`, `sd/tests/hdmiaudio.toml`, `sd/panels/hdmiaudio.toml` (the knobs by hand: noise channel, rate, CTS, audio InfoFrame).

### What the original firmware's software says (read 2026-12-01, `~/Development/1541ultimate`, read-only)

Gideon's FPGA side for the U64 / U64-II is not public, so there is no packet-level comparison. His software tells:

- **Who makes the packets.** `software/u64/u64_config.cc` (MENU_U64_SAVEEDID ~1757, the HDMI check ~2633) uses `I2C_CHANNEL_HDMI` with the address 0xA0 only: that is the DDC (EDID), read through `U64_HDMI_REG` (`DDC_ENABLE`, `HPD`). There is no write to an external HDMI transmitter anywhere in the software; the TMDS and the data islands come out of the FPGA (the Elite II / C64U: GTP transceivers, `hdmi_scan.cc` `U64II_HDMI_REGS`). The first-generation U64 (`software/u64/fpll.cc` `SetHdmiClock`, Altera PLLs) has the same I2C use.
- **EDID save exists in the original** (`MENU_U64_SAVEEDID`): 256 bytes over `i2c_read_block(0xA0, 0, edid, 256)`, saved as `<name>.bin`. Our `results/edid_<time>.bin` is the same thing.
- **The audio clock follows the video PLL, not an independent 48 kHz.** `software/u64/color_timings.cc`: the C64 colour PLL (`fpll.cc` `videoPll`, `setC(4, ct->audio_div)`, the VCO = 50 MHz x (m + frac)) has a fifth output `C4 = audio_div` = 77 (PAL timings) or 80 (the 60 Hz timings). With the table values (PAL: m 18, frac 0xEAB1A83C; NTSC 60: m 19, frac 0xA2E8BA2E) that is 945.839 MHz / 77 = 12.2836 MHz and 981.818 MHz / 80 = 12.2727 MHz; divided by 256 (the usual I2S master clock ratio, not stated in the software) the sample rate is **47.983 kHz (PAL) and 47.940 kHz (NTSC)**. The software never writes a sample rate to the HDMI side. Ours: the SID side delivers 48 kHz from the 81.375 MHz mclk (`mono/top.v` :235) and the encoder sends exactly 48 kHz of the pixel clock (`hdmi.v` :278-289, a sample is repeated or skipped now and then). A sink sees N / CTS of a true 48 kHz in ours and of about 47.98 kHz in the original if its packets carry the PLL ratio; whether they do is not in the software. No variant mirrors this (V2 / V3 are other nominal rates); a "47.98 kHz" variant would need the packets' real contents, which we do not have.
- **The HDMI PLL** (`fpll.cc` `SetHdmiPll`, `hdmi_scan.cc` ~38, ~117): M 24 / N 7 for the PAL timings (audio_div 77), M 33 / N 10 otherwise. It is the HDMI (TMDS) PLL's ratio, selected by the same PAL / NTSC test as the audio divider: the TMDS clock is tied to the colour system, as ours is (`hm_rate`, rows locked to the C64 frame).
- **The pixel clocks are the same off-standard ones as ours** (`hdmi_scan.cc` ~63-68): 720p50 74 434 928 Hz (ours 74 434 572, `hdmi_modes.vh:73`), 1080p50 148 869 856 (148 869 143), 576p50 27 067 270 (27 067 117), 720p60 74 034 804 (74 035 605), 1080p60 148 069 608 (148 071 211), 480p60 25 126 964 (25 125 345): within 11-64 ppm. **V5 therefore cannot be the difference to the original**: the original sends a CTS for the same non-standard clock. V5 stays as a test of the sink's table.
- **AVI InfoFrame fields the software writes** (`hdmi_scan.cc` :96-97, registers `VID_A`, `VID_R`, `VID_M`, `VID_Y` of `t_video_timing_regs`, `software/system/u64.h` :180-203): 4:3 modes A = 1, R = 9, M = 1, Y = 0; 16:9 modes A = 1, R = 10, M = 2, Y = 1 (the names are the AVI fields A active format info, R active format aspect, M picture aspect, Y colour; their meaning in the closed gateware is not in the software). Ours: AVI with no active format (A = 0), picture aspect M, RGB. That is a difference in a video InfoFrame, not an audio field. No audio InfoFrame, no channel status bit and no sample-rate register is written by the software.
- **Conclusion for the variants:** nothing in the software names an audio setting we do not have as V0-V5. The original's sample rate is 47.98 / 47.94 kHz of the PLL (not 48 kHz exactly); that would be the thing to compare if the board shows that none of V0-V5 gives sound.

### The stream against the standards (S5; bench `cores/diag/sim/hdmiaudio/run.sh`, ci/sims.txt `diag_hdmiaudio`)

`tb_hdmiaudio.v` (a copy of the host's `host/sim/hdmi_enc/tb_hdmi_enc.v` with the variant checks) decodes the TERC4 data islands of the diag copy of the encoder in the rows 720p50 (mode 1, gear 2) and 1080p50 (mode 2, gear 1), for the six `aud_cfg` values; `tb_audregs.v` checks the register page. What is checked, per variant: the guard bands and preambles (island preamble at cx 4-11, guards at 12-13 and behind the last packet, the island ends before the video preamble), the BCH parity of every header and subpacket, the ACR (N of the rate; the four subpackets equal; CTS x 128 x fs / N = the pixel clock within 100 ppm, or the CTS the variant says), the audio sample packets (words without gap or repeat, number per frame, valid / user bits 0, subframe parity), the **IEC 60958 channel status over a block of 192 frames, bits 0-39, left and right** (consumer, PCM, no copyright asserted, no pre-emphasis, category 0, channel 1 / 2, the sampling frequency code 0010 / 0000 / 0011, 24 bit word length 1011, nothing beyond bit 39), the audio InfoFrame (type 0x84, version 1, length 10, checksum, CC = 1, CT / SF / SS = 0 "refer to the stream", the rest 0), the AVI and SPD checksums, and the **snapshot** (`aud_mon`: N, mode, VIC, flags, CTS now / min / max within 2 of the decoded ones, the samples per ms from the source and sent within 1 of the rate). `run.sh` then compares the variants with V0 of the same mode: the AVI and SPD payload checksums are equal in all six; the audio InfoFrame is equal in all but V4 (where there is none); V1 and V5 change only the CTS values (N, the number of ACR and sample packets equal V0); V4 changes only the audio InfoFrame.

Result (this branch, 2026-12-01, `ha_all`): `PASS tb_audregs errors=0 checks=36` and `hdmiaudio PASS: modes 1 2 x 6 variants decoded, every variant changes exactly its field`. The FIELDS lines (what the stream carries; `acr` / `asp` = packets in the checked frame):

| variant (cfg) | mode | N | channel status fs code | ACR | audio packets | audio InfoFrame | CTS (min..max) |
|---|---|---|---|---|---|---|---|
| V0 (0) | 720p50 | 6144 | 0010 | 20 | 239 | 1 | 74434..74435 |
| V1 (4) | 720p50 | 6144 | 0010 | 20 | 239 | 1 | 74435 |
| V2 (1) | 720p50 | 6272 | 0000 | 18 | 220 | 1 | 82705..82706 |
| V3 (2) | 720p50 | 4096 | 0011 | 20 | 159 | 1 | 74434..74435 |
| V4 (8) | 720p50 | 6144 | 0010 | 20 | 239 | **0** | 74434..74435 |
| V5 (16) | 720p50 | 6144 | 0010 | 20 | 239 | 1 | 74250 |
| V0 (0) | 1080p50 | 6144 | 0010 | 20 | 240 | 1 | 148869..148870 |
| V1 (4) | 1080p50 | 6144 | 0010 | 20 | 240 | 1 | 148869 |
| V2 (1) | 1080p50 | 6272 | 0000 | 18 | 220 | 1 | 165410..165411 |
| V3 (2) | 1080p50 | 4096 | 0011 | 20 | 159 | 1 | 148869..148870 |
| V4 (8) | 1080p50 | 6144 | 0010 | 20 | 240 | **0** | 148869..148870 |
| V5 (16) | 1080p50 | 6144 | 0010 | 20 | 240 | 1 | 148500 |

Schedule (the SCHED lines): one data island of 3 packets on every line, from cx 4 behind the active area; the ACR sits in slot 0 (once per 48 / 49 / 32 samples = about 1 ms, 18-20 per frame), the audio sample packets in slot 1 (4 samples each, 12 000 per second) and slot 2, the AVI, SPD and audio InfoFrame once per frame in line 0 (slots 0-2). The channel status block is complete 4 times in a 720p50 frame.

**Deviations from the standards (HDMI 1.4b, CEA-861, IEC 60958-3) found, with file:line:**

1. **The pixel clock of every row is not the standard one** (`cores/diag/mono/host/hdmi_modes.vh:72-80`, `hm_rate`): 720p50 74 434 572 Hz instead of 74.25 MHz (+0.25 %), 1080p50 148 869 143 (+0.25 %), 576p50 27 067 117 (+0.25 %), 720p60 74 035 605 (-0.29 %), 1080p60 148 071 211 (-0.29 %), 480p60 25 125 345 (-0.2 % of 25.175), 800x600 41 051 794 (+2.6 % of 40 MHz), 1024x768 64 995 343, 1280x1024 106 548 910. The CTS is therefore 74434 where HDMI 1.4b Table 7-3 (48 kHz, 74.25 MHz) says 74250: the sent N / CTS give exactly 48 kHz of the real clock, but they are not the row of the table. V5 sends the table's CTS (74250 / 148500): then a sink that regenerates the clock from N / CTS gets 48.12 kHz (+0.25 %). **The original firmware runs the same clocks** (`software/u64/hdmi_scan.cc` ~63-68, within 64 ppm), so this is no difference to Gideon's.
2. **N for 44.1 kHz at 25.2 MHz**: the table says N 7007 / CTS 31250, ours is 6272 for every clock (`audio_clock_regeneration_packet.sv:33`); 6272 is inside the permitted range (128 fs / 1500 <= N <= 128 fs / 300) and the recommended one at 27 / 74.25 / 148.5 MHz. Not a candidate for the 48 kHz stream.
3. **No General Control Packet** (`packet_picker.sv`: types 0 NULL, 1 ACR, 2 audio sample, 3 AVI, 4 SPD, 5 audio InfoFrame only). HDMI 1.4b 5.3.6 needs it only for deep colour and AVMUTE; a source that never mutes need not send it. Sinks that wait for a "Clear_AVMUTE" before they unmute their audio exist; the first board answer decides whether a GCP variant is worth building (not built: not in D2).
4. **Only one audio InfoFrame per frame, in line 0** and the ACR at most once per millisecond: both are inside the "at least once per two fields" and "at least once per" rules; an HDMI 1.4 sink needs no more.
5. **AVI InfoFrame without the active format information** (`auxiliary_video_information_info_frame.sv`, the host's fork: A = 0, PR = 0, RGB): not an audio field. The original writes `VID_A = 1`, an active format aspect and, for 16:9, `VID_Y = 1` (software only; the meaning of the register names in the closed gateware is not known).
6. **Channel status**: the bits are right, the block length was not: found 2026-12-02 (#189), the blocks were 196 frames with two B flags (see "Board answer and the first fix"); fixed in the NES and the diag core only. Consumer PCM, 24 bit, the sampling frequency code follows the variant, clock accuracy level II (bits 28-29 = 0), nothing set above bit 39 (`audio_sample_packet.sv:117-119`).
7. **The sample rate is exactly 48 kHz of the pixel clock** (`hdmi.v:278-289`), the SID side delivers 48.000 kHz of the 81.375 MHz mclk: a sample is repeated or dropped about once in 20 000 (0.005 %), as the host's encoder always did.

Apart from the block length of 6 (found 2026-12-02), no packet of V0 breaks a rule of the standards. The only part that differs from the standard tables is the CTS value by the clock (1), which the original shares.

### Cost

Per block, yosys `synth_xilinx -flatten` (generic, not the Vivado number): `aud_mon` 77 LUT, 26 CARRY4, 296 FF (the 144 bit snapshot, the 28 bit window counter and the CTS min / max / now); `cts_fix_calc` 56 LUT, 12 CARRY4, 85 FF; plus about 40 LUT for the rate / N / CTS muxes in `hdmi.v`, the ACR and the picker, 25 LUT for `nom_rate`, and about 35 LUT, 10 FF for the register page. Together about **230 LUT and 400 FF** in the diag core only (the core does not carry a machine; the pixel-clock paths of the snapshot are the unconstrained ones of `snd_hold`; the pipeline's timing report is the evidence).

### Scenarios

| # | Result |
|---|---|
| S1 | built: task "Save the screen's EDID" and the test `hdmiaudio` write `results/edid_<time>.bin` (the bytes `video_read_edid` returns, the same reader as the bug report) and `.txt`; unit `diagtest` (`test_hdmiaudio`: bytes equal, a screen with no EDID gives the text only). **Board: not run** (needs Alex's two screens). |
| S2 | built: `lib/edidaudio.cc`, unit `test_edidaudio.cc` 20 checks. **The two EDIDs of the unit are constructions byte by byte from the CTA-861 layouts (a television with LPCM + AC-3 + speakers + HDMI vendor block, a DVI monitor), not dumps of real screens: no real EDID was available to this session. The first real ones are the files S1 writes; they should be added to the unit when they exist.** |
| S3 | bench: the snapshot equals the decoded packets (N, VIC, mode, CTS now / min / max, samples per ms) in 720p50 and 1080p50; live in the dialog of the test and in `results/hdmiaudio_*`. Not on the home page (its six media rows are taken) and not at 720p60 / 1080p60 in the bench (the rows 7, 8 are not in the default run; `HDMIAUDIO_MODES="7 8"` runs them). **Board not run.** |
| S4 | built (gateware `layer2_diag.v`, panel `sd/panels/hdmiaudio.toml` row "Test noise", the test's V0 left / V0 right). The noise is not benched in the encoder (the bench feeds a counter as the sample): the register page is (`tb_audregs`, noise bits), the sample words reach the sample packets without gap or repeat (every run). **Board needed: does the noise come out left, right, both.** |
| S5 | bench PASS (above), 2 rows x 6 variants. |
| S6 | built (`run_hdmiaudio`); unit `diagtest`: all eight variants asked, the answers and the snapshot values per variant in the result, the variants reach the registers and are off at the end, ESC stops, a file with no variant / a wrong value is refused with its line. |

### Tester plan (S1, S4, S6 on the board; the #189 reporter's Sony KDL-22S5700, or any screen that is silent)

Needs the build that carries this branch (the diag core `diag.cor` and `SD/cores/diag/` of the package), the Sony and one HDMI lead, the SD card.
1. Start the core Port Diagnostics (the host menu), raise the screen's volume. Home page, task **Save the screen's EDID**: the dialog says "EDID of the screen saved: 256 bytes" (a screen that answers none says so). Take the card out later: `results/edid_<time>.bin` and `.txt`.
2. Task **HDMI audio test**. First dialog: RETURN / YES. For each of the eight variants a page shows the mode, VIC, N, CTS and the samples per second; **say YES if the noise is heard, NO if not**; at V0 left / V0 right only that channel must sound. Give each variant about three seconds (the page waits 1.5 s before it asks). ESC stops (the answers so far are saved).
3. Send `results/hdmiaudio_<time>.txt` and `.toml` and `results/edid_<time>.bin` and a photo of the page at V0 (the 720p / 1080p row it names). A silent screen at V0 and a YES at one variant names the part the Sony refuses; NO everywhere says it is not N / CTS / the rate / the audio InfoFrame, and the next candidates are the GCP and the channel status (not switchable in this build).
4. By hand: task **Open a panel**, `panels/hdmiaudio.toml`, the same knobs live (noise channel, sample rate, CTS, CTS of the standard clock, audio InfoFrame).

### Board answer and the first fix (2026-12-02)

- The tester (#189, Mikey351AU): all eight variants silent on the Sony KDL-22S5700 AND on an LG that plays our cores' sound. So the test
  itself was silent: the diag core's menu is always open, the app's freeze sets C64_STOP (`coreapp/src/freeze.cc:17`), and `mono/top.v`
  (`c64_mute <= c64_halted | app_s2[1]`, then `snd_l/r` 0) muted the noise before HDMI and I2S. S4 was never run on the board before the
  build shipped. Fix: in the diag core's `mono/top.v` the app's stop no longer mutes (`c64_mute <= c64_halted`; `mono/top.v.diff` renewed).
- The tester's finding, read in the code: `packet_picker.sv` tested the current value for the wrap (`frame_counter <= frame_counter + 4;
  if (frame_counter >= 192) frame_counter <= frame_counter - 192`, non-blocking), so the counter reached 192 and `audio_sample_packet.sv`
  (`aligned = fc + i`, minus 192) set the B flag again at frame 192: every channel status block was 196 frames with two B flags 4 frames
  apart. His patch wraps on the new value (`>= 188`: `- 188`, else `+ 4`). The same code is in all 16 copies (host, vendor, every mono
  core) and in TRX64-Ultimate's `cores/icepi/hdmi/packet_picker.sv:109-111`.
- Board here (Alex, 2026-12-02): a Sony KDL-32EX700 plays the A1200's and the Kawari core's sound with the old code, so it does not show the
  fault; only the reporter's Sony can. (The A1200 showed no picture on that Sony at first; unplugging and plugging the HDMI cable again
  gave the picture: a separate observation, not followed here.)
- Decision (Alex, 2026-12-02, translated: "then build only the NES and the diag core with his patch on one branch. NES plays sound here too.
  I test the NES and the diag core first before we give it to him"): the patch in `cores/nes/mono/host/hdmi_enc/packet_picker.sv` and
  `cores/diag/mono/host/hdmi_enc/packet_picker.sv` only; the host and the other 14 copies stay until the reporter's Sony plays the NES.
- Bench `diag_hdmiaudio` (`cores/diag/sim/tb_hdmiaudio.v`) now checks the B flag spacing: exactly 192 frames between two B flags, and at
  least two B flags seen (before, each B flag restarted the block, so 196-frame blocks passed).

### Board pass (2026-12-04, Alex) and the reporter's answer

- The reporter (#189, Mikey351AU, 2026-12-03 23:35 UTC): "I have just built the NES core with the audio patch, and I can confirm that the
  Sony KDL-22S5700 now has sound." The 192-frame block (the B flag spacing) is the cause of #189.
- Board, diag core `934c1905` (this branch), 1080p50, one screen (the EDID names it "Elgato": LPCM 2 channels, 32 / 44.1 / 48 kHz, 16 bit,
  front left/right, TMDS limit 225 MHz). Report `results/hdmiaudio_20261204-080616.txt` and `edid_20261204-080616.bin` (256 bytes):
  8 of 8 variants asked, the noise heard at 8 (V0 both, V0 left, V0 right, V1, V2 44.1 kHz, V3 32 kHz, V4 no audio InfoFrame, V5 the standard
  clock's CTS). Live values: N 6144 / CTS 148869 (min 148869, max 148870) at 48 kHz, N 6272 / CTS 165410 at 44.1 kHz, N 4096 / CTS 148869 at
  32 kHz, V5 CTS 148500; each is the pixel clock 148.869 MHz x N / (128 fs). Samples per second: 48003 from the SID side, 48000 / 44100 /
  32000 sent.
- Second screen, the same day: Alex's Sony KDL-32EX700 (EDID "SONY TV": LPCM 2 channels 32 / 44.1 / 48 kHz 16 / 20 / 24 bit, AC-3 6
  channels, physical address 4.0.0.0, 30-bit colour), 720p50 (VIC 19). Report `hdmiaudio_20261204-081314.txt`, `edid_20261204-081314.bin`:
  8 of 8 variants heard. N 6144 / CTS 74434-74435 at 48 kHz, N 6272 / CTS 82705-82706 at 44.1 kHz, N 4096 / CTS 74434-74435 at 32 kHz,
  V5 CTS 74250 (the standard 74.25 MHz); the measured pixel clock is 74.435 MHz.
- Alex, 2026-12-04 (translated): "That must be enough, because I simply have no more at home": two screens.
- Close (Alex, 2026-12-04, translated: "it is proven. close the thing and off to integration"): S3 counts at 50 Hz (see §4). S2's real
  EDIDs are proven on the board, not in the unit: the diag core decoded three real screens correctly (Elgato; Sony KDL-32EX700 with LPCM 16 /
  20 / 24 bit and AC-3 6 channels; the reporter's Sony KDL-22S5700 from the #189 archive, the same decode). The unit keeps its two
  constructed EDIDs; the real bytes are not added (their serial numbers would have to be blanked first).
- So: S1 proven (two screens, the bytes written and decoded), S4 proven on the board (left, right, both), S6 proven (the run, the answers,
  the report), S3 at 1080p50 and 720p50 (the scenario names 720p60; not selectable, see §4).

### Not done, and why

- The comparison with Gideon's encoder (its gateware is not public; replaced by the standards check above and the software reading).
- Real EDID bytes in the unit (proven on the board instead, see the close above).
- 60 Hz anywhere (§4).
- The home page shows no live N / CTS (six media rows only): the live numbers are in the test's dialog and the report.
- No variant for the GCP, the AVI active format or a 47.98 kHz stream (not in D2; named in the deviations and in the original's software).
- `diag_co` (the 40-minute co-check of the test runner on the probe engine) was not re-run after the runner got `edidaudio.cc` in its source list; its other benches `diag_pins`, `diag_pot`, `diag_probe`, `diag_avregs` pass (`diag_pins` and `diag_avregs` were red before this change, from T277 part 1: their checks still named the engine's `dg_en` and DCAPS 0x3F / 0x1F; renewed here).
- The EDID reader reads at most two blocks (`app/video/videomode.cc:418`): audio descriptors in a third block read as "no audio" in the report.
- Bench coverage of `cores/diag/sim/hdmiaudio/run.sh`: 720p50 and 1080p50 only (`HDMIAUDIO_MODES`); the 27 MHz rows, VGA and the PC rows of `nom_rate` are not simulated. The run-time rate switch (48 -> 32 kHz, 44.1 -> 48 kHz with the ACR counter past the new END) is covered; `audio_clock_regeneration_packet.sv` restarts its measurement at the first sample after an `fs_sel` change.
- The flag b0 of the snapshot (0F5) is wired to 1: the encoder is built with `DVI_OUTPUT` 0, so the report never says DVI.
- No Vivado, no RISC-V build, no `tools/dev.sh` (the coordinator runs them); timing of the new pixel-clock logic unmeasured.
