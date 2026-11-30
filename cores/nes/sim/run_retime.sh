#!/bin/sh
# T259 D24: av_retime (the native raster into sys_clk at a steady line) against machines that stall, iverilog only. The bench is
# tb_av_retime.v on cores/nes/trx/av_retime.v; the six copies (NES, SNES, Neo Geo, ZX Next, A500, A1200) must be byte-identical to it,
# so the one bench covers them all.
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
ref=$root/cores/nes/trx/av_retime.v
for c in cores/snes/trx cores/neogeo/trx cores/zxnext/trx cores/amiga/rtl/trx cores/amiga1200/rtl; do
    cmp -s "$ref" "$root/$c/av_retime.v" || { echo "FAIL run_retime: $c/av_retime.v differs from cores/nes/trx/av_retime.v"; exit 1; }
done
out=$here/build/retime
mkdir -p "$out"
cd "$out"
n=0
for v in "" "HEAVY" "PAUSE" "CW3" "SMALL" "SMALL HEAVY" "SMALL PAUSE" "AMIGA" "AMIGA HEAVY" "AMIGA PAUSE"; do
    d=""; for x in $v; do d="$d -D$x"; done
    iverilog -g2012 $d -o tb "$here/tb_av_retime.v" "$ref"
    vvp -n tb > run.log
    echo "[${v:-NES}] $(grep -v finish run.log | tail -2 | tr '\n' ' ')"
    grep -q '^PASS tb_av_retime' run.log || n=$((n + 1))
done
[ "$n" -eq 0 ] || { echo "FAIL run_retime ($n variants)"; exit 1; }
echo "PASS run_retime"
