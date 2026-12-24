// Fake SD register objects for the native test of host-app/software/io/sd_card (force-included into sdio.cc, sd_card.cc and the test).
// Every access to SDIO_DATA / SDIO_DATA_32 is one SPI byte clocked through a fake card (test_sdcrc.cc); a 32-bit read is four byte reads, little endian,
// the way bus_converter.vhd splits it.
#ifndef SDIO_FAKE_H
#define SDIO_FAKE_H
#include <stdint.h>
#define SDIO_EXTERNAL_REGS 1
extern "C" uint16_t sd_fake_timer_ms(void);   // the ITU's millisecond counter of the test: the time of the fake card, or a counter of its own
#define SD_TIMER_MS() sd_fake_timer_ms()
uint8_t  fake_spi_xfer(uint8_t tx);
// A statement `(void)SDIO_DATA;` is a load of a volatile byte on the board: one SPI byte is clocked (eng_resync, the idle check of recover()). A class object that is only cast to void is
// not read, so SDIO_DATA is a temporary (FakeData8(false)) that clocks one byte in its destructor when nothing was done with it; the global f_data (used by the fake itself) never does.
struct FakeData8  { mutable bool used; explicit FakeData8(bool u = true) : used(u) {} ~FakeData8() { if (!used) fake_spi_xfer(0xFF); }
                    void operator=(uint8_t v) { used = true; fake_spi_xfer(v); } operator uint8_t() { used = true; return fake_spi_xfer(0xFF); } };
struct FakeData32 { void operator=(uint32_t v) { for (int i = 0; i < 4; i++) fake_spi_xfer((uint8_t)(v >> (8 * i))); } operator uint32_t() { uint32_t r = 0; for (int i = 0; i < 4; i++) r |= (uint32_t)fake_spi_xfer(0xFF) << (8 * i); return r; } };
// v: last write, rd: what a read returns (test_sdspeed.cc sets f_ctrl.rd); wr / rdf: hooks of a fake card that models the register (sdcard_fake.h: SDIO_CRC, SDIO_CTRL)
struct FakeReg8   { uint8_t v, rd, old; void (*wr)(uint8_t); uint8_t (*rdf)(void); void operator=(uint8_t x) { old = v; v = x; if (wr) wr(x); } operator uint8_t() { return rdf ? rdf() : rd; } };
extern FakeData8 f_data; extern FakeData32 f_data32; extern FakeReg8 f_speed, f_ctrl, f_crc, f_switch;
// T322 D3: the registers of the streaming block above 0x0F. A native test that models the block (sdcard_fake.h) installs the hooks; sdcrc and sdspeed never touch them.
template<int N> struct FakeHooks {
    static void     (*eng_wr)(unsigned off, uint8_t v);
    static uint8_t  (*eng_rd)(unsigned off);
    static void     (*sleep_ms)(unsigned ms);
    static bool     (*dma_addr)(const void *p, int len, uint32_t *a);
};
template<int N> void    (*FakeHooks<N>::eng_wr)(unsigned, uint8_t) = 0;
template<int N> uint8_t (*FakeHooks<N>::eng_rd)(unsigned) = 0;
template<int N> void    (*FakeHooks<N>::sleep_ms)(unsigned) = 0;
template<int N> bool    (*FakeHooks<N>::dma_addr)(const void *, int, uint32_t *) = 0;
struct FakeEngReg {
    unsigned off;
    explicit FakeEngReg(unsigned o) : off(o) {}
    void operator=(uint8_t v) const { if (FakeHooks<0>::eng_wr) FakeHooks<0>::eng_wr(off, v); }
    operator uint8_t() const { return FakeHooks<0>::eng_rd ? FakeHooks<0>::eng_rd(off) : 0; }
};
#define SDIO_REG8(off) (FakeEngReg(off))
#define SD_SLEEP_MS_TEST(ms) do { if (FakeHooks<0>::sleep_ms) FakeHooks<0>::sleep_ms(ms); } while (0)
#define SD_DMA_ADDR_TEST(p, len, a) (FakeHooks<0>::dma_addr ? FakeHooks<0>::dma_addr((p), (len), (a)) : false)
#define SDIO_DATA    (FakeData8(false))
#define SDIO_DATA_32 f_data32
#define SDIO_SPEED   f_speed
#define SDIO_CTRL    f_ctrl
#define SDIO_CRC     f_crc
#define SDIO_SWITCH  f_switch
#endif
