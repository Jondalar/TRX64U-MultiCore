#!/usr/bin/env bash
# T53 D4: the five F8 System tabs of the host application, pictured at 480p, 720p and 1080p in ue2emu (the layout evidence of tab 1's Board box: every other tab keeps
# the pitch it had without the box, tab 1 has its own). The same keys a person presses: SPACE ends the boot menu's countdown, F8, then the digit of the tab; on tab 1 DOWN
# thirteen times puts the selection on the last row.
#
#   EMU_CAPS=<capability word> tests/hostapp/emu_f8_tabs.sh <hostapp_emu.elf> <out dir>
#
# EMU_CAPS (default 24E40226, the XC7A50T; 34000226 is the XC7A100T) is the machine's capability word; the kit is found as ci/lib.sh ue2emu_kit says. Pictures
# <out>/f8-<mode>-tab1.png .. tab5.png and f8-<mode>-tab1-last.png; every tab's picture must differ from the one before. Exit 0 = PASS, 1 = FAIL, 77 = nothing to run with.
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
source "$ROOT/ci/lib.sh"
elf="${1:?usage: emu_f8_tabs.sh <hostapp_emu.elf> <out dir>}"; out="${2:?usage: emu_f8_tabs.sh <hostapp_emu.elf> <out dir>}"
UE2EMU="${UE2EMU:-$ROOT/ci/ue2emu.sh}"
caps="${EMU_CAPS:-24E40226}"
skip() { echo "emu_f8_tabs SKIPPED out loud: $*" >&2; exit 77; }
[ -f "$elf" ] || skip "no $elf"
kit="$(ue2emu_kit)" || skip "no emulator kit (UE2EMU_KIT, tools/ue2emu_kit.sh)"
"$UE2EMU" run --help >/dev/null 2>&1 || skip "no emulator ($UE2EMU)"
python3 -I "$ROOT/tests/updater/kitcheck.py" "$kit/flash.bin" "${caps}" || skip "the emulator kit is for the other FPGA part"
mkdir -p "$out"; out="$(cd "$out" && pwd -P)"
rm -rf "$out"/f8-*.png "$out"/f8-*.log "$out"/f8-*.ctl "$out/img"
mkdir -p "$out/img"; cp "$elf" "$out/img/hostapp_emu.elf"
for fld in "TRXVSTAMP hostapp" "TRXHSTAMP host" "TRXBSTAMP bundle"; do
    python3 -I "$ROOT/tools/stamp_version.py" stamp "$out/img/hostapp_emu.elf" --marker "${fld% *}" --version "$("$ROOT/ci/version.sh" "${fld#* }")" >/dev/null || skip "cannot stamp ${fld% *}"
done
hostver="$("$ROOT/ci/version.sh" hostapp)"
if "$UE2EMU" run --help 2>&1 | grep -q -- '--screen'; then screens="480p60 720p60 1080p60"; else screens="default"; fi
FAIL=0
for scr in $screens; do
    P="$out/f8-$scr"
    {
        printf 'wait 15000\nkey space\nwait 800\nkey f8\nwait 2000\npng %s-tab1.png\n' "$P"
        printf 'key 2\nwait 1500\npng %s-tab2.png\nkey 3\nwait 3000\npng %s-tab3.png\nkey 4\nwait 4000\npng %s-tab4.png\nkey 5\nwait 3000\npng %s-tab5.png\n' "$P" "$P" "$P" "$P"
        printf 'key 1\nwait 1500\n'; for _ in 1 2 3 4 5 6 7 8 9 10 11 12 13; do printf 'key down\nwait 300\n'; done
        printf 'wait 800\npng %s-tab1-last.png\nquit\n' "$P"
    } > "$P.ctl"
    cp "$kit/flash.bin" "$P-flash.bin" && python3 -I "$ROOT/tests/updater/fatwrite.py" --caps "$caps" section "$P-flash.bin" trx/host.cfg Setup Wizard=none "Version=$hostver" > /dev/null \
        || { echo "FAIL F8 tabs $scr: the flash image could not be made"; FAIL=1; continue; }
    w="$out/work-$scr"; rm -rf "$w"; mkdir -p "$w/cors" "$w/profiles" "$w/stick"
    args=(); [ "$scr" = default ] || args+=(--screen "$scr")
    ( cd "$w" && nice -n 15 timeout 400 "$UE2EMU" run --board c64u --caps "$caps" --trx-io=on --icap --cor-dir "$w/cors" --core-dir "$w/profiles" --firmware "$out/img/hostapp_emu.elf" \
        --roms "$kit/roms" --flash "$P-flash.bin" --usb-dir "$w/stick" --usb-dir-work "$w/usbwork" --headless --speed max ${args[@]+"${args[@]}"} --script "$P.ctl" \
        --max-seconds 380 > "$P.log" 2>&1 )
    rc=$?
    rm -rf "$w" "$P-flash.bin"
    bad=""; prev=""
    [ $rc -eq 0 ] || bad=" the emulator exited $rc"
    for n in tab1 tab2 tab3 tab4 tab5 tab1-last; do
        [ -s "$P-$n.png" ] || { bad="$bad $n(missing)"; continue; }
        if [ -n "$prev" ] && cmp -s "$P-$prev.png" "$P-$n.png"; then bad="$bad $n(same as $prev)"; fi
        prev=$n
    done
    if [ -z "$bad" ]; then echo "PASS F8 tabs $scr (caps $caps): five tabs and tab 1's last row (PNGs $P-*.png)"; else echo "FAIL F8 tabs $scr:$bad (see $P.log)"; FAIL=1; fi
done
exit $FAIL
