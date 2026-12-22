# T344 — DBLPAL, DBLNTSC and Multiscan screens fill the picture on both Amiga cores

**Status:** IN PROGRESS (2026-12-22).
**Repo:** trx64-mc/amiga (frame writer, register block, `top.v` of both cores, the A1200's descriptor). No SDK change, no host change.
**Number:** T344.
**Origin:** issue #433 (@cberthe067, 0.3.4, A1200, AmigaVision). Alex, 2026-12-22: as T343.
**Depends on:** T97 5.10 (crop window), T270 (interlace), T259 D8 (the 50 / 60 Hz test), T336.
**Milestone:** M3.

---

## §1 The problem

AmigaVision's menu in DBLPAL shows half the horizontal resolution and double the height; only the upper half fits. The chipset does the mode (the beam counter has the
programmable registers). The frame writer `amiga_fb.v` does not: it assumes a 15 kHz line.

| | PAL hires | DBLPAL | what `amiga_fb` does |
|---|---|---|---|
| line | 227 colour clocks | about half | - |
| pixel of a 640 wide screen | 2 ticks of 28 MHz | 1 tick | takes every second one: 320 of 640 |
| lines of a frame | 312 | over 400 | takes 270 and writes each twice: the upper half, double height |

- **P1 Width:** every pixel of the line. **P2 Height:** every line once, up to 540.
- **P3 Place:** the driver moves the blanking, so the fixed origin of the crop window is wrong.
- **P4 Rate:** `top.v` calls everything with 288 lines or more 50 Hz; DBLNTSC and Multiscan are 60 Hz with more lines.
- **P5 Nothing else moves:** PAL, NTSC and interlace write what they wrote.

## §2 Scenarios

| # | Solves | Scenario | Test |
|---|---|---|---|
| S1 | P1, P2 | A stream of short lines (1 tick a pixel, 573 lines) lands 1:1 in the buffer: column x is tick x, row y is line y, 540 rows, each written once, no overrun | `cores/amiga/sim/run_fbdbl.sh`, both cores' `amiga_fb` |
| S2 | P3 | The middle of the display window is the middle of the picture for two blanking settings; a window near the edge stays inside the stream | the same bench |
| S3 | P5 | 15 kHz frames before and after a doubled one are written as before | the same bench, `run_fbweave.sh`, `run_fbntsc.sh`, `run_madi.sh`, `run_fbeq.sh` |
| S4 | P1-P3 | The real beam counter (`agnus_beamcounter.v`), programmed over its registers as a monitor driver does, in front of the frame writer | `run_fbdbl.sh` (the same bench) |
| S5 | P4 | 573 lines is 50 Hz, 478 and 525 are 60 Hz, 312 and 262 as before | the same bench (the rate is a module of its own) |
| S6 | area | Both bitstreams meet timing | CI |
| S7 | P1-P4 | A1200: Workbench 3.x with the DblPAL and DblNTSC monitors, and AmigaVision's menu in DBLPAL: full width, full height | board (Alex) |

## §3 Decision

- **D1 A doubled frame is recognised from the registers:** BEAMCON0 VARBEAMEN, HTOTAL below 160 colour clocks and VTOTAL of 400 or more. Latched at the start of a frame.
- **D2 In a doubled frame** a pixel is one tick and a line goes to one row; interlace is not woven.
- **D3 The gateware places the window.** 720 x 540 around the middle of the display window, from the display window and the blanking stops: source tick = 4 x (DIW - (HBSTOP - 11)),
  source line = DIW - (VBSTOP + 2). The offsets 11 and 2 are what the PAL and NTSC origins of T97 / T316 give (182 / 2 = 102 - 11 - 0; 27 = 25 + 2; 22 = 20 + 2).
- **D4 The application sees a standard window.** While a doubled frame runs, the A1200's DIW registers read as the PAL standard window, so the crop service keeps the full picture; bit 7 of
  STATUS reads 1. On an NTSC machine the service would cut the height to 460 rows: the core then hands it the PAL record.
- **D5 The rate:** fewer than 288 lines is 60 Hz, as before; from 400 lines on, fewer than 550 is 60 Hz.

## §4 Out

- Super hires in a 15 kHz line (1280 pixels): the buffer is 720 wide. It shows every second pixel, as today.
- Super72 and Euro36 / Euro72 with 800 and more pixels, and doubled interlaced screens (1024 lines): larger than the buffer. Euro72 with 640 pixels is a doubled frame by D1.

## §5 Built

- 2026-12-22: `amiga_dbl.v` (the mode, the window, the rate), `amiga_fb.v` of both cores, STATUS b7, both apps. S1 to S5: `run_fbdbl.sh` passes for both cores: DBLPAL with two blanking settings, a
  window at the left and one far to the right, DBLNTSC, PAL before and after. S3: `run_fbeq.sh` finds every write of the old modes equal to the frame writer before T270.
- Rows without a line (DBLNTSC has 447) are written black at the end of the frame. The bench found the first version, at the start of the frame, losing lines.
- In the one frame in which the mode changes some lines can be lost. The A500 on an NTSC machine shows all 540 rows in a doubled mode, too.
