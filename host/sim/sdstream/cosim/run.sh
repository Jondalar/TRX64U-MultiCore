#!/bin/bash
# T322 D3: the real driver (host-app/software/io/sd_card) against the real RTL (sd_stream + sd_phy) with a card model at the pins.
# usage: run.sh [DRIVERDIR]     environment: COSIM_SCEN (letters of the scenarios, default all), COSIM_CALLS (random calls of H), COSIM_SEED,
#   COSIM_MSCLK (clocks per millisecond of the simulation, 100000 = real time), COSIM_THINK (clocks between two register accesses), COSIM_LOAD (competing masters 0..2),
#   SDS_OUT (build directory), SDS_RTL (a replacement for host/sd_stream.vhd)
set -e
here=$(cd "$(dirname "$0")" && pwd)
ROOT=$(cd "$here/../../../.." && pwd)
HS=$ROOT/host-app/software
. "$ROOT/tests/hostgen.sh" > /dev/null
drv=${1:-$HS/io/sd_card}
G=$ROOT/vendor/gideon/fpga
V=$G/ip/busses/vhdl_source
out=${SDS_OUT:-$here/build}
mkdir -p "$out"; cd "$out"
INC="-I$ROOT/tests/hostapp/sdcrit -I$HS/filesystem -I$HS/system -I$drv -I$here"
CXX="nice -n 15 c++ -std=gnu++11 -w -O1 -fPIC -DCLOCK_FREQ=100000000"
for f in sd_card.cc sdio.cc; do $CXX $INC -include $here/cosim_regs.h -c "$drv/$f" -o "$out/$f.o"; done
$CXX $INC -include $here/cosim_regs.h -c "$HS/filesystem/blockdev.cc" -o "$out/blockdev.o"
$CXX $INC -include $here/cosim_regs.h -c "$here/cosim.cc" -o "$out/cosim.o"
c++ -shared -o "$out/libcosim.dylib" "$out"/sd_card.cc.o "$out"/sdio.cc.o "$out"/blockdev.o "$out"/cosim.o
nvc --std=2008 -a $V/io_bus_pkg.vhd $V/mem_bus_pkg.vhd $V/mem_bus_arbiter_pri_32.vhd $G/cpu_unit/rvlite/vhdl_source/core_pkg.vhd $G/cpu_unit/rvlite/vhdl_source/bus_converter.vhd \
    $ROOT/host/sd_phy.vhd ${SDS_RTL:-$ROOT/host/sd_stream.vhd} $here/sd_tb_pkg.vhd $here/sd_card_model.vhd $here/../tb_master.vhd $here/tb_cosim.vhd
nvc --std=2008 -e -gg_load=${COSIM_LOAD:-1} tb_cosim
exec nvc --std=2008 -r --load "$out/libcosim.dylib" tb_cosim
