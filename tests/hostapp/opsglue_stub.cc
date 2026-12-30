// ops_glue.cc's two calls for a bench that does not link it: the register stands in the context.
#include "ops_glue.h"
#include "ctx.h"
OpRegistry *ops_of(CoreCtx *c) { return c->ops; }
int ops_call(CoreCtx *c, const char *name, const OpIn *in, int nin, OpResult *r) { return c->ops->call(c, name, in, nin, r); }
