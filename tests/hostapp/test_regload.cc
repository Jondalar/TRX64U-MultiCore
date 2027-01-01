// T239.4.2 D9: the host's half of registry.u2a (host/app/lib/regload.cc) over the loader of coreapp/src: what F5 says when the app is missing, when it does not
// match this host (its needs name another major of the export reghost, its table another major, another stamp REGAPP_ABI or another client size, its
// app_main refuses) or when the heap has no room, and the open, the calls and the close of an app that matches. What is real: RegLoad, the loader, the
// fixture images (tests/loader's ELF packed by tools/u2a_pack.py with the needs of apps/registry/Makefile, run_regload.sh), the binding of the need to the
// export through g_libslot. What is not: the RISC-V code (the loader places the fixture and LibHost::call_main runs the app_main below, which does what
// apps/registry/src/regapp.cc does) and the client (a block of sizeof(RegClient) whose methods count the calls; apps/registry/src/regclient.cc has its own
// test, run_regclient.sh, which also calls every entry of regapp.cc's own table).
//
//   test_regload FIXDIR      (FIXDIR: registry.u2a, reghost2.u2a - run_regload.sh makes them)
#include <string>
#include <vector>
#include <fstream>
#include <sstream>
#include <stdlib.h>
#include "check.h"
#include "regload.h"
#include "libslot.h"

typedef std::vector<uint8_t> Bytes;
static Bytes slurp(const std::string &p)
{
    std::ifstream f(p.c_str(), std::ios::binary);
    std::stringstream s;
    s << f.rdbuf();
    std::string t = s.str();
    return Bytes(t.begin(), t.end());
}

struct MemSource : LibSource {
    Bytes b;
    explicit MemSource(const Bytes &x) : b(x) { }
    uint32_t size() override { return (uint32_t)b.size(); }
    bool read(uint32_t off, void *dst, uint32_t n) override
    {
        if (off > b.size() || b.size() - off < n) return false;
        memcpy(dst, &b[off], n);
        return true;
    }
};

// ---- the app, as apps/registry/src/regapp.cc: the need, the attach, the table

enum Mode { M_GOOD, M_MAJOR, M_CLIENT, M_ABI, M_NOATTACH, M_REFUSE, M_NOHEAP };
static Mode g_mode;
static const LibApi *g_api;
static int g_calls_load, g_calls_close, g_calls_update;
static uint32_t g_need_size;

static RegClient *t_open(RcEnv *)
{
    if (g_mode == M_NOHEAP) return 0;
    return (RegClient *)g_api->mem->malloc(sizeof(RegClient));   // the client in the app's heap; zero rows (count() is 0 on a cleared block)
}
static void t_close(RegClient *c) { g_calls_close++; g_api->mem->free(c); }
static RcResult t_add(RegClient *, const char *) { return RCR_OK; }
static RcResult t_rm(RegClient *, int) { return RCR_OK; }
static RcResult t_show(RegClient *, bool) { return RCR_OK; }
static bool t_gate(RegClient *, HttpsGate *g) { memset(g, 0, sizeof(*g)); return true; }
static RcResult t_load(RegClient *) { g_calls_load++; return RCR_OK; }
static void t_refresh(RegClient *) { }
static RcResult t_home(RegClient *, char *m, int cap) { snprintf(m, cap, "SD"); return RCR_OK; }
static void t_set_home(RegClient *, const char *) { }
static RcResult t_row(RegClient *, int, RcOutcome *) { return RCR_OK; }
static int t_update_count(const RegClient *) { g_calls_update++; return 3; }
static RcResult t_all(RegClient *, RcAllOutcome *) { return RCR_OK; }
static const char *t_str(int) { return "from the app"; }
static bool t_home_medium(const BootCfg *, char *o, int cap) { snprintf(o, cap, "USB0"); return true; }
static bool t_url(const char *, char *, int, char *, int) { return false; }
static int g_calls_kept, g_calls_read, g_calls_take;
static bool t_kept(RegClient *) { g_calls_kept++; return true; }                       // T239.4.2 D10
static RcResult t_read(RegClient *, HttpsGate *) { g_calls_read++; return RCR_OK; }
static RcResult t_take(RegClient *) { g_calls_take++; return RCR_OK; }
static int t_link(RegClient *) { return RCLK_IDLE; }                                    // T347 D9

static RegApp g_table = { sizeof(RegApp), REGAPP_MAJOR, sizeof(RegClient), REGAPP_ABI, t_open, t_close, t_add, t_rm, t_show, t_gate, t_load, t_refresh, t_home, t_set_home,
                          t_row, t_row, t_row, t_row, t_update_count, t_all, t_str, t_home_medium, t_url, t_kept, t_read, t_take, t_link };

static void *g_keep;              // a block the app takes in app_main: the account of the image holds it until the close

static int fake_main(const LibApi *api, AppCtx *ctx)
{
    uint32_t n = 0;
    const RegHost *h = (const RegHost *)api->lib->need(REGHOST_NEED, &n);
    g_need_size = n;
    if (!h || n < sizeof(RegHost)) {
        snprintf(ctx->reply, ctx->reply_len, "the host's table reghost is missing or older than this app");
        return 1;
    }
    g_api = api;
    g_keep = api->mem->malloc(4000);
    if (g_mode == M_REFUSE) {
        snprintf(ctx->reply, ctx->reply_len, "refused for the test");
        return 1;
    }
    RegApp t = g_table;
    if (g_mode == M_MAJOR) t.major = REGAPP_MAJOR + 1;
    if (g_mode == M_CLIENT) t.client_size = sizeof(RegClient) + 4;
    if (g_mode == M_ABI) t.abi = REGAPP_ABI ^ 0x00010000u;            // an app built with other boundary headers (T239.4.2 D9, review A2)
    static RegApp held;
    held = t;
    if (g_mode != M_NOATTACH) h->attach(&held);
    return 0;
}

// ---- the host: the export reghost (regaccess_board.cc's, with the formatting of the Mac), and the loader's machine

static int h_vsnprintf(char *b, size_t n, const char *f, va_list ap) { return vsnprintf(b, n, f, ap); }
static const HttpsPort *no_port(void) { return 0; }
static bool no_trng(void) { return false; }
static int no_read(uint8_t *, size_t) { return -1; }
static const RegHost g_host = { sizeof(RegHost), REGAPP_ABI, no_port, no_trng, no_read, no_trng, h_vsnprintf, regload_attach };
static const void *reghost_table(void) { return &g_host; }

const void *g_libslot_bound[1];
const LibSlot g_libslot[1] = { { "install", REGHOST_EXPORT, REGHOST_MAJOR, reghost_table, 0 } };
const unsigned g_libslot_n = 1;

struct Host : LibHost {
    std::vector<void *> live;
    uint32_t room_ = 0xFFFFFFFFu;
    ~Host() { for (size_t i = 0; i < live.size(); i++) free(live[i]); }
    void *alloc(uint32_t n) override
    {
        if (n > room_) return 0;                                   // a full heap
        void *p = calloc(1, n);
        live.push_back(p);
        return p;
    }
    void release(void *p) override
    {
        for (size_t i = 0; i < live.size(); i++) { if (live[i] == p) { live.erase(live.begin() + i); free(p); return; } }
        printf("FAIL the loader gave back a block it never took\n");
    }
    uint32_t addr_of(const void *p) override { return (uint32_t)(uintptr_t)p; }
    void sync_code(void *, uint32_t) override { }
    bool has_capability(const char *) override { return false; }
    const char *core_name() override { return "host"; }
    int call_register(const Entry &, const LibApi *, LibRecord *) override { return 0; }
    int call_main(const Entry &, const LibApi *api, AppCtx *ctx) override { return fake_main(api, ctx); }
    uint32_t room() override { return room_; }
};

// ---- the environment the client gets (only the log is read here)

struct Env : RcEnv {
    std::vector<std::string> lines;
    BootCfg cfg;
    Env() { memset(&cfg, 0, sizeof(cfg)); }
    FoFs &fs() override { abort(); }
    int fpga_type() override { return 2; }
    int media(char (*)[RC_MEDIUM_MAX], int) override { return 0; }
    const BootCfg &boot() override { return cfg; }
    int boot_add(const char *, char *, int) override { return -1; }
    int boot_remove(int) override { return -1; }
    bool cor_info(const char *, char *, int, int *) override { return false; }
    const char *host_version() override { return "0.0.0"; }
    bool show_test() override { return false; }
    bool set_show_test(bool) override { return false; }
    int sources_load(char *, int) override { return -1; }
    bool sources_save(const char *, int) override { return false; }
    void log(const char *line) override { lines.push_back(line); printf("  log: %s\n", line); }
    bool said(const char *needle) const
    {
        for (size_t i = 0; i < lines.size(); i++) { if (lines[i].find(needle) != std::string::npos) return true; }
        return false;
    }
};

int main(int argc, char **argv)
{
    setvbuf(stdout, 0, _IONBF, 0);
    CHECK(argc == 2);
    std::string dir = argv[1];
    Bytes good = slurp(dir + "/registry.u2a"), other = slurp(dir + "/reghost2.u2a");
    CHECK(good.size() > 64 && other.size() > 64);
    char why[160];

    {   // the file is not there
        Host h;
        LibLoader::Use keep(0);
        RegLoad rl(&h);
        Env env;
        why[0] = 0;
        CHECK(rl.open(0, env, why, sizeof(why)) == 0);
        CHECK(!strcmp(why, REGLOAD_MISSING) && rl.failed() == RLF_MISSING);   // the case F5's self-repair (regfix.cc) answers
        CHECK(env.said("registry.u2a is not there"));
        CHECK(!rl.live() && h.live.empty());
        printf("missing PASS: no client, \"%s\"\n", why);
    }
    {   // its needs name reghost 2.0, this host exports reghost 1: the loader refuses it before it runs
        Host h;
        LibLoader::Use keep(0);
        RegLoad rl(&h);
        Env env;
        MemSource src(other);
        g_mode = M_GOOD;
        g_need_size = 0;
        CHECK(rl.open(&src, env, why, sizeof(why)) == 0);
        CHECK(!strcmp(why, REGLOAD_MISMATCH) && rl.failed() == RLF_MISMATCH);
        CHECK(env.said("is refused") && env.said("reghost"));
        CHECK(g_need_size == 0);                                  // app_main never ran
        CHECK(!rl.live() && h.live.empty());
        printf("needs PASS: reghost>=2.0 refused by the loader, \"%s\"\n", why);
    }
    const struct { Mode m; const char *said; const char *name; } bad[] = {
        { M_MAJOR, "its table is major 2", "table major" },
        { M_CLIENT, "its client is", "client size" },
        { M_ABI, "built for another host", "abi stamp" },
        { M_NOATTACH, "handed no table over", "no table" },
        { M_REFUSE, "refused for the test", "app_main refuses" },
    };
    for (size_t i = 0; i < sizeof(bad) / sizeof(bad[0]); i++) {   // the app runs and does not match: the image and its blocks go back
        Host h;
        LibLoader::Use keep(0);
        RegLoad rl(&h);
        Env env;
        MemSource src(good);
        g_mode = bad[i].m;
        CHECK(rl.open(&src, env, why, sizeof(why)) == 0);
        CHECK(!strcmp(why, REGLOAD_MISMATCH) && rl.failed() == RLF_MISMATCH);
        CHECK(env.said("does not match") && env.said(bad[i].said));
        CHECK(!rl.live() && h.live.empty() && rl.held() == 0);
        printf("%s PASS: \"%s\", nothing held\n", bad[i].name, why);
    }
    {   // no heap for the image
        Host h;
        h.room_ = 64;                                              // less than the image
        LibLoader::Use keep(0);
        RegLoad rl(&h);
        Env env;
        MemSource src(good);
        g_mode = M_GOOD;
        CHECK(rl.open(&src, env, why, sizeof(why)) == 0);
        CHECK(!strcmp(why, REGLOAD_NO_ROOM) && rl.failed() == RLF_NO_ROOM);   // a .txu does not help here: no self-repair
        CHECK(h.live.empty());
        printf("room PASS: \"%s\"\n", why);
    }
    {   // no heap for the client
        Host h;
        LibLoader::Use keep(0);
        RegLoad rl(&h);
        Env env;
        MemSource src(good);
        g_mode = M_NOHEAP;
        CHECK(rl.open(&src, env, why, sizeof(why)) == 0);
        CHECK(!strcmp(why, REGLOAD_NO_ROOM));
        CHECK(!rl.live() && h.live.empty());
        printf("client heap PASS: \"%s\"\n", why);
    }
    {   // the app matches: the client, the calls through the host's RegClient, the close
        Host h;
        LibLoader::Use keep(0);
        RegLoad rl(&h);
        Env env;
        MemSource src(good);
        g_mode = M_GOOD;
        g_calls_load = g_calls_close = g_calls_update = 0;
        RegClient *rc = rl.open(&src, env, why, sizeof(why));
        CHECK(rc != 0 && rl.live() && rl.failed() == RLF_NONE);
        CHECK(g_need_size == sizeof(RegHost));
        CHECK(rl.held() > good.size());                            // the image and the block of app_main, on the app's account
        CHECK(env.said("loaded"));
        CHECK(rl.open(&src, env, why, sizeof(why)) == rc);         // a second open gives the same client
        CHECK(rc->count() == 0);                                   // an inline accessor reads the app's block
        CHECK(rc->load() == RCR_OK && g_calls_load == 1);
        HttpsGate hg;
        CHECK(rc->index_kept() && rc->index_read(&hg) == RCR_OK && rc->index_take() == RCR_OK && g_calls_kept == 1 && g_calls_read == 1 && g_calls_take == 1);
        CHECK(rc->update_count() == 3 && g_calls_update == 1);
        CHECK(!strcmp(rc_result_str(RCR_OK), "from the app"));
        char m[16];
        BootCfg cfg;
        memset(&cfg, 0, sizeof(cfg));
        CHECK(rc_home_medium(cfg, m, sizeof(m)) && !strcmp(m, "USB0"));
        CHECK(rc->home(m, sizeof(m)) == RCR_OK && !strcmp(m, "SD"));
        rl.close();
        CHECK(g_calls_close == 1 && !rl.live() && rl.loaded() && rl.held() > good.size());   // T407 E12: the client goes, the application stays
        CHECK(rc_result_str(RCR_OK) && strcmp(rc_result_str(RCR_OK), "from the app"));   // nothing is loaded: the host's own words
        CHECK(rc->load() == RCR_NO_INDEX && g_calls_load == 1);                         // a stale client calls nothing
        printf("open PASS: client of the app, load/update_count/result_str/home and D10's index_kept/index_read/index_take through its table, close gives back every block\n");
        // and again: a close and an open
        RegClient *rc2 = rl.open(0, env, why, sizeof(why));        // no file: it is there
        CHECK(rc2 != 0 && rc2->load() == RCR_OK && g_calls_load == 2);
        rl.close();
        CHECK(rl.loaded());
        printf("reopen PASS: a second open after the close reads no file\n");
    }
    DONE("test_regload");
}
