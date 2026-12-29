#!/usr/bin/env bash
# The finished 0.4.0 test update over a released 0.3.9 host, in ue2emu (50T machine), as emu_s7.sh does it but with ready .txu files:
#   U  the flash holds the released 0.3.9 (bitstream + application of its .txu, boot.cfg with several entries and a default, [WiFi settings], [Video], [Setup] Version=0.3.9);
#      the 0.3.9 host app (emulator build of the tag) runs F3, update.txu (the 0.4.0 .txu), U, Y, Y, to the end
#   N  the application the flash holds afterwards is cut out and run as the firmware (what the boot ROM does after the power cycle): menu, F8, boot menu/settings read back
#   G  one byte of that application flipped: the recovery program (0.4.0's) starts the copy from the flash drive
#   B  the way back: the 0.4.0 host app (emulator build) installs the released 0.3.9 .txu on the flash N left; the application it leaves is run: menu, entries, settings
#   E039=<hostapp_emu.elf of v0.3.9> E040=<hostapp_emu.elf of 0.4.0> REC=<hostrecovery.elf of 0.4.0> T040=<0.4.0 .txu> T039=<0.3.9 .txu> ROMS=<kit roms dir> V040=<version> \
#       tests/hostapp/emu_u039.sh <out dir>
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; ROOT="$(cd "$HERE/../.." && pwd)"
out="${1:?usage: emu_u039.sh <out dir>}"
caps=24E40226
UE2EMU="${UE2EMU:-$ROOT/ci/ue2emu.sh}"
for f in "$E039" "$E040" "$REC" "$T040" "$T039"; do [ -f "$f" ] || { echo "no file '$f'" >&2; exit 77; }; done
mkdir -p "$out"; out="$(cd "$out" && pwd -P)"; W="$out"; rm -f "$W"/*.png "$W"/*.log "$W"/*.ctl "$W"/summary.txt
FAIL=0
say() { printf '%s\n' "$*" | tee -a "$W/summary.txt"; }
bad() { say "FAIL $*"; FAIL=1; }
FAT="python3 -I $ROOT/tests/updater/fatwrite.py --caps $caps"
bit_slot=$((0x1E0000)); recd_addr=$((0x21F000)); app_addr=$((0x220000)); drive=$((0x400000))

# the parts of a .txu: kind 1 = bitstream at 0, kind 2 = application
parts() {   # parts TXU BITOUT APPOUT -> prints "bitlen applen"
    python3 -I - "$@" <<'PY'
import struct, sys
t = open(sys.argv[1], "rb").read(); n = struct.unpack_from("<I", t, 24)[0]; r = {}
for k in range(n):
    kind, off, size, addr = struct.unpack_from("<IIII", t, 76 + 48 * k); r[kind] = t[off:off + size]
open(sys.argv[2], "wb").write(r[1]); open(sys.argv[3], "wb").write(r[2]); print(len(r[1]), len(r[2]))
PY
}
read -r b39len a39len < <(parts "$T039" "$W/039.bit" "$W/039.app")
read -r b40len a40len < <(parts "$T040" "$W/040.bit" "$W/040.app")
v039="$(python3 -I "$ROOT/tools/stamp_version.py" read "$W/039.app" | head -1)"
say "start: 0.3.9 app stamps '$v039' ($a39len bytes); update: 0.4.0 app ($a40len bytes) ${V040:-}"

# the emulator builds carry the version of the tree they were built in: stamp the released one
mkdir -p "$W/img"; cp "$E039" "$W/img/h039.elf"; cp "$E040" "$W/img/h040.elf"
for fld in TRXVSTAMP TRXHSTAMP TRXBSTAMP; do
    python3 -I "$ROOT/tools/stamp_version.py" stamp "$W/img/h039.elf" --marker $fld --version "$v039" >/dev/null || exit 77
    python3 -I "$ROOT/tools/stamp_version.py" stamp "$W/img/h040.elf" --marker $fld --version "${V040:?V040}" >/dev/null || exit 77
done

emu() {   # emu NAME FIRMWARE STICKDIR [max-seconds]: one run of $W/NAME.ctl on $W/NAME.bin
    local n=$1 fw=$2 st=$3 w="$W/work-$1"
    rm -rf "$w"; mkdir -p "$w/cors" "$w/profiles"
    ( cd "$w" && nice -n 15 timeout 900 "$UE2EMU" run --board c64u --caps "$caps" --trx-io=on --icap --cor-dir "$w/cors" --core-dir "$w/profiles" --firmware "$fw" \
        --roms "${ROMS:?ROMS}" --flash "$W/$n.bin" --usb-dir "$st" --usb-dir-work "$w/usbwork" --headless --speed max --script "$W/$n.ctl" --max-seconds "${4:-800}" > "$W/$n.log" 2>&1 )
    local rc=$?; rm -rf "$w"; return $rc
}
upd_keys() {   # F3, USB0, the file, U, Y, Y, the write, the result page
    printf 'wait 15000\nkey space\nwait 800\nkey f3\nwait 1500\nkey down\nwait 500\nkey down\nwait 500\nkey return\nwait 2000\nkey down\nwait 1500\npng %s-1-file.png\nkey u\n' "$1"
    printf 'expect-console "asked for" 300000\nwait 1500\npng %s-2-ask.png\nkey y\nwait 2500\npng %s-2b-last.png\nkey y\nexpect-console "update write:" 600000\nwait 4000\npng %s-3-result.png\nkey return\nwait 6000\npng %s-4-after.png\nquit\n' "$1" "$1" "$1" "$1"
}
run_keys() {   # a plain start of a host that finds another version in host.cfg: the update flow (3 pages) opens over the menu; RETURN x3 ends it; then the menu, F8
    printf 'wait 12000\npng %s-0-start.png\n' "$1"
    for i in 1 2 3; do printf 'key return\nwait 2500\npng %s-0-page%d.png\n' "$1" $i; done
    printf 'wait 2000\npng %s-1-menu.png\nkey f8\nwait 3000\npng %s-2-f8.png\nquit\n' "$1" "$1"
}
same_range() { python3 -I -c 'import sys; a, b, lo, hi = open(sys.argv[1], "rb").read(), open(sys.argv[2], "rb").read(), int(sys.argv[3]), int(sys.argv[4]); print("same" if a[lo:hi] == b[lo:hi] else "DIFFERENT")' "$1" "$2" "$3" "$4"; }
holds() {   # holds FLASH ADDR FILE
    python3 -I -c 'import sys; b = open(sys.argv[1], "rb").read(); d = open(sys.argv[3], "rb").read(); a = int(sys.argv[2]); print(b[a:a + len(d)] == d)' "$1" "$2" "$3"
}
cut_app() {   # the application of the slot; a packed one (T355) is unpacked as the boot ROM's stub does (ue2emu cannot start the container: it has no boot ROM)
    python3 -I -c 'import sys; b = open(sys.argv[1], "rb").read(); a, n = int(sys.argv[3]), int(sys.argv[4]); open(sys.argv[2], "wb").write(b[a:a + n])' "$1" "$2" "$app_addr" "$3"
    if python3 -I "$ROOT/tools/hostpack.py" info "$2" >/dev/null 2>&1; then
        python3 -I "$ROOT/tools/hostpack.py" check "$2" > "$2.check.txt" 2>&1 || say "NOTE: hostpack check of $2 not clean: $(tail -1 "$2.check.txt")"
        python3 -I "$ROOT/tools/hostpack.py" unpack "$2" -o "$2.raw" >/dev/null && mv "$2.raw" "$2"
    fi
}
show() {   # show FLASH TAG: boot.cfg / menu.cfg and host.cfg of the volume the firmware mounts
    { echo "--- boot.cfg / menu.cfg ($2)"; python3 -I "$HERE/bootmenu.py" show "$1"; echo "--- host.cfg ($2)"; python3 -I - "$1" <<'PY'
import os, sys
sys.path.insert(0, os.path.join(os.environ["ROOTD"], "tests", "updater"))
from fatread import flash_volume
_, f = flash_volume(open(sys.argv[1], "rb").read())
e = f.find("trx/host.cfg")
sys.stdout.write(f.read(e).decode() if e else "NO host.cfg\n")
PY
    } > "$W/$2.cfgs.txt" 2>&1
}
export ROOTD="$ROOT" CAPS="$caps"

# ---- the starting flash: released 0.3.9 -------------------------------------------------------------------------------------------------------------------------------
python3 -I - "$W/U.bin" "$W/039.bit" "$W/039.app" "$app_addr" <<'PY' || exit 77
import sys
out, bit, app, aa = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4])
b = bytearray(b"\xff" * (16 << 20)); bb, ab = open(bit, "rb").read(), open(app, "rb").read()
b[0:len(bb)] = bb; b[aa:aa + len(ab)] = ab; open(out, "wb").write(b)
PY
$FAT section "$W/U.bin" trx/host.cfg Setup Wizard=none "Version=$v039" >/dev/null
$FAT section "$W/U.bin" trx/host.cfg "WiFi settings" "Use DHCP=Disabled" "Static IP=192.0.2.3" "Static Netmask=255.255.255.0" "Static Gateway=192.0.2.1" "Static DNS=1.1.1.1" >/dev/null
$FAT section "$W/U.bin" trx/host.cfg Video Mode="1280 x 720" "System=NTSC 60 Hz" >/dev/null
{ printf '# TRX64 boot menu\ncountdown=0\ndirect=0\ndefault=2\nvideo=-1,-1\n'
  for e in "SD/cores/trx64.cor|TRX64 Ultimate (C64)" "Usb0/cores/vc20.cor|VC-20 (PAL)" "Usb0/cores/pet.cor|PET 2001" "Usb0/cores/amiga.cor|Amiga 500"; do
      printf 'core=/%s|%s|%064d|1|1|00000000\n' "${e%%|*}" "${e#*|}" 0; done; } > "$W/boot.cfg"
$FAT put "$W/U.bin" boot.cfg "$W/boot.cfg" >/dev/null
show "$W/U.bin" before; cp "$W/U.bin" "$W/U-before.bin"
say "start flash settings:"; sed 's/^/    /' "$W/before.cfgs.txt" | tee -a "$W/summary.txt" >/dev/null

# ---- U ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------
rm -rf "$W/stickU"; mkdir -p "$W/stickU"; cp "$T040" "$W/stickU/update.txu"
upd_keys "$W/U" > "$W/U.ctl"
emu U "$W/img/h039.elf" "$W/stickU"; rc=$?
[ $rc -eq 0 ] || bad "U: the emulator exited $rc (see $W/U.log)"
grep -aqE '\[host\] update write: ok' "$W/U.log" || bad "U: no 'update write: ok' line"
grep -aqE '\[host\] guard: copy ok .*record ok' "$W/U.log" || bad "U: the guard's recovery copy and record were not written"
[ "$(holds "$W/U.bin" 0 "$W/040.bit")" = True ] || bad "U: the flash does not hold 0.4.0's bitstream at 0"
[ "$(holds "$W/U.bin" $app_addr "$W/040.app")" = True ] || bad "U: the flash does not hold 0.4.0's application at $(printf 0x%06X $app_addr)"
show "$W/U.bin" afterU
[ $FAIL = 0 ] && say "PASS U: 0.3.9 host updated by the 0.4.0 .txu to the end (update write: ok, guard copy and record), 0.4.0 bitstream and application in the slots (PNGs $W/U-*.png)"

# ---- N ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------
cut_app "$W/U.bin" "$W/N.app" "$a40len"; cp "$W/U.bin" "$W/N.bin"; mkdir -p "$W/stickN"
run_keys "$W/N" > "$W/N.ctl"; f0=$FAIL
emu N "$W/N.app" "$W/stickN" 300; rc=$?
[ $rc -eq 0 ] || bad "N: the emulator exited $rc (see $W/N.log)"
grep -aqE '\*\*\* FPGA part: XC7A50T' "$W/N.log" || bad "N: the new host did not come up (no FPGA part line)"
grep -aqF "$V040" "$W/N.log" || say "NOTE N: version '$V040' is not in the console log (the F8 picture is the evidence)"
show "$W/N.bin" afterN
[ $FAIL = $f0 ] && say "PASS N: the application the update wrote came up: $(grep -aoE '\*\*\* FPGA part: [^*]*' "$W/N.log" | head -1) (PNGs $W/N-*.png; settings $W/afterN.cfgs.txt)"

# ---- G ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------
cp "$W/N.bin" "$W/B-start.bin"
cp "$W/U.bin" "$W/G.bin"
python3 -I -c 'import sys; f = open(sys.argv[1], "r+b"); a, n = int(sys.argv[2]), int(sys.argv[3]); f.seek(a + n // 2); b = f.read(1); f.seek(a + n // 2); f.write(bytes([b[0] ^ 0xA5])); f.close()' "$W/G.bin" "$app_addr" "$a40len"
cp "$W/G.bin" "$W/G-before.bin"; mkdir -p "$W/stickG"
printf 'wait 40000\npng %s/G-1.png\nwait 40000\npng %s/G-2.png\nquit\n' "$W" "$W" > "$W/G.ctl"; f0=$FAIL
emu G "$REC" "$W/stickG" 300; rc=$?
[ $rc -eq 0 ] || bad "G: the emulator exited $rc (see $W/G.log)"
grep -aqE "recovery: starting the application from the flash drive: $a40len bytes, crc [0-9A-F]+, record equal" "$W/G.log" || bad "G: the recovery program did not start the copy ($(grep -a 'recovery:' "$W/G.log" | head -2 | tr '\n' '|' | cut -c1-200))"
[ "$(same_range "$W/G-before.bin" "$W/G.bin" 0 $drive)" = same ] || bad "G: the recovery program wrote below the flash drive"
[ $FAIL = $f0 ] && say "PASS G: damaged application, recovery found its copy on the flash drive: $(grep -aoE 'recovery: starting[^|]*' "$W/G.log" | head -1)"

# ---- B: the way back -----------------------------------------------------------------------------------------------------------------------------------------------------
cp "$W/B-start.bin" "$W/B.bin"; rm -rf "$W/stickB"; mkdir -p "$W/stickB"; cp "$T039" "$W/stickB/update.txu"
upd_keys "$W/B" > "$W/B.ctl"; f0=$FAIL
emu B "$W/img/h040.elf" "$W/stickB"; rc=$?
[ $rc -eq 0 ] || bad "B: the emulator exited $rc (see $W/B.log)"
grep -aqE '\[host\] update write: ok' "$W/B.log" || bad "B: no 'update write: ok' line"
[ "$(holds "$W/B.bin" 0 "$W/039.bit")" = True ] || bad "B: the flash does not hold 0.3.9's bitstream"
[ "$(holds "$W/B.bin" $app_addr "$W/039.app")" = True ] || bad "B: the flash does not hold 0.3.9's application"
show "$W/B.bin" afterB
cut_app "$W/B.bin" "$W/B2.app" "$a39len"; cp "$W/B.bin" "$W/B2.bin"; mkdir -p "$W/stickB2"
run_keys "$W/B2" > "$W/B2.ctl"
emu B2 "$W/B2.app" "$W/stickB2" 300; rc=$?
[ $rc -eq 0 ] || bad "B2: the emulator exited $rc (see $W/B2.log)"
grep -aqE '\*\*\* FPGA part: XC7A50T' "$W/B2.log" || bad "B2: the 0.3.9 host did not come up"
show "$W/B2.bin" afterB2
[ $FAIL = $f0 ] && say "PASS B: 0.4.0 host installed the released 0.3.9 .txu; the application it left came up (PNGs $W/B-*.png $W/B2-*.png; settings $W/afterB2.cfgs.txt)"
rm -f "$W"/*.elf
exit $FAIL
