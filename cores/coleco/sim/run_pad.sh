#!/bin/sh
# The pad bench (tb_coleco_pad.v): the USB pad words through coleco_regs (low byte first, the high byte commits) and coleco_ctrl (ORed with the joysticks and keys): keypad, fire buttons, joystick half, player 2.
# Needs iverilog. Run from anywhere: sh cores/coleco/sim/run_pad.sh
set -e
here=$(cd "$(dirname "$0")" && pwd)
out=$here/build/pad
mkdir -p "$out"
cd "$here"
nice -n 15 iverilog -g2012 -o "$out/tb_coleco_pad" ../rtl/trx/coleco_regs.v ../rtl/trx/coleco_ctrl.v tb_coleco_pad.v
cd "$out"
nice -n 15 vvp -n tb_coleco_pad | tee run.log
grep -q "^PASS: 0 errors" run.log
