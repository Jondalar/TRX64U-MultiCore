// T322 P3 bench (tests/sd_meas/run.sh): the SPI bytes the board's SD driver clocks for one disk_read of 64 sectors (what FatFs passes for 32 KiB).
// Real: host-app/software/io/sd_card/sd_card.cc and sdio.cc, built unchanged against tests/hostapp/sdio_fake.h (every SDIO_DATA access is one SPI
// byte, a 32-bit read is four, as bus_converter.vhd splits it). The fake card answers CMD17 with R1 after NCR bytes and the data token after NAC
// polls; both are parameters, the card's real NAC is what the board must measure.
#include "sdio_fake.h"
#include "sd_card.h"
#include <stdio.h>
#include <string.h>
#include <deque>

FakeData8 f_data; FakeData32 f_data32; FakeReg8 f_speed, f_ctrl, f_crc, f_switch;

static std::deque<uint8_t> out;
static uint8_t cmd[6]; static int cmd_n;
static unsigned long long xfers, cmds;
static int NCR = 1, NAC = 0;

static uint16_t ref_crc(const uint8_t *p, int n)
{
    uint16_t c = 0;
    for (int i = 0; i < n; i++) { c ^= (uint16_t)p[i] << 8; for (int b = 0; b < 8; b++) c = (c & 0x8000) ? (uint16_t)((c << 1) ^ 0x1021) : (uint16_t)(c << 1); }
    return c;
}

uint8_t fake_spi_xfer(uint8_t tx)
{
    xfers++;
    uint8_t rx = 0xFF;
    if (!out.empty()) { rx = out.front(); out.pop_front(); }
    if (cmd_n == 0 && (tx & 0xC0) != 0x40) return rx;
    cmd[cmd_n++] = tx;
    if (cmd_n < 6) return rx;
    cmd_n = 0; cmds++;
    uint32_t arg = ((uint32_t)cmd[1] << 24) | ((uint32_t)cmd[2] << 16) | ((uint32_t)cmd[3] << 8) | cmd[4];
    out.clear();
    if ((cmd[0] & 0x3F) == 17) {
        uint8_t d[512];
        for (int i = 0; i < 512; i++) d[i] = (uint8_t)((arg >> 9) * 37 + i);
        for (int i = 1; i < NCR; i++) out.push_back(0xFF);
        out.push_back(0x00);                                   // R1
        for (int i = 0; i < NAC; i++) out.push_back(0xFF);     // the card's access time, polled byte by byte
        out.push_back(0xFE);                                   // start block token
        for (int i = 0; i < 512; i++) out.push_back(d[i]);
        uint16_t c = ref_crc(d, 512); out.push_back((uint8_t)(c >> 8)); out.push_back((uint8_t)c);
    } else {
        out.push_back(0x04);
    }
    return rx;
}

int main()
{
    SdCard sd;                                                  // sdhc false: byte addressing, the same command bytes
    alignas(4) static uint8_t buf[64 * 512 + 4];
    int nacs[] = { 0, 1, 64, 640, 1280 };
    for (int a = 0; a < 2; a++) {
        for (int k = 0; k < 5; k++) {
            NAC = nacs[k]; xfers = cmds = 0;
            if (sd.read(buf + a, 1000, 64) != RES_OK) { printf("read failed\n"); return 1; }
            printf("%s buffer, NCR %d, NAC %4d polls: %llu commands, %llu SPI bytes = %.1f per sector\n", a ? "unaligned" : "aligned  ", NCR, NAC,
                   cmds, xfers, xfers / 64.0);
        }
    }
    return 0;
}
