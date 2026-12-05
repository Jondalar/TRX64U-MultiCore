#!/bin/sh
# T270 S10-S12 (D6-D8, motion-adaptive weave): tb_madi.sv drives the real amiga_fb of the A500 and of the A1200 with an interlaced stream of known pixels (a still background, then a
# block of 16 x 8 pixels at a new x in every field, then standing still, then gone) and compares the buffer after every pair of fields with a model written from the spec.
# PASS when both copies print PASS tb_madi errors=0. No negative control (CLAUDE.md: mutants only for flash and persistence operations).
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
out=$here/build/madi
mkdir -p "$out"
cd "$out"
for c in a1200 a500; do
    if [ $c = a1200 ]; then def=-DA1200; src=$root/cores/amiga1200/rtl/amiga_fb.v; else def=; src=$root/cores/amiga/rtl/trx/amiga_fb.v; fi
    iverilog -g2012 $def -o $c.vvp "$here/tb_madi.sv" "$src" > $c.build 2>&1 || { head -20 $c.build; echo FAIL build $c; exit 1; }
    vvp -n $c.vvp | grep -v finish | tee $c.run
    grep -q 'PASS tb_madi errors=0' $c.run || { echo FAIL tb_madi $c; exit 1; }
done
echo "PASS tb_madi errors=0 (a1200 and a500)"
