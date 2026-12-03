# Defender (experimental port)

Williams Defender (1980) for TRX64U-MultiCore, a layer-2 (DFX) core, ported by OldMan2525 (PR #210), in this repository since T282. The machine is Dar's from
MiSTer Arcade-Defender (`rtl/src`, changes and licence terms in `rtl/NOTICE`); the glue is ours (`rtl/trx`).

## State
- Simulated (GHDL, `sim/tb_def_core.vhd`): ROM download and read-back through the host's ROM aperture mapping, a 6809 test program
  from the reset vector, 60 Hz frames of 304 x 240 into a DDR2 model.
- Played on the C64U by its author at host 0.2.0 (PR #210). Built on this tree's host (0.3) in the matrix run 47075832494: WNS +0.075 ns, WHS +0.044 ns, no failing endpoint. The board (T282 S11) is open.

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
| `app/` | the core's own SDK app (T282): `sdk.toml`, `gateware.toml` (TOML A), `desc.toml`, `lib/defender.cc`, `tests/` |

## Synthesis check (VM)
    cd ~/defender-trx64u
    docker run --rm --user "$(id -u):$(id -g)" -e HOME=/tmp -v ~/defender-trx64u:/w -w /w/host vivado-env:2024.1 vivado -mode batch -nojournal -nolog -source /w/cores/defender/synth_check.tcl 2>&1 | grep -E "ERROR|CRITICAL|=== |Finished Synth"
    rm -rf ~/defender-trx64u/defender-synth-out
