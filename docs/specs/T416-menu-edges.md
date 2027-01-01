# T416 — We tell the screen to show every pixel, and the manual says what to do when it still cuts the edges

**Status:** ON HOLD (2027-01-01): only the line in the manual (D3) is in 0.4.1. The change of the HDMI packet (D1, D2) is built on the local branch `t416-scan-info` and stays out: the reporter had changed the monitor, with values set by hand for the old one. Alex, 2027-01-01, on the open list of 0.4.1 with this item in it, translated: "Go? Build."
**Repo:** TRX64U-MultiCore (host gateware, its bench, the manual); trx64-mc/sdk-foundation (the shared host block); each core's own copy with its next bitstream. No application change.
**Number:** T416.
**Origin:** #561, seen by mrr19121970 in #511 on 2026-12-29 (XC7A100T, 0.4.0-rc1): top line, key line, left and right side of the host menu are cut off.
**Depends on:** nothing. Replaces T391 D3 ("ask first, build nothing yet"). Independent of T390.
**Milestone:** M3, 0.4.1.
**Architecture:** PASS (2027-01-01), notes in §5.

---

## §1 The problem

The person wants to read the whole menu. On their screen all four sides are missing. They see no version chips and no key line.

**What we know**
- Not known: the screen, the `Picture` value, whether the screen's own setting helps. The comment says "see photo", but no photo is attached. No later comment from them.
- Another XC7A100T board with the same build (`0.4.0-dev+da63bdac`) shows all four edges on a Dell monitor (photo in #511, 2026-12-29). So neither the build nor the 100T cuts the menu.
- All four sides cut means enlarged. A wrong sync position would move the picture: one side cut, the other black.
- It was seen here too: a core's menu about 16 output pixels too large on all four sides on one monitor (T118 §1), with an encoder input measured as exact (T118 §5); and 576p cut left, right and bottom on Alex's HDMI monitor (T259, D17).

**Conclusion:** the screen overscans a correct picture. Very likely, not proven for this screen.

**P1 We do not tell the screen that it must not overscan.** The AVI InfoFrame has two bits for it (S1:S0: 00 no data, 01 overscan, 10 underscan, which is what a computer sends). We send 00.

| Field | Sent today, host and all cores | Where |
|---|---|---|
| Scan information S1:S0 | 00, no data, every mode | `host/hdmi_enc/auxiliary_video_information_info_frame.sv:10`, sent in `:53`; nothing overrides it (`packet_picker.sv:123-126`) |
| Active format | A = 0, not present | same file `:8`, `:53` |
| IT content | 1, content type 00 (graphics) | `host/hdmi_out.v:243`, `:55`, `:57` |
| VIC / aspect | 576p 17, 720p 19 / 4, 1080p 31 / 16, 480p 1; 4:3 or 16:9. PC modes: 0, none | `host/hdmi_modes.vh`, `hm_row`, `hm_aspect` |

With a television VIC and "no data" the choice is the screen's. IT content asks for unfiltered pixels; it does not say "do not enlarge". Linux sends S = underscan for every mode (`drm_hdmi_avi_infoframe_from_display_mode`, v6.12). Nothing we send asks for overscan. The cores' copies of the encoder in all core repositories have the same two values.

**P2 The menu has no margin in some modes.** `trx_canvas_for` (`app/video/trxcanvas.h:24-41`) centres the canvas at a whole factor; top bar and key line lie on its edge.

| Picture | Canvas, factor | Black left / right | Black top / bottom |
|---|---|---|---|
| 1920 x 1080 | 960 x 540, 2 | 0 | 0 |
| 1280 x 720 | 960 x 540, 1 | 160 (12.5 %) | 90 (12.5 %) |
| 576p | 720 x 540, 1 | 0 | 18 (3.1 %) |
| 480p | 640 x 480, 1 | 0 | 0 |
| 800 x 600 | 800 x 600, 1 | 0 | 0 |
| 1024 x 768 | 960 x 540, 1 | 32 (3.1 %) | 114 (14.8 %) |
| 1280 x 1024 | 960 x 540, 1 | 160 (12.5 %) | 242 (23.6 %) |

So the reporter most likely runs 1080p (or 480p / 800 x 600), and **1280 x 720 already is a menu with a margin**, on today's release.

**P3 Cores.** Their menu uses the same function and is cut in the same way (`coreapp/src/video.cc:190-208`). A core's own picture is cut only where it reaches the edge: `Fill` always, `Fit` on at least two sides, `Integer` only when the factor happens to fill the frame. The start-up splash is not affected: its text and bar stand in the middle (`app/view/trxview.cc:2195-2205`).

**P4 The person finds no help.** The manual does not mention it.

## §2 Scenarios

| # | Solves | Scenario | Proof |
|---|---|---|---|
| S1 | P1 | In all nine modes the AVI InfoFrame says S1:S0 = 10; checksum, VIC, aspect and everything else are as before | `host/sim/hdmi_enc/run.sh`, one check more beside the colour format (`tb_hdmi_enc.v:266`); the same line in `host/sim/hdmi_out` |
| S2 | P1 | The monitor here that cuts 576p: a photo with today's host and one with the new host, same monitor setting. Shown whole = the bits work on this screen. Still cut = noted, not a failure of the build | Alex, board |
| S3 | P1 | 1080p50, 1080p60, 720p and 576p show picture and sound as before, also through the capture device of T390 | Alex, board |
| S4 | P2, P4 | The reporter sees all four edges, by the new host, by the screen's setting, or with `1280 x 720`; we note which | reporter, #511 |
| S5 | P3 | A core built with the new block shows its whole menu on the screen of S2, if the host did | Alex, board, one core |

No negative controls: no flash, no persistence.

## §3 Decision

- **D1** `SCAN_INFO` becomes `2'b10` in the host's `auxiliary_video_information_info_frame.sv`, with its `.diff` against the vendor file. One constant, every mode, no logic, no register, no setting. The same in the foundation's `large-core-host` block and its variants with an own copy.
- **D2** The host gets it with its 0.4.1 bitstream (both FPGAs). Each core gets it with its **next own bitstream**; no core is rebuilt for this.
- **D3** The manual gets one row in chapter 15: *The edges of the menu are cut off | The screen enlarges the picture (overscan) | Set the picture size of the screen to `Just scan`, `Screen fit`, `1:1`, `Full pixel` or `PC`. If it has no such setting: F8, `Picture`, `1280 x 720`; the menu then has a black margin.* This is also the answer for today.
- **D4** No promise: a screen may ignore the bits. Then D3 is the way.

**What lost**
- Scale the menu to about 95 % at 1080p (1824 x 1026; application only, the layer takes any size through `PX_OSIZE` and can smooth): factor 1.9 makes text soft, and it breaks Alex's rule "a whole-number factor only, never fractional" (T107, 2026-10-30). Also for everybody, although most screens are fine.
- The same at 576p, 480p, 800 x 600: the layer does not smooth when it shrinks (`host/pix_layer.v:302-303`), about one pixel column in twenty is dropped, 14-pixel text breaks. It would need a canvas near 608 x 456 and a new check of every page.
- Lay the 1080p menu out on 912 x 512 at factor 2: sharp, but every width below 960 switches to the compact layout (`app/view/trxview.cc:94`); a UI task of its own.
- A `Menu size` row in F8 that the cores inherit like `Sync pause` (T395): a setting, and the sizes above behind it. Only if Q2 says so.
- Also send the active format (Linux does): a second change in the same packet, and it says nothing about overscan.
- Read from the EDID whether the screen overscans: shows the cause, repairs nothing.

## §4 Out (for Alex to confirm)

- A margin or a size setting for the menu (Q2).
- `trx64u.cor` and `trx64uk.cor`: their bitstream is TRX64-Ultimate's; its encoder has the same value (`designs/c64_basic/hdmi_enc`). A note to that repository.
- Overscan of a tube on the A/V port (T259 D17, D23).
- The other InfoFrame points of #564.

## §5 Decisions taken while building

- **Architecture review (2027-01-01, PASS with notes).** The value sits in bits 1:0 of data byte 1 and is covered by the checksum. Only the host's two bitstreams (50T, 100T) are rebuilt.
- **S5 waits.** The core releases of 2026-12-31 were built before this change, so host 0.4.1 sends the bits and the cores' menus do not, until a core gets its next bitstream.
- **Diag** (`cores/diag/mono/host`) keeps its copy until it is built for another reason.
- **S2:** the cut can come at random per start (T118), so each host is started two or three times.
- Foundation: the shared host block, its `c128` variant, the reference machine `ddt-mandelbrot`, and the diff in `menu-host`. No kit release for it; the next one takes it.

## §6 Questions

1. D1 goes into the host's 0.4.1 bitstream without waiting for the reporter: the coordinator's reading of Alex's go (2027-01-01).
2. Open, for Alex: if a screen still cuts the edges and has no setting of its own, 1 = `1280 x 720` is the answer and nothing more is built; 2 = a `Menu size` row in F8, as a spec of its own. Until he says otherwise: 1.
3. Settled (2027-01-01): Alex asked the reporter directly. The monitor had been changed and the values were set by hand, so `Picture` still held the value for the old one. No question is posted.
4. Settled (2027-01-01): D1 and D2 stay out of 0.4.1, the coordinator's decision, told to Alex, who said, translated: "OK. Then build on." They come back when somebody has such a screen with `Picture` on `Auto`.

## Proposal for the question to the reporter (not posted)

> Thanks for the report! It looks as if your screen enlarges the picture a little, as many TVs do. Three short questions: which screen is it (TV or monitor, make and model)? Which value does F8, `Picture` show? And does it help to set the picture size on the screen itself to "Just scan", "Screen fit", "1:1" or "PC"? If the screen has no such setting, please try `1280 x 720` in F8, `Picture`: the menu has a black margin there. The photo did not come through, so a new one would help too.
