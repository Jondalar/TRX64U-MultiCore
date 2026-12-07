// A zip whose members are raw cartridge images. Stored and deflated members only. One image is at most A2600_CART_MAX bytes.
#ifndef COREAPP_A2600_ZIP_H
#define COREAPP_A2600_ZIP_H

#include "a2600_regs.h"
#include "fsif.h"

#define A2600_MEMBERS 40

struct A2600Member {
    char name[56];
    uint32_t local_off;
    uint32_t comp;
    uint32_t raw;
    uint32_t crc;
    uint16_t method;
    uint16_t flags;
};

// Fills m[0..*n) with the cartridge members (.a26 and .bin). 0, or 1 and the reason in err.
// *n == 0 and a 0 return means the zip opened and holds no cartridge image.
int a2600_zip_list(CoreFile *f, A2600Member *m, int *n, char *err, int errlen);

// Reads member m into dst, which has room for m->raw bytes. *got is the image size. 0, or 1 and the reason in err.
int a2600_zip_load(CoreFile *f, const A2600Member *m, uint8_t *dst, uint32_t *got, char *err, int errlen);

#endif
