# T270 — An interlaced Amiga screen stands still on HDMI: the frame writer weaves the two fields into one buffer (both Amiga cores)

**Status:** PROPOSED (2026-11-28).
**Repo:** TRX64U-MultiCore — the frame writer and the register block of both Amiga cores (`cores/amiga/rtl/trx/`, `cores/amiga1200/rtl/`),
their `gateware.toml`, `desc.toml` and C descriptor tables. No host change, no `coreapp/` change.
**Number:** T270 (TODO.md table; T268 is taken on another branch).
**Origin:** GitHub Discussion #172 (2026-11-28): "I'm on HDMI output and was disappointed to find that my default Workbench screen
(640x512) is flickery and unusable without reducing the resolution. [...] Might we see this in the TRX64U cores at some point to get a
stable image on Amiga interlace screens?" Alex, 2026-11-28 (translated): "Read #172 from the discussions ... I think that needs a spec."
**Depends on:** T85 (`amiga_fb`), T136 (A1200 32-bit buffer), T97 5.10 (A1200 crop window), T188 / T234 (Frame follow).
**Milestone:** M3.

Open (one line, as in the TODO table): PROPOSED 11-28 (#172), spec only: amiga_fb weaves a field pair into one buffer, F5 Video row; Q1-Q4 open

---

## §1 The problem

The path today, read from the code (both cores alike; the A1200 has its own copies of `amiga_fb`, `amiga_regs`, `amiga_core`):

- **Field.** `lace` is BPLCON0 bit 2 (`agnus_beamcounter.v:157-162`). `field1 = ~long_frame` (`:371`); `long_frame` toggles at every
  frame end while `lace` is set, a VPOSW write sets it (`:341-348`). Our minimig has no scan doubler: `nanomig.v:1575-1583` (A1200
  `:1577-1585`) pass the raw 15 kHz stream with `lace_o`, `field1_o` to `amiga_fb`.
- **Write.** Three buffers of 720 x 540 rows. A500: RGB565, 1440 bytes a row, 1 MiB apart from DDR2 byte 0x01D00000
  (`amiga_core.v:250`, `desc.toml:28-41`). A1200: 32 bit, 2880 bytes a row, 2 MiB apart from 0x04000000 (`amiga_core.v:262`,
  `desc.toml:24-37`). Each field line goes to TWO rows: `row = 2 x line + (lace && field1)` (`amiga_fb.v:123`, A1200 `:141`), then
  `row + 1` (`rep`, `:151`, `:176-179`; A1200 `:171`, `:196-198`). An interlaced screen is shown one field at a time, line-doubled,
  the short field one row lower: bob with the half-line offset.
- **Buffers.** A field takes a buffer at its start (`fwb <= wb_idx`, `amiga_fb.v:85`) and reports it at its end (`frame_done_tgl`,
  `:129-133`). `amiga_regs.v:203-215` picks the next buffer (not shown, not committed, not latest); `:239-240` make the finished one
  `latest` and step `frame_seq`. The app writes it to PX_BACK at every `frame_seq` step (`coreapp/src/video.cc:315-331`); the pixel
  layer flips at its next frame start.
- **Show.** `pix_layer.v` (the two cores' `mono/host/` copies are equal) shows the 720 x 540 rows scaled to PX_OSIZE (`:205-209`):
  1440 x 1080 at 1080p, each row on two output lines (nearest). It has no field input. Vertical smoothing only for RGB565 or a source
  of at most 512 pixels (`:273`): none for the A1200's 720-pixel buffer.
- **Frame follow.** The same toggle is the core event of T188: `amiga_core.v:314` `frame_done_o` -> `layer2_amiga.v:310` ->
  `mono/host/top.v:1419` -> `hdmi_timing.v:56,127`: one event per field.
- **Options today.** The base rows of F5 Video are Picture, Analog, Scale, Smoothing, Frame follow (`coreapp/base_ui.toml:51-84`);
  the Amiga records add none (`desc.toml`). Nothing about interlace.

Example: Workbench 640 x 512 PAL interlace. A one-pixel line (a window border, a serif) is in one field only. With bob it is on the
screen in every second HDMI frame: 25 Hz flicker over the whole desktop.

- **P1** A still interlaced screen flickers on HDMI (each field shown alone).
- **P2** A moving interlaced screen: a still picture costs something on motion (combing, or half the lines); the person chooses.
- **P3** Non-interlaced screens (nearly every game) stay exactly as today.
- **P4** Frame follow counts one core event per field and must keep doing so.
- **P5** The setting: F5 Video, both cores, generic TOML (T192 D24).
- **P6** Area, timing and DDR2 traffic of both cores.

## §2 Scenarios

| # | Solves | Scenario | Test | Where it runs |
|---|---|---|---|---|
| S1 | P1 | A500, Workbench in 640 x 512 interlace, HDMI 1080p50 and 576p50, setting On: the desktop stands still, text sharp, diagonals not jagged (jagged = fields swapped) | photo, Alex | board |
| S2 | P1 | The same on the A1200 (Workbench 3.1, PAL HighRes Laced) | photo, Alex | board |
| S3 | P1 | `amiga_fb` gets two synthetic fields (lace 1, field1 0 then 1, every line its own colour): even rows hold the long field, odd rows the short one, each row written once; `frame_seq` steps once per pair; field1 equal twice in a row (LOF set by VPOSW) is written as today | `cores/amiga/sim/run_lace.sh` (new, verilator, both copies, seconds) | sims tier 2 |
| S4 | P2 | A Workbench window dragged, the pointer moved, setting On: combing on moving edges, new content 25 times a second, no torn frame; Off: today's picture. Alex says which is the default | by eye, Alex | board |
| S5 | P3 | lace 0, and lace 1 with the setting Off: the new `amiga_fb` writes the same (address, data) stream as the old one on the same stimulus; `frame_seq` steps once per field | `run_lace.sh` | sims tier 2 |
| S6 | P3 | A non-interlaced game (Pinball Dreams) on both cores, setting On: as before | by eye | board |
| S7 | P4 | `frame_done_o` toggles once per field in a woven screen too (S3's bench); Workbench interlaced with Frame follow On keeps picture and sound | `run_lace.sh`; board | sims, board |
| S8 | P5 | The row is on F5 Video of both cores, stored, applied at once (no reset); desc.toml and the C table agree | `test_descgen` of both apps; ue2emu picture, ux-review | units, ue2emu |
| S9 | P6 | Both cores route, WNS >= 0 | CI `large:amiga`, `large:amiga1200` report lines | CI |

No mutation tests (T174 D5.4).

## §3 Proposed design

- **D1 Weave per field pair in `amiga_fb` (both copies).** With the setting On and `lace`:
  - a long field (field1 = 0) after a short one opens a pair: a new buffer (`frame_start_tgl` as today), each line to row 2k only;
  - the short field (field1 = 1) right after it writes into the same buffer (no new `wb_idx`, no `frame_start_tgl`), each line to
    row 2k + 1 only; at its end the buffer is reported (`frame_done_tgl`);
  - every other field (setting Off, lace 0, field1 equal to the field before, the first field after lace comes on, a field not
    written for VIDEO_OFF) is written as today: its own buffer, both rows, reported at its end.

  The app, the buffer pick of `amiga_regs` and the pixel layer stay as they are; they see one complete frame per pair. The parity
  stays today's `+ (lace && field1)`; S1 checks it.
- **D2 Frame follow keeps one event per field.** `amiga_fb` gets a second toggle `field_tgl` (named `field_done_tgl` before T259 D30) (every field end, as
  `frame_done_tgl` is today); `frame_done_o` (`amiga_core.v:314`, A1200 `:327`) takes it. In a woven screen FRAMES and `frame_seq`
  count pairs: the KPI line of `amiga.poll` shows half; the A1200 crop move (`fbwin.cc:158-165`, three `frame_seq` steps) takes up to
  120 ms instead of 60 ms (its 1 s limit unchanged).
- **D3 Register.** A new byte `am_video.lace_cfg` at 0x0B2 (free in both maps), b0 = weave, taken at once (no commit toggle, two
  flip-flops into `sys_clk` like `joy_cfg`, `amiga_core.v:170`). Not a bit of `am_machine.ctrl`: hold and release
  (`amiga.cc:279,289`) and the crop move (`fbwin.cc:113,152`) write that byte whole. Both `gateware.toml` name it (`tools/rtl_check.py`).
- **D4 The row.** A `[[core_setting]]` with `group = "video"` and `reg_bind = { reg = "am_video.lace_cfg", mask = 1 }` in both
  `desc.toml`, like the PET's video rows (`cores/pet/app/desc.toml:186-197`), and the same entry in the C tables (`amiga.cc:341`,
  `amiga1200.cc:350`), which `test_descgen` compares field by field. Proposed: `Flicker fixer`, Off / On, default On.
- **D5** Off is today's path, byte for byte (S5).

Weighed:
- **Bob** (today): no combing, half the lines, the flicker of P1. Stays as Off.
- **Weave with a flip per field** (each field into its rows of every buffer): new content 50 times a second, but 1.5 x today's writes
  and writes into the buffer on the screen (tearing). Lost to D1.
- **Motion-adaptive:** §4.
- **Minimig / MiSTer.** Read: our minimig has no scan doubler and no Amber module (`nanomig.v:1575-1583`). Well-known, not read
  here: Minimig's Amber is a line doubler (one line buffer, each line twice at 31 kHz), so it cannot weave: weave needs the other
  field, a field memory. MiSTer's scaler (ascal) keeps the picture in DDR3 and offers bob or weave. The Amiga's hardware flicker
  fixers (A3000 Amber, Indivision) keep the last field and weave. D1 is the same: our DDR2 frame buffer is the field memory.

Cost (estimate; no Vivado run):
- **DDR2:** in a woven screen each line is written once, not twice: A500 19.4 MB/s instead of 38.9, A1200 38.9 instead of 77.8
  (720 x 270 x bytes x 50, computed). Non-interlaced unchanged. The pixel layer reads the same.
- **Block RAM, DSP:** none.
- **Logic:** about 30-50 LUT and 15-20 FF per core (pair state, a row flag through the line hand-off, the gated done toggle, the field
  toggle, the register byte, its read slot, the synchroniser). Both are large builds (no pblock).
- **Files:** `cores/amiga/rtl/trx/{amiga_fb,amiga_regs,amiga_core}.v`; `cores/amiga1200/rtl/{amiga_fb,amiga_regs,amiga_core}.v` and
  the fork diffs `amiga_fb.diff`, `amiga_core.diff` (`tools/check_wrapper_fork.sh`); both apps' `gateware.toml`, `desc.toml`,
  `lib/*.cc`; the bench `cores/amiga/sim/run_lace.sh`; the manual's Amiga video section.
- **Picture:** a woven screen changes 25 times a second (+20 ms); combing on motion.

Open questions (Alex, one at a time):
- Q1 Weave per field pair (D1) as the fix?
- Q2 Row name and values: `Flicker fixer`, Off / On?
- Q3 Default On?
- Q4 In T259 P6's full build of the large cores (one build), or a build of its own?

## §4 Out (to decide with Alex)

- **Motion-adaptive deinterlacing** (per pixel, the field before last of the same parity decides weave or bob). It needs a DDR2 read
  path in `amiga_fb` (it only writes today, through `amiga_eport` client A), a second stream as large as the writes on the DDR2 that
  also holds the Amiga's chip and fast RAM, two or three more line buffers, a compare per pixel, and the flip per field that D1
  avoids; there is no reference in our tree. On a still screen (Workbench, paint programs, slide shows) it shows what weave shows.
- **The analogue A/V port** carries the machine's raster as it is, interlace included (T259 D8 as amended, P6). This spec is HDMI only.
- **Other cores with interlaced pictures** (SNES 512 x 448i and others): no generic row; Amiga cores only.

## §5 Decisions taken while building
