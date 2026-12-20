// T330 D6: a C model of the ECC block's register page (the table in docs/specs/T330-host-crypto-copro.md section 5), written without a line of mbedTLS: the
// operand RAM of 16 slots of 48 bytes, N0, DST / A / B / CTRL, STATUS; Montgomery product (word-serial, with N0 as the block takes it), modular add and subtract on
// 32-bit words. Writes while the block is busy are ignored; a read of the operand RAM while it is busy returns 0xA5 so that a driver that does not poll shows it.
#pragma once
#include <stdint.h>
#include <string.h>

typedef struct {
    uint8_t caps2;                 // what the CAPS2 register reads
    int broken;                    // the block answers with a wrong product
    int stuck;                     // STATUS never goes idle
    int busy_polls;                // STATUS reads busy this many times after a start
    uint8_t ram[16 * 0x30];
    uint8_t n0[4], dst, a, b;
    int busy;
    long ops[3];                   // starts per operation (product, add, subtract)
    long wr_ignored;               // writes that came while busy
} ecc_t;

static void emdl_load(const uint8_t *src, uint32_t *w, int n)
{
    for (int i = 0; i < n; i++) w[i] = (uint32_t) src[4*i] | (uint32_t) src[4*i+1] << 8 | (uint32_t) src[4*i+2] << 16 | (uint32_t) src[4*i+3] << 24;
}

static void emdl_store(uint8_t *dst, const uint32_t *w, int n)
{
    for (int i = 0; i < n; i++) for (int j = 0; j < 4; j++) dst[4*i+j] = (uint8_t) (w[i] >> (8*j));
}

static int emdl_ge(const uint32_t *a, const uint32_t *b, int n)   // a >= b
{
    for (int i = n - 1; i >= 0; i--) if (a[i] != b[i]) return a[i] > b[i];
    return 1;
}

static uint32_t emdl_sub(uint32_t *r, const uint32_t *a, const uint32_t *b, int n)   // r = a - b, returns the borrow
{
    uint64_t br = 0;
    for (int i = 0; i < n; i++) { uint64_t d = (uint64_t) a[i] - b[i] - br; r[i] = (uint32_t) d; br = (d >> 32) & 1; }
    return (uint32_t) br;
}

static void emdl_run(ecc_t *e, int ctrl)
{
    int n = (ctrl & 4) ? 12 : 8, op = ctrl & 3;
    uint32_t a[12], b[12], p[12], r[12], n0;
    emdl_load(e->ram + 15 * 0x30, p, n);
    emdl_load(e->ram + (e->a & 15) * 0x30, a, n);
    emdl_load(e->ram + (e->b & 15) * 0x30, b, n);
    emdl_load(e->n0, &n0, 1);
    if (op == 0) {   // Montgomery product, CIOS: t = (t + a_i b + m p) / 2^32 per word of a
        uint32_t t[14] = { 0 };
        for (int i = 0; i < n; i++) {
            uint64_t c = 0, s;
            for (int j = 0; j < n; j++) { s = (uint64_t) t[j] + (uint64_t) a[i] * b[j] + c; t[j] = (uint32_t) s; c = s >> 32; }
            s = (uint64_t) t[n] + c; t[n] = (uint32_t) s; t[n+1] = (uint32_t) (s >> 32);
            uint32_t m = t[0] * n0;
            s = (uint64_t) t[0] + (uint64_t) m * p[0]; c = s >> 32;
            for (int j = 1; j < n; j++) { s = (uint64_t) t[j] + (uint64_t) m * p[j] + c; t[j-1] = (uint32_t) s; c = s >> 32; }
            s = (uint64_t) t[n] + c; t[n-1] = (uint32_t) s; c = s >> 32;
            t[n] = t[n+1] + (uint32_t) c; t[n+1] = 0;
        }
        if (t[n] || emdl_ge(t, p, n)) emdl_sub(r, t, p, n); else memcpy(r, t, 4 * n);
    } else if (op == 1) {
        uint64_t c = 0;
        for (int i = 0; i < n; i++) { uint64_t s = (uint64_t) a[i] + b[i] + c; r[i] = (uint32_t) s; c = s >> 32; }
        if (c || emdl_ge(r, p, n)) emdl_sub(r, r, p, n);
    } else if (op == 2) {
        if (emdl_sub(r, a, b, n)) {
            uint64_t c = 0;
            for (int i = 0; i < n; i++) { uint64_t s = (uint64_t) r[i] + p[i] + c; r[i] = (uint32_t) s; c = s >> 32; }
        }
    } else {
        memset(r, 0, sizeof r);
    }
    if (e->broken) r[0] ^= 1;
    emdl_store(e->ram + (e->dst & 15) * 0x30, r, n);
    e->ops[op < 3 ? op : 0]++;
}

static uint8_t ecc_rd(ecc_t *e, unsigned off)
{
    if (off < 0x300) return e->busy ? 0xA5 : e->ram[off];
    if (off == 0x308) {
        if (e->stuck) return 1;
        if (e->busy > 0) { e->busy--; return 1; }
        return 0;
    }
    return 0;
}

static void ecc_wr(ecc_t *e, unsigned off, uint8_t v)
{
    if (e->busy) { e->wr_ignored++; return; }
    if (off < 0x300) e->ram[off] = v;
    else if (off < 0x304) e->n0[off - 0x300] = v;
    else if (off == 0x304) e->dst = v & 15;
    else if (off == 0x305) e->a = v & 15;
    else if (off == 0x306) e->b = v & 15;
    else if (off == 0x307) { emdl_run(e, v); e->busy = e->busy_polls; }
}
