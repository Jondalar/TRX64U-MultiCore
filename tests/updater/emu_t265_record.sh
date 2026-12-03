#!/usr/bin/env bash
# T265 D14 S11: the installer (vendor/gideon update_trx.cc, an --emu-test build) run in ue2emu from Commodore's firmware, the way a person starts it. After it the flash has to hold the
# recovery program at 0x1E0000 and the guard's record at 0x21F000, equal to what the host's own writers make (tests/hostapp/run_guard_installer.sh: fw_write_recovery, fw_write_record,
# and guard_provision finds both current). Power cuts (an --emu-test installer built with TRX_GUARD_CUT=1 or 2 stops itself at that point of the guard step): at 1 the application and the bitstream
# are whole and there is NO record; at 2 the recovery program is in as well and there is still NO record. Controls: mutant installers (TRX_GUARD_MUTANT=1 wrong CRC, 2 no record, 3 record before the
# application, 3 built with TRX_GUARD_CUT=1) must each turn a check red.
# Not part of CI: the emulator is macOS only (../u64-emulator = UE2EMU_DIR).
#
#   tests/updater/emu_t265_record.sh --vendor <Commodore .ue2> --fix <dir of tests/updater/mk_t265_fixture.py> --update <emu-test .ue2> --cut1 <.ue2 built with TRX_GUARD_CUT=1> --cut2 <.ue2 CUT=2> [--cut3 <.ue2 CUT=3>: a re-install over an old record] [--mutant N=<emu-test .ue2 built with TRX_GUARD_MUTANT=N (3 and 4: also TRX_GUARD_CUT=3)> ...] --out <dir>
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
U="${UE2EMU_DIR:-$ROOT/../u64-emulator}"
BIN="$U/target/release/ue2emu"
vendor="" fix="" upd="" out="" cut1="" cut2="" cut3=""; declare -a mut=("" "" "" "" "")
while [[ $# -gt 0 ]]; do
  case "$1" in
    --vendor) vendor="$2"; shift 2 ;; --fix) fix="$2"; shift 2 ;; --update) upd="$2"; shift 2 ;; --cut1) cut1="$2"; shift 2 ;; --cut2) cut2="$2"; shift 2 ;; --cut3) cut3="$2"; shift 2 ;; --out) out="$2"; shift 2 ;;
    --mutant) mut[${2%%=*}]="${2#*=}"; shift 2 ;;
    *) echo "emu_t265_record: unknown argument $1" >&2; exit 2 ;;
  esac
done
[[ -x "$BIN" && -f "$vendor" && -f "$upd" && -f "$fix/host.bit" && -n "$out" ]] || { echo "emu_t265_record: missing argument or emulator at $BIN" >&2; exit 2; }
mkdir -p "$out"; out="$(cd "$out" && pwd)"
W="$(mktemp -d "${TMPDIR:-/tmp}/emu_t265.XXXXXX")"; trap 'rm -rf "$W"' EXIT
python3 -I "$HERE/make_flash.py" vendor "$vendor" "$W/flash_vendor.bin" > /dev/null
fails=0

run() {   # name, update file, cut (0 = to the end, 1 = power cut at the recovery write)
  local name="$1" f="$2" cut="$3" d="$out/$1"
  rm -rf "$d" "$W/st_$name"; mkdir -p "$d" "$W/st_$name"; cp "$f" "$W/st_$name/"
  cp "$W/flash_vendor.bin" "$d/flash.bin"
  [ "${4:-}" = stale ] && python3 -I "$HERE/emu_t265_check.py" "$d/flash.bin" stale
  { printf 'wait 20000\nbutton\nwait 2000\nkey return\nwait 2500\n'
    for ((i = 0; i < 3; i++)); do echo "key down"; done
    printf 'wait 500\nkey return\nwait 3000\nkey return\nwait 2500\n'
    printf 'wait 500\nkey return\nwait 3000\nkey return\n'
    echo 'expect-c64 "leaving the warranty" 150000'; echo "wait 400"; echo "key y"; echo 'expect-c64 "really want" 20000'; echo "wait 400"; echo "key y"
    if [ "$cut" = 1 ]; then echo 'expect-c64 "power cut at guard point" 150000'; else echo 'expect-c64 "Update OK" 200000'; echo "wait 1500"; fi
    echo quit; } > "$d/run.ctl"
  ( cd "$U" && nice -n 15 "$BIN" run --board c64u --caps 24E40226 --headless --speed max --firmware "$vendor" --roms "$U/firmware/1541ultimate/roms" \
      --c64-roms --flash "$d/flash.bin" --script "$d/run.ctl" --max-seconds 280 --usb-dir "$W/st_$name" --usb-dir-work "$d/usbwork" ) > "$d/emu.log" 2>&1 || echo "emu_t265_record: $name: the emulator exited non-zero, see $d/emu.log" >&2
  mv "$d/flash.bin" "$d/flash_after.bin"
}
check() {   # name, kind(full|cut) -> 0 when every check passed
  python3 -I "$HERE/emu_t265_check.py" "$out/$1/flash_after.bin" "$2" --bit "$fix/host.bit" --app "$fix/host.app" --recovery "$fix/recovery_slot.app" > "$out/$1/check.txt" 2>&1
}
expect_pass() { if check "$1" "$2"; then echo "PASS $1"; else echo "FAIL $1"; sed 's/^/    /' "$out/$1/check.txt"; fails=$((fails + 1)); fi; }
expect_red()  { if check "$1" "$2"; then echo "FAIL $1: the check passed against the mutant"; fails=$((fails + 1)); else echo "PASS $1: red as it must ($(grep -c FAIL "$out/$1/check.txt") check(s))"; fi; }

run s11_full "$upd" 0
expect_pass s11_full full
if "$ROOT/tests/hostapp/run_guard_installer.sh" "$out/s11_full/flash_after.bin" "$fix/host.app" "$fix/recovery_slot.app" > "$out/s11_full/host_writers.txt" 2>&1; then echo "PASS s11_full vs the host's writers: $(tail -1 "$out/s11_full/host_writers.txt")"; else echo "FAIL s11_full vs the host's writers"; sed 's/^/    /' "$out/s11_full/host_writers.txt"; fails=$((fails + 1)); fi
if [ -n "$cut1" ]; then run s11_cut1 "$cut1" 1; expect_pass s11_cut1 cut1; fi
if [ -n "$cut3" ]; then run s11_cut3_reinstall "$cut3" 1 stale; expect_pass s11_cut3_reinstall cut3; fi
if [ -n "$cut2" ]; then run s11_cut2 "$cut2" 1; expect_pass s11_cut2 cut2; fi
for n in 1 2 3 4; do
  [ -n "${mut[$n]}" ] || continue
  if [ "$n" = 3 ] || [ "$n" = 4 ]; then run "s11_mut$n" "${mut[$n]}" 1 stale; expect_red "s11_mut$n" cut3; else run "s11_mut$n" "${mut[$n]}" 0; expect_red "s11_mut$n" full; fi
done
[ -n "${mut[1]}" ] && { "$ROOT/tests/hostapp/run_guard_installer.sh" "$out/s11_mut1/flash_after.bin" "$fix/host.app" "$fix/recovery_slot.app" > "$out/s11_mut1/host_writers.txt" 2>&1 && { echo "FAIL s11_mut1: the host-writer comparison passed"; fails=$((fails + 1)); } || echo "PASS s11_mut1: the host-writer comparison is red too"; }
echo "emu_t265_record: $fails FAIL"
exit "$fails"
