#!/usr/bin/env bash
# T328 (F8 System in four tabs, F5 Download) and T239.4.2 D9 (registry.u2a, its heap lines, F5's self-repair) on the real RISC-V host image in ue2emu, walked with
# the keys a person presses. Two flows, each from power-on of an installed host (the flash of the kit with /Flash/trx/host.cfg [Setup] Wizard=none and the
# Version stamped into the image, as tests/hostapp/emu_host.sh installed_flash makes it):
#
#   walk (one run per monitor mode: 480p60, 720p60 and 1080p60 when the emulator has --screen, else one run at its default monitor), with --net user: the
#        machine gets its Ethernet interface (ue2emu net.rs configure sets CAPAB_ETH_RMII only then; without it the Ethernet page says "No Ethernet
#        interface" and has no store) and an address from the user-mode network's DHCP, but no way out of it where the emulator runs in a container
#        without a network (ci/ue2emu.sh: docker --network none); an emulator built without libslirp runs the walk again without it and says so.
#        /Flash/trx/registry.u2a is this build's (put there per run with tests/updater/fatwrite.py, as host.cfg is: a cached kit would hold an older one).
#        F8 (tab 1 Host menu), 2 (tab 2 Network), RETURN on its first row Ethernet (the Ethernet page; Use DHCP is on, the default of Gideon's store
#        "Ethernet Settings"), RUN/STOP back to the tab, 3 (tab 3 Flash), 4 (tab 4 Registries: reg_open and reg_close for the list of sources), F5 Download
#        (reg_open, then the gate: the box of T328 D20 when something is missing, the list when nothing is), <- (the C64's left arrow, ESC), F1 (F5 is left:
#        reg_close). A picture after each step: <out>/t328-<mode>-NN-<step>.png.
#   repair (one run, the emulator's default monitor): no /Flash/trx/registry.u2a; an SD card (tests/hostapp/mkemusd.py, FAT16) with txu/update.txu, a .txu of
#        the running host's bundle version whose member is this build's registry.u2a. F5: reg_open finds the file missing, regfix.cc writes it from the
#        .txu and the app is loaded. Pictures <out>/t328-repair-NN-<step>.png; the flash after the run must hold the member's bytes in /flash/trx/registry.u2a.
#
#   tests/hostapp/emu_t328.sh <images dir> <out dir>
#
# <images dir>: hostapp_emu.elf (ci/trxapps.sh: the host app linked with -DHOSTAPP_EMU_FLASH) and registry.u2a of the same build (tools/dev.sh emu copies
# both from .dev-out/trxapps). The kit (ROMs, flash.bin) is found as ci/lib.sh ue2emu_kit says; the emulator is ci/ue2emu.sh. <out dir>: the logs
# (walk-<mode>.log, repair.log), the pictures and summary.txt: the [registry] heap lines of every run and what failed.
# What is checked in the logs (the console lines of reg_open / reg_close, host/app/lib/regaccess_board.cc, regload.cc, regfix.cc): every run has the line
# "[registry] heap free N KB before load, N KB after open (min ever N KB)" without "(no client)" and an "after close" line behind the last of them;
# "registry: /Flash/trx/registry.u2a loaded"; none of "... is not there" (the walk; the repair needs it once, before its write), "... is refused", "... does
# not match", "no heap for the client", "... from <.txu> NOT written", "no .txu in ...", or the screen's "Registry app missing" / "Registry app does not match".
# So a refused load never passes as the box of a missing network. The repair also needs "registry.u2a written from <medium>/txu/update.txu". Every step's
# picture must differ from the one before (png_diff.py: more than PXMIN pixels; the C64's cursor behind the panel blinks).
# Exit 0 = PASS, 1 = FAIL, 77 = nothing to run with (no images, kit or emulator: said out loud).
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
source "$ROOT/ci/lib.sh"
img="${1:?usage: emu_t328.sh <images dir> <out dir>}"; out="${2:?usage: emu_t328.sh <images dir> <out dir>}"
UE2EMU="${UE2EMU:-$ROOT/ci/ue2emu.sh}"
PXMIN=2000     # pixels a step must change at least (a blinking C64 cursor cell is far fewer)
skip() { echo "emu_t328 SKIPPED out loud: $*" >&2; exit 77; }
[ -f "$img/hostapp_emu.elf" ] && [ -f "$img/registry.u2a" ] || skip "no hostapp_emu.elf / registry.u2a in $img (ci/trxapps.sh builds them, tools/dev.sh emu copies them)"
kit="$(ue2emu_kit)" || skip "no emulator kit (UE2EMU_KIT, tools/ue2emu_kit.sh)"
"$UE2EMU" run --help >/dev/null 2>&1 || skip "no emulator ($UE2EMU)"
mkdir -p "$out"; out="$(cd "$out" && pwd -P)"; img="$(cd "$img" && pwd -P)"
rm -rf "$out"/t328-*.png "$out"/walk-*.log "$out"/repair.log "$out"/*.ctl "$out/summary.txt" "$out/img" "$out"/work-*   # an earlier run's files never pass as this one's
# T221: the images of a dev build carry no version; the stamped copies show real strings, and the bundle version is what regfix.cc compares with the .txu's
mkdir -p "$out/img"; cp "$img/hostapp_emu.elf" "$img/registry.u2a" "$out/img/"
for fld in "TRXVSTAMP hostapp" "TRXHSTAMP host" "TRXBSTAMP bundle"; do
    python3 -I "$ROOT/tools/stamp_version.py" stamp "$out/img/hostapp_emu.elf" --marker "${fld% *}" --version "$("$ROOT/ci/version.sh" "${fld#* }")" >/dev/null || skip "cannot stamp ${fld% *} into hostapp_emu.elf"
done
img="$out/img"
hostver="$("$ROOT/ci/version.sh" hostapp)"; bundle="$("$ROOT/ci/version.sh" bundle)"
if "$UE2EMU" run --help 2>&1 | grep -q -- '--screen'; then screens="480p60 720p60 1080p60"; else screens="default"; fi
FAIL=0
say() { printf '%s\n' "$*" | tee -a "$out/summary.txt"; }

# the kit's flash as an installed host; with "registry" also this build's registry.u2a in /Flash/trx
flash_for() {   # flash_for OUT.bin [registry]
    cp "$kit/flash.bin" "$1" || return 1
    python3 -I "$ROOT/tests/updater/fatwrite.py" --caps "${EMU_CAPS:-24E40226}" section "$1" trx/host.cfg Setup Wizard=none "Version=$hostver" > /dev/null || return 1
    [ "${2:-}" != registry ] || python3 -I "$ROOT/tests/updater/fatwrite.py" --caps "${EMU_CAPS:-24E40226}" put "$1" trx/registry.u2a "$img/registry.u2a" > /dev/null
}
flash_file() {   # flash_file FLASH.bin PATH: the SHA-256 of /flash/PATH, or "none"
    python3 -I - "$1" "$2" "$ROOT/tests/updater" "${EMU_CAPS:-24E40226}" <<'PY'
import hashlib, sys
sys.path.insert(0, sys.argv[3])
from fatread import mounted_volume
try:
    _, f = mounted_volume(open(sys.argv[1], "rb").read(), int(sys.argv[4], 16))     # the volume of this machine's part: 0x400000 on a 50T, 0x580000 on a 100T
except ValueError:
    print("none")
    sys.exit(0)
e = f.find(sys.argv[2])
print(hashlib.sha256(f.read(e)).hexdigest() if e and not e["dir"] else "none")
PY
}
emu() {   # emu NAME [ue2emu options...]: one run of $out/NAME.ctl on $out/NAME-flash.bin; the log is $out/NAME.log
    local name=$1 w="$out/work-$1"; shift
    rm -rf "$w"; mkdir -p "$w/cors" "$w/profiles" "$w/stick"
    ( cd "$w" && nice -n 15 timeout 660 "$UE2EMU" run --board c64u --caps "${EMU_CAPS:-24E40226}" --trx-io=on --icap --cor-dir "$w/cors" --core-dir "$w/profiles" --firmware "$img/hostapp_emu.elf" \
        --roms "$kit/roms" --flash "$out/$name-flash.bin" --usb-dir "$w/stick" --usb-dir-work "$w/usbwork" --headless --speed max "$@" --script "$out/$name.ctl" \
        --max-seconds 600 > "$out/$name.log" 2>&1 )
    local rc=$?
    rm -rf "$w"
    return $rc
}
# the registry lines of a log: the [registry] heap lines, then what is wrong ("" when nothing). The lines are not anchored: the UART text comes in pieces and can
# share a log line with an emulator line (emu_host.sh check_flow).
heap_lines() { grep -aoE '\[registry\] heap free [0-9]+ KB (before load, [0-9]+ KB after open( \(no client\))?|after close) \(min ever [0-9]+ KB\)' "$1"; }
reg_bad() {   # reg_bad LOG [repair]
    local l=$1 bad="" opens last_open last_close
    opens="$(grep -anE '\[registry\] heap free [0-9]+ KB before load' "$l")"
    [ -n "$opens" ] || bad="$bad no '[registry] heap free ... before load' line (reg_open never ran)"
    last_open="$(printf '%s\n' "$opens" | tail -n 1)"
    case "$last_open" in *"(no client)"*) bad="$bad the last reg_open had no client" ;; esac
    last_close="$(grep -anE '\[registry\] heap free [0-9]+ KB after close' "$l" | tail -n 1 | cut -d: -f1)"
    [ -n "$last_close" ] && [ -n "$opens" ] && [ "$last_close" -gt "${last_open%%:*}" ] || bad="$bad no '[registry] heap free ... after close' line after the last open (reg_close)"
    grep -aqF 'registry: /Flash/trx/registry.u2a loaded, ' "$l" || bad="$bad no 'registry: /Flash/trx/registry.u2a loaded' line"
    local p
    for p in 'registry: /Flash/trx/registry.u2a is refused' 'registry: /Flash/trx/registry.u2a does not match' 'registry: no heap for the client' \
             'registry: /Flash/trx/registry.u2a from ' 'registry: no .txu in ' 'registry: the media cannot be listed' 'Registry app missing' 'Registry app does not match'; do
        ! grep -aqF "$p" "$l" || bad="$bad '$p' in the log"
    done
    if [ "${2:-}" = repair ]; then
        grep -aqF 'registry: /Flash/trx/registry.u2a is not there' "$l" || bad="$bad the flash held registry.u2a before F5 (no 'is not there')"
        grep -aqE 'registry: /Flash/trx/registry.u2a written from /[^ ]+/txu/update\.txu, [0-9]+ bytes, read back' "$l" || bad="$bad no 'registry.u2a written from <medium>/txu/update.txu' line"
    else
        ! grep -aqF 'registry: /Flash/trx/registry.u2a is not there' "$l" || bad="$bad 'is not there' although the flash held registry.u2a"
    fi
    printf '%s' "$bad"
}
steps_differ() {   # steps_differ PREFIX STEP...: each picture there and different from the one before; prints what is wrong
    local p=$1 bad="" prev="" s n; shift
    for s in "$@"; do
        [ -s "$p-$s.png" ] || { bad="$bad $s(missing)"; prev=""; continue; }
        if [ -n "$prev" ]; then
            n="$(python3 -I "$HERE/png_diff.py" "$p-$prev.png" "$p-$s.png")" || n=0
            [ "${n:-0}" -gt "$PXMIN" ] || bad="$bad $s(same as $prev: $n px)"
        fi
        prev=$s
    done
    printf '%s' "$bad"
}

# ---- walk: F8 tabs 1-4, the Ethernet page, F5, <-, F1 -----------------------------------------------------------------------------------------------------
WALK="00-start 01-f8-tab1 02-f8-tab2 03-eth-dhcp-on 04-f8-tab3-flash 05-f8-tab4-registries 06-f5"
walk_keys() {   # walk_keys PREFIX
    local P=$1
    printf 'wait 15000\npng %s-00-start.png\nkey space\nwait 800\n' "$P"                                   # the boot menu (the flows' start: SPACE ends a countdown)
    printf 'key f8\nwait 2000\npng %s-01-f8-tab1.png\n' "$P"                                                # F8 System opens on tab 1 Host menu
    printf 'key 2\nwait 1500\npng %s-02-f8-tab2.png\n' "$P"                                                 # the digit picks the tab; the cursor is on row 1, Ethernet
    printf 'key return\nwait 2000\npng %s-03-eth-dhcp-on.png\nkey runstop\nwait 1500\n' "$P"                # the Ethernet page; RUN/STOP back to tab 2
    printf 'key 3\nwait 3000\npng %s-04-f8-tab3-flash.png\n' "$P"                                           # tab 3 Flash reads the drive
    printf 'key 4\nwait 4000\npng %s-05-f8-tab4-registries.png\n' "$P"                                      # tab 4: reg_open, the sources, reg_close
    printf 'key f5\nwait 45000\npng %s-06-f5.png\n' "$P"                                                    # F5: reg_open, the gate (NTP once can take 25 s with a network)
    printf 'key larrow\nwait 1500\npng %s-07-f5-larrow.png\n' "$P"                                          # <- on F5
    printf 'key f1\nwait 2500\npng %s-08-f1-after-f5.png\nquit\n' "$P"                                      # F1 leaves F5: reg_close
}
free_port() { python3 -I -c 'import socket; s = socket.socket(); s.bind(("127.0.0.1", 0)); print(s.getsockname()[1])'; }
net=1
for scr in $screens; do
    name="walk-$scr"; P="$out/t328-$scr"
    walk_keys "$P" > "$out/$name.ctl"
    for try in 1 2; do
        if ! flash_for "$out/$name-flash.bin" registry; then rc=-1; break; fi
        args=(); [ "$scr" = default ] || args+=(--screen "$scr")
        # the guest's port 80 on a free port of the Mac (the defaults 2323, 2121, 6464, 8080 can be another emulator's); in a container it is its own loopback
        [ $net = 0 ] || args+=(--net user --hostfwd "tcp:127.0.0.1:$(free_port):80")
        emu "$name" ${args[@]+"${args[@]}"}; rc=$?
        rm -f "$out/$name-flash.bin"
        [ $net = 1 ] && grep -aqF 'built without libslirp' "$out/$name.log" || break
        net=0; say "NOTE: this ue2emu has no --net user (built without libslirp): the walk runs without a network; the Ethernet page has no store then"
    done
    [ $rc != -1 ] || { say "FAIL T328 walk $scr: the flash image could not be made"; FAIL=1; continue; }
    say "--- walk $scr: [registry] heap lines (tab 4 opens and closes, then F5 opens; F1 closes)"
    heap_lines "$out/$name.log" | sed 's/^/    /' | tee -a "$out/summary.txt"
    bad=""
    [ $rc -eq 0 ] || bad=" the emulator exited $rc"
    bad="$bad$(reg_bad "$out/$name.log")$(steps_differ "$P" $WALK 08-f1-after-f5)"
    for s in 07-f5-larrow 08-f1-after-f5; do [ -s "$P-$s.png" ] || bad="$bad $s(missing)"; done
    [ ! -s "$P-06-f5.png" ] || [ ! -s "$P-07-f5-larrow.png" ] || say "    <- on F5 changed $(python3 -I "$HERE/png_diff.py" "$P-06-f5.png" "$P-07-f5-larrow.png") px (06-f5 against 07-f5-larrow)"
    if [ -z "$bad" ]; then say "PASS T328 walk $scr: F8 tabs 1-4, Ethernet page, tab 3, tab 4, F5, <-, F1; registry.u2a loaded and given back (PNGs $P-*.png)"
    else say "FAIL T328 walk $scr:$bad (see $out/$name.log)"; FAIL=1; fi
done
[ "$screens" != default ] || say "NOTE: this ue2emu has no --screen: the walk ran at its default monitor only; 480p and 720p are not pictured"

# ---- repair: F5 writes registry.u2a from the .txu in txu/ on the SD card ----------------------------------------------------------------------------------------
P="$out/t328-repair"
printf 'wait 15000\nkey space\nwait 800\nkey f5\nwait 45000\npng %s-01-f5.png\nkey f1\nwait 2500\npng %s-02-f1-after-f5.png\nquit\n' "$P" "$P" > "$out/repair.ctl"
bad=""
# the .txu is for the part of the machine (caps bits 29:28: 2 = XC7A50T, 3 = XC7A100T): the host refuses the other part's package (txu.cc TXU_ERR_PART) and F5 then has no .txu
case "$(( (0x${EMU_CAPS:-24E40226} >> 28) & 3 ))" in 3) txupart=100t ;; *) txupart=50t ;; esac
python3 -I - "$img/registry.u2a" "$bundle" "$out/update.txu" "$ROOT/tools" "$txupart" <<'PY' || bad=" the .txu could not be made"
import struct, sys
sys.path.insert(0, sys.argv[4])
import txu_pack as X
app = b"\x5a" * 4096                                                  # an app part the probe takes (txu.cc txu_probe); F5 reads the member only
open(sys.argv[3], "wb").write(X.pack(app=struct.pack("<III", 0x30000, len(app), 0x30000) + app, version=sys.argv[2], commit="emut328", part=sys.argv[5],
                                     member=("registry.u2a", open(sys.argv[1], "rb").read())))
PY
[ -n "$bad" ] || python3 -I "$HERE/mkemusd.py" "$out/repair-sd.img" 64 "txu/update.txu=$out/update.txu" > /dev/null || bad=" the SD card image could not be made"
[ -n "$bad" ] || flash_for "$out/repair-flash.bin" || bad=" the flash image could not be made"
[ -n "$bad" ] || [ "$(flash_file "$out/repair-flash.bin" trx/registry.u2a)" = none ] || bad=" the kit's flash holds trx/registry.u2a already"
if [ -z "$bad" ]; then
    emu repair --sd "$out/repair-sd.img"; rc=$?
    say "--- repair: [registry] heap lines (F5 opens after the write; F1 closes)"
    heap_lines "$out/repair.log" | sed 's/^/    /' | tee -a "$out/summary.txt"
    grep -aoE '\[host\] registry: .*' "$out/repair.log" | sed 's/^/    /' | tee -a "$out/summary.txt"
    [ $rc -eq 0 ] || bad=" the emulator exited $rc"
    bad="$bad$(reg_bad "$out/repair.log" repair)$(steps_differ "$P" 01-f5 02-f1-after-f5)"
    want="$(python3 -I -c 'import hashlib, sys; print(hashlib.sha256(open(sys.argv[1], "rb").read()).hexdigest())' "$img/registry.u2a")"
    got="$(flash_file "$out/repair-flash.bin" trx/registry.u2a)"
    [ "$got" = "$want" ] || bad="$bad /flash/trx/registry.u2a after the run is $got, not the member's $want"
fi
rm -f "$out/repair-flash.bin" "$out/repair-sd.img" "$out/update.txu"
if [ -z "$bad" ]; then say "PASS T239.4.2 D9 repair: F5 found no registry.u2a, wrote it from <SD>/txu/update.txu, loaded it and gave it back; the flash holds the member's bytes (PNGs $P-*.png)"
else say "FAIL T239.4.2 D9 repair:$bad (see $out/repair.log)"; FAIL=1; fi

[ $FAIL = 0 ] && say "tests/hostapp/emu_t328: all flows passed" || { say "tests/hostapp/emu_t328: FAILED"; exit 1; }
