#!/bin/sh
# T308: the SuperCPU core's SID block (tb_sid.v: c64scpu_regs -> two flip-flops -> c64scpu_redip_sid). Run from the repository root (Verilator).
set -e
root=$(pwd)
out=${TMPDIR:-/tmp}/c64scpu_sid
rm -rf "$out"; mkdir -p "$out/run"
ic=$root/vendor/icepi
g=$ic/c64_redip_sid/reDIP-SID/gateware
ln -sf $g/*.mem "$out/run/"
verilator --binary --timing -j 2 -O1 --x-assign 0 --x-initial 0 -Wno-fatal -Wno-lint -Wno-style -Wno-WIDTH -Wno-TIMESCALEMOD \
  --top-module tb_sid -I$g --Mdir "$out/obj" -o tb_sid \
  $g/sid_pkg.sv $(ls $g/sid_*.sv | grep -v sid_pkg.sv) \
  $root/cores/c64scpu/c64scpu_sid_api.sv $ic/c64_redip_sid/sid_multi.sv $ic/c64_redip_sid/muladd.sv $ic/c64_redip_sid/dc_blocker.v \
  $ic/cdc/cdc_sync.v $ic/cdc/cdc_handshake.v $root/cores/c64scpu/c64scpu_redip_sid.v $root/cores/c64scpu/c64scpu_regs.v \
  $root/cores/c64scpu/sim/tb_sid.v > "$out/verilator.log" 2>&1 || { tail -40 "$out/verilator.log"; echo "FAIL build"; exit 1; }
(cd "$out/run" && "$out/obj/tb_sid") | tee "$out/log" | grep -E "^(FAIL|PASS|INFO)" || true
grep -q "^PASS tb_sid" "$out/log" || { echo "bench failed"; exit 1; }
echo "PASS run_sid"
