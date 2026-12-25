// T358 D17: the command sequence of a block erase (host/app/lib/flasherase.h) against a model of the W25Q128JV: what the chip is sent, in which frames, what it erases, and how long the
// wait for BUSY is. The model takes its times from the data sheet (Rev. F, 9.6 AC Characteristics: tSE 45 / 400 ms, tBE1 120 / 1,600 ms, tBE2 150 / 2,000 ms typ / max).
#include "flasherase.h"
#include <stdio.h>
#include <string.h>
#include <vector>

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

struct Chip : FlashSpi {
    std::vector<uint8_t> mem;
    std::vector<std::vector<uint8_t>> frames;                  // every chip-select frame, in order
    std::vector<uint8_t> cur;
    bool wel = false, busy = false, in = false;
    int ms_sector = 45, ms_32 = 120, ms_64 = 150;               // typical; the tests set the maximum and more
    int pend_ms = 0;
    uint32_t pend_addr = 0, pend_bytes = 0;
    int waited_ms = 0;                                          // the longest time out asked for
    Chip() : mem(1 << 20, 0x00) { }
    void begin() { CHECK(!in); in = true; cur.clear(); }
    void send(uint8_t b) { CHECK(in); cur.push_back(b); }
    uint8_t recv() { return 0; }
    void end()
    {
        CHECK(in);
        in = false;
        frames.push_back(cur);
        if (cur.empty()) return;
        if (busy) return;                                       // BUSY: nothing but Read Status Register is taken
        if (cur[0] == 0x06 && cur.size() == 1) wel = true;
        else if (cur[0] == 0x04 && cur.size() == 1) wel = false;
        else if ((cur[0] == 0x20 || cur[0] == 0x52 || cur[0] == 0xD8) && cur.size() == 4 && wel) {
            pend_addr = ((uint32_t)cur[1] << 16) | ((uint32_t)cur[2] << 8) | cur[3];
            pend_bytes = cur[0] == 0x20 ? 4096 : cur[0] == 0x52 ? 32768 : 65536;
            pend_ms = cur[0] == 0x20 ? ms_sector : cur[0] == 0x52 ? ms_32 : ms_64;
            if (pend_addr % pend_bytes == 0) busy = true;       // the chip erases the block the address lies in; the model takes the aligned ones
            wel = false;
        }
    }
    bool wait_idle(int ms)
    {
        if (ms > waited_ms) waited_ms = ms;
        if (!busy) return true;
        if (pend_ms > ms) return false;                         // still BUSY at the time out
        memset(&mem[pend_addr], 0xFF, pend_bytes);
        busy = false;
        return true;
    }
};

static bool frame_is(const std::vector<uint8_t> &f, std::initializer_list<uint8_t> v) { return f == std::vector<uint8_t>(v); }

static void sequence(uint32_t bytes, uint8_t op, uint32_t addr)
{
    Chip c;
    CHECK(fe_w25q_erase(c, addr, bytes));
    CHECK(c.frames.size() == 3);                                // WREN, the erase, WRDI: each its own chip-select frame
    if (c.frames.size() == 3) {
        CHECK(frame_is(c.frames[0], { 0x06 }));
        CHECK(frame_is(c.frames[1], { op, (uint8_t)(addr >> 16), (uint8_t)(addr >> 8), (uint8_t)addr }));
        CHECK(frame_is(c.frames[2], { 0x04 }));
    }
    bool blank = true, kept = true;
    for (uint32_t i = 0; i < c.mem.size(); i++) {
        if (i >= addr && i < addr + bytes) blank = blank && c.mem[i] == 0xFF; else kept = kept && c.mem[i] == 0x00;
    }
    CHECK(blank && kept && !c.busy && !c.wel);                  // exactly the block, and the chip is idle and write-disabled at the end
}

int main()
{
    // the three commands, with the addresses of a drive that starts at 0x400000 and of the bottom of the chip
    sequence(4096, 0x20, 0x00B000);
    sequence(32768, 0x52, 0x008000);
    sequence(65536, 0xD8, 0x010000);
    sequence(65536, 0xD8, 0x0F0000);
    sequence(32768, 0x52, 0x0E8000);
    // what is refused before the chip is touched
    {
        Chip c;
        CHECK(!fe_w25q_erase(c, 0x10000 + 4096, 65536) && !fe_w25q_erase(c, 0x8000 + 4096, 32768) && !fe_w25q_erase(c, 0x1000 + 1, 4096));   // not aligned to the size
        CHECK(!fe_w25q_erase(c, 0x10000, 8192) && !fe_w25q_erase(c, 0x10000, 131072) && !fe_w25q_erase(c, 0x10000, 0));                         // other sizes
        CHECK(!fe_w25q_erase(c, 0x1000000, 4096));                                                                                              // beyond 24 bits (no 4-byte form here)
        CHECK(c.frames.empty());
    }
    // the time out follows the data sheet's maximum (a tenth more for the poll itself) and no less: the chip at its MAXIMUM erases, a chip slower than that does not
    CHECK(FE_MS_SECTOR >= 400 && FE_MS_SECTOR <= 480 && FE_MS_BLOCK32 >= 1600 && FE_MS_BLOCK32 <= 1920 && FE_MS_BLOCK64 >= 2000 && FE_MS_BLOCK64 <= 2400);
    {
        Chip c; c.ms_sector = 400; c.ms_32 = 1600; c.ms_64 = 2000;
        CHECK(fe_w25q_erase(c, 0x20000, 4096) && fe_w25q_erase(c, 0x28000, 32768) && fe_w25q_erase(c, 0x30000, 65536));
        CHECK(c.waited_ms == FE_MS_BLOCK64);
    }
    {
        Chip c; c.ms_64 = 5000;                                 // a block that does not finish in time: false, the chip is left busy and the caller must not touch it
        CHECK(!fe_w25q_erase(c, 0x30000, 65536) && c.busy);
        CHECK(c.frames.size() == 3 && frame_is(c.frames[2], { 0x04 }));    // the write disable still goes out (the chip ignores it while BUSY)
    }
    {
        Chip c; c.ms_32 = 1700;                                 // between the data sheet's maximum and our time out: still taken (a tenth of margin)
        CHECK(fe_w25q_erase(c, 0x28000, 32768));
        Chip d; d.ms_sector = 1000;                             // a sector erase that takes 1 s is not a W25Q128JV
        CHECK(!fe_w25q_erase(d, 0x20000, 4096));
    }
    printf("test_flasherase: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
