#!/usr/bin/env bash
# T53 8.3 S7 in ue2emu: the host's own update by a .txu, the refusal of the other part's .txu, the guard's record, the recovery program, and the flash image compared with
# the table of flashregion.h, on a 100T machine (--board c64u --caps 34000226) and on a 50T one (24E40226).
#
#   S7_PART=100|50 S7_BIT=<host .bit of this part> S7_OTHER_BIT=<host .bit of the other part> S7_APP=<hostapp.app> [S7_REF=<hostapp_emu.elf of origin/integration>]
#       tests/hostapp/emu_s7.sh <hostapp_emu.elf> <hostrecovery.elf> <out dir>
#
# The machine starts as an installed host: the flash holds package A (host bitstream at 0, application at the part's application address) and /Flash/trx/host.cfg
# (Wizard=none, this build's Version, as tests/hostapp/emu_t328.sh makes it). ue2emu has no boot ROM (the emulator's S46 section 5: no boot from the flash), so the
# decision "the application is damaged: start the recovery program" is the boot ROM's and is proven in host/sim/flash_boot; here the recovery program is started by hand
# on the damaged flash and what it does is checked.
#   U  update:   F3, update.txu (package B: another bitstream and application) -> U, Y, Y -> the write, the result page. Checked: "update write: ok", the bitstream
#                and the application in the flash are B's at the part's addresses, the guard's recovery copy and record are written (guard.cc), and every byte that changed lies
#                in a region of the part's table (bitstream slot, recovery slot, record, application slot up to B's length, flash drive, settings). The restart itself is the
#                ESP32's power cycle, which ue2emu does not have ("the restart did not happen", PNG U-4): the flash slot is the evidence
#   N  new host: the application the flash holds after U, cut out of the flash at the part's application address, run as the firmware on the same machine (what the boot ROM
#                does after the power cycle: copy the slot to 0x30000, start it): the host comes up, its F8 Board box names the part
#   R  refusal:  the other part's package: the host refuses it with its words and the flash is byte for byte what it was
#   G  recovery: the flash of U with one byte of the application flipped, hostrecovery.elf as the firmware: it finds the copy on the flash drive (at the part's drive address),
#                checks its CRC against the record and starts the host. (The host's repair of the flash after such a start needs the boot ROM's verdict register, which ue2emu
#                does not model: the host says "started by something else" and repairs nothing; that step is host/sim/flash_boot's and the board's.)
#   C  (50T with S7_REF) the flash U leaves is byte for byte the one origin/integration's host leaves (the flash drive's settings excepted: compared below the drive)
# Exit 0 = PASS, 1 = FAIL, 77 = nothing to run with.
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
source "$ROOT/ci/lib.sh"
elf="${1:?usage: emu_s7.sh <hostapp_emu.elf> <hostrecovery.elf> <out dir>}"; rec="${2:?}"; out="${3:?}"
part="${S7_PART:?S7_PART=100|50}"
case "$part" in 100) caps=34000226; other=50 ;; 50) caps=24E40226; other=100 ;; *) echo "S7_PART is 100 or 50" >&2; exit 2 ;; esac
UE2EMU="${UE2EMU:-$ROOT/ci/ue2emu.sh}"
skip() { echo "emu_s7 SKIPPED out loud: $*" >&2; exit 77; }
for f in "$elf" "$rec" "${S7_BIT:-}" "${S7_OTHER_BIT:-}" "${S7_APP:-}"; do [ -f "$f" ] || skip "no file '$f'"; done
kit="$(ue2emu_kit)" || skip "no emulator kit"
"$UE2EMU" run --help >/dev/null 2>&1 || skip "no emulator ($UE2EMU)"
python3 -I "$ROOT/tests/updater/kitcheck.py" "$kit/flash.bin" "${caps}" || skip "the emulator kit is for the other FPGA part"
mkdir -p "$out"; out="$(cd "$out" && pwd -P)"; rm -rf "$out"/s7-* "$out/img"; mkdir -p "$out/img"
cp "$elf" "$out/img/host.elf"
for fld in "TRXVSTAMP hostapp" "TRXHSTAMP host" "TRXBSTAMP bundle"; do
    python3 -I "$ROOT/tools/stamp_version.py" stamp "$out/img/host.elf" --marker "${fld% *}" --version "$("$ROOT/ci/version.sh" "${fld#* }")" >/dev/null || skip "cannot stamp"
done
hostver="$("$ROOT/ci/version.sh" hostapp)"
W="$out/s7-$part"; mkdir -p "$W"
FAIL=0
say() { printf '%s\n' "$*" | tee -a "$W/summary.txt"; }
bad() { say "FAIL S7 $part: $*"; FAIL=1; }

# the packages: A is what the flash holds, B the update, X the other part's package (a different bitstream of the other part)
python3 -I - "$S7_BIT" "$S7_OTHER_BIT" "$S7_APP" "$W" "$ROOT/tools" "$part" <<'PY' || skip "the packages could not be made"
import sys
bit, obit, app, W, tools, part = sys.argv[1:7]
sys.path.insert(0, tools)
import txu_pack as X
def flip(b, at):
    b = bytearray(b); b[at] ^= 0x5A; return bytes(b)
b, o, a = open(bit, "rb").read(), open(obit, "rb").read(), open(app, "rb").read()
for name, hb, ab, ver in (("A", flip(b, len(b) // 2), flip(a, len(a) // 2), "main-aaaaaaa1"), ("B", b, a, "main-bbbbbbb2"), ("X", o, a, "main-ccccccc3")):
    pt = None if name != "X" else ("50t" if part == "100" else "100t")
    open("%s/%s.bit" % (W, name), "wb").write(hb)
    open("%s/%s.app" % (W, name), "wb").write(ab)
    open("%s/%s.txu" % (W, name), "wb").write(X.pack(host=hb, app=ab, version=ver, commit=ver[-8:], part=pt))
PY

# the part's table (host/app/lib/flashregion.h)
if [ "$part" = 100 ]; then bit_slot=$((0x380000)); rec_addr=$((0x380000)); recd_addr=$((0x3BF000)); app_addr=$((0x3C0000)); drive=$((0x580000))
else bit_slot=$((0x1E0000)); rec_addr=$((0x1E0000)); recd_addr=$((0x21F000)); app_addr=$((0x220000)); drive=$((0x400000)); fi

start_flash() {   # start_flash OUT.bin: the installed host A
    python3 -I - "$1" "$W/A.bit" "$W/A.app" "$app_addr" <<'PY' || return 1
import sys
out, bit, app, aa = sys.argv[1], sys.argv[2], sys.argv[3], int(sys.argv[4])
b = bytearray(b"\xff" * (16 << 20))
bb, ab = open(bit, "rb").read(), open(app, "rb").read()
b[0:len(bb)] = bb
b[aa:aa + len(ab)] = ab
open(out, "wb").write(b)
PY
    python3 -I "$ROOT/tests/updater/fatwrite.py" --caps "$caps" section "$1" trx/host.cfg Setup Wizard=none "Version=$hostver" > /dev/null
}
emu() {   # emu NAME FIRMWARE STICKDIR [max-seconds]: one run of $W/NAME.ctl on $W/NAME.bin
    local n=$1 fw=$2 st=$3 w="$W/work-$1"
    rm -rf "$w"; mkdir -p "$w/cors" "$w/profiles"
    ( cd "$w" && nice -n 15 timeout 900 "$UE2EMU" run --board c64u --caps "$caps" --trx-io=on --icap --cor-dir "$w/cors" --core-dir "$w/profiles" --firmware "$fw" \
        --roms "$kit/roms" --flash "$W/$n.bin" --usb-dir "$st" --usb-dir-work "$w/usbwork" --headless --speed max --script "$W/$n.ctl" --max-seconds "${4:-800}" > "$W/$n.log" 2>&1 )
    local rc=$?
    rm -rf "$w"
    return $rc
}
# the keys of the update: F3, USB0, the file, U, (the package is checked), Y, Y (the last question), (the write), the result page, RETURN
upd_keys() {   # upd_keys PNGPREFIX WAITFOR: WAITFOR is the console line the run waits for after Y ("" = none: a refused package)
    printf 'wait 15000\nkey space\nwait 800\nkey f3\nwait 1500\nkey down\nwait 500\nkey down\nwait 500\nkey return\nwait 2000\nkey down\nwait 1500\npng %s-1-file.png\nkey u\n' "$1"
    if [ -n "$2" ]; then
        printf 'expect-console "asked for" 300000\nwait 1500\npng %s-2-ask.png\nkey y\nwait 2500\npng %s-2b-last.png\nkey y\nexpect-console "update write:" 600000\nwait 4000\npng %s-3-result.png\nkey return\nwait 6000\npng %s-4-after.png\nquit\n' "$1" "$1" "$1" "$1"
    else
        printf 'wait 90000\npng %s-2-refused.png\nquit\n' "$1"
    fi
}
region_check() {   # region_check BEFORE AFTER BLEN ALEN: every changed byte lies in the part's regions; prints what is wrong
    python3 -I - "$1" "$2" "$bit_slot" "$rec_addr" "$recd_addr" "$app_addr" "$drive" "$3" "$4" <<'PY'
import sys
bf, af = open(sys.argv[1], "rb").read(), open(sys.argv[2], "rb").read()
bit_slot, rec, recd, app, drive, blen, alen = [int(x) for x in sys.argv[3:10]]
SEC = 0x1000
alen = (alen + SEC - 1) // SEC * SEC
ok = [(0, bit_slot), (rec, recd), (recd, app), (app, app + alen), (drive, 0xFE8000), (0xFE8000, 1 << 24)]
bad = []
i = 0
n = len(bf)
while i < n:
    if bf[i] != af[i]:
        j = i
        while j < n and bf[j] != af[j]: j += 1
        if not any(a <= i and j <= b for a, b in ok):
            bad.append("0x%06x-0x%06x" % (i, j))
        i = j
    else:
        i += 1
print(" ".join(bad[:8]))
PY
}
same_range() { python3 -I -c 'import sys; a, b, lo, hi = open(sys.argv[1], "rb").read(), open(sys.argv[2], "rb").read(), int(sys.argv[3]), int(sys.argv[4]); print("same" if a[lo:hi] == b[lo:hi] else "DIFFERENT")' "$1" "$2" "$3" "$4"; }

blen=$(stat -f %z "$W/B.bit" 2>/dev/null || stat -c %s "$W/B.bit"); alen=$(stat -f %z "$W/B.app" 2>/dev/null || stat -c %s "$W/B.app")
# ---- U: the update ------------------------------------------------------------------------------------------------------------------------------------------------------
rm -rf "$W/stickU"; mkdir -p "$W/stickU"; cp "$W/B.txu" "$W/stickU/update.txu"
start_flash "$W/U.bin" || skip "no start flash"; cp "$W/U.bin" "$W/U-before.bin"
upd_keys "$W/U" yes > "$W/U.ctl"
emu U "$out/img/host.elf" "$W/stickU"; rc=$?
[ $rc -eq 0 ] || bad "U: the emulator exited $rc (see $W/U.log)"
grep -aqE '\[host\] update write: ok' "$W/U.log" || bad "U: no 'update write: ok' line"
grep -aqE '\[host\] guard: copy ok .*record ok' "$W/U.log" || bad "U: the guard's recovery copy and record were not written"
grep -aq 'update write: ok' "$W/U.log" && [ -s "$W/U-4-after.png" ] || bad "U: no result page"
[ "$(python3 -I -c 'import sys; b = open(sys.argv[1], "rb").read(); n = int(sys.argv[3]); print(b[:n] == open(sys.argv[2], "rb").read())' "$W/U.bin" "$W/B.bit" "$blen")" = True ] || bad "U: the flash does not hold B's bitstream at 0"
[ "$(python3 -I -c 'import sys; b = open(sys.argv[1], "rb").read(); a = int(sys.argv[3]); d = open(sys.argv[2], "rb").read(); print(b[a:a + len(d)] == d)' "$W/U.bin" "$W/B.app" "$app_addr")" = True ] || bad "U: the flash does not hold B's application at $(printf 0x%06X $app_addr)"
rc_bad="$(region_check "$W/U-before.bin" "$W/U.bin" "$blen" "$alen")"; [ -z "$rc_bad" ] || bad "U: bytes changed outside the part's regions: $rc_bad"
# the control of the region check: one byte changed behind B's application, where the table has nothing (the rest of the application slot; on a 50T the flash drive's first sector is its own)
cp "$W/U.bin" "$W/Uc.bin"; python3 -I -c 'import sys; f = open(sys.argv[1], "r+b"); f.seek(int(sys.argv[2])); f.write(b"\x00"); f.close()' "$W/Uc.bin" $((app_addr + ((alen + 0xFFF) / 0x1000) * 0x1000 + 0x2000))
[ -n "$(region_check "$W/U-before.bin" "$W/Uc.bin" "$blen" "$alen")" ] || bad "U: the region check did not see a byte behind the application slot's used part (control)"
rm -f "$W/Uc.bin"
[ "$(python3 -I -c 'import sys; b = open(sys.argv[1], "rb").read(); r = int(sys.argv[2]); print(b[r:r + 4].hex(), b[r:r + 4] != b"\xff" * 4)' "$W/U.bin" "$recd_addr" | cut -d' ' -f2)" = True ] || bad "U: no guard record at $(printf 0x%06X $recd_addr)"
[ "$(same_range "$W/U-before.bin" "$W/U.bin" $((app_addr + alen + 0x1000)) $drive)" = same ] || bad "U: the rest of the application slot, behind B's application, changed"
[ $FAIL = 0 ] && say "PASS S7 $part U: update by .txu to the end (update write: ok, guard copy and record), B's bitstream and application at their addresses, every changed byte inside the table's regions (PNGs $W/U-*.png)"

# ---- C: origin/integration's host writes the same bytes (50T, S7_REF) ------------------------------------------------------------------------------------------------------
if [ -n "${S7_REF:-}" ] && [ "$part" = 50 ]; then
    mkdir -p "$W/ref"; cp "$S7_REF" "$W/ref/host.elf"
    for fld in "TRXVSTAMP hostapp" "TRXHSTAMP host" "TRXBSTAMP bundle"; do
        python3 -I "$ROOT/tools/stamp_version.py" stamp "$W/ref/host.elf" --marker "${fld% *}" --version "$("$ROOT/ci/version.sh" "${fld#* }")" >/dev/null || skip "cannot stamp the reference"
    done
    start_flash "$W/C.bin" || skip "no start flash"
    upd_keys "$W/C" yes > "$W/C.ctl"
    emu C "$W/ref/host.elf" "$W/stickU"; rc=$?
    f0=$FAIL
    [ $rc -eq 0 ] || bad "C: the reference run exited $rc (see $W/C.log)"
    grep -aqE '\[host\] update write: ok' "$W/C.log" || bad "C: the reference host did not finish the update"
    [ "$(same_range "$W/C.bin" "$W/U.bin" 0 $drive)" = same ] || bad "C: the flash below the flash drive differs from what origin/integration's host leaves"
    [ "$(same_range "$W/C.bin" "$W/U.bin" $drive $((16 << 20)))" = same ] || say "NOTE C: the flash drive / settings differ from the reference's (timestamps and the host's own files)"
    [ $FAIL = $f0 ] && say "PASS S7 $part C: below the flash drive (0x000000-$(printf 0x%06X $drive)) this host and origin/integration's leave byte-identical flashes after the same .txu"
fi

# ---- R: the other part's package is refused, nothing written -------------------------------------------------------------------------------------------------------------
rm -rf "$W/stickR"; mkdir -p "$W/stickR"; cp "$W/X.txu" "$W/stickR/update.txu"
start_flash "$W/R.bin" || skip "no start flash"; cp "$W/R.bin" "$W/R-before.bin"
upd_keys "$W/R" "" > "$W/R.ctl"
emu R "$out/img/host.elf" "$W/stickR"; rc=$?
f0=$FAIL
[ $rc -eq 0 ] || bad "R: the emulator exited $rc (see $W/R.log)"
grep -aqE '\[host\] update from update.txu refused: the update file is for the other FPGA part of this board family' "$W/R.log" || bad "R: no refusal line in the log"
grep -aqF 'update write:' "$W/R.log" && bad "R: the host wrote"
[ "$(same_range "$W/R-before.bin" "$W/R.bin" 0 $drive)" = same ] || bad "R: the flash below the drive changed"
[ "$(same_range "$W/R-before.bin" "$W/R.bin" $drive $((16 << 20)))" = same ] || say "NOTE R: the flash drive or the settings differ from before (the host's own host.cfg and settings writes at start); region_check: $(region_check "$W/R-before.bin" "$W/R.bin" 0 0)"
[ $FAIL = $f0 ] && say "PASS S7 $part R: the package of the $other T refused, nothing below the flash drive written (PNGs $W/R-*.png): $(grep -aoE 'refused: .*' "$W/R.log" | head -1 | cut -c1-120)"

# ---- N: the new host, started from the slot the update wrote ---------------------------------------------------------------------------------------------------------
python3 -I - "$W/U.bin" "$W/N.app" "$app_addr" "$alen" <<'PY'
import sys
b = open(sys.argv[1], "rb").read(); a, n = int(sys.argv[3]), int(sys.argv[4])
open(sys.argv[2], "wb").write(b[a:a + n])
PY
cp "$W/U.bin" "$W/N.bin"
mkdir -p "$W/stickN"
printf 'wait 15000\nkey space\nwait 800\nkey f8\nwait 2500\npng %s/N-1-f8.png\nquit\n' "$W" > "$W/N.ctl"
f0=$FAIL
emu N "$W/N.app" "$W/stickN" 300; rc=$?
[ $rc -eq 0 ] || bad "N: the emulator exited $rc (see $W/N.log)"
grep -aqE '\*\*\* FPGA part: XC7A' "$W/N.log" || bad "N: the new host did not name its FPGA part"
grep -aqF "$( [ "$part" = 100 ] && echo XC7A100T || echo XC7A50T )" "$W/N.log" || bad "N: the new host does not name the part $part"
[ $FAIL = $f0 ] && say "PASS S7 $part N: the application the update wrote started on the same machine and named its part: $(grep -aoE '\*\*\* FPGA part: [^*]*' "$W/N.log" | head -1) (PNG $W/N-1-f8.png)"

# ---- G: the recovery program on a damaged application ---------------------------------------------------------------------------------------------------------------
cp "$W/U.bin" "$W/G.bin"
python3 -I - "$W/G.bin" "$app_addr" "$alen" <<'PY'
import sys
f = open(sys.argv[1], "r+b"); a, n = int(sys.argv[2]), int(sys.argv[3])
f.seek(a + n // 2); b = f.read(1); f.seek(a + n // 2); f.write(bytes([b[0] ^ 0xA5])); f.close()
PY
cp "$W/G.bin" "$W/G-before.bin"
mkdir -p "$W/stickG"
printf 'wait 40000\npng %s/G-1.png\nwait 40000\npng %s/G-2.png\nquit\n' "$W" "$W" > "$W/G.ctl"
f0=$FAIL
emu G "$rec" "$W/stickG" 300; rc=$?
[ $rc -eq 0 ] || bad "G: the emulator exited $rc (see $W/G.log)"
grep -aqE "recovery: starting the application from the flash drive: $alen bytes, crc [0-9A-F]+, record equal" "$W/G.log" || bad "G: the recovery program did not start the copy from the flash drive ($(grep -a 'recovery:' "$W/G.log" | head -2 | tr '\n' '|' | cut -c1-200))"
[ "$(same_range "$W/G-before.bin" "$W/G.bin" 0 $drive)" = same ] || bad "G: the recovery program wrote below the flash drive (it writes nothing)"
[ $FAIL = $f0 ] && say "PASS S7 $part G: with a damaged application the recovery program found the copy on the flash drive at $(printf 0x%06X $drive), its CRC matched the record, it started the host and wrote nothing: $(grep -aoE 'recovery: starting[^|]*' "$W/G.log" | head -1)"
exit $FAIL
