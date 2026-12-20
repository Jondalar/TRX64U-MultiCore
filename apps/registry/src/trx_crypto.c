// T330 D5: the driver of the AES-GCM block, see trx_crypto.h. The registers are bytes at 0x101AC000 + offset (the table in the spec); every access goes
// through TRX_RD8 / TRX_WR8, which a test defines before it includes this file to put a model behind the window.
#include "trx_crypto.h"
#include <string.h>

#ifndef TRX_RD8
#define TRX_CAPS2_ADDR 0x101A0005u
#define TRX_PAGE_ADDR  0x101AC000u
#define TRX_RD8(off)     (*(volatile uint8_t *) (uintptr_t) (TRX_PAGE_ADDR + (off)))
#define TRX_WR8(off, v)  (*(volatile uint8_t *) (uintptr_t) (TRX_PAGE_ADDR + (off)) = (uint8_t) (v))
#define TRX_RD_CAPS2()   (*(volatile uint8_t *) (uintptr_t) TRX_CAPS2_ADDR)
#endif

#define R_KEY   0x000
#define R_DIN   0x010
#define R_DOUT  0x020
#define R_CTRL  0x030
#define R_STAT  0x031
#define R_GH    0x040
#define R_GX    0x050
#define R_GY    0x060
#define CAPS2_AESGCM 0x04
#define POLL_MAX 100000   // the block takes tens of cycles; a bound only so that a dead page cannot hang the transfer

static int g_present = -1;   // -1 not probed
static uint8_t g_key[16], g_h[16];
static int g_key_ok, g_h_ok;

static void put(unsigned off, const uint8_t *p)
{
    for (unsigned i = 0; i < 16; i++) TRX_WR8(off + i, p[i]);
}

static void get(unsigned off, uint8_t *p)
{
    for (unsigned i = 0; i < 16; i++) p[i] = TRX_RD8(off + i);
}

static int run(unsigned start, unsigned busy)
{
    TRX_WR8(R_CTRL, start);
    for (long n = 0; n < POLL_MAX; n++)
        if (!(TRX_RD8(R_STAT) & busy)) return 0;
    return -1;
}

static int aes_raw(const uint8_t key[16], const uint8_t in[16], uint8_t out[16])
{
    if (!g_key_ok || memcmp(g_key, key, 16) != 0) {
        g_key_ok = 0;   // a failure between the write and the copy leaves it unknown
        put(R_KEY, key);
        memcpy(g_key, key, 16);
        g_key_ok = 1;
    }
    put(R_DIN, in);
    if (run(1, 1) != 0) return -1;
    get(R_DOUT, out);
    return 0;
}

int trx_crypto_present(void)
{
    if (g_present < 0) {
        static const uint8_t k[16] = { 0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 12, 13, 14, 15 };
        static const uint8_t p[16] = { 0x00, 0x11, 0x22, 0x33, 0x44, 0x55, 0x66, 0x77, 0x88, 0x99, 0xaa, 0xbb, 0xcc, 0xdd, 0xee, 0xff };
        static const uint8_t c[16] = { 0x69, 0xc4, 0xe0, 0xd8, 0x6a, 0x7b, 0x04, 0x30, 0xd8, 0xcd, 0xb7, 0x80, 0x70, 0xb4, 0xc5, 0x5a };   // FIPS-197 C.1
        uint8_t o[16];
        // CAPS2 bit 2 is "the CPU write path" in the trx_io of a core: the block must also compute before it is trusted
        g_present = (TRX_RD_CAPS2() & CAPS2_AESGCM) && aes_raw(k, p, o) == 0 && memcmp(o, c, 16) == 0;
    }
    return g_present;
}

int trx_aes128_encrypt(const uint8_t key[16], const uint8_t in[16], uint8_t out[16])
{
    return aes_raw(key, in, out);
}

int trx_ghash_mult(const uint8_t h[16], const uint8_t x[16], uint8_t y[16])
{
    if (!g_h_ok || memcmp(g_h, h, 16) != 0) {
        g_h_ok = 0;
        put(R_GH, h);
        memcpy(g_h, h, 16);
        g_h_ok = 1;
    }
    put(R_GX, x);
    if (run(2, 2) != 0) return -1;
    get(R_GY, y);
    return 0;
}

#ifdef TRX_CRYPTO_TEST
void trx_crypto_reset(void)
{
    g_present = -1;
    g_key_ok = g_h_ok = 0;
}
#endif
