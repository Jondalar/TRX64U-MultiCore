# T275 — The diag core tells why a screen plays no HDMI sound: it reads what the screen takes, shows what is sent, plays a test noise, and switches the stream's audio variants until the screen plays it

**Status:** PROPOSED (2026-11-30).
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

## §5 Build notes

None yet.
