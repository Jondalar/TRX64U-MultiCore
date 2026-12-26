#!/usr/bin/env bash
# T53 8.4 P2 (S7, S6 host part): the flash regions of the 50T and the 100T (flashregion.h) and the writers over them (test_flashregion.cc). With the argument `--before <git rev>` the same
# test is built against the flash layer of that revision (macros with the 50T constants) and the SHA-256 of the whole 50T flash must be the same line: the 50T result is byte-identical.
#   tests/hostapp/run_flashregion.sh [scratch dir]          (run.sh may call it with its own)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
source "$ROOT/tests/hostgen.sh"
H="$ROOT/host/app/lib"; HB="$ROOT/coreapp/src"
HS="$ROOT/host-app/software"
BEFORE=""
if [ "${1:-}" = "--before" ]; then BEFORE="$2"; shift 2; fi
T="${1:-}"
if [ -z "$T" ]; then T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT; fi
mkdir -p "$T"
if [ ! -f "$HS/io/flash/flash.h" ]; then
  echo "SKIPPED test_flashregion: vendor/gideon/software is missing (tools/gideon_sources.sh)"
  exit 0
fi
[ -f "$T/sha256.o" ] || cc -c -w -I"$H" -I"$HB" -o "$T/sha256.o" "$HB/sha256.c"
INC=(-I"$H" -I"$HB" -I"$HS/io/flash" -I"$HS/components" -I"$HS/infra" -I"$HS/system" -I"$HS/api" -I"$HS/filesystem")
c++ -std=gnu++14 -Wall -Wno-unused-function "${INC[@]}" -o "$T/test_flashregion" "$ROOT/tests/hostapp/test_flashregion.cc" "$H/flashfw.cc" "$T/sha256.o" 2>&1
"$T/test_flashregion" | tee "$T/after.txt"
# negative controls (flash operations): a 100T table that holds the 50T's slot ends, and a gate that lets an unknown part write, both turn the test red
fr_mutant() {   # name, file in $H, sed expression
  local d="$T/mut_$1"; mkdir -p "$d"
  cp "$H"/flashregion.h "$H"/flashfw.h "$H"/flashfw.cc "$H"/faststart_rec.h "$d/"
  sed -i.orig -e "$3" "$d/$2"
  if cmp -s "$d/$2" "$d/$2.orig"; then echo "CONTROL $1: the sed changed nothing" >&2; exit 1; fi
  c++ -std=gnu++14 -w -I"$d" -I"$H" -I"$HB" -I"$HS/io/flash" -I"$HS/components" -I"$HS/infra" -I"$HS/system" -I"$HS/api" -I"$HS/filesystem" -o "$d/t" "$ROOT/tests/hostapp/test_flashregion.cc" "$d/flashfw.cc" "$T/sha256.o"
  if "$d/t" > "$d/out.txt" 2>&1; then echo "CONTROL $1: the test stayed green" >&2; exit 1; fi
  echo "control $1: fails as it must ($(grep -c '^FAIL' "$d/out.txt") check(s) red)"
}
fr_mutant fr_100t_slots_of_the_50t flashregion.h 's/0x380000u, 0x3C0000u, 0x380000u, 0x3BF000u, 0x3C0000u, 0x1C0000u/0x380000u, 0x3C0000u, 0x380000u, 0x3BF000u, 0x3C0000u, 0x1E0000u/'
fr_mutant fr_unknown_part_writes flashfw.cc 's/    if (!fw_reg().type) {                                       \/\/ T53 8.4 P2.*/    if (0) {/'
fr_mutant fr_record_at_50t_address flashfw.h 's/#define FW_RECORD_ADDR     (fw_reg().record_addr)/#define FW_RECORD_ADDR     0x21F000u/'
PINC() { echo -I"$1" -I"$HB" -I"$HS/io/flash" -I"$HS/components" -I"$HS/infra" -I"$HS/system" -I"$HS/api" -I"$HS/filesystem"; }
c++ -std=gnu++14 -w $(PINC "$H") -o "$T/probe_new" "$ROOT/tests/hostapp/probe_flash50.cc" "$H/flashfw.cc" "$T/sha256.o"
"$T/probe_new" | tee "$T/probe_new.txt"
if [ -n "$BEFORE" ]; then
  # the same writes by the flash layer of the earlier revision (a detached worktree of it, removed afterwards)
  git -C "$ROOT" worktree add --detach "$T/base" "$BEFORE" > /dev/null 2>&1
  trap 'git -C "$ROOT" worktree remove --force "$T/base" > /dev/null 2>&1 || true' EXIT
  BH="$T/base/host/app/lib"
  c++ -std=gnu++14 -w -I"$BH" -I"$T/base/coreapp/src" -I"$HS/io/flash" -I"$HS/components" -I"$HS/infra" -I"$HS/system" -I"$HS/api" -I"$HS/filesystem" -o "$T/probe_old" "$ROOT/tests/hostapp/probe_flash50.cc" "$BH/flashfw.cc" "$T/sha256.o"
  "$T/probe_old" | tee "$T/probe_old.txt"
  cmp "$T/probe_old.txt" "$T/probe_new.txt" && echo "run_flashregion: the 50T flash is byte-identical to revision $BEFORE"
fi
echo "run_flashregion: ok"
