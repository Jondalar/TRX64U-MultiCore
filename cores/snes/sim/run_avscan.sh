#!/bin/sh
# T259 D30 S15: the A/V scan-out of this core (mono/host/av_rgb.v) with the core's own frame buffer values (snes_pixw: 512 x 448 RGB565, stride 1024 bytes, 4 buffers from 0x01900000 step 0x80000, desc.toml) at the rate of the PPU (60.0988 Hz NTSC, 50.007 Hz PAL): requests inside the shown buffer,
# line length, broad sync lines, standard. run_rq.sh CORE=snes also fails while the core's own raster path (av_retime, av_xclk, av_guard, *_avout) is in its files.
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
cd "$root"
b="+w=512 +h=448 +stride=1024 +fmt=1 +front=01900000 +bstride=80000 +nbuf=4"
OUT=$here/build/avscan60 AVRGB=cores/snes/mono/host/av_rgb.v CORE=snes CASES="2:1 0:0" ARGS="$b +mhz=60099" sh host/sim/avrgb/run_rq.sh
OUT=$here/build/avscan50 AVRGB=cores/snes/mono/host/av_rgb.v CORE=snes CASES="1:0" ARGS="$b +mhz=50007" sh host/sim/avrgb/run_rq.sh
echo "PASS snes_avscan"
