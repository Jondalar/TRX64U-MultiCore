// T324 S4, S6, S7, S8, S11, S12, S13: the host runs `.u2a` applications. The board's code (hostapps.cc over the loader, index and application host of coreapp/src); the card is a
// FakeFs, the tasks are threads, the images are the loader's fixture ELF under other names (run_hostapps.sh packs them) and the test plays app_main by the action.
//
//   test_hostapps FIXDIR
#include <atomic>
#include <chrono>
#include <fstream>
#include <map>
#include <memory>
#include <mutex>
#include <sstream>
#include <thread>
#include "check.h"
#include "host_core_rows.h"
#include "fakes.h"
#include "hostos.h"
#include "hostapps.h"
#include "appops.h"
#include "hostops.h"
#include "ops_glue.h"
#include "keyboard.h"
#include "menuctl.h"
#include "contrib.h"
#include "svclocal.h"

static CoreCtx &g_ctx = *hostops_ctx();
static OpRegistry g_ops;
static std::atomic<bool> g_release(false), g_running(false), g_job_release(false);
static std::string g_log;                      // what the application got, in order
static std::mutex g_log_mu;
static void said(const std::string &s) { std::lock_guard<std::mutex> l(g_log_mu); g_log += s + ";"; }
static std::string taken() { std::lock_guard<std::mutex> l(g_log_mu); std::string s = g_log; g_log.clear(); return s; }

static int job_fn(SvcJobH *, void *)
{
    while (!g_job_release) { std::this_thread::sleep_for(std::chrono::milliseconds(2)); }
    return 0;
}

static int play(const LibApi *api, AppCtx *ctx)
{
    const std::string a = ctx->action;
    said("action=" + a + ",file=" + ctx->file);
    if (a == "ask" || a == "read") {
        api->dlg->message("Test", "A message.");
        said("message");
        said(api->dlg->confirm("Test", "Yes or no?") ? "yes" : "no");
        const char *items[3] = { "one", "two", "three" };
        said("choose=" + std::to_string(api->dlg->choose("Pick", items, 3, 0)));
        char buf[32] = "";
        said(api->dlg->text("Name", buf, 20) ? std::string("text=") + buf : std::string("text cancelled"));
        char path[256] = "";
        said(api->dlg->pick_file("/SD/games", ".txt", path, sizeof(path)) ? std::string("file=") + path : std::string("file cancelled"));
        void *bar = api->dlg->progress_open("Working", 4);
        api->dlg->progress_set(bar, 2, "half");
        g_running = true;
        while (!g_release) { std::this_thread::sleep_for(std::chrono::milliseconds(2)); }
        api->dlg->progress_close(bar);
        said("done");
    } else if (a == "close") {
        said(api->dlg->confirm("Test", "Open while closing?") ? "yes" : "no");
    } else if (a == "idle") {                  // waits without a question or a bar, ends when asked to
        g_running = true;
        while (!g_release && !api->job->stop_requested()) { std::this_thread::sleep_for(std::chrono::milliseconds(2)); }
    } else if (a == "deaf") {                  // does not listen
        g_running = true;
        while (!g_release) { std::this_thread::sleep_for(std::chrono::milliseconds(2)); }
    } else if (a == "job") {
        api->job->start(job_fn, 0, 4096);
        g_running = true;
        while (!g_release && !api->job->stop_requested()) { std::this_thread::sleep_for(std::chrono::milliseconds(2)); }
    } else if (a == "groups") {                // S11: what a core has and the host has not
        said(api->io ? "io there" : "io null");
        {                                      // T324 S14: the group svc reaches what the host gave the loader
            char out[64];
            int st = 0;
            const int n = api->svc ? api->svc->request("GET", "/v1/info", 0, out, sizeof(out), &st) : -99;
            said("svc=" + std::to_string(n) + "," + std::to_string(st));
        }
        if (api->settings) { said(api->settings->find("nothing") < 0 && !api->settings->set(0, 1) ? "settings: not there" : "settings: answered"); }
        if (api->ctx) {
            char out[64];
            api->ctx->target_path("a", ".txt", out, sizeof(out));      // a path on the first medium, as in a core
            said(!api->ctx->core_folder("x", out, sizeof(out)) && !api->ctx->media_source("a", out, sizeof(out)) ? "ctx: not there" : "ctx: answered");
            api->ctx->set_paused(true);
            api->ctx->mount_notify("a");
            api->ctx->browse_at("/SD");
        }
        if (api->overlay) {
            int w = 0, h = 0;
            said(api->overlay->canvas(&w, &h) < 0 && api->overlay->goto_screen("F5") < 0 && api->overlay->exit_to_machine(0) < 0 ? "overlay: not there" : "overlay: answered");
            api->overlay->menu_hide();
            api->overlay->menu_show();
        }
        if (api->wb) { said(api->wb->pending() == 0 && api->wb->unregister_medium() < 0 ? "wb: not there" : "wb: answered"); api->wb->mark(0, 1); }
        if (api->screen) {
            SvcScreenInfo si;
            memset(&si, 0, sizeof(si));
            si.size = sizeof(si);
            said(api->screen->info(&si) < 0 && api->screen->take(0, 0) < 0 ? "screen: not there" : "screen: answered");
            api->screen->give_back();
        }
    }
    return 0;
}

struct FakeLocal : LocalSvc {
    FakeLocal() : LocalSvc(LocalPort{}) { }
    int request(const char *method, const char *address, const char *, char *out, int cap, int *status) override
    {
        snprintf(out, cap, "%s %s", method, address);
        *status = 200;
        return (int)strlen(out);
    }
    int event(int, char *, int) override { return 0; }
    void drop(int) override { }
};
static FakeLocal g_local;

struct Host : LibHost {
    std::mutex mu;
    std::map<void *, uint32_t> live;
    uint32_t bytes = 0, room_ = 0xFFFFFFFFu;
    void *alloc(uint32_t n) override { void *p = malloc(n ? n : 1); std::lock_guard<std::mutex> l(mu); live[p] = n; bytes += n; return p; }
    void release(void *p) override { std::lock_guard<std::mutex> l(mu); if (live.count(p)) { bytes -= live[p]; live.erase(p); free(p); } }
    uint32_t addr_of(const void *p) override { return (uint32_t)(uintptr_t)p; }
    void sync_code(void *, uint32_t) override { }
    bool has_capability(const char *) override { return false; }
    const char *core_name() override { return "host"; }
    int call_register(const Entry &, const LibApi *, LibRecord *) override { return 0; }
    int call_main(const Entry &, const LibApi *api, AppCtx *ctx) override { return play(api, ctx); }
    uint32_t room() override { return room_; }
};

struct ClockIo : FakeIo {
    uint32_t now_ms() override
    {
        using namespace std::chrono;
        return (uint32_t)duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
    }
};

static std::string g_note;
static int g_ended;
static void env_note(const char *t, bool) { g_note = t; }
static void env_ended(const char *) { g_ended++; }
static void env_action(const char *, int) { }

// the loop's pass until `p` holds (2 s at most)
template <class P> static bool pump(P p)
{
    for (int i = 0; i < 1000; i++) {
        hostapps_service(true);
        if (p()) { return true; }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return false;
}
static HcPage g_pg;
static bool page_with(const char *needle)
{
    if (!hostapps_page(&g_pg)) { return false; }
    std::string s = g_pg.title;
    for (int i = 0; i < HC_PAGE_LINES; i++) { s += "|"; s += g_pg.line[i]; }
    return s.find(needle) != std::string::npos;
}
static bool wait_page(const char *needle) { return pump([needle] { return page_with(needle); }); }
static bool closed() { return !hostapps_apphost()->busy(); }

static int op(const char *name, const char *app, const char *action, const char *file, std::string *msg)
{
    OpIn in[3] = { in_str("app", app), in_str("action", action), in_str("file", file) };
    OpResult r;
    memset(&r, 0, sizeof(r));
    const int rc = ops_of(&g_ctx)->call(&g_ctx, name, in, app ? 3 : 0, &r);
    if (msg) { *msg = r.msg; }
    return rc;
}

static std::vector<uint8_t> slurp(const std::string &p)
{
    std::ifstream f(p.c_str(), std::ios::binary);
    std::stringstream s;
    s << f.rdbuf();
    std::string t = s.str();
    return std::vector<uint8_t>(t.begin(), t.end());
}

int main(int argc, char **argv)
{
    setvbuf(stdout, 0, _IONBF, 0);
    CHECK(argc == 2);
    const std::string dir = argv[1];
    FakeFs fs;
    fs.put("/SD/cores/apps/tapp.u2a", slurp(dir + "/tapp.u2a"));
    fs.put("/SD/cores/apps/other.u2a", slurp(dir + "/other.u2a"));
    fs.put("/SD/cores/apps/scr.u2a", slurp(dir + "/scr.u2a"));
    fs.put_text("/SD/games/a.txt", "x");
    Host host;
    HostOs os;
    ClockIo io;
    static SvcNet net;
    g_ctx.ops = &g_ops;
    g_ops.contributor("base");
    ops_register_apps(g_ops);
    HostAppsEnv env = { &fs, &host, &os, &io, &net, 0, 0, env_note, env_ended, env_action, 0, 0, &g_local };
    hostapps_init(env);
    std::string msg;
    char why[160];

    // ---- S4: what a client says
    CHECK_EQ(op("app.close", 0, 0, 0, &msg), OPE_FAILED);
    CHECK_STR(msg.c_str(), "No application is open.");
    {
        char out[1024];
        int status = 200;
        svc_list_apps(&g_ctx, "", 0, out, sizeof(out), &status);
        const std::string l = out;
                CHECK(l.find("\"name\":\"tapp\"") != std::string::npos && l.find("\"version\":\"0.1\"") != std::string::npos && l.find("cores/apps/other.u2a") != std::string::npos);
    }
    CHECK_EQ(op("app.open", "tapp", "idle", "", &msg), OPE_OK);
    CHECK(pump([] { return g_running.load(); }));
    CHECK_EQ(op("app.close", 0, 0, 0, &msg), OPE_OK);        // asked for at once, also on the task of service(); the next pass closes and says so
    CHECK_STR(msg.c_str(), "Closing tapp ...");
    CHECK(!closed());
    g_note.clear();
    CHECK(pump(closed));
    CHECK_STR(g_note.c_str(), "tapp closed.");
    taken();

    // ---- S6: the File Browser's RETURN, then every question, by keys
    g_running = false;
    CHECK(hostapps_browse("/SD/games/a.txt"));                // one action: it runs
    CHECK(wait_page("A message."));
    CHECK_EQ(g_pg.nchoice, 1);
    hostapps_key(KEY_RETURN);
    CHECK(wait_page("Yes or no?"));
    hostapps_key('y');
    CHECK(wait_page("Pick"));
    CHECK_EQ(g_pg.nrows, 3);
    hostapps_key(KEY_DOWN);
    hostapps_key(KEY_RETURN);
    CHECK(wait_page("Name"));
    CHECK(g_pg.input);
    hostapps_key('h');
    hostapps_key('i');
    hostapps_key(KEY_RETURN);
    CHECK(wait_page("a.txt"));
    hostapps_key(KEY_DOWN);                                   // the first row is ".."
    hostapps_key(KEY_RETURN);
    CHECK(pump([] { return g_running.load() && page_with("half"); }));
    CHECK_EQ(g_pg.bar, 50);
    CHECK(hostapps_key(KEY_F5));                              // under the bar no key reaches the menu
    CHECK(!hostapps_leave(why, sizeof(why)));                 // S8: working: the core is not started
    CHECK_STR(why, "tapp is still working: the core is not started.");
    g_release = true;
    CHECK(pump(closed));
    {
        const std::string l = taken();
        CHECK(l.find("action=read,file=/SD/games/a.txt;message;yes;choose=1;text=hi;file=/SD/games/a.txt;done;") != std::string::npos);
        if (l.find("done;") == std::string::npos) { printf("  log %s\n", l.c_str()); }
    }
    CHECK(g_ended > 0);

    // ---- S6: the same by a client (hostapps_answer), and S7 while it waits
    g_release = false;
    g_running = false;
    CHECK_EQ(op("app.open", "tapp", "ask", "", &msg), OPE_OK);
    CHECK(wait_page("A message."));
    CHECK_EQ(op("app.open", "other", "", "", &msg) != OPE_OK, 1);
    CHECK_STR(msg.c_str(), "Close tapp first.");
    hostapps_key(g_pg.choice[0].key);                          // a message and a yes/no question: a client's choice is the key of the page
    CHECK(wait_page("Yes or no?"));
    CHECK_EQ(g_pg.nchoice, 2);
    hostapps_key(g_pg.choice[1].key);
    CHECK(wait_page("Pick"));
    CHECK(!hostapps_answer("9", why, sizeof(why)));
    CHECK(hostapps_answer("2", why, sizeof(why)));
    CHECK(wait_page("Name"));
    CHECK(hostapps_answer("web", why, sizeof(why)));
    CHECK(wait_page("a.txt"));
    CHECK(hostapps_answer("/SD/games/a.txt", why, sizeof(why)));
    g_release = true;
    CHECK(pump(closed));
    CHECK(taken().find("message;no;choose=2;text=web;file=/SD/games/a.txt;done;") != std::string::npos);

    // ---- S6: closing with a question open answers "cancelled" and frees the image
    const uint32_t before = host.bytes;
    g_release = false;
    CHECK_EQ(op("app.open", "tapp", "close", "", &msg), OPE_OK);
    CHECK(wait_page("Open while closing?"));
    CHECK(hostapps_leave(why, sizeof(why)));
    CHECK(pump(closed));
    CHECK(taken().find("no;") != std::string::npos);
    CHECK_EQ(host.bytes, before);

    // ---- S8: an application that does not answer: the core starts after 4 s
    g_release = false;
    g_running = false;
    CHECK_EQ(op("app.open", "tapp", "deaf", "", &msg), OPE_OK);
    CHECK(pump([] { return g_running.load(); }));
    {
        const uint32_t t0 = io.now_ms();
        CHECK(hostapps_leave(why, sizeof(why)));
        const uint32_t took = io.now_ms() - t0;
        CHECK(took >= 3900 && took < 6000);
    }
    g_release = true;
    CHECK(pump(closed));

    // ---- S8: a job of the application runs: refused with a sentence
    g_release = false;
    g_running = false;
    CHECK_EQ(op("app.open", "tapp", "job", "", &msg), OPE_OK);
    CHECK(pump([] { return g_running.load(); }));
    CHECK(!hostapps_leave(why, sizeof(why)));
    g_job_release = true;
    g_release = true;
    CHECK(pump(closed));
    taken();

    // ---- S11: what the host has not answers "not there"
    CHECK_EQ(op("app.open", "tapp", "groups", "", &msg), OPE_OK);
    CHECK(pump(closed));
    {
        const std::string l = taken();
        printf("  groups: %s\n", l.c_str());
        CHECK(l.find("io null;") != std::string::npos);
        CHECK(l.find("svc=12,200;") != std::string::npos);
        CHECK(l.find(": answered") == std::string::npos);
    }

    // ---- S13: 20 times open and close, and one that does not fit
    CHECK_EQ(op("app.open", "tapp", "once", "", &msg), OPE_OK);
    CHECK(pump(closed));
    const uint32_t heap = host.bytes;
    for (int i = 0; i < 20; i++) {
        CHECK_EQ(op("app.open", "tapp", "once", "", &msg), OPE_OK);
        CHECK(pump(closed));
    }
    CHECK_EQ(host.bytes, heap);
    taken();
    host.room_ = 16;
    g_note.clear();
    const int rc = op("app.open", "tapp", "once", "", &msg);
    if (rc == OPE_OK) { CHECK(pump(closed)); msg = g_note; }
    CHECK(msg.find("Not enough memory for tapp (needs ") != std::string::npos);
    if (msg.find("Not enough") == std::string::npos) { printf("  got: %s\n", msg.c_str()); }
    CHECK(taken().empty());

    host.room_ = 0xFFFFFFFFu;
    // ---- T324 S14: a file that uses api->svc says `needs base >= 4.7`; a base of before refuses it by that
    {
        fs.put("/SD/new.u2a", slurp(dir + "/new.u2a"));
        OpRegistry reg;
        LibLoader old(&host, &reg, 6);
        std::unique_ptr<CoreFile> nf(fs.open("/SD/new.u2a", false));
        CHECK(nf != 0);
        if (nf) {
            CoreFileSource src(nf.get());
            int h = -1;
            char err[LIB_ERR_MAX] = "";
            CHECK_EQ(old.load(&src, &h, err, sizeof(err)), LIB_NEEDS);
            CHECK(strstr(err, "needs base 4.7, this base is 4.6") != 0);
        }
    }

    // ---- S5: the page Apps (F6) lists the application that asks (D17: hc_apps_list, the host draws it), RETURN starts it, its screens have the keys and F10 closes them
    hostapps_open_page();
    CHECK(!hostapps_screen());                                  // the page is the host's own, no screen of an application
    CHECK_EQ(hostapps_state(), 1);
    CHECK_EQ(hc_apps_list->count(), 1);
    {
        char name[32], ver[16];
        CHECK(hc_apps_list->row(0, name, sizeof(name), ver, sizeof(ver)));
        CHECK_STR(name, "scr");
        CHECK_STR(ver, "0.2");
        CHECK(!hc_apps_list->row(1, name, sizeof(name), ver, sizeof(ver)));
    }
    hc_apps_list->open();
    CHECK(pump([] { return hostapps_apphost()->session() != 0; }));
    CHECK(hostapps_screen() == hostapps_apphost()->session());
    CHECK_EQ(hostapps_state(), 3);
    CHECK_STR(hostapps_apphost()->open_name(), "scr");
    CHECK(!hostapps_page(&g_pg));
    g_note.clear();
    CHECK(hostapps_key(KEY_F10));
    CHECK(pump(closed));
    CHECK(!hostapps_screen());
    CHECK_STR(g_note.c_str(), "scr closed.");
    CHECK(!hostapps_key(KEY_F3));                               // no application: the keys are the host's

    // ---- S17: the list follows the folder, the cursor stays on its application; a scan done elsewhere does not hide a change
    auto sel_name = [] {
        static char name[32];
        char ver[16];
        name[0] = 0;
        hc_apps_list->row(hc_apps_list->sel(), name, sizeof(name), ver, sizeof(ver));
        return (const char *)name;
    };
    fs.put("/SD/cores/apps/zed.u2a", slurp(dir + "/zed.u2a"));
    hostapps_open_page();
    CHECK_STR(sel_name(), "scr");
    CHECK(!hostapps_rescan());                                 // nothing changed
    hc_apps_list->select(1);
    CHECK_STR(sel_name(), "zed");
    CHECK(fs.remove("/SD/cores/apps/scr.u2a"));                // one of two goes
    CHECK(hostapps_rescan());
    CHECK_EQ(hc_apps_list->count(), 1);
    CHECK_STR(sel_name(), "zed");
    fs.put("/SD/cores/apps/scr.u2a", slurp(dir + "/scr.u2a"));  // one comes, and app.open reads the folders before the loop does
    CHECK(op("app.open", "nosuch", "", "", &msg) != OPE_OK);
    CHECK(hostapps_rescan());
    CHECK_EQ(hc_apps_list->count(), 2);
    CHECK_STR(sel_name(), "zed");
    CHECK(fs.remove("/SD/cores/apps/scr.u2a"));
    CHECK(fs.remove("/SD/cores/apps/zed.u2a"));
    CHECK(hostapps_rescan());                                  // the last one goes: no page
    CHECK_EQ(hostapps_state(), 0);
    CHECK_EQ(hc_apps_list->count(), 0);

    hostapps_reset();
    os.join_all();
    DONE("test_hostapps");
}
