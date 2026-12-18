#!/usr/bin/env bash
# T239.4.2 P3 / S7: trng_board.cc (trng_ok, trng_read) over a register model of the host gateware's generator (test_trng.cc).
#   tests/hostapp/run_trng.sh [scratch dir]          (run.sh calls it with its own)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
H="$ROOT/host/app/lib"; HB="$ROOT/coreapp/src"
T="${1:-}"
if [ -z "$T" ]; then T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT; fi
[ -f "$T/sha256.o" ] || cc -c -w -I"$H" -I"$HB" -o "$T/sha256.o" "$HB/sha256.c"
c++ -std=gnu++14 -Wall -I"$H" -I"$HB" -o "$T/test_trng" "$ROOT/tests/hostapp/test_trng.cc" "$T/sha256.o" 2>&1
"$T/test_trng"
