#!/usr/bin/env bash
# T135 D8/D9 and T132: the TRX64 updater (vendor/gideon update_trx.cc, built with --emu-test) run in ue2emu from Commodore's own firmware 1.1.0,
# the way a person starts it: file browser, USB0 or SD, Run Update. The emulator's SPI flash is a model with erase and program, the media are
# FAT images; what the updater left is read back from the flash image and the media images (emu_check.py), the screens are written as pictures.
# Not part of CI: the emulator is macOS only (../u64-emulator = UE2EMU_DIR) and so is hdiutil, which opens the media images.
#
#   tests/updater/emu_t135.sh --update <emu-test .ue2 of a MultiCore host package> --bit <its bitstream> --app <its application>
#        --cores "a.cor,b.cor,c.cor" --cores-src <dir holding them> --vendor <Commodore/Gideon .ue2> --out <dir>
#        [--tester-update <emu-test .ue2 of a package whose application is not the host>]
#        [--cor-pack <tools/cor_pack.py with origin/flash_id (branch t137-updater)>]
#
# --update is copied next to the cores; give two cores (the navigation counts them), whose names sort before the update file's; the file names of the cores are the ones the package's release bundle has. Every scenario starts from a
# fresh flash (the vendor firmware: tests/updater/make_flash.py) and fresh media. The pages are T351's (installer_keys.sh); its own scenarios are in emu_t351.sh.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
source "$HERE/installer_keys.sh"
U="${UE2EMU_DIR:-$HERE/../../../u64-emulator}"
BIN="$U/target/release/ue2emu"
upd="" bit="" app="" cores="" csrc="" vendor="" out="" tester="" corpack="$HERE/../../tools/cor_pack.py"
while [[ $# -gt 0 ]]; do
  case "$1" in
    --update) upd="$2"; shift 2 ;; --bit) bit="$2"; shift 2 ;; --app) app="$2"; shift 2 ;; --cores) cores="$2"; shift 2 ;;
    --cores-src) csrc="$2"; shift 2 ;; --vendor) vendor="$2"; shift 2 ;; --out) out="$2"; shift 2 ;;
    --tester-update) tester="$2"; shift 2 ;; --cor-pack) corpack="$2"; shift 2 ;;
    *) echo "emu_t135: unknown argument $1" >&2; exit 2 ;;
  esac
done
[[ -x "$BIN" && -f "$upd" && -f "$bit" && -f "$app" && -f "$vendor" && -n "$out" && -n "$cores" && -d "$csrc" ]] || { echo "emu_t135: missing argument or emulator at $BIN" >&2; exit 2; }
mkdir -p "$out"; out="$(cd "$out" && pwd)"
W="$(mktemp -d "${TMPDIR:-/tmp}/emu_t135.XXXXXX")"; trap 'rm -rf "$W"' EXIT
UPD_NAME="$(basename "$upd")"
python3 -I "$HERE/make_flash.py" vendor "$vendor" "$W/flash_vendor.bin" > "$out/flash_vendor.txt"
python3 -I "$HERE/make_flash.py" ours "$bit" "$app" "$W/flash_ours.bin" > "$out/flash_ours.txt"
fails=0

# a directory as a medium image: the emulator imports it as a stick and builds an MBR + FAT32 image in its work directory
mkimg() {   # name, dir -> $W/<name>.img
  mkdir -p "$W/mk_$1"
  "$BIN" run --board c64u --caps 24E40226 --headless --speed max --firmware "$vendor" --roms "$U/firmware/1541ultimate/roms" --c64-roms \
     --flash "$W/mk_$1/flash.bin" --usb-dir "$2" --usb-dir-work "$W/mk_$1/work" --script <(printf 'wait 1000\nquit\n') > /dev/null 2>&1
  cp "$W"/mk_$1/work/*/image-1.img "$W/$1.img"
}
dir_with() {   # name, files... -> directory $W/d_<name>
  mkdir -p "$W/d_$1"; local n="$1"; shift
  for f in "$@"; do cp "$f" "$W/d_$n/"; done
}
corefiles=(); IFS=',' read -r -a _c <<< "$cores"; for c in "${_c[@]}"; do corefiles+=("$csrc/$c"); done
dir_with empty
dir_with all "$upd" "${corefiles[@]}"
dir_with alone "$upd"
mkimg sd_empty "$W/d_empty"
mkimg sd_all "$W/d_all"

# navigation: Commodore's menu button, Disk file browser, root entry n (SD, Flash, Temp, USB0), file number m, Run Update
nav() {   # root downs, file downs
  printf 'wait 20000\nbutton\nwait 2000\nkey return\nwait 2500\n'
  for ((i = 0; i < $1; i++)); do echo "key down"; done
  printf 'wait 500\nkey return\nwait 3000\nkey return\nwait 2500\n'
  for ((i = 0; i < $2; i++)); do echo "key down"; done
  printf 'wait 500\nkey return\nwait 3000\nkey return\n'
}

run() {   # name, flash, script(stdin), emulator args...
  local name="$1" flash="$2"; shift 2
  local d="$out/$name"; rm -rf "$d"; mkdir -p "$d"
  cat > "$W/$name.ctl"
  cp "$flash" "$d/flash_before.bin"; cp "$flash" "$d/flash.bin"
  sed -e "s|@OUT@|$d|g" "$W/$name.ctl" > "$d/run.ctl"
  ( cd "$U" && nice -n 15 "$BIN" run --board c64u --caps 24E40226 --headless --speed max --firmware "$vendor" --roms "$U/firmware/1541ultimate/roms" \
      --c64-roms --flash "$d/flash.bin" --script "$d/run.ctl" --max-seconds 280 "$@" ) > "$d/emu.log" 2>&1 || { echo "emu_t135: $name: the emulator exited non-zero, see $d/emu.log" >&2; fails=$((fails + 1)); }
  cp "$d/flash.bin" "$d/flash_after.bin"; rm -f "$d/flash.bin"
}
check() {   # name, emu_check.py args
  local name="$1"; shift
  echo "== $name"
  if python3 -I "$HERE/emu_check.py" "$out/$name" "$@" --cor-pack "$corpack" | tee "$out/$name/check.txt"; then :; else fails=$((fails + 1)); fi
}
stick() {   # dir name -> a fresh copy of $W/d_<name> (the emulator writes the guest's changes back to the directory it shares)
  rm -rf "$W/st_$2"; cp -R "$W/d_$1" "$W/st_$2"; printf '%s' "$W/st_$2"
}
usbimg() { ls "$out/$1"/usbwork/*/image-1.img | head -1; }
corelist() { printf '%s' "$cores"; }

# S10 + D8a: both media; the medium with the update file (the stick) is selected, the SD card is chosen
cp "$W/sd_empty.img" "$W/s1_sd.img"
run s1_install "$W/flash_vendor.bin" --usb-dir "$(stick all s1_install)" --usb-dir-work "$out/s1_install/usbwork" --sd "$W/s1_sd.img" < <(nav 3 2
  ik_medium -1 @OUT@/01_medium.png; ik_settings; ik_power; ik_cores; ik_go install @OUT@/02_summary.png
  cat <<'EOF'
expect-c64 "Copying the cores" 300000
png @OUT@/03_copy.png
expect-c64 "Writing the flash" 300000
png @OUT@/04_flash.png
expect-c64 "Installed" 300000
wait 400
png @OUT@/05_result.png
quit
EOF
)
check s1_install installed --bit "$bit" --app "$app" --medium "$W/s1_sd.img" --medium "$(usbimg s1_install)" --cores-src "$csrc" --cores "$(corelist)"

# S11: RUN/STOP on the first question; nothing is written, the updater asks the ESP32 for a reboot (Commodore's own start-up is the menu)
cp "$W/sd_empty.img" "$W/s2_sd.img"
run s2_no_first "$W/flash_vendor.bin" --usb-dir "$(stick all s2_no_first)" --usb-dir-work "$out/s2_no_first/usbwork" --sd "$W/s2_sd.img" < <(nav 3 2; cat <<'EOF'
expect-c64 "Where to install?" 150000
wait 500
key runstop
expect-c64 "Back to the menu" 20000
expect-c64 "CMD_MACHINE_REBOOT" 20000
wait 400
png @OUT@/01_cancel_menu.png
quit
EOF
)
check s2_no_first unchanged
# what the ESP32's reboot brings: the flash is the old firmware, so its menu (a second emulator boot on the flash the run left)
run s2_after_reboot "$out/s2_no_first/flash_after.bin" < <(printf 'wait 20000\nbutton\nwait 3000\npng @OUT@/01_menu_after_cancel.png\nquit\n')

# S11: RETURN on the summary: Cancel is selected
cp "$W/sd_empty.img" "$W/s3_sd.img"
run s3_cancel "$W/flash_vendor.bin" --usb-dir "$(stick all s3_cancel)" --usb-dir-work "$out/s3_cancel/usbwork" --sd "$W/s3_sd.img" < <(nav 3 2; ik_medium; ik_settings; ik_power; ik_cores; ik_cancel install; echo quit)
check s3_cancel unchanged

# a stick and no SD card: the medium is not asked
run s5_usb_only "$W/flash_vendor.bin" --usb-dir "$(stick all s5_usb_only)" --usb-dir-work "$out/s5_usb_only/usbwork" < <(nav 3 2; ik_install 1 1; printf 'expect-c64 "Installed" 400000\nwait 400\npng @OUT@/01_result.png\nquit\n')
check s5_usb_only installed --bit "$bit" --app "$app" --medium "$(usbimg s5_usb_only)" --cores-src "$csrc" --cores "$(corelist)"

# T132 bug 2: the SD card and no stick - the update file, the cores and the backup all on the SD card
cp "$W/sd_all.img" "$W/s6_sd.img"
run s6_sd_only "$W/flash_vendor.bin" --sd "$W/s6_sd.img" < <(nav 0 2; ik_install 1 1; printf 'expect-c64 "Installed" 400000\nwait 400\npng @OUT@/01_result.png\nquit\n')
check s6_sd_only installed --bit "$bit" --app "$app" --medium "$W/s6_sd.img" --cores-src "$csrc" --cores "$(corelist)"

# the update file alone on the stick: no firmware files beside it (that question is not asked), the backup is the only entry
run s8_alone "$W/flash_vendor.bin" --usb-dir "$(stick alone s8_alone)" --usb-dir-work "$out/s8_alone/usbwork" < <(nav 3 0; ik_install 1 0; printf 'expect-c64 "Installed" 400000\nquit\n')
check s8_alone installed --bit "$bit" --app "$app" --medium "$(usbimg s8_alone)" --cores-src "$csrc" --cores ""

# our own firmware installed (the bitstream carries our stamp): the summary, a backup, no cores folder, no boot.cfg
run s9_ours_installed "$W/flash_ours.bin" --usb-dir "$(stick all s9_ours_installed)" --usb-dir-work "$out/s9_ours_installed/usbwork" < <(nav 3 2; ik_go update @OUT@/01_summary.png; printf 'expect-c64 "Updated" 400000\nwait 400\npng @OUT@/02_result.png\nquit\n')
check s9_ours_installed written --bit "$bit" --app "$app"
check s9_ours_installed noboot --medium "$(usbimg s9_ours_installed)"
run s10_ours_cancel "$W/flash_ours.bin" --usb-dir "$(stick all s10_ours_cancel)" --usb-dir-work "$out/s10_ours_cancel/usbwork" < <(nav 3 2; ik_cancel update; echo quit)
check s10_ours_cancel unchanged

# a package whose application is not the host (the tester package): over the vendor firmware it has only the summary as well
if [[ -n "$tester" ]]; then
  dir_with tester "$tester"
  run s11_tester_package "$W/flash_vendor.bin" --usb-dir "$(stick tester s11_tester_package)" --usb-dir-work "$out/s11_tester_package/usbwork" < <(nav 3 0; ik_cancel update; echo quit)
  check s11_tester_package unchanged
fi

# ---- T240: the boot menu takes every core found (T351 S9: up to 256), the bundle scan keeps every file, every .cor gets its folder -------------------
# Dummy files (a .cor here is any file the updater copies; its menu name is the file name). The names sort before the update file's, so the
# update file is the last in the file browser: its file number is the number of files beside it.
GEN="$W/t240gen"; mkdir -p "$GEN"
python3 -I - "$GEN" <<'PY'
import os, sys
d = sys.argv[1]
def mk(name):
    open(os.path.join(d, name), "wb").write(("T240 %s " % name).encode().ljust(2048, b"."))
for i in range(1, 34): mk("dummy%02d.cor" % i)
for i in range(1, 5): mk("app%d.u2a" % i)
for i in range(1, 4): mk("commodore_x%d.cfw" % i)
PY
t240_dir() {   # name, cor count, cfw count -> $W/d_<name> with the update file, the .cor files, 4 .u2a and the .cfw files
  local n="$1" nc="$2" nf="$3"; mkdir -p "$W/d_$n"; cp "$upd" "$W/d_$n/"
  for ((i = 1; i <= nc; i++)); do cp "$GEN/$(printf 'dummy%02d.cor' $i)" "$W/d_$n/"; done
  for i in 1 2 3 4; do cp "$GEN/app$i.u2a" "$W/d_$n/"; done
  for ((i = 1; i <= nf; i++)); do cp "$GEN/commodore_x$i.cfw" "$W/d_$n/"; done
}
t240_run() {   # name, cor count, cfw count: the stick alone, no SD card; the install runs to the end
  local n="$1" nc="$2" nf="$3"
  t240_dir "$n" "$nc" "$nf"
  run "$n" "$W/flash_vendor.bin" --usb-dir "$(stick "$n" "$n")" --usb-dir-work "$out/$n/usbwork" < <(nav 3 $((nc + 4 + nf)); ik_install 1 1; printf 'expect-c64 "Installed" 500000\nwait 400\nc64screen\npng @OUT@/02_result.png\nquit\n')
}

# S1 + S3: 20 .cor and 4 .u2a. The SD card already holds cores/dummy01/roms/keep.bin: the install goes onto it, the file must stay.
mkdir -p "$W/d_sd_keep/cores/dummy01/roms"; printf 'T240-KEEP' > "$W/d_sd_keep/cores/dummy01/roms/keep.bin"
mkimg sd_keep "$W/d_sd_keep"
cp "$W/sd_keep.img" "$W/s13_sd.img"
t240_dir s13_t240_20 20 0
run s13_t240_20 "$W/flash_vendor.bin" --usb-dir "$(stick s13_t240_20 s13_t240_20)" --usb-dir-work "$out/s13_t240_20/usbwork" --sd "$W/s13_sd.img" < <(nav 3 24; ik_medium -1; ik_settings; ik_power; ik_cores; ik_go install; printf 'expect-c64 "Installed" 500000\nwait 400\nc64screen\npng @OUT@/02_result.png\nquit\n')
check s13_t240_20 t240 --medium "$W/s13_sd.img" --medium "$(usbimg s13_t240_20)" --src "$GEN" --n-cor 20 --n-app 4 --expect-lines 21 --folders yes \
  --keep "dummy01/roms/keep.bin=T240-KEEP"

# S2: the same, and three firmware files of another vendor in the folder: 20 + 4 + 3 = 27 files, every core still found (the .cfw files are menu entries too)
t240_run s14_t240_cfw 20 3
check s14_t240_cfw t240 --medium "$(usbimg s14_t240_cfw)" --src "$GEN" --n-cor 20 --n-app 4 --n-cfw 3 --expect-lines 24 --folders yes

# T351 S9: 33 .cor, more than the 32 the menu held before: all of them and the backup are in the menu, nothing is left out
t240_run s15_t240_33 33 0
check s15_t240_33 t240 --medium "$(usbimg s15_t240_33)" --src "$GEN" --n-cor 33 --n-app 4 --expect-lines 34 --folders yes

# T358 D13: the updater marks the update occasion where the settings pointer says host.cfg lies. The flash is our own firmware with a host.cfg (Wizard=none) and, where
# the scenario says so, /trx/settings.ptr written with tests/updater/fatwrite.py; the card or stick carries /trx/host.cfg. Each scenario names the file that must
# say Wizard=update afterwards and the ones that must stay as they were. The native unit is tests/coreapp/test_setloc_mark.cc.
t358_flash() {   # name wizard(none|skip) [pointer text] -> $W/flash_<name>.bin
  local f="$W/flash_$1.bin"; cp "$W/flash_ours.bin" "$f"
  [[ "$2" == none ]] && python3 -I "$HERE/fatwrite.py" section "$f" trx/host.cfg Setup Wizard=none > /dev/null
  if [[ -n "${3:-}" ]]; then printf '%s\n' "$3" | python3 -I "$HERE/t358_ptr.py" seal > "$W/ptr_$1.txt"; python3 -I "$HERE/fatwrite.py" put "$f" trx/settings.ptr "$W/ptr_$1.txt" > /dev/null; fi
}
t358_dir() {   # name wizard(none|skip) files... -> $W/d_<name> with the files and, for none, /trx/host.cfg
  local n="$1" w="$2"; shift 2; dir_with "$n" "$@"
  [[ "$w" == none ]] && { mkdir -p "$W/d_$n/trx"; printf '[Setup]\nWizard=none\n\n' > "$W/d_$n/trx/host.cfg"; }
  return 0
}
t358_run() {   # name flash-file medium [extra emulator args...]; medium = a stick directory name (a copy is shared as the stick) or img:<raw image> (the stick itself, its serial number is the one in the pointer);
               # the script comes on stdin after the navigation. The updater waits for a settings medium that is not there (setloc's limit), so the end text is waited for: T358_END
  local name="$1" flash="$2" st="$3"; shift 3
  local usbarg
  if [[ "$st" == img:* ]]; then usbarg=(--usb "${st#img:}"); else usbarg=(--usb-dir "$(stick "$st" "$name")" --usb-dir-work "$out/$name/usbwork"); fi
  run "$name" "$flash" "${usbarg[@]}" "$@" < <(nav 3 2; ik_go update; cat <<EOT
expect-c64 "Updated" 300000
expect-c64 "${T358_END:-The next start shows what is new}" 120000
wait 600
c64screen
png @OUT@/01_result.png
quit
EOT
)
}
# 1: no pointer: the flash drive's host.cfg, as before T358
t358_flash t358_noptr none
t358_dir t358_noptr skip "$upd"
t358_run t358_noptr "$W/flash_t358_noptr.bin" t358_noptr
check t358_noptr t358 --flash-wizard update --medium "$(usbimg t358_noptr)" --medium-wizard absent --log-has "The next start shows what is new"
# 2: settings on the SD card, found by its serial number: the card's host.cfg is marked, the flash drive's own (older) copy is not. Both media are raw images with serial numbers of
# their own (media made from directories get theirs from the clock, two of them in one moment share one and the updater rightly calls the card ambiguous).
t358_dir t358_sd skip "$upd"
mkimg t358_sd_stick "$W/d_t358_sd"; python3 -I "$HERE/t358_ptr.py" setserial "$W/t358_sd_stick.img" 5C5C0001
mkdir -p "$W/d_t358_sd_card/trx"; printf '[Setup]\nWizard=none\n\n' > "$W/d_t358_sd_card/trx/host.cfg"
mkimg t358_sd_card "$W/d_t358_sd_card"; cp "$W/t358_sd_card.img" "$W/t358_sd.img"; python3 -I "$HERE/t358_ptr.py" setserial "$W/t358_sd.img" 5C5C0002
t358_flash t358_sd none "$(python3 -I "$HERE/t358_ptr.py" pointer sd multicore 5C5C0002)"
t358_run t358_sd "$W/flash_t358_sd.bin" "img:$W/t358_sd_stick.img" --sd "$W/t358_sd.img"
check t358_sd t358 --flash-wizard none --medium "$W/t358_sd.img" --medium-wizard update --log-has "The next start shows what is new"
# 3: settings on the stick (the one the update file is on), the flash drive holds only the pointer: the stick's host.cfg is marked, the flash drive gets none.
# The stick is a raw image (the emulator gives a stick built from a directory a new serial number at every start, the pointer must name the one in the run).
t358_dir t358_usb none "$upd"
mkimg t358_usb_probe "$W/d_t358_usb"; cp "$W/t358_usb_probe.img" "$W/t358_usb_stick.img"
usbser="$(python3 -I "$HERE/t358_ptr.py" serial "$W/t358_usb_stick.img")"
t358_flash t358_usb skip "$(python3 -I "$HERE/t358_ptr.py" pointer usb multicore "$usbser")"
t358_run t358_usb "$W/flash_t358_usb.bin" "img:$W/t358_usb_stick.img"
check t358_usb t358 --flash-wizard absent --medium "$W/t358_usb_stick.img" --medium-wizard update --log-has "The next start shows what is new"
# 4: the medium is missing (a pointer to a card that is not in the machine): nothing is written anywhere, the update tour is lost and the screen says so
t358_flash t358_missing none "$(python3 -I "$HERE/t358_ptr.py" pointer sd multicore 5A5A5A5A)"
t358_dir t358_missing skip "$upd"
T358_END="The card with the settings is gone" t358_run t358_missing "$W/flash_t358_missing.bin" t358_missing
check t358_missing t358 --flash-wizard none --medium "$(usbimg t358_missing)" --medium-wizard absent --log-has "The card with the settings is gone"
# 5: (#504, D15, D16) the settings on a card of three partitions, in the last one, two folders deep (TRX64/MultiCore): the pointer holds that partition's serial number and the folder; the
# updater finds the volume "SD/Part2" and marks the host.cfg there. The stick with the update file is another medium (a raw image of its own).
t358_dir t358_part skip "$upd"
mkimg t358_part_stick "$W/d_t358_part"; python3 -I "$HERE/t358_ptr.py" setserial "$W/t358_part_stick.img" 5C5C0011
mkdir -p "$W/d_t358_part_card/TRX64/MultiCore/trx"; printf '[Setup]\nWizard=none\n\n' > "$W/d_t358_part_card/TRX64/MultiCore/trx/host.cfg"
mkimg t358_part_card1 "$W/d_t358_part_card"
python3 -I "$HERE/../hostapp/t358_media.py" multipart "$W/t358_part_card1.img" "$W/t358_part_card.img" junk linux "fat:5C5C0012"
t358_flash t358_part none "$(python3 -I "$HERE/t358_ptr.py" pointer sd multicore 5C5C0012 /TRX64/MultiCore)"
t358_run t358_part "$W/flash_t358_part.bin" "img:$W/t358_part_stick.img" --sd "$W/t358_part_card.img"
check t358_part t358 --flash-wizard none --medium "$W/t358_part_card.img" --medium-cfg TRX64/MultiCore/trx/host.cfg --medium-wizard update --log-has "The next start shows what is new"

echo "emu_t135: $fails scenario(s) failed"
exit $((fails ? 1 : 0))
