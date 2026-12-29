// #540: after an FTP upload into /USB0/cores only the new file was left in the folder. The REAL FatFS (vendor/gideon chan_fat ff.c, the board's ffconf.h) over a sparse disk in RAM:
// a folder grows one entry at a time, as uploads do, with a fresh mount between them, on FAT32 and exFAT with several cluster sizes. After every new file every older entry must still be there with its
// size. Names are long, so entry sets cross sectors and clusters; every fourth step deletes a file and writes it again (an overwritten .cor).
#include "ff.h"
#include "diskio.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <map>
#include <string>
#include <vector>

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static const uint32_t SS = 512;
static uint32_t nsect = 8u * 1024 * 1024 * 2;                   // 8 GiB
static std::map<uint32_t, std::vector<uint8_t> > disk;           // a sector never written reads as 0xAA: a stale directory cluster would show

extern "C" {
DSTATUS disk_initialize(uint8_t) { return 0; }
DSTATUS disk_status(uint8_t) { return 0; }
static uint32_t zero_sector;                                     // != 0: this sector reads as zeros, with success (a stick that delivers less and fills up; the driver looked away)
DRESULT disk_read(uint8_t, uint8_t *b, uint32_t s, uint32_t n)
{
    if (zero_sector && s <= zero_sector && zero_sector < s + n) { memset(b, 0, n * SS); return RES_OK; }
    for (; n; n--, s++, b += SS) {
        std::map<uint32_t, std::vector<uint8_t> >::iterator i = disk.find(s);
        if (i == disk.end()) memset(b, 0xAA, SS); else memcpy(b, &i->second[0], SS);
    }
    return RES_OK;
}
DRESULT disk_write(uint8_t, const uint8_t *b, uint32_t s, uint32_t n)
{
    if (zero_sector && s <= zero_sector && zero_sector < s + n) zero_sector = 0;    // the fault lasts until the sector is written
    for (; n; n--, s++, b += SS) disk[s].assign(b, b + SS);
    return RES_OK;
}
DRESULT disk_ioctl(uint8_t, uint8_t cmd, void *b)
{
    switch (cmd) {
    case CTRL_SYNC: return RES_OK;
    case GET_SECTOR_COUNT: *(uint32_t *)b = nsect; return RES_OK;
    case GET_SECTOR_SIZE: *(uint32_t *)b = SS; return RES_OK;    // 32 bits: this ff.c reads a DWORD
    case GET_BLOCK_SIZE: *(uint32_t *)b = 8; return RES_OK;
    }
    return RES_PARERR;
}
DWORD get_fattime(void) { return (46UL << 25) | (12UL << 21) | (28UL << 16); }
}

static FATFS fs;
static void remount()
{
    CHECK(f_mount(NULL, "0:", 0) == FR_OK);
    memset(&fs, 0, sizeof(fs));
    CHECK(f_mount(&fs, "0:", 1) == FR_OK);
}

static bool write_file(const std::string &p, uint32_t len)
{
    static uint8_t buf[4096];
    FIL f;
    UINT w;
    if (f_open(&f, p.c_str(), FA_WRITE | FA_CREATE_NEW) != FR_OK) return false;
    bool ok = f_write(&f, buf, len, &w) == FR_OK && w == len && f_sync(&f) == FR_OK;
    return f_close(&f) == FR_OK && ok;
}

static std::map<std::string, uint32_t> listing()
{
    std::map<std::string, uint32_t> m;
    DIR d;
    FILINFO i;
    if (f_opendir(&d, "0:/cores") != FR_OK) return m;
    while (f_readdir(&d, &i) == FR_OK && i.fname[0]) m[i.fname] = (uint32_t)i.fsize;
    f_closedir(&d);
    return m;
}

static void grow(BYTE fmt, uint32_t cluster, int entries)
{
    static uint8_t work[65536];
    disk.clear();
    MKFS_PARM opt = { fmt, 0, 0, 0, cluster };
    CHECK(f_mkfs("0:", &opt, work, sizeof(work)) == FR_OK);
    remount();
    CHECK(fs.fs_type == (fmt == FM_EXFAT ? FS_EXFAT : FS_FAT32));
    CHECK(f_mkdir("0:/cores") == FR_OK);
    std::map<std::string, uint32_t> want;
    int lost_at = -1;
    for (int n = 0; n < entries && lost_at < 0; n++) {
        char name[80];
        snprintf(name, sizeof(name), "core_%03d%.*s.cor", n, n % 40, "_with_a_name_that_is_rather_long_indeed_");
        if (n % 7 == 3) {
            CHECK(f_mkdir((std::string("0:/cores/") + name).c_str()) == FR_OK);
            want[name] = 0;
        } else {
            CHECK(write_file(std::string("0:/cores/") + name, 100 + n));
            want[name] = 100 + n;
        }
        if (n % 4 == 3) {
            std::string old = want.begin()->first;
            if (want[old]) {
                CHECK(f_unlink(("0:/cores/" + old).c_str()) == FR_OK);
                CHECK(write_file("0:/cores/" + old, 2048));
                want[old] = 2048;
            }
        }
        remount();
        if (listing() != want) lost_at = n;
    }
    if (lost_at >= 0) printf("  %s, cluster %u: the folder is wrong after entry %d (%u of %u there)\n", fmt == FM_EXFAT ? "exFAT" : "FAT32", cluster, lost_at, (unsigned)listing().size(), (unsigned)want.size());
    CHECK(lost_at < 0);
    CHECK(f_mount(NULL, "0:", 0) == FR_OK);
}

// What #540 shows: one read of the folder's first sector that gives zeros and success, during an upload, and the new file is the only one left in the folder.
static void zero_read()
{
    static uint8_t work[65536];
    disk.clear();
    MKFS_PARM opt = { FM_FAT32, 0, 0, 0, 16384 };
    CHECK(f_mkfs("0:", &opt, work, sizeof(work)) == FR_OK);
    remount();
    CHECK(f_mkdir("0:/cores") == FR_OK);
    for (int n = 0; n < 40; n++) {
        char name[40];
        snprintf(name, sizeof(name), "0:/cores/core%02d.cor", n);
        CHECK(write_file(name, 1000));
    }
    CHECK(listing().size() == 40);
    DIR d;
    CHECK(f_opendir(&d, "0:/cores") == FR_OK);
    uint32_t first = d.sect;
    f_closedir(&d);
    remount();
    zero_sector = first;
    bool ok = write_file("0:/cores/update_1.2.1", 2048);
    zero_sector = 0;
    remount();
    std::map<std::string, uint32_t> m = listing();
    CHECK(ok && m.size() == 1 && m.count("update_1.2.1"));
    printf("  one false zero read during an upload: %u of 41 entries left\n", (unsigned)m.size());
}

int main()
{
    zero_read();
    grow(FM_FAT32, 4096, 200);
    grow(FM_FAT32, 16384, 400);
    grow(FM_FAT32, 32768, 600);
    grow(FM_EXFAT, 4096, 200);
    grow(FM_EXFAT, 32768, 600);
    grow(FM_EXFAT, 131072, 1300);
    printf("test_fatdirgrow: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
