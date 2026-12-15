// T317 P1 (#232): the application's side of the Amiga 1200 measurement core's IDE trace (debug build only, amiga1200_trc.cc). Inert unless the gateware's
// register page 2 answers "T232" (cores/amiga1200/rtl/amiga_trc.v).
#ifndef AMIGA1200_TRC_H
#define AMIGA1200_TRC_H

#include "ctx.h"
#include "ops.h"

// At am_init: probes page 2 until the trace answers, then wraps c->io and the FastSeek table once; every call with the trace queues the event START.
void a12trc_init(CoreCtx *c);
// From op_am_poll, before the media service: drains the ring, queues ALIVE every second, writes a file on R1 and R2.
void a12trc_poll(CoreCtx *c);
// The operation amiga.trace_save (the task "Save IDE trace", R3).
void a12trc_register(OpRegistry &r);

#endif
