#!/bin/bash
# The layer-2 bench, under xsim: the machine is VHDL, the wrapper and the
# detector are Verilog. A few 6507 bytes step the background colour. The DDR2
# frame must match that ramp, and the audio sample must leave its idle value.
# The second build stores each colour word one word later, and that run must
# fail the picture check.
#   sh cores/a2600/sim/run.sh
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
a26=$root/cores/a2600
# shellcheck disable=SC1091
. /opt/Xilinx/Vivado/2024.1/settings64.sh
# Vivado 2024.1 wants libtinfo.so.5. This Ubuntu has .so.6.
mkdir -p "$here/xsimlib"
ln -sfn /lib/x86_64-linux-gnu/libtinfo.so.6 "$here/xsimlib/libtinfo.so.5"
export LD_LIBRARY_PATH="$here/xsimlib${LD_LIBRARY_PATH:+:$LD_LIBRARY_PATH}"
# The Vivado wrapper forces LC_ALL=en_US.UTF-8, which this image has not generated.
if [ ! -e /tmp/a2600locale/en_US.utf8/LC_CTYPE ]; then
  mkdir -p /tmp/a2600locale
  localedef -f UTF-8 -i en_US /tmp/a2600locale/en_US.utf8
fi
export LOCPATH=/tmp/a2600locale
python3 "$here/mk_rom.py" "$here/rom.hex"
python3 "$root/cores/ddt_mandel/sim/mk_l2ports.py" "$a26/layer2_a2600.v" "$here/ports.vh"
grep -q "247 ports" "$here/ports.vh"
sed -i 's/^    reg  e_rdy = 0;$/    wire e_rdy;/' "$here/ports.vh"

vhdl="$a26/rtl/TIA/Common.vhd $a26/rtl/TIA/NTSCLookups.vhd \
  $a26/rtl/t65/T65_Pack.vhd $a26/rtl/t65/T65_MCode.vhd $a26/rtl/t65/T65_ALU.vhd $a26/rtl/t65/T65.vhd \
  $a26/rtl/A6507.vhd $a26/rtl/A6532.vhd $a26/rtl/TIA/audio_argh2600.vhd $a26/rtl/TIA/VGAColorTable.vhd \
  $a26/rtl/TIA/TIA.vhd $a26/rtl/A2601Core.vhd $a26/rtl/A2601top.vhd $a26/rtl/dac.vhd"

build() { # build <dir> <pixw>
  d=$1
  pixw=$2
  rm -rf "$d"
  mkdir -p "$d"
  cp "$here/rom.hex" "$d/rom.hex"
  (
    cd "$d"
    echo "-- vhdl $d"
    # shellcheck disable=SC2086
    xvhdl --2008 -relax $vhdl > xvhdl.log 2>&1 || { tail -40 xvhdl.log; exit 1; }
    echo "-- verilog $d"
    xvlog --sv --relax -i "$here" \
      "$a26/rtl/detect2600.sv" "$a26/rtl/video_stabilize.sv" \
      "$a26/trx/a2600_regs.v" "$a26/trx/a2600_nco.v" "$pixw" "$a26/layer2_a2600.v" \
      "$root/cores/ddt_mandel/sim/ddr2e_model.v" "$here/tb_a2600.v" > xvlog.log 2>&1 || { tail -40 xvlog.log; exit 1; }
    # The machine instantiates the SystemVerilog detector, so that file has to be compiled first.
    xvhdl --2008 -relax "$a26/trx/a2600_machine.vhd" > xvhdl_machine.log 2>&1 || { tail -40 xvhdl_machine.log; exit 1; }
    echo "-- elaborate $d"
    xelab tb_a2600 -s sim --timescale 1ns/1ps --relax -mt 8 > xelab.log 2>&1 || { tail -40 xelab.log; exit 1; }
    echo "-- simulate $d"
  )
}

runsim() { # runsim <dir>
  (cd "$1" && xsim sim -R > sim.log 2>&1) || true
  cat "$1/sim.log"
}

out=$here/build
rm -rf "$out"
mkdir -p "$out"
echo "== picture"
build "$out/pos" "$a26/trx/a2600_pixw.v"
runsim "$out/pos"
grep -q "^PASS a2600 audio" "$out/pos/sim.log"
grep -q "^PASS a2600 dump" "$out/pos/sim.log"
python3 "$here/frame_model.py" "$out/pos/frame.hex" "$a26/rtl/TIA/VGAColorTable.vhd"

echo "== one word later, this must fail"
sed 's/e_addr <= buf_w + row_w + {18'\''d0, ug, 3'\''d0};/e_addr <= buf_w + row_w + {18'\''d0, ug, 3'\''d0} + 27'\''d8;/' \
  "$a26/trx/a2600_pixw.v" > "$out/pixw_shift.v"
grep -q "27'd8" "$out/pixw_shift.v"
build "$out/neg" "$out/pixw_shift.v"
runsim "$out/neg"
grep -q "^PASS a2600 dump" "$out/neg/sim.log"
if python3 "$here/frame_model.py" "$out/neg/frame.hex" "$a26/rtl/TIA/VGAColorTable.vhd"; then
  echo "FAIL negative control still matched"
  exit 1
fi
echo "PASS a2600 bench"
