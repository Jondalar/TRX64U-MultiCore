# Mbed TLS, vendored part

The TLS 1.2 / 1.3 client of the host's HTTPS download (T239.4.2 P1, P2): `apps/registry/src/https.cc` builds on it, each module the
configuration needs is compiled through one `apps/registry/src/https_tls_<module>.c` (`TLS_CSRCS` of `apps/registry/tls.mk`), all of it in the
app `registry.u2a` the host loads when F5 opens (T239.4.2 D9).

| upstream | release | date | tarball sha256 |
|---|---|---|---|
| https://github.com/Mbed-TLS/mbedtls | `mbedtls-3.6.8` (3.6 LTS) | 2026-11-16 | `bc54b818e87f49c0b3281dd85d24adaede0e63b4e822e3fbd49c005a38b9595b` |

The sha256 is the one of `mbedtls-3.6.8.tar.bz2`, checked against `mbedtls-3.6.8-sha256sum.txt` of the release.

Licence: Apache-2.0 OR GPL-2.0-or-later, the choice of the user (`LICENSE`, the file headers). The app
`registry.u2a` is GPL-3.0-or-later, as the host app; both choices allow it.

What is here, unchanged from the tarball (the local changes are the two guarded hooks of the next section): `LICENSE`, `include/` (without its `CMakeLists.txt`), `library/` (without
`CMakeLists.txt` and `Makefile`). Not taken: `3rdparty/`, `framework/`, `tests/`, `programs/`, `configs/`, `docs/`, `scripts/`,
the build files. Our only file in this tree is the configuration, `include/mbedtls/mbedtls_config.h` (it replaces the
upstream default): client only, TLS 1.2 and 1.3, AES-128-GCM with ECDHE, ECDSA P-256 / P-384 and RSA (PKCS#1 v1.5 and
PSS), the X.509 chain check, no server, no file system, no platform entropy (the DRBG is seeded from the host's generator,
`trng.h`). Every option has its reason beside it.

Local changes (T330 D5, D6): three hooks to the host's crypto blocks, all inside `#if defined(TRX_CRYPTO_HW)`, which only the wrappers
`apps/registry/src/https_tls_aes.c`, `https_tls_gcm.c` and `https_tls_ecp.c` define (the Mac build of the TLS client, `tests/hostapp/https/build.sh`, defines
`TRX_NO_CRYPTO_HW` and compiles the upstream code). The AES-GCM driver is `apps/registry/src/trx_crypto.c`. 53 lines in two files:

- `library/aes.c`, `mbedtls_internal_aes_encrypt`: for a 10-round (AES-128) context and a block that is there, the key is read back from the first four words of the
  key schedule (`ctx->buf + ctx->rk_offset`, little-endian words) and the block is encrypted by `trx_aes128_encrypt`; any other context, or a block that does
  not answer, takes the software path below the hook.
- `library/gcm.c`: a fifth acceleration `MBEDTLS_GCM_ACC_TRX`, chosen in `gcm_set_acceleration` when the block is there. As for AESNI only H is kept
  (raw, in `H[MBEDTLS_GCM_HTABLE_SIZE/2]`, no table); `gcm_mult` calls `trx_ghash_mult`, and when the block does not answer it computes the product bitwise.

- `library/ecp.c` (T330 D6): `ecp_mul_trx`, called in `ecp_mul_restartable_internal` for short Weierstrass curves after the argument checks, when there is no restart
  context: for secp256r1 and secp384r1 and a block that is there, R = m * P is computed by `trx_ecc_mul` (`apps/registry/src/trx_ecc.c`: Jacobian ladder on the
  block's Montgomery product, add and subtract); any other curve, a block that does not answer, or a scalar the ladder cannot take (m = 1 and n - 1 reach R0 = R1)
  takes `ecp_mul_comb` below it. Every caller ends there: `mbedtls_ecp_mul` (ECDH key pair and shared secret, TLS 1.2 `ecdh.c` and PSA `psa_crypto_ecp.c`) and
  `mbedtls_ecp_muladd` (ECDSA verify, through `mbedtls_ecp_mul_shortcuts`). The wrapper `https_tls_ecp.c` defines `TRX_CRYPTO_HW` as the other two do.

Renew: re-apply the three hooks (`git log -p -- vendor/mbedtls/library/aes.c library/gcm.c library/ecp.c`), then `tests/hostapp/run_crypto.sh` and `run_ecc.sh`.

The compile needs `vendor/mbedtls/include` on the include path (`APP_EXTRA` of `ci/lib.sh` `link_host_app`; the Mac tests
of `tests/hostapp/https/build.sh`).

Renew: unpack the new 3.6 release, check its sha256 against the release's file, replace `include/` and `library/` and
`LICENSE` (leave out the three build files as above), keep our `mbedtls_config.h`, and diff upstream's default
configuration of the old and new release for options that were renamed or added. If a module was added or dropped,
change the `https_tls_*.c` wrappers and the library `https` of `host/app/sdk.toml` with it. Then
`tests/hostapp/run_https.sh` and `tests/hostapp/run_https_net.sh`, and this table.
