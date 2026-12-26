# T364: the Amiga's picture path, made new, with MiSTer's crop

Status: DONE, 2026-12-26: released with version 0.9.0 of both Amiga cores. Core repository: `trx64-mc/amiga` (Amiga 500 and Amiga 1200). Follows T259, T270, T344, T346 and the black rows of #518.

## 1. Problem
- P1 The frame writer (`amiga_fb.v`) was changed about a dozen times in December. Capture, line doubling, weaving, the motion fix, the doubled modes, the black rows and the
  frame's end share one block of registers; each fix touches the others.
- P2 A frame can be lost: "done" is a state that the next frame's start overwrites. The first build of 0.9.0 showed no picture on the board: the black rows of an NTSC frame
  outlasted the vertical blanking, so no frame was ever done.
- P3 There are two copies, 415 and 431 lines, that differ in the pixel's size and in the crop window. Every fix is made twice.
- P4 The Amiga 1200 fills every slice of the XC7A50T; a small addition did not place.
- P5 The picture has a fixed frame around it. MiSTer cuts it per screen mode, and AmigaVision ships the cuts per game.

## 2. Scenarios
- S1 No old lines anywhere: a lower screen after a higher one, NTSC after PAL, interlace pairs of 224 and 225 lines, the doubled modes, a frame without a line, and back.
- S2 Every frame the machine completes reaches the screen or is dropped whole: never a frame with lines of another one, never a picture that stops, also with a slow DDR2,
  with black rows that take longer than the blanking, and at every change of the mode.
- S3 Interlace weave and motion fix, the doubled modes, the picture's place, Freeze and its still, the A/V port: as in 0.8.0, word for word in the buffers.
- S4 Both cores use one source of the writer; both place and close timing on the XC7A50T; the Amiga 1200 has slices to spare.
- S5 Crop: a `Minimig_vadjust.dat` in the shared folder is taken for the running screen mode, at the mode change and when the file changes (AmigaVision writes it per game);
  the picture is cut and scaled to the height of the HDMI mode, 320 x 216 to 1600 x 1080.
- S6 Crop off, no file, no record for the mode, a broken file: the whole picture, as today.
- S7 The setting for it in the core's menu; the person can switch it off.

Proof: S1 to S3 benches against the 0.8.0 writer as reference; S4 the build; S5 to S7 host tests with records made by AmigaVision's own generator rules; then the board.

## 3. Decision
- D1 (Alex, 2026-12-25, translated): "Do we have to refactor the Amiga's picture output? This is the 4th to 6th fix we make." - "Then cancel the build and do it once, clean and
  good."
- D2 (Alex, 2026-12-25): "Maybe MiSTer's crop support along with it?"
- D3 (coordinating session) The contract: **a buffer that is reported done is complete**, all 540 rows of it defined. The writer alone answers for it, because three readers take the
  buffer (the pixel layer, the A/V port, the still of the frozen picture). The other way, a height beside each buffer that every reader honours, was considered and dropped.
- D4 (coordinating session) The structure: capture (window, pixels, sprite bits) - an ordered queue of commands (a line, black rows, end of frame with the buffer's number) - one engine
  that carries them out in order. The end of a frame is a command, not a state: it cannot be lost and needs no blanking. A frame that finds no free buffer is dropped whole at its start.
- D5 (coordinating session) Black rows are written when the picture's shape changes, once per buffer, never at every frame.
- D6 (coordinating session) One file with the pixel's size as a parameter for both cores.
- D7 (coordinating session) Crop as MiSTer does it: 64 records of 16 bytes {mode, hpos, vpos, 0}; the application reads the file and writes the window.
- D8 (Alex, 2026-12-25, translated): "MiSTer crop = parameter under F5: Picture." A row "MiSTer crop" (Off, On) with the picture settings of the core.
- D9 (Alex, 2026-12-25, translated): "a small memory area ... just a few bytes, and the app reads that"; "the detour over the file system is spaghetti." The application takes AmigaVision's
  crop table out of the shared folder's window while the Amiga writes it and keeps it in memory; it does not read the file from the medium. AmigaVision itself stays as it is: it knows only
  the file, so the way into the window is still its write to `MiSTer:Amiga_vadjust.dat`.

## 4. Out
- MiSTer's adjustment by keyboard in the menu (the file and AmigaVision's own tools make the records).

## 5. Built
- Built in trx64-mc/amiga, branch `shared-folder`. **Board, 2026-12-26 (Alex, Amiga 1200, Board Test page): PASS**: a game started from AmigaVision fills the screen's height.
  The picture, the black area below it, interlace and the Amiga 500 were a PASS on 2026-12-25.
