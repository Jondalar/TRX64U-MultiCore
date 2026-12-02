#!/bin/sh
# T259 D30 S15: the A/V scan-out of this core (mono/host/av_rgb.v) with the core's own frame buffer values (zxn_pixw: 640 x 512 RGB565, stride 1280 bytes, 4 buffers from 0x01D00000 step 0x100000, desc.toml) at the rate of the machine (50 Hz, 60 Hz): requests inside the shown buffer,
# line length, broad sync lines, standard. run_rq.sh CORE=zxnext also fails while the core's own raster path (av_retime, av_xclk, av_guard, *_avout) is in its files.
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
cd "$root"
b="+w=640 +h=512 +stride=1280 +fmt=1 +front=01D00000 +bstride=100000 +nbuf=4"
OUT=$here/build/avscan50 AVRGB=cores/zxnext/mono/host/av_rgb.v CORE=zxnext CASES="1:0" ARGS="$b +mhz=50000" sh host/sim/avrgb/run_rq.sh
OUT=$here/build/avscan60 AVRGB=cores/zxnext/mono/host/av_rgb.v CORE=zxnext CASES="2:1 2:0" ARGS="$b +mhz=60000" sh host/sim/avrgb/run_rq.sh
echo "PASS zxnext_avscan"
