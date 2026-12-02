#!/bin/sh
# T259 D29 item 4, D30 S15: av_rgb's fetch requests and raster (tb_avrgb_rq.v) with the REGISTER SET OF A GAME, for the host's av_rgb.v or a core's copy. iverilog, niced.
#   sh host/sim/avrgb/run_rq.sh                         the host's copy, the Apple IIe's set (560 x 384, 1120 bytes a row), the cases below
#   AVRGB=cores/snes/mono/host/av_rgb.v ARGS="+w=512 +h=448 +stride=1024 +fmt=1 +front=01900000 +bstride=80000 +nbuf=4 +mhz=60100" CASES="2:1 1:0" CORE=snes \
#       sh host/sim/avrgb/run_rq.sh                     a core's copy with the core's own buffer values and its frame rate (millihertz)
# OUT the work folder (default build/ here; two runs at once need two); AVRGB the copy under test (default host/av_rgb.v); PORT, AW, FMT2 the parameters the core's hdmi_out.v gives it (default 1, 7 and 0: Neo Geo AW=6, the A1200 AW=8 FMT2=1);
# ARGS the plusargs of the bench (+w +h +stride +fmt +front +bstride +nbuf +mhz +menu); CASES = "std:vmode[:col]" (std 0 follow pix_y / 1 = 50 Hz / 2 = 60 Hz;
# vmode 0 PAL, 1 NTSC, 2 PAL-60, 3 NTSC-50; col, T259 D32: 0 Auto (default) / 1 NTSC / 2 PAL, av_port's standard is checked on every line); CORE = the core's id: its mono/host/top.v and build_mono.tcl must then name none of av_retime / av_xclk / av_guard,
# no *_avout.v (D30: the machine's raster path is gone, not left unused).
set -e
here=$(cd "$(dirname "$0")" && pwd)
D=$here/../..
R=$D/..
out=${OUT:-$here/build}
mkdir -p "$out"
dut=${AVRGB:-$D/av_rgb.v}
case "$dut" in /*) ;; *) dut=$R/$dut ;; esac
nice -n 15 iverilog -g2012 -Ptb.PORT=${PORT:-1} -Ptb.AW=${AW:-7} -Ptb.FMT2=${FMT2:-0} -o "$out/tb_avrgb_rq.vvp" -s tb "$here/tb_avrgb_rq.v" "$dut" "$D/../cores/common/av_port.v"
rc=0
for c in ${CASES:-1:0 2:0 0:0 2:1 0:3 1:0:1 1:0:2 2:1:1 2:1:2 0:3:2}; do
  std=${c%%:*}; rest=${c#*:}; vm=${rest%%:*}; col=0; case "$rest" in *:*) col=${rest#*:};; esac; {
    nice -n 15 vvp -n "$out/tb_avrgb_rq.vvp" +std=$std +vm=$vm +col=$col ${ARGS:-} | grep -v finish | tee "$out/rq_$std$vm$col.log"
    grep -q '^PASS' "$out/rq_$std$vm$col.log" || rc=1
  }
done
if [ -n "${CORE:-}" ]; then
  m=$R/cores/$CORE/mono
  if ls "$m"/*_avout.v >/dev/null 2>&1 || grep -nE 'av_retime|av_xclk|av_guard|_avout' "$m/host/top.v" "$m/build_mono.tcl" "$m/core.toml" | grep -v '^[^:]*:[0-9]*: *//' | grep -vE '^[^:]*:[0-9]*: *#'; then
    echo "FAIL $CORE: the machine's raster path is still there"; rc=1
  fi
fi
[ $rc = 0 ] && echo "PASS run_rq" || { echo "FAIL run_rq"; exit 1; }
