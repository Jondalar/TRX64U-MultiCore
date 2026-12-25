// Force-included with sdio_fake.h into sd_card.cc and sdio.cc of the multi-block test: the driver's millisecond clock is the fake card's
// own time (770 ns per SPI byte, sdcard_fake.h), so the counters of the last large transfer can be checked.
#ifndef SDFAKE_CLOCK_H
#define SDFAKE_CLOCK_H
#include <stdint.h>
extern "C" uint32_t sd_fake_ms(void);
#define SD_CLOCK_MS() sd_fake_ms()
extern bool sd_test_lock_busy;   // sdcard_fake.h: while true the lock of the card is taken by someone else (SdLock: not ok)
#define SD_LOCK_BUSY sd_test_lock_busy
#endif
