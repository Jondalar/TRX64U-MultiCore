#!/usr/bin/env bash
# T366 S5 in ue2emu: "Load config..." in a running core starts the core completely new. The whole way with the real host application and a real core application:
#   host menu -> core (config none) -> F1 "Load config..." -> the core leaves (IPROG WBSTAR 0, the request in the hand-over page) -> the host starts the same .cor with the
#   config, without its menu -> the core reads its settings from the config.
# Not part of CI: the emulator lives in ../u64-emulator (UE2EMU_DIR), macOS only.
#   tests/hostapp/emu_t366.sh <hostapp_emu.elf> <core.cor> <core.elf> <the core's ue2emu.toml> <downs from the first row of F1 to "Load config..."> <out dir>
set -uo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
U="${UE2EMU_DIR:-$ROOT/../u64-emulator}"; BIN="$U/target/release/ue2emu"
abs() { echo "$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"; }
host="$(abs "${1:?hostapp_emu.elf}")"; cor="$(abs "${2:?core.cor}")"; elf="$(abs "${3:?core.elf}")"; prof="$(abs "${4:?ue2emu.toml}")"; downs="${5:?downs}"; out="${6:?out dir}"
id="$(basename "$cor" .cor)"
mkdir -p "$out"; out="$(cd "$out" && pwd)"; cd "$out" || exit 2
rm -rf cors profiles stick usbwork-*; mkdir -p cors profiles "stick/cores/$id/roms" "stick/cores/$id/configs"
cp "$cor" cors/; cp "$cor" stick/cores/; cp "$elf" profiles/coreapp.elf
{ echo 'symbols = "coreapp.elf"'; cat "$prof"; } > "profiles/$id.toml"
head -c 524288 /dev/zero > "stick/cores/$id/roms/kick31.rom"      # a stand-in (no ROM is in the repository)
printf '[%s Settings]\nVolume=40%%\n' "${T366_SECTION:-Amiga 1200}" > "stick/cores/$id/configs/Two.cfg"
emu() {   # name, flash, seconds
  cp "$2" "$1-flash.bin"; rm -rf "usbwork-$1"
  nice -n 15 timeout 900 "$BIN" run --board c64u --caps 24E40226 --trx-io=on --icap --cor-dir cors --core-dir profiles --firmware "$host" --roms "$U/firmware/1541ultimate/roms" \
    --flash "$1-flash.bin" --usb-dir stick --usb-dir-work "usbwork-$1" --headless --speed max --script "$1.ctl" --max-seconds "$3" > "$1.log" 2>&1
}
fails=0
check() { local n="$1"; shift; if "$@"; then echo "PASS $n"; else echo "FAIL $n"; fails=$((fails + 1)); fi; }
# the core goes into the menu (as emu_t135_direct.sh's prep)
printf 'wait 15000\nkey runstop\nwait 1500\nkey space\nwait 800\nkey f3\nwait 1500\nkey down\nwait 500\nkey down\nwait 500\nkey return\nwait 2000\nkey down\nwait 500\nkey return\nwait 2000\nkey down\nwait 300\nkey down\nwait 500\nkey a\nwait 12000\nquit\n' > prep.ctl
emu prep "${T366_FLASH:-$U/run/flash.bin}" 200
python3 -I "$ROOT/tests/hostapp/bootmenu.py" show prep-flash.bin | grep -q "$id.cor" || { echo "FAIL prep: the core is not in the menu ($out/prep.log)"; exit 1; }
{
  printf 'expect-console "read and deleted" 200000\nwait 9000\nrocker up\nwait 2500\npng menu.png\n'
  for ((i = 0; i < downs; i++)); do printf 'key down\nwait 250\n'; done
  printf 'wait 500\npng row.png\nkey return\nwait 2500\npng list.png\nkey return\nwait 60000\npng after.png\nquit\n'
} > run.ctl
emu run prep-flash.bin 500
check "the core left with the request, not with the menu's"   grep -aq 'returning to the host: ICAP IPROG, WBSTAR 0, this core starts again' run.log
check "the host took the request and the config"             grep -aqE 'a core asks to be started again: .*'"$id"'\.cor, config "Two"' run.log
check "the host did not build its menu a second time"        bash -c "[ \$(grep -ac 'phase Building the menu' run.log) -le 1 ]"
check "the core started twice"                               bash -c "[ \$(grep -acE 'start file .* read and deleted' run.log) = 2 ]"
check "the first start had no config, the second has it"     bash -c "grep -aE 'start file .* read and deleted' run.log | head -1 | grep -q 'config \"\"' && grep -aE 'start file .* read and deleted' run.log | tail -1 | grep -q 'config \"Two\"'"
echo "emu_t366: $fails FAIL"; exit "$fails"
