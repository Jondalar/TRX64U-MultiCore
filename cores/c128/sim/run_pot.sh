#!/bin/sh
# T277 part 2 step 1: the C128's POT path (SID POT counter, pot_port, pot_pins 0x31). Run from the repository root (Verilator).
# NEG=1 builds the negative check: port 1 selected by PA7 (case 1 must fail).
set -e
root=$(pwd)
out=${TMPDIR:-/tmp}/c128_pot${NEG:+_neg}
rm -rf "$out"; mkdir -p "$out/run"
ic=$root/vendor/icepi
g=$ic/c64_redip_sid/reDIP-SID/gateware
ln -sf $g/*.mem "$out/run/"
def=""; [ -n "$NEG" ] && def="-DSWAPSEL"
verilator --binary --timing -j 2 -O1 --x-assign 0 --x-initial 0 $def -Wno-fatal -Wno-lint -Wno-style -Wno-WIDTH -Wno-TIMESCALEMOD \
  --top-module tb_pot -I$root/cores/c64u -I$g --Mdir "$out/obj" -o tb_pot \
  $g/sid_pkg.sv $(ls $g/sid_*.sv | grep -v sid_pkg.sv) \
  $root/cores/c128/sid_api_c128.sv $ic/c64_redip_sid/sid_multi.sv $ic/c64_redip_sid/muladd.sv $ic/c64_redip_sid/dc_blocker.v \
  $ic/cdc/cdc_sync.v $ic/cdc/cdc_handshake.v $root/cores/c128/c64_redip_sid_pot_c128.v $root/cores/c128/pot_port.v $root/cores/c64u/c64u_io.v \
  $root/cores/c128/sim/tb_pot.v > "$out/verilator.log" 2>&1 || { tail -40 "$out/verilator.log"; echo "FAIL build"; exit 1; }
(cd "$out/run" && "$out/obj/tb_pot") | tee "$out/log" | grep -E "^(FAIL|PASS|INFO)" || true
if [ -n "$NEG" ]; then
  grep -q "^FAIL case1" "$out/log" && { echo "PASS run_pot negative (case1 fails with swapped select)"; exit 0; }
  echo "negative check did not fail"; exit 1
fi
grep -q "^PASS tb_pot" "$out/log" || { echo "bench failed"; exit 1; }
echo "PASS run_pot"
