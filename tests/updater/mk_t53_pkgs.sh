#!/usr/bin/env bash
# T53: the packages tests/updater/emu_t53_100t.sh reads, all --emu-test builds of the updater in this tree. Runs inside the build image (u64-build-env, make_update.sh --native).
#
#   tests/updater/mk_t53_pkgs.sh <fix: dir of mk_t53_fixture.py> <out dir>
#
# rel.cfw is the package of a release (D6): both bitstreams, no test menu, every part at its largest. old50.cfw, the 50T package of the code before T53, is not made here.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"; ROOT="$(cd "$HERE/../.." && pwd)"
fix="$(cd "$1" && pwd)"; mkdir -p "$2"; out="$(cd "$2" && pwd)"
W="$(mktemp -d)"; trap 'rm -rf "$W"' EXIT
one() {  # name, make_update.sh arguments; TOOLS = another tools directory
  local n="$1"; shift
  "${TOOLS:-$ROOT/tools}/make_update.sh" --native --emu-test --id t53-test --bit-commit aaaa1111 --app-commit bbbb2222 --out "$W/$n" "$@" > "$W/$n.log" 2>&1 \
    || { echo "mk_t53_pkgs: $n failed" >&2; tail -30 "$W/$n.log" >&2; exit 1; }
  cp "$W/$n"/trx64-t53-test-EMUTEST/*.cfw "$out/$n.cfw"
  echo "$n $(wc -c < "$out/$n.cfw") bytes"
}
R=(--recovery "$fix/recovery_slot.app")
RB=(--recovery "$fix/worst/recovery_slot.app" --bitstream2 "$fix/worst/host100.bit" "$fix/worst/host50.bit" "$fix/worst/host.app")
one rel "${RB[@]}"
cp "$ROOT/vendor/gideon/target/u64ii/riscv/update_trx/result/update.elf" "$out/rel.elf"
TRX_PROT_SEAM=1 one relprot "${RB[@]}"
one plain50 "${R[@]}" "$fix/host50.bit" "$fix/host.app"
one t100 "${R[@]}" --test-menu "$fix/host100.bit" "$fix/host.app"
one t50 "${R[@]}" --test-menu "$fix/host50.bit" "$fix/host.app"
for m in 1 2; do TRX_RO_MUTANT=$m one mut$m "${R[@]}" --test-menu "$fix/host100.bit" "$fix/host.app"; done
for s in 1 2 3 4 7; do TRX_PROT_SEAM=$s one prot$s "${R[@]}" --test-menu "$fix/host100.bit" "$fix/host.app"; done
TRX_PROT_SEAM=5 one prot5t "${R[@]}" --test-menu "$fix/host100.bit" "$fix/host.app"
for s in 1 2; do TRX_PROT_SEAM=$s one prot${s}_50 "${R[@]}" --test-menu "$fix/host50.bit" "$fix/host.app"; done
for v in "plock 1" "psrl 5" "pskip 6"; do set -- $v; TRX_PROT_SEAM=$2 one $1 "${R[@]}" "$fix/host100.bit" "$fix/host.app"; done   # T406, no test menu
# F5: a package the packer refuses, made with a copy of the packer that takes the whole slot
mkdir "$W/f5"; cp -r "$ROOT/tools" "$W/f5/tools"; ln -s "$ROOT/vendor" "$ROOT/coreapp" "$W/f5/"
sed -i 's/if flags & FLAG_RESTORE else pm\["bit_max"\]/if flags \& FLAG_RESTORE else pm["bit_slot"]/' "$W/f5/tools/trx_pkg.py"
TOOLS="$W/f5/tools" one big50 "$fix/big50.bit" "$fix/host.app"
