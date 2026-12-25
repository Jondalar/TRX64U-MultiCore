// T322 D3 co-simulation: the register objects of the driver (force-included into sdio.cc, sd_card.cc and cosim.cc, the way tests/hostapp/sdio_fake.h is for the
// native tests). Every access is one access of the CPU's bus converter in the simulation (cosim.cc, tb_cosim.vhd): a byte access of the driver is a byte access of
// the bus (the byte lane of the address), SDIO_DATA_32 is one 32-bit access that the converter splits into four.
#ifndef COSIM_REGS_H
#define COSIM_REGS_H
#include <stdint.h>
#define SDIO_EXTERNAL_REGS 1
extern "C" {
uint8_t  cosim_rd8(unsigned off);
void     cosim_wr8(unsigned off, uint8_t v);
uint32_t cosim_rd32(unsigned off);
void     cosim_wr32(unsigned off, uint32_t v);
uint16_t cosim_timer_ms(void);     // the ITU's millisecond counter: the time of the simulation
uint32_t cosim_clock_ms(void);
void     cosim_sleep_ms(unsigned ms);
int      cosim_dma_addr(const void *p, int len, uint32_t *a);
}
// A statement `(void)SDIO_DATA;` is a load of a volatile byte on the board (one SPI byte clocked). A class object that is only cast to void is not read, so the object reads in its
// destructor when nothing was done with it (a conversion, an assignment).
struct CosimReg8  { unsigned off; mutable bool used; explicit CosimReg8(unsigned o) : off(o), used(false) {} ~CosimReg8() { if (!used) cosim_rd8(off); }
                    void operator=(uint8_t v) const { used = true; cosim_wr8(off, v); } void operator=(const CosimReg8 &o) const { used = true; cosim_wr8(off, (uint8_t)o); }   // (SDIO_DATA = SDIO_CRC: a register to register copy, not a copy of the object)
                    operator uint8_t() const { used = true; return cosim_rd8(off); } };
struct CosimReg32 { unsigned off; mutable bool used; explicit CosimReg32(unsigned o) : off(o), used(false) {} ~CosimReg32() { if (!used) cosim_rd32(off); }
                    void operator=(uint32_t v) const { used = true; cosim_wr32(off, v); } void operator=(const CosimReg32 &o) const { used = true; cosim_wr32(off, (uint32_t)o); }
                    operator uint32_t() const { used = true; return cosim_rd32(off); } };
#define SDIO_DATA    (CosimReg8(0x00))
#define SDIO_DATA_32 (CosimReg32(0x00))
#define SDIO_SPEED   (CosimReg8(0x04))
#define SDIO_CTRL    (CosimReg8(0x08))
#define SDIO_CRC     (CosimReg8(0x0C))
#define SDIO_SWITCH  (CosimReg8(0x08))
#define SDIO_REG8(off) (CosimReg8(off))
#define SD_TIMER_MS() cosim_timer_ms()
#define SD_CLOCK_MS() cosim_clock_ms()
#define SD_SLEEP_MS_TEST(ms) cosim_sleep_ms(ms)
#define SD_DMA_ADDR_TEST(p, len, a) (cosim_dma_addr((p), (len), (a)) != 0)
#define SD_LOCK_BUSY false
#endif
