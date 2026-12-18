// T239.4.2 P3: trng.h on the host gateware's true random generator (host/trng.v, 0x10060920, region r_trng of ultimate_sys.vhd):
// +0 reads 0x52, +2 status (b0 READY, b1 FAIL), +4..+7 a word of 32 raw samples, the read of +7 takes it.
// The raw samples are assumed to carry 0.5 bit of min-entropy each (the cut-offs of the gateware's health tests rest on it,
// T239.4.2 section 5). Each 32 bytes handed out are the SHA-256 of RAW_WORDS fresh words: 640 samples, 320 bits under that
// assumption, 64 more than the 256 bits of the output (SP 800-90B 3.1.5.1.2).
#include "trng.h"
#include "sha256.h"
#include <limits.h>
#include <string.h>

#ifndef TRNG_REG   // tests/hostapp/test_trng.cc puts a register model here
#define TRNG_REG(o) (*(volatile uint8_t *)(0x10060920 + (o)))
#endif

namespace {
const uint8_t TRNG_ID = 0x52, ST_READY = 0x01, ST_FAIL = 0x02;
const int RAW_WORDS = 20;
// A word takes 32 samples of 128 clocks (41 us), the first one 1.3 ms more for the start-up test: 1,000,000 status reads are far
// more than that at any bus speed, and they bound the wait, so a generator that stops answering returns -1 instead of hanging.
const uint32_t POLLS = 1000000;

bool raw_word(uint32_t *w)
{
    for (uint32_t i = 0; i < POLLS; i++) {
        uint8_t st = TRNG_REG(2);
        if (st & ST_FAIL) {
            return false;
        }
        if (st & ST_READY) {
            uint32_t v = TRNG_REG(4);
            v |= (uint32_t)TRNG_REG(5) << 8;
            v |= (uint32_t)TRNG_REG(6) << 16;
            v |= (uint32_t)TRNG_REG(7) << 24;           // +7 last: its read takes the word
            *w = v;
            return true;
        }
    }
    return false;
}
}

bool trng_ok(void)
{
    // a host gateware without the generator reads 0 at +0 (ultimate_sys answers every undecoded byte with 0)
    return TRNG_REG(0) == TRNG_ID && !(TRNG_REG(2) & ST_FAIL);
}

int trng_read(uint8_t *buf, size_t n)
{
    if (!trng_ok() || n > (size_t)INT_MAX || (n && !buf)) {
        return -1;
    }
    size_t done = 0;
    while (done < n) {
        sha256_t c;
        sha256_init(&c);
        for (int i = 0; i < RAW_WORDS; i++) {
            uint32_t w;
            if (!raw_word(&w)) {
                memset(buf, 0, n);
                return -1;
            }
            sha256_update(&c, &w, sizeof(w));
        }
        uint8_t d[32];
        sha256_final(&c, d);
        size_t k = n - done < sizeof(d) ? n - done : sizeof(d);
        memcpy(buf + done, d, k);
        done += k;
    }
    return (int)n;
}
