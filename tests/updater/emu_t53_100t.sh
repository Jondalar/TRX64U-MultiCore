#!/usr/bin/env bash
# T53 section 8 (P1): the test installer and the region table of vendor/gideon update_trx.cc (an --emu-test build) run in ue2emu from Commodore's own firmware, the way a person starts it: file browser,
# USB0, Run Update. The 100T runs under 1.2.1 (--caps 34E40226, FPGA type 3, the flash as Commodore's 1.2.1 leaves it), the 50T under 1.1.0 as the T265 test does. What the updater left is read back from
# the flash image and the stick directory (emu_t53_check.py); the screens are written as pictures. Every scenario starts from a flash that the firmware has booted once (it formats the flash drive on
# its first boot, so "before" is the image after that boot, not the image the script made).
# Not part of CI: the emulator is macOS only (UE2EMU_DIR, default ../u64-emulator).
#
#   tests/updater/emu_t53_100t.sh --vendor121 <c64u_v1.2.1.ue2> --fix <dir of tests/updater/mk_t53_fixture.py> --out <dir> --pkgs <dir>
#       the packages (.cfw, emu-test builds made by tools/make_update.sh --emu-test with the fixture's files and --recovery recovery_slot.app) in --pkgs by these names:
#         t100.cfw      --test-menu, the 100T bitstream            t50.cfw    --test-menu, the 50T bitstream
#         both.cfw      --test-menu, the 50T bitstream and --bitstream2 the 100T one
#         plain50.cfw   the 50T bitstream, no test menu (this code) old50.cfw  the same built by the code before T53
#         mut1.cfw mut2.cfw   t100 built with TRX_RO_MUTANT=1 / 2 (negative controls)
#         prot1.cfw prot2.cfw prot3.cfw prot4.cfw  t100 built with TRX_PROT_SEAM=1..4 (the updater sets a volatile flash protection itself, F2); prot2_50.cfw the 50T package with seam 2
#         big50.cfw     --emu-test, no test menu, no recovery, a 50T bitstream of 0x1FF000 bytes: between bit_max (0x1E0000) and the slot (0x220000); made with the packer's limit lifted (F5)
#       --cores <dir>  (optional, S9) with core50.cor and core100.cor, large cores for each part (tools/cor_pack.py --fpga): beside the package on the stick, the XC7A100T installer
#                      copies core100.cor and says why it does not copy core50.cor
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
U="${UE2EMU_DIR:-$HERE/../../../u64-emulator}"
BIN="$U/target/release/ue2emu"
v121="" fix="" out="" pk="" cores=""
while [[ $# -gt 0 ]]; do
  case "$1" in
    --vendor121) v121="$2"; shift 2 ;; --fix) fix="$2"; shift 2 ;; --out) out="$2"; shift 2 ;; --pkgs) pk="$2"; shift 2 ;; --cores) cores="$2"; shift 2 ;;
    *) echo "emu_t53_100t: unknown argument $1" >&2; exit 2 ;;
  esac
done
[[ -x "$BIN" && -f "$v121" && -f "$fix/host100.bit" && -d "$pk" && -n "$out" ]] || { echo "emu_t53_100t: missing argument or emulator at $BIN" >&2; exit 2; }
mkdir -p "$out"; out="$(cd "$out" && pwd)"; pk="$(cd "$pk" && pwd)"
W="$(mktemp -d "${TMPDIR:-/tmp}/emu_t53.XXXXXX")"; trap 'rm -rf "$W"' EXIT
CK="python3 -I $HERE/emu_t53_check.py"
fails=0

python3 -I "$HERE/make_flash.py" vendor100 "$v121" "$W/f100_raw.bin" > /dev/null
python3 -I "$HERE/make_flash.py" vendor "$v121" "$W/f50_raw.bin" > /dev/null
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
    [ ! -f "$body" ] || sed "s|@D@|$d|g" "$body"; echo quit; } > "$d/run.ctl"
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
prep f50 24E40226 "$v121" "$W/f50_raw.bin"
prep f100_t4 44E40226 "$v121" "$W/f100_raw.bin"

res() {  # name, what: the checks of the run just made; prints PASS/FAIL per scenario
  :
}
section() { echo; echo "== $*"; }
EF=0
verdict() { if [ "$2" = 0 ] && [ "$EF" = 0 ]; then echo "PASS $1"; else echo "FAIL $1"; fails=$((fails + 1)); fi; EF=0; }
body() { cat > "$W/body_$1.ctl"; echo "$W/body_$1.ctl"; }
screen_has() { grep -q "$2" "$out/$1/emu.log"; }   # the last C64 screen dump of the run holds the text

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
expect-c64 "Package damaged" 90000
wait 300
png @D@/1_package_damaged.png
key return
expect-c64 "bitstream sums wrong" 20000
wait 300
png @D@/2_reason.png
B
)" "$W/t100_flip.cfw"
r=0; $CK same "$out/s3_damaged/flash_before.bin" "$out/s3_damaged/flash_after.bin" || r=1
verdict "S3 damaged package" $r
emu s3_wrongpart 24E40226 "$v121" "$W/f50.bin" 64M "$(body e <<'B'
expect-c64 "Package damaged" 90000
wait 300
key return
expect-c64 "wrong FPGA part" 20000
wait 300
png @D@/1_other_part.png
B
)" "$W/t100_part50.cfw"
r=0; $CK same "$out/s3_wrongpart/flash_before.bin" "$out/s3_wrongpart/flash_after.bin" || r=1
verdict "S3 bitstream of the other part" $r

section "S6 a package without a bitstream for the running FPGA writes nothing (100T package on the XC7A50T, 50T package on the XC7A100T)"
emu s6_nobit_on50 24E40226 "$v121" "$W/f50.bin" 64M "$(body f <<'B'
expect-c64 "No bitstream for this FPGA" 90000
wait 300
png @D@/1_no_bitstream_popup.png
key return
expect-c64 "no bitstream for" 20000
wait 300
png @D@/2_no_bitstream.png
B
)" "$pk/t100.cfw"
r=0; $CK same "$out/s6_nobit_on50/flash_before.bin" "$out/s6_nobit_on50/flash_after.bin" || r=1
verdict "S6 no bitstream for the 50T" $r
emu s6_nobit_on100 34E40226 "$v121" "$W/f100.bin" 64M "$(body g <<'B'
expect-c64 "No bitstream for this FPGA" 90000
wait 300
png @D@/1_no_bitstream_popup.png
key return
expect-c64 "no bitstream for" 20000
wait 300
png @D@/2_no_bitstream.png
B
)" "$pk/plain50.cfw"
r=0; $CK same "$out/s6_nobit_on100/flash_before.bin" "$out/s6_nobit_on100/flash_after.bin" || r=1
verdict "S6 no bitstream for the 100T" $r

section "an FPGA type the table does not know (type 4) writes nothing"
emu s6_unknown 44E40226 "$v121" "$W/f100_t4.bin" 64M "$(body h <<'B'
expect-c64 "Unknown FPGA type" 90000
wait 300
png @D@/1_unknown.png
B
)" "$pk/t100.cfw"
r=0; $CK same "$out/s6_unknown/flash_before.bin" "$out/s6_unknown/flash_after.bin" || r=1
verdict "unknown FPGA type" $r

# ---- S4, S5: Install is locked, then Install on the 100T and on the 50T --------------------------------------------------------
INSTALL_TAIL='key right
key return
expect-c64 "leaving the warranty" 150000
wait 300
png @D@/5_warranty.png
key y
expect-c64 "really want" 20000
wait 400
key y
expect-c64 "Update OK" 600000
wait 1500
png @D@/6_done.png'
INSTALL_TAIL_NOWARN='key right
key return
expect-c64 "leaving the warranty" 150000
key y
expect-c64 "really want" 20000
wait 400
key y'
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
screen_has s4_locked_only "leaving the warranty" && { echo "  FAIL the installer went on to Install"; r=1; } || echo "  ok   Install did not start"
verdict "S4 locked" $r

section "S5 test install and Install on the XC7A50T, and a package with both bitstreams on each part"
emu s5_install50 24E40226 "$v121" "$W/f50.bin" 64M "$(body k <<B
$(install_body)
B
)" "$pk/t50.cfw"
r=0; $CK installed "$out/s5_install50/flash_after.bin" --part 50T --bit "$fix/host50.bit" --app "$fix/host.app" --recovery "$fix/recovery_slot.app" --before "$out/s5_install50/flash_before.bin" || r=1
verdict "S5 install on the 50T" $r
emu s5_both_on100 34E40226 "$v121" "$W/f100.bin" 64M "$(body l <<B
$(install_body)
B
)" "$pk/both.cfw"
r=0; $CK installed "$out/s5_both_on100/flash_after.bin" --part 100T --bit "$fix/host100.bit" --app "$fix/host.app" --recovery "$fix/recovery_slot.app" --before "$out/s5_both_on100/flash_before.bin" || r=1
verdict "S5 both-part package on the 100T writes the 100T bitstream" $r
emu s5_both_on50 24E40226 "$v121" "$W/f50.bin" 64M "$(body m <<B
$(install_body)
B
)" "$pk/both.cfw"
r=0; $CK installed "$out/s5_both_on50/flash_after.bin" --part 50T --bit "$fix/host50.bit" --app "$fix/host.app" --recovery "$fix/recovery_slot.app" --before "$out/s5_both_on50/flash_before.bin" || r=1
verdict "S5 both-part package on the 50T writes the 50T bitstream" $r

# ---- S6: a 50T installs exactly as before ---------------------------------------------------------------------------------------
section "S6 a package of the 50T line installs exactly as before: the flash after the new installer equals the flash after the old one"
PLAIN='expect-c64 "leaving the warranty" 150000
wait 400
key y
expect-c64 "really want" 20000
wait 400
key y
expect-c64 "Update OK" 400000
wait 1500
png @D@/1_done.png'
emu s6_old50 24E40226 "$v121" "$W/f50.bin" 64M "$(body n <<B
$PLAIN
B
)" "$pk/old50.cfw"
emu s6_new50 24E40226 "$v121" "$W/f50.bin" 64M "$(body o <<B
$PLAIN
B
)" "$pk/plain50.cfw"
r=0
$CK low "$out/s6_old50/flash_after.bin" "$out/s6_new50/flash_after.bin" || r=1
$CK installed "$out/s6_new50/flash_after.bin" --part 50T --bit "$fix/host50.bit" --app "$fix/host.app" --recovery "$fix/recovery_slot.app" --before "$out/s6_new50/flash_before.bin" || r=1
cmp -s "$out/s6_old50/flash_after.bin" "$out/s6_new50/flash_after.bin" && echo "  ok   the whole 16 MiB flash image is equal, flash drive included" || echo "  note the flash drive differs (see the low-region check above)"
verdict "S6 50T as before" $r

# ---- review findings F1, F2, F5 (T53 8.3) -----------------------------------------------------------------------------------------
section "F1 a package with the XC7A100T bitstream and no test menu flag is refused on the 100T: Nothing written"
$CK tamper "$pk/t100.cfw" "$W/t100_noflag.cfw" noflag > /dev/null
emu f1_nomenu 34E40226 "$v121" "$W/f100.bin" 64M "$(body s <<'B'
expect-c64 "No test menu in this package" 90000
wait 300
png @D@/1_no_test_menu_popup.png
key return
expect-c64 "test menu. Nothing written" 20000
wait 300
png @D@/2_no_test_menu.png
B
)" "$W/t100_noflag.cfw"
r=0; $CK same "$out/f1_nomenu/flash_before.bin" "$out/f1_nomenu/flash_after.bin" || r=1
screen_has f1_nomenu "Checking the package" && { echo "  FAIL the package check started"; r=1; } || echo "  ok   refused before the package check"
verdict "F1 100T package without test menu" $r

section "F2 a write protected flash: Test install fails at step 2 with the range, nothing written (whole 0x000000-0x3FFFFF, and the bitstream's first 256 KB only)"
for v in "prot1 34E40226 f100 3FFFFF" "prot2 34E40226 f100 03FFFF" "prot2_50 24E40226 f50 03FFFF"; do
  set -- $v
  emu "f2_$1" "$2" "$v121" "$W/$3.bin" 64M "$(body t$1 <<'B'
expect-c64 "Test package" 60000
key return
expect-c64 "FAILED at step 2" 600000
expect-c64 "Press Return" 20000
wait 300
png @D@/1_protected.png
B
)" "$pk/$1.cfw"
  r=0; $CK same "$out/f2_$1/flash_before.bin" "$out/f2_$1/flash_after.bin" || r=1
  tx="$(ls "$out"/f2_$1/usb/TRXFL*.TXT 2>/dev/null | head -1)"
  if [ -n "$tx" ]; then $CK report "$tx" --has "flash protection: 000000-$4" --has "lies in the protected range" --has "step 2 failed" --has "result FAIL" || r=1; else echo "  FAIL no report on the stick"; r=1; fi
  ls "$out"/f2_$1/usb/TRXFL*.BIN > /dev/null 2>&1 && { echo "  FAIL a backup was made on a protected flash"; r=1; } || echo "  ok   no backup made (the test stopped at step 2)"
  verdict "F2 $1 test install refuses" $r
done

section "F2 the chip locks between Test install and Install: Install repeats the check (prot4), and without that check the first erase proves it (prot3): nothing written, no 'Do NOT switch off'"
emu f2_prot4 34E40226 "$v121" "$W/f100.bin" 64M "$(body u <<B
expect-c64 "Test package" 60000
wait 1500
key return
expect-c64 "Press Return" 600000
key return
expect-c64 "Install is open" 20000
wait 1500
key right
key return
expect-c64 "write protected" 60000
wait 300
png @D@/1_install_protected.png
key return
wait 1500
png @D@/2_after.png
B
)" "$pk/prot4.cfw"
r=0; $CK same "$out/f2_prot4/flash_before.bin" "$out/f2_prot4/flash_after.bin" || r=1
screen_has f2_prot4 "leaving the warranty" && { echo "  FAIL the installer went on to the questions"; r=1; } || echo "  ok   no question was asked"
verdict "F2 prot4 Install repeats the check" $r
emu f2_prot3 34E40226 "$v121" "$W/f100.bin" 64M "$(body v <<B
expect-c64 "Test package" 60000
wait 1500
key return
expect-c64 "Press Return" 600000
key return
expect-c64 "Install is open" 20000
wait 1500
$INSTALL_TAIL_NOWARN
expect-c64 "did not take" 600000
expect-c64 "firmware in the flash is unchanged" 20000
wait 800
png @D@/1_erase_did_not_take.png
B
)" "$pk/prot3.cfw"
r=0; $CK fw "$out/f2_prot3/flash_before.bin" "$out/f2_prot3/flash_after.bin" --part 100T || r=1   # the flash drive may hold the machine setup's files
screen_has f2_prot3 "Do NOT switch off" && { echo "  FAIL 'Do NOT switch off' with nothing written"; r=1; } || echo "  ok   no 'Do NOT switch off'"
verdict "F2 prot3 first erase proves the protection" $r

section "F5 a 50T package without recovery program whose bitstream is longer than bit_max is refused; a restore bundle of a stock firmware (longer than bit_max) is not"
emu f5_big 24E40226 "$v121" "$W/f50.bin" 64M "$(body w <<'B'
expect-c64 "Package damaged" 90000
wait 300
key return
expect-c64 "blob layout differs" 20000
wait 300
png @D@/1_too_long.png
B
)" "$pk/big50.cfw"
r=0; $CK same "$out/f5_big/flash_before.bin" "$out/f5_big/flash_after.bin" || r=1
verdict "F5 bitstream over bit_max refused" $r
bundle="$(ls "$out"/s6_new50/usb/cores/TRXBK*.CFW "$out"/s6_new50/usb/TRXBK*.CFW 2>/dev/null | head -1)"
if [ -n "$bundle" ]; then
  cp "$bundle" "$W/restore50.cfw"
  emu f5_restore 24E40226 "$v121" "$W/f50.bin" 64M "$(body x <<'B'
expect-c64 "About to restore" 90000
wait 300
png @D@/1_restore_accepted.png
key n
expect-c64 "Nothing written" 20000
B
)" "$W/restore50.cfw"
  r=0; $CK same "$out/f5_restore/flash_before.bin" "$out/f5_restore/flash_after.bin" || r=1
  screen_has f5_restore "Package BAD" && { echo "  FAIL the stock bundle was refused"; r=1; } || echo "  ok   the restore bundle of the stock firmware passed the package check"
  verdict "F5 restore bundle of a stock firmware accepted" $r
else
  echo "FAIL f5_restore: s6_new50 left no TRXBK*.CFW on its stick (cores/ or the root)"; fails=$((fails + 1))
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

if [ -n "$cores" ]; then
section "S9 a .cor of the other part beside the update file is not copied, one for this FPGA is"
mkdir -p "$W/s9" && cp "$cores/core50.cor" "$W/s9/zzcore50.cor"; cp "$cores/core100.cor" "$W/s9/zzcore100.cor"   # sorted behind the package: the cursor is on it
emu s9_cores100 34E40226 "$v121" "$W/f100.bin" 64M "$(body r <<B
expect-c64 "Test package" 60000
wait 1500
key return
expect-c64 "Press Return" 600000
key return
expect-c64 "Install is open" 20000
wait 1500
key right
key return
expect-c64 "leaving the warranty" 150000
key y
expect-c64 "really want" 20000
wait 400
key y
expect-c64 "Update OK" 600000
expect-c64 "for another FPGA not copied" 20000
wait 1500
png @D@/1_done_other_part_not_copied.png
B
)" "$pk/t100.cfw" "$W/s9/zzcore50.cor" "$W/s9/zzcore100.cor"
r=0
ls "$out"/s9_cores100/usb/cores/zzcore100.cor > /dev/null 2>&1 && echo "  ok   zzcore100.cor was copied to cores/" || { echo "  FAIL zzcore100.cor was not copied"; r=1; }
ls "$out"/s9_cores100/usb/cores/zzcore50.cor > /dev/null 2>&1 && { echo "  FAIL zzcore50.cor was copied"; r=1; } || echo "  ok   zzcore50.cor was not copied"
$CK installed "$out/s9_cores100/flash_after.bin" --part 100T --bit "$fix/host100.bit" --app "$fix/host.app" --recovery "$fix/recovery_slot.app" --before "$out/s9_cores100/flash_before.bin" || r=1
verdict "S9 cores of the two parts" $r
fi

echo; echo "emu_t53_100t: $fails FAIL"
exit "$fails"
