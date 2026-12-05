#!/bin/sh
# T259 D29: the C64SCPU's analogue output (cores/c64scpu/mono/c64scpu_avout.v, the C128's file with its own module name) through cores/common/av_port.v and
# av_guard.v: the same testbench as the C128's (cores/c128/sim/tb_c128_avout.sv) with the module name of this core, sync (3 serrated vsync lines at 50 Hz, 6 at 60 Hz),
# blanking, burst, bars, PAL alternation and the NTSC colour of the System Mode NTSC-50 in the four System Modes. Final line PASS or FAIL. Run from anywhere
# (verilator, niced): sh cores/c64scpu/sim/run_avout.sh [build dir]
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
out=${1:-$here/build/avout}
mkdir -p "$out"
fail=0
sed 's/c128_avout/c64scpu_avout/g' "$root/cores/c128/sim/tb_c128_avout.sv" > "$out/tb_c128_avout.sv"
files="$root/cores/c64scpu/mono/c64scpu_avout.v $root/cores/common/av_port.v $root/cores/common/av_guard.v $root/cores/c64scpu/mono/host/pal_ram.v"
nice -n 15 verilator --binary --timing -Wno-fatal -Wno-lint -Wno-style -Wno-TIMESCALEMOD --x-assign 0 --x-initial 0 -j 2 \
  --top-module tb_c64scpu_avout -Mdir "$out/main" "$out/tb_c128_avout.sv" $files > "$out/main.build.log" 2>&1 \
  || { tail -30 "$out/main.build.log"; echo "FAIL build"; exit 1; }
( cd "$out" && nice -n 15 main/Vtb_c64scpu_avout ) > "$out/main.log" 2>&1 || { tail -5 "$out/main.log"; echo "FAIL run"; exit 1; }
grep -E "^(M[0-9]|FAIL)" "$out/main.log" | head -40
grep -q "^PASS tb_c64scpu_avout" "$out/main.log" || fail=1
if [ $fail = 0 ]; then echo "PASS run_avout"; else echo "FAIL run_avout"; exit 1; fi
