// mbedTLS library/gcm.c, compiled into registry.u2a (T239.4.2 P1, D9; the version and the configuration: vendor/mbedtls/README.md)
// T330 D5: with the hook to the host's AES-GCM block (src/trx_crypto.c); the Mac test of the TLS client opts out with -DTRX_NO_CRYPTO_HW
#ifndef TRX_NO_CRYPTO_HW
#define TRX_CRYPTO_HW
#endif
#include "../../../vendor/mbedtls/library/gcm.c"
