// host/app/lib/trng.h - the true random generator of the host gateware (T239 D7, T239.4.2 P3)
#ifndef TRNG_H
#define TRNG_H
#include <stdint.h>
#include <stddef.h>
bool trng_ok(void);                      // the generator answers and no health test has failed
int trng_read(uint8_t *buf, size_t n);   // n random bytes into buf: n, or -1 when trng_ok() is false
#endif
