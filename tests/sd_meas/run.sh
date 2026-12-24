#!/usr/bin/env bash
# T322 P3: the two Mac-side measurements of the SD read path (no board, not part of the pipeline).
#   fat_bench  what FatFs (ff.c with the board's ffconf.h) asks of the block device for one 16 MiB read in 32 KiB pieces
#   drv_bench  the SPI bytes and commands sd_card.cc / sdio.cc clock per sector, one CMD17 / CMD24 each and CMD18 / CMD25, built unchanged against tests/hostapp/sdio_fake.h and sdcard_fake.h
# Usage: tests/sd_meas/run.sh [SCRATCH]   (default: a new directory under ${TMPDIR:-/tmp})
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
source "$ROOT/tests/hostgen.sh"   # hostio.h on CPATH (iomap.h needs it on a host build)
T="${1:-$(mktemp -d "${TMPDIR:-/tmp}/sd_meas.XXXXXX")}"
mkdir -p "$T/o" "$T/ffc"
SW="$ROOT/vendor/gideon/software"; FFS="$SW/chan_fat/ff14/source"; HS="$ROOT/host-app/software"; HERE="$ROOT/tests/sd_meas"
[ -f "$FFS/ff.c" ] || { echo "vendor/gideon/software is missing (tools/gideon_sources.sh)"; exit 1; }

# the board's ffconf.h (host app: FF_USE_FASTSEEK 0), the RTOS mutex off for a build without FreeRTOS
sed -E -e '/#include "FreeRTOS.h"/d' -e '/#include "semphr.h"/d' -e 's/^(#define FF_FS_REENTRANT)[[:space:]]+1/\1 0/' "$SW/chan_fat/full/ffconf.h" > "$T/ffc/ffconf.h"
for c in ff ffunicode ffsystem; do nice -n 15 cc -w -O1 -I"$T/ffc" -I"$FFS" -I"$HS/filesystem" -c -o "$T/o/$c.o" "$FFS/$c.c"; done
nice -n 15 c++ -std=gnu++14 -O1 -w -I"$T/ffc" -I"$FFS" -I"$HS/filesystem" -o "$T/fat_bench" "$HERE/fat_bench.cc" "$T/o/ff.o" "$T/o/ffunicode.o" "$T/o/ffsystem.o"

SDI=(-I"$HS/filesystem" -I"$HS/system" -I"$HS/io/sd_card" -I"$ROOT/tests/hostapp")
for f in io/sd_card/sd_card.cc io/sd_card/sdio.cc filesystem/blockdev.cc; do
  nice -n 15 c++ -std=gnu++11 -w "${SDI[@]}" -include "$ROOT/tests/hostapp/sdio_fake.h" -c "$HS/$f" -o "$T/o/drv_$(basename "$f").o"
done
nice -n 15 c++ -std=gnu++11 -w "${SDI[@]}" -c "$HERE/drv_bench.cc" -o "$T/o/drv_t.o"
c++ -o "$T/drv_bench" "$T"/o/drv_*.o

echo "== fat_bench"; "$T/fat_bench"
echo "== drv_bench"; "$T/drv_bench" | grep -v -E '^\[|DESTRUCTING'
