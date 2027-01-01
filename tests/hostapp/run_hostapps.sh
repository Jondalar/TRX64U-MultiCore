#!/usr/bin/env bash
# T324 S4, S6-S8, S11, S13: the host runs applications (test_hostapps.cc); S12: two tasks and two loaders (test_libuse.cc).
#   tests/hostapp/run_hostapps.sh [scratch dir]
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
source "$ROOT/tests/hostgen.sh"   # hostio.h and basetab.h, generated from the TOML of the host
H="$ROOT/host/app/lib"; SRC="$ROOT/coreapp/src"; HS="$ROOT/host-app/software"
T="${1:-}"
if [ -z "$T" ]; then T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT; fi
if [ ! -f "$HS/io/flash/flash.h" ]; then
  echo "SKIPPED test_hostapps: vendor/gideon/software is missing (tools/gideon_sources.sh)"
  exit 0
fi
mkdir -p "$T/fx"
python3 -I - "$T/fx" "$ROOT" <<'PY'
import os, subprocess, sys
out, root = sys.argv[1], sys.argv[2]
elf = open(os.path.join(root, "tests/loader/fixtures/testlib.at0.elf"), "rb").read()
assert elf.count(b"lib_register\0") == 1
open(os.path.join(out, "fix.elf"), "wb").write(elf.replace(b"lib_register\0", b"app_main\0\0\0\0\0"))
open(os.path.join(out, "tapp.toml"), "w").write('[[file_action]]\next = [".txt"]\nlabel = "Read"\napp = "tapp"\naction = "read"\n')
for name, menu in (("tapp", ["--menu", os.path.join(out, "tapp.toml")]), ("other", [])):
    subprocess.check_call([sys.executable, os.path.join(root, "tools/u2a_pack.py"), os.path.join(out, "fix.elf"), "-o", os.path.join(out, name + ".u2a"),
                           "--kind", "app", "--residence", "transient", "--name", name, "--version", "0.1", "--needs", "base>=4.0"] + menu, stdout=subprocess.DEVNULL)
# T324 S14: an application that needs the group svc
subprocess.check_call([sys.executable, os.path.join(root, "tools/u2a_pack.py"), os.path.join(out, "fix.elf"), "-o", os.path.join(out, "new.u2a"), "--kind", "app",
                       "--residence", "transient", "--name", "new", "--version", "0.1", "--needs", "base>=4.7"], stdout=subprocess.DEVNULL)
# T324 S5: an application with screens of its own that asks to be on the page Apps
open(os.path.join(out, "scr.toml"), "w").write('apps_page = true\n[[area]]\nkey = "APP"\n  [[area.tab]]\n  id = "t"\n  name = "Screen"\n  widget = "nodes"\n[[node]]\nanchor = "APP/t"\nkind = "group"\nlabel = "Here"\n')
subprocess.check_call([sys.executable, os.path.join(root, "tools/u2a_pack.py"), os.path.join(out, "fix.elf"), "-o", os.path.join(out, "scr.u2a"), "--kind", "app",
                       "--residence", "transient", "--name", "scr", "--version", "0.2", "--needs", "base>=4.0", "--menu", os.path.join(out, "scr.toml")], stdout=subprocess.DEVNULL)
# T324 D16: a second one that asks, for the page that follows the folder
subprocess.check_call([sys.executable, os.path.join(root, "tools/u2a_pack.py"), os.path.join(out, "fix.elf"), "-o", os.path.join(out, "zed.u2a"), "--kind", "app",
                       "--residence", "transient", "--name", "zed", "--version", "0.1", "--needs", "base>=4.0", "--menu", os.path.join(out, "scr.toml")], stdout=subprocess.DEVNULL)
PY
# the File Browser's RETURN opens with the action of the file action: "read" runs the same dialogs as "ask"
INC=(-I"$H" -I"$SRC" -I"$ROOT/uicore" -I"$ROOT/app/video" -I"$ROOT/app/edit" -I"$ROOT/tests/coreapp" -I"$ROOT/app/sdk" -I"$HS/io/flash" -I"$HS/components" -I"$HS/infra" -I"$HS/system" -I"$HS/api" -I"$HS/filesystem" -I"$HS/io/c64")
[ -f "$T/sha256.o" ] || cc -c -w -I"$H" -I"$SRC" -o "$T/sha256.o" "$SRC/sha256.c"
# coreapp/src and uicore as an archive, as the board links the base (Makefile `sdkbase`): the linker takes the objects that are referenced
mkdir -p "$T/base"
CXXF=(-std=gnu++14 -pthread -w -fno-exceptions -DVIDEOMODE_NO_BOARD=1 -DSCREENS_STUB_NO_RIG=1)
for f in "$SRC"/*.cc "$ROOT"/uicore/*.cc "$ROOT/app/edit/lineedit.cc" "$ROOT/app/video/videomode.cc" "$ROOT/app/video/edid.cc"; do
  c++ "${CXXF[@]}" "${INC[@]}" -c "$f" -o "$T/base/$(basename "$f" .cc).o" 2> "$T/base/$(basename "$f" .cc).err" || rm -f "$T/base/$(basename "$f" .cc).o"
done
rm -f "$T/libbase.a"; ar -rcs "$T/libbase.a" "$T"/base/*.o
c++ "${CXXF[@]}" "${INC[@]}" -o "$T/test_hostapps" "$ROOT/tests/hostapp/test_hostapps.cc" "$ROOT/tests/hostapp/hostapps_stubs.cc" "$ROOT/tests/hostapp/screens_stub.cc" "$H/hostapps.cc" "$ROOT/tests/hostapp/opsglue_stub.cc" "$ROOT/tests/hostapp/hostlibslot.cc" "$T/libbase.a" "$T/sha256.o" 2>&1
"$T/test_hostapps" "$T/fx"
c++ "${CXXF[@]}" "${INC[@]}" -o "$T/test_libuse" "$ROOT/tests/hostapp/test_libuse.cc" "$ROOT/tests/hostapp/hostlibslot.cc" "$ROOT/tests/hostapp/opsglue_stub.cc" "$T/libbase.a" "$T/sha256.o" 2>&1
"$T/test_libuse"
