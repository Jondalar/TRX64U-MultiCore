#!/bin/sh
# T259 D34: cores/nes/mono/host/av_rate.v (the A/V standard before the first measured frame). iverilog, niced.
here=$(cd "$(dirname "$0")" && pwd)
out=${OUT:-$here/build}
mkdir -p "$out"
cmp "$here/../../../cores/nes/mono/host/av_rate.v" "$here/../../../cores/snes/mono/host/av_rate.v" || { echo "FAIL av_rate copies differ"; exit 1; }
nice -n 15 iverilog -g2012 -o "$out/tb_av_rate.vvp" -s tb "$here/tb_av_rate.v" "$here/../../../cores/nes/mono/host/av_rate.v" || exit 1
nice -n 15 vvp -n "$out/tb_av_rate.vvp" | grep -v finish | tee "$out/av_rate.log"
grep -q '^PASS av_rate' "$out/av_rate.log"
