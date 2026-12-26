#pragma once
#include <stdint.h>
struct Rtc { uint32_t get_fat_time() { return ((2026u - 1980u) << 25) | (12u << 21) | (26u << 16); } };
extern Rtc rtc;
