#!/usr/bin/env bash
# T330 D6: the driver of the host's ECC block (apps/registry/src/trx_ecc.c) and the hook in vendor/mbedtls/library/ecp.c (TRX_CRYPTO_HW) against a C model of the
# block (tests/hostapp/https/crypto/ecc_model.h): k * P on both curves against mbedTLS's software result, ECDSA verify of the RFC 6979 A.2.5 / A.2.6 signatures, ECDH,
# and the fallback with the block absent, wrong or stuck. mbedTLS is built with the registry app's own configuration.
#   tests/hostapp/run_ecc.sh [scratch dir]          (run.sh calls it with its own)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
T="${1:-}"
if [ -z "$T" ]; then T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT; fi
D="$T/ecc"; mkdir -p "$D"
S="$ROOT/tests/hostapp/https" L="$ROOT/vendor/mbedtls/library" A="$ROOT/apps/registry/src"
inc=(-I"$S/crypto" -I"$ROOT/vendor/mbedtls/include" -I"$L" -I"$A")
objs=()
for m in ecp ecp_curves bignum bignum_core ecdsa ecdh asn1parse asn1write platform platform_util constant_time; do
  nice -n 15 cc -c -Os -w -DTRX_CRYPTO_HW "${inc[@]}" -o "$D/$m.o" "$L/$m.c"
  objs+=("$D/$m.o")
done
nice -n 15 cc -O1 -Wall -Wextra -Wno-unused-function -I"$S" "${inc[@]}" -o "$D/test_ecc" "$S/test_ecc.c" "${objs[@]}"
# the board's wrappers and driver, compiled as the app compiles them
nice -n 15 cc -c -Os -Wall -I"$ROOT/vendor/mbedtls/include" -I"$A" -o "$D/board_ecp.o" "$A/https_tls_ecp.c"
nice -n 15 cc -c -Os -Wall -I"$A" -o "$D/board_trx_ecc.o" "$A/trx_ecc.c"
"$D/test_ecc"
echo "run_ecc: ok"
