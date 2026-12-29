#!/usr/bin/env bash
# T351: the installer packages tests/updater/emu_t351.sh, emu_t265_record.sh, emu_t135.sh and play_installer.sh read. Runs inside the build image (u64-build-env, make_update.sh --native).
#
#   tests/updater/mk_t351_pkgs.sh <pkg: a CI package of a host (c64_basic.bit, c64_basic_100t.bit, hostapp.app, recovery_slot.app)> <fix: dir of mk_t265_fixture.py> <out dir>
#
#   rel        the package of a release, as people get it (no --emu-test: ue2emu's C64U has the board's flash chip): the installer of the pictures and of play_installer.sh
#   emu        the same as an --emu-test build (it says when it asks the ESP32 for a reboot)
#   fail       emu with TRX_FLASH_FAIL=1: the application cannot be written; failmut also flips a bit of the old firmware's copy in the RAM (TRX_RAM_MUTANT=1)
#   norec      emu with TRX_FLASH_FAIL=2: the recovery program cannot be written
#   r_full r_cut1 r_cut2 r_cut3 r_mut1..r_mut4   emu_t265_record.sh, from the fixture
#   tester     a package whose application is not the host
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; ROOT="$(cd "$HERE/../.." && pwd)"
pkg="$(cd "$1" && pwd)"; fix="$(cd "$2" && pwd)"; mkdir -p "$3"; out="$(cd "$3" && pwd)"
ID="${T351_ID:-0.4.0}"
W="$(mktemp -d)"; trap 'rm -rf "$W"' EXIT
one() {  # name, make_update.sh arguments
  local n="$1"; shift
  "$ROOT/tools/make_update.sh" --native --id "$ID" --bit-commit aaaa1111 --app-commit bbbb2222 --out "$W/$n" "$@" > "$W/$n.log" 2>&1 || { echo "mk_t351_pkgs: $n failed" >&2; tail -40 "$W/$n.log" >&2; exit 1; }
  cp "$W/$n"/trx64-*/*.cfw "$out/$n.cfw"; cp "$W/$n"/trx64-*/*.ue2 "$out/$n.ue2"
  echo "$n $(wc -c < "$out/$n.ue2") bytes"
}
REAL=(--recovery "$pkg/recovery_slot.app" --bitstream2 "$pkg/c64_basic_100t.bit" "$pkg/c64_basic.bit" "$pkg/hostapp.app")
FIX=(--emu-test --recovery "$fix/recovery_slot.app" "$fix/host.bit" "$fix/host.app")
one rel "${REAL[@]}"
cp "$ROOT/vendor/gideon/target/u64ii/riscv/update_trx/result/update.elf" "$out/rel.elf"
[ -z "${T351_ONLY_REL:-}" ] || exit 0
one emu --emu-test "${REAL[@]}"
TRX_FLASH_FAIL=1 one fail --emu-test "${REAL[@]}"
TRX_FLASH_FAIL=1 TRX_RAM_MUTANT=1 one failmut --emu-test "${REAL[@]}"
TRX_FLASH_FAIL=2 one norec --emu-test "${REAL[@]}"
one r_full "${FIX[@]}"
for c in 1 2 3; do TRX_GUARD_CUT=$c one r_cut$c "${FIX[@]}"; done
for m in 1 2; do TRX_GUARD_MUTANT=$m one r_mut$m "${FIX[@]}"; done
for m in 3 4; do TRX_GUARD_MUTANT=$m TRX_GUARD_CUT=3 one r_mut$m "${FIX[@]}"; done
python3 - "$fix/host.app" "$W/tester.app" <<'PY'
import sys
d = open(sys.argv[1], "rb").read()
open(sys.argv[2], "wb").write(d.replace(b"TRXHSTAMP:", b"NOTAHOST::"))
PY
one tester --emu-test "$fix/host.bit" "$W/tester.app"
