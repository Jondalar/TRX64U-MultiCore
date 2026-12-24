#!/usr/bin/env bash
# T356 (honest progress bars): the pictures of the real host application in ue2emu, at 480p60 and 720p60, as a person sees them:
#   start-copy-*      a core that is not in the flash is started (F3 > USB0 > cores > <core>.cor > S): one frame every 350 ms (coarse) or 80 ms (fine) from the key to the hand-over; the bar runs by bytes
#   start-inflash-*   the same core started again from the same flash: the panel shows text and no bar
#   f5read-*          F5 with a second registry in /Flash/trx/registries.txt: "registry k of n: name", the step, no bar
#   f5dl-*            D on a core row (the home medium question: RIGHT picks the USB stick, RETURN): text while it connects, the bar by bytes
# No check of its own beyond "the pictures exist and the emulator ran": what they show is looked at (docs/specs/T356-honest-progress-bars.md section 5).
#
#   tests/hostapp/emu_t356.sh <images dir> <out dir>      <images dir>: hostapp_emu.elf, registry.u2a, diag.cor, diag.elf (tools/dev.sh emu leaves them in .ci/dev/<branch>/emu-img)
# The F5 runs need the network of the emulator (--net user) and the real registry: without it the two f5 runs are skipped out loud. Exit 77: nothing to run with.
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
source "$ROOT/ci/lib.sh"
img="${1:?usage: emu_t356.sh <images dir> <out dir>}"; out="${2:?usage: emu_t356.sh <images dir> <out dir>}"
UE2EMU="${UE2EMU:-$ROOT/ci/ue2emu.sh}"
skip() { echo "emu_t356 SKIPPED out loud: $*" >&2; exit 77; }
core=diag
[ -f "$img/hostapp_emu.elf" ] && [ -f "$img/registry.u2a" ] && [ -f "$img/$core.elf" ] || skip "no hostapp_emu.elf / registry.u2a / $core.elf in $img"
kit="$(ue2emu_kit)" || skip "no emulator kit (UE2EMU_KIT, tools/ue2emu_kit.sh)"
[ -f "$kit/cors/$core.cor" ] || skip "kit $kit has no cors/$core.cor"
kprof="$(mktemp -d)"; trap 'rm -rf "$kprof"' EXIT
python3 -I "$ROOT/tools/ue2emu_core.py" profile "$core" "$kit/cors/$core.cor" "$kprof" > /dev/null || skip "no profile of $core"
eval "$(python3 -I "$ROOT/tools/ue2emu_core.py" facts "$core" "$kit/cors/$core.cor" "$kprof")"      # prof, start_ms, ...
"$UE2EMU" run --help >/dev/null 2>&1 || skip "no emulator ($UE2EMU)"
"$UE2EMU" run --help 2>&1 | grep -q -- '--screen' || skip "this ue2emu has no --screen"
mkdir -p "$out"; out="$(cd "$out" && pwd -P)"; img="$(cd "$img" && pwd -P)"
rm -rf "$out"/t356-*.png "$out"/*.log "$out"/*.ctl "$out/img"
mkdir -p "$out/img"; cp "$img/hostapp_emu.elf" "$img/registry.u2a" "$img/$core.elf" "$out/img/"; [ ! -f "$img/$core.app" ] || cp "$img/$core.app" "$out/img/"
for fld in "TRXVSTAMP hostapp" "TRXHSTAMP host" "TRXBSTAMP bundle"; do
    python3 -I "$ROOT/tools/stamp_version.py" stamp "$out/img/hostapp_emu.elf" --marker "${fld% *}" --version "$("$ROOT/ci/version.sh" "${fld#* }")" >/dev/null || skip "cannot stamp ${fld% *}"
done
img="$out/img"; hostver="$("$ROOT/ci/version.sh" hostapp)"
flash_for() {   # flash_for OUT.bin [registry]: an installed host; with "registry" also registry.u2a and a second source
    cp "$kit/flash.bin" "$1" || return 1
    python3 -I "$ROOT/tests/updater/fatwrite.py" section "$1" trx/host.cfg Setup Wizard=none "Version=$hostver" > /dev/null || return 1
    if [ "${2:-}" = registry ]; then
        python3 -I "$ROOT/tests/updater/fatwrite.py" put "$1" trx/registry.u2a "$img/registry.u2a" > /dev/null || return 1
        printf 'github.com/example/second-registry\n' > "$out/registries.txt"
        python3 -I "$ROOT/tests/updater/fatwrite.py" put "$1" trx/registries.txt "$out/registries.txt" > /dev/null || return 1
    fi
}
emu() {   # emu NAME FLASH.bin SCREEN [with_cor] [net]: one run of $out/NAME.ctl
    local name=$1 fl=$2 scr=$3 with=${4:-0} net=${5:-0} w="$out/work-$1"
    rm -rf "$w"; mkdir -p "$w/cors" "$w/profiles" "$w/stick/cores/$core/roms"
    if [ "$with" = 1 ]; then
        if [ -f "$img/$core.app" ]; then python3 "$ROOT/tools/cor_pack.py" replace-app "$kit/cors/$core.cor" --app "$img/$core.app" -o "$w/cors/$core.cor" > /dev/null; else cp "$kit/cors/$core.cor" "$w/cors/"; fi
        cp "$w/cors/$core.cor" "$w/stick/cores/"
    fi
    cp "$kprof/$prof" "$w/profiles/"; cp "$img/$core.elf" "$w/profiles/coreapp.elf"
    python3 -I "$ROOT/tools/ue2emu_core.py" roms "$core" "$w/stick/cores/$core/roms" > /dev/null || return 1
    local args=(--screen "$scr")
    [ "$net" = 0 ] || args+=(--net user --hostfwd "tcp:127.0.0.1:$(python3 -I -c 'import socket; s = socket.socket(); s.bind(("127.0.0.1", 0)); print(s.getsockname()[1])'):80")
    ( cd "$w" && nice -n 15 timeout 900 "$UE2EMU" run --board c64u --caps 24E40226 --trx-io=on --icap --cor-dir "$w/cors" --core-dir "$w/profiles" --firmware "$img/hostapp_emu.elf" \
        --roms "$kit/roms" --flash "$fl" --usb-dir "$w/stick" --usb-dir-work "$w/usbwork" --headless --speed max "${args[@]}" --script "$out/$name.ctl" \
        --max-seconds 800 > "$out/$name.log" 2>&1 )
    local rc=$?
    rm -rf "$w"
    return $rc
}
frames() {   # frames PREFIX N MS: N pictures, MS apart
    local i
    for ((i = 0; i < $2; i++)); do printf 'wait %s\npng %s-%02d.png\n' "$3" "$1" "$i"; done
}
FAIL=0
for scr in 480p60 720p60; do
    P="$out/t356-$scr"
    # the start: the copy, then the same flash again (the core is in the flash); once with a frame every 350 ms (the whole start), once every 80 ms (a copy: after its first 10 s; the steps at the end are over quickly)
    for var in "coarse 350 45" "fine 80 60"; do
        set -- $var
        flash_for "$out/start-$scr-flash.bin" || { echo "FAIL the flash image"; exit 1; }
        for run in copy inflash; do
            { printf 'wait 15000\nkey space\nwait 800\nkey f3\nwait 1500\nkey down\nwait 500\nkey down\nwait 500\nkey return\nwait 2000\n'
              printf 'key down\nwait 500\nkey return\nwait 2000\nkey down\nwait 500\nkey down\nwait 500\nkey s\n'
              [ "$1" = coarse ] || [ "$run" = inflash ] || frames "$P-start-$run-pre" 28 350       # the fine run of a copy: its reads at the pace of the coarse run first
              frames "$P-start-$run-$1" "$3" "$2"; printf 'quit\n'; } > "$out/start-$run-$1-$scr.ctl"
            emu "start-$run-$1-$scr" "$out/start-$scr-flash.bin" "$scr" 1 0 || { echo "FAIL start $run $1 $scr: the emulator exited $?"; FAIL=1; }
        done
        rm -f "$out/start-$scr-flash.bin"
    done
    # F5: the read of two registries, then the download of a core row
    flash_for "$out/f5-$scr-flash.bin" registry || { echo "FAIL the flash image"; exit 1; }
    { printf 'wait 15000\nkey space\nwait 800\nkey f5\n'; frames "$P-f5read" 90 250
      printf 'key down\nwait 500\nkey d\nwait 1500\npng %s-f5dl-ask.png\nkey right\nwait 800\npng %s-f5dl-ask-usb.png\nkey return\n' "$P" "$P"; frames "$P-f5dl" 80 1000; printf 'quit\n'; } > "$out/f5-$scr.ctl"
    emu "f5-$scr" "$out/f5-$scr-flash.bin" "$scr" 1 1 || { echo "FAIL f5 $scr: the emulator exited $?"; FAIL=1; }
    rm -f "$out/f5-$scr-flash.bin"
done
n="$(ls "$out"/t356-*.png 2>/dev/null | wc -l | tr -d ' ')"
echo "emu_t356: $n pictures in $out"
[ "$FAIL" = 0 ] && [ "$n" -gt 200 ] || { echo "emu_t356: FAILED"; exit 1; }
echo "emu_t356: done"
