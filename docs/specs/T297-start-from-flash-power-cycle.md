# T297 — A large core starts from the flash after a power cycle; a core already in the flash is not read or written again

**Status:** PROPOSED (2026-12-11, Alex, after issue #315 and two board videos).
**Repo:** TRX64U-MultiCore — the host application (`host/app/lib/legacy.cc`, `host_core.cc`, `hostui.cc`), the boot ROM
(`host/bootrom/bootrom.c`) where a record of our own large cores needs it.
**Number:** T297 (registry: `TODO.md`).
**Origin:** issue #315 (Elrondo46, 0.3.1: "Slow and Strange cold start of the original FW", expected "A start like 0.3.0").
Alex, 2026-12-11, two videos of the board (translated): starting Commodore 1.2.1 after another core "totally unacceptable",
after 1.2.1 itself still slow; "Before, this was much faster ... in the direct boot it takes 8 seconds at most".
**Depends on:** T290 (the one-shot record and the ESP32 power cycle), T115 (the flash copy of a full bitstream).
**Release:** 0.3.2 (Alex, 2026-12-11, Q2).

---

## §1 The problem

Alex starts Commodore 1.2.1 from the boot menu (F1, RETURN). Measured from his videos (one frame a second, the step and the
percentage read off the start panel) and matched to the code of `legacy_stage` and `legacy_fast_arm`:

After another core (video IMG_0622, 75 s from RETURN to BASIC):

| s | what the host does | code |
|---|---|---|
| 13 | bitstream and application read from the SD card | `legacy_stage`, `sv_read` |
| 3 | flash copy compared: it holds the other core | `check_scratch` |
| 12 | bitstream read from the SD card a second time | `reread`: the copy in RAM is patched (T290 D3), so it is proven by a second read |
| 19 + 3 | bitstream written to `/Flash/legacy/fullcore.bit`, checked | `write_scratch`, `check_scratch` |
| 11 + 2 | application written to `/Flash/legacy/fullcore.app`, checked; the panel shows "Bitstream into the flash drive" again | `legacy_fast_arm`, `write_file` reports `STEP_DECOUPLE` |
| ~7 | one-shot record, ESP32 power cycle, the boot ROM starts the firmware from the flash | `legacy_fast_oneshot` |

After 1.2.1 itself (video IMG_0623, 22 s): 13 s reading and checking, 2 s, ~7 s power cycle. Both files are already in the flash
and their stamp matches; the 13 s are spent anyway.

The direct boot runs the same sequence (`direct_run` → `hc_start_sequence`, `HC_START_DIRECT`) and takes about 8 s by Alex's
measure. Its progress hook (`dr_progress`) only looks at the keys; the menu's (`progress` → `start_screen_update` →
`trx_lv_handler`) redraws the start panel up to ten times a second in the same task, and an LVGL pass on this board takes up to
2-9 s (startlog.txt: "longest pass 2030 ms", "9150 ms"). Not measured yet: the menu's and the direct boot's staging time side by
side.

Parts:
- **P1 The core is in the flash already.** The host still reads the SD card and checks under a redrawing panel (13 s of 22 s).
- **P2 The core is not in the flash.** The bitstream is read twice; the application write is shown under the bitstream's label.
- **P3 Our own large cores.** They start by IPROG from the flash copy without a power cycle; the record is armed for a vendor
  firmware only (`legacy_fast_arm`: `!cfw_vendor` refuses). Alex wants every large core started the same way.
- **P4 The start panel** redraws while the host copies, in the same task.
- **P5 One place in the flash drive.** `/Flash/legacy` holds one core (on the board now: `fullcore.bit` 1,735,605 bytes,
  `fullcore.app` 1,298,176 bytes), so nearly every change of core writes about 3 MB.

## §2 Scenarios — to be written with the design

Each part gets a board step with a timed video or a start-log line; the flash operations (P1 trust, P2 copy) get a negative
control (a damaged `fullcore.bit` is found by its CRC and copied again).

## §3 Decision

- **D1 (Alex, 2026-12-11, the flow, translated).** "1a) the core was not in the flash: progress bar with 'copying core to
  flash...'; 1b) the core was in the flash already: straight to 2); 2) power cycle with direct boot." Before that: "set the boot
  record in the flash from the host menu and then power cycle is great. We should do that every time, for all cores."
  Read with the code: "in the flash already" is proven by the stamp and the CRC of both files (T115 D10 guard), read from the
  flash, not the SD card; 1a reads the SD card once (the SHA-256 checked before the patch) and draws the panel at most twice a
  second.
- **D2 (Alex, 2026-12-11, the DFX cores).** "They stay ICAP but have to move; open issues for 0.3.5, one per core." The six DFX
  cores keep loading through the ICAP until each is a large core (T284 P2): #317 atari800, #318 apple2, #319 ddt_novic,
  #320 coleco, #321 ti99, #322 defender.

Open, one at a time:
- **Q1** How many cores the flash drive keeps (P5): measured first (the largest free run of clusters, not the sum).
- **Q2** In which release. Answered (Alex, 2026-12-11, translated, asked whether T297 goes into 0.3.2): "I did say YES, please, ICAP for
  now": 0.3.2.

## §4 Deliberately out

- The DFX cores (D2): no flash copy, no power cycle; they move to large cores under their issues.

## §5 Built, measured, found

Nothing built yet.
