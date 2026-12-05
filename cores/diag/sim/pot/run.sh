#!/bin/sh
# T277 S1, S2: the POT measurement block of the diag core (cores/diag/rtl/pot_meas.v, the register page 090-097 of diag_regs.v, pot_pin_mux) against modelled sources
# (cores/diag/sim/tb_pot.v): the SID's rhythm for PAL and NTSC, the count of a modelled 1351 / a paddle / an idle line / a line that never rises on each comparator, the
# no-crossing value, the DIS level and ADJ mode settings, the polarity bit, the pin mux that leaves the probe engine's bank alone while the block is off.
set -e
here=$(cd "$(dirname "$0")/.." && pwd)
root=$here/../../..
out=$here/build/pot; mkdir -p "$out"
rtl=$root/cores/diag/rtl
iverilog -g2012 -I "$rtl" -s tb_pot -o "$out/tb.vvp" "$here/tb_pot.v" "$rtl/pot_meas.v" "$rtl/diag_regs.v" "$rtl/diag_pinrom.v"
vvp -n "$out/tb.vvp" > "$out/log" || true
grep "^PASS\|^FAIL\|^PAL\|^NTSC\|^wrong" "$out/log"
grep -q '^PASS tb_pot errors=0' "$out/log" || { echo "FAIL pot"; exit 1; }
echo "PASS pot (the SID rhythm in PAL and NTSC, per-line counts, no-crossing, DIS / ADJ settings, polarity, pin mux)"
