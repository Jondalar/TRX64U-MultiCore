// T330 D5: driver of the host's AES-GCM block (page 0xC of the register window at 0x101A0000, interface in docs/specs/T330-host-crypto-copro.md section 5).
// Two primitives, the GCM mode stays in mbedTLS: AES-128 of one block and the GHASH product X * H. The hooks in vendor/mbedtls/library/aes.c and gcm.c
// (built with TRX_CRYPTO_HW, set by the wrappers https_tls_aes.c and https_tls_gcm.c) call them and keep the software path when the block is not there.
#pragma once
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// 1 when CAPS2 bit 2 of the window is set and the block computes the FIPS-197 C.1 vector (probed once, then remembered); 0 keeps the software path.
int trx_crypto_present(void);
// out = AES-128(key, in), 16 bytes each; in and out may be the same. 0 = done, -1 = the block did not finish: the caller computes it in software.
int trx_aes128_encrypt(const uint8_t key[16], const uint8_t in[16], uint8_t out[16]);
// y = x * h in GF(2^128), bit order of SP 800-38D; y may be x. Same return values.
int trx_ghash_mult(const uint8_t h[16], const uint8_t x[16], uint8_t y[16]);

#ifdef TRX_CRYPTO_TEST
void trx_crypto_reset(void);   // the test forgets the probe and the written KEY / GH
#endif

#ifdef __cplusplus
}
#endif
