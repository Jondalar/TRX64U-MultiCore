// T330 D6: the driver of the ECC block, see trx_ecc.h. The registers are bytes at 0x101AD000 + offset (the table in the spec); every access goes through
// TRX_RD8 / TRX_WR8, which a test defines before it includes this file to put a model behind the window.
#include "trx_ecc.h"
#include <string.h>

#ifndef TRX_RD8
#define TRX_CAPS2_ADDR 0x101A0005u
#define TRX_PAGE_ADDR  0x101AD000u
#define TRX_RD8(off)     (*(volatile uint8_t *) (uintptr_t) (TRX_PAGE_ADDR + (off)))
#define TRX_WR8(off, v)  (*(volatile uint8_t *) (uintptr_t) (TRX_PAGE_ADDR + (off)) = (uint8_t) (v))
#define TRX_RD_CAPS2()   (*(volatile uint8_t *) (uintptr_t) TRX_CAPS2_ADDR)
#endif

#define R_N0    0x300
#define R_DST   0x304
#define R_A     0x305
#define R_B     0x306
#define R_CTRL  0x307
#define R_STAT  0x308
#define SLOT(i) ((i) * 0x30)
#define CAPS2_ECC 0x08
#define POLL_MAX 100000   // an operation takes tens to hundreds of cycles; a bound only so that a dead page cannot hang the transfer
#define OP_MUL 0
#define OP_ADD 1
#define OP_SUB 2

// slot plan: 0-2 R0 (X, Y, Z), 3-5 R1; 6-8 and 9-13 scratch; 14 zero; 15 the modulus. Values are in the Montgomery domain from the load to the last step.
enum { S_R0 = 0, S_R1 = 3, S_O0 = 6, S_O1 = 7, S_O2 = 8, S_T0 = 9, S_T1 = 10, S_T2 = 11, S_T3 = 12, S_T4 = 13, S_ZERO = 14, S_P = 15 };

static int g_present = -1;      // -1 not probed, 0 no block (or a block that failed), 1 there
static unsigned g_words;        // the width of the modulus now in slot 15 (0: none)
static int g_dst = -1, g_a = -1, g_b = -1, g_ctrl = -1;   // what the registers hold: a repeated value is not written again
static int g_fail;              // an operation did not finish

static void put(unsigned slot, const uint8_t *p, unsigned n)
{
    for (unsigned i = 0; i < n; i++) TRX_WR8(SLOT(slot) + i, p[i]);
}

static void get(unsigned slot, uint8_t *p, unsigned n)
{
    for (unsigned i = 0; i < n; i++) p[i] = TRX_RD8(SLOT(slot) + i);
}

static void fail_forever(void)
{
    g_fail = 1;
    g_present = 0;
    g_words = 0;
    g_dst = g_a = g_b = g_ctrl = -1;
}

// dst = a (op) b; a failed or earlier failed operation makes every later one a no-op, the caller looks at g_fail once at the end
static void op(int what, unsigned dst, unsigned a, unsigned b)
{
    int ctrl = what | (g_words == 12 ? 4 : 0);
    if (g_fail) return;
    if ((int) dst != g_dst) { TRX_WR8(R_DST, dst); g_dst = (int) dst; }
    if ((int) a != g_a) { TRX_WR8(R_A, a); g_a = (int) a; }
    if ((int) b != g_b) { TRX_WR8(R_B, b); g_b = (int) b; }
    TRX_WR8(R_CTRL, ctrl);
    g_ctrl = ctrl;
    for (long n = 0; n < POLL_MAX; n++)
        if (!(TRX_RD8(R_STAT) & 1)) return;
    fail_forever();
}

#define MUL(d, a, b) op(OP_MUL, d, a, b)
#define ADD(d, a, b) op(OP_ADD, d, a, b)
#define SUB(d, a, b) op(OP_SUB, d, a, b)

static void load_modulus(unsigned nwords, const uint8_t *p)
{
    uint32_t p0 = (uint32_t) p[0] | (uint32_t) p[1] << 8 | (uint32_t) p[2] << 16 | (uint32_t) p[3] << 24, inv = p0;
    for (int i = 0; i < 5; i++) inv *= 2 - p0 * inv;   // p0 is odd: inv = p0^-1 mod 2^32 after five Newton steps
    inv = (uint32_t) 0 - inv;
    g_words = 0;   // unknown while it is being written
    put(S_P, p, 4 * nwords);
    for (int i = 0; i < 4; i++) TRX_WR8(R_N0 + i, inv >> (8 * i));
    g_words = nwords;
}

// A zero slot is needed: a copy is "x + 0"
static void copy3(unsigned d, unsigned s)
{
    for (unsigned i = 0; i < 3; i++) ADD(d + i, s + i, S_ZERO);
}

// Jacobian doubling (a = -3, dbl-2001-b) of the point in slots x, y, z, in place; scratch T0-T4. 24 operations.
static void dbl(unsigned x, unsigned y, unsigned z)
{
    MUL(S_T0, z, z);               // delta = Z^2
    MUL(S_T1, y, y);               // gamma = Y^2
    MUL(S_T2, x, S_T1);            // beta = X * gamma
    SUB(S_T3, x, S_T0);            // X - delta
    ADD(S_T4, x, S_T0);            // X + delta
    MUL(S_T3, S_T3, S_T4);
    ADD(S_T4, S_T3, S_T3);
    ADD(S_T3, S_T3, S_T4);         // alpha = 3 (X - delta) (X + delta)
    ADD(S_T4, y, z);
    MUL(S_T4, S_T4, S_T4);
    SUB(S_T4, S_T4, S_T1);
    SUB(z, S_T4, S_T0);            // Z3 = (Y + Z)^2 - gamma - delta
    MUL(x, S_T3, S_T3);            // alpha^2
    ADD(S_T2, S_T2, S_T2);
    ADD(S_T2, S_T2, S_T2);         // 4 beta
    SUB(x, x, S_T2);
    SUB(x, x, S_T2);               // X3 = alpha^2 - 8 beta
    SUB(S_T2, S_T2, x);
    MUL(S_T2, S_T3, S_T2);         // alpha (4 beta - X3)
    MUL(S_T1, S_T1, S_T1);
    ADD(S_T1, S_T1, S_T1);
    ADD(S_T1, S_T1, S_T1);
    ADD(S_T1, S_T1, S_T1);         // 8 gamma^2
    SUB(y, S_T2, S_T1);            // Y3
}

// Jacobian addition (add-2007-bl) R = P + Q of the points in slots P0.. and Q0.. into slots r.. (all distinct from the points'; the formula is not valid for P = +-Q,
// which the ladder does not reach for a scalar below n except for an input that is crafted for it). 29 operations plus 3 for the copy to r.
static void add_pts(unsigned r, unsigned p, unsigned q)
{
    unsigned x1 = p, y1 = p + 1, z1 = p + 2, x2 = q, y2 = q + 1, z2 = q + 2;
    MUL(S_T0, z1, z1);             // Z1Z1
    MUL(S_T1, z2, z2);             // Z2Z2
    MUL(S_T2, x1, S_T1);           // U1
    MUL(S_T3, x2, S_T0);           // U2
    MUL(S_O0, z2, S_T1);
    MUL(S_O0, y1, S_O0);           // S1
    MUL(S_O1, z1, S_T0);
    MUL(S_O1, y2, S_O1);           // S2
    SUB(S_T3, S_T3, S_T2);         // H
    SUB(S_O1, S_O1, S_O0);
    ADD(S_O1, S_O1, S_O1);         // r = 2 (S2 - S1)
    ADD(S_T4, S_T3, S_T3);
    MUL(S_T4, S_T4, S_T4);         // I = (2H)^2
    ADD(S_O2, z1, z2);
    MUL(S_O2, S_O2, S_O2);
    SUB(S_O2, S_O2, S_T0);
    SUB(S_O2, S_O2, S_T1);
    MUL(S_O2, S_O2, S_T3);         // Z3 = ((Z1 + Z2)^2 - Z1Z1 - Z2Z2) H
    MUL(S_T0, S_T3, S_T4);         // J = H I
    MUL(S_T2, S_T2, S_T4);         // V = U1 I
    MUL(S_T1, S_O1, S_O1);
    SUB(S_T1, S_T1, S_T0);
    SUB(S_T1, S_T1, S_T2);
    SUB(S_T1, S_T1, S_T2);         // X3 = r^2 - J - 2V
    SUB(S_T2, S_T2, S_T1);
    MUL(S_T2, S_O1, S_T2);         // r (V - X3)
    MUL(S_T0, S_O0, S_T0);
    ADD(S_T0, S_T0, S_T0);         // 2 S1 J
    SUB(S_T2, S_T2, S_T0);         // Y3
    ADD(r, S_T1, S_ZERO);
    ADD(r + 1, S_T2, S_ZERO);
    ADD(r + 2, S_O2, S_ZERO);
}

static unsigned sel(unsigned bit, unsigned a, unsigned b)   // bit ? b : a without a branch
{
    return a + ((b - a) & (0u - bit));
}

int trx_ecc_present(void)
{
    if (g_present < 0) {
        static const uint8_t p256[32] = { 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0xff, 0x00, 0x00, 0x00, 0x00,
                                          0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00, 0x01, 0x00, 0x00, 0x00, 0xff, 0xff, 0xff, 0xff };
        static const uint8_t a[32] = { 0xf0, 0xe1, 0xd2, 0xc3, 0xb4, 0xa5, 0x96, 0x87, 0x78, 0x69, 0x5a, 0x4b, 0x3c, 0x2d, 0x1e, 0x0f,
                                       0x10, 0x32, 0x54, 0x76, 0x98, 0xba, 0xdc, 0xfe, 0xef, 0xcd, 0xab, 0x89, 0x67, 0x45, 0x23, 0x01 };
        static const uint8_t b[32] = { 0x10, 0x32, 0x54, 0x76, 0x98, 0xba, 0xdc, 0xfe, 0xef, 0xcd, 0xab, 0x89, 0x67, 0x45, 0x23, 0x01,
                                       0xf0, 0xe1, 0xd2, 0xc3, 0xb4, 0xa5, 0x96, 0x87, 0x88, 0x79, 0x6a, 0x5b, 0x4c, 0x3d, 0x2e, 0x1f };
        static const uint8_t c[32] = { 0xfd, 0xe0, 0xd6, 0x01, 0x54, 0xe1, 0xe6, 0x64, 0xb9, 0xe6, 0x5a, 0xc6, 0x9f, 0xc6, 0xee, 0xad,
                                       0x7a, 0x42, 0x76, 0x5d, 0x60, 0xe7, 0x8b, 0x21, 0x31, 0x15, 0xaf, 0x94, 0xa7, 0x31, 0xb4, 0xe1 };   // a * b * 2^-256 mod p
        uint8_t o[32];
        g_fail = 0;
        g_dst = g_a = g_b = g_ctrl = -1;
        g_words = 0;
        g_present = 0;
        // CAPS2 bit 3 alone is not enough: the block must also compute before it is trusted
        if (TRX_RD_CAPS2() & CAPS2_ECC) {
            load_modulus(8, p256);
            put(0, a, 32);
            put(1, b, 32);
            g_present = 1;   // op() may switch it off again
            MUL(2, 0, 1);
            if (!g_fail) {
                get(2, o, 32);
                g_present = memcmp(o, c, 32) == 0;
            }
        }
    }
    return g_present;
}

int trx_ecc_mul(unsigned nwords, const uint8_t *p, const uint8_t *r2, const uint8_t *k,
                const uint8_t *px, const uint8_t *py, uint8_t *rx, uint8_t *ry)
{
    const unsigned n = 4 * nwords, nbits = 32 * nwords;
    uint8_t one[48], zero[48], e[48];
    unsigned i, borrow = 2;

    if ((nwords != 8 && nwords != 12) || !trx_ecc_present()) return -1;
    if (!((k[nbits >> 3] >> (nbits & 7)) & 1)) return -1;   // the top bit is what makes the number of steps fixed
    if (g_words != nwords) load_modulus(nwords, p);

    memset(one, 0, sizeof one);
    memset(zero, 0, sizeof zero);
    one[0] = 1;
    put(S_ZERO, zero, n);
    // into the Montgomery domain: x * R2 * R^-1 = x R
    put(S_O0, r2, n);
    put(S_R0, px, n);
    put(S_R0 + 1, py, n);
    MUL(S_R0, S_R0, S_O0);
    MUL(S_R0 + 1, S_R0 + 1, S_O0);
    put(S_O1, one, n);
    MUL(S_R0 + 2, S_O0, S_O1);     // Z = 1 * R = R mod p
    copy3(S_R1, S_R0);
    dbl(S_R1, S_R1 + 1, S_R1 + 2); // R0 = P, R1 = 2 P: the top bit of the scalar is the first step

    // the ladder: (R0, R1) = (2 R0, R0 + R1) for a 0 bit, (R0 + R1, 2 R1) for a 1: the same operations, only the slot numbers are chosen by the bit
    for (i = nbits; i-- > 0;) {
        unsigned bit = (k[i >> 3] >> (i & 7)) & 1;
        unsigned d = sel(bit, S_R0, S_R1), o = sel(bit, S_R1, S_R0);
        add_pts(o, S_R0, S_R1);    // the sum goes to the point that is not doubled
        dbl(d, d + 1, d + 2);
    }

    // z^-1 = z^(p - 2) by square and multiply, left to right, in slots T0 (the result) and T1 (the base); the exponent is public
    memcpy(e, p, n);
    for (i = 0; i < n && borrow; i++) {
        unsigned v = e[i];
        e[i] = (uint8_t) (v - borrow);
        borrow = v < borrow;
    }
    ADD(S_T1, S_R0 + 2, S_ZERO);
    ADD(S_T0, S_T1, S_ZERO);
    for (i = nbits - 1; i-- > 0;) {   // the top bit of p - 2 is set (both moduli have bit nbits-1 set): the result starts as the base
        MUL(S_T0, S_T0, S_T0);
        if ((e[i >> 3] >> (i & 7)) & 1) MUL(S_T0, S_T0, S_T1);
    }
    MUL(S_T1, S_T0, S_T0);                 // z^-2
    MUL(S_T0, S_T1, S_T0);                 // z^-3
    MUL(S_R0, S_R0, S_T1);
    MUL(S_R0 + 1, S_R0 + 1, S_T0);
    put(S_O1, one, n);
    MUL(S_R0, S_R0, S_O1);                 // out of the Montgomery domain: x R * 1 * R^-1
    MUL(S_R0 + 1, S_R0 + 1, S_O1);
    if (g_fail) return -1;
    get(S_R0, rx, n);
    get(S_R0 + 1, ry, n);
    // the addition formula yields Z = 0 for R0 = +-R1 (a scalar whose prefix is (n - 1) / 2, such as 1 and n - 1) and Z = 0 stays; the inverse of 0 is 0, so the
    // result is (0, 0), which is on no curve of ours (b != 0): the software path computes those
    for (i = 0; i < n; i++)
        if (rx[i] | ry[i]) return 0;
    return -1;
}

#ifdef TRX_ECC_TEST
void trx_ecc_reset(void)
{
    g_present = -1;
    g_words = 0;
    g_dst = g_a = g_b = g_ctrl = -1;
    g_fail = 0;
}
#endif
