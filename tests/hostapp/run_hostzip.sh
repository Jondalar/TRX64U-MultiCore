#!/usr/bin/env bash
# T324 S3: Unzip in the host's File Browser: RETURN on a .zip, the three actions of apps/unzip/app.toml, the host's application path (hostapps.cc) and the Mac build of
# apps/unzip + apps/miniz (the fixtures are tests/coreapp/gen_unzip.py's). No negative control: nothing here writes the flash.
#   tests/hostapp/run_hostzip.sh [scratch dir]
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
source "$ROOT/tests/hostgen.sh"   # T239.3 V-3b: CPATH holds hostio.h (IOBASE, U2P_IO_BASE) and basetab.h, generated from the TOML A of the host
H="$ROOT/host/app/lib"; HB="$ROOT/coreapp/src"
HS="$ROOT/host-app/software"
SRC="$ROOT/coreapp/src"
T="${1:-}"
if [ -z "$T" ]; then T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT; fi
if [ ! -f "$HS/io/flash/flash.h" ]; then
  echo "SKIPPED test_hostzip: vendor/gideon/software is missing (tools/gideon_sources.sh)"
  exit 0
fi
mkdir -p "$T/fx" "$T/o" "$T/base"
python3 -I "$ROOT/tests/coreapp/gen_unzip.py" "$T/fx" "$ROOT" > /dev/null
INC=(-I"$H" -I"$SRC" -I"$ROOT/uicore" -I"$ROOT/app/video" -I"$ROOT/app/edit" -I"$ROOT/tests/coreapp" -I"$ROOT/app/sdk" -I"$ROOT/apps/unzip/src" -I"$ROOT/apps/miniz/src" -I"$ROOT/apps/miniz" -I"$ROOT/apps/unzip"
     -I"$HS/io/flash" -I"$HS/components" -I"$HS/infra" -I"$HS/system" -I"$HS/api" -I"$HS/filesystem" -I"$HS/io/c64")
[ -f "$T/sha256.o" ] || cc -c -w -I"$H" -I"$SRC" -o "$T/sha256.o" "$SRC/sha256.c"
objs=()
for f in "$ROOT/apps/unzip/src/unzip.c" "$ROOT/apps/miniz/src/miniz.c" "$ROOT/apps/miniz/src/miniz_tinfl.c" "$ROOT/apps/miniz/src/miniz_zip.c" "$ROOT/app/sdk/u2p_compat.c"; do
  [ -f "$f" ] || f="$(find "$ROOT/apps/miniz" "$ROOT/apps/unzip" "$ROOT/app/sdk" -name "$(basename "$f")" | head -1)"
  o="$T/o/$(basename "$f").o"
  cc -std=gnu99 -w -c "${INC[@]}" "$f" -o "$o"
  objs+=("$o")
done
CXXF=(-std=gnu++14 -pthread -w -fno-exceptions -DVIDEOMODE_NO_BOARD=1 -DSCREENS_STUB_NO_RIG=1)
for f in "$SRC"/*.cc "$ROOT"/uicore/*.cc "$ROOT/app/edit/lineedit.cc" "$ROOT/app/video/videomode.cc" "$ROOT/app/video/edid.cc"; do
  c++ "${CXXF[@]}" "${INC[@]}" -c "$f" -o "$T/base/$(basename "$f" .cc).o" 2> "$T/base/$(basename "$f" .cc).err" || rm -f "$T/base/$(basename "$f" .cc).o"
done
rm -f "$T/libbase.a"; ar -rcs "$T/libbase.a" "$T"/base/*.o
c++ "${CXXF[@]}" "${INC[@]}" -o "$T/test_hostzip" "$ROOT/tests/hostapp/test_hostzip.cc" "$ROOT/tests/hostapp/hostapps_stubs.cc" "$ROOT/tests/hostapp/screens_stub.cc" "$H/hostapps.cc" "$ROOT/tests/hostapp/opsglue_stub.cc" \
    "$ROOT/tests/hostapp/hostlibslot.cc" "$ROOT/apps/miniz/miniz_lib.cc" "$ROOT/apps/unzip/glue.cc" "${objs[@]}" "$T/libbase.a" "$T/sha256.o" 2>&1
"$T/test_hostzip" "$T/fx"
