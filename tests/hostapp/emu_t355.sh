#!/usr/bin/env bash
# T355 S4 (and S2's first lines): the packed host application in ue2emu. The emulator has no boot ROM: it loads the app part of a .txu to its record's address and starts there, which is
# what the boot ROM does with the image of the flash, and the stub's own flash reads (the recovery program) go to the emulated flash chip.
#   1. the good packed image: the stub unpacks it, the host application starts and reaches its first frame (the same lines as the unpacked image)
#   2. a flipped bit in the packed block (negative control of S4): the stub refuses, starts the recovery program from its slot in the flash, which finds hostrecovery.bin on a USB stick
#      and starts that (the good packed image); the host application says it was started by the recovery program
#   3. the control: the same damage with the check words made to agree with it: the stub starts the damaged image (so the refusal of 2 is the check's, nothing else)
#   4. a flipped bit and no recovery program in the flash: the stub says so and waits for JTAG, the application does not start
#   5. a flipped bit in the flash and the same damage in hostrecovery.bin on the SD card: the recovery program does not take the SD card again, it goes on to the USB stick
# Not part of CI (macOS, ../u64-emulator = UE2EMU_DIR).
#   tests/hostapp/emu_t355.sh <packed hostapp.app> <out dir> [seconds per run, default 60]
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
U="${UE2EMU_DIR:-$ROOT/../u64-emulator}"
BIN="$U/target/release/ue2emu"
app="${1:?usage: emu_t355.sh <packed hostapp.app> <out dir> [seconds]}"; out="${2:?out dir}"; secs="${3:-60}"
[[ -x "$BIN" && -f "$app" ]] || { echo "emu_t355: need the emulator at $BIN and the app" >&2; exit 2; }
mkdir -p "$out"; out="$(cd "$out" && pwd)"
fails=0
python3 -I "$ROOT/tools/hostpack.py" check "$app" > "$out/check.txt" || { echo "FAIL the app is not a good packed host application"; exit 1; }
# the damaged images, the recovery program and the stick, from the image itself
python3 -I - "$ROOT/tools" "$app" "$out" "$U/run/flash.bin" <<'PY' || exit 2
import os, struct, sys, zlib
sys.path.insert(0, sys.argv[1])
import hostpack as H
import txu_pack as X
app, out, flash = open(sys.argv[2], "rb").read(), sys.argv[3], open(sys.argv[4], "rb").read()
d = H.parse_desc(app)
raw = H.unpack(app)
# the recovery program the application carries: a record {0x1800000, len, 0x1800000}, its data and a CRC-32 trailer
i = raw.find(struct.pack("<I", 0x01800000))
rec = None
while i >= 0:
    dest, ln, run = struct.unpack_from("<III", raw, i)
    if dest == run == 0x01800000 and 0 < ln < 0x3EFF0 and i + 12 + ln + 4 <= len(raw) and zlib.crc32(raw[i:i + 12 + ln]) == struct.unpack_from("<I", raw, i + 12 + ln)[0]:
        rec = raw[i:i + 16 + ln]
        break
    i = raw.find(struct.pack("<I", 0x01800000), i + 4)
assert rec, "no recovery image inside the application"
pos = 12 + d["in_off"] + d["in_len"] // 2
bad = bytearray(app); bad[pos] ^= 0x08                               # a flipped bit in the middle of the packed block
try:
    H.unpack(bytes(bad)); raise SystemExit("the flipped bit was not found by the host-side check")
except H.PackError:
    pass
# the control: the damaged image with the check words of what it unpacks to (what the stub then accepts)
blk = bytes(bad[12 + d["in_off"]:12 + d["in_off"] + d["in_len"]])
dmg = H.lz4_decode(blk, d["out_len"])
s1, s2 = H.check_words(dmg, d["skips"])
ctl = bytearray(bad); o = 12 + 4 + 7 * 4
ctl[o:o + 8] = struct.pack("<II", s1, s2)
assert bytes(ctl) != bytes(bad)
def txu(name, img): open(os.path.join(out, name), "wb").write(X.pack(None, img, "0.3.7-t355", "abcdef0"))
txu("good.txu", app); txu("bad.txu", bytes(bad)); txu("ctl.txu", bytes(ctl))
f = bytearray(flash); f[0x1E0000:0x1E0000 + len(rec)] = rec
open(os.path.join(out, "flash_rec.bin"), "wb").write(f)
open(os.path.join(out, "flash_norec.bin"), "wb").write(flash)
os.makedirs(os.path.join(out, "badsd"), exist_ok=True)
open(os.path.join(out, "badsd", "hostrecovery.bin"), "wb").write(bytes(bad))
os.makedirs(os.path.join(out, "stick"), exist_ok=True)
open(os.path.join(out, "stick", "hostrecovery.bin"), "wb").write(app)
print("emu_t355: recovery image %d bytes, damage at +%d of the packed block, check words %08x %08x" % (len(rec), d["in_len"] // 2, s1, s2))
PY
run() {   # name txu flash [stick] [SD card image]
  local n="$1" t="$2" fl="$3" st="${4:-}" sd="${5:-}"
  mkdir -p "$out/$n/usbwork"; cp "$out/$fl" "$out/$n/flash.bin"
  nice -n 15 "$BIN" run --board c64u --trx-io=on --firmware "$out/$t" --roms "$U/firmware/1541ultimate/roms" --flash "$out/$n/flash.bin" ${st:+--usb-dir "$out/$st" --usb-dir-work "$out/$n/usbwork"} ${sd:+--sd "$out/$sd"} \
       --headless --speed max --max-seconds "$secs" > "$out/$n/emu.log" 2>&1
}
has() { grep -q -- "$2" "$out/$1/emu.log"; }
expect() { if has "$1" "$2"; then echo "PASS $1: $3"; else echo "FAIL $1: $3 (no \"$2\" in $out/$1/emu.log)"; fails=$((fails + 1)); fi; }
expect_not() { if has "$1" "$2"; then echo "FAIL $1: $3 (\"$2\" is in $out/$1/emu.log)"; fails=$((fails + 1)); else echo "PASS $1: $3"; fi; }
run s1_good good.txu flash_norec.bin
expect s1_good "TRX64 host app unpacked" "the stub unpacked the image"
expect s1_good "TRX64 Ultimate host boot app" "the host application started"
expect s1_good "first frame (splash) shown" "the host application reached its first frame"
expect s1_good "boot timing (ITU ms): stub entry" "the application reports the stub's readings"
expect_not s1_good "does not unpack" "no refusal"
run s4_flip bad.txu flash_rec.bin stick
expect s4_flip "the packed application does not unpack" "a flipped bit in the packed block is refused"
expect s4_flip "starting the recovery program" "the stub takes the way to the recovery program"
expect s4_flip "TRX64 host recovery program" "the recovery program from its slot in the flash ran"
expect s4_flip "recovery: starting the application from a USB stick" "it started the good image from the stick"
expect s4_flip "TRX64 host app unpacked" "the stub unpacked the good image"
expect s4_flip "guard: started by the recovery program" "the host application knows it was started by the recovery program"
run s4_control ctl.txu flash_rec.bin stick
expect_not s4_control "does not unpack" "control: with the check words matching the damage the stub does not refuse (the refusal above is the check's)"
expect s4_control "TRX64 host app unpacked" "control: the damaged image was started"
run s4_norec bad.txu flash_norec.bin
expect s4_norec "No usable recovery program" "no recovery program in the flash: the stub says so"
expect s4_norec "Waiting for JTAG image" "and waits for JTAG as the boot ROM does"
expect_not s4_norec "TRX64 Ultimate host boot app" "the damaged application did not start"
rm -f "$out/badsd.cdr"
hdiutil create -quiet -size 64m -fs "MS-DOS FAT16" -layout MBRSPUD -volname RECOVERY -srcfolder "$out/badsd" -format UDTO "$out/badsd" || { echo "FAIL s5: no SD card image"; fails=$((fails + 1)); }
run s5_next bad.txu flash_rec.bin stick badsd.cdr
expect s5_next "recovery: starting the application from the SD card" "the damaged image of the SD card was started first"
expect s5_next "going on with the next medium" "its refusal reached the recovery program"
expect s5_next "recovery: starting the application from a USB stick" "the good image of the stick came next"
expect s5_next "guard: started by the recovery program" "the host application runs"
echo "emu_t355: $fails FAIL"
exit "$fails"
