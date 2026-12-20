#!/bin/sh
# T330 D6: host/crypto_ecc.v against the big-int reference (ref_ecc.py), and its page 0xD / CAPS2 through host_menu.v
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$here/../../..
out=$here/build; mkdir -p "$out"
cd "$out"
python3 -I "$here/ref_ecc.py"
iverilog -g2012 -Wall -I"$out" -o "$out/tb_ecc" "$here/tb_ecc.v" "$root/host/crypto_ecc.v"
vvp -n "$out/tb_ecc" | tee "$out/ecc.log"
grep -q '^PASS tb_ecc errors=0' "$out/ecc.log"
iverilog -g2012 -Wall -o "$out/tb_menu_ecc" "$here/tb_menu_ecc.v" "$root/host/host_menu.v" "$root/host/crypto_aesgcm.v" "$root/host/crypto_ecc.v"
vvp -n "$out/tb_menu_ecc" | tee "$out/menu_ecc.log"
grep -q '^PASS tb_menu_ecc errors=0' "$out/menu_ecc.log"
