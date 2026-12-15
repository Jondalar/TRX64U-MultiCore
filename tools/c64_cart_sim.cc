// T310 D6: the writer of the cartridge machine bench (cores/c64scpu/sim/run_crt.sh). It starts a .crt with the SAME library code the core application runs on
// the board (coreapp/cores/c64_cart.cc, c64_cart_run, with its descriptor table c64_cart_desc.h) against a recording model of the machine's registers and DDR2,
// and writes what reached the machine, for tb_c64scpu.v:
//   <out>/cart_regs.mem   one byte per line: CART_TYPE, ROM_SEL, the 43 descriptor bytes (C64_CART_DESC), FL_ENABLE, FL_MAGIC1 (2), FL_MAGIC2 (2), FL_MASK (2),
//                         FL_ID (3) - the registers as the library left them before the reset
//   <out>/cart_img.mem    the DDR2 bytes the library wrote (the image at 0x01000000 = window offset 0 with ROM_SEL 1, the cartridge RAM at 0x00EF0000), as 128-bit
//                         words of the bench's cartridge DDR2 model (base 0x00E00000; "@index" before each run of words, byte 15 first)
// The registers the library reads answer as the c64scpu bitstream's c64u_io does: CAPS 0xD0 (c64u_io.v page 0 0x004), XPORT_CAPS 0x03 (page 4 0x038), ROM_SEL reads
// back what was written. What the library calls beyond the machine (the write-back service, the reset, the ops) has no part in placing the cartridge: stubs.
// Usage: c64_cart_sim <file.crt> <out dir>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <map>
#include <vector>
#include "fakes.h"
#include "c64_cart.h"
#include "c64_regs.h"
#include "boot.h"
#include "ops_glue.h"
#include "writeback.h"
#include "writeback_crt.h"

WbPort *wb_port(void) { return 0; }
void wb_register(const WbMedium &) { }
void wb_unregister(void) { }
void wb_mark(uint32_t, uint32_t) { }
void wb_mark_aux(void) { }
void wb_unmarked(void) { }
int wb_flush(CoreCtx *, WbWhy, char *, int) { return 0; }
void wb_crt_medium(WbMedium *) { }
int ops_call(CoreCtx *, const char *, const OpIn *, int, OpResult *) { return 1; }
static int g_resets;
int boot_cold_reset(CoreCtx *, char *, int) { g_resets++; return 0; }

#define DDR_BASE   0x00E00000u            // the bench's cartridge DDR2 model (tb_c64scpu.v cddr)
#define DDR_BYTES  0x01000000u
#define WINDOW     0x01000000u            // io->ddr_write offset 0 (c64_cart.cc XPORT_OFS with ROM_SEL 1)

struct Rec : FakeIo {
    std::map<uint32_t, uint8_t> reg;      // by the full register number (FakeIo's 4 KiB file folds page 4 onto page 0)
    int cart_type = -1;
    std::vector<uint8_t> mem, touched;
    Rec() : mem(DDR_BYTES, 0), touched(DDR_BYTES, 0) { }
    uint8_t rd(uint32_t r)
    {
        if (r == C64_CAPS) return 0xD0;
        if (r == C64_CART_XPORT_CAPS) return 0x03;
        auto it = reg.find(r);
        return it == reg.end() ? 0 : it->second;
    }
    void wr(uint32_t r, uint8_t v) { reg[r] = v; }
    void cart_wr(uint32_t r, uint8_t v) { if (r == C64_CARTREG_TYPE) cart_type = v; }
    void put(uint32_t a, const void *p, uint32_t n)
    {
        if (a < DDR_BASE || a - DDR_BASE + n > DDR_BYTES) { fprintf(stderr, "c64_cart_sim: DDR2 write at %08x (+%u) outside the model\n", a, n); exit(2); }
        memcpy(&mem[a - DDR_BASE], p, n);
        memset(&touched[a - DDR_BASE], 1, n);
    }
    void ddr_write(uint32_t off, const void *p, uint32_t n) { put(WINDOW + off, p, n); }
    void ddr_read(uint32_t off, void *p, uint32_t n) { memcpy(p, &mem[WINDOW + off - DDR_BASE], n); }
    void ddr_abs_write(uint32_t a, const void *p, uint32_t n) { put(a, p, n); }
};

int main(int argc, char **argv)
{
    if (argc != 3) { fprintf(stderr, "usage: c64_cart_sim <file.crt> <out dir>\n"); return 2; }
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 2; }
    std::vector<uint8_t> file;
    uint8_t b[65536];
    size_t n;
    while ((n = fread(b, 1, sizeof(b), f)) > 0) file.insert(file.end(), b, b + n);
    fclose(f);
    Rec io;
    FakeFs fs;
    fs.put("/USB0/case.crt", file);
    CoreCtx c;
    memset(&c, 0, sizeof(c));
    c.io = &io;
    c.fs = &fs;
    char msg[200] = "";
    int rc = c64_cart_run(&c, "/USB0/case.crt", msg, sizeof(msg));
    if (rc != 0 || io.cart_type < 0 || g_resets != 1) {
        fprintf(stderr, "c64_cart_sim: c64_cart_run rc %d, CART_TYPE %d, %d resets: %s\n", rc, io.cart_type, g_resets, msg);
        return 1;
    }
    std::string out = argv[2];
    FILE *r = fopen((out + "/cart_regs.mem").c_str(), "w");
    if (!r) { perror("cart_regs.mem"); return 2; }
    fprintf(r, "%02x\n%02x\n", io.cart_type, io.rd(C64_CART_ROM_SEL));
    for (int i = 0; i < 43; i++) fprintf(r, "%02x\n", io.rd(C64_CART_DESC + i));
    static const uint32_t fl[] = { C64_CART_FL_ENABLE, C64_CART_FL_MAGIC1, C64_CART_FL_MAGIC1 + 1, C64_CART_FL_MAGIC2, C64_CART_FL_MAGIC2 + 1,
                                   C64_CART_FL_MASK, C64_CART_FL_MASK + 1, C64_CART_FL_ID, C64_CART_FL_ID + 1, C64_CART_FL_ID + 2 };
    for (uint32_t a : fl) fprintf(r, "%02x\n", io.rd(a));
    fclose(r);
    FILE *m = fopen((out + "/cart_img.mem").c_str(), "w");
    if (!m) { perror("cart_img.mem"); return 2; }
    uint32_t words = 0, bytes = 0;
    bool run = false;
    for (uint32_t w = 0; w < DDR_BYTES / 16; w++) {
        bool any = false;
        for (int k = 0; k < 16; k++) any |= io.touched[w * 16 + k] != 0;
        if (!any) { run = false; continue; }
        if (!run) fprintf(m, "@%x\n", w);
        run = true;
        for (int k = 15; k >= 0; k--) fprintf(m, "%02x", io.mem[w * 16 + k]);
        fputc('\n', m);
        words++;
        for (int k = 0; k < 16; k++) bytes += io.touched[w * 16 + k];
    }
    fclose(m);
    printf("cart|CART_TYPE %02x|ROM_SEL %u|descriptor valid %u|FL_ENABLE %u|%u DDR2 bytes written (%u words)\n", io.cart_type, io.rd(C64_CART_ROM_SEL),
           io.rd(C64_CART_DESC + 36) & 1, io.rd(C64_CART_FL_ENABLE), bytes, words);
    return 0;
}
