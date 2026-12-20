// T330 D6: the driver of the host's ECC block (apps/registry/src/trx_ecc.c) and the hook in vendor/mbedtls/library/ecp.c, against a C model of the block
// (crypto/ecc_model.h). The block's k * P must equal mbedTLS's software result for both curves, ECDSA verify (RFC 6979 A.2.5 and A.2.6 signatures) and ECDH
// must pass through the hook, and with the block absent, wrong or stuck the software path answers. Built and run by tests/hostapp/run_ecc.sh.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define MBEDTLS_ALLOW_PRIVATE_ACCESS
#include "crypto/ecc_model.h"

static ecc_t M;
#define TRX_ECC_TEST
#define TRX_RD8(off)    ecc_rd(&M, (off))
#define TRX_WR8(off, v) ecc_wr(&M, (off), (v))
#define TRX_RD_CAPS2()  (M.caps2)
#include "trx_ecc.c"
#include "mbedtls/ecp.h"
#include "mbedtls/ecdsa.h"
#include "mbedtls/ecdh.h"
#include "mbedtls/bignum.h"

static int fails;
static void check(int ok, const char *what) { printf("%s %s\n", ok ? "PASS" : "FAIL", what); if (!ok) fails++; }

static uint64_t rs = 0x9e3779b97f4a7c15ull;
static int rng(void *ctx, unsigned char *o, size_t n)
{
    (void) ctx;
    for (size_t i = 0; i < n; i++) { rs ^= rs << 13; rs ^= rs >> 7; rs ^= rs << 17; o[i] = (unsigned char) (rs >> 24); }
    return 0;
}

static long total_ops(void) { return M.ops[0] + M.ops[1] + M.ops[2]; }
static void block(int present) { M.caps2 = present ? 0x08 : 0; trx_ecc_reset(); }

// R = m * P with the block (as set up) or in software
static int mul(mbedtls_ecp_group *g, mbedtls_ecp_point *R, const mbedtls_mpi *m, const mbedtls_ecp_point *P)
{
    return mbedtls_ecp_mul(g, R, m, P, rng, NULL);
}

static int sw_mul(mbedtls_ecp_group *g, mbedtls_ecp_point *R, const mbedtls_mpi *m, const mbedtls_ecp_point *P)
{
    uint8_t c = M.caps2;
    int r;
    block(0);
    r = mul(g, R, m, P);
    M.caps2 = c;
    trx_ecc_reset();
    return r;
}

static int same(const mbedtls_ecp_point *a, const mbedtls_ecp_point *b)
{
    return mbedtls_mpi_cmp_mpi(&a->X, &b->X) == 0 && mbedtls_mpi_cmp_mpi(&a->Y, &b->Y) == 0 && mbedtls_mpi_cmp_int(&a->Z, 1) == 0 && mbedtls_mpi_cmp_int(&b->Z, 1) == 0;
}

static void rand_scalar(mbedtls_mpi *m, const mbedtls_ecp_group *g)
{
    mbedtls_mpi_fill_random(m, (g->nbits + 7) / 8, rng, NULL);
    mbedtls_mpi_mod_mpi(m, m, &g->N);
    if (mbedtls_mpi_cmp_int(m, 0) == 0) mbedtls_mpi_lset(m, 1);
}

static void hexmpi(mbedtls_mpi *m, const char *h) { mbedtls_mpi_read_string(m, 16, h); }

// k * P for the edge scalars and 60 random ones, block vs software; returns the number of mismatches, ops of one random multiplication in *ops
static int compare_curve(mbedtls_ecp_group_id id, const char *name, long *ops_one)
{
    mbedtls_ecp_group g;
    mbedtls_ecp_point P, A, B;
    mbedtls_mpi m, t;
    int bad = 0, total = 0;
    mbedtls_ecp_group_init(&g); mbedtls_ecp_point_init(&P); mbedtls_ecp_point_init(&A); mbedtls_ecp_point_init(&B);
    mbedtls_mpi_init(&m); mbedtls_mpi_init(&t);
    mbedtls_ecp_group_load(&g, id);
    block(1);
    for (int i = 0; i < 4 + 60; i++) {
        long before;
        int r1, r2;
        if (i == 0) mbedtls_mpi_lset(&m, 1);
        else if (i == 1) mbedtls_mpi_lset(&m, 2);
        else if (i == 2) mbedtls_mpi_sub_int(&m, &g.N, 1);
        else if (i == 3) mbedtls_mpi_sub_int(&m, &g.N, 2);
        else rand_scalar(&m, &g);
        if (i < 4 && i % 2 == 0) mbedtls_ecp_copy(&P, &g.G);   // edge scalars on G and on a random point
        else { rand_scalar(&t, &g); sw_mul(&g, &P, &t, &g.G); }
        before = total_ops();
        r1 = mul(&g, &A, &m, &P);
        if (i == 10) *ops_one = total_ops() - before;
        if (total_ops() == before) { bad++; printf("     block unused at %d\n", i); }   // (k = 1 and n - 1 reach R0 = R1 in the ladder, see trx_ecc_mul: the block runs, the software path answers)
        r2 = sw_mul(&g, &B, &m, &P);
        total++;
        if (r1 || r2 || !same(&A, &B)) { bad++; printf("     mismatch at %d (r1 %d r2 %d)\n", i, r1, r2); }
    }
    printf("     %s: %d multiplications, %d mismatches\n", name, total, bad);
    mbedtls_ecp_group_free(&g); mbedtls_ecp_point_free(&P); mbedtls_ecp_point_free(&A); mbedtls_ecp_point_free(&B);
    mbedtls_mpi_free(&m); mbedtls_mpi_free(&t);
    return bad;
}

static int unhexb(const char *s, uint8_t *o) { int n = (int) strlen(s) / 2; for (int i = 0; i < n; i++) { unsigned v; sscanf(s + 2*i, "%2x", &v); o[i] = (uint8_t) v; } return n; }

typedef struct { mbedtls_ecp_group_id id; const char *name, *hash, *ux, *uy, *r, *s; } ecsig_t;
static const ecsig_t SIG[] = {
    { MBEDTLS_ECP_DP_SECP256R1, "P-256 SHA-256 \"sample\"", "af2bdbe1aa9b6ec1e2ade1d694f41fc71a831d0268e9891562113d8a62add1bf",
      "60FED4BA255A9D31C961EB74C6356D68C049B8923B61FA6CE669622E60F29FB6", "7903FE1008B8BC99A41AE9E95628BC64F2F1B20C2D7E9F5177A3C294D4462299",
      "EFD48B2AACB6A8FD1140DD9CD45E81D69D2C877B56AAF991C34D0EA84EAF3716", "F7CB1C942D657C41D436C7A1B6E29F65F3E900DBB9AFF4064DC4AB2F843ACDA8" },
    { MBEDTLS_ECP_DP_SECP384R1, "P-384 SHA-384 \"sample\"", "9a9083505bc92276aec4be312696ef7bf3bf603f4bbd381196a029f340585312313bca4a9b5b890efee42c77b1ee25fe",
      "EC3A4E415B4E19A4568618029F427FA5DA9A8BC4AE92E02E06AAE5286B300C64DEF8F0EA9055866064A254515480BC13",
      "8015D9B72D7D57244EA8EF9AC0C621896708A59367F9DFB9F54CA84B3F1C9DB1288B231C3AE0D4FE7344FD2533264720",
      "94EDBB92A5ECB8AAD4736E56C691916B3F88140666CE9FA73D64C4EA95AD133C81A648152E44ACF96E36DD1E80FABE46",
      "99EF4AEB15F178CEA1FE40DB2603138F130E740A19624526203B6351D0A3A94FA329C145786E679E7B82C71A38628AC8" },
};

static void verify_vectors(void)
{
    for (unsigned i = 0; i < sizeof SIG / sizeof SIG[0]; i++) {
        const ecsig_t *v = &SIG[i];
        mbedtls_ecp_group g;
        mbedtls_ecp_point Q;
        mbedtls_mpi r, s, r2;
        uint8_t h[48];
        int hl = unhexb(v->hash, h), ok, bad, sw;
        char what[96];
        long before;
        mbedtls_ecp_group_init(&g); mbedtls_ecp_point_init(&Q); mbedtls_mpi_init(&r); mbedtls_mpi_init(&s); mbedtls_mpi_init(&r2);
        mbedtls_ecp_group_load(&g, v->id);
        hexmpi(&Q.X, v->ux); hexmpi(&Q.Y, v->uy); mbedtls_mpi_lset(&Q.Z, 1);
        hexmpi(&r, v->r); hexmpi(&s, v->s);
        block(1);
        before = total_ops();
        ok = mbedtls_ecdsa_verify(&g, h, (size_t) hl, &Q, &r, &s) == 0;
        snprintf(what, sizeof what, "ECDSA verify, %s, through the block (%ld block operations)", v->name, total_ops() - before);
        check(ok && total_ops() > before, what);
        mbedtls_mpi_copy(&r2, &r); mbedtls_mpi_add_int(&r2, &r2, 1);
        before = total_ops();
        bad = mbedtls_ecdsa_verify(&g, h, (size_t) hl, &Q, &r2, &s) != 0;
        h[0] ^= 1;
        sw = mbedtls_ecdsa_verify(&g, h, (size_t) hl, &Q, &r, &s) != 0;
        snprintf(what, sizeof what, "ECDSA verify, %s, a changed signature and a changed hash fail", v->name);
        check(bad && sw && total_ops() > before, what);
        block(0);
        h[0] ^= 1;
        snprintf(what, sizeof what, "ECDSA verify, %s, without the block (software)", v->name);
        const long sw0 = total_ops();
        check(mbedtls_ecdsa_verify(&g, h, (size_t) hl, &Q, &r, &s) == 0 && total_ops() == sw0, what);
        mbedtls_ecp_group_free(&g); mbedtls_ecp_point_free(&Q); mbedtls_mpi_free(&r); mbedtls_mpi_free(&s); mbedtls_mpi_free(&r2);
    }
}

// ECDH: a key pair and a shared secret with the block equal the software ones for the same private keys
static void ecdh_test(mbedtls_ecp_group_id id, const char *name)
{
    mbedtls_ecp_group g;
    mbedtls_mpi da, db, za, zb, zs;
    mbedtls_ecp_point QA, QB, QS;
    char what[96];
    long before;
    mbedtls_ecp_group_init(&g); mbedtls_mpi_init(&da); mbedtls_mpi_init(&db); mbedtls_mpi_init(&za); mbedtls_mpi_init(&zb); mbedtls_mpi_init(&zs);
    mbedtls_ecp_point_init(&QA); mbedtls_ecp_point_init(&QB); mbedtls_ecp_point_init(&QS);
    mbedtls_ecp_group_load(&g, id);
    block(1);
    before = total_ops();
    mbedtls_ecdh_gen_public(&g, &da, &QA, rng, NULL);
    mbedtls_ecdh_gen_public(&g, &db, &QB, rng, NULL);
    mbedtls_ecdh_compute_shared(&g, &za, &QB, &da, rng, NULL);
    mbedtls_ecdh_compute_shared(&g, &zb, &QA, &db, rng, NULL);
    snprintf(what, sizeof what, "ECDH %s: both sides' shared secrets agree, through the block (%ld operations)", name, total_ops() - before);
    check(total_ops() > before && mbedtls_mpi_cmp_mpi(&za, &zb) == 0 && mbedtls_mpi_cmp_int(&za, 0) != 0, what);
    sw_mul(&g, &QS, &da, &g.G);
    snprintf(what, sizeof what, "ECDH %s: the public key equals the software d * G", name);
    check(same(&QS, &QA), what);
    {
        mbedtls_ecp_point S;
        mbedtls_ecp_point_init(&S);
        sw_mul(&g, &S, &da, &QB);
        mbedtls_mpi_copy(&zs, &S.X);
        snprintf(what, sizeof what, "ECDH %s: the shared secret equals the software one", name);
        check(mbedtls_mpi_cmp_mpi(&zs, &za) == 0, what);
        mbedtls_ecp_point_free(&S);
    }
    mbedtls_ecp_group_free(&g); mbedtls_mpi_free(&da); mbedtls_mpi_free(&db); mbedtls_mpi_free(&za); mbedtls_mpi_free(&zb); mbedtls_mpi_free(&zs);
    mbedtls_ecp_point_free(&QA); mbedtls_ecp_point_free(&QB); mbedtls_ecp_point_free(&QS);
}

// the block absent, wrong, or stuck: the multiplication is the software one and is right
static void fallback(const char *what, void (*setup)(void), int expect_ops)
{
    mbedtls_ecp_group g;
    mbedtls_ecp_point P, A, B;
    mbedtls_mpi m;
    int ok = 1;
    mbedtls_ecp_group_init(&g); mbedtls_ecp_point_init(&P); mbedtls_ecp_point_init(&A); mbedtls_ecp_point_init(&B); mbedtls_mpi_init(&m);
    for (int c = 0; c < 2; c++) {
        mbedtls_ecp_group_load(&g, c ? MBEDTLS_ECP_DP_SECP384R1 : MBEDTLS_ECP_DP_SECP256R1);
        for (int i = 0; i < 3; i++) {
            rand_scalar(&m, &g);
            sw_mul(&g, &P, &m, &g.G);
            rand_scalar(&m, &g);
            M.broken = M.stuck = 0; block(1);
            setup();
            if (mul(&g, &A, &m, &P) != 0) ok = 0;
            M.broken = M.stuck = 0;
            if (sw_mul(&g, &B, &m, &P) != 0 || !same(&A, &B)) ok = 0;
        }
    }
    M.broken = M.stuck = 0;
    check(ok, what);
    (void) expect_ops;
    mbedtls_ecp_group_free(&g); mbedtls_ecp_point_free(&P); mbedtls_ecp_point_free(&A); mbedtls_ecp_point_free(&B); mbedtls_mpi_free(&m);
}
static void set_absent(void) { M.caps2 = 0; trx_ecc_reset(); }
static void set_broken(void) { M.broken = 1; trx_ecc_reset(); }
static void set_stuck(void) { M.stuck = 1; trx_ecc_reset(); }
static void set_stuck_after_probe(void) { (void) trx_ecc_present(); M.stuck = 1; }

int main(void)
{
    long ops256 = 0, ops384 = 0, o1[3];
    int bad;
    M.busy_polls = 2;
    bad = compare_curve(MBEDTLS_ECP_DP_SECP256R1, "secp256r1", &ops256);
    check(bad == 0, "secp256r1: block k * P equals the software result (edge scalars 1, 2, n-1, n-2 and 60 random)");
    bad = compare_curve(MBEDTLS_ECP_DP_SECP384R1, "secp384r1", &ops384);
    check(bad == 0, "secp384r1: block k * P equals the software result (edge scalars 1, 2, n-1, n-2 and 60 random)");
    printf("     block operations per multiplication: P-256 %ld, P-384 %ld; in total so far: %ld products, %ld additions, %ld subtractions\n",
           ops256, ops384, M.ops[0], M.ops[1], M.ops[2]);
    check(M.wr_ignored == 0, "the driver never writes while the block is busy");
    verify_vectors();
    ecdh_test(MBEDTLS_ECP_DP_SECP256R1, "secp256r1");
    ecdh_test(MBEDTLS_ECP_DP_SECP384R1, "secp384r1");
    fallback("block absent (CAPS2 bit 3 clear): software answers, right", set_absent, 0);
    fallback("block returns a wrong probe value: software answers, right", set_broken, 0);
    fallback("block stuck busy at the probe: software answers, right", set_stuck, 0);
    fallback("block stuck after the probe (first operation never finishes): software answers, right", set_stuck_after_probe, 0);
    {   // after a stuck block the driver stays off
        block(1); (void) trx_ecc_present();
        M.stuck = 1;
        { mbedtls_ecp_group g; mbedtls_ecp_point R; mbedtls_mpi m; mbedtls_ecp_group_init(&g); mbedtls_ecp_point_init(&R); mbedtls_mpi_init(&m);
          mbedtls_ecp_group_load(&g, MBEDTLS_ECP_DP_SECP256R1); mbedtls_mpi_lset(&m, 5); mul(&g, &R, &m, &g.G);
          M.stuck = 0;
          o1[0] = total_ops();
          mul(&g, &R, &m, &g.G);
          check(trx_ecc_present() == 0 && total_ops() == o1[0], "a block that did not finish is off for good (the next multiplication starts no operation)");
          mbedtls_ecp_group_free(&g); mbedtls_ecp_point_free(&R); mbedtls_mpi_free(&m); }
    }
    printf(fails ? "test_ecc: %d FAILED\n" : "test_ecc: ok\n", fails);
    return fails != 0;
}
