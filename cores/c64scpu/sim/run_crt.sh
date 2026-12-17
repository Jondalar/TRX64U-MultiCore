#!/bin/sh
# T310 D6 (T182 S12): a cartridge behind the 65816 - the machine bench of S3, S4 and S5 of docs/specs/T310-scpu-cartridge-mount-run.md.
# The whole machine with the SuperCPU map under Verilator and the cartridge path of the board: cart_slot_c64u in the core, cart_fill_c64u and the cartridge's DDR2
# in tb_c64scpu.v. Per case tools/gen_c64scpu_crt.py writes a .crt of our own and a synthetic SuperCPU ROM that leaves its boot map and hands over with a JML into a
# KERNAL page in bank 1 as the CMD ROM does with JML $00FCE2 (its cold path, $D20C = 0, with JML $001400, fires the same restart and is not in this bench; no read of
# $FFFC: the page starts a "CBM80" cartridge; an Ultimax cartridge's own vector comes only from scpu_mem.v's restart at the hand-over, T310 Part 8); tools/c64_cart_sim.cc starts that .crt with the application's own c64cart library (coreapp/cores/c64_cart.cc, c64_cart_run) against a
# recording model and hands the bench what reached the machine: CART_TYPE, ROM_SEL, the descriptor, the image at DDR2 0x01000000 (cores/c64scpu/sim/check_crt.py judges).
# Cases (each prints one PASS or FAIL line):
#   normal16k_20  S3: Normal 16K (code in ROML, data in ROMH, CBM80), the speed switch at 20 MHz: the bytes the program read from ROML and ROMH, its RAM loop at 20 MHz
#   normal16k_1   S3: the same with the switch at 1 MHz: the same bytes, the RAM loop at 1 MHz
#   magicdesk_20  S4: Magic Desk, 128 banks, at 20 MHz: every $DE00 write switches the bank the next ROML read shows; $80 switches the cartridge off (the SRAM under it)
#   magicdesk_1   S4: the same at 1 MHz
#   easyflash_20  S5: EasyFlash, 64 banks, Ultimax at reset, at 20 MHz: the 65816 takes the reset vector of ROMH, runs a trampoline from the cartridge RAM ($DF00)
#                 and a routine from the SRAM, both switch every bank with $DE00 and read ROML and ROMH; $DE02 to 16K and off
#   easyflash_1   S5: the same at 1 MHz
# Run from the repository root in trx64-sim-env:   sh cores/c64scpu/sim/run_crt.sh [case ...]     (default: all six)
# C64SCPU_CRT_BUILD (the machine), C64SCPU_CRT_WORK the run directory.
set -u
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
bm=${C64SCPU_CRT_BUILD:-$here/build_crt}
if [ ! -x "$bm/obj/tb_c64scpu" ]; then
  mkdir -p "$bm"
  ( flock 9; [ -x "$bm/obj/tb_c64scpu" ] || C64SCPU_SIM_DEFS="SID_REDIP NO_TURBO NO_REU TRX_SIM_ROMS" sh "$here/build_machine.sh" "$bm" ) 9>"$bm.lock" || exit 1
fi
work=${C64SCPU_CRT_WORK:-$here/crt_run}
rm -rf "$work"; mkdir -p "$work"
c++ -std=gnu++11 -w -o "$work/c64_cart_sim" "$root/tools/c64_cart_sim.cc" "$root/coreapp/cores/c64_cart.cc" \
  -I"$root/tests/coreapp" -I"$root/coreapp/src" -I"$root/coreapp/cores" -I"$root/app/loaders" || { echo "FAIL run_crt: tools/c64_cart_sim.cc does not build"; exit 1; }
rc=0
for cs in ${*:-normal16k_20 normal16k_1 magicdesk_20 magicdesk_1 easyflash_20 easyflash_1}; do
  img=${cs%_*}; mhz=${cs##*_}
  case "$img:$mhz" in
    normal16k:20) ms=12 ;; normal16k:1) ms=50 ;;
    magicdesk:20) ms=12 ;; magicdesk:1) ms=25 ;;
    easyflash:20) ms=15 ;; easyflash:1) ms=30 ;;
    *) echo "FAIL $cs: no such case"; rc=1; continue ;;
  esac
  sw=0; [ "$mhz" = 20 ] && sw=1
  d="$work/$cs"; mkdir -p "$d"; cp -a "$bm/run/." "$d/"
  dexp=$(python3 "$root/tools/gen_c64scpu_crt.py" "$img" "$d") || { echo "FAIL $cs: generator"; rc=1; continue; }
  "$work/c64_cart_sim" "$d/case.crt" "$d/mem" > "$d/cart.log" 2>&1 || { sed "s/^/$cs: /" "$d/cart.log"; echo "FAIL $cs: the c64cart library did not start the image"; rc=1; continue; }
  grep '^cart|' "$d/cart.log" | sed "s/^/$cs: lib /"
  (cd "$d" && "$bm/obj/tb_c64scpu" +MS="$ms" +SCPUSW="$sw" "$dexp") > "$d/log" 2>&1
  n=$(echo "$dexp" | tr ',' '\n' | grep -c ':')
  python3 "$here/check_crt.py" "$cs" "$d/log" "$d/expect.json" "$mhz" "$n" || rc=1
done
[ $rc = 0 ] && echo "PASS run_crt" || echo "FAIL run_crt"
exit $rc
