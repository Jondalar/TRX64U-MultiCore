#!/bin/sh
# T259 D30 S15: the A/V scan-out of this core (mono/host/av_rgb.v, AW 7: the menu's 960 px = 120 words must fit too) with the core's own frame buffer values (neo_pixw: 320 x 224 RGB565, stride 640 bytes,
# 4 buffers from 0x01200000 step 0x40000, desc.toml) at the LSPC's rate (59.185 Hz): requests inside the shown buffer, line length, broad sync lines,
# standard. run_rq.sh CORE=neogeo also fails while the core's own raster path (av_retime, av_xclk, av_guard, *_avout) is in its files.
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
cd "$root"
b="+w=320 +h=224 +stride=640 +fmt=1 +front=01200000 +bstride=40000 +nbuf=4"
OUT=$here/build/avscan60 AW=7 AVRGB=cores/neogeo/mono/host/av_rgb.v CORE=neogeo CASES="2:1 0:0" ARGS="$b +mhz=59185" sh host/sim/avrgb/run_rq.sh
OUT=$here/build/avscan50 AW=7 AVRGB=cores/neogeo/mono/host/av_rgb.v CORE=neogeo CASES="1:0" ARGS="$b +mhz=50000" sh host/sim/avrgb/run_rq.sh
echo "PASS neogeo_avscan"
