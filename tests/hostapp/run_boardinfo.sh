#!/usr/bin/env bash
# T53 8.1 D3, D4: boardinfo.cc (the Board box's texts, the report line) - test_boardinfo.cc.
#   tests/hostapp/run_boardinfo.sh [scratch dir]          (run.sh calls it with its own)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
H="$ROOT/host/app/lib"
T="${1:-}"
if [ -z "$T" ]; then T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT; fi
c++ -std=gnu++14 -Wall -I"$H" -o "$T/test_boardinfo" "$ROOT/tests/hostapp/test_boardinfo.cc" "$H/boardinfo.cc" 2>&1
"$T/test_boardinfo"
