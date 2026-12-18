#!/usr/bin/env bash
# T327 S1-S6, S8: the flash drive's health (flashhealth.cc, fatwalk.cc, guard.cc's in-place recovery copy) over the real FatFS on a RAM disk, with the controls for the three
# persistence operations (S3 the slot write, S5 the compaction, S6 freeing lost clusters): a mutant of the source under test has to go red.
#   tests/hostapp/run_flashhealth.sh [scratch dir]          (run.sh calls it with its own)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
H="$ROOT/host/app/lib"; HB="$ROOT/coreapp/src"; HS="$ROOT/host-app/software"
FFS="$ROOT/vendor/gideon/software/chan_fat/ff14/source"
source "$ROOT/tests/hostgen.sh"
T="${1:-}"
if [ -z "$T" ]; then T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT; fi
if [ ! -f "$FFS/ff.c" ] || [ ! -f "$HS/io/flash/flash.h" ]; then
  echo "SKIPPED test_flashhealth: vendor/gideon/software is missing (tools/gideon_sources.sh)"
  exit 0
fi
D="$T/fh"; mkdir -p "$D/ffc"
[ -f "$T/sha256.o" ] || cc -c -w -I"$H" -I"$HB" -o "$T/sha256.o" "$HB/sha256.c"
# the base's ffconf.h of the pc build with f_expand on and 512-byte sectors (as run.sh's t_test_fatexpand)
sed -E -e "s/^(#define FF_USE_EXPAND)[[:space:]]+0/\1 1/" -e "s/^(#define FF_MAX_SS)[[:space:]]+4096/\1 512/" "$ROOT/vendor/gideon/software/chan_fat/pc/ffconf.h" > "$D/ffc/ffconf.h"
grep -q '^#define FF_USE_EXPAND 1' "$D/ffc/ffconf.h" || { echo "flashhealth: the test ffconf.h did not get f_expand" >&2; exit 1; }
for c in ff ffunicode ffsystem; do
  [ -f "$D/ffc/$c.o" ] || cc -w -I"$D/ffc" -I"$FFS" -I"$ROOT/vendor/gideon/software/filesystem" -c -o "$D/ffc/$c.o" "$FFS/$c.c"
done
INC=(-I"$D/ffc" -I"$FFS" -I"$H" -I"$HB" -I"$HS/io/flash" -I"$HS/components" -I"$HS/infra" -I"$HS/system" -I"$HS/api" -I"$HS/filesystem" -I"$ROOT/vendor/gideon/software/filesystem")
TST="$ROOT/tests/hostapp/test_flashhealth.cc"
FFO=("$D/ffc/ff.o" "$D/ffc/ffunicode.o" "$D/ffc/ffsystem.o")
build() {   # out, then the sources (the code under test)
  local out="$1"; shift
  c++ -std=gnu++14 -w "${INC[@]}" -o "$out" "$TST" "$@" "${FFO[@]}" "$T/sha256.o" 2>&1
}
srcs=("$H/flashhealth.cc" "$H/fatwalk.cc" "$H/guard.cc" "$H/flashfw.cc")
build "$D/test_flashhealth" "${srcs[@]}"
"$D/test_flashhealth"
fh_mutant() {   # name, source file name (in $H), sed expression
  local name="$1" src="$2" expr="$3" bad="$D/mut_$1.cc" list=()
  sed -e "$expr" "$H/$src" > "$bad"
  cmp -s "$bad" "$H/$src" && { echo "CONTROL $name: the sed changed nothing" >&2; exit 1; }
  for f in "${srcs[@]}"; do if [ "$(basename "$f")" = "$src" ]; then list+=("$bad"); else list+=("$f"); fi; done
  build "$D/mut_$name" "${list[@]}" || { echo "CONTROL $name: the mutant does not build" >&2; exit 1; }
  if "$D/mut_$name" > "$D/mut_$name.log" 2>&1; then echo "CONTROL $name: the bench PASSED against the mutant" >&2; exit 1; fi
  grep -q '^FAIL' "$D/mut_$name.log" || { echo "CONTROL $name: it failed without a red check" >&2; exit 1; }
  echo "control $name: fails as it must ($(grep -c '^FAIL' "$D/mut_$name.log") check(s) red)"
}
# S3: today's path (the new copy beside the old one, then the rename) changes the largest free run
fh_mutant fh_copy_not_inplace guard.cc 's/    int ip = guard_copy_inplace(src, len, crc, why);/    int ip = -1;/'
# S3: the header goes last, the body is written behind a zeroed header
fh_mutant fh_header_first guard.cc 's/    if (!slot_put(src, 0, 12, len, true) || !slot_put(src, 12, len, 0, false) || !slot_put(src, 0, 12, 0, false)) {/    if (!slot_put(src, 0, len, len, false)) {/'
# S1: a slot is written in place; the mutant makes the file again at every start (delete and reserve)
fh_mutant fh_slot_recreated flashhealth.cc 's/    bool inplace = i >= 0 \&\& !e\[i\].dir \&\& e\[i\].one_run \&\& e\[i\].size >= len;/    bool inplace = false;/'
# S5: every file is written behind the previous one, from the bottom of the drive
fh_mutant fh_compact_no_bottom flashhealth.cc 's/    io.fs->bottom();/    ;/'
# S5: the backup holds the files' data
fh_mutant fh_backup_no_data flashhealth.cc 's/        ok = k.append(buf, n);/        ok = true;/'
# S5: the drive is emptied before the files are written back
fh_mutant fh_compact_no_wipe flashhealth.cc 's/    ok = wipe(io, h);/    ok = true;/'
# S6: only the chains no file holds are freed
fh_mutant fh_lost_all_used fatwalk.cc 's/        } else if (!c.seen\[k\]) {/        } else if (true) {/'
fh_mutant fh_lost_not_freed flashhealth.cc 's/        ok = io.fs->free_chain(h.scan.lost_head\[i\]) \&\& ok;/        ok = true;/'
echo "run_flashhealth: ok"
