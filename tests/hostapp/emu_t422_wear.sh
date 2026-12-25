#!/usr/bin/env bash
# T422: how many flash erases does a large-core switch cost, and is /Flash/trx/hostrecovery.app written at one? Runs the real host application (hostapp_emu.elf) in ue2emu
# on ONE persistent flash image, one emulator run per step, and counts every erase / page program the chip executes per 4 KiB sector (t422_wear.py).
#
#   tests/hostapp/emu_t422_wear.sh --emu <ue2emu with the T422 counter> --elf hostapp_emu.elf --kit <ue2emu kit> --a <A.cor> --b <B.cor> --elf-core <coreapp.elf>
#                                  --diag-profile <diag.toml dir> --app <hostapp.app> --out <dir> [--app-flash]
#
# The emulator needs two things the stock ue2emu lacks (clone of u64-emulator, patch kept in tests/hostapp/t422_ue2emu.patch):
#   UE2_FLASH_LOG=<file>   appends "E|P addr size" for every executed erase / page program of the SPI flash
#   UE2_GUARD_FLASH=1      writes the boot ROM's guard blocks (0xFF60: started from the flash, no CRC to compare) after every load of the host application, so that
#                          guard_capture() sees GS_FLASH and provision_task() runs the REAL guard_provision (without the blocks start = "something else" and it returns at once)
# Steps (each: a fresh host start from the flash, a host that starts from the flash is what the boot ROM does after a core's IPROG back to the host):
#   boot1 boot2   first start of an installed host (slots and recovery copy are made), plain restart
#   startA1 startA2 startB startA3   large core A, A again, B, A (B->A); cores are on a USB stick, "Core program" as --app-flash says
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; ROOT="$(cd "$HERE/../.." && pwd)"
emu="" elf="" kit="" ca="" cb="" celf="" prof="" out="" app="" appflash=0
while [ $# -gt 0 ]; do case "$1" in
  --emu) emu="$2"; shift 2;; --elf) elf="$2"; shift 2;; --kit) kit="$2"; shift 2;; --a) ca="$2"; shift 2;; --b) cb="$2"; shift 2;;
  --elf-core) celf="$2"; shift 2;; --diag-profile) prof="$2"; shift 2;; --out) out="$2"; shift 2;; --app) app="$2"; shift 2;; --app-flash) appflash=1; shift;;
  *) echo "unknown $1" >&2; exit 2;; esac; done
mkdir -p "$out"; out="$(cd "$out" && pwd -P)"
fl="$out/flash.bin"; cp "$kit/flash.bin" "$fl"
python3 -I "$ROOT/tests/updater/fatwrite.py" section "$fl" trx/host.cfg Setup Wizard=none >/dev/null || exit 1
[ "$appflash" = 1 ] && { python3 -I "$ROOT/tests/updater/fatwrite.py" section "$fl" trx/host.cfg Start "Core program=Flash" >/dev/null || exit 1; }
# the host application of the image goes into the flash where the boot ROM finds it (FW_APP_ADDR 0x220000, the .app is the boot ROM's record): without it
# fw_flash_app_crc fails and guard_provision stops before it writes anything
python3 -I - "$fl" "$app" <<'PY' || exit 1
import sys
raw = bytearray(open(sys.argv[1], "rb").read()); a = open(sys.argv[2], "rb").read()
assert len(a) < 0x1E0000 and raw[0x220000:0x220000 + len(a)] == b"\xff" * len(a)
raw[0x220000:0x220000 + len(a)] = a
open(sys.argv[1], "wb").write(raw)
PY
mkdir -p "$out/cors" "$out/profiles" "$out/stick/cores/a" "$out/stick/cores/b"
cp "$ca" "$out/cors/a.cor"; cp "$cb" "$out/cors/b.cor"; cp "$ca" "$out/stick/cores/a.cor"; cp "$cb" "$out/stick/cores/b.cor"
# a vendor firmware (.cfw) in the shape of Gideon's file (tests/hostapp/mkconvtest.py vendor_image; a Commodore .cfw always writes its application to the flash, legacy.cc app_sd)
python3 -I - "$ROOT" "$out/stick/cores" <<'PY' || exit 1
import os, sys
root, d = sys.argv[1], sys.argv[2]
sys.path.insert(0, os.path.join(root, "tools")); sys.path.insert(0, os.path.join(root, "tests", "hostapp"))
import test_cor_pack as TC, mkconvtest as M
GID = b"u64_mk2_artix;UserID=0XFFFFFFFF;Version=2024.1"
rec = bytearray(M.app_record(1950000, 5)); at = len(rec) - 80000; rec[at:at + 28] = b"Software version:   1.2.1\n  "
open(d + "/v.cfw", "wb").write(M.vendor_image(TC.full_bit(frames=520000, axss=None, name=GID), bytes(rec), True))
PY
cp "$celf" "$out/profiles/coreapp.elf"; cp "$prof"/*.toml "$out/profiles/"
run() {   # run NAME CTLTEXT
  local n=$1; printf '%b' "$2" > "$out/$n.ctl"; rm -f "$out/$n.flog"
  ( cd "$out" && UE2_FLASH_LOG="$out/$n.flog" UE2_GUARD_FLASH=1 nice -n 15 timeout 300 "$emu" run --board c64u --caps 24E40226 --trx-io=on --icap --cor-dir cors \
      --core-dir profiles --firmware "$elf" --roms "$kit/roms" --flash "$fl" --usb-dir stick --usb-dir-work "usbwork-$n" --headless --speed max \
      --script "$out/$n.ctl" --max-seconds 280 > "$out/$n.log" 2>&1 ); echo "$n rc=$?"
  touch "$out/$n.flog"; cp "$fl" "$out/after-$n.bin"
  python3 -I "$HERE/t422_wear.py" wear "$fl" "$out/$n.flog" > "$out/$n.wear.txt"; python3 -I "$HERE/t422_wear.py" files "$fl" > "$out/$n.files.txt"
  head -1 "$out/$n.wear.txt"; grep -a "guard:" "$out/$n.log" | head -4
}
boot="wait 25000\nquit\n"
start() {   # start CORE-POSITION (downs in cores: (.., a/, b/, a.cor, b.cor) 3 = a.cor, 4 = b.cor)
  printf 'wait 15000\nkey space\nwait 800\nkey f3\nwait 1500\nkey down\nwait 500\nkey down\nwait 500\nkey return\nwait 2000\nkey down\nwait 500\nkey return\nwait 2000\n'
  for ((i = 0; i < $1; i++)); do printf 'key down\nwait 500\n'; done
  printf 'png %s/pre-start.png\nkey s\nwait 40000\n' "$out"; [ -n "${2:-}" ] && printf "$2" "$out"; printf 'quit\n'
}
for st in ${STEPS:-boot1 boot2 startA1 boot3 startA2 startB boot4 startA3}; do
  case "$st" in
    startV*) run "$st" "$(start 5 'wait 3000\npng %s/v-ask.png\nkey return\nwait 60000\n')";;
    upd*) python3 -I - "$fl" <<'PY'    # a host update: the application in the flash is another one (one data byte differs: the CRC-32 and so the stamp no longer match)
import sys
raw = bytearray(open(sys.argv[1], "rb").read()); raw[0x220000 + 0x2000] ^= 0x01
open(sys.argv[1], "wb").write(raw)
PY
      run "$st" "$boot";;
    boot*) run "$st" "$boot";;
    startA*) run "$st" "$(start 3)";; startB*) run "$st" "$(start 4)";;
  esac
done
