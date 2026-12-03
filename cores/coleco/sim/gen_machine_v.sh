#!/bin/sh
# Bench helper: GHDL's Verilog of the console (rtl/src + rtl/trx/coleco_machine.vhd) for iverilog, with the renames iverilog needs
# (the port 'do', 'int', escaped names, the ALU_Q / alu.q pair). Output: $1 (default /tmp/coleco_machine_gen.v). Run from cores/coleco/sim.
set -e
OUT=${1:-/tmp/coleco_machine_gen.v}
S=../rtl/src
W=$(mktemp -d)
sed '/pragma translate_off/,/pragma translate_on/d' $S/cv_console.vhd > $W/cv_console_sim.vhd
O="--std=08 -fsynopsys -frelaxed --workdir=$W"
ghdl -a $O $S/T80/T80_Reg.vhd $S/T80/T80_MCode.vhd $S/T80/T80_ALU.vhd $S/T80/T80.vhd $S/T80/T80pa.vhd \
  $S/vdp18/vdp18_col_pack-p.vhd $S/vdp18/vdp18_pack-p.vhd $S/vdp18/vdp18_clk_gen.vhd $S/vdp18/vdp18_hor_vert.vhd $S/vdp18/vdp18_ctrl.vhd \
  $S/vdp18/vdp18_cpuio.vhd $S/vdp18/vdp18_addr_mux.vhd $S/vdp18/vdp18_pattern.vhd $S/vdp18/vdp18_sprite.vhd $S/vdp18/vdp18_col_mux.vhd \
  $S/vdp18/vdp18_core.vhd $S/sn76489_audio.vhd $S/ym2149_audio.vhd $S/cv_clock.vhd $S/cv_por.vhd $S/cv_ctrl.vhd $S/cv_addr_dec.vhd \
  $S/cv_bus_mux.vhd $W/cv_console_sim.vhd ../rtl/trx/coleco_machine.vhd
ghdl --synth $O --out=verilog coleco_machine > $W/raw.v 2> $W/synth.log
python3 - $W/raw.v "$OUT" <<'PY'
import re, sys
s = open(sys.argv[1]).read()
s = re.sub(r'\bdo\b', 'do_o', s)
s = re.sub(r'\bint\b', 'int_x', s)
s = re.sub(r'(\w+)_\\(\w+) ', r'\1_\2_x ', s)
s = re.sub(r'\\(\w+) ', r'\1_x ', s)
s = s.replace('  assign alu_q = alu_q; // (signal)\n', '', 1)
d = '  wire [7:0] alu_q;\n'
i = s.find(d); j = s.find(d, i + 1)
if j > 0: s = s[:j] + s[j + len(d):]
# the FPGA starts every flip-flop at 0 (GSR); iverilog would start them at X, which never resolves in the console's free-running counters
s = re.sub(r'^(\s*reg (?:\[[^\]]+\] )?\w+);', r'\1 = 0;', s, flags=re.M)
open(sys.argv[2], 'w').write(s)
PY
rm -rf $W
echo "gen_machine_v: $OUT"
