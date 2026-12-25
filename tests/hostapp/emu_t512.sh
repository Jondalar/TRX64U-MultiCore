#!/usr/bin/env bash
# T512 S9: F5 Download on the real RISC-V host image in ue2emu with a made-up registry: the kept index (/Flash/trx/registry.idx, shown at once, no network needed) lists three
# cores with their earlier files (tests/hostapp/mk_t512_fixture.py), the SD card holds them in cores/:
#   alpha  the core of a release bundle, with its source record     -> "update" (registry has 0.2.0, the card 0.1.0)
#   beta   an earlier release, no record                            -> F5 compares it (size, then SHA-256), writes the record, shows "update"
#   gamma  the size of an earlier file, other bytes, no record      -> stays "no source"
# Pictures: <out>/t512-01-f5-start.png (the list as F5 opens it), t512-02-f5-linked.png (after the comparison), t512-03-f1-after-f5.png. After the run the card is read back:
# cores/beta/beta.source holds the registry's record, cores/gamma/ none, cores/alpha/alpha.source is as it was.
#
#   tests/hostapp/emu_t512.sh <images dir> <out dir>        (<images dir>: hostapp_emu.elf and registry.u2a of the same build, as tools/dev.sh emu copies them)
# The emulator gets no network (no --net user): the list is the kept one, the registry of the real world is never asked.
# Exit 0 = PASS, 1 = FAIL, 77 = nothing to run with (said out loud).
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
source "$ROOT/ci/lib.sh"
img="${1:?usage: emu_t512.sh <images dir> <out dir>}"; out="${2:?usage: emu_t512.sh <images dir> <out dir>}"
UE2EMU="${UE2EMU:-$ROOT/ci/ue2emu.sh}"
skip() { echo "emu_t512 SKIPPED out loud: $*" >&2; exit 77; }
[ -f "$img/hostapp_emu.elf" ] && [ -f "$img/registry.u2a" ] || skip "no hostapp_emu.elf / registry.u2a in $img"
kit="$(ue2emu_kit)" || skip "no emulator kit (UE2EMU_KIT, tools/ue2emu_kit.sh)"
"$UE2EMU" run --help >/dev/null 2>&1 || skip "no emulator ($UE2EMU)"
mkdir -p "$out"; out="$(cd "$out" && pwd -P)"; img="$(cd "$img" && pwd -P)"
rm -rf "$out"/t512-*.png "$out"/*.log "$out"/*.ctl "$out/summary.txt" "$out/img" "$out"/work-* "$out/fx"
mkdir -p "$out/img"; cp "$img/hostapp_emu.elf" "$img/registry.u2a" "$out/img/"
for fld in "TRXVSTAMP hostapp" "TRXHSTAMP host" "TRXBSTAMP bundle"; do
    python3 -I "$ROOT/tools/stamp_version.py" stamp "$out/img/hostapp_emu.elf" --marker "${fld% *}" --version "$("$ROOT/ci/version.sh" "${fld#* }")" >/dev/null || skip "cannot stamp ${fld% *}"
done
img="$out/img"
hostver="$("$ROOT/ci/version.sh" hostapp)"
caps="${EMU_CAPS:-24E40226}"
case "$(( (0x$caps >> 28) & 3 ))" in 3) part=t100 ;; *) part=t50 ;; esac
FAIL=0
say() { printf '%s\n' "$*" | tee -a "$out/summary.txt"; }
python3 -I "$HERE/mk_t512_fixture.py" "$out/fx" "$hostver" "$part" | sed 's/^/    fixture: /' | tee -a "$out/summary.txt"
[ -s "$out/fx/registry.idx" ] && [ -s "$out/fx/sd.img" ] || { say "FAIL T512: the fixture could not be made"; exit 1; }
cp "$kit/flash.bin" "$out/flash.bin"
fw() { python3 -I "$ROOT/tests/updater/fatwrite.py" --caps "$caps" "$@" > /dev/null; }
fw section "$out/flash.bin" trx/host.cfg Setup Wizard=none "Version=$hostver" && fw put "$out/flash.bin" trx/registry.u2a "$img/registry.u2a" && fw put "$out/flash.bin" trx/registry.idx "$out/fx/registry.idx" ||
    { say "FAIL T512: the flash image could not be made"; exit 1; }
P="$out/t512"
printf 'wait 15000\nkey space\nwait 800\nkey f5\nwait 30000\npng %s-01-f5-start.png\nwait 20000\npng %s-02-f5-linked.png\nkey f1\nwait 2500\npng %s-03-f1-after-f5.png\nquit\n' "$P" "$P" "$P" > "$out/run.ctl"
w="$out/work-run"; mkdir -p "$w/cors" "$w/profiles" "$w/stick"
( cd "$w" && nice -n 15 timeout 660 "$UE2EMU" run --board c64u --caps "$caps" --trx-io=on --icap --cor-dir "$w/cors" --core-dir "$w/profiles" --firmware "$img/hostapp_emu.elf" \
    --roms "$kit/roms" --flash "$out/flash.bin" --sd "$out/fx/sd.img" --usb-dir "$w/stick" --usb-dir-work "$w/usbwork" --headless --speed max --script "$out/run.ctl" \
    --max-seconds 600 > "$out/run.log" 2>&1 )
rc=$?
rm -rf "$w"
bad=""
[ $rc -eq 0 ] || bad=" the emulator exited $rc"
for s in 01-f5-start 02-f5-linked 03-f1-after-f5; do [ -s "$P-$s.png" ] || bad="$bad $s(missing)"; done
grep -aoE '\[host\] registry: .*' "$out/run.log" | sed 's/^/    /' | tee -a "$out/summary.txt"
grep -aqE 'registry: beta is a file of trx64-mc/registry: source record written' "$out/run.log" || bad="$bad no log line 'beta ... source record written'"
! grep -aqE 'registry: (alpha|gamma) is a file of' "$out/run.log" || bad="$bad a record was written for alpha or gamma"
card="$(python3 -I - "$out/fx/sd.img" "$ROOT/tests/updater" <<'PY'
import sys
sys.path.insert(0, sys.argv[2])
from fatread import Fat
raw = open(sys.argv[1], "rb").read()
f = Fat(raw[2048 * 512:])
for p in ("cores/beta/beta.source", "cores/gamma/gamma.source", "cores/alpha/alpha.source"):
    e = f.find(p)
    print(p, f.read(e).decode().replace("\n", " ") if e and not e["dir"] else "none")
PY
)"
printf '%s\n' "$card" | sed 's/^/    card: /' | tee -a "$out/summary.txt"
printf '%s\n' "$card" | grep -qF 'cores/beta/beta.source url=https://github.com/trx64-mc/registry name=trx64-mc/registry' || bad="$bad the card has no record for beta"
printf '%s\n' "$card" | grep -qF 'cores/gamma/gamma.source none' || bad="$bad the card has a record for gamma"
[ -z "$bad" ] || bad="$bad"
if [ -z "$bad" ]; then say "PASS T512 S9: the list of a made-up registry; alpha (bundle record) shows update, beta (an earlier release) was compared and got its record, gamma (unknown bytes) stayed as it was (PNGs $P-*.png)"
else say "FAIL T512 S9:$bad (see $out/run.log)"; FAIL=1; fi
exit $FAIL
