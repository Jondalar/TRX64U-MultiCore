// T322 bench (tests/sd_meas/run.sh): the SPI bytes and commands the board's SD driver clocks for one disk_read / disk_write of n sectors (what FatFs hands over: 64 for
// 32 KiB, 256 for 128 KiB), before (one CMD17 / CMD24 per sector: set_multi_block(false), the code of the single path) and after (one CMD18 / CMD25).
// Real: host-app/software/io/sd_card/sd_card.cc and sdio.cc, built unchanged against tests/hostapp/sdio_fake.h (every SDIO_DATA access is one SPI byte, a
// 32-bit access is four, as bus_converter.vhd splits it) and the fake card of tests/hostapp/sdcard_fake.h. The card's access time before the data token of
// a read (NAC) and its busy time after a written block are parameters, in polls (bytes of 0xFF / 0x00 clocked): what the real card needs, the board measures.
#include "sdcard_fake.h"
#include "sd_card.h"
#include <stdio.h>
#include <string.h>

FakeData8 f_data; FakeData32 f_data32; FakeReg8 f_speed, f_ctrl, f_crc, f_switch;
FakeCard fc;

int main()
{
    alignas(4) static uint8_t buf[256 * 512 + 4];
    memset(buf, 0x5A, sizeof buf);
    int sizes[] = { 1, 8, 64, 256 };
    int nacs[] = { 0, 1, 64, 640, 1280 };
    printf("read  (NAC = polls of access time before each data token that the card needs after a command)\n");
    for (int z = 0; z < 4; z++) for (int k = 0; k < 5; k++) {
        unsigned long long b[2], c[2];
        for (int m = 0; m < 2; m++) {
            fc.reset_all(); fc.nac = nacs[k]; SdCard sd; sd.set_multi_block(m == 1);
            if (sd.read(buf, 1000, sizes[z]) != RES_OK) { printf("read failed\n"); return 1; }
            b[m] = fc.xfers; c[m] = fc.log.size();
        }
        printf("  %3d sectors, NAC %4d: one CMD17 each %7llu SPI bytes %3llu commands (%.1f per sector) | CMD18 %7llu bytes %2llu commands (%.1f per sector)\n",
               sizes[z], nacs[k], b[0], c[0], b[0] / (double)sizes[z], b[1], c[1], b[1] / (double)sizes[z]);
    }
    printf("write (busy = polls of busy after each block that the card needs; the same for CMD24 and CMD25)\n");
    int busys[] = { 0, 64, 640, 1280 };
    for (int z = 0; z < 4; z++) for (int k = 0; k < 4; k++) {
        unsigned long long b[2], c[2];
        for (int m = 0; m < 2; m++) {
            fc.reset_all(); fc.wbusy = busys[k]; fc.stop_busy = busys[k]; SdCard sd; sd.set_multi_block(m == 1);
            if (sd.write(buf, 2000, sizes[z]) != RES_OK) { printf("write failed\n"); return 1; }
            b[m] = fc.xfers; c[m] = fc.log.size();
        }
        printf("  %3d sectors, busy %4d: one CMD24 each %7llu SPI bytes %3llu commands (%.1f per sector) | CMD25 %7llu bytes %2llu commands (%.1f per sector)\n",
               sizes[z], busys[k], b[0], c[0], b[0] / (double)sizes[z], b[1], c[1], b[1] / (double)sizes[z]);
    }
    return 0;
}
