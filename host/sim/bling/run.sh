#!/bin/sh
# T159 D5: the host's power lamp for every core (host/bling_io.v): WS2812 frame decoded; LED 71 per state with the indicator on: red steady (idle), red flickers off
# (floppy), blue flickers (hard disk, wins over the floppy), yellow steady (SHIFT LOCK, wins over all), a 10-clock pulse still shows; Off = dark / amber;
# LEDs 1-70 dark. A top feeds drive_act from the synchronised case-LED
# activity (cled_s2[2]), hd_act from drive_leds_n[1] and the enable from the selector (source 4).
set -e
here=$(cd "$(dirname "$0")" && pwd)
root=$here/../../..
out=$here/build; mkdir -p "$out"
f=$root/host/bling_io.v
iverilog -g2012 -Wall -o "$out/tb_bling_lamp" "$here/tb_bling_lamp.v" "$f"
vvp -n "$out/tb_bling_lamp" | tee "$out/bling_lamp.log"
grep -q '^PASS tb_bling_lamp errors=0' "$out/bling_lamp.log"
# the instance in the tops: every wire the lamp needs must be there, and lamp_en depends on the selector 0x1010040E alone (T385 S2). The host has no drive (T284); a core's top
# (here the diag core's) feeds hd_act from drive_leds_n[1].
wiring() { # file hd_act cled_s1
  grep -qF ".drive_act(cled_s2[2]), .hd_act($2), .lamp_en(caseled_set && caseled_sel[3:0] == 4'd4)" "$1" &&
  grep -qF "cled_s1 <= {$3," "$1"
}
wiring "$root/host/top.v" "1'b0" "1'b0" || { echo "FAIL: host/top.v does not wire the lamp"; exit 1; }
wiring "$root/cores/diag/mono/top.v" '!drive_leds_n[1]' '!drive_leds_n[0]' || { echo "FAIL: cores/diag/mono/top.v does not wire the lamp"; exit 1; }
echo "PASS host_bling_lamp (lamp colours per state, flicker, hold, priorities, LEDs 1-70 dark)"
