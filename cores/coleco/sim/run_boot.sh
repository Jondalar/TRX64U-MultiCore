#!/bin/sh
# The boot bench (tb_coleco_boot.v): needs ghdl and iverilog. Run from cores/coleco/sim: sh run_boot.sh [MODE 0..3]
set -e
sh gen_machine_v.sh /tmp/coleco_machine_gen.v
python3 gen_testrom.py testrom.hex
iverilog -g2012 -Ptb.MODE=${1:-1} -o /tmp/tb_coleco_boot /tmp/coleco_machine_gen.v ../rtl/trx/*.v tb_coleco_boot.v
vvp -n /tmp/tb_coleco_boot
