// T322 review 2: Partition::read / write (host-app/software/filesystem/partition.cc, the real file) bound sector + count to the partition and refuse a sum that wraps
// the 32 bits of a sector address; what is inside goes through to the device unchanged.
#include <stdio.h>
#include <string.h>
#include "partition.h"
#include "blockdev.h"


struct Dev : public BlockDevice
{
    int reads, writes; uint32_t last_sector; int last_count;
    Dev() : reads(0), writes(0), last_sector(0), last_count(0) {}
    DRESULT read(uint8_t *, uint32_t s, int n) { reads++; last_sector = s; last_count = n; return RES_OK; }
    DRESULT write(const uint8_t *, uint32_t s, int n) { writes++; last_sector = s; last_count = n; return RES_OK; }
    DRESULT ioctl(uint8_t, void *) { return RES_OK; }
};

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

int main()
{
    uint8_t b[512];
    Dev d;
    Partition p(&d, 2048, 1000, 6);                                         // sectors 2048 .. 3047 of the device
    CHECK(p.read(b, 0, 1) == RES_OK && d.last_sector == 2048 && d.last_count == 1);
    CHECK(p.read(b, 990, 10) == RES_OK && d.last_sector == 3038 && d.last_count == 10);                      // up to the last sector
    CHECK(p.write(b, 999, 1) == RES_OK && d.last_sector == 3047);
    int r = d.reads, w = d.writes;
    CHECK(p.read(b, 995, 6) == RES_PARERR && p.write(b, 995, 6) == RES_PARERR);                              // one past the end
    CHECK(p.read(b, 1000, 1) == RES_PARERR && p.write(b, 1000, 1) == RES_PARERR);                            // the first sector outside
    CHECK(p.read(b, 0, 1001) == RES_PARERR && p.write(b, 0, 1001) == RES_PARERR);                            // longer than the partition
    CHECK(p.read(b, 0, -1) == RES_PARERR && p.write(b, 5, -3) == RES_PARERR);                                // a negative count
    CHECK(p.read(b, 0xFFFFFFF0u, 100) == RES_PARERR && p.write(b, 0xFFFFFFFFu, 2) == RES_PARERR);            // a sector + count that wraps 32 bits
    CHECK(d.reads == r && d.writes == w);                                                                    // none of them reached the device

    Partition big(&d, 0xFFFFFF00u, 0xFFFFFFFFu, 7);                                                          // the partition runs over the end of the 32-bit addresses (a table that lies)
    CHECK(big.read(b, 0, 256) == RES_OK && d.last_sector == 0xFFFFFF00u);                                    // up to sector 0xFFFFFFFF
    CHECK(big.read(b, 0, 257) == RES_PARERR && big.write(b, 255, 2) == RES_PARERR && big.write(b, 255, 1) == RES_OK);   // the sum of start + sector + count does not wrap
    CHECK(big.read(b, 0x200, 1) == RES_PARERR);
    printf("%d checks, %d failed\n", checks, fails);
    return fails != 0;
}
