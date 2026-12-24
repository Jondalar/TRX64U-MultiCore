#!/bin/sh
# T322 D3: old block against the new one, same register accesses. usage: run_compare.sh [seed [accesses [mutation]]]
# mutation: gap (the gap state one clock shorter), mosi (MOSI one clock late), ssn (SSn not raised after a byte) - each must turn the bench red
set -e
here=$(cd "$(dirname "$0")" && pwd)
G=$here/../../../vendor/gideon/fpga
out=${SDS_OUT:-$here/build}
mkdir -p "$out"; cd "$out"; rm -rf work
phy=$here/../../sd_phy.vhd
case "$3" in
  gap)  sed 's/                    if rx_seen = .1. then/                    if rx_seen = '"'1'"' or true then/; s/                    ssn_o   <= .1.;\n                    state   <= gap;/&/' $phy | python3 -c "
import sys; s=sys.stdin.read(); s=s.replace(\"when done =>                                    -- register bytes only\n                if delay = 0 then\",\"when done =>\n                if delay <= 1 then\"); print(s)" > phy_mut.vhd; phy=phy_mut.vhd ;;
  ssn)  python3 -c "
import sys; s=open('$phy').read(); s=s.replace(\"                    ssn_o   <= '1';\n                    state   <= gap;\",\"                    state   <= gap;\"); print(s)" > phy_mut.vhd; phy=phy_mut.vhd ;;
  mosi) python3 -c "
import sys; s=open('$phy').read(); s=s.replace(\"                        mosi_o <= shift(7);\n                        shift  <= shift(6 downto 0) & '0';\n                        if chain\",\"                        if chain = '0' then mosi_o <= mosi_o; end if;\n                        shift  <= shift(6 downto 0) & '0';\n                        if chain\"); print(s)" > phy_mut.vhd; phy=phy_mut.vhd ;;
esac
nvc --std=2008 -a $G/ip/busses/vhdl_source/io_bus_pkg.vhd $G/ip/busses/vhdl_source/mem_bus_pkg.vhd $G/io/spi/vhdl_source/spi.vhd \
    $G/io/spi/vhdl_source/spi_peripheral_io.vhd $phy $here/../../sd_stream.vhd $here/sd_tb_pkg.vhd $here/sd_card_model.vhd $here/tb_sdcompare.vhd
nvc --std=2008 -e -gg_seed=${1:-1} -gg_ops=${2:-3000} tb_sdcompare
nvc --std=2008 -r tb_sdcompare 2>&1 | grep -vE '^ +(Process|Procedure)'
