#!/bin/sh
# T259 D30 S15: the A/V scan-out of this core (mono/host/av_rgb.v) with the core's own frame buffer values (zx_pixw: 344 x 280 RGB565, stride 688 bytes, 4 buffers from 0x01D00000 step 0x100000, desc.toml) at the rate of the ULA (50.08 Hz, 48K): requests inside the shown buffer,
# line length, broad sync lines, standard. run_rq.sh CORE=zx also fails while the core's own raster path (av_retime, av_xclk, av_guard, *_avout) is in its files.
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
cd "$root"
b="+w=344 +h=280 +stride=688 +fmt=1 +front=01D00000 +bstride=100000 +nbuf=4"
OUT=$here/build/avscan50 AVRGB=cores/zx/mono/host/av_rgb.v CORE=zx CASES="1:0 2:1" ARGS="$b +mhz=50080" sh host/sim/avrgb/run_rq.sh
echo "PASS zx_avscan"
