// The GI SP0256-AL2 speech processor of the BeeTalker (sp0256.cc: ubee512's emulation, GPL-2.0-or-later). 10000 samples a second
// (3.12 MHz / 312), signed, about +-0xF8 at full level.
#ifndef COREAPP_SP0256_H
#define COREAPP_SP0256_H

#include <stdint.h>

#define SP0256_RATE 10000

struct lpc12_t {
    int      rpt, cnt;              // repeat counter, period down-counter
    uint32_t per, rng;              // period, random number generator
    int      amp;
    int16_t  f_coef[6];             // F0 .. F5
    int16_t  b_coef[6];             // B0 .. B5
    int16_t  z_data[6][2];          // the filter stages' delay elements
    uint8_t  r[16];                 // the encoded register set
    int      interp;
};

struct sp0256_t {
    lpc12_t        filt;            // 12-pole filter
    int            lrq;             // Load ReQuest: 0 while a command waits (busy)
    int            ald;             // Address LoaD
    int            pc;              // the microcontroller's PC, a bit address
    int            stack;
    int            fifo_sel;
    int            halted;
    uint32_t       mode;
    uint32_t       page;
    const uint8_t *rom[16];         // 4 KB pages; the AL2's ROM is page 1 (0x1000)
    uint8_t        rom1[4096];
};

// rom: the AL2's ROM file as dumped (2 KB), n its size; 0 bytes: every fetch halts (silence)
void sp0256_init(sp0256_t *sp, const uint8_t *rom, uint32_t n);
// a write of the Microbee (the allophone, 6 bits): the processor is busy until it takes it
void sp0256_ald(sp0256_t *sp, uint8_t data);
// Up to `max` samples into out; returns how many (fewer when a repeat count ends). *took: the processor took the waiting command just now,
// before these samples (LRQ: ready for the next one).
int sp0256_run(sp0256_t *sp, int16_t *out, int max, bool *took);

#endif
