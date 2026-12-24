#!/usr/bin/env bash
# T358 D17: the block erase sequence (flasherase.h) against a model of the W25Q128JV with the data sheet's times; controls: a mutant of the header has to go red.
#   tests/hostapp/run_flasherase.sh [scratch dir]          (run.sh calls it with its own)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
H="$ROOT/host/app/lib"; HS="$ROOT/vendor/gideon/software"
T="${1:-}"
if [ -z "$T" ]; then T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT; fi
T="$T/flasherase"; mkdir -p "$T"
if [ ! -f "$HS/io/flash/flash.h" ]; then
  echo "SKIPPED test_flasherase: vendor/gideon/software is missing (tools/gideon_sources.sh)"
  exit 0
fi
INC=(-I"$H" -I"$HS/io/flash" -I"$HS/components" -I"$HS/infra" -I"$HS/system" -I"$HS/api" -I"$HS/filesystem")
TST="$ROOT/tests/hostapp/test_flasherase.cc"
c++ -std=gnu++14 -Wall -Wno-unused-function "${INC[@]}" -o "$T/test_flasherase" "$TST" 2>&1
"$T/test_flasherase"
fe_mutant() {   # name, sed expression on flasherase.h
  local name="$1" expr="$2" d="$T/mut_$1"
  mkdir -p "$d"
  sed -e "$expr" "$H/flasherase.h" > "$d/flasherase.h"
  cmp -s "$d/flasherase.h" "$H/flasherase.h" && { echo "CONTROL $name: the sed changed nothing" >&2; exit 1; }
  c++ -std=gnu++14 -w -I"$d" "${INC[@]}" -o "$d/t" "$TST" 2>&1
  if "$d/t" > "$d/log" 2>&1; then echo "CONTROL $name: the bench PASSED against the mutant" >&2; exit 1; fi
  grep -q '^FAIL' "$d/log" || { echo "CONTROL $name: it failed without a red check" >&2; exit 1; }
  echo "control $name: fails as it must ($(grep -c '^FAIL' "$d/log") check(s) red)"
}
fe_mutant fe_op_64k_is_32k 's/op = 0xD8;/op = 0x52;/'
fe_mutant fe_op_32k_is_sector 's/op = 0x52;/op = 0x20;/'
fe_mutant fe_no_write_enable 's/spi.send(0x06); /spi.send(0x04); /'
fe_mutant fe_no_write_disable 's/spi.send(0x04);  /spi.send(0x06);  /'
fe_mutant fe_address_dropped 's/spi.send((uint8_t)(addr >> 8));/spi.send(0);/'
fe_mutant fe_alignment_unchecked 's/    if ((addr % bytes) || addr > 0xFFFFFFu) {/    if (addr > 0xFFFFFFu) {/'
fe_mutant fe_timeout_typical 's/#define FE_MS_BLOCK64 2200/#define FE_MS_BLOCK64 150/'
fe_mutant fe_timeout_sector_for_blocks 's/\*ms = FE_MS_BLOCK32;/*ms = FE_MS_SECTOR;/;s/ms = FE_MS_BLOCK32;/ms = FE_MS_SECTOR;/'
echo "run_flasherase: ok"
