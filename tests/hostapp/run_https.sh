#!/usr/bin/env bash
# T239.4.2 S5, S7, S25: the HTTPS client of the registry app (apps/registry/src/https.cc, D9), the host's board port to it (host/app/lib/https_board.cc)
# and mbedTLS (the https_tls_*.c modules of apps/registry/tls.mk, vendor/mbedtls) compiled unchanged on the Mac against the fakes of tests/hostapp/https (FreeRTOS ticks, the RTC,
# lwIP's SNTP client, the network, the generator with its health flag). No network is used. tests/hostapp/run_https_net.sh is the networked evidence (S1-S3).
#   tests/hostapp/run_https.sh [scratch dir]          (run.sh calls it with its own)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
T="${1:-}"
if [ -z "$T" ]; then T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT; fi
source "$ROOT/tests/hostapp/https/build.sh"
https_build "$T/https"
TMPDIR="$T/https" "$T/https/test_https"
# Negative control (T174 D5.4: persistence only): D11's image of the kept TLS sessions (RC_SESSIONS_FILE) is taken without its SHA-256 -> a flipped bit
# in it is taken as a good session
https_mutant() {   # name, perl expression applied to https.cc; test_https linked again with the changed https.o
  local name="$1" d="$T/https/mut_$1" A="$ROOT/apps/registry/src" S="$ROOT/tests/hostapp/https" o objs=()
  mkdir -p "$d"
  perl -0pe "$2" "$A/https.cc" > "$d/https.cc"
  cmp -s "$d/https.cc" "$A/https.cc" && { echo "CONTROL $name: the edit changed nothing" >&2; exit 1; }
  nice -n 15 c++ -c -O1 -std=gnu++11 -w -I"$S/stub" -I"$ROOT/vendor/mbedtls/include" -I"$A" -I"$ROOT/host/app/lib" -o "$d/https.o" "$d/https.cc"
  for o in "$T/https/obj/"*.o; do [ "$(basename "$o")" = https.o ] || objs+=("$o"); done
  c++ -O1 -std=gnu++11 -w -I"$S" -I"$S/stub" -I"$ROOT/vendor/mbedtls/include" -I"$A" -I"$ROOT/host/app/lib" -o "$d/test_https" "$S/test_https.cc" "$S/stub.cc" \
    "$S/fake_trng.cc" "${objs[@]}" "$d/https.o"
  if TMPDIR="$d" "$d/test_https" > "$d/log" 2>&1; then echo "CONTROL $name: the test PASSED against the mutant" >&2; exit 1; fi
  grep -q '^FAIL' "$d/log" || { echo "CONTROL $name: it failed without a red check" >&2; exit 1; }
  echo "control $name: fails as it must ($(grep -c '^FAIL' "$d/log") check(s) red)"
}
https_mutant https_sessions_unchecked 's/ \|\| memcmp\(sum, img \+ n - 32, 32\) != 0\) \{/) {/'
echo "run_https: ok"
