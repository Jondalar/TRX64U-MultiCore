# The mbedTLS 3.6.8 modules of registry.u2a (T239.4.2 P1, D9): one src/https_tls_<module>.c each, which includes vendor/mbedtls/library/<module>.c (one object per
# module: PSA's static names collide in a single file). The configuration is vendor/mbedtls/include/mbedtls/mbedtls_config.h. tests/hostapp/https/build.sh compiles
# the same list on the Mac.
TLS_CSRCS = https_tls_aes.c https_tls_asn1parse.c https_tls_asn1write.c https_tls_bignum.c https_tls_bignum_core.c https_tls_cipher.c \
            https_tls_cipher_wrap.c https_tls_constant_time.c https_tls_ctr_drbg.c https_tls_ecdh.c https_tls_ecdsa.c https_tls_ecp.c \
            https_tls_ecp_curves.c https_tls_entropy.c https_tls_gcm.c https_tls_hkdf.c https_tls_md.c https_tls_mps_reader.c https_tls_oid.c \
            https_tls_pk.c https_tls_pk_ecc.c https_tls_pk_wrap.c https_tls_pkparse.c https_tls_platform.c https_tls_platform_util.c \
            https_tls_psa_crypto.c https_tls_psa_crypto_aead.c https_tls_psa_crypto_cipher.c https_tls_psa_crypto_client.c \
            https_tls_psa_crypto_driver_wrappers_no_static.c https_tls_psa_crypto_ecp.c https_tls_psa_crypto_hash.c https_tls_psa_crypto_mac.c \
            https_tls_psa_crypto_rsa.c https_tls_psa_crypto_slot_management.c https_tls_psa_util.c https_tls_rsa.c https_tls_rsa_alt_helpers.c \
            https_tls_sha256.c https_tls_sha512.c https_tls_ssl_ciphersuites.c https_tls_ssl_client.c https_tls_ssl_msg.c https_tls_ssl_tls.c \
            https_tls_ssl_tls12_client.c https_tls_ssl_tls13_client.c https_tls_ssl_tls13_generic.c https_tls_ssl_tls13_keys.c https_tls_x509.c \
            https_tls_x509_crt.c
