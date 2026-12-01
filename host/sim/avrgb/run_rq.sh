#!/bin/sh
# T259 D29 item 4: av_rgb's fetch requests with the host menu's, then the Apple IIe's register set (tb_avrgb_rq.v). iverilog, niced.
set -e
here=$(cd "$(dirname "$0")" && pwd)
D=$here/../..
out=$here/build
mkdir -p "$out"
nice -n 15 iverilog -g2012 -o "$out/tb_avrgb_rq.vvp" -s tb "$here/tb_avrgb_rq.v" "$D/av_rgb.v" "$D/../cores/common/av_port.v"
rc=0
for c in ${CASES:-1:0 2:0 0:0 2:1 0:3}; do
  std=${c%:*}; vm=${c#*:}; {
    nice -n 15 vvp -n "$out/tb_avrgb_rq.vvp" +std=$std +vm=$vm | grep -v finish | tee "$out/rq_$std$vm.log"
    grep -q '^PASS' "$out/rq_$std$vm.log" || rc=1
  }
done
[ $rc = 0 ] && echo "PASS run_rq" || { echo "FAIL run_rq"; exit 1; }
