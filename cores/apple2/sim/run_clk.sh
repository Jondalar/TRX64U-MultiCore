#!/bin/sh
# T89 S3, T316: exact Apple clocks (tb_a2_clk.vhd), per standard and per host clock. Each line: PAL HMODE SYS_HALF_FS STEP (a2_nco's table, a2_glue.vhd).
set -e
here=$(cd "$(dirname "$0")" && pwd)
. "$here/lib.sh"
out=$(a2_workdir clk)
a2_build tb_a2_clk "$out"
cd "$out"
while read -r pal vm half step; do
  ghdl -r $A2_GHDL_OPTS tb_a2_clk -gPAL=$pal -gHMODE=$vm -gSYS_HALF_FS=$half -gSTEP=$step --ieee-asserts=disable 2>&1 | tee run.log | sed -n 's/^.*(report note): //p'
  grep -q "PASS tb_a2_clk PAL=$pal HMODE=$vm" run.log
done <<EOT
0 0 15859030 7619288
0 1 15278515 7340386
0 2 15260116 7331546
0 3 15830389 7605528
1 0 15859030 7583245
1 1 15278515 7305662
1 2 15260116 7296865
1 3 15830389 7569550
EOT
echo "PASS clk"
