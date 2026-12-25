#!/bin/sh
# T322: the stream engine against a card model at pin level (nvc, VHDL-2008 testbench; the RTL itself is VHDL-93 clean).
# usage: run.sh [seed [iterations [mode [load [control [sdtag]]]]]]   (sdtag decimal, default 24 = 0x18; 22 = the old 0x16 collides with USB: must go red)   mode 0 random run, 1 throughput; load 0 none, 1 competing masters, 2 heavier
set -e
here=$(cd "$(dirname "$0")" && pwd)
G=$here/../../../vendor/gideon/fpga
V=$G/ip/busses/vhdl_source
out=${SDS_OUT:-$here/build}
mkdir -p "$out"; cd "$out"
nvc --std=2008 -a $V/io_bus_pkg.vhd $V/mem_bus_pkg.vhd $V/mem_bus_arbiter_pri_32.vhd $G/cpu_unit/rvlite/vhdl_source/core_pkg.vhd $here/../../rv_dcache.vhd $G/cpu_unit/rvlite/vhdl_source/bus_converter.vhd ${SDS_PHY:-$here/../../sd_phy.vhd} ${SDS_RTL:-$here/../../sd_stream.vhd} \
    $here/sd_tb_pkg.vhd $here/sd_card_model.vhd $here/tb_master.vhd $here/tb_sdstream.vhd
nvc --std=2008 -e -gg_seed=${1:-1} -gg_iters=${2:-200} -gg_mode=${3:-0} -gg_load=${4:-1} -gg_ctl=${5:-0} -gg_sdtag=${6:-24} -gg_dc=${7:-0} -gg_dcctl=${8:-7} tb_sdstream
nvc --std=2008 -r tb_sdstream 2>&1
