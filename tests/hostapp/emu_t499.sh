#!/usr/bin/env bash
# #499 (T358): the question before a host update when Protect Flash is on and the chip is open (a core started by a power cycle clears the lock), in the real host application in
# ue2emu, at 480p60 and 1080p60. F8 > tab 3 > Protect Flash from updates: on; F3 > USB0 > a .txu > U:
#   once-ask       "Sorry, the flash is protected. Deactivate once and update?"
#   once-no        <- : back at the file browser, nothing read, the setting still on
#   once-yes       RETURN: the update goes on to its own question (no restart); the console says the update was allowed once
#   off-ask        the setting off: U goes straight to the update's question (no protection question)
# The chip locked (the board's power-cycle question) needs the chip's lock, which the emulator's host does not set without a large core: its pictures and checks are the units
# (tests/hostapp/run_hostjobs.sh, run_flashlock.sh).
#   tests/hostapp/emu_t499.sh <images dir> <out dir>      <images dir>: hostapp_emu.elf (tools/dev.sh riscv leaves it on the builder in .dev-out/trxapps)
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
source "$ROOT/ci/lib.sh"
img="${1:?usage: emu_t499.sh <images dir> <out dir>}"; out="${2:?usage: emu_t499.sh <images dir> <out dir>}"
UE2EMU="${UE2EMU:-$ROOT/ci/ue2emu.sh}"
skip() { echo "emu_t499 SKIPPED out loud: $*" >&2; exit 77; }
[ -f "$img/hostapp_emu.elf" ] || skip "no hostapp_emu.elf in $img"
kit="$(ue2emu_kit)" || skip "no emulator kit (UE2EMU_KIT, tools/ue2emu_kit.sh)"
"$UE2EMU" run --help 2>&1 | grep -q -- '--screen' || skip "no emulator with --screen ($UE2EMU)"
mkdir -p "$out"; out="$(cd "$out" && pwd -P)"; img="$(cd "$img" && pwd -P)"
rm -rf "$out"/t499-*.png "$out"/*.log "$out"/*.ctl "$out/img"
mkdir -p "$out/img"; cp "$img/hostapp_emu.elf" "$out/img/"
for fld in "TRXVSTAMP hostapp" "TRXHSTAMP host" "TRXBSTAMP bundle"; do
    python3 -I "$ROOT/tools/stamp_version.py" stamp "$out/img/hostapp_emu.elf" --marker "${fld% *}" --version "$("$ROOT/ci/version.sh" "${fld#* }")" >/dev/null || skip "cannot stamp ${fld% *}"
done
hostver="$("$ROOT/ci/version.sh" hostapp)"
FAIL=0
run() {   # run NAME SCREEN SETTING(on|off)
    local name=$1 scr=$2 set=$3 w="$out/work-$1"
    rm -rf "$w"; mkdir -p "$w/stick/cores" "$w/cors" "$w/profiles"
    python3 -I - "$ROOT/tools" "$w/stick" <<'PY' || return 1
import struct, sys
sys.path.insert(0, sys.argv[1])
import txu_pack as X
app = b"\x5a" * 4096
open(sys.argv[2] + "/b_update_old.txu", "wb").write(X.pack(app=struct.pack("<III", 0x30000, len(app), 0x30000) + app, version="0.1.0-dev+0123abcd", commit="0123abcd0123abc"))
PY
    cp "$kit/flash.bin" "$w/flash.bin"
    python3 -I "$ROOT/tests/updater/fatwrite.py" section "$w/flash.bin" trx/host.cfg Setup Wizard=none "Version=$hostver" > /dev/null || return 1
    local P="$out/t499-$scr-$name"
    {
      printf 'wait 15000\nkey space\nwait 800\nkey f8\nwait 2000\nkey 3\nwait 3000\nkey down\nwait 500\n'
      [ "$set" = on ] && printf 'key right\nwait 1500\n'
      printf 'png %s-setting.png\nkey f3\nwait 2000\nkey down\nwait 500\nkey down\nwait 500\nkey return\nwait 2000\nkey down\nwait 500\nkey down\nwait 800\n' "$P"   # F3: the browser, the stick, its first entry
      printf 'png %s-select.png\nkey u\nwait 4000\npng %s-ask.png\n' "$P" "$P"
      if [ "$name" = once-no ]; then printf 'key left\nwait 2000\npng %s-after.png\n' "$P"; fi
      if [ "$name" = once-yes ]; then printf 'key return\nwait 4000\npng %s-after.png\n' "$P"; fi
      printf 'quit\n'
    } > "$out/$scr-$name.ctl"
    ( cd "$w" && nice -n 15 timeout 400 "$UE2EMU" run --board c64u --caps 24E40226 --trx-io=on --icap --cor-dir "$w/cors" --core-dir "$w/profiles" --firmware "$out/img/hostapp_emu.elf" \
        --roms "$kit/roms" --flash "$w/flash.bin" --usb-dir "$w/stick" --usb-dir-work "$w/usbwork" --headless --speed max --screen "$scr" --script "$out/$scr-$name.ctl" \
        --max-seconds 380 > "$out/$scr-$name.log" 2>&1 )
    local rc=$?
    rm -rf "$w"
    return $rc
}
for scr in 480p60 1080p60; do
    for var in "once-ask on" "once-no on" "once-yes on" "off-ask off"; do
        set -- $var
        run "$1" "$scr" "$2" || { echo "FAIL $1 $scr: the emulator exited $?"; FAIL=1; }
    done
    # what the pictures must show, as pictures differ: the question is not the update's own question and the answers lead to different screens
    p="$out/t499-$scr"
    [ -s "$p-once-ask-ask.png" ] && [ -s "$p-off-ask-ask.png" ] && ! cmp -s "$p-once-ask-ask.png" "$p-off-ask-ask.png" || { echo "FAIL $scr: the protection question and the update's own question are not two pictures"; FAIL=1; }
    [ -s "$p-once-no-after.png" ] && ! cmp -s "$p-once-no-after.png" "$p-once-no-ask.png" || { echo "FAIL $scr: <- did not leave the question"; FAIL=1; }
    [ -s "$p-once-yes-after.png" ] && ! cmp -s "$p-once-yes-after.png" "$p-once-yes-ask.png" || { echo "FAIL $scr: RETURN did not go on"; FAIL=1; }
    grep -aq 'Protect Flash is on, the chip is open: this one update is allowed' "$out/$scr-once-yes.log" || { echo "FAIL $scr: no console line for the allowed update"; FAIL=1; }
    ! grep -aq 'Protect Flash is on, the chip is open' "$out/$scr-once-no.log" || { echo "FAIL $scr: the console says allowed after <-"; FAIL=1; }
    ! grep -aq 'power cycle' "$out/$scr-once-yes.log" || { echo "FAIL $scr: a power cycle was sent for a once-question"; FAIL=1; }
done
[ "$FAIL" = 0 ] || { echo "emu_t499: FAILED (the pictures are in $out; a person looks at them)"; exit 1; }
echo "emu_t499: done, pictures $out/t499-*.png"
