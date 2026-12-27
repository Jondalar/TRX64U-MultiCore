// T360 (review): who may answer "Allow web access?" at the board, and when (host/app/lib/grantask.h).
#include "grantask.h"
#include <stdio.h>

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

int main(void)
{
    GrantAsk g;
    const uint32_t t0 = 0xFFFFFF00u;                                     // across the wrap of the clock
    grantask_open(&g, t0);
    CHECK(grantask_key(&g, false, true, t0 + 5000) == 0);                // a RETURN from the network is no yes
    CHECK(grantask_key(&g, false, false, t0 + 5000) == 0);               // ... and another key from there is no no
    CHECK(grantask_key(&g, true, true, t0 + 5200) == 1);                 // the board's own is one, at once after those
    grantask_open(&g, t0);
    CHECK(grantask_key(&g, true, true, t0 + 10) == 0);                   // meant for the screen before
    CHECK(grantask_key(&g, true, false, t0 + 999) == 0);
    CHECK(grantask_key(&g, true, false, t0 + 1000) == -1);               // any other key refuses
    grantask_open(&g, t0);
    int r = 0;
    for (uint32_t t = 0; t < 4000; t += 60) r |= grantask_key(&g, true, true, t0 + t);
    CHECK(r == 0);                                                       // RETURN held down since before the question
    CHECK(grantask_key(&g, true, true, t0 + 4700) == 1);                 // released and pressed again
    grantask_open(&g, t0);
    r = grantask_key(&g, true, true, t0 + 800);
    for (uint32_t t = 1460; t < 6000; t += 120) r |= grantask_key(&g, true, true, t0 + t);
    CHECK(r == 0);                                                       // pressed before the gap was over and held: its first repeat, 660 ms later, is no yes
    CHECK(!grantask_over(&g, t0 + 59999) && grantask_over(&g, t0 + 60000));
    printf("test_grantask: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
