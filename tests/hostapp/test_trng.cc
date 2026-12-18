// T239.4.2 P3 / S7 (host side): trng_board.cc over a model of the generator's registers (host/trng.v, 0x10060920): 32 bytes per 20 words,
// two reads differ, refusal on an old gateware (ID 0), on the FAIL flag, on a flag in the middle of a read, on a flag between the status read and +7,
// and after the poll limit (buffer zeroed);
// trng_raw hands the raw word with GAP (+2 b5) and refuses a gateware before version 2 (section 5 B6).
#include <stdint.h>
uint8_t model_rd(int o);
#define TRNG_REG(o) model_rd(o)
#include "trng_board.cc"
#include <stdio.h>
int mode = 0, ready_in = 0, reads7 = 0; uint32_t word = 0x11223344; int id = 0x52, ver = 2, gap = 0; int fail = 0, fail_at = 0; long polls = 0;
uint8_t model_rd(int o) {
    switch (o) {
    case 0: return id;
    case 1: return ver;
    case 2: polls++; if (fail) return 0x02; if (mode == 1) return 0x10; if (mode == 2 && reads7 >= 5) return 0x02; if (++ready_in >= 3) return 0x01 | 0x10 | gap; return 0x10 | gap;
    // mode 3: FAIL rises at the read of +4 of word fail_at (after its status read); from then on the data bytes read 0
    case 4: if (mode == 3 && reads7 == fail_at) fail = 1; return fail ? 0 : word & 0xFF;
    case 5: return fail ? 0 : word >> 8; case 6: return fail ? 0 : word >> 16;
    case 7: { uint8_t b = fail ? 0 : word >> 24; reads7++; ready_in = 0; word = word * 1664525u + 1013904223u; return b; }
    }
    return 0;
}
int main() {
    uint8_t b[48]; int bad = 0;
    int r = trng_read(b, 48); if (r != 48 || reads7 != 40) { printf("FAIL read 48: r=%d words=%d\n", r, reads7); bad++; }
    uint8_t c[48]; reads7 = 0; r = trng_read(c, 48); if (r != 48 || !memcmp(b, c, 48)) { printf("FAIL second read\n"); bad++; }
    if (!trng_ok()) { printf("FAIL ok\n"); bad++; }
    id = 0; if (trng_ok() || trng_read(b, 4) != -1) { printf("FAIL old bitstream\n"); bad++; } id = 0x52;
    fail = 1; if (trng_ok() || trng_read(b, 4) != -1) { printf("FAIL flag\n"); bad++; } fail = 0;
    // flag during a read: set after some words
    if (trng_read(b, 0) != 0) { printf("FAIL n=0\n"); bad++; }
    mode = 1; polls = 0; memset(b, 0xAA, 8); r = trng_read(b, 8); if (r != -1 || polls < 1000000 || b[0]) { printf("FAIL timeout r=%d polls=%ld\n", r, polls); bad++; }
    mode = 2; reads7 = 0; memset(b, 0xAA, 8); r = trng_read(b, 8); if (r != -1 || b[0] || b[7]) { printf("FAIL flag mid-read r=%d\n", r); bad++; }
    // trng_raw: the word as the registers give it, GAP 0 and 1, refusal on version 1, on ID 0 and on FAIL
    mode = 0; uint32_t w = 0, w0 = word;
    r = trng_raw(&w); if (r != 0 || w != w0) { printf("FAIL raw word r=%d %08x, expected %08x\n", r, (unsigned)w, (unsigned)w0); bad++; }
    gap = 0x20; r = trng_raw(&w); if (r != 1) { printf("FAIL raw GAP r=%d\n", r); bad++; } gap = 0;
    ver = 1; r = trng_raw(&w); if (r != -1) { printf("FAIL raw on version 1 r=%d\n", r); bad++; } ver = 2;
    id = 0; r = trng_raw(&w); if (r != -1) { printf("FAIL raw on an old bitstream r=%d\n", r); bad++; } id = 0x52;
    fail = 1; r = trng_raw(&w); if (r != -1) { printf("FAIL raw on the flag r=%d\n", r); bad++; } fail = 0;
    // FAIL between the status read and +7: the word (its bytes read 0) is dropped, also when it is the last word of the last block
    mode = 3; reads7 = 0; fail_at = 19; memset(b, 0xAA, 32); r = trng_read(b, 32);
    if (r != -1 || b[0] || b[31]) { printf("FAIL flag after the status read of the last word r=%d\n", r); bad++; } fail = 0;
    reads7 = 0; fail_at = 0; w = 1; r = trng_raw(&w); if (r != -1) { printf("FAIL raw with the flag after the status read r=%d w=%08x\n", r, (unsigned)w); bad++; }
    fail = 0; mode = 0;
    printf("%s model test of trng_board.cc\n", bad ? "FAIL" : "PASS");
    return bad;
}
