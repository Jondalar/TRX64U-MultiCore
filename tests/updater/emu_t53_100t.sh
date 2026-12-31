#!/usr/bin/env bash
# T53 section 8 (P1): the test installer and the region table of vendor/gideon update_trx.cc (an --emu-test build) run in ue2emu from Commodore's own firmware, the way a person starts it: file browser,
# USB0, Run Update. The 100T runs under 1.2.1 (--caps 34E40226, FPGA type 3, the flash as Commodore's 1.2.1 leaves it), the 50T under 1.1.0 as the T265 test does. What the updater left is read back from
# the flash image and the stick directory (emu_t53_check.py); the screens are written as pictures. Every scenario starts from a flash that the firmware has booted once (it formats the flash drive on
# its first boot, so "before" is the image after that boot, not the image the script made).
# Not part of CI: the emulator is macOS only (UE2EMU_DIR, default ../u64-emulator).
#
#   tests/updater/emu_t53_100t.sh --vendor121 <c64u_v1.2.1.ue2> [--vendor110 <c64u_v1.1.0.ue2>] --fix <dir of tests/updater/mk_t53_fixture.py> --out <dir> --pkgs <dir>
#       --pkgs: what tests/updater/mk_t53_pkgs.sh makes in the build image from the same fixture (emu-test builds), and old50.cfw, the plain50 package built by the code before T351 (commit 717c5747e, its own texts):
#         rel.cfw       the package of a release (D6): both bitstreams, no test menu, bitstreams, application and recovery program at their largest
#         relprot.cfw   rel with TRX_PROT_SEAM=1 (the updater locks the flash chip itself, as GideonZ/1541ultimate#1314 leaves it: F2, T406)
#         t100.cfw t50.cfw   --test-menu, the bitstream of one part        plain50.cfw   the 50T bitstream alone, no test menu
#         mut1.cfw mut2.cfw  t100 built with TRX_RO_MUTANT=1 / 2 (negative controls)
#         prot1.cfw ... prot4.cfw  t100 built with TRX_PROT_SEAM=1..4; prot1_50.cfw prot2_50.cfw the 50T package with seams 1 and 2
#         T406: prot5t.cfw prot7.cfw  t100 with seams 5 (SRL) and 7 (open chip, QE set); plock.cfw psrl.cfw pskip.cfw  the 100T bitstream, no test menu, seams 1, 5 and 6 (the unlock left out)
#         big50.cfw     no test menu, no recovery, a 50T bitstream of 0x1FF000 bytes: between bit_max (0x1E0000) and the slot (0x220000) (F5)
#       --vendor110: the release package is installed once more on the XC7A50T from 1.1.0, the other firmware people start it from
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
source "$HERE/installer_keys.sh"
U="${UE2EMU_DIR:-$HERE/../../../u64-emulator}"
BIN="$U/target/release/ue2emu"
v121="" v110="" fix="" out="" pk=""
while [[ $# -gt 0 ]]; do
  case "$1" in
    --vendor121) v121="$2"; shift 2 ;; --fix) fix="$2"; shift 2 ;; --out) out="$2"; shift 2 ;; --pkgs) pk="$2"; shift 2 ;; --vendor110) v110="$2"; shift 2 ;;
    *) echo "emu_t53_100t: unknown argument $1" >&2; exit 2 ;;
  esac
done
[[ -x "$BIN" && -f "$v121" && -f "$fix/host100.bit" && -d "$pk" && -n "$out" ]] || { echo "emu_t53_100t: missing argument or emulator at $BIN" >&2; exit 2; }
mkdir -p "$out"; out="$(cd "$out" && pwd)"; pk="$(cd "$pk" && pwd)"
W="$(mktemp -d "${TMPDIR:-/tmp}/emu_t53.XXXXXX")"; trap 'rm -rf "$W"' EXIT
CK="python3 -I $HERE/emu_t53_check.py"
fails=0

python3 -I "$HERE/make_flash.py" vendor100 "$v121" "$W/f100_raw.bin" > /dev/null
python3 -I "$HERE/make_flash.py" vendor100raw "$v121" "$W/f100_nohdr_raw.bin" > /dev/null
python3 -I "$HERE/make_flash.py" vendor "$v121" "$W/f50_raw.bin" > /dev/null
[ -z "$v110" ] || python3 -I "$HERE/make_flash.py" vendor "$v110" "$W/f110_raw.bin" > /dev/null
# a flash with one byte of the 100T bitstream changed: not Commodore's 1.2.1 any more
python3 - "$W/f100_raw.bin" "$W/f100_mod_raw.bin" <<'PY'
import sys
d = bytearray(open(sys.argv[1], "rb").read())
d[0x2000] ^= 0x01
open(sys.argv[2], "wb").write(d)
PY

# emu <name> <caps> <firmware> <flash in> <stick size> <ctl body file>: one run; the stick holds the package <pkg>; leaves $out/<name>/{flash_before.bin,flash_after.bin,usb/,*.png,emu.log}
emu() {
  local name="$1" caps="$2" fw="$3" fin="$4" size="$5" body="$6" pkg="${7:-}" d="$out/$1"; shift 7 2>/dev/null || shift $#
  rm -rf "$d"; mkdir -p "$d/usb"
  [ -z "$pkg" ] || cp "$pkg" "$d/usb/"
  [ $# -eq 0 ] || cp "$@" "$d/usb/"           # more files beside the package (S9)
  [ -z "${FILL:-}" ] || dd if=/dev/zero of="$d/usb/ZZFILL.DAT" bs=1048576 count=50 2>/dev/null   # a 64 MiB stick with 50 MiB taken: 16.8 MB do not fit
  cp "$fin" "$d/flash_before.bin"; cp "$fin" "$d/flash_after.bin"
  { printf 'wait 20000\nbutton\nwait 2000\nkey return\nwait 2500\nkey down\nkey down\nkey down\nwait 500\nkey return\nwait 3000\nkey return\nwait 2500\nwait 500\nkey return\nwait 3000\nkey return\n'
    [ ! -f "$body" ] || sed "s|@D@|$d|g" "$body"; printf 'usb-sync --force\nquit\n'; } > "$d/run.ctl"      # --force: the installer moves the cores off the stick's top folder, which the emulator would not sync back otherwise
  ( cd "$U" && nice -n 15 "$BIN" run --board c64u --caps "$caps" --headless --speed max --firmware "$fw" --roms "$U/firmware/1541ultimate/roms" --c64 trx64 \
      --flash "$d/flash_after.bin" --script "$d/run.ctl" --max-seconds 900 --usb-dir "$d/usb,size=$size" --usb-dir-work "$W/work_$name" ) > "$d/emu.log" 2>&1 \
    || { EF=1; echo "emu_t53_100t: $name: the emulator script stopped, see $d/emu.log (last lines below)" >&2; tail -4 "$d/emu.log" | sed 's/^/    /' >&2; }
}
# prep: boot the firmware once so that its first-boot format of the flash drive is in the image
prep() {   # name caps firmware raw -> $W/<name>.bin
  local d="$out/prep_$1"; rm -rf "$d"; mkdir -p "$d"; cp "$4" "$d/flash.bin"
  printf 'wait 30000\nquit\n' > "$d/run.ctl"
  ( cd "$U" && nice -n 15 "$BIN" run --board c64u --caps "$2" --headless --speed max --firmware "$3" --roms "$U/firmware/1541ultimate/roms" --c64 trx64 --flash "$d/flash.bin" --script "$d/run.ctl" --max-seconds 200 ) > "$d/emu.log" 2>&1
  cp "$d/flash.bin" "$W/$1.bin"
}
prep f100 34E40226 "$v121" "$W/f100_raw.bin"
prep f100_mod 34E40226 "$v121" "$W/f100_mod_raw.bin"
prep f100_nohdr 34E40226 "$v121" "$W/f100_nohdr_raw.bin"
prep f50 24E40226 "$v121" "$W/f50_raw.bin"
[ -z "$v110" ] || prep f110 24E40226 "$v110" "$W/f110_raw.bin"
prep f100_t4 44E40226 "$v121" "$W/f100_raw.bin"

res() {  # name, what: the checks of the run just made; prints PASS/FAIL per scenario
  :
}
section() { echo; echo "== $*"; }
EF=0
verdict() { if [ "$2" = 0 ] && [ "$EF" = 0 ]; then echo "PASS $1"; else echo "FAIL $1"; fails=$((fails + 1)); fi; EF=0; }
body() { cat > "$W/body_$1.ctl"; echo "$W/body_$1.ctl"; }
screen_has() { grep -q "$2" "$out/$1/emu.log"; }   # the last C64 screen dump of the run holds the text
mon() { awk '/^key (right|return)/ && !d {print "monitor flash"; d=1} {print}'; }   # the registers at the summary, before its button is pressed
# regs <run> <SR1 SR2 SR3>...: every `monitor flash` of the run printed these status registers, in this order (the emulated chip; SR1 34 = 0x000000-0x3FFFFF locked)
regs() {
  local n="$1" got want; shift
  got="$(grep -o 'status registers [0-9A-F]* [0-9A-F]* [0-9A-F]*' "$out/$n/emu.log" | sed 's/status registers //' | tr '\n' ',')"
  want="$(printf '%s,' "$@")"
  if [ "$got" = "$want" ]; then echo "  ok   status registers $want"; return 0; fi
  echo "  FAIL status registers '$got', wanted '$want'"; return 1
}

# ---- S1, S2, S3: Test install on the 100T ------------------------------------------------------------------------------------
section "S1/S2 Test install on the XC7A100T (1.2.1 flash): PASS, flash unchanged, backup equal, report"
emu s1_test100 34E40226 "$v121" "$W/f100.bin" 64M "$(body a <<'B'
expect-c64 "Test package" 60000
wait 500
png @D@/1_menu_locked.png
key return
expect-c64 "Press Return" 600000
wait 300
png @D@/2_result_pass.png
key return
expect-c64 "Install is open" 20000
wait 300
png @D@/3_menu_open.png
B
)" "$pk/t100.cfw"
r=0
$CK same "$out/s1_test100/flash_before.bin" "$out/s1_test100/flash_after.bin" || r=1
bk="$(ls "$out"/s1_test100/usb/TRXFL*.BIN 2>/dev/null | head -1)"; tx="${bk%.BIN}.TXT"
[ -n "$bk" ] && [ -f "$tx" ] || { echo "  FAIL no backup or report on the stick"; r=1; }
if [ -n "$bk" ]; then
  $CK backup "$out/s1_test100/flash_before.bin" "$bk" || r=1
  $CK report "$tx" --has "FPGA XC7A100T, type 3" --has "flash Winbond W25Q128, 16777216 bytes" --has "installed bitstream part XC7A100T idcode 03631093" \
     --has "installed is Commodore 1.2.1 for the XC7A100T: yes" --has "would write bitstream" --has "would write recovery    380000-" --has "would write record      3BF000-3BF00F" \
     --has "would write application 3C0000-" --has "flash protection: none" --has "read back from the medium and equal to the flash" --has "flash writes refused: 0" --has "result PASS" || r=1
fi
verdict "S1/S2 100T test install" $r

section "S1 the installed bitstream is not Commodore's 1.2.1 (one byte changed): the test says no and still passes"
emu s1_not121 34E40226 "$v121" "$W/f100_mod.bin" 64M "$(body b <<'B'
expect-c64 "Test package" 60000
key return
expect-c64 "Commodore 1.2.1: no" 600000
expect-c64 "Press Return" 600000
wait 300
png @D@/1_result_not121.png
B
)" "$pk/t100.cfw"
r=0; $CK same "$out/s1_not121/flash_before.bin" "$out/s1_not121/flash_after.bin" || r=1
verdict "S1 not 1.2.1" $r

section "S1 the same firmware written without its .bit header (#528): the test says yes too"
emu s1_nohdr 34E40226 "$v121" "$W/f100_nohdr.bin" 64M "$(body b2 <<'B'
expect-c64 "Test package" 60000
key return
expect-c64 "Commodore 1.2.1: yes" 600000
expect-c64 "Press Return" 600000
B
)" "$pk/t100.cfw"
r=0; $CK same "$out/s1_nohdr/flash_before.bin" "$out/s1_nohdr/flash_after.bin" || r=1
verdict "S1 1.2.1 without its header" $r

section "S2 no medium with room (a 64 MiB stick with 50 MiB taken): the test stops with a clear text, nothing written"
FILL=1 emu s2_noroom 34E40226 "$v121" "$W/f100.bin" 64M "$(body c <<'B'
expect-c64 "Test package" 60000
key return
expect-c64 "Retry?" 600000
wait 300
png @D@/1_no_room.png
key n
expect-c64 "FAILED at step 6" 60000
expect-c64 "Press Return" 20000
wait 300
png @D@/2_failed.png
B
)" "$pk/t100.cfw"
r=0; $CK same "$out/s2_noroom/flash_before.bin" "$out/s2_noroom/flash_after.bin" || r=1
ls "$out"/s2_noroom/usb/TRXFL*.BIN > /dev/null 2>&1 && { echo "  FAIL a partial backup file was left on the stick"; r=1; } || echo "  ok   no backup file on the stick"
verdict "S2 no room" $r

section "S3 package check: a damaged package, a package whose manifest names the other part (run on the XC7A50T), a package without a bitstream for the running FPGA"
$CK tamper "$pk/t100.cfw" "$W/t100_flip.cfw" flip > /dev/null
$CK tamper "$pk/t100.cfw" "$W/t100_part50.cfw" part50 > /dev/null
emu s3_damaged 34E40226 "$v121" "$W/f100.bin" 64M "$(body d <<'B'
expect-c64 "This file is damaged" 90000
expect-c64 "bitstream sums wrong" 20000
wait 300
png @D@/1_package_damaged.png
B
)" "$W/t100_flip.cfw"
r=0; $CK same "$out/s3_damaged/flash_before.bin" "$out/s3_damaged/flash_after.bin" || r=1
verdict "S3 damaged package" $r
emu s3_wrongpart 24E40226 "$v121" "$W/f50.bin" 64M "$(body e <<'B'
expect-c64 "This file is damaged" 90000
expect-c64 "wrong FPGA part" 20000
wait 300
png @D@/1_other_part.png
B
)" "$W/t100_part50.cfw"
r=0; $CK same "$out/s3_wrongpart/flash_before.bin" "$out/s3_wrongpart/flash_after.bin" || r=1
verdict "S3 bitstream of the other part" $r

section "S6 a package without a bitstream for the running FPGA writes nothing (100T package on the XC7A50T, 50T package on the XC7A100T)"
emu s6_nobit_on50 24E40226 "$v121" "$W/f50.bin" 64M "$(body f <<'B'
expect-c64 "This file is for another board" 90000
expect-c64 "No bitstream for this FPGA" 20000
wait 300
png @D@/1_no_bitstream.png
B
)" "$pk/t100.cfw"
r=0; $CK same "$out/s6_nobit_on50/flash_before.bin" "$out/s6_nobit_on50/flash_after.bin" || r=1
verdict "S6 no bitstream for the 50T" $r
emu s6_nobit_on100 34E40226 "$v121" "$W/f100.bin" 64M "$(body g <<'B'
expect-c64 "This file is for another board" 90000
expect-c64 "No bitstream for this FPGA" 20000
wait 300
png @D@/1_no_bitstream.png
B
)" "$pk/plain50.cfw"
r=0; $CK same "$out/s6_nobit_on100/flash_before.bin" "$out/s6_nobit_on100/flash_after.bin" || r=1
verdict "S6 no bitstream for the 100T" $r

section "an FPGA type the table does not know (type 4) writes nothing"
emu s6_unknown 44E40226 "$v121" "$W/f100_t4.bin" 64M "$(body h <<'B'
expect-c64 "unknown FPGA" 90000
wait 300
png @D@/1_unknown.png
B
)" "$pk/t100.cfw"
r=0; $CK same "$out/s6_unknown/flash_before.bin" "$out/s6_unknown/flash_after.bin" || r=1
verdict "unknown FPGA type" $r

# ---- S4, S5: Install is locked, then Install on the 100T and on the 50T --------------------------------------------------------
INSTALL_TAIL="key right
key return
$(ik_install 1 0)
expect-c64 \"Installed\" 600000
wait 1500
png @D@/6_done.png"
INSTALL_TAIL_NOEND="key right
key return
$(ik_install 1 0)"
install_body() {   # the test install first (passes), then Install
  cat <<B
expect-c64 "Test package" 60000
wait 1500
key return
expect-c64 "Press Return" 600000
key return
expect-c64 "Install is open" 20000
wait 1500
$INSTALL_TAIL
B
}
section "S5 Test install, then Install writes the 100T regions (S4, Install locked, is the next run)"
emu s5_install100 34E40226 "$v121" "$W/f100.bin" 64M "$(body i <<B
$(install_body)
B
)" "$pk/t100.cfw"
r=0
$CK installed "$out/s5_install100/flash_after.bin" --part 100T --bit "$fix/host100.bit" --app "$fix/host.app" --recovery "$fix/recovery_slot.app" --before "$out/s5_install100/flash_before.bin" || r=1
verdict "S4/S5 install on the 100T" $r
# the locked Install wrote nothing: a run that chooses Install first and then leaves
emu s4_locked_only 34E40226 "$v121" "$W/f100.bin" 64M "$(body j <<'B'
expect-c64 "Test package" 60000
key right
key return
expect-c64 "has not passed" 20000
key return
wait 800
key right
key return
expect-c64 "has not passed" 20000
wait 300
png @D@/1_locked_twice.png
B
)" "$pk/t100.cfw"
r=0; $CK same "$out/s4_locked_only/flash_before.bin" "$out/s4_locked_only/flash_after.bin" || r=1
screen_has s4_locked_only "keeps its own" && { echo "  FAIL the installer went on to Install"; r=1; } || echo "  ok   Install did not start"
verdict "S4 locked" $r

section "S5 test install and Install on the XC7A50T"
emu s5_install50 24E40226 "$v121" "$W/f50.bin" 64M "$(body k <<B
$(install_body)
B
)" "$pk/t50.cfw"
r=0; $CK installed "$out/s5_install50/flash_after.bin" --part 50T --bit "$fix/host50.bit" --app "$fix/host.app" --recovery "$fix/recovery_slot.app" --before "$out/s5_install50/flash_before.bin" || r=1
verdict "S5 install on the 50T" $r

# ---- D6: the package of a release ----------------------------------------------------------------------------------------------
PLAIN_OLD='expect-c64 "About to update" 150000
wait 400
key y
expect-c64 "Update OK" 600000
wait 1500
png @D@/9_done.png'
PLAIN="$(ik_install 1 0)
expect-c64 \"Installed\" 600000
wait 1500
png @D@/9_done.png"
PLAIN_UPDATE="$(ik_go update)
expect-c64 \"Updated\" 600000
wait 1500
png @D@/9_done.png"
WF="$fix/worst"
release() {   # name part caps firmware flash package: the one package with the flat files of a release beside it
  emu "$1" "$3" "$4" "$5" 128M "$(body "$1" <<B
$(ik_folder; ik_power)
expect-c64 "Not copied, for another FPGA:" 60000
$(ik_cores 0 @D@/1_other_part.png; ik_go install @D@/2_summary.png)
expect-c64 "Installed" 900000
wait 1500
png @D@/3_done.png
B
)" "$6" "$fix"/cores/*
  local r=0
  $CK installed "$out/$1/flash_after.bin" --part "$2" --bit "$WF/host$([ "$2" = 50T ] && echo 50 || echo 100).bit" --app "$WF/host.app" --recovery "$WF/recovery_slot.app" --before "$out/$1/flash_before.bin" || r=1
  screen_has "$1" "Test package" && { echo "  FAIL the test menu opened"; r=1; } || echo "  ok   no test menu"
  verdict "D6 release package on the $2 ($1)" $r
}
section "D6 one package without the test menu, both bitstreams, everything at its largest, 53 cores for both parts beside it: installed on the XC7A100T and on the XC7A50T"
release d6_rel100 100T 34E40226 "$v121" "$W/f100.bin" "$pk/rel.cfw"
$CK cores "$out/d6_rel100/usb" "$out/d6_rel100/flash_after.bin" "$fix" --part 100T; verdict "D6 cores, records, backup on the 100T" $?
release d6_rel50 50T 24E40226 "$v121" "$W/f50.bin" "$pk/rel.cfw"
$CK cores "$out/d6_rel50/usb" "$out/d6_rel50/flash_after.bin" "$fix" --part 50T; verdict "D6 cores, records, backup on the 50T" $?
if [ -n "$v110" ]; then                                       # 1.1.0 on the XC7A50T runs the .ue2 (no pre-header), it has no Run Update for a .cfw
  tail -c +37 "$pk/rel.cfw" > "$W/rel.ue2"
  release d6_rel50_110 50T 24E40226 "$v110" "$W/f110.bin" "$W/rel.ue2"
fi

section "D6 the release package over an installed MultiCore, both parts: no machine setup, the settings and the flash drive stay, a backup with its .CFW"
over() {   # name part caps, the flash of the install above
  python3 - "$3" "$W/over_$1.bin" <<'PY'
import sys                                                      # one byte of the installed application's data changed, so the check sees that it was written again
d = bytearray(open(sys.argv[1], "rb").read()); at = 0x3C0000 if sys.argv[2].endswith("100.bin") else 0x220000
d[at + 0x20000] ^= 1
open(sys.argv[2], "wb").write(d)
PY
  emu "$1" "$4" "$v121" "$W/over_$1.bin" 128M "$(body "$1" <<B
$PLAIN_UPDATE
B
)" "$pk/rel.cfw"
  local r=0 n
  $CK installed "$out/$1/flash_after.bin" --part "$2" --bit "$WF/host$([ "$2" = 50T ] && echo 50 || echo 100).bit" --app "$WF/host.app" --recovery "$WF/recovery_slot.app" --before "$out/$1/flash_before.bin" || r=1
  $CK drive "$out/$1/flash_before.bin" "$out/$1/flash_after.bin" --part "$2" || r=1
  n="$(ls "$out/$1/usb"/TRXBK*.CFW 2>/dev/null | wc -l | tr -d ' ')"
  [ "$n" = 1 ] && [ ! -d "$out/$1/usb/cores" ] && [ ! -d "$out/$1/usb/MultiCore" ] && echo "  ok   one TRXBK pair on the stick, no cores folder" || { echo "  FAIL backup .CFW files: $n, or a cores folder was made"; r=1; }
  verdict "D6 update over MultiCore on the $2" $r
}
over d6_over100 100T "$out/d6_rel100/flash_after.bin" 34E40226
over d6_over50 50T "$out/d6_rel50/flash_after.bin" 24E40226

section "D6 the way back, both parts: the restore bundle the installer made, run like any package; the guard's record of the newer MultiCore does not stay"
back() {   # part caps flash-name: from the flash the release package left, the bundle it made
  local part="$1" caps="$2"
  local bundle; bundle="$(ls "$out"/d6_rel$part/usb/MultiCore/cores/TRXBK*.CFW 2>/dev/null | head -1)"
  if [ -n "$bundle" ]; then
    cp "$bundle" "$W/restore$part.cfw"
    emu d6_back$part "$caps" "$v121" "$out/d6_rel$part/flash_after.bin" 128M "$(body back$part <<B
$(_ik_q "Restore your" 1 @D@/0_settings.png; ik_go restore @D@/1_restore.png)
expect-c64 "Restored" 900000
wait 800
png @D@/2_restored.png
B
)" "$W/restore$part.cfw"
    # the release left a guard record (the d6_over checks read it); after the restore the record sector must be erased
    $CK restored "$out/d6_rel$part/flash_before.bin" "$out/d6_back$part/flash_after.bin" --part "${part}T"; verdict "D6 way back on the ${part}T" $?
  else
    echo "FAIL d6_back$part: d6_rel$part left no TRXBK*.CFW"; fails=$((fails + 1))
  fi
}
back 100 34E40226
back 50 24E40226

section "D6 F2 / T406 S1 S7 the release package on a locked flash: asks as on an open one, lifts the protection after the last yes, installs; its restore bundle does the same on the locked chip"
emu d6_prot 34E40226 "$v121" "$W/f100.bin" 128M "$(body dprot <<B
$(ik_folder; ik_power)
$(ik_go install @D@/2_summary.png | mon)
expect-c64 "Installed" 900000
wait 800
monitor flash
png @D@/3_done.png
B
)" "$pk/relprot.cfw"
r=0
$CK installed "$out/d6_prot/flash_after.bin" --part 100T --bit "$WF/host100.bit" --app "$WF/host.app" --recovery "$WF/recovery_slot.app" --before "$out/d6_prot/flash_before.bin" || r=1
regs d6_prot "34 02 00" "00 00 00" || r=1
verdict "D6 / T406 S1 release package, locked flash" $r
bundle="$(ls "$out"/d6_prot/usb/MultiCore/cores/TRXBK*.CFW 2>/dev/null | head -1)"
if [ -n "$bundle" ]; then
  cp "$bundle" "$W/restore_lock.cfw"      # the installer's own code, seam included: it locks the chip again before it restores
  emu t406_s7 34E40226 "$v121" "$out/d6_prot/flash_after.bin" 128M "$(body s7 <<B
$(_ik_q "Restore your" 1; ik_go restore @D@/1_restore.png | mon)
expect-c64 "Restored" 900000
wait 800
monitor flash
png @D@/2_restored.png
B
)" "$W/restore_lock.cfw"
  r=0; $CK restored "$out/d6_prot/flash_before.bin" "$out/t406_s7/flash_after.bin" --part 100T || r=1
  regs t406_s7 "34 02 00" "00 00 00" || r=1
  verdict "T406 S7 restore of the stock firmware on a locked flash" $r
else
  echo "FAIL t406_s7: d6_prot left no TRXBK*.CFW"; fails=$((fails + 1))
fi

# ---- S6: a 50T installs exactly as before ---------------------------------------------------------------------------------------
section "S6 a package of the 50T line installs exactly as before: the flash after the new installer equals the flash after the old one"
emu s6_old50 24E40226 "$v121" "$W/f50.bin" 64M "$(body n <<B
$PLAIN_OLD
B
)" "$pk/old50.cfw"
emu s6_new50 24E40226 "$v121" "$W/f50.bin" 64M "$(body o <<B
$PLAIN
B
)" "$pk/plain50.cfw"
r=0
$CK low "$out/s6_old50/flash_after.bin" "$out/s6_new50/flash_after.bin" || r=1
$CK installed "$out/s6_new50/flash_after.bin" --part 50T --bit "$fix/host50.bit" --app "$fix/host.app" --recovery "$fix/recovery_slot.app" --before "$out/s6_new50/flash_before.bin" || r=1
cmp -s "$out/s6_old50/flash_after.bin" "$out/s6_new50/flash_after.bin" && echo "  ok   the whole 16 MiB flash image is equal, flash drive included" || echo "  note the flash drive differs, as it must (T351: menu.cfg and the settings pointer); the firmware regions are equal"
verdict "S6 50T as before" $r

# ---- review findings F2, F5 (T53 8.3) -----------------------------------------------------------------------------------------
section "F2 / T406 S1 S6 a locked flash (0x000000-0x3FFFFF, and the bitstream's first 256 KB only): Test install passes and says that Install lifts it, Install lifts it and writes"
for v in "prot1 34E40226 f100 3FFFFF 34 100T" "prot1_50 24E40226 f50 3FFFFF 34 50T" "prot2 34E40226 f100 03FFFF 24 100T" "prot2_50 24E40226 f50 03FFFF 24 50T"; do
  set -- $v
  emu "f2_$1" "$2" "$v121" "$W/$3.bin" 64M "$(body t$1 <<B
expect-c64 "Test package" 60000
wait 1500
key return
expect-c64 "Press Return" 600000
wait 300
monitor flash
png @D@/1_test_pass.png
key return
expect-c64 "Install is open" 20000
wait 1500
$INSTALL_TAIL
monitor flash
B
)" "$pk/$1.cfw"
  r=0; bit="$fix/host$([ "$6" = 50T ] && echo 50 || echo 100).bit"
  $CK installed "$out/f2_$1/flash_after.bin" --part "$6" --bit "$bit" --app "$fix/host.app" --recovery "$fix/recovery_slot.app" --before "$out/f2_$1/flash_before.bin" || r=1
  tx="$(ls "$out"/f2_$1/usb/TRXFL*.TXT 2>/dev/null | head -1)"
  if [ -n "$tx" ]; then $CK report "$tx" --has "flash protection: 000000-$4" --has "Install lifts the protection" --has "flash writes refused: 0" --has "result PASS" || r=1; else echo "  FAIL no report on the stick"; r=1; fi
  regs "f2_$1" "$5 02 00" "00 00 00" || r=1
  verdict "F2 $1 locked flash installed" $r
done

section "T406 S6 Test install alone on a locked flash: passes, writes nothing, the registers stay"
emu t406_s6 34E40226 "$v121" "$W/f100.bin" 64M "$(body s6 <<'B'
expect-c64 "Test package" 60000
wait 1500
key return
expect-c64 "Press Return" 600000
wait 300
monitor flash
png @D@/1_test_pass.png
B
)" "$pk/prot1.cfw"
r=0; $CK same "$out/t406_s6/flash_before.bin" "$out/t406_s6/flash_after.bin" || r=1
tx="$(ls "$out"/t406_s6/usb/TRXFL*.TXT 2>/dev/null | head -1)"
if [ -n "$tx" ]; then $CK report "$tx" --has "flash protection: 000000-3FFFFF" --has "Install lifts the protection" --has "flash writes refused: 0" --has "result PASS" || r=1; else echo "  FAIL no report on the stick"; r=1; fi
regs t406_s6 "34 02 00" || r=1
verdict "T406 S6 test install on a locked flash" $r

section "F2 the chip locks between Test install and Install: Install lifts it (prot4); without the checks and the lift the first erase proves it (prot3): nothing written, no 'Flash NOT complete'"
emu f2_prot4 34E40226 "$v121" "$W/f100.bin" 64M "$(body u <<B
$(install_body)
monitor flash
B
)" "$pk/prot4.cfw"
r=0
$CK installed "$out/f2_prot4/flash_after.bin" --part 100T --bit "$fix/host100.bit" --app "$fix/host.app" --recovery "$fix/recovery_slot.app" --before "$out/f2_prot4/flash_before.bin" || r=1
regs f2_prot4 "00 00 00" || r=1
verdict "F2 prot4 locked between Test install and Install, installed" $r
emu f2_prot3 34E40226 "$v121" "$W/f100.bin" 64M "$(body v <<B
expect-c64 "Test package" 60000
wait 1500
key return
expect-c64 "Press Return" 600000
key return
expect-c64 "Install is open" 20000
wait 1500
$INSTALL_TAIL_NOEND
expect-c64 "did not take" 600000
expect-c64 "Your firmware is as it was" 20000
wait 800
monitor flash
png @D@/1_erase_did_not_take.png
B
)" "$pk/prot3.cfw"
r=0; $CK fw "$out/f2_prot3/flash_before.bin" "$out/f2_prot3/flash_after.bin" --part 100T || r=1   # the flash drive may hold the machine setup's files
screen_has f2_prot3 "Flash NOT complete" && { echo "  FAIL 'Flash NOT complete' with nothing written"; r=1; } || echo "  ok   no 'Flash NOT complete'"
regs f2_prot3 "34 02 00" || r=1
verdict "F2 prot3 first erase proves the protection" $r

section "T406 S2 an open chip with QE set: installed without a write to a status register (the unlock would clear QE)"
emu t406_s2 34E40226 "$v121" "$W/f100.bin" 64M "$(body s2 <<B
$(install_body)
monitor flash
B
)" "$pk/prot7.cfw"
r=0
$CK installed "$out/t406_s2/flash_after.bin" --part 100T --bit "$fix/host100.bit" --app "$fix/host.app" --recovery "$fix/recovery_slot.app" --before "$out/t406_s2/flash_before.bin" || r=1
regs t406_s2 "00 02 00" || r=1
verdict "T406 S2 open chip, no register write" $r

section "T406 S3 SRL set and the range on the install: refused before any question, nothing written; the Test install fails at step 2"
emu t406_s3 34E40226 "$v121" "$W/f100.bin" 64M "$(body s3 <<'B'
expect-c64 "The flash is locked until the board" 150000
expect-c64 "has no power. Switch it off and on," 20000
expect-c64 "then start this file again." 20000
wait 500
monitor flash
png @D@/1_locked.png
key return
wait 1000
B
)" "$pk/psrl.cfw"
r=0; $CK same "$out/t406_s3/flash_before.bin" "$out/t406_s3/flash_after.bin" || r=1
regs t406_s3 "34 03 00" || r=1
verdict "T406 S3 SRL refused before any question" $r
emu t406_s3t 34E40226 "$v121" "$W/f100.bin" 64M "$(body s3t <<'B'
expect-c64 "Test package" 60000
wait 1500
key return
expect-c64 "FAILED at step 2" 600000
expect-c64 "Press Return" 20000
wait 300
monitor flash
png @D@/1_test_failed.png
B
)" "$pk/prot5t.cfw"
r=0; $CK same "$out/t406_s3t/flash_before.bin" "$out/t406_s3t/flash_after.bin" || r=1
tx="$(ls "$out"/t406_s3t/usb/TRXFL*.TXT 2>/dev/null | head -1)"
if [ -n "$tx" ]; then $CK report "$tx" --has "flash protection: 000000-3FFFFF" --has "locked until the power is removed" --has "step 2 failed" --has "result FAIL" || r=1; else echo "  FAIL no report on the stick"; r=1; fi
ls "$out"/t406_s3t/usb/TRXFL*.BIN > /dev/null 2>&1 && { echo "  FAIL a backup was made"; r=1; } || echo "  ok   no backup made (the test stopped at step 2)"
regs t406_s3t "34 03 00" || r=1
verdict "T406 S3 test install fails on SRL" $r

section "T406 S4 (negative control) the unlock left out, the reading back kept: 'The protection could not be lifted.', the firmware regions untouched"
emu t406_s4 34E40226 "$v121" "$W/f100.bin" 64M "$(body s4 <<B
$(ik_install 1 0)
expect-c64 "The protection could not be lifted." 600000
wait 500
monitor flash
png @D@/1_not_lifted.png
key return
wait 1000
B
)" "$pk/pskip.cfw"
r=0; $CK fw "$out/t406_s4/flash_before.bin" "$out/t406_s4/flash_after.bin" --part 100T || r=1
screen_has t406_s4 "did not take" && { echo "  FAIL a write was tried"; r=1; } || echo "  ok   no write was tried"
regs t406_s4 "34 02 00" || r=1
verdict "T406 S4 unlock left out is caught" $r

section "T406 S5 going back before the last yes (RUN/STOP on a question, Cancel on the summary) leaves the chip locked and the flash as it was"
emu t406_s5q 34E40226 "$v121" "$W/f100.bin" 64M "$(body s5q <<B
$(ik_folder)
expect-c64 "What starts at power-on?" 300000
wait 500
monitor flash
key runstop
expect-c64 "Nothing was written" 20000
wait 300
monitor flash
B
)" "$pk/plock.cfw"
r=0; $CK same "$out/t406_s5q/flash_before.bin" "$out/t406_s5q/flash_after.bin" || r=1
regs t406_s5q "34 02 00" "34 02 00" || r=1
verdict "T406 S5 back on a question" $r
emu t406_s5c 34E40226 "$v121" "$W/f100.bin" 64M "$(body s5c <<B
$(ik_folder; ik_power)
$(ik_cancel install | mon)
monitor flash
B
)" "$pk/plock.cfw"
r=0; $CK same "$out/t406_s5c/flash_before.bin" "$out/t406_s5c/flash_after.bin" || r=1
regs t406_s5c "34 02 00" "34 02 00" || r=1
verdict "T406 S5 Cancel on the summary" $r

section "F5 a 50T package without recovery program whose bitstream is longer than bit_max is refused; a restore bundle of a stock firmware (longer than bit_max) is not"
emu f5_big 24E40226 "$v121" "$W/f50.bin" 64M "$(body w <<'B'
expect-c64 "This file is damaged" 90000
expect-c64 "blob layout differs" 20000
wait 300
png @D@/1_too_long.png
B
)" "$pk/big50.cfw"
r=0; $CK same "$out/f5_big/flash_before.bin" "$out/f5_big/flash_after.bin" || r=1
verdict "F5 bitstream over bit_max refused" $r
bundle="$(ls "$out"/s6_new50/usb/MultiCore/cores/TRXBK*.CFW 2>/dev/null | head -1)"
if [ -n "$bundle" ]; then
  cp "$bundle" "$W/restore50.cfw"
  emu f5_restore 24E40226 "$v121" "$W/f50.bin" 64M "$(body x <<'B'
expect-c64 "Restore your" 90000
wait 300
png @D@/1_restore_accepted.png
key runstop
expect-c64 "Nothing was written" 20000
B
)" "$W/restore50.cfw"
  r=0; $CK same "$out/f5_restore/flash_before.bin" "$out/f5_restore/flash_after.bin" || r=1
  screen_has f5_restore "This file is damaged" && { echo "  FAIL the stock bundle was refused"; r=1; } || echo "  ok   the restore bundle of the stock firmware passed the package check"
  verdict "F5 restore bundle of a stock firmware accepted" $r
else
  echo "FAIL f5_restore: s6_new50 left no TRXBK*.CFW on its stick"; fails=$((fails + 1))
fi

# ---- negative controls (flash/persistence only) ---------------------------------------------------------------------------------
section "controls: a test install that writes, and a backup that is not the flash, must turn the checks red"
emu c1_mut1 34E40226 "$v121" "$W/f100.bin" 64M "$(body p <<'B'
expect-c64 "Test package" 60000
key return
expect-c64 "Press Return" 600000
B
)" "$pk/mut1.cfw"
if $CK same "$out/c1_mut1/flash_before.bin" "$out/c1_mut1/flash_after.bin" > "$out/c1_mut1/check.txt" 2>&1; then echo "FAIL c1_mut1: the flash comparison passed against a test install that erased a sector"; fails=$((fails + 1)); else echo "PASS c1_mut1: red as it must (the write is seen)"; fi
emu c2_mut2 34E40226 "$v121" "$W/f100.bin" 64M "$(body q <<'B'
expect-c64 "Test package" 60000
key return
expect-c64 "differs from the flash" 600000
wait 300
png @D@/1_mutant_caught.png
key n
expect-c64 "FAILED at step 6" 60000
wait 300
png @D@/2_mutant_fails.png
B
)" "$pk/mut2.cfw"
if [ "$EF" != 0 ] || ls "$out"/c2_mut2/usb/TRXFL*.BIN > /dev/null 2>&1; then echo "FAIL c2_mut2: a backup that differs from the flash was kept"; fails=$((fails + 1)); else echo "PASS c2_mut2: the read-back compare caught it, FAILED at step 6, no file left"; fi

echo; echo "emu_t53_100t: $fails FAIL"
exit "$fails"
