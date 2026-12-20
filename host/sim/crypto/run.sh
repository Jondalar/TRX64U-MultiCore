#!/bin/sh
# T330 D5: host/crypto_aesgcm.v against the published AES-128 and GHASH known answers (vectors.vh from ref_aesgcm.py)
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$here/../../..
out=$here/build; mkdir -p "$out"
python3 -I "$here/ref_aesgcm.py" vectors
iverilog -g2012 -Wall -I"$here" -o "$out/tb_aesgcm" "$here/tb_aesgcm.v" "$root/host/crypto_aesgcm.v"
vvp -n "$out/tb_aesgcm" | tee "$out/aesgcm.log"
grep -q '^PASS tb_aesgcm errors=0' "$out/aesgcm.log"
iverilog -g2012 -Wall -o "$out/tb_menu_crypto" "$here/tb_menu_crypto.v" "$root/host/host_menu.v" "$root/host/crypto_aesgcm.v" "$root/host/crypto_ecc.v"
vvp -n "$out/tb_menu_crypto" | tee "$out/menu_crypto.log"
grep -q '^PASS tb_menu_crypto errors=0' "$out/menu_crypto.log"
