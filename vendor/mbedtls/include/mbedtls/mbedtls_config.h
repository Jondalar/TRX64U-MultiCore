/*
 * mbedtls_config.h - the configuration of mbedTLS in the TRX64 host app (T239.4.2 P1, P3; T239.4 D4).
 *
 * This file replaces the release's default configuration (the one file of vendor/mbedtls that is ours, vendor/mbedtls/README.md).
 * What it builds: a TLS client, no server; TLS 1.2 and TLS 1.3; the cipher suites GitHub's hosts negotiate (measured 2026-12-18,
 * T239.4.2 section 5): TLS1-3-AES-128-GCM-SHA256, and for TLS 1.2 ECDHE-ECDSA-AES128-GCM-SHA256 (github.com, api.github.com) and
 * ECDHE-RSA-AES128-GCM-SHA256 (release-assets.githubusercontent.com, objects.githubusercontent.com, RSA only); the key exchange on
 * secp256r1; the X.509 chain check against roots given as DER (https_roots.h): ECDSA on secp256r1 and secp384r1 (the Sectigo and
 * USERTrust ECC chain), RSA with PKCS#1 v1.5 and PSS (the Let's Encrypt chain, and the RSA-PSS signature a TLS 1.3 server makes).
 * No file system, no sockets of mbedTLS's own (the host gives its own send and receive), no PEM, no debug, no error strings.
 * Entropy: only the true random generator of the host gateware (mbedtls_hardware_poll in host/app/lib/https.cc, T239.4.2 P3).
 * The time: the board's wall clock (mbedtls_platform_set_time, mbedtls_ms_time, mbedtls_platform_gmtime_r in https.cc).
 *
 * SPDX-License-Identifier: Apache-2.0 OR GPL-2.0-or-later (the licence of the file it replaces)
 */
#ifndef TRX64_MBEDTLS_CONFIG_H
#define TRX64_MBEDTLS_CONFIG_H

/* ---- the platform ---- */
#define MBEDTLS_HAVE_TIME                     /* certificates are checked against the clock */
#define MBEDTLS_HAVE_TIME_DATE
#define MBEDTLS_PLATFORM_C
#define MBEDTLS_PLATFORM_TIME_ALT             /* https.cc: mbedtls_platform_set_time() with the board's UTC clock (the base's time() is a constant) */
#define MBEDTLS_PLATFORM_MS_TIME_ALT          /* https.cc: mbedtls_ms_time() */
#define MBEDTLS_PLATFORM_GMTIME_R_ALT         /* https.cc: mbedtls_platform_gmtime_r(), no libc time zone */
#define MBEDTLS_NO_PLATFORM_ENTROPY           /* no /dev/urandom, no getrandom */
#define MBEDTLS_ENTROPY_HARDWARE_ALT          /* https.cc: mbedtls_hardware_poll() reads trng_read() and nothing else */
#define MBEDTLS_PSA_CRYPTO_EXTERNAL_RNG       /* https.cc: mbedtls_psa_external_get_random(): PSA draws from the one CTR_DRBG */
#define MBEDTLS_DEPRECATED_REMOVED

/* ---- symmetric crypto and hashes ---- */
#define MBEDTLS_AES_C
#define MBEDTLS_AES_FEWER_TABLES              /* 2 KiB of tables, made at the first use (bss, not in the image) */
#define MBEDTLS_AES_ONLY_128_BIT_KEY_LENGTH   /* AES-128-GCM and a CTR_DRBG with a 128-bit key */
#define MBEDTLS_BLOCK_CIPHER_NO_DECRYPT       /* GCM and CTR_DRBG only encrypt with the block cipher */
#define MBEDTLS_GCM_C
#define MBEDTLS_CIPHER_C
#define MBEDTLS_MD_C
#define MBEDTLS_SHA256_C
#define MBEDTLS_SHA256_SMALLER
#define MBEDTLS_SHA384_C                      /* the signatures of the Sectigo ECC chain (ecdsa-with-SHA384) */
#define MBEDTLS_SHA512_C                      /* sha512.c carries SHA-384; also the entropy accumulator */
#define MBEDTLS_SHA512_SMALLER
#define MBEDTLS_HKDF_C                        /* the TLS 1.3 key schedule (PSA HKDF) */

/* ---- random ---- */
#define MBEDTLS_ENTROPY_C
#define MBEDTLS_CTR_DRBG_C
#define MBEDTLS_CTR_DRBG_USE_128_BIT_KEY

/* ---- public key ---- */
#define MBEDTLS_BIGNUM_C
#define MBEDTLS_MPI_MAX_SIZE 512              /* RSA 4096 (ISRG Root X1) */
#define MBEDTLS_MPI_WINDOW_SIZE 2             /* stays 2 (T331 P1, #437): mbedtls_mpi_exp_mod uses a window only for an exponent of more than 79 bits (bignum_core.c); the RSA checks here are public ones (e = 65537, 17 bits): no effect, only the private-key operations would gain */
#define MBEDTLS_ECP_C
#define MBEDTLS_ECP_DP_SECP256R1_ENABLED      /* the key exchange; ECDSA of the github.com leaf and of Sectigo DV E36 */
#define MBEDTLS_ECP_DP_SECP384R1_ENABLED      /* ECDSA of Sectigo Root E46 and USERTrust ECC */
#define MBEDTLS_ECP_NIST_OPTIM                /* the NIST reduction: no software division per multiplication (rv32im -mno-div) */
/* T331 P1 (#437): the window of the comb method for a point that is not G (ecp.c ecp_pick_window_size: w = 4 for P-256, 5 for P-384, never above this).
   Cost model of ecp.c (10*d*w + 18*2^(w-1) + 11*d + 7*w field multiplications, d = bits/w): P-256 w=2 4018, w=4 3436 (-14 %); P-384 w=2 6002, w=4 5068, w=5 5020.
   4 is P-256's optimum and 1 % off P-384's, with half the table of 5. Heap, only during one multiplication: 2^(w-1) points of three MPIs, about 1.4 KiB (P-256)
   and 1.8 KiB (P-384) with the allocation headers at w=4, against 0.3 KiB at w=2; freed again at its end. */
#define MBEDTLS_ECP_WINDOW_SIZE 4
/* T331 P1 (#437): the multiplication of G (the key exchange's key pair, u1*G of every ECDSA check) uses the precomputed tables of ecp_curves.c, and ignores the
   window above: w = 5 for P-256 (secp256r1_T, 16 points, 52 steps of the comb) and w = 6 for P-384 (secp384r1_T, 32 points), no table to build, no heap for it.
   Image: about 1.6 KiB (P-256) + 4.2 KiB (P-384) = 5.8 KiB of read-only data (a point is 3 MPIs of 12 bytes plus its X and Y), nothing else is enabled. Cost model: P-256
   4018 -> 3207 field multiplications for a G multiplication (-20 %), P-384 6002 -> 4586 (-24 %). */
#define MBEDTLS_ECP_FIXED_POINT_OPTIM 1
#define MBEDTLS_ECDH_C
#define MBEDTLS_ECDSA_C
#define MBEDTLS_RSA_C
#define MBEDTLS_PKCS1_V15                     /* sha256WithRSAEncryption of the Let's Encrypt chain */
#define MBEDTLS_PKCS1_V21                     /* rsa_pss_rsae_sha256 of a TLS 1.3 CertificateVerify */
#define MBEDTLS_PK_C
#define MBEDTLS_PK_PARSE_C
#define MBEDTLS_ASN1_PARSE_C
#define MBEDTLS_ASN1_WRITE_C
#define MBEDTLS_OID_C

/* ---- X.509 ---- */
#define MBEDTLS_X509_USE_C
#define MBEDTLS_X509_CRT_PARSE_C
#define MBEDTLS_X509_REMOVE_INFO              /* no certificate printing; https.cc names the verify flags itself */
#define MBEDTLS_X509_RSASSA_PSS_SUPPORT       /* without it a TLS 1.3 client offers no rsa_pss_rsae_* (ssl_tls.c), and an RSA-only host fails the handshake */

/* ---- PSA (TLS 1.3 needs it) ---- */
#define MBEDTLS_PSA_CRYPTO_C
#define MBEDTLS_PSA_KEY_SLOT_COUNT 8

/* ---- TLS ---- */
#define MBEDTLS_SSL_TLS_C
#define MBEDTLS_SSL_CLI_C
#define MBEDTLS_SSL_PROTO_TLS1_2
#define MBEDTLS_SSL_PROTO_TLS1_3
#define MBEDTLS_KEY_EXCHANGE_ECDHE_ECDSA_ENABLED
#define MBEDTLS_KEY_EXCHANGE_ECDHE_RSA_ENABLED
#define MBEDTLS_SSL_TLS1_3_KEY_EXCHANGE_MODE_EPHEMERAL_ENABLED
#define MBEDTLS_SSL_TLS1_3_KEY_EXCHANGE_MODE_PSK_EPHEMERAL_ENABLED  /* T239.4.2 D11: a kept ticket resumes (psk_dhe_ke): no certificate chain, still ECDHE */
#define MBEDTLS_SSL_TLS1_3_COMPATIBILITY_MODE    /* the middlebox compatibility mode of RFC 8446 D.4 */
#define MBEDTLS_SSL_SESSION_TICKETS              /* T239.4.2 D11: a TLS 1.3 server's NewSessionTicket is kept (https.cc) and resumes the next connection */
#define MBEDTLS_SSL_KEEP_PEER_CERTIFICATE        /* TLS 1.3 requires it */
#define MBEDTLS_SSL_SERVER_NAME_INDICATION       /* GitHub's hosts pick their certificate by SNI */
#define MBEDTLS_SSL_EXTENDED_MASTER_SECRET
#define MBEDTLS_SSL_IN_CONTENT_LEN 16384         /* a server sends records of up to 16 KiB */
#define MBEDTLS_SSL_OUT_CONTENT_LEN 4096         /* the request with a redirect URL of about 1.4 KiB */
#define MBEDTLS_SSL_CIPHERSUITES \
    MBEDTLS_TLS1_3_AES_128_GCM_SHA256, \
    MBEDTLS_TLS_ECDHE_ECDSA_WITH_AES_128_GCM_SHA256, \
    MBEDTLS_TLS_ECDHE_RSA_WITH_AES_128_GCM_SHA256

#endif /* TRX64_MBEDTLS_CONFIG_H */
