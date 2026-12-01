#!/bin/sh
# T259 D30 S15: the A/V scan-out of this core (mono/host/av_rgb.v) with the core's own frame buffer values (nes_pixw: 256 x 224 RGB565, stride 512 bytes,
# 4 buffers from 0x01D00000 step 0x100000, nes_regs.v reset values) at the PPU's rates (60.0988 Hz NTSC, 50.007 Hz PAL): requests inside the shown buffer,
# line length, broad sync lines, standard. run_rq.sh CORE=nes also fails while the core's own raster path (av_retime, av_xclk, av_guard, *_avout) is in its files.
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
cd "$root"
b="+w=256 +h=224 +stride=512 +fmt=1 +front=01D00000 +bstride=100000 +nbuf=4"
OUT=$here/build/avscan60 AVRGB=cores/nes/mono/host/av_rgb.v CORE=nes CASES="2:1 0:0" ARGS="$b +mhz=60099" sh host/sim/avrgb/run_rq.sh
OUT=$here/build/avscan50 AVRGB=cores/nes/mono/host/av_rgb.v CORE=nes CASES="1:0" ARGS="$b +mhz=50007" sh host/sim/avrgb/run_rq.sh
echo "PASS nes_avscan"
