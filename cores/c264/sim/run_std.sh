#!/bin/sh
# T316: the machine's standard (c264_nco + c264_std + the real ted.v): lines and clocks per frame for PAL and NTSC (Icarus).
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
c=$root/cores/c264/rtl
out=$here/build
mkdir -p "$out"
iverilog -g2012 -o "$out/std.vvp" "$here/tb_c264_std.v" "$c/trx/c264_nco.v" "$c/trx/c264_std.v" "$c/src/ted.v"
cd "$out" && nice -n 15 vvp -n std.vvp | tee std.log
grep -q "^PASS tb_c264_std" std.log
