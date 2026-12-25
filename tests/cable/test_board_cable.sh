#!/usr/bin/env bash
# T53 section 8 S8: tools/board_cable.sh against a fake openFPGALoader (no cable, no board): the part is read from the "FPGA", a file of the other part is refused before
# any write command, restore needs the typed confirmation, --dry-run prints and runs nothing.   tests/cable/test_board_cable.sh
set -uo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
CABLE="$ROOT/tools/board_cable.sh"
W="$(mktemp -d "${TMPDIR:-/tmp}/cable.XXXXXX")"; trap 'rm -rf "$W"' EXIT
fails=0
ok() { if [ "$1" = 0 ]; then echo "  ok   $2"; else echo "  FAIL $2"; fails=$((fails + 1)); fi; }

python3 -I - "$ROOT" "$W" <<'PY'
import os, sys
sys.path.insert(0, os.path.join(sys.argv[1], "tools"))
import test_trx_pkg as T
w = sys.argv[2]
for name, idc in (("b50", 0x0362C093), ("b100", 0x03631093)):
    bit = T.bit_file(0x11223344, 500, idcode=idc)
    open(os.path.join(w, name + ".bit"), "wb").write(bit)
    open(os.path.join(w, "flash_" + name + ".bin"), "wb").write(bit + b"\xff" * (0x1000000 - len(bit)))
open(os.path.join(w, "short.bin"), "wb").write(b"\xff" * 1000)
PY
# the fake: --detect prints the chain of $FAKE_ID, a dump copies $FAKE_DUMP, every call is logged
cat > "$W/ofl" <<'F'
#!/bin/sh
echo "$@" >> "$FAKE_LOG"
case "$*" in
  *--detect*) if [ -n "${FAKE_ID:-}" ]; then printf 'index 0:\n\tidcode 0x%s\n\tmanufacturer xilinx\n' "$FAKE_ID"; fi ;;
  *--dump-flash*) for last; do :; done; cp "$FAKE_DUMP" "$last" ;;
esac
exit 0
F
chmod +x "$W/ofl"
export OFL="$W/ofl" FAKE_LOG="$W/log"
: > "$W/log"
writes() { grep -c -e "-f \|--dump-flash\| -m " "$W/log" || true; }

echo "detect: the part comes from the IDCODE (the silicon version in the top nibble is ignored)"
FAKE_ID=362c093 "$CABLE" detect | grep -q "XC7A50T"; ok $? "362c093 is the XC7A50T"
FAKE_ID=1362c093 "$CABLE" detect | grep -q "XC7A50T"; ok $? "1362c093 is the XC7A50T"
FAKE_ID=3631093 "$CABLE" detect | grep -q "XC7A100T"; ok $? "3631093 is the XC7A100T"
FAKE_ID=4ba00477 "$CABLE" detect > /dev/null 2>&1; r=$?; [ "$r" != 0 ]; ok $? "another IDCODE is refused"
FAKE_ID= "$CABLE" detect > /dev/null 2>&1; r=$?; [ "$r" != 0 ]; ok $? "no FPGA found is an error"

echo "load: --fpga-part is not needed for SRAM; a bitstream of the other part is refused before the cable is used"
: > "$W/log"; FAKE_ID=3631093 "$CABLE" load "$W/b100.bit" > /dev/null; ok $? "100T bitstream on the 100T"
grep -q -e "-m $W/b100.bit" "$W/log"; ok $? "openFPGALoader -m was called"
: > "$W/log"; FAKE_ID=3631093 "$CABLE" load "$W/b50.bit" > /dev/null 2>&1; r=$?; [ "$r" != 0 ]; ok $? "50T bitstream on the 100T is refused"
[ "$(writes)" = 0 ]; ok $? "and no load command ran"
: > "$W/log"; FAKE_ID=362c093 "$CABLE" load "$W/b100.bit" > /dev/null 2>&1; r=$?; [ "$r" != 0 ]; ok $? "100T bitstream on the 50T is refused"

echo "backup: --fpga-part from the IDCODE, a new file of 16 MiB, never over an old file"
: > "$W/log"; FAKE_ID=3631093 FAKE_DUMP="$W/flash_b100.bin" "$CABLE" backup "$W/out100.bin" > /dev/null; ok $? "backup on the 100T"
grep -q "xc7a100tfgg484 --dump-flash --file-size 16777216 -o 0" "$W/log"; ok $? "xc7a100tfgg484, 16 MiB from 0"
: > "$W/log"; FAKE_ID=362c093 FAKE_DUMP="$W/flash_b50.bin" "$CABLE" backup "$W/out50.bin" > /dev/null; ok $? "backup on the 50T"
grep -q "xc7a50tfgg484 --dump-flash" "$W/log"; ok $? "xc7a50tfgg484"
FAKE_ID=362c093 FAKE_DUMP="$W/flash_b50.bin" "$CABLE" backup "$W/out50.bin" > /dev/null 2>&1; r=$?; [ "$r" != 0 ]; ok $? "an existing file is not overwritten"
FAKE_ID=362c093 FAKE_DUMP="$W/short.bin" "$CABLE" backup "$W/short_out.bin" > /dev/null 2>&1; r=$?; [ "$r" != 0 ]; ok $? "a dump that is not 16 MiB is called no backup"

echo "restore: the other part's backup is refused, the typed confirmation is needed, the write is --verify"
: > "$W/log"; echo "RESTORE XC7A100T" | FAKE_ID=3631093 "$CABLE" restore "$W/flash_b50.bin" > /dev/null 2>&1; r=$?; [ "$r" != 0 ]; ok $? "a 50T backup on the 100T is refused"
[ "$(writes)" = 0 ]; ok $? "no write command ran"
: > "$W/log"; echo "yes" | FAKE_ID=3631093 "$CABLE" restore "$W/flash_b100.bin" > /dev/null 2>&1; r=$?; [ "$r" != 0 ]; ok $? "a wrong confirmation stops"
[ "$(writes)" = 0 ]; ok $? "no write command ran"
: > "$W/log"; echo "RESTORE XC7A50T" | FAKE_ID=3631093 "$CABLE" restore "$W/flash_b100.bin" > /dev/null 2>&1; r=$?; [ "$r" != 0 ]; ok $? "the confirmation of the other part stops"
: > "$W/log"; echo "RESTORE XC7A100T" | FAKE_ID=3631093 "$CABLE" restore "$W/flash_b100.bin" > /dev/null; ok $? "the right confirmation goes on"
grep -q "xc7a100tfgg484 -f --verify --file-type bin -o 0 $W/flash_b100.bin" "$W/log"; ok $? "write of the whole file at 0 with --verify"
FAKE_ID=3631093 "$CABLE" restore "$W/short.bin" > /dev/null 2>&1 < /dev/null; r=$?; [ "$r" != 0 ]; ok $? "a file that is not 16 MiB is refused"

echo "dry run: the commands are printed and none runs; no cable needed"
: > "$W/log"; "$CABLE" --dry-run --part 100t restore "$W/flash_b100.bin" > "$W/dry.txt"; ok $? "restore --dry-run"
grep -q "^+ .*xc7a100tfgg484 -f --verify" "$W/dry.txt"; ok $? "prints the write command"
[ ! -s "$W/log" ]; ok $? "and ran nothing"
"$CABLE" --dry-run --part 50t restore "$W/flash_b100.bin" > /dev/null 2>&1; r=$?; [ "$r" != 0 ]; ok $? "--dry-run refuses the other part's file too"
"$CABLE" --dry-run backup "$W/x.bin" > /dev/null 2>&1; r=$?; [ "$r" != 0 ]; ok $? "--dry-run without --part has no part to use"
"$CABLE" --part 100t detect > /dev/null 2>&1; r=$?; [ "$r" != 0 ]; ok $? "--part without --dry-run is refused"
echo "test_board_cable: $fails FAIL"; exit "$fails"
