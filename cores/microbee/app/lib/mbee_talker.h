// The Microbee BeeTalker: the SP0256-AL2 (sp0256.cc) run for the core's half (mbee_talker.v): the bytes the Microbee writes go to the
// processor, its 10 kHz samples into the core's FIFO, about 40 ms ahead, with the mark where it takes the next byte (LRQ, the interrupt).
#ifndef COREAPP_MBEE_TALKER_H
#define COREAPP_MBEE_TALKER_H

#include "ctx.h"

void mbk_set_rom(CoreCtx *c, const uint8_t *data, uint32_t n);   // the AL2's ROM (al2.bin), when the ROM scan finds it
void mbk_enable(CoreCtx *c, bool on);   // the setting: the core's half is switched by the caller (KBD b6)
void mbk_poll(CoreCtx *c);              // the service: every 10 ms

#endif
