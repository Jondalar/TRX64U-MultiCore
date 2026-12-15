// The Microbee BeeTalker, the application's half (see mbee_talker.h). Written for this project (TREX), after ubee512's beetalker.c.
#include "mbee_talker.h"
#include "mbee_regs.h"
#include "sp0256.h"
#include <stdio.h>
#include <string.h>

namespace {

const int LEAD = 400;           // samples queued ahead (40 ms); the FIFO holds 512, the service runs every 10 ms

struct Talker {
    bool on;
    uint32_t rom_n;
    uint8_t rom[4096];
    sp0256_t sp;
};
Talker g_t;

uint16_t level(CoreCtx *c) { return (uint16_t)(c->io->rd(MB_TK_LEVEL) | (c->io->rd(MB_TK_LEVEL + 1) << 8)); }

void notice(CoreCtx *c, const char *text)
{
    snprintf(c->notice, sizeof(c->notice), "%s", text);
    c->notice_pending = true;
}

}  // namespace

void mbk_set_rom(CoreCtx *c, const uint8_t *data, uint32_t n)
{
    Talker &t = g_t;
    t.rom_n = n < sizeof(t.rom) ? n : (uint32_t)sizeof(t.rom);
    memcpy(t.rom, data, t.rom_n);
    if (t.on) {
        sp0256_init(&t.sp, t.rom, t.rom_n);
    }
    (void)c;
}

void mbk_enable(CoreCtx *c, bool on)
{
    Talker &t = g_t;
    if (on == t.on) return;
    t.on = on;
    if (!on) return;
    sp0256_init(&t.sp, t.rom, t.rom_n);
    c->io->wr(MB_TK_ALD, 0);                      // a byte from before is not this processor's
    if (!t.rom_n) {
        notice(c, "BeeTalker: no speech ROM (al2.bin, the SP0256-AL2's 2 KB) in the core's ROM folder - it stays silent");
    }
}

void mbk_poll(CoreCtx *c)
{
    Talker &t = g_t;
    if (!t.on) return;
    if (c->io->rd(MB_TK_STATUS) & MB_TK_WAITING) {
        uint8_t b = c->io->rd(MB_TK_ALD);
        c->io->wr(MB_TK_ALD, 0);
        sp0256_ald(&t.sp, b);
    }
    int room = LEAD - (int)level(c);
    for (int guard = 0; room > 0 && guard < 64; guard++) {
        if (t.sp.halted && t.sp.lrq) {            // idle, nothing waiting: nothing to play (the core holds the last sample)
            break;
        }
        int16_t buf[64];
        bool took = false;
        int n = sp0256_run(&t.sp, buf, room < 64 ? room : 64, &took);
        if (took) {
            c->io->wr(MB_TK_MARK, 0);
        }
        for (int i = 0; i < n; i++) {
            c->io->wr(MB_TK_LO, (uint8_t)buf[i]);
            c->io->wr(MB_TK_HI, (uint8_t)((uint16_t)buf[i] >> 8));
        }
        room -= n;
    }
}
