#!/usr/bin/env bash
# T239.4.2 S1, S2, S3 on the Mac, with the network (not a unit of run.sh: it needs GitHub and openssl). The HTTPS client of the registry app (apps/registry/src/https.cc,
# https_board.cc, mbedTLS) built as tests/hostapp/run_https.sh builds it; only the roots of https_roots.h are trusted.
#   S1, S2: the registry index of trx64-mc/registry (a release asset: github.com redirects to the asset host), compared with curl's copy; the API host;
#           a TLS 1.2 handshake with both hosts
#   S3:     two local openssl s_server with a self-signed certificate for localhost (TLS 1.3, and TLS 1.2 only) are refused
# The board steps of S1-S3 are the coordinator's (T239.4.2 section 2).
#   tests/hostapp/run_https_net.sh [scratch dir]
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
T="${1:-}"
pids=()
cleanup() { for p in ${pids[@]+"${pids[@]}"}; do kill "$p" 2>/dev/null || true; done; }
if [ -z "$T" ]; then T="$(mktemp -d)"; trap 'cleanup; rm -rf "$T"' EXIT; else trap cleanup EXIT; fi
source "$ROOT/tests/hostapp/https/build.sh"
https_build "$T/https"
INDEX="https://github.com/trx64-mc/registry/releases/download/index/index-t50.json"
API="https://api.github.com/repos/trx64-mc/registry/releases/tags/index"
curl -sSL -o "$T/ref.json" "$INDEX"
echo "curl: $(wc -c < "$T/ref.json" | tr -d ' ') bytes of $INDEX"
openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -subj /CN=localhost -addext subjectAltName=DNS:localhost -days 2 \
  -keyout "$T/selfkey.pem" -out "$T/selfcert.pem" 2>/dev/null
P13=44313; P12=44312
openssl s_server -accept "127.0.0.1:$P13" -cert "$T/selfcert.pem" -key "$T/selfkey.pem" -www -quiet > "$T/s13.log" 2>&1 & pids+=($!)
openssl s_server -accept "127.0.0.1:$P12" -tls1_2 -cert "$T/selfcert.pem" -key "$T/selfkey.pem" -www -quiet > "$T/s12.log" 2>&1 & pids+=($!)
sleep 1
rc=0
"$T/https/test_https_net" "$INDEX" "$T/ref.json" "$API" "$P13" "$P12" > "$T/https_net_log.txt" || rc=$?
echo "--- the host log of the run:"
cat "$T/https_net_log.txt"
[ "$rc" -eq 0 ] || { echo "run_https_net: FAILED" >&2; exit 1; }
echo "run_https_net: ok"
