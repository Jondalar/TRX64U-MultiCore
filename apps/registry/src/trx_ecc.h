// T330 D6: driver of the host's ECC block (page 0xD of the register window at 0x101A0000, interface in docs/specs/T330-host-crypto-copro.md section 5).
// The block does Montgomery product, add and subtract on 256 and 384 bit numbers; the point arithmetic is here, in C. The hook in
// vendor/mbedtls/library/ecp.c (TRX_CRYPTO_HW, set by the wrapper https_tls_ecp.c) calls trx_ecc_mul for secp256r1 and secp384r1 and keeps the software
// path when the block is not there. All numbers are little-endian byte strings of 4 * nwords bytes (nwords 8 or 12).
#pragma once
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// 1 when CAPS2 bit 3 of the window is set and the block computes a known Montgomery product on the P-256 modulus (probed once, then remembered; a block
// that does not finish a later operation switches it off for good); 0 keeps the software path.
int trx_ecc_present(void);
// (rx, ry) = k * (px, py) on a curve y^2 = x^3 - 3x + b over p. nwords = 8 (P-256) or 12 (P-384); p the modulus,
// r2 = 2^(64 * nwords) mod p (R = 2^(32 * nwords)), k of 4 * nwords + 1 bytes with bit 32 * nwords set (the caller adds n or 2n to the scalar so that the ladder
// runs a fixed number of steps). The order of the operations does not depend on k (the slot numbers they name do, and a repeated one is not written again). 0 = done, -1 = no block, a block that did not finish, or a scalar or result
// that is not usable: the caller computes it in software.
int trx_ecc_mul(unsigned nwords, const uint8_t *p, const uint8_t *r2, const uint8_t *k,
                const uint8_t *px, const uint8_t *py, uint8_t *rx, uint8_t *ry);

#ifdef TRX_ECC_TEST
void trx_ecc_reset(void);    // the test forgets the probe and the loaded modulus
#endif

#ifdef __cplusplus
}
#endif
