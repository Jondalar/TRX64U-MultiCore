// T239.4.2 Mac test (tests/hostapp/https): the generator of trng.h with a health flag the test sets. Its bytes come from /dev/urandom (macOS and Linux).
#include "trng.h"
#include "stub_ctl.h"
#include <stdio.h>

bool trng_fake_health = true;
int trng_fake_reads = 0;
long trng_fake_bytes = 0;

bool trng_fake_present = true;

bool trng_ok(void) { return trng_fake_health && trng_fake_present; }
bool trng_present(void) { return trng_fake_present; }

int trng_read(uint8_t *buf, size_t n)
{
    trng_fake_reads++;
    if (!trng_fake_health || !trng_fake_present) {
        return -1;
    }
    static FILE *f = fopen("/dev/urandom", "rb");
    if (!f || fread(buf, 1, n, f) != n) {
        return -1;
    }
    trng_fake_bytes += (long)n;
    return (int)n;
}
