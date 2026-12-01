#!/bin/sh
# T259 D30 S15: the A/V scan-out of this core (mono/host/av_rgb.v) with the core's own frame buffer values (c264_pixw: 384 x 288 RGB565, stride 768 bytes,
# 4 buffers from 0x01D00000 step 0x100000, c264_regs.v reset values) at the TED's rates (50.125 Hz PAL, 59.923 Hz NTSC): requests inside the shown buffer,
# line length, broad sync lines, standard. run_rq.sh CORE=c264 also fails while the core's own raster path (a *_avout.v, av_retime, av_xclk, av_guard) is in its files.
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
cd "$root"
b="+w=384 +h=288 +stride=768 +fmt=1 +front=01D00000 +bstride=100000 +nbuf=4"
OUT=$here/build/avscan50 AVRGB=cores/c264/mono/host/av_rgb.v CORE=c264 CASES="1:0" ARGS="$b +mhz=50125" sh host/sim/avrgb/run_rq.sh
OUT=$here/build/avscan60 AVRGB=cores/c264/mono/host/av_rgb.v CORE=c264 CASES="2:1" ARGS="$b +mhz=59923" sh host/sim/avrgb/run_rq.sh
echo "PASS c264_avscan"
