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
echo "run_https: ok"
