#!/usr/bin/env bash
# T239.4.2 S1, S2, S3 on the Mac, with the network (not a unit of run.sh: it needs GitHub and openssl). The HTTPS client of the registry app (apps/registry/src/https.cc,
# https_board.cc, mbedTLS) built as tests/hostapp/run_https.sh builds it; only the roots of https_roots.h are trusted.
#   S1, S2: the registry index of trx64-mc/registry (a release asset: github.com redirects to the asset host), compared with curl's copy;
#           a TLS 1.2 handshake with both hosts; each host with only the self-signed root of its chain (review D9)
#   D2:     a source archive URL (github.com redirects to codeload.github.com) is refused at the redirect (review D2)
#   D11:    the second connection to each host resumes with the kept TLS session, also after a restart (the sessions through their file image); a
#           ticket the server cannot open is a full handshake and no error; the handshake times are printed at the end
#   S3:     two local openssl s_server with a self-signed certificate for github.com (the test points the name at 127.0.0.1; TLS 1.3, and TLS 1.2 only)
#           are refused
#   D13:    the last 61,464 bytes of c64scpu.cor (3,417,344 bytes; the download that broke off in ue2emu on 2026-12-18 had 3,355,880) asked with a range:
#           206 from that byte through github.com's redirect, equal to curl's copy of the same range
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
ARCHIVE="https://github.com/trx64-mc/registry/archive/refs/heads/main.zip"
ASSET="https://github.com/Jondalar/TRX64U-MultiCore/releases/download/v0.3.3/c64scpu.cor"
FROM=3355880
curl -sSL -o "$T/ref.json" "$INDEX"
echo "curl: $(wc -c < "$T/ref.json" | tr -d ' ') bytes of $INDEX"
curl -sSL -r "$FROM-" -o "$T/tail.bin" "$ASSET"
echo "curl: $(wc -c < "$T/tail.bin" | tr -d ' ') bytes of $ASSET from byte $FROM"
openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -subj /CN=github.com -addext subjectAltName=DNS:github.com -days 2 \
  -keyout "$T/selfkey.pem" -out "$T/selfcert.pem" 2>/dev/null
P13=44313; P12=44312
openssl s_server -accept "127.0.0.1:$P13" -cert "$T/selfcert.pem" -key "$T/selfkey.pem" -www -quiet > "$T/s13.log" 2>&1 & pids+=($!)
openssl s_server -accept "127.0.0.1:$P12" -tls1_2 -cert "$T/selfcert.pem" -key "$T/selfkey.pem" -www -quiet > "$T/s12.log" 2>&1 & pids+=($!)
sleep 1
rc=0
"$T/https/test_https_net" "$INDEX" "$T/ref.json" "$ARCHIVE" "$P13" "$P12" "$ASSET" "$FROM" "$T/tail.bin" > "$T/https_net_log.txt" || rc=$?
echo "--- the host log of the run:"
cat "$T/https_net_log.txt"
echo "--- D11, the handshakes in order (native, on the Mac):"
grep -E '^https: [a-z.-]+: handshake [0-9]+ ms' "$T/https_net_log.txt" || true
[ "$rc" -eq 0 ] || { echo "run_https_net: FAILED" >&2; exit 1; }
echo "run_https_net: ok"
