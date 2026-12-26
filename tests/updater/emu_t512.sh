#!/usr/bin/env bash
# T363 S8: the installer (vendor/gideon update_trx.cc, an --emu-test build, the 50T, no test menu) copies <id>.source to cores/<id>/ for a .cor it copied, leaves the record of a
# .cor that was already on the card byte for byte, copies none for a core without a record and none for a record without a core. One run from Commodore's own firmware in ue2emu, the way
# a person starts it (file browser, USB0, Run Update); the SD card is read back with hdiutil. Not part of CI: the emulator is macOS only (UE2EMU_DIR, default ../u64-emulator).
#
#   tests/updater/emu_t512.sh --vendor121 <c64u_v1.2.1.ue2> --fix <dir of tests/updater/mk_t53_fixture.py> --pkg <the emu-test .cfw: tools/make_update.sh --emu-test, 50T bitstream, no --test-menu> --out <dir>
# Stick: the package, a.cor b.cor c.cor e.cor, a.source b.source e.source d.source. SD before: see mk_t512_fixture.py.
# The screen line is SRC_LINE (default is the wording of update_trx.cc copy_source_records for the run above: 2 written, 1 there already, 0 failed).
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
U="${UE2EMU_DIR:-$HERE/../../../u64-emulator}"
BIN="$U/target/release/ue2emu"
SRC_LINE="${SRC_LINE:-Source records: 2 written, 1 there already, 0 failed}"
v121="" fix="" out="" pkg=""
while [[ $# -gt 0 ]]; do
  case "$1" in
    --vendor121) v121="$2"; shift 2 ;; --fix) fix="$2"; shift 2 ;; --out) out="$2"; shift 2 ;; --pkg) pkg="$2"; shift 2 ;;
    *) echo "emu_t512: unknown argument $1" >&2; exit 2 ;;
  esac
done
[[ -x "$BIN" && -f "$v121" && -f "$pkg" && -n "$out" ]] || { echo "emu_t512: missing argument or emulator at $BIN" >&2; exit 2; }
mkdir -p "$out"; out="$(cd "$out" && pwd)"
W="$(mktemp -d "${TMPDIR:-/tmp}/emu_t512.XXXXXX")"; trap 'rm -rf "$W"' EXIT
d="$out/s8"; rm -rf "$d"; mkdir -p "$d/usb"

python3 -I "$HERE/mk_t512_fixture.py" "$W/fx"
cp "$W"/fx/stick/* "$d/usb/"; cp "$pkg" "$d/usb/"
nfiles=$(ls "$W/fx/stick" | wc -l | tr -d ' ')       # the files that sort in front of the package (trx64_update_...): the cursor starts on the first

# the SD card: a 64 MiB FAT image made by the emulator from the seed directory
mkdir -p "$W/mk"
"$BIN" run --board c64u --caps 24E40226 --headless --speed max --firmware "$v121" --roms "$U/firmware/1541ultimate/roms" --c64-roms --flash "$W/mk/flash.bin" \
  --usb-dir "$W/fx/sd,size=64M" --usb-dir-work "$W/mk/work" --script <(printf 'wait 1000\nquit\n') > /dev/null 2>&1
cp "$W"/mk/work/*/image-1.img "$d/sd_before.img"; cp "$d/sd_before.img" "$d/sd.img"

# the flash as Commodore's firmware leaves it after its first boot
python3 -I "$HERE/make_flash.py" vendor "$v121" "$W/f50_raw.bin" > /dev/null
cp "$W/f50_raw.bin" "$d/flash.bin"
printf 'wait 30000\nquit\n' > "$W/prep.ctl"
( cd "$U" && nice -n 15 "$BIN" run --board c64u --caps 24E40226 --headless --speed max --firmware "$v121" --roms "$U/firmware/1541ultimate/roms" --c64 trx64 --flash "$d/flash.bin" --script "$W/prep.ctl" --max-seconds 200 ) > "$d/prep.log" 2>&1

{ printf 'wait 20000\nbutton\nwait 2000\nkey return\nwait 2500\nkey down\nkey down\nkey down\nwait 500\nkey return\nwait 3000\nkey return\nwait 2500\n'
  for ((i = 0; i < nfiles; i++)); do echo "key down"; done
  printf 'wait 500\nkey return\nwait 3000\nkey return\n'
  printf 'expect-c64 "leaving the warranty" 150000\nwait 400\nkey y\nexpect-c64 "really want" 20000\nwait 400\nkey y\n'
  printf 'expect-c64 "the cores go" 60000\nwait 400\npng %s/1_where.png\nkey right\nkey return\n' "$d"
  printf 'expect-c64 "Source records: " 600000\nc64screen\npng %s/2_source_records.png\n' "$d"      # the line ends the copy step: the picture is taken at once, before the flash writes scroll it away
  printf 'expect-c64 "Update OK" 600000\nwait 1500\npng %s/3_done.png\nquit\n' "$d"; } > "$d/run.ctl"
( cd "$U" && nice -n 15 "$BIN" run --board c64u --caps 24E40226 --headless --speed max --firmware "$v121" --roms "$U/firmware/1541ultimate/roms" --c64 trx64 \
    --flash "$d/flash.bin" --sd "$d/sd.img" --script "$d/run.ctl" --max-seconds 900 --usb-dir "$d/usb,size=64M" --usb-dir-work "$W/work" ) > "$d/emu.log" 2>&1
erc=$?

python3 -I - "$d" "$W/fx" "$erc" "$SRC_LINE" <<'PY'
import os, re, subprocess, sys
d, fx, erc, line = sys.argv[1], sys.argv[2], int(sys.argv[3]), sys.argv[4]
fails = 0
def ok(c, m):
    global fails
    print(("  ok   " if c else "  FAIL ") + m); fails += not c
def rd(p):
    return open(p, "rb").read() if os.path.isfile(p) else None
r = subprocess.run(["hdiutil", "attach", "-imagekey", "diskimage-class=CRawDiskImage", "-nobrowse", "-readonly", d + "/sd.img"], capture_output=True, text=True)
vol = re.findall(r"(/Volumes/.+)$", r.stdout, re.M); dev = re.findall(r"^/dev/(disk\d+)\s", r.stdout, re.M)
if not vol:
    sys.exit("FAIL cannot attach the SD image: " + r.stdout + r.stderr)
sd = vol[0].strip()
try:
    ok(erc == 0, "the emulator script ran to its end")
    S = lambda n: rd(fx + "/stick/" + n); C = lambda *p: rd(os.path.join(sd, "cores", *p))
    ok(C("a.source") is None and C("a", "a.source") == S("a.source"), "cores/a/a.source equals the stick's file byte for byte")
    ok(C("b", "b.source") is not None and C("b", "b.source") != S("b.source") and C("b", "b.source") == rd(fx + "/sd/cores/b/b.source"), "cores/b/b.source is unchanged (the card's own record, not the stick's)")
    ok(not os.path.exists(os.path.join(sd, "cores", "c", "c.source")), "no cores/c/c.source")
    ok(not os.path.exists(os.path.join(sd, "cores", "d")) and C("d.cor") is None and C("d.source") is None, "no cores/d, no d.cor")
    ok(C("e.cor") == S("e.cor") and C("e.cor") != rd(fx + "/sd/cores/e.cor"), "cores/e.cor was replaced by the stick's")
    ok(C("e", "e.source") == S("e.source"), "cores/e/e.source was replaced by the stick's record")
    ok(all(C(n + ".cor") == S(n + ".cor") for n in "abce"), "all four .cor copied, byte for byte")
    scr = open(d + "/emu.log", errors="replace").read()
    scr = re.sub(r"[\r\n]", "", scr) if False else scr
    rows = [l for l in scr.split("\n")]
    flat = "".join(l.rstrip("\r")[:40].ljust(40) for l in rows)            # the screen is 40 columns: a long line is wrapped, so the rows are read as one string
    ok(line in flat or line in scr, "the screen says: " + line)
finally:
    subprocess.run(["hdiutil", "detach", "/dev/" + dev[0], "-quiet"])
print("emu_t512: %d FAIL" % fails)
sys.exit(fails)
PY
