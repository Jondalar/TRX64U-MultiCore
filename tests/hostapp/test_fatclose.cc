// T404 D4 (#575): a file that was open when its stick was dropped is closed late. The REAL FileFAT / FileSystemFAT (filesystem_fat.cc) over the REAL FatFs on a disk in RAM: after invalidate() and the
// unmount, close() writes nothing to the medium, says so, and does not touch the freed volume (run with the address sanitizer where there is one).
#include "filesystem_fat.h"
#include "diskio.h"
#include <stdio.h>
#include <string.h>
#include <map>
#include <vector>

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static const uint32_t SS = 512, NSECT = 1u << 20;           // 512 MiB
static std::map<uint32_t, std::vector<uint8_t> > disk;
static int writes;
extern "C" {
DSTATUS disk_initialize(uint8_t) { return 0; }
DSTATUS disk_status(uint8_t) { return 0; }
DRESULT disk_read(uint8_t, uint8_t *b, uint32_t s, uint32_t n)
{
    for (; n; n--, s++, b += SS) { if (disk.count(s)) memcpy(b, &disk[s][0], SS); else memset(b, 0, SS); }
    return RES_OK;
}
DRESULT disk_write(uint8_t, const uint8_t *b, uint32_t s, uint32_t n)
{
    for (; n; n--, s++, b += SS) { disk[s].assign(b, b + SS); writes++; }
    return RES_OK;
}
DRESULT disk_ioctl(uint8_t, uint8_t cmd, void *b)
{
    if (cmd == GET_SECTOR_COUNT) *(uint32_t *)b = NSECT;
    if (cmd == GET_SECTOR_SIZE) *(uint32_t *)b = SS;
    if (cmd == GET_BLOCK_SIZE) *(uint32_t *)b = 8;
    return RES_OK;
}
DWORD get_fattime(void) { return (46UL << 25) | (12UL << 21) | (28UL << 16); }
}

// FileSystemFAT names these; this bench mounts through diskio above, no partition table
DSTATUS Partition::status(void) { return 0; }
DRESULT Partition::ioctl(uint8_t, void *) { return RES_PARERR; }

int main()
{
    static uint8_t work[4096], data[300];
    CHECK(f_mkfs("0:", 0, work, sizeof(work)) == FR_OK);
    for (int round = 0; round < 2; round++) {              // 0: the volume still stands, 1: it was unmounted and freed before the close
        FileSystemFAT *fs = new FileSystemFAT(0);
        CHECK(fs->init());
        File *f = 0;
        CHECK(fs->file_open(round ? "b.bin" : "a.bin", FA_WRITE | FA_CREATE_NEW, &f) == FR_OK);
        uint32_t done = 0;
        CHECK(f->write(data, sizeof(data), &done) == FR_OK && done == sizeof(data));   // stays in the file's buffer: a close would write it and the directory entry
        f->invalidate();
        if (round) {
            delete fs;
        }
        const int before = writes;
        CHECK(f->close() == FR_NOT_READY);
        CHECK(writes == before);
        if (!round) {
            delete fs;
        }
    }
    // a valid file closes as before
    FileSystemFAT *fs = new FileSystemFAT(0);
    CHECK(fs->init());
    File *f = 0;
    uint32_t done = 0;
    CHECK(fs->file_open("c.bin", FA_WRITE | FA_CREATE_NEW, &f) == FR_OK && f->write(data, sizeof(data), &done) == FR_OK);
    const int before = writes;
    CHECK(f->close() == FR_OK && writes > before);
    delete fs;
    printf("test_fatclose: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
