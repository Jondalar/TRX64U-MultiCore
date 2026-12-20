// T330 S5: the driver of the host's AES-GCM block (apps/registry/src/trx_crypto.c) and the hooks in vendor/mbedtls/library/aes.c and gcm.c, against a C model of the block
// (crypto/crypto_model.h). Results with the block present and absent must equal the published ones (FIPS-197 C.1, SP 800-38A F.1.1 and F.1.5, the GCM spec's test
// cases 2, 3, 4 and 14). Built and run by tests/hostapp/run_crypto.sh.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "crypto/crypto_model.h"

static blk_t M;
#define TRX_CRYPTO_TEST
#define TRX_RD8(off)    blk_rd(&M, (off))
#define TRX_WR8(off, v) blk_wr(&M, (off), (v))
#define TRX_RD_CAPS2()  (M.caps2)
#include "trx_crypto.c"
#include "mbedtls/aes.h"
#include "mbedtls/gcm.h"

static int fails;
static void check(int ok, const char *what) { printf("%s %s\n", ok ? "PASS" : "FAIL", what); if (!ok) fails++; }

static size_t unhex(const char *s, uint8_t *o)
{
    size_t n = strlen(s) / 2;
    for (size_t i = 0; i < n; i++) { unsigned v; sscanf(s + 2*i, "%2x", &v); o[i] = (uint8_t) v; }
    return n;
}

typedef struct { const char *name, *key, *iv, *aad, *pt, *ct, *tag; } gcmv_t;
static const char TC3_P[] = "d9313225f88406e5a55909c5aff5269a86a7a9531534f7da2e4c303d8a318a721c3c0c95956809532fcf0e2449a6b525b16aedf5aa0de657ba637b391aafd255";
static const char TC3_C[] = "42831ec2217774244b7221b784d0d49ce3aa212f2c02a4e035c17e2329aca12e21d514b25466931c7d8f6a5aac84aa051ba30b396a0aac973d58e091473f5985";
static const gcmv_t V[] = {
    { "GCM test case 2", "00000000000000000000000000000000", "000000000000000000000000", "", "00000000000000000000000000000000",
      "0388dace60b6a392f328c2b971b2fe78", "ab6e47d42cec13bdf53a67b21257bddf" },
    { "GCM test case 3", "feffe9928665731c6d6a8f9467308308", "cafebabefacedbaddecaf888", "", TC3_P, TC3_C, "4d5c2af327cd64a62cf35abd2ba6fab4" },
    { "GCM test case 4", "feffe9928665731c6d6a8f9467308308", "cafebabefacedbaddecaf888", "feedfacedeadbeeffeedfacedeadbeefabaddad2",
      "d9313225f88406e5a55909c5aff5269a86a7a9531534f7da2e4c303d8a318a721c3c0c95956809532fcf0e2449a6b525b16aedf5aa0de657ba637b39",
      "42831ec2217774244b7221b784d0d49ce3aa212f2c02a4e035c17e2329aca12e21d514b25466931c7d8f6a5aac84aa051ba30b396a0aac973d58e091", "5bc94fbc3221a5db94fae95ae7121a47" },
    { "GCM test case 14 (AES-256)", "0000000000000000000000000000000000000000000000000000000000000000", "000000000000000000000000", "", "00000000000000000000000000000000",
      "cea7403d4d606b6e074ec5d3baf39d18", "d0d1c8a799996bf0265b98b5d48ab919" },
};

// one vector through crypt_and_tag and auth_decrypt on an existing context; 1 = both equal the published values
static int gcm_run(mbedtls_gcm_context *g, const gcmv_t *v)
{
    uint8_t iv[16], aad[32], pt[96], ct[96], tag[16], want_ct[96], want_tag[16], back[96];
    size_t ivl = unhex(v->iv, iv), al = unhex(v->aad, aad), n = unhex(v->pt, pt);
    unhex(v->ct, want_ct); unhex(v->tag, want_tag);
    if (mbedtls_gcm_crypt_and_tag(g, MBEDTLS_GCM_ENCRYPT, n, iv, ivl, aad, al, pt, ct, 16, tag) != 0) return 0;
    if (memcmp(ct, want_ct, n) != 0 || memcmp(tag, want_tag, 16) != 0) return 0;
    if (mbedtls_gcm_auth_decrypt(g, n, iv, ivl, aad, al, tag, 16, ct, back) != 0) return 0;
    return memcmp(back, pt, n) == 0;
}

static int gcm_vec(const gcmv_t *v)
{
    uint8_t key[32];
    mbedtls_gcm_context g;
    size_t kl = unhex(v->key, key);
    int ok;
    mbedtls_gcm_init(&g);
    ok = mbedtls_gcm_setkey(&g, MBEDTLS_CIPHER_ID_AES, key, (unsigned) kl * 8) == 0 && gcm_run(&g, v);
    mbedtls_gcm_free(&g);
    return ok;
}

static int ecb_vec(const char *key, const char *pt, const char *ct)
{
    uint8_t k[32], p[16], c[16], o[16];
    mbedtls_aes_context a;
    size_t kl = unhex(key, k);
    unhex(pt, p); unhex(ct, c);
    mbedtls_aes_init(&a);
    int ok = mbedtls_aes_setkey_enc(&a, k, (unsigned) kl * 8) == 0 && mbedtls_aes_crypt_ecb(&a, MBEDTLS_AES_ENCRYPT, p, o) == 0 && memcmp(o, c, 16) == 0;
    mbedtls_aes_free(&a);
    return ok;
}

// everything, with the block present (hw = 1) or absent (0); prefix names the path in every line
static void suite(int hw, const char *path)
{
    char nm[160];
    long a0, g0;
    memset(&M, 0, sizeof M);
    M.caps2 = hw ? 0x06 : 0x02;   // b1 BUILD is there in the host; b2 the AES-GCM block
    M.busy_polls = 3;
    trx_crypto_reset();
    check(trx_crypto_present() == hw, (snprintf(nm, sizeof nm, "%s: probe says %s", path, hw ? "present" : "absent"), nm));

    a0 = M.aes_ops;
    snprintf(nm, sizeof nm, "%s: AES-128 FIPS-197 C.1", path);
    check(ecb_vec("000102030405060708090a0b0c0d0e0f", "00112233445566778899aabbccddeeff", "69c4e0d86a7b0430d8cdb78070b4c55a"), nm);
    static const char *f11[4][2] = {
        { "6bc1bee22e409f96e93d7e117393172a", "3ad77bb40d7a3660a89ecaf32466ef97" }, { "ae2d8a571e03ac9c9eb76fac45af8e51", "f5d3d58503b9699de785895a96fdbaaf" },
        { "30c81c46a35ce411e5fbc1191a0a52ef", "43b1cd7f598ece23881b00e3ed030688" }, { "f69f2445df4f9b17ad2b417be66c3710", "7b0c785e27e8ad3f8223207104725dd4" } };
    for (int i = 0; i < 4; i++) {
        snprintf(nm, sizeof nm, "%s: AES-128 SP 800-38A F.1.1 block %d", path, i + 1);
        check(ecb_vec("2b7e151628aed2a6abf7158809cf4f3c", f11[i][0], f11[i][1]), nm);
    }
    check(hw ? M.aes_ops - a0 >= 5 : M.aes_ops == 0, (snprintf(nm, sizeof nm, "%s: the AES blocks %s the block", path, hw ? "went through" : "did not touch"), nm));

    for (size_t i = 0; i < sizeof V / sizeof V[0]; i++) {
        if (i == 3) {   // AES-256: the AES blocks stay in software, the GHASH may use the block
            a0 = M.aes_ops;
            snprintf(nm, sizeof nm, "%s: %s", path, V[i].name);
            check(gcm_vec(&V[i]), nm);
            check(M.aes_ops == a0, (snprintf(nm, sizeof nm, "%s: AES-256 context made no AES block start", path), nm));
            check(ecb_vec("603deb1015ca71be2b73aef0857d77811f352c073b6108d72d9810a30914dff4", "6bc1bee22e409f96e93d7e117393172a", "f3eed1bdb5d2a03c064b5a7e3db181f8") && M.aes_ops == a0,
                  (snprintf(nm, sizeof nm, "%s: AES-256 SP 800-38A F.1.5 in software", path), nm));
            continue;
        }
        g0 = M.gh_ops;
        snprintf(nm, sizeof nm, "%s: %s", path, V[i].name);
        check(gcm_vec(&V[i]), nm);
        check(hw ? M.gh_ops > g0 : M.gh_ops == 0, (snprintf(nm, sizeof nm, "%s: %s GHASH %s the block", path, V[i].name, hw ? "through" : "not through"), nm));
    }

    // a key switch between two contexts (two directions): setkey A, setkey B, then alternate
    {
        mbedtls_gcm_context ga, gb;
        uint8_t k2[16], k3[16];
        int ok = 1;
        unhex(V[0].key, k2); unhex(V[1].key, k3);
        mbedtls_gcm_init(&ga); mbedtls_gcm_init(&gb);
        ok &= mbedtls_gcm_setkey(&ga, MBEDTLS_CIPHER_ID_AES, k2, 128) == 0;
        ok &= mbedtls_gcm_setkey(&gb, MBEDTLS_CIPHER_ID_AES, k3, 128) == 0;
        for (int r = 0; r < 3; r++) { ok &= gcm_run(&ga, &V[0]); ok &= gcm_run(&gb, &V[1]); ok &= gcm_run(&gb, &V[2]); ok &= gcm_run(&ga, &V[0]); }
        mbedtls_gcm_free(&ga); mbedtls_gcm_free(&gb);
        check(ok, (snprintf(nm, sizeof nm, "%s: key switch between two contexts, test cases 2, 3, 4 alternating", path), nm));
    }

    if (hw) {
        // KEY and GH are written only when they differ: the same context twice moves no key bytes, a switch moves 16
        mbedtls_gcm_context g;
        uint8_t k[16], iv[12] = { 0 }, p[16] = { 0 }, c[16], t[16];
        long kb, gb2;
        unhex(V[1].key, k);
        mbedtls_gcm_init(&g);
        mbedtls_gcm_setkey(&g, MBEDTLS_CIPHER_ID_AES, k, 128);
        mbedtls_gcm_crypt_and_tag(&g, MBEDTLS_GCM_ENCRYPT, 16, iv, 12, NULL, 0, p, c, 16, t);
        kb = M.key_bytes; gb2 = M.gh_bytes;
        mbedtls_gcm_crypt_and_tag(&g, MBEDTLS_GCM_ENCRYPT, 16, iv, 12, NULL, 0, p, c, 16, t);
        check(M.key_bytes == kb && M.gh_bytes == gb2, "present: an unchanged key and H are not written again");
        mbedtls_gcm_free(&g);

        // the block stops answering after the probe: the transfer goes on in software
        M.stuck = 1;
        snprintf(nm, sizeof nm, "present: block stuck busy, test case 4 still correct (software AES, bitwise GHASH)");
        check(gcm_vec(&V[2]), nm);
        M.stuck = 0;
    } else {
        check(M.key_bytes == 0 && M.gh_bytes == 0, "absent: no byte written to the page");
    }
}

int main(void)
{
    suite(1, "block present");
    suite(0, "block absent");

    // CAPS2 bit 2 set but the block computes a wrong block: the probe refuses it
    memset(&M, 0, sizeof M);
    M.caps2 = 0x06; M.broken = 1;
    trx_crypto_reset();
    check(trx_crypto_present() == 0, "CAPS2 b2 set, block wrong: probe says absent");
    check(gcm_vec(&V[1]), "CAPS2 b2 set, block wrong: test case 3 correct in software");

    printf(fails ? "test_crypto: %d FAILED\n" : "test_crypto: ok\n", fails);
    return fails != 0;
}
