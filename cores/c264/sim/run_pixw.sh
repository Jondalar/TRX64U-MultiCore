#!/bin/sh
# T90, T316: the frame writer against a TED-shaped raster and a model of the e_ port (Icarus), once for the PAL raster, once for the NTSC one.
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
c=$root/cores/c264/rtl/trx
out=$here/build
mkdir -p "$out"
for n in 0 1; do
  iverilog -g2012 -P tb_c264_pixw.NTSC=$n -o "$out/pixw$n.vvp" "$here/tb_c264_pixw.v" "$c/c264_nco.v" "$c/c264_pixw.v"
  (cd "$out" && nice -n 15 vvp -n pixw$n.vvp | tee pixw$n.log)
  grep -q "^PASS tb_c264_pixw (NTSC=$n)" "$out/pixw$n.log"
done
