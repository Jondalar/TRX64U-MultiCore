# Defender (experimental port)

Williams Defender (1980) for TRX64U-MultiCore 0.2.0 (OldMan2525's fork), a layer-2 (DFX) core. The machine is Dar's from
MiSTer Arcade-Defender (`rtl/src`, changes and licence terms in `rtl/NOTICE`); the glue is ours (`rtl/trx`). Private work in progress:
not submitted upstream.

## State
- Simulated (GHDL, `sim/tb_def_core.vhd`): ROM download and read-back through the host's ROM aperture mapping, a 6809 test program
  from the reset vector, 60 Hz frames of 304 x 240 into a DDR2 model.
- Not yet run in Vivado or on the C64U: utilisation (estimate ~22 of 40 BRAM tiles, 6-8k of 13.6k LUT), timing, sound, colours, keys.

## ROM
`defender.rom`, 36,864 bytes, in `cores/defender/roms/` on the stick. Build it from your own MiSTer MRA and MAME set:

    python3 cores/defender/tools/make_defender_rom.py "Defender (Red Label).mra" defender.zip defender.rom

## Controls
SPACE / fire: fire. Joystick left/right: thrust that way (reverses first). `.` thrust, `,` reverse. A / Z or joystick up/down: up/down.
B smart bomb, H hyperspace, 1 / 2 start, 5 or F7 coin, F1 advance, F3 auto up, F5 high-score reset.

USB pads (two players; Map buttons, pad 1/2 in the menu remaps): A fire, B smart bomb, Y hyperspace, LB reverse, RB thrust,
Start = start 1, Back = coin, stick or D-pad to move (left/right thrust that way, reversing first). Reverse from a direction is
sent as repeated presses until the ship turns.

## Files
| Path | What |
|---|---|
| `rtl/src` | upstream, patched by `tools/patch_upstream.py` (exact-count edits) |
| `rtl/trx` | `def_core` (top), `def_glue` (6 MHz enables, window, inputs, audio, idle raster), `def_regs`, `def_pixw` |
| `layer2_defender.v` | generated from `cores/vc20/layer2_vc20.v` by `tools/gen_layer2_defender.py` |
| `core_sources.tcl`, `synth_check.tcl` | Vivado recipe and the standalone OOC check |
| `tools/register_defender.py` | the registration edits outside `cores/defender` (idempotent) |
| `coreapp/cores/defender.cc`, `defender_regs.h` | the app descriptor (outside this folder) |

## Synthesis check (VM)
    cd ~/defender-trx64u
    docker run --rm --user "$(id -u):$(id -g)" -e HOME=/tmp -v ~/defender-trx64u:/w -w /w/host vivado-env:2024.1 vivado -mode batch -nojournal -nolog -source /w/cores/defender/synth_check.tcl 2>&1 | grep -E "ERROR|CRITICAL|=== |Finished Synth"
    rm -rf ~/defender-trx64u/defender-synth-out
