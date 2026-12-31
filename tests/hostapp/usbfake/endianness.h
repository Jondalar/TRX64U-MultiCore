// T404: the fake of this header is in usbfake.h (included with -include)
#include <stdint.h>
static inline uint32_t cpu_to_32le(uint32_t v) { return v; }    // the fake stick reads the CBW as the host wrote it
