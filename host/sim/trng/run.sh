#!/bin/sh
# T239.4.2 S6: the true random generator of the host gateware (host/trng.v). tb_trng.v drives the health tests and registers with model
# sources (a good source, p(1) = 0.70 and 0.85, stuck at 1 after the start-up test, stuck at 0 from reset, reset clears the flag, GAP
# against the samples each word was made of, the cut-offs at their exact boundaries: runs of 80 and 81, windows with 823 and 824 matches)
# and the whole generator with model oscillators on the rings' taps and with the taps stopped. Then the wiring: top.v instantiates trng on cpu_clk,
# ultimate_sys.vhd decodes 0x060920-0x06092F as r_trng and answers with trng_rdata, build.tcl reads trng.v and trng.xdc, trng.xdc
# allows the rings' loops and places them.
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$here/../../..
out=$here/build; mkdir -p "$out"
iverilog -g2012 -Wall -o "$out/tb_trng" "$here/tb_trng.v" "$root/host/trng.v"
vvp -n "$out/tb_trng" | tee "$out/trng.log"
grep -q '^PASS tb_trng errors=0' "$out/trng.log"
t=$root/host/top.v; u=$root/host/ultimate_sys.vhd; b=$root/host/build.tcl; x=$root/host/trng.xdc
wiring() { # top ultimate_sys build xdc place_tcl
  grep -q 'trng trng (\.clk(cpu_clk), \.rst(cpu_rst), \.re(trng_re), \.addr(trng_addr), \.rdata(trng_rdata));' "$1" &&
  grep -q '\.trng_re(trng_re), \.trng_addr(trng_addr), \.trng_rdata(trng_rdata),' "$1" &&
  grep -q 'a(23 downto 4) = X"06092" then' "$2" && grep -q 'region <= r_trng;' "$2" && grep -q 'fixed_data <= trng_rdata;' "$2" &&
  grep -q "trng_re   <= io_req.read when region = r_trng else '0';" "$2" &&
  grep -q '^read_verilog .* trng\.v\( .*\)\{0,1\}$' "$3" && grep -q '^read_xdc trng\.xdc$' "$3" &&
  grep -q 'ALLOW_COMBINATORIAL_LOOPS TRUE \[get_nets -hier -filter {NAME =~ trng/ro\*/ro_loop\*}\]' "$4" &&
  [ "$(grep -c '^set_property LOC ' "$4")" = 0 ] && grep -q '^source trng_place\.tcl' "$3" && grep -q '^trx_trng_place \$part' "$3" && grep -q 'trx_trng_check "after place_design" \$::part' "$3" &&
  [ "$(grep -o 'SLICE_X\${x[01]}Y1[23][0-9] ro[0-3] ' "$5" | wc -l | tr -d ' ')" = 8 ] && grep -q 'SLICE_X\${x0}Y120 ro0 ' "$5" && grep -q 'SLICE_X\${x1}Y124 ro1 {slice_b}' "$5" && grep -q 'SLICE_X\${x1}Y128 ro2 {slice_b}' "$5" &&
  grep -q 'SLICE_X\${x1}Y132 ro3 {slice_b}' "$5" && grep -q 'SLICE_X\${x0}Y133 ro3 {slice_c}' "$5" && grep -q 'return 26' "$5" && grep -q 'return 28' "$5" &&
  grep -q 'xc7a100t\*.*return 28' "$5" && grep -q 'xc7a50t\*.*return 26' "$5"
}
wiring "$t" "$u" "$b" "$x" "$root/host/trng_place.tcl" || { echo "FAIL: the host does not wire the true random generator"; exit 1; }
echo "PASS host_trng (S6: health tests pass a good source, flag a stuck and a biased one, sticky until reset; RCT 80 passes, 81 fails; APT 823 passes, 824 fails; words of fresh samples; GAP set exactly for the words that do not follow the one before; wiring top.v / ultimate_sys.vhd / build.tcl / trng.xdc)"
