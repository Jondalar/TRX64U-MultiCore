#!/bin/sh
# T53 8.1 D4: the device DNA reader of the host gateware (host/dna.v) against a model of DNA_PORT written from UG470 table 5-42 (tb_dna.v): bit order, valid
# bit, the byte layout, a reset reads again. Then the wiring: top.v instantiates dna_reg on cpu_clk, ultimate_sys.vhd decodes 0x060930-0x06093F as r_dna and answers
# with dna_rdata, build.tcl reads dna.v.
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$here/../../..
out=$here/build; mkdir -p "$out"
iverilog -g2012 -Wall -o "$out/tb_dna" "$here/tb_dna.v" "$root/host/dna.v"
vvp -n "$out/tb_dna" | tee "$out/dna.log"
grep -q '^PASS tb_dna errors=0' "$out/dna.log"
t=$root/host/top.v; u=$root/host/ultimate_sys.vhd; b=$root/host/build.tcl
grep -q 'dna_reg dna (\.clk(cpu_clk), \.rst(cpu_rst), \.re(dna_re), \.addr(dna_addr), \.rdata(dna_rdata));' "$t" &&
grep -q '\.dna_re(dna_re), \.dna_addr(dna_addr), \.dna_rdata(dna_rdata),' "$t" &&
grep -q 'a(23 downto 4) = X"06093" then' "$u" && grep -q 'region <= r_dna;' "$u" && grep -q 'fixed_data <= dna_rdata;' "$u" &&
grep -q "dna_re    <= io_req.read when region = r_dna else '0';" "$u" &&
grep -q '^read_verilog .* dna\.v$' "$b" || { echo "FAIL: the host does not wire the device DNA"; exit 1; }
echo "PASS host_dna (bit order, valid bit, byte layout, reset reads again; wiring top.v / ultimate_sys.vhd / build.tcl)"
