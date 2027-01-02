// registry.u2a (T239.4.2 D9): the entry the host runs once when F5 opens, the client's table it hands over (regapp.h RegApp), and what https.cc takes from
// the host (RegHost): its port to the network and the clock, and the random generator.
#include "regapp.h"
#include "trng.h"
#include "libapi.h"
#include <new>
#include <stdlib.h>

extern "C" void regapp_libc(const LibApi *api, const RegHost *host);   // regapp_libc.cc: the heap and the formatting

namespace {

const RegHost *g_host;

RegClient *t_open(RcEnv *env)
{
    void *m = calloc(1, sizeof(RegClient));
    return m ? new (m) RegClient(*env) : 0;
}

void t_close(RegClient *c)
{
    if (c) {
        c->~RegClient();
        free(c);
    }
}

RcResult t_source_add(RegClient *c, const char *typed) { return c->source_add(typed); }
RcResult t_source_remove(RegClient *c, int i) { return c->source_remove(i); }
RcResult t_set_show_test(RegClient *c, bool on) { return c->set_show_test(on); }
bool t_gate(RegClient *c, HttpsGate *g) { return c->gate(g); }
RcResult t_load(RegClient *c) { return c->load(); }
void t_refresh(RegClient *c) { c->refresh(); }
RcResult t_home(RegClient *c, char *medium, int cap) { return c->home(medium, cap); }
void t_set_home(RegClient *c, const char *medium) { c->set_home(medium); }
RcResult t_install(RegClient *c, int row, RcOutcome *o) { return c->install(row, o); }
RcResult t_download(RegClient *c, int row, RcOutcome *o) { return c->download(row, o); }
RcResult t_remove(RegClient *c, int row, RcOutcome *o) { return c->remove(row, o); }
RcResult t_install_host(RegClient *c, int row, RcOutcome *o) { return c->install_host(row, o); }
int t_update_count(const RegClient *c) { return c->update_count(); }
RcResult t_update_all(RegClient *c, RcAllOutcome *o) { return c->update_all(o); }
const char *t_result_str(int r) { return rc_result_str(r); }
bool t_home_medium(const BootCfg *cfg, char *out, int cap) { return rc_home_medium(*cfg, out, cap); }
bool t_source_url(const char *typed, char *out, int cap, char *name, int ncap) { return rc_source_url(typed, out, cap, name, ncap); }
bool t_index_kept(RegClient *c) { return c->index_kept(); }
RcResult t_index_read(RegClient *c, HttpsGate *g) { return c->index_read(g); }
RcResult t_index_take(RegClient *c) { return c->index_take(); }
int t_link_step(RegClient *c) { return c->link_step(); }
void t_park(RegClient *c) { c->park(); }
bool t_resume(RegClient *c) { return c->resume(); }
RcResult t_previous(RegClient *c, int row, RcOutcome *o) { return c->previous(row, o); }

const RegApp g_app = {
    sizeof(RegApp), REGAPP_MAJOR, sizeof(RegClient), REGAPP_ABI, t_open, t_close, t_source_add, t_source_remove, t_set_show_test, t_gate, t_load, t_refresh, t_home,
    t_set_home, t_install, t_download, t_remove, t_install_host, t_update_count, t_update_all, t_result_str, t_home_medium, t_source_url, t_index_kept, t_index_read,
    t_index_take, t_link_step, t_park, t_resume, t_previous,
};

void reply(AppCtx *ctx, const char *text)
{
    int n = 0;
    while (text[n] && n < ctx->reply_len - 1) {
        ctx->reply[n] = text[n];
        n++;
    }
    ctx->reply[n] = 0;
}

}  // namespace

const HttpsPort *https_port(void) { return g_host->port(); }
bool trng_ok(void) { return g_host->trng_ok(); }
int trng_read(uint8_t *buf, size_t n) { return g_host->trng_read(buf, n); }
bool trng_present(void) { return g_host->trng_present(); }

// The host's export reghost is the needs entry REGHOST_NEED (Makefile APP_NEEDS); the loader refused the file already when the host has another major. A host
// of another stamp (REGAPP_ABI, regabi.h: its size and stamp come first in every build) or with a smaller table is refused here, before anything of its table
// is called, with the reply in the host's log; the host then takes it as an app that does not match (F5's self-repair).
extern "C" int app_main(const LibApi *api, AppCtx *ctx)
{
    uint32_t n = 0;
    const RegHost *h = api->lib ? static_cast<const RegHost *>(api->lib->need(REGHOST_NEED, &n)) : 0;
    if (!h || n < 2 * sizeof(uint32_t)) {
        reply(ctx, "the host's table reghost is missing");
        return 1;
    }
    if (h->abi != REGAPP_ABI || n < sizeof(RegHost)) {
        reply(ctx, "the host was built with other boundary headers than this app (its stamp differs)");
        return 1;
    }
    g_host = h;
    regapp_libc(api, h);
    h->attach(&g_app);
    return 0;
}
