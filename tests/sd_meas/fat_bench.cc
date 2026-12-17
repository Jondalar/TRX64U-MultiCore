// T322 P3 bench (tests/sd_meas/run.sh): what the FAT layer asks of the block device for one 16 MiB read, the way the board reads a large file.
// Real: ff.c (vendor/gideon chan_fat ff14) with the board's ffconf.h (chan_fat/full, REENTRANT 0 for the bench; FASTSEEK as the host app: 0).
// The read loop is FileSource::read (host/app/lib/hostfs.cc:131) and FmFile::read (coreapp/src/fm_fs.cc:66): f_lseek(off) + f_read(<= 32768).
// disk_* mirror host-app/software/filesystem/diskio.cc (a pass-through to Partition::read = dev->read(start + sector, count)).
#include "ff.h"
#include "diskio.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <map>
#include <vector>

static const uint32_t NSECT = 8u * 1024 * 1024;   // 4 GiB medium, sparse
static std::map<uint32_t, std::vector<uint8_t> > g_pages;   // 4 KiB pages
static uint64_t g_calls, g_sectors;
static std::map<uint32_t, uint64_t> g_hist;       // sectors per call -> calls
static bool g_count;

extern "C" uint32_t get_fattime(void) { return (46UL << 25) | (12UL << 21) | (17UL << 16); }

extern "C" DSTATUS disk_status(uint8_t) { return 0; }
extern "C" DSTATUS disk_initialize(uint8_t) { return 0; }
extern "C" DRESULT disk_read(uint8_t, uint8_t *b, uint32_t s, uint32_t n)
{
    if (g_count) { g_calls++; g_sectors += n; g_hist[n]++; }
    for (uint32_t i = 0; i < n; i++) {
        uint32_t lba = s + i;
        std::map<uint32_t, std::vector<uint8_t> >::iterator it = g_pages.find(lba / 8);
        if (it == g_pages.end()) memset(b + 512 * i, 0, 512); else memcpy(b + 512 * i, &it->second[(lba % 8) * 512], 512);
    }
    return RES_OK;
}
extern "C" DRESULT disk_write(uint8_t, const uint8_t *b, uint32_t s, uint32_t n)
{
    for (uint32_t i = 0; i < n; i++) {
        uint32_t lba = s + i;
        std::vector<uint8_t> &p = g_pages[lba / 8];
        if (p.empty()) p.assign(4096, 0);
        memcpy(&p[(lba % 8) * 512], b + 512 * i, 512);
    }
    return RES_OK;
}
extern "C" DRESULT disk_ioctl(uint8_t, uint8_t c, void *d)
{
    switch (c) {
    case CTRL_SYNC: return RES_OK;
    case GET_SECTOR_COUNT: *(uint32_t *)d = NSECT; return RES_OK;
    case GET_SECTOR_SIZE: *(uint32_t *)d = 512; return RES_OK;
    }
    return RES_PARERR;
}

static int run(const char *label, BYTE fmt, DWORD au, uint32_t file_bytes, uint32_t start_off, uint32_t chunk)
{
    g_pages.clear();
    static uint8_t work[65536];
    MKFS_PARM parm; memset(&parm, 0, sizeof parm);
    parm.fmt = fmt; parm.n_fat = 1; parm.au_size = au;
    FRESULT fr = f_mkfs("0:", &parm, work, sizeof work);
    if (fr) { printf("mkfs %d\n", fr); return 1; }
    static FATFS fs; f_mount(&fs, "0:", 1);
    FIL f; f_open(&f, "0:rom.bin", FA_WRITE | FA_CREATE_ALWAYS);
    std::vector<uint8_t> buf(1 << 20);
    for (uint32_t w = 0; w < file_bytes; ) {
        uint32_t n = file_bytes - w > buf.size() ? (uint32_t)buf.size() : file_bytes - w;
        for (uint32_t i = 0; i < n; i++) buf[i] = (uint8_t)((w + i) * 7 + ((w + i) >> 9));
        UINT bw; f_write(&f, buf.data(), n, &bw); w += n;
    }
    f_close(&f);
    f_unmount("0:");
    f_mount(&fs, "0:", 1);              // a fresh mount: no sector of the file in any cache
    g_calls = g_sectors = 0; g_hist.clear(); g_count = true;
    if (f_open(&f, "0:rom.bin", FA_READ)) { printf("open\n"); return 1; }
    std::vector<uint8_t> dst(chunk + 8);
    uint32_t len = file_bytes - start_off, off = start_off, bad = 0;
    while (len) {
        uint32_t n = len > chunk ? chunk : len; UINT got = 0;
        if (f_lseek(&f, off) || f_read(&f, dst.data(), n, &got) || got != n) { printf("read error\n"); return 1; }
        for (uint32_t i = 0; i < n; i += 4093) if (dst[i] != (uint8_t)((off + i) * 7 + ((off + i) >> 9))) bad++;
        off += n; len -= n;
    }
    f_close(&f);
    g_count = false;
    uint32_t data_sectors = (file_bytes - start_off + 511) / 512;
    printf("%-34s cluster %6u B: %llu disk_read calls, %llu sectors (file part %u sectors, +%lld), data %s\n", label, (unsigned)fs.csize * 512,
           (unsigned long long)g_calls, (unsigned long long)g_sectors, data_sectors, (long long)g_sectors - data_sectors, bad ? "WRONG" : "ok");
    printf("    sectors per call:");
    for (std::map<uint32_t, uint64_t>::iterator it = g_hist.begin(); it != g_hist.end(); ++it) printf(" %u x%llu", it->first, (unsigned long long)it->second);
    printf("\n");
    f_unmount("0:");
    return 0;
}

int main()
{
    const uint32_t ROM = 16u << 20;
    int r = 0;
    r |= run("FAT32, 32 KiB reads from 0", FM_FAT32, 32768, ROM, 0, 32768);
    r |= run("exFAT, 32 KiB reads from 0", FM_EXFAT, 131072, ROM, 0, 32768);
    r |= run("exFAT, 128 KiB reads from 0", FM_EXFAT, 131072, ROM, 0, 131072);
    r |= run("FAT32 4 KiB clusters, 32 KiB", FM_FAT32, 4096, ROM, 0, 32768);
    r |= run("FAT32, 32 KiB reads from 0x1A3", FM_FAT32, 32768, ROM, 0x1A3, 32768);   // a .cor part at an odd offset (host legacy_stage)
    return r;
}
