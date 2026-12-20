#!/usr/bin/env bash
# T330 S5: the driver of the host's AES-GCM block (apps/registry/src/trx_crypto.c) and the hooks in vendor/mbedtls/library/aes.c and gcm.c (TRX_CRYPTO_HW) against
# a C model of the block (tests/hostapp/https/crypto/crypto_model.h): the published AES and GCM vectors with the block present and absent, a key switch between
# two contexts, an AES-256 context in software. The registry app's own configuration is compiled with the hooks too (syntax and link of the board's build).
#   tests/hostapp/run_crypto.sh [scratch dir]          (run.sh calls it with its own)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
T="${1:-}"
if [ -z "$T" ]; then T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT; fi
D="$T/crypto"; mkdir -p "$D"
S="$ROOT/tests/hostapp/https" L="$ROOT/vendor/mbedtls/library" A="$ROOT/apps/registry/src"
inc=(-I"$S/crypto" -I"$ROOT/vendor/mbedtls/include" -I"$L" -I"$A")
objs=()
for m in aes gcm cipher cipher_wrap platform platform_util constant_time; do
  nice -n 15 cc -c -Os -w -DMBEDTLS_CONFIG_FILE='<mbedtls_config.h>' -DTRX_CRYPTO_HW "${inc[@]}" -o "$D/$m.o" "$L/$m.c"
  objs+=("$D/$m.o")
done
nice -n 15 cc -O1 -Wall -Wextra -Wno-unused-function -DMBEDTLS_CONFIG_FILE='<mbedtls_config.h>' "${inc[@]}" -o "$D/test_crypto" "$S/test_crypto.c" "${objs[@]}"
# the registry app's configuration (128-bit keys only) through the board's wrappers
for m in aes gcm; do nice -n 15 cc -c -Os -Wall -I"$ROOT/vendor/mbedtls/include" -I"$A" -o "$D/board_$m.o" "$A/https_tls_$m.c"; done
nice -n 15 cc -c -Os -Wall -I"$A" -o "$D/board_trx_crypto.o" "$A/trx_crypto.c"
"$D/test_crypto"
echo "run_crypto: ok"
