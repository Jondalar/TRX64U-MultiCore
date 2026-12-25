#!/usr/bin/env bash
# T355 S3: the update by .txu from a host with today's unpacked image to the packed one and back, in ue2emu on the RISC-V host app with the emulator's flash chip (the build with
# HOSTAPP_EMU_FLASH, hostapp_emu.elf). The host app is the released code path of 0.4.0 (the check, the seal, the write, the record, the recovery copy); what the run proves is that
# those paths take a packed image as they take any other: after each step the flash at 0x220000 holds exactly the .txu's app part, and the guard's record names its length and CRC-32.
#   tests/hostapp/emu_t355_update.sh <hostapp_emu.elf> <packed .txu> <unpacked .txu> <out dir>
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
U="${UE2EMU_DIR:-$ROOT/../u64-emulator}"
BIN="$U/target/release/ue2emu"
elf="${1:?usage}"; pk="${2:?}"; raw="${3:?}"; out="${4:?}"
[[ -x "$BIN" && -f "$elf" && -f "$pk" && -f "$raw" ]] || { echo "emu_t355_update: need the emulator at $BIN and the files" >&2; exit 2; }
mkdir -p "$out"; out="$(cd "$out" && pwd)"
fails=0
# an installed host whose application slot holds today's pattern (the sectors of a real update are never blank), the wizard off
cp "$U/run/flash.bin" "$out/flash.bin"
python3 -I - "$out/flash.bin" <<'PY'
import sys
f = open(sys.argv[1], "r+b"); f.write(bytes(((i * 7 + 0x21) & 0xFF) | 1 for i in range(0x240000))); f.close()
PY
hostcfg() { python3 -I "$ROOT/tests/updater/fatwrite.py" section "$out/flash.bin" trx/host.cfg Setup Wizard=none "Version=$(python3 -I "$ROOT/tools/stamp_version.py" read "$elf" | head -1)" > /dev/null || exit 2; }
hostcfg
step() {   # name txu: F3, USB0, the file, U, Y, then the write
  local n="$1" t="$2"
  hostcfg                                     # the host the emulator runs is the same ELF every time: the version it keeps in host.cfg is its own, not the update's (no update flow of its own at the start)
  rm -rf "$out/$n"; mkdir -p "$out/$n/stick" "$out/$n/usbwork"; cp "$t" "$out/$n/stick/"
  cat > "$out/$n/run.ctl" <<EOF
wait 15000
key f3
wait 1500
key down
wait 500
key down
wait 500
key return
wait 2500
key down
wait 500
key down
wait 800
key u
wait 50000
key y
wait 3000
key y
wait 150000
png $out/$n/done.png
quit
EOF
  nice -n 15 "$BIN" run --board c64u --trx-io=on --firmware "$elf" --roms "$U/firmware/1541ultimate/roms" --flash "$out/flash.bin" --usb-dir "$out/$n/stick" --usb-dir-work "$out/$n/usbwork" \
       --headless --speed max --script "$out/$n/run.ctl" --max-seconds 330 > "$out/$n/emu.log" 2>&1
  cp "$out/flash.bin" "$out/$n/flash_after.bin"
}
check() {   # name txu: the flash holds the app part and the record names it
  python3 -I - "$out/$1/flash_after.bin" "$2" <<'PY'
import struct, sys, zlib
fl = open(sys.argv[1], "rb").read()
t = open(sys.argv[2], "rb").read()
sys.path.insert(0, "tools")
n = struct.unpack_from("<I", t, 24)[0]
app = None
for k in range(n):
    kind, off, size, addr = struct.unpack_from("<IIII", t, 76 + 48 * k)
    if kind == 2:
        app = t[off:off + size]
assert app, "no app part"
got = fl[0x220000:0x220000 + len(app)]
ok = got == app
rec = fl[0x21F000:0x21F000 + 16]
m, l, c, k = struct.unpack("<IIII", rec)
rok = m == 0x47585254 and k == (~(m ^ l ^ c)) & 0xFFFFFFFF and l == len(app) and c == zlib.crc32(app)
print("app part %d bytes %s in the flash; record %s (len %d crc %08x, want %d %08x)" % (len(app), "equal" if ok else "DIFFERENT", "right" if rok else "WRONG", l, c, len(app), zlib.crc32(app)))
sys.exit(0 if ok and rok else 1)
PY
}
step s3_to_packed "$pk"
if check s3_to_packed "$pk" > "$out/s3_to_packed/check.txt" 2>&1; then echo "PASS 0.3.7 image -> packed: $(cat "$out/s3_to_packed/check.txt")"; else echo "FAIL 0.3.7 image -> packed: $(cat "$out/s3_to_packed/check.txt")"; fails=$((fails + 1)); fi
step s3_back "$raw"
if check s3_back "$raw" > "$out/s3_back/check.txt" 2>&1; then echo "PASS packed -> unpacked image: $(cat "$out/s3_back/check.txt")"; else echo "FAIL packed -> unpacked image: $(cat "$out/s3_back/check.txt")"; fails=$((fails + 1)); fi
echo "emu_t355_update: $fails FAIL"
exit "$fails"
