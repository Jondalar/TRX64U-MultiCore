// T330 S5: a C model of the AES-GCM block's register page (the table in docs/specs/T330-host-crypto-copro.md section 5), written without a line of mbedTLS: a
// textbook AES-128 (the S-box from the inverse in GF(2^8) and the affine map) and the bitwise GHASH product of SP 800-38D on two 64-bit words.
#pragma once
#include <stdint.h>
#include <string.h>

typedef struct {
    uint8_t caps2;                 // what the CAPS2 register reads
    int broken;                    // the AES block answers with a wrong block
    int stuck;                     // STATUS never goes idle
    int busy_polls;                // STATUS reads busy this many times after a start
    uint8_t key[16], din[16], dout[16], gh[16], gx[16], gy[16];
    int aes_busy, gh_busy;
    long aes_ops, gh_ops, key_bytes, gh_bytes;   // starts, and bytes written to KEY / GH
} blk_t;

static uint8_t mdl_sbox[256];
static int mdl_sbox_done;

static uint8_t mdl_xt(uint8_t a) { return (uint8_t) ((a << 1) ^ ((a & 0x80) ? 0x1b : 0)); }

static uint8_t mdl_mul(uint8_t a, uint8_t b)
{
    uint8_t r = 0;
    while (b) { if (b & 1) r ^= a; a = mdl_xt(a); b >>= 1; }
    return r;
}

static void mdl_init_sbox(void)
{
    if (mdl_sbox_done) return;
    for (int x = 0; x < 256; x++) {
        uint8_t inv = 0, s;
        if (x) for (int y = 1; y < 256; y++) if (mdl_mul((uint8_t) x, (uint8_t) y) == 1) { inv = (uint8_t) y; break; }
        s = inv;
        for (int i = 1; i <= 4; i++) s ^= (uint8_t) ((inv << i) | (inv >> (8 - i)));
        mdl_sbox[x] = s ^ 0x63;
    }
    mdl_sbox_done = 1;
}

static void mdl_aes128(const uint8_t key[16], const uint8_t in[16], uint8_t out[16])
{
    uint8_t rk[11][16], st[16], rcon = 1;
    mdl_init_sbox();
    memcpy(rk[0], key, 16);
    for (int r = 1; r <= 10; r++) {
        uint8_t t[4] = { mdl_sbox[rk[r-1][13]] ^ rcon, mdl_sbox[rk[r-1][14]], mdl_sbox[rk[r-1][15]], mdl_sbox[rk[r-1][12]] };
        rcon = mdl_xt(rcon);
        for (int i = 0; i < 16; i++) rk[r][i] = rk[r-1][i] ^ (i < 4 ? t[i] : rk[r][i-4]);
    }
    for (int i = 0; i < 16; i++) st[i] = in[i] ^ rk[0][i];
    for (int r = 1; r <= 10; r++) {
        uint8_t t[16];
        for (int i = 0; i < 16; i++) t[i] = mdl_sbox[st[i]];
        for (int c = 0; c < 4; c++) for (int j = 0; j < 4; j++) st[4*c + j] = t[4*((c + j) & 3) + j];   // ShiftRows
        if (r < 10) for (int c = 0; c < 4; c++) {
            uint8_t *p = st + 4*c, a0 = p[0], a1 = p[1], a2 = p[2], a3 = p[3];
            p[0] = mdl_xt(a0) ^ (mdl_xt(a1) ^ a1) ^ a2 ^ a3;
            p[1] = a0 ^ mdl_xt(a1) ^ (mdl_xt(a2) ^ a2) ^ a3;
            p[2] = a0 ^ a1 ^ mdl_xt(a2) ^ (mdl_xt(a3) ^ a3);
            p[3] = (mdl_xt(a0) ^ a0) ^ a1 ^ a2 ^ mdl_xt(a3);
        }
        for (int i = 0; i < 16; i++) st[i] ^= rk[r][i];
    }
    memcpy(out, st, 16);
}

static uint64_t mdl_be64(const uint8_t *p) { uint64_t v = 0; for (int i = 0; i < 8; i++) v = (v << 8) | p[i]; return v; }

// X * H, SP 800-38D algorithm 1: V = H; for bit i of X (bit 0 = top bit of byte 0): if set Z ^= V; V = V >> 1, and R = 0xE1 || 0^120 xored when a 1 fell out
static void mdl_ghash(const uint8_t h[16], const uint8_t x[16], uint8_t y[16])
{
    uint64_t vh = mdl_be64(h), vl = mdl_be64(h + 8), zh = 0, zl = 0;
    for (int i = 0; i < 128; i++) {
        if ((x[i >> 3] >> (7 - (i & 7))) & 1) { zh ^= vh; zl ^= vl; }
        int lsb = (int) (vl & 1);
        vl = (vl >> 1) | (vh << 63);
        vh >>= 1;
        if (lsb) vh ^= 0xE100000000000000ull;
    }
    for (int i = 0; i < 8; i++) { y[i] = (uint8_t) (zh >> (56 - 8*i)); y[8 + i] = (uint8_t) (zl >> (56 - 8*i)); }
}

static uint8_t blk_rd(blk_t *b, unsigned off)
{
    if (off >= 0x20 && off < 0x30) return b->dout[off - 0x20];
    if (off == 0x31) {
        uint8_t s = 0;
        if (b->stuck) return 3;
        if (b->aes_busy > 0) { b->aes_busy--; s |= 1; }
        if (b->gh_busy > 0) { b->gh_busy--; s |= 2; }
        return s;
    }
    if (off >= 0x60 && off < 0x70) return b->gy[off - 0x60];
    return 0;
}

static void blk_wr(blk_t *b, unsigned off, uint8_t v)
{
    if (off < 0x10) { b->key[off] = v; b->key_bytes++; }
    else if (off < 0x20) b->din[off - 0x10] = v;
    else if (off == 0x30) {
        if (v & 1) { mdl_aes128(b->key, b->din, b->dout); if (b->broken) b->dout[0] ^= 1; b->aes_busy = b->busy_polls; b->aes_ops++; }
        if (v & 2) { mdl_ghash(b->gh, b->gx, b->gy); b->gh_busy = b->busy_polls; b->gh_ops++; }
    }
    else if (off >= 0x40 && off < 0x50) { b->gh[off - 0x40] = v; b->gh_bytes++; }
    else if (off >= 0x50 && off < 0x60) b->gx[off - 0x50] = v;
}
