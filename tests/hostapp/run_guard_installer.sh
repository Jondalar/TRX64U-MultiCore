#!/usr/bin/env bash
# T265 D14: tests/hostapp/test_guard_installer.cc against a flash the installer left (tests/updater/emu_t265_record.sh).
#   tests/hostapp/run_guard_installer.sh <flash image> <app> <recovery slot image>
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
H="$ROOT/host-app/software/hostapp"
HS="$ROOT/host-app/software"
source "$ROOT/tests/hostgen.sh"
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
cc -c -w -I"$H" -o "$T/sha256.o" "$H/sha256.c"
INC=(-I"$H" -I"$HS/io/flash" -I"$HS/components" -I"$HS/infra" -I"$HS/system" -I"$HS/api" -I"$HS/filesystem")
c++ -std=gnu++14 -w -I"$ROOT/tests/hostapp" "${INC[@]}" -o "$T/t" "$ROOT/tests/hostapp/test_guard_installer.cc" "$H/guard.cc" "$H/flashfw.cc" "$T/sha256.o"
"$T/t" "$@"
