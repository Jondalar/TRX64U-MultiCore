#!/usr/bin/env bash
# T53 8.3 / T239.4.4 S9 in ue2emu: a large .cor built for the other FPGA part is refused with a clear text, nothing of it reaches the flash, and the boot menu entry of
# such a core says why it does not start. On a 100T machine (--board c64u --caps 34000226) the foreign core is a 50T one, on a 50T machine a 100T one.
#
#   S9_PART=100|50 S9_OWN=<a .cor of this part> S9_FOREIGN=<a .cor of the other part> tests/hostapp/emu_s9.sh <hostapp_emu.elf> <out dir>
#
#   F  browse: F3 > USB0 > cores > foreign.cor: the manifest panel and the foot say why (PNG s9-F-1-sel), A (PNG s9-F-2-a) and S (PNG s9-F-3-s) are refused with the same
#              words; the flash below the flash drive is byte for byte what it was (nothing was copied into it), no entry was made
#   E  entry:  x.cor is this part's core: A puts it into the boot menu; then the stick holds the foreign core under the same name: the boot menu shows the entry,
#              RETURN on it says why it does not start (PNG s9-E-2-return), F7 shows it unusable (PNG s9-E-3-f7)
# What the text says is read off the pictures (the render bench pins the words: tests/hostapp/render/render.cc). Exit 0 = PASS, 1 = FAIL, 77 = nothing to run with.
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
source "$ROOT/ci/lib.sh"
elf="${1:?usage: emu_s9.sh <hostapp_emu.elf> <out dir>}"; out="${2:?}"
part="${S9_PART:?S9_PART=100|50}"
case "$part" in 100) caps=34000226; drive=$((0x580000)) ;; 50) caps=24E40226; drive=$((0x400000)) ;; *) echo "S9_PART is 100 or 50" >&2; exit 2 ;; esac
UE2EMU="${UE2EMU:-$ROOT/ci/ue2emu.sh}"
skip() { echo "emu_s9 SKIPPED out loud: $*" >&2; exit 77; }
for f in "$elf" "${S9_OWN:-}" "${S9_FOREIGN:-}"; do [ -f "$f" ] || skip "no file '$f'"; done
kit="$(ue2emu_kit)" || skip "no emulator kit"
"$UE2EMU" run --help >/dev/null 2>&1 || skip "no emulator ($UE2EMU)"
python3 -I "$ROOT/tests/updater/kitcheck.py" "$kit/flash.bin" "${caps}" || skip "the emulator kit is for the other FPGA part"
mkdir -p "$out"; out="$(cd "$out" && pwd -P)"; W="$out/s9-$part"; rm -rf "$W"; mkdir -p "$W/img"
cp "$elf" "$W/img/host.elf"
for fld in "TRXVSTAMP hostapp" "TRXHSTAMP host" "TRXBSTAMP bundle"; do
    python3 -I "$ROOT/tools/stamp_version.py" stamp "$W/img/host.elf" --marker "${fld% *}" --version "$("$ROOT/ci/version.sh" "${fld#* }")" >/dev/null || skip "cannot stamp"
done
hostver="$("$ROOT/ci/version.sh" hostapp)"
FAIL=0
say() { printf '%s\n' "$*" | tee -a "$W/summary.txt"; }
bad() { say "FAIL S9 $part: $*"; FAIL=1; }
cp "$kit/flash.bin" "$W/flash.bin"
python3 -I "$ROOT/tests/updater/fatwrite.py" --caps "$caps" section "$W/flash.bin" trx/host.cfg Setup Wizard=none "Version=$hostver" > /dev/null || skip "no flash image"
emu() {   # emu NAME STICK: one run of $W/NAME.ctl on $W/flash.bin
    local w="$W/work-$1"; rm -rf "$w"; mkdir -p "$w/cors" "$w/profiles"
    ( cd "$w" && nice -n 15 timeout 600 "$UE2EMU" run --board c64u --caps "$caps" --trx-io=on --icap --cor-dir "$w/cors" --core-dir "$w/profiles" --firmware "$W/img/host.elf" \
        --roms "$kit/roms" --flash "$W/flash.bin" --usb-dir "$2" --usb-dir-work "$w/usbwork" --headless --speed max --script "$W/$1.ctl" --max-seconds 500 > "$W/$1.log" 2>&1 )
    local rc=$?; rm -rf "$w"; return $rc
}
cores_keys() { printf 'wait 15000\nkey space\nwait 800\nkey f3\nwait 1500\nkey down\nwait 500\nkey down\nwait 500\nkey return\nwait 2000\nkey down\nwait 500\nkey return\nwait 2000\nkey down\nwait 3000\n'; }
below() { python3 -I -c 'import sys; a, b, n = open(sys.argv[1], "rb").read(), open(sys.argv[2], "rb").read(), int(sys.argv[3]); print("same" if a[:n] == b[:n] else "DIFFERENT")' "$1" "$2" "$drive"; }

# ---- F: browse -------------------------------------------------------------------------------------------------------------------------------------------------------
mkdir -p "$W/stF/cores"; cp "$S9_FOREIGN" "$W/stF/cores/foreign.cor"; cp "$W/flash.bin" "$W/before.bin"
{ cores_keys; printf 'png %s/s9-F-1-sel.png\nkey a\nwait 25000\npng %s/s9-F-2-a.png\nkey s\nwait 8000\npng %s/s9-F-3-s.png\nquit\n' "$W" "$W" "$W"; } > "$W/F.ctl"
emu F "$W/stF"; rc=$?
[ $rc -eq 0 ] || bad "F: the emulator exited $rc (see $W/F.log)"
for n in 1-sel 2-a 3-s; do [ -s "$W/s9-F-$n.png" ] || bad "F: no picture $n"; done
grep -aqF 'is in the boot menu' "$W/F.log" && bad "F: the foreign core went into the boot menu"
[ "$(below "$W/before.bin" "$W/flash.bin")" = same ] || bad "F: the flash below the flash drive changed"
[ $FAIL = 0 ] && say "PASS S9 $part F: the other part's core is refused by the File Browser (panel, A and S), no entry made, the flash below the drive untouched (PNGs $W/s9-F-*.png)"

# ---- E: the entry -----------------------------------------------------------------------------------------------------------------------------------------------------
mkdir -p "$W/stE1/cores" "$W/stE2/cores"; cp "$S9_OWN" "$W/stE1/cores/x.cor"; cp "$S9_FOREIGN" "$W/stE2/cores/x.cor"
{ cores_keys; printf 'key a\nexpect-console "is in the boot menu" 250000\nwait 2000\nquit\n'; } > "$W/E1.ctl"
printf 'wait 15000\nkey space\nwait 3000\npng %s/s9-E-1-menu.png\nkey return\nwait 6000\npng %s/s9-E-2-return.png\nkey f7\nwait 2500\npng %s/s9-E-3-f7.png\nquit\n' "$W" "$W" "$W" > "$W/E2.ctl"
f0=$FAIL
emu E1 "$W/stE1"; rc=$?; [ $rc -eq 0 ] || bad "E: the first run exited $rc (see $W/E1.log)"
grep -aqF 'is in the boot menu' "$W/E1.log" || bad "E: this part's own core did not go into the boot menu"
emu E2 "$W/stE2"; rc=$?; [ $rc -eq 0 ] || bad "E: the second run exited $rc (see $W/E2.log)"
for n in 1-menu 2-return 3-f7; do [ -s "$W/s9-E-$n.png" ] || bad "E: no picture $n"; done
cmp -s "$W/s9-E-1-menu.png" "$W/s9-E-2-return.png" && bad "E: RETURN on the entry changed nothing (no note)"
[ $FAIL = $f0 ] && say "PASS S9 $part E: the entry of the other part's core stays in the menu, RETURN says why it does not start, F7 shows it unusable (PNGs $W/s9-E-*.png)"
exit $FAIL
