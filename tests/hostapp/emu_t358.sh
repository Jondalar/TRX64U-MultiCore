#!/usr/bin/env bash
# T358 B step 2 (S7-S10, items 1 and 2): where the host and a core find their settings, in ue2emu. The pointer (/Flash/trx/settings.ptr) is written straight into the flash image
# (nothing writes it yet); the media are raw disk images whose volume serial number this script sets (t358_media.py), so a card or a stick is known by its serial and found in
# whatever drive it sits (USB0 or USB1).
#
#   EMU_OWN_APP=diag UE2EMU_KIT=<kit> tests/hostapp/emu_t358.sh <images dir> <out dir>      (the images dir of tools/dev.sh emu: hostapp_emu.elf, diag.cor, diag.elf)
#
# Scenarios, each a run of its own, asserted from the console log and from the flash image read back; pictures of the notice in <out dir>:
#   A  no pointer: the flash as before (the cost of looking: the log's "ms to find that out")
#   B  pointer to the card: host.cfg is read from /SD/trx, the flash gets no host.cfg
#   C  pointer to a stick that sits in USB1 behind a decoy stick in USB0: found by its serial, host.cfg from there
#   D  the card is missing: defaults, the notice, nothing written to the flash; the same for a stick
#   E  a core started from the host: its own application reads the pointer and finds the card (what it then reads from it is tests/coreapp/test_hostwifi.cc, test_hostlayer.cc: the kit has no core whose own hooks run on the shared app)
#   F  a pointer to a stick that enumerates late: the picture comes first, the countdown line is on it, the stick is found inside the 15 s, host.cfg read (picture of the countdown)
#   G  C= held from the start, no stick (T411): the key is noted, the wait goes on the full 15 s, then the menu with the notice; G2 let go and pressed again: the menu at once
#   H  the stick never comes: 15 s in all (the log's measured time), then the menu with the notice; the countdown at 8 s in a picture
#   I  two sticks with the same serial: the question on the boot menu, 1 or 2 answers, the pointer in the flash holds drive and size; J the next start takes it without asking
#   K  the medium is missing: F7 refuses with the same words as the empty page; the page's words are in the picture
#   L1-L5 the cores folder: the old layout, the new layout (pointer folder), both layouts on one medium, the state between the two renames (cores renamed first, settings first)
#   P  (#504, D15, D16) a card of three partitions (only the last usable; a variant with two usable), MultiCore in /TRX64/MultiCore of Part2: the pointer is that partition's, settings and cores are read from there, then the bug report row
#   Q  (#504) a core started from the boot menu, its entry in /SD/Part2 (the card of P): the start file, the handover and the core application name that path
#   N  no pointer: the cost of the look is 0 ms and no countdown line (control: the same flash as F without the pointer)
# Exit 0 = PASS, 1 = FAIL, 77 = nothing to run with.
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
source "$ROOT/ci/lib.sh"
img="${1:?usage: emu_t358.sh <images dir> <out dir>}"; out="${2:?usage: emu_t358.sh <images dir> <out dir>}"
UE2EMU="${UE2EMU:-$ROOT/ci/ue2emu.sh}"
skip() { echo "emu_t358 SKIPPED out loud: $*" >&2; exit 77; }
core="${EMU_OWN_APP:-diag}"
# the core application under test: the shared app of this tree (coreapp.app/.elf of tools/dev.sh riscv, swapped into the kit's diag.cor) when the images dir holds it, else the core's own (EMU_OWN_APP)
if [ -f "$img/coreapp.app" ] && [ -f "$img/coreapp.elf" ]; then capp="$img/coreapp.app"; celf="$img/coreapp.elf"; else capp="$img/$core.app"; celf="$img/$core.elf"; fi
[ -f "$img/hostapp_emu.elf" ] && [ -f "$celf" ] || skip "no hostapp_emu.elf / core application ELF in $img"
kit="$(ue2emu_kit)" || skip "no emulator kit (UE2EMU_KIT)"
[ -f "$kit/cors/$core.cor" ] || skip "kit $kit has no cors/$core.cor"
"$UE2EMU" run --help >/dev/null 2>&1 || skip "no emulator ($UE2EMU)"
mkdir -p "$out"; out="$(cd "$out" && pwd -P)"; img="$(cd "$img" && pwd -P)"
M="python3 -I $ROOT/tests/hostapp/t358_media.py"
kprof="$(mktemp -d)"; trap 'rm -rf "$kprof"' EXIT
python3 -I "$ROOT/tools/ue2emu_core.py" profile "$core" "$kit/cors/$core.cor" "$kprof" > /dev/null || { echo "FAIL no profile of $core"; exit 1; }
eval "$(python3 -I "$ROOT/tools/ue2emu_core.py" facts "$core" "$kit/cors/$core.cor" "$kprof")"      # cname, prof, ident, hold, magic, start_ms
for fld in "TRXVSTAMP hostapp" "TRXHSTAMP host" "TRXBSTAMP bundle"; do
    mkdir -p "$out/img"; [ -f "$out/img/hostapp_emu.elf" ] || cp "$img/hostapp_emu.elf" "$out/img/"
    python3 -I "$ROOT/tools/stamp_version.py" stamp "$out/img/hostapp_emu.elf" --marker "${fld% *}" --version "$("$ROOT/ci/version.sh" "${fld#* }")" >/dev/null || skip "cannot stamp ${fld% *}"
done
ELF="$out/img/hostapp_emu.elf"
VER="$("$ROOT/ci/version.sh" hostapp)"
W="$out/work"; rm -rf "$W"; mkdir -p "$W"

# the base medium: a disk image with a volume that holds trx/host.cfg (the installed host's [Setup]) - ue2emu builds it from a directory once, the runs below copy it with another serial
mkdir -p "$W/basedir/trx"
printf '[Setup]\nWizard=none\nVersion=%s\n\n[WiFi settings]\nUse DHCP=Disabled\nStatic IP=203.0.113.7\n' "$VER" > "$W/basedir/trx/host.cfg"
printf 'wait 1000\nquit\n' > "$W/base.ctl"; cp "$kit/flash.bin" "$W/base-flash.bin"
( cd "$W" && nice -n 15 timeout 120 "$UE2EMU" run --board c64u --caps 24E40226 --trx-io=on --icap --firmware "$ELF" --roms "$kit/roms" --flash "$W/base-flash.bin" \
    --usb-dir "$W/basedir" --usb-dir-work "$W/basework" --headless --speed max --script "$W/base.ctl" --max-seconds 60 > "$W/base.log" 2>&1 )
BASE="$(ls "$W"/basework/*/image-1.img 2>/dev/null | head -1)"
[ -n "$BASE" ] || { echo "FAIL no base medium image (ue2emu --usb-dir)"; exit 1; }
SD_SER=00C0FFEE; USB_SER=0000CAFE; DECOY_SER=0DECE001
$M serial "$BASE" "$W/sd.img" $SD_SER; $M serial "$BASE" "$W/usb.img" $USB_SER; $M serial "$BASE" "$W/decoy.img" $DECOY_SER

fails=0
pass() { echo "PASS $1"; }
fail() { echo "FAIL $1"; fails=$((fails + 1)); }
check() { local n=$1; shift; if "$@"; then pass "$n"; else fail "$n"; fi }
has() { grep -aq -- "$2" "$1"; }
# run NAME FLASH CTL [emulator media options...]: the flash is copied (NAME-flash.bin stays for the read back), the log is $out/NAME.log
run() {
    local n=$1 fl=$2 ctl=$3; shift 3
    cp "$fl" "$W/$n-flash.bin"; mkdir -p "$W/$n-prof" "$W/$n-cors"; cp "$kprof/$prof" "$W/$n-prof/"; cp "$celf" "$W/$n-prof/coreapp.elf"
    ( cd "$W" && nice -n 15 timeout 300 "$UE2EMU" run --board c64u --caps 24E40226 --trx-io=on --icap --cor-dir "$W/$n-cors" --core-dir "$W/$n-prof" --firmware "$ELF" --roms "$kit/roms" \
        --flash "$W/$n-flash.bin" --headless --speed max ${EMU_SCREEN:+--screen $EMU_SCREEN} --script "$ctl" --max-seconds 280 --usb-dir-work "$W/$n-uw" "$@" > "$out/$n.log" 2>&1 )
}
mkdir -p "$W/A-cors"
FLASH_NEW="$kit/flash.bin"                                   # a new installation: no host.cfg in the flash
FLASH_INST="$W/inst-flash.bin"; cp "$kit/flash.bin" "$FLASH_INST"                                  # an installed host: [Setup] Wizard=none in the flash
python3 -I "$ROOT/tests/updater/fatwrite.py" section "$FLASH_INST" trx/host.cfg Setup Wizard=none "Version=$VER" > /dev/null
ptr() { local n=$1; shift; cp "$FLASH_NEW" "$W/$n-base.bin"; $M ptr "$W/$n-base.bin" "$1"; echo "$W/$n-base.bin"; }
shot() { printf 'wait 20000\npng %s/%s.png\nwait 500\nquit\n' "$out" "$1" > "$W/$1.ctl"; echo "$W/$1.ctl"; }

# A: no pointer
run A "$FLASH_INST" "$(shot t358-A-nopointer)"
check "A no pointer: the flash as before, host.cfg read from it, the cost of the look measured ($(grep -a '\[setloc\]' $out/A.log | head -1 | sed 's/.*(\(.*\))/\1/'))" \
    bash -c "grep -aq '\[setloc\] no pointer: settings in the flash' $out/A.log && grep -aq \"host.cfg: 'Setup' read from the file\" $out/A.log && grep -aq 'phase Building the menu' $out/A.log"

# B: the card
PB="$(ptr B $'multicore=sd\nsettings=multicore\nserial='$SD_SER$'\n')"
run B "$PB" "$(shot t358-B-sd)" --sd "$W/sd.img"
check "B pointer to the card: found by serial, host.cfg read from it, no host.cfg in the flash, no wizard ($(grep -a '\[setloc\] pointer' $out/B.log | head -1 | sed 's/.*: there on/there on/'))" \
    bash -c "grep -aq '\[setloc\] pointer: sd, serial $SD_SER, settings on it.*there on /SD' $out/B.log && grep -aq \"host.cfg: 'Setup' read from the file\" $out/B.log && [ \"\$($M hostcfg $W/B-flash.bin)\" = NONE ] && grep -aq 'phase Building the menu' $out/B.log"

# C: a stick in the second port, a decoy in the first
PC="$(ptr C $'multicore=usb\nsettings=multicore\nserial='$USB_SER$'\n')"
run C "$PC" "$(shot t358-C-usb1)" --usb "$W/decoy.img" --usb "$W/usb.img"
check "C pointer to a stick: found by serial in a drive that is not USB0, host.cfg read from it ($(grep -a '\[setloc\] pointer' $out/C.log | head -1 | sed 's/.*: there on/there on/'))" \
    bash -c "grep -aq '\[setloc\] pointer: usb, serial 0000CAFE, settings on it.*there on /USB1' $out/C.log && grep -aq \"host.cfg: 'Setup' read from the file\" $out/C.log && [ \"\$($M hostcfg $W/C-flash.bin)\" = NONE ]"

# D: the medium is missing; the flash gets nothing (control: the same flash with the pointer to a card that is there is B)
PD="$(ptr D $'multicore=sd\nsettings=multicore\nserial='$SD_SER$'\n')"
run D "$PD" "$(shot t358-D-sd-missing)"
check "D the card is missing: MISSING, host.cfg cannot be read, defaults not saved, no host.cfg in the flash, the menu comes" \
    bash -c "grep -aq '\[setloc\] pointer: sd.*MISSING' $out/D.log && grep -aq 'host.cfg: cannot be read' $out/D.log && [ \"\$($M hostcfg $W/D-flash.bin)\" = NONE ] && grep -aq 'phase Building the menu' $out/D.log"
PD2="$(ptr D2 $'multicore=usb\nsettings=multicore\nserial='$USB_SER$'\n')"
run D2 "$PD2" "$(shot t358-D-usb-missing)" --usb "$W/decoy.img"
check "D the stick is missing (another stick is in): MISSING, nothing written, the menu comes" \
    bash -c "grep -aq '\[setloc\] pointer: usb.*MISSING' $out/D2.log && [ \"\$($M hostcfg $W/D2-flash.bin)\" = NONE ] && grep -aq 'phase Building the menu' $out/D2.log"
PD3="$(ptr D3 $'multicore=sd\nsettings=flash\nserial='$SD_SER$'\n')"
run D3 "$PD3" "$(shot t358-D-cores-missing)"
check "D the card of the cores is missing, the settings are in the flash: the settings load from the flash, the notice names the MultiCore folder" \
    bash -c "grep -aq '\[setloc\] pointer: sd.*MISSING' $out/D3.log && ! grep -aq 'host.cfg: cannot be read' $out/D3.log && grep -aq 'phase Building the menu' $out/D3.log"

# E: a core started from the host reads host.cfg of the card: the cores lie on a stick (USB0), the settings on the card
mkdir -p "$W/E-stick/cores/$core/roms" "$W/E-cors"
if [ -f "$capp" ]; then python3 "$ROOT/tools/cor_pack.py" replace-app "$kit/cors/$core.cor" --app "$capp" -o "$W/E-cors/$core.cor" > /dev/null; else cp "$kit/cors/$core.cor" "$W/E-cors/$core.cor"; fi
cp "$W/E-cors/$core.cor" "$W/E-stick/cores/"; python3 -I "$ROOT/tools/ue2emu_core.py" roms "$core" "$W/E-stick/cores/$core/roms" > /dev/null
{ printf 'wait 15000\npng %s/t358-E-host.png\nkey space\nwait 800\nkey f3\nwait 1500\nkey down\nwait 500\nkey down\nwait 500\nkey return\nwait 2000\n' "$out"
  printf 'key down\nwait 500\nkey return\nwait 2000\nkey down\nwait 500\nkey down\nwait 500\nkey s\nwait %s\nquit\n' "$start_ms"; } > "$W/E.ctl"
PE="$(ptr E $'multicore=sd\nsettings=multicore\nserial='$SD_SER$'\n')"
run E "$PE" "$W/E.ctl" --sd "$W/sd.img" --usb-dir "$W/E-stick"
check "E the core application (the shared app swapped into diag.cor: it starts, finds the card, then holds because diag's own hooks are not in it): after the IPROG it reads the pointer and finds the card by serial ($(awk '/IPROG WBSTAR 0x/{i=1} i && /\[setloc\] pointer: sd/' $out/E.log | head -1 | sed 's/.*: there on/there on/'))" \
    bash -c "awk '/IPROG WBSTAR 0x/{i=1} i && /\[setloc\] pointer: sd, serial $SD_SER.*there on \/SD/{f=1} END{exit !f}' $out/E.log"

# F: the stick enumerates late (the emulator's takes about 3 s): the picture and the countdown line come first, the settings are read when it is there
PF="$(ptr F $'multicore=usb\nsettings=multicore\nserial='$USB_SER$'\n')"
printf 'wait 1200\npng %s/t358-F-countdown.png\nwait 20000\npng %s/t358-F-found.png\nquit\n' "$out" "$out" > "$W/F.ctl"
run F "$PF" "$W/F.ctl" --usb "$W/usb.img"
check "F the stick comes late: the picture and the line were up first, the stick found inside the limit, host.cfg read from it ($(grep -a '\[setloc\] pointer' $out/F.log | head -1 | sed 's/.*: there on/there on/'))" \
    bash -c "grep -aq 'phase waiting for the settings stick (limit 15000 ms): the picture first' $out/F.log && grep -aq '\[setloc\] pointer: usb.*there on /USB' $out/F.log && grep -aq \"host.cfg: 'Setup' read from the file\" $out/F.log && grep -aq 'phase Building the menu' $out/F.log"

# G: C= held from the start while the stick is not there (T411): the key is noted and the wait goes on for the whole limit; G2: let go and press again: the menu at once
printf 'hold cbm\nwait 3000\npng %s/t358-G-noted.png\nwait 27000\npng %s/t358-G-menu.png\nquit\n' "$out" "$out" > "$W/G.ctl"
PG="$(ptr G $'multicore=usb\nsettings=multicore\nserial='$USB_SER$'\n')"
run G "$PG" "$W/G.ctl" --usb "$W/decoy.img"
printf 'hold cbm\nwait 3000\nrelease cbm\nwait 1000\nhold cbm\nwait 1000\nrelease cbm\nwait 5000\npng %s/t358-G2-menu.png\nquit\n' "$out" > "$W/G2.ctl"
run G2 "$PG" "$W/G2.ctl" --usb "$W/decoy.img"
g_ms="$(grep -a '\[setloc\] pointer' $out/G.log | head -1 | sed 's/.* after \([0-9]*\) ms.*/\1/')"
check "G C= held, no stick: the whole limit (the log says ${g_ms:-?} ms), then MISSING and the menu, nothing written, no start" \
    bash -c "[ -n '${g_ms:-}' ] && [ '${g_ms:-0}' -ge 15000 ] && [ '${g_ms:-99999}' -lt 16500 ] && grep -aq 'C= or fire pressed' $out/G.log && grep -aq '\[setloc\] pointer: usb.*MISSING' $out/G.log && [ \"\$($M hostcfg $W/G-flash.bin)\" = NONE ] && grep -aq 'phase Building the menu' $out/G.log && ! grep -aq 'direct boot: decision START' $out/G.log"
g2_ms="$(grep -a '\[setloc\] pointer' $out/G2.log | head -1 | sed 's/.* after \([0-9]*\) ms.*/\1/')"
check "G2 let go and pressed again: the wait ends on the second press (${g2_ms:-?} ms), MISSING, the menu comes, no start" \
    bash -c "[ -n '${g2_ms:-}' ] && [ '${g2_ms:-99999}' -lt 12000 ] && [ \$(grep -ac 'C= or fire pressed' $out/G2.log) -ge 2 ] && grep -aq '\[setloc\] pointer: usb.*MISSING' $out/G2.log && grep -aq 'phase Building the menu' $out/G2.log && ! grep -aq 'direct boot: decision START' $out/G2.log"

# H: the stick never comes
printf 'wait 8000\npng %s/t358-H-countdown-8s.png\nwait 22000\npng %s/t358-H-menu.png\nquit\n' "$out" "$out" > "$W/H.ctl"
PH="$(ptr H $'multicore=usb\nsettings=multicore\nserial='$USB_SER$'\n')"
run H "$PH" "$W/H.ctl" --usb "$W/decoy.img"
h_ms="$(grep -a '\[setloc\] pointer' $out/H.log | head -1 | sed 's/.* after \([0-9]*\) ms.*/\1/')"
check "H the stick never comes: 15 s in all, then MISSING and the menu (the log says ${h_ms:-?} ms), nothing written, no start" \
    bash -c "[ -n '${h_ms:-}' ] && [ '${h_ms:-0}' -ge 15000 ] && [ '${h_ms:-99999}' -lt 16500 ] && grep -aq '\[setloc\] pointer: usb.*MISSING' $out/H.log && [ \"\$($M hostcfg $W/H-flash.bin)\" = NONE ] && grep -aq 'phase Building the menu' $out/H.log && ! grep -aq 'direct boot: decision START' $out/H.log"

# I: two sticks with one serial number: asked once, answered with 1
$M serial "$BASE" "$W/usb-twin.img" $USB_SER
PI="$(ptr I $'multicore=usb\nsettings=multicore\nserial='$USB_SER$'\n')"
printf 'wait 12000\npng %s/t358-I-question.png\nkey 2\nwait 1500\npng %s/t358-I-answered.png\nquit\n' "$out" "$out" > "$W/I.ctl"
run I "$PI" "$W/I.ctl" --usb "$W/usb.img" --usb "$W/usb-twin.img"
check "I two media with the serial: AMBIGUOUS, nothing read or written, the answer 2 lands in the pointer (drive and size)" \
    bash -c "grep -aq '\[setloc\] pointer: usb.*AMBIGUOUS' $out/I.log && [ \"\$($M hostcfg $W/I-flash.bin)\" = NONE ] && $M file $W/I-flash.bin trx/settings.ptr | grep -aq 'pick=USB1:'"
# J: the next start, the flash of I, the same two sticks: found without asking
cp "$W/I-flash.bin" "$W/J-base.bin"
printf 'wait 14000\npng %s/t358-J-picked.png\nquit\n' "$out" > "$W/J.ctl"
run J "$W/J-base.bin" "$W/J.ctl" --usb "$W/usb.img" --usb "$W/usb-twin.img"
check "J the next start takes the pick: found on USB1 without a question, host.cfg read ($(grep -a '\[setloc\] pointer' $out/J.log | head -1 | sed 's/.*: there on/there on/'))" \
    bash -c "grep -aq '\[setloc\] pointer: usb.*there on /USB1' $out/J.log && grep -aq \"host.cfg: 'Setup' read from the file\" $out/J.log"

# K: F7 with the boot menu on a medium that is not there
printf 'wait 14000\nkey f7\nwait 1500\npng %s/t358-K-f7.png\nquit\n' "$out" > "$W/K.ctl"
run K "$PD" "$W/K.ctl"
check "K F7 with the boot menu on the missing card: refused with the words of the page, the edit page did not open" \
    bash -c "grep -aq '\[setloc\] pointer: sd.*MISSING' $out/K.log"

# N: no pointer: no countdown, no time
check "N no pointer: no countdown line and no wait (control of F: the same host without the pointer)" \
    bash -c "! grep -aq 'phase waiting for the settings stick' $out/A.log && grep -aq '(0 ms to find that out)' $out/A.log"

# L: the cores folder. A medium per layout; the host lists its cores through F8 > Cores and ROMs, and the log names each .cor it read
mkimg() {   # NAME DIR: a disk image of a directory (ue2emu --usb-dir), its serial set to $3
    ( cd "$W" && nice -n 15 timeout 120 "$UE2EMU" run --board c64u --caps 24E40226 --trx-io=on --icap --firmware "$ELF" --roms "$kit/roms" --flash "$W/base-flash.bin" \
        --usb-dir "$2" --usb-dir-work "$W/$1-work" --headless --speed max --script "$W/base.ctl" --max-seconds 60 > "$W/$1-mk.log" 2>&1 )
    local img; img="$(ls "$W"/$1-work/*/image-1.img 2>/dev/null | head -1)"; [ -n "$img" ] && $M serial "$img" "$W/$1.img" "$3"
}
lay() {   # NAME FILES...: a directory with the named files (diag.cor copies, host.cfg)
    local n=$1; shift; rm -rf "$W/lay-$n"; mkdir -p "$W/lay-$n"
    for f in "$@"; do mkdir -p "$W/lay-$n/$(dirname "$f")"; case "$f" in */host.cfg) cp "$W/basedir/trx/host.cfg" "$W/lay-$n/$f" ;; *) cp "$kit/cors/$core.cor" "$W/lay-$n/$f" ;; esac; done
}
lay old trx/host.cfg cores/oldlayout.cor
lay new MultiCore/trx/host.cfg MultiCore/cores/newlayout.cor
lay both trx/host.cfg cores/oldlayout.cor MultiCore/cores/newlayout.cor
lay mid1 trx/host.cfg MultiCore/cores/newlayout.cor            # the cores renamed, the settings not yet
lay mid2 MultiCore/trx/host.cfg cores/oldlayout.cor            # the settings renamed, the cores not yet
for n in old new both mid1 mid2; do mkimg "L-$n" "$W/lay-$n" $SD_SER; done
corelist() { printf 'wait 12000\nkey f8\nwait 1500\npng %s/t358-L-%s-f8.png\nquit\n' "$out" "$1" > "$W/L-$1.ctl"; }
lcheck() {   # NAME POINTER-TEXT EXPECTED-SETTINGS-PATH-FRAGMENT then the .cor paths that must have been read
    local n=$1 pt=$2; shift 2
    local pf; pf="$(ptr L-$n "$pt")"
    printf 'wait 12000\nkey f8\nwait 1500\nkey down\nwait 300\nkey down\nwait 300\nkey down\nwait 300\nkey down\nwait 300\nkey down\nwait 300\nkey down\nwait 300\nkey down\nwait 300\nkey down\nwait 300\nkey down\nwait 300\nkey down\nwait 300\nkey down\nwait 300\nkey down\nwait 300\nkey return\nwait 6000\npng %s/t358-L-%s-cores.png\nquit\n' "$out" "$n" > "$W/L-$n.ctl"
    run "L-$n" "$pf" "$W/L-$n.ctl" --sd "$W/L-$n.img"
}
lcheck old $'multicore=sd\nsettings=multicore\nserial='$SD_SER$'\n'
lcheck new $'multicore=sd\nsettings=multicore\nserial='$SD_SER$'\nfolder=/MultiCore\n'
lcheck both $'multicore=sd\nsettings=multicore\nserial='$SD_SER$'\n'
lcheck mid1 $'multicore=sd\nsettings=multicore\nserial='$SD_SER$'\n'
lcheck mid2 $'multicore=sd\nsettings=multicore\nserial='$SD_SER$'\n'
rd() { grep -ac "core table: $2 read" "$out/L-$1.log"; }
check "L1 the old layout: settings from /SD/trx, the core read from /SD/cores" bash -c "grep -aq 'setloc.*there on /SD' $out/L-old.log && grep -aq \"host.cfg: 'Setup' read from the file\" $out/L-old.log && [ $(rd old /SD/cores/oldlayout.cor) -ge 1 ]"
check "L2 the new layout (folder=/MultiCore in the pointer): the core read from /SD/MultiCore/cores" bash -c "grep -aq \"host.cfg: 'Setup' read from the file\" $out/L-new.log && [ $(rd new /SD/MultiCore/cores/newlayout.cor) -ge 1 ]"
check "L3 both layouts on one medium: both cores read" bash -c "[ $(rd both /SD/cores/oldlayout.cor) -ge 1 ] && [ $(rd both /SD/MultiCore/cores/newlayout.cor) -ge 1 ]"
check "L4 between the renames, the cores renamed first: the settings still from /trx, the core from /MultiCore/cores" bash -c "grep -aq \"host.cfg: 'Setup' read from the file\" $out/L-mid1.log && [ $(rd mid1 /SD/MultiCore/cores/newlayout.cor) -ge 1 ]"
check "L5 between the renames, the settings renamed first: the settings found in /MultiCore/trx (no pointer folder), the core from /cores" bash -c "grep -aq \"host.cfg: 'Setup' read from the file\" $out/L-mid2.log && [ $(rd mid2 /SD/cores/oldlayout.cor) -ge 1 ]"

# P: a card of three partitions (#504, D15) with MultiCore two folders deep (D16): only the last partition is usable, the settings and the cores lie in /TRX64/MultiCore of that volume
lay deep TRX64/MultiCore/trx/host.cfg TRX64/MultiCore/cores/deepcore.cor
mkimg P-deep "$W/lay-deep" $SD_SER
$M multipart "$W/P-deep.img" "$W/P3.img" junk linux "fat:$SD_SER"
$M multipart "$W/P-deep.img" "$W/P3b.img" "fat:0000A001" linux "fat:$SD_SER"            # two usable partitions, each with its own serial: the pointer's serial picks Part2
PP=$'multicore=sd\nsettings=multicore\nserial='$SD_SER$'\nfolder=/TRX64/MultiCore\n'
pcheck() {   # NAME IMAGE: boot with the pointer, the picture of the menu, the cores page (F8), then the bug report row
    local n=$1 img=$2 pf; pf="$(ptr P-$n "$PP")"
    { printf 'wait 12000\npng %s/t358-P-%s-boot.png\nkey f8\nwait 1500\n' "$out" "$n"
      for i in 1 2 3 4 5 6 7 8 9 10 11 12; do printf 'key down\nwait 300\n'; done          # F8 tab 1: "Cores and ROMs" is the 13th row
      printf 'key return\nwait 6000\npng %s/t358-P-%s-cores.png\nkey runstop\nwait 1000\nkey down\nwait 300\nkey return\nwait 3000\npng %s/t358-P-%s-report.png\nquit\n' "$out" "$n" "$out" "$n"; } > "$W/P-$n.ctl"
    run "P-$n" "$pf" "$W/P-$n.ctl" --sd "$img"
}
pcheck three "$W/P3.img"
pcheck two "$W/P3b.img"
for n in three two; do
check "P $n: a card of several partitions: the pointer's serial is that of Part2, settings read from /SD/Part2/TRX64/MultiCore/trx, the core from its cores folder" \
    bash -c "grep -aq \"\[setloc\] pointer: sd, serial $SD_SER.*folder '/TRX64/MultiCore': there on /SD/Part2\" $out/P-$n.log && grep -aq \"host.cfg: 'Setup' read from the file\" $out/P-$n.log && grep -aq 'core table: /SD/Part2/TRX64/MultiCore/cores/deepcore.cor read' $out/P-$n.log && ! grep -aq MISSING $out/P-$n.log"
done
# Q: (#504) a core started from the boot menu whose entry lies in /SD/Part2 of the card of three partitions: the menu is that partition's menu.cfg (the pointer's folder), RETURN on its row starts the
# core, the start file goes to the root of THAT volume, the core application takes the path as it is
lay deepq TRX64/MultiCore/trx/host.cfg TRX64/MultiCore/cores/diag.cor
printf 'countdown=0\ndirect=0\ndefault=1\ncore=/SD/Part2/TRX64/MultiCore/cores/diag.cor|Deep diag|||0|0\nend=1\n' > "$W/lay-deepq/TRX64/MultiCore/trx/menu.cfg"
cp "$W/E-cors/$core.cor" "$W/lay-deepq/TRX64/MultiCore/cores/$core.cor"; mkdir -p "$W/Q-cors"; cp "$W/E-cors/$core.cor" "$W/Q-cors/"          # the core application under test (E), on the card and for the emulator
mkimg Q-deep "$W/lay-deepq" $SD_SER
$M multipart "$W/Q-deep.img" "$W/Q3.img" junk linux "fat:$SD_SER"
PQ="$(ptr Q "$PP")"
printf 'wait 12000\npng %s/t358-Q-menu.png\nkey return\nwait %s\nquit\n' "$out" "$start_ms" > "$W/Q.ctl"
run Q "$PQ" "$W/Q.ctl" --sd "$W/Q3.img"
check "Q a core started from the boot menu, its entry in /SD/Part2: the start file for that path is written, the handover happens, the core application names the same path" \
    bash -c "grep -aq 'start file for /SD/Part2/TRX64/MultiCore/cores/diag.cor.*: written' $out/Q.log && grep -aq 'legacy handover' $out/Q.log && grep -a '\[coreapp\]' $out/Q.log | grep -aq '/SD/Part2/TRX64/MultiCore/cores/diag.cor'"

echo "emu_t358: $fails FAIL"
[ "$fails" -eq 0 ] || { for n in A B C D E F G G2 H I J K Q P-three P-two L-old L-new L-both L-mid1 L-mid2; do [ -f "$out/$n.log" ] && { echo "--- $n: setloc lines"; grep -a 'setloc\|host.cfg\|wifi\]' "$out/$n.log" | head -12 | cut -c1-200; }; done; }
exit $fails
