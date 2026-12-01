#!/bin/sh
# T259 D30 S15: the A/V scan-out of this core (mono/host/av_rgb.v, AW 7) with the core's own frame buffer values (pet_pixw: 640 x 400 RGB565, 1280 bytes
# a row, 4 buffers from 0x01D00000 step 0x100000, desc.toml / pet_regs.v reset values) at the machine's 60 Hz and 50 Hz setting: requests inside the shown
# buffer, line length, broad sync lines, standard. run_rq.sh CORE=pet also fails while a core-side raster path (av_retime, av_xclk, av_guard, *_avout) is in its files.
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
cd "$root"
b="+w=640 +h=400 +stride=1280 +fmt=1 +front=01D00000 +bstride=100000 +nbuf=4"
OUT=$here/build/avscan60 AW=7 AVRGB=cores/pet/mono/host/av_rgb.v CORE=pet CASES="2:1 0:0" ARGS="$b +mhz=60000" sh host/sim/avrgb/run_rq.sh
OUT=$here/build/avscan50 AW=7 AVRGB=cores/pet/mono/host/av_rgb.v CORE=pet CASES="1:0" ARGS="$b +mhz=50000" sh host/sim/avrgb/run_rq.sh
echo "PASS pet_avscan"
