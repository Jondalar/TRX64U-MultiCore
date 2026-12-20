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
# T331 P1 (#447, S2): the kept connections, against a local TLS server (keepalive_server.py) whose self-signed certificate is the only root of this https.o
KA="$T/https/ka"; mkdir -p "$KA"
openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -subj /CN=github.com -days 2 \
  -addext subjectAltName=DNS:github.com,DNS:release-assets.githubusercontent.com -keyout "$KA/key.pem" -out "$KA/cert.pem" 2>/dev/null
openssl x509 -in "$KA/cert.pem" -outform der -out "$KA/cert.der"
python3 -I -c 'import sys; d = open(sys.argv[1], "rb").read()
print("#ifndef HTTPS_ROOTS_H\n#define HTTPS_ROOTS_H\n#include <stddef.h>\n#include <stdint.h>\nstatic const uint8_t https_root_test[] = {" + ",".join(str(b) for b in d) + "};")
print("struct HttpsRoot { const char *name; const uint8_t *der; size_t len; };\nstatic const HttpsRoot https_roots[] = { { \"test\", https_root_test, sizeof(https_root_test) } };\n#endif")' "$KA/cert.der" > "$KA/test_roots.h"
sed 's/#include "https_roots.h"/#include "test_roots.h"/' "$ROOT/apps/registry/src/https.cc" > "$KA/https.cc"
KS="$ROOT/tests/hostapp/https"; KOBJS=()
for o in "$T/https/obj/"*.o; do [ "$(basename "$o")" = https.o ] || KOBJS+=("$o"); done
nice -n 15 c++ -c -O1 -std=gnu++11 -w -I"$KA" -I"$KS/stub" -I"$ROOT/vendor/mbedtls/include" -I"$ROOT/apps/registry/src" -I"$ROOT/host/app/lib" -o "$KA/https.o" "$KA/https.cc"
nice -n 15 c++ -O1 -std=gnu++11 -w -I"$KS" -I"$KS/stub" -I"$ROOT/vendor/mbedtls/include" -I"$ROOT/apps/registry/src" -I"$ROOT/host/app/lib" -o "$KA/test_https_keepalive" \
  "$KS/test_https_keepalive.cc" "$KS/stub.cc" "$KS/fake_trng.cc" "${KOBJS[@]}" "$KA/https.o"
KPA=44321; KPB=44322
python3 -I "$KS/keepalive_server.py" "$KA/cert.pem" "$KA/key.pem" "$KPA" "$KPB" > "$KA/server.log" 2>&1 & KPID=$!
for _ in 1 2 3 4 5 6 7 8 9 10; do grep -q ready "$KA/server.log" && break; sleep 0.5; done
kr=0; "$KA/test_https_keepalive" "$KPA" "$KPB" || kr=$?
kill "$KPID" 2>/dev/null || true
[ "$kr" -eq 0 ] || { echo "run_https: test_https_keepalive is red" >&2; exit 1; }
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
