#!/bin/sh
# slip_encoder (WiFi UART) with a source that runs dry: tb_slip_underrun.vhd in GHDL, every byte on the output checked. Needs ghdl on PATH (or GHDL=...).
#   run.sh        vendor/gideon as it is (with tools/patches/gideon/0008): has to pass
#   run.sh orig   without patch 0008: has to FAIL (bytes sent twice)
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
G=${GHDL:-ghdl}
p=fpga/io/uart_lite/vhdl_source/slip_encoder.vhd
out=$here/build/${1:-patched}
rm -rf "$out"; mkdir -p "$out/$(dirname $p)"
cp "$root/vendor/gideon/$p" "$out/$p"
cd "$out"
if [ "$1" = orig ]; then git apply -R -p1 "$root/tools/patches/gideon/0008-slip-encoder-wait-for-data.patch"; fi
$G -a --std=08 "$p" "$here/tb_slip_underrun.vhd"
$G -e --std=08 tb_slip_underrun
$G -r --std=08 tb_slip_underrun > run.log 2>&1 || true
grep -E 'PASS|FAIL' run.log || { cat run.log; exit 1; }
grep -q 'PASS tb_slip_underrun' run.log
