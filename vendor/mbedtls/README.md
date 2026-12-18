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

What is here, unchanged from the tarball: `LICENSE`, `include/` (without its `CMakeLists.txt`), `library/` (without
`CMakeLists.txt` and `Makefile`). Not taken: `3rdparty/`, `framework/`, `tests/`, `programs/`, `configs/`, `docs/`, `scripts/`,
the build files. Our only file in this tree is the configuration, `include/mbedtls/mbedtls_config.h` (it replaces the
upstream default): client only, TLS 1.2 and 1.3, AES-128-GCM with ECDHE, ECDSA P-256 / P-384 and RSA (PKCS#1 v1.5 and
PSS), the X.509 chain check, no server, no file system, no platform entropy (the DRBG is seeded from the host's generator,
`trng.h`). Every option has its reason beside it.

The compile needs `vendor/mbedtls/include` on the include path (`APP_EXTRA` of `ci/lib.sh` `link_host_app`; the Mac tests
of `tests/hostapp/https/build.sh`).

Renew: unpack the new 3.6 release, check its sha256 against the release's file, replace `include/` and `library/` and
`LICENSE` (leave out the three build files as above), keep our `mbedtls_config.h`, and diff upstream's default
configuration of the old and new release for options that were renamed or added. If a module was added or dropped,
change the `https_tls_*.c` wrappers and the library `https` of `host/app/sdk.toml` with it. Then
`tests/hostapp/run_https.sh` and `tests/hostapp/run_https_net.sh`, and this table.
