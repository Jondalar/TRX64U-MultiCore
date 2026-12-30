// For test_hostapi.cc, which has the dispatcher (hostdomain.cc) without the register and the screen: test_hostops.cc has them.
#include "ops_glue.h"
#include "ctx.h"
CoreCtx *hostops_ctx(void) { static CoreCtx c; if (!c.ops) c.ops = new OpRegistry; return &c; }
bool hc_dl_busy(void) { return false; }
bool hc_dl_asks(char *, int, int *) { return false; }
const char *hc_dl_medium(int) { return ""; }
void hc_dl_medium_pick(const char *) {}
int hostlists_now(const char *, char *, int, int *status) { *status = 404; return -1; }
#include "host_core_ui.h"
#include "host_core_flow.h"
const HcUiEnv &hc_ui_env(void) { static HcUiEnv e; return e; }      // zeros: no screen that could ask
void hc_ui_note(const char *, int) {}
HcJob *hc_ask_job(const HcFlowEnv &, const char *, const char *) { return 0; }
int hostops_board(const char *, char *, int, const char *, const char *, const char *, const char *) { return -1; }
bool hostops_from_board(bool) { return false; }
bool hc_dl_reading(void) { return false; }
