/* T330 S5: the mbedTLS configuration of the AES-GCM block's test: the registry app's (vendor/mbedtls/include/mbedtls/mbedtls_config.h) AES and GCM, but with the
 * 192/256-bit keys left in, so that a test can show an AES-256 context staying on the software path. */
#define MBEDTLS_AES_C
#define MBEDTLS_AES_FEWER_TABLES
#define MBEDTLS_BLOCK_CIPHER_NO_DECRYPT
#define MBEDTLS_GCM_C
#define MBEDTLS_CIPHER_C
#define MBEDTLS_PLATFORM_C
#define MBEDTLS_PLATFORM_MEMORY
#define MBEDTLS_NO_PLATFORM_ENTROPY
