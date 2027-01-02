// T389 W1: the host's operations, lists and states over HTTP, with the real screen, model and service underneath (the rig of the render bench): every request goes through webnet_serve
// and the one door (UD_OP). Every answer is written to <out>/bodies.txt, one a line; the caller reads each as JSON.
//   test_hostops <out> <tree of render/mktree.py>
#include <algorithm>              // before integer.h, whose min/max macros break it
#include <atomic>
#include <chrono>
#include <mutex>
#include <thread>
#include "fw_part.h"
#include "host_rig.h"
#include "host_core_dl.h"
#include "host_core_nav.h"
#include "hostsetup.h"
#include "webnet.h"
#include "webapi.h"
#include "webfile.h"
#include "svc.h"
#include "ops_glue.h"
#include "hostops.h"
#include "ctx.h"
#include "host_core_ui.h"
#include "host_core_fh.h"
#include "host_core_wiz.h"
#include "host_core_job.h"
#include "host_core_flow_util.h"
#include "host_core_nd.h"
#include "host_core_cfgov.h"
#include "host_core_webcfg.h"
#include "host_core_setov.h"
#include "host_core_txp.h"
#include "ntpstate.h"
#include "ftpstate.h"
#include "hostapps.h"
#include "../coreapp/fakes.h"
#include "../coreapp/hostos.h"
#include <dirent.h>
#include <functional>
#include <sys/stat.h>
#include <unistd.h>

extern void hostui_test_init(const char *cfgtext);
extern int hostui_test_cfg_n(void);
extern int hostui_test_cfg_def(void);
extern const char *hostui_test_cfg_path(int i);
extern void hostui_test_api_init(void);
extern void hostui_test_api_stall(bool on);
extern int hostui_test_api_pass(void);
extern int hostui_test_browse_rows(char *out, int max);
extern void hostui_test_board_key(int k);
extern void hostui_test_ui_task(bool on);
extern void hostui_test_web_model(void);
extern void hostui_test_web_publish(void);
extern void hostui_test_job_async(bool on);
extern bool hostui_test_job_active(void);
extern bool hostui_test_job_step(void);
extern int hostui_test_job_state(void);
extern int hostui_test_up_writes(void);
extern Flash *hostui_test_flash;
extern void hostui_test_apps(HostAppsEnv env);
extern void hostui_test_loop_pass(void);
extern bool hostui_test_apps_screen(void);
extern bool hostui_test_apps_page(void);
extern void hostui_test_view(int v);
extern int hostui_test_fm_page(char *out, int max);
extern bool hostui_test_pq(char *title, char *l0, char *l1, char *key, int n, int *key_y, int *above_y2, int *box_y2, int *cx_off, int *cy_off);
class CountFlash : public Flash {                // what an update that is not answered with yes may not touch
public:
    int writes = 0;
    const char *get_type_string(void) { return "Winbond W25Q128"; }
    int get_page_size(void) { return 256; }
    int get_sector_size(int) { return 4096; }
    int page_to_sector(int page) { return page / 16; }
    bool need_erase(void) { return true; }
    bool erase_sector(int) { writes++; return true; }
    bool read_page(int, void *b) { memset(b, 0xFF, 256); return true; }
    bool write_page(int, const void *) { writes++; return true; }
};

class BadFlash : public CountFlash {             // a flash as it is, whose writes fail while `bad`
public:
    std::vector<uint8_t> mem;
    bool bad = true;
    BadFlash() : mem(16 << 20, 0xFF) { }
    bool erase_sector(int s) { writes++; memset(&mem[(size_t)s * 4096], 0xFF, 4096); return true; }
    bool read_page(int p, void *b) { memcpy(b, &mem[(size_t)p * 256], 256); return true; }
    bool write_page(int p, const void *b)
    {
        writes++;
        if (bad) return false;
        for (int i = 0; i < 256; i++) mem[(size_t)p * 256 + i] &= ((const uint8_t *)b)[i];
        return true;
    }
};

static FILE *g_bodies;
static char g_out[262144];
struct Resp { int status; std::string body; };
static Resp send(const std::string &raw)
{
    static HttpReq q;
    http_init(&q);
    snprintf(q.peer, sizeof(q.peer), "203.0.113.9");
    http_feed(&q, raw.data(), (int)raw.size());
    bool ws = false;
    const int n = q.state == HS_READY ? webnet_serve(q, g_out, sizeof(g_out), &ws) : webnet_serve_bad(q, g_out, sizeof(g_out));
    Resp r;
    r.status = 0;
    if (n > 0) {
        const std::string all(g_out, n);
        const size_t e = all.find("\r\n\r\n");
        r.status = atoi(all.c_str() + 9);
        r.body = all.substr(e + 4);
        if (r.body[0] == '{') fprintf(g_bodies, "%s\n", r.body.c_str());
    }
    return r;
}
static Resp GETR(const std::string &p) { hostui_test_web_publish(); return send("GET " + p + " HTTP/1.1\r\nHost: x\r\n\r\n"); }
static Resp OP(const std::string &name, const std::string &body = "")
{
    hostui_test_web_publish();
    const Resp r = send("POST /v1/ops/" + name + " HTTP/1.1\r\nHost: x\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body);
    printf("  %s %s -> %d %s\n", name.c_str(), body.c_str(), r.status, r.body.c_str());
    return r;
}
static bool in(const Resp &r, const char *t) { return r.body.find(t) != std::string::npos; }
static std::string items(const Resp &r)      // what stands between the brackets of "items"
{
    const size_t a = r.body.find("\"items\":["), b = r.body.rfind(']');
    return a == std::string::npos || b == std::string::npos ? "?" : r.body.substr(a + 9, b - a - 9);
}
static int count(const std::string &s, const char *t) { int n = 0; for (size_t p = s.find(t); p != std::string::npos; p = s.find(t, p + 1)) n++; return n; }
static std::string id_of(int i) { char id[16]; webapi_make_id(i, hostui_test_cfg_path(i), id); return id; }
static std::string entry(int i, const std::string &more = "") { return "{\"entry\":\"" + id_of(i) + "\"" + more + "}"; }
static void answer(const char *choice)
{
    UicIntent an;
    UicReply r;
    memset(&an, 0, sizeof(an));
    memset(&r, 0, sizeof(r));
    an.kind = UD_ANSWER;
    snprintf(an.q, sizeof(an.q), "%s", hostapi_service()->q_id);
    snprintf(an.choice, sizeof(an.choice), "%s", choice);
    uic_submit(hostapi_service(), an, &r);
    CHECK(r.r == UR_TAKEN || (printf("answer %s: %s\n", choice, r.why), false));
}
// The board's main loop while a job is up; stops when the job waits for an answer (asking) or when it is over
static void loop(bool until_asking = false)
{
    for (int i = 0; i < 3000; i++) {
        hostui_test_ui_task(true);
        hostapi_pass(false);
        const bool over = !hostui_test_job_active() || hostui_test_job_step();
        hostui_test_ui_task(false);
        if (over && !hostui_test_job_active() && i > 3) break;
        if (until_asking && i > 20 && hostui_test_job_active() && hostui_test_job_state() == 1) break;
    }
    hostui_test_api_pass();
}
static void put(const char *p, int n, int seed)
{
    char d[700];
    snprintf(d, sizeof(d), "%s%s", g_root, p);
    for (char *s = d + strlen(g_root) + 1; (s = strchr(s, '/')); s++) { *s = 0; mkdir(d, 0755); *s = '/'; }
    FILE *f = fopen(d, "wb");
    for (int i = 0; f && i < n; i++) fputc((i * seed + 7) & 0xFF, f);
    if (f) fclose(f);
}

static const char CFG[] = "default=0\ncore=/SD/cores/trx64.cor|TRX64 Ultimate (C64)||0\ncore=/Usb0/cores/vc20.cor|VC-20 (PAL)||0\ncore=/Usb0/many/m1.cor|Core number 1||0\n";
static void fresh(const char *cfg = CFG)
{
    hostui_test_init(cfg);
    hostui_test_api_init();
    hostui_test_web_model();
    webnet_set_service(hostapi_service());
    hostui_test_job_async(true);
    hostui_test_api_pass();
    kbn = 0;
}

static int (*g_page_hook)(void);
static int slow_page(const char *path, const char *after, bool adir, HostPageEntry *out, int n, int *total)
{
    if (g_page_hook) g_page_hook();
    return hostfs_page(path, after, adir, out, n, total);
}
static bool no_private(const char *) { return false; }
static void nop(void) { }

static void lists(void)
{
    fresh();
    Resp o = GETR("/v1/ops");
    CHECK(o.status == 200);
    const OpRegistry *r = ops_of(hostops_ctx());
    CHECK(r->nops() == 67 && r->nstates() == 18);
    for (int i = 0; i < r->nops(); i++) {                                     // S1: every operation is described
        const Resp one = GETR(std::string("/v1/ops/") + r->op_at(i)->name);
        CHECK(one.status == 200 && in(o, r->op_at(i)->name) && in(one, "\"title\":\"") && in(one, "\"help\":\"") && (in(one, "\"word\":\"/") || in(one, "\"word\":\"!")));
    }
    CHECK(GETR("/v1/ops/no.such").status == 404 && OP("no.such").status == 404);
    o = GETR("/v1/info");
    CHECK(o.status == 200 && in(o, "\"api\":2") && in(o, "\"app\":\"host\"") && in(o, "\"ops\":67"));

    o = GETR("/v1/state");
    CHECK(o.status == 200 && in(o, "host.version") && in(o, "\"menu.entries\"") && in(o, "question.open"));
    CHECK(in(GETR("/v1/state/menu.auto"), "TRX64 Ultimate (C64)") && in(GETR("/v1/state/menu.entries"), "\"3\""));
    CHECK(GETR("/v1/state/no.such").status == 404);
    o = GETR("/v1/list");
    for (const char *n : { "menu", "media", "files", "cores", "registry", "netdrives", "roms", "configs", "wifi", "settings" }) CHECK(in(o, (std::string("\"") + n + "\"").c_str()));
    CHECK(GETR("/v1/list/no.such").status == 404);
    // T389 D11, S10: the host's own panels (host/app/panels.toml), with the values of its states
    CHECK(in(o, "\"panels\""));
    {
        const auto p = GETR("/v1/list/panels");
        CHECK(p.status == 200 && in(p, "\"title\":\"BOARD\"") && in(p, "\"title\":\"MEDIA\"") && in(p, "\"title\":\"NETWORK\"") && !in(p, "FLASH DRIVE"));
        CHECK(in(p, "{\"label\":\"Host\",\"value\":\""));
    }

    // S1: one writer: what a list has is, byte for byte, in the page's own address
    o = GETR("/v1/list/menu");
    CHECK(o.status == 200 && count(items(o), "\"id\":") == hostui_test_cfg_n() && in(o, ("\"auto\":\"" + id_of(0) + "\"").c_str()));
    CHECK(count(items(GETR("/v1/list/menu?from=2")), "\"id\":") == 1);
    o = GETR("/v1/list/media");
    CHECK(o.status == 200 && in(o, "SD"));
    o = GETR("/v1/list/files?path=/Usb0/many");
    CHECK(o.status == 200 && in(o, "m1.cor"));
    CHECK(GETR("/v1/list/files?path=/Usb0/nowhere").status == 404 && GETR("/v1/list/files").status == 400);
    {                                                                         // more than one page of 100: the walk by `next` gives every file once
        for (int i = 0; i < 130; i++) { char p[60]; snprintf(p, sizeof(p), "/Usb0/lots/f%03d.txt", i); put(p, 3, 1); }
        std::string all;
        int from = 0, calls = 0;
        do {
            o = GETR("/v1/list/files?path=/Usb0/lots&from=" + std::to_string(from));
            all += items(o) + ",";
            const size_t n = o.body.find("\"next\":");
            from = n == std::string::npos ? -1 : atoi(o.body.c_str() + n + 7);
        } while (from > 0 && ++calls < 20);
        CHECK(calls >= 1 && count(all, "f0") + count(all, "f1") == 130 && count(all, "f129.txt") == 1 && count(all, "f100.txt") == 1);
    }
    o = GETR("/v1/list/cores");
    CHECK(o.status == 200 && in(o, "\"state\":\""));
    o = GETR("/v1/list/registry");
    CHECK(o.status == 200 && count(items(o), "\"url\":") >= 1 && in(o, "\"official\":true"));
    o = GETR("/v1/list/netdrives");
    CHECK(o.status == 200);
    o = GETR("/v1/list/roms?entry=" + id_of(1));
    CHECK(o.status == 200 && in(o, "\"known\":") && GETR("/v1/list/roms?entry=zz").status == 404);
    put("/SD/cores/trx64/configs/Games.cfg", 40, 3);
    put("/SD/cores/trx64/configs/Work.cfg", 40, 4);
    fresh();
    o = GETR("/v1/list/configs?entry=" + id_of(0));
    printf("  configs %s\n", o.body.c_str());
    CHECK(o.status == 200 && in(o, "Games") && in(o, "Work") && GETR("/v1/list/configs").status == 404);
    snprintf(g_aps[0].name, sizeof(g_aps[0].name), "home \"net\"");
    g_aps[0].rssi = -50; g_aps[0].auth = 3; g_naps = 1;
    o = GETR("/v1/list/wifi");
    CHECK(o.status == 200 && in(o, "home \\\"net\\\"") && in(o, "\"rssi\":-50") && in(o, "WPA2 PSK"));
    g_naps = 0;
    o = GETR("/v1/list/settings");
    CHECK(o.status == 200 && in(o, "\"settings.boot\""));
}

static void operations(void)
{
    fresh();
    CHECK(OP("menu.default", entry(1)).status == 200 && hostui_test_cfg_def() == 1);
    CHECK(OP("menu.default", "entry=" + id_of(0)).status == 200 && hostui_test_cfg_def() == 0);         // a form
    const std::string p2 = hostui_test_cfg_path(2), gone = entry(2);
    CHECK(OP("menu.move", entry(2, ",\"to\":0")).status == 200 && p2 == hostui_test_cfg_path(0));
    CHECK(OP("menu.default", gone).status == 404);                                                      // the list has changed since it was read
    CHECK(OP("menu.move", entry(0, ",\"to\":99")).status == 400 && OP("menu.move", entry(0)).status == 400);

    // add: a job, named in the reply
    int n = hostui_test_cfg_n();
    Resp r = OP("menu.add", "{\"path\":\"/Usb0/many/m2.cor\"}");
    CHECK(r.status == 200 && in(r, "\"job\":\""));
    loop();
    CHECK(hostui_test_cfg_n() == n + 1 && OP("menu.add", "{\"path\":\"/Usb0/many/m2.cor\"}").status == 409);
    CHECK(OP("menu.add", "{\"path\":\"/Usb0/many/none.cor\"}").status == 404 && OP("menu.add", "{}").status == 400);

    // remove asks: no, then yes from outside, then yes at the board
    fresh();
    const std::string last = hostui_test_cfg_path(2);
    r = OP("menu.remove", entry(2));
    CHECK(r.status == 202 && in(r, "\"q\":\"") && hostui_test_cfg_n() == 3 && hostui_test_job_active());
    CHECK(in(GETR("/v1/state/question.open"), "Remove Core number 1"));
    CHECK(OP("menu.default", entry(1)).status == 503 && hostui_test_cfg_def() == 0);                     // 3.5: it says what is open
    CHECK(in(OP("settings.set", "{\"name\":\"settings.boot\",\"value\":\"menu\"}"), "A question is open: Remove"));
    CHECK(GETR("/v1/list/menu").status == 200);                                                          // reading is answered
    answer("no");
    loop();
    CHECK(!hostui_test_job_active() && hostui_test_cfg_n() == 3);
    CHECK(OP("menu.remove", entry(2)).status == 202);
    answer("yes");
    loop();
    CHECK(hostui_test_cfg_n() == 2);
    CHECK(OP("menu.remove", entry(1)).status == 202);
    kb_push(KEY_RETURN);                                     // typed ahead: a RETURN in the question's first second answers nothing
    loop(true);
    CHECK(hostui_test_cfg_n() == 2 && hostui_test_job_active());
    g_bench_ticks += 1000;
    loop(true);
    kb_push(KEY_RETURN);
    loop();
    CHECK(hostui_test_cfg_n() == 1 && !hostui_test_job_active() && !in(GETR("/v1/state/question.open"), "Remove"));

    // T389 W4: every value the list settings offers for a setting is one settings.set takes (the page's selects)
    fresh();
    const std::string set = items(GETR("/v1/list/settings"));
    for (size_t at = 0; (at = set.find("{\"id\":\"", at)) != std::string::npos;) {
        const std::string id = set.substr(at + 7, set.find('"', at + 7) - at - 7);
        const size_t next = set.find("{\"id\":\"", at + 7);
        const std::string row = set.substr(at, next == std::string::npos ? next : next - at);
        at += 7;
        size_t c = row.find("\"choices\":[");
        if (c == std::string::npos || row.find("\"enabled\":true") == std::string::npos) {
            continue;
        }
        const std::string all = row.substr(c + 11, row.find(']', c) - c - 11);
        for (size_t q = 0; (q = all.find('"', q)) != std::string::npos;) {
            const size_t e = all.find('"', q + 1);
            const std::string v = all.substr(q + 1, e - q - 1);
            q = e + 1;
            const Resp r2 = OP("settings.set", "{\"name\":\"" + id + "\",\"value\":\"" + v + "\"}");
            CHECK(r2.status == 200 || (printf("choice %s=%s\n", id.c_str(), v.c_str()), false));
        }
    }

    // T389 §6: the answer comes with the call, and does not count for the flash
    fresh();
    r = OP("menu.remove", entry(2, ",\"yes\":true"));
    CHECK(!in(r, "\"q\":\""));
    loop();
    CHECK(hostui_test_cfg_n() == 2 && !hostui_test_job_active());
    r = OP("flash.format", "{\"yes\":true}");
    CHECK(r.status == 202 && in(r, "\"q\":\""));
    answer("no");
    loop();

    // settings, the three without a set before among them
    fresh();
    CHECK(OP("settings.set", "{\"name\":\"settings.boot\",\"value\":\"menu\"}").status == 200 && in(GETR("/v1/state/menu.boot"), "menu"));
    CHECK(OP("settings.set", "{\"name\":\"settings.appslot\",\"value\":\"512\"}").status == 200);
    CHECK(OP("settings.set", "{\"name\":\"settings.appslot\",\"value\":\"13\"}").status == 409);
    CHECK(OP("settings.set", "{\"name\":\"settings.fhbackup\",\"value\":\"medium\"}").status == 200 && hc_fh_backup_medium());
    CHECK(OP("settings.set", "{\"name\":\"settings.fhbackup\",\"value\":\"ddr2\"}").status == 200 && !hc_fh_backup_medium());
    CHECK(OP("settings.set", "{\"name\":\"settings.showtest\",\"value\":\"on\"}").status == 200 && hc_reg_show_test());
    CHECK(OP("settings.set", "{\"name\":\"settings.showtest\",\"value\":\"off\"}").status == 200 && !hc_reg_show_test());
    CHECK(OP("settings.set", "{\"name\":\"settings.nothing\",\"value\":\"1\"}").status >= 400);

    r = OP("diag.bug_report");
    CHECK(r.status == 200 && in(r, "Bug report written"));

    // power cycle: asks, by its name and by the old address; a no switches nothing, a yes once
    g_esp_ok = true; g_esp_calls = 0;
    r = OP("board.power_cycle");
    CHECK(r.status == 202 && g_esp_calls == 0);
    answer("no");
    loop();
    CHECK(g_esp_calls == 0);
    r = send("POST /v1/powercycle HTTP/1.1\r\nHost: x\r\nContent-Length: 0\r\n\r\n");
    printf("  POST /v1/powercycle -> %d %s\n", r.status, r.body.c_str());
    CHECK(r.status == 202 && in(r, "\"q\":\"") && g_esp_calls == 0);
    answer("yes");
    loop();
    CHECK(g_esp_calls == 1);

    // ROMs of a folder: a job
    fresh();
    put("/Usb0/romdrop/kernal.bin", 8192, 5);
    r = OP("roms.import", "{\"path\":\"/Usb0/romdrop\"}");
    CHECK(r.status == 200 && in(r, "\"job\":\""));
    CHECK(in(OP("menu.default", entry(1)), "A job is running"));
    for (int i = 0; i < 5 && hostui_test_job_active(); i++) { loop(true); kb_push(KEY_ESCAPE); }
    loop();
    CHECK(!hostui_test_job_active());
    CHECK(OP("roms.import", "{\"path\":\"/Usb0/nofolder\"}").status == 404);

    // 3.5: a text field at the board is not typed over
    fresh();
    hostui_test_key(KEY_F8);
    {
        UicIntent in1;
        UicReply rr;
        memset(&in1, 0, sizeof(in1));
        memset(&rr, 0, sizeof(rr));
        in1.kind = UD_OP;
        snprintf(in1.item, sizeof(in1.item), "set.regadd");
        uic_submit(hostapi_service(), in1, &rr);
        hostui_test_api_pass();
        loop(true);
        const bool open = hostui_test_job_active();
        r = OP("menu.default", entry(1));
        CHECK(open && rr.r == UR_TAKEN && in(r, "A text field is open") && r.status == 503 && hostui_test_cfg_def() == 0);
        kb_push(KEY_ESCAPE);
        loop();
        CHECK(!hostui_test_job_active() && OP("menu.default", entry(1)).status == 200);
    }

    // start: runs after the reply
    fresh();
    CHECK(OP("menu.start", entry(1, ",\"config\":\"NoSuch\"")).status == 404);
    CHECK(OP("menu.start", "{\"entry\":\"zz\"}").status == 404);
    const int stage0 = g_stage_calls;
    r = OP("menu.start", entry(0, ",\"config\":\"Games\""));
    CHECK(r.status == 200 && in(r, "Starting TRX64 Ultimate (C64)"));
    hostui_test_api_pass();
    CHECK(g_stage_calls == stage0 + 1);                // the start ran as far as the bench has a board; how the config gets there is test_hostapi's (web.menu.start)
}

static void update(void)
{
    char main_root[400];
    snprintf(main_root, sizeof(main_root), "%s", g_root);
    snprintf(g_root, sizeof(g_root), "%.390s_txu", main_root);
    fresh(0);
    CHECK(OP("firmware.update", "{\"path\":\"/Usb0/upd/notes.txt\"}").status == 400 && OP("firmware.update", "{\"path\":\"/Usb0/upd/none.txu\"}").status == 404);
    CountFlash *fl = new CountFlash;
    hostui_test_flash = fl;
    Resp r = OP("firmware.update", "{\"path\":\"/Usb0/upd/both.txu\"}");
    CHECK(r.status == 200 && in(r, "\"job\":\""));
    const int w = hostui_test_up_writes();
    loop(true);
    CHECK(hostui_test_job_active());
    for (int i = 0; i < 5 && hostui_test_job_active(); i++) { kb_push(KEY_BREAK); loop(true); }
    CHECK(!hostui_test_job_active() && fl->writes == 0 && hostui_test_up_writes() == w);
    CHECK(in(GETR("/v1/ui/state"), "\"phase\":\"cancelled\""));          // RUN/STOP at the board: the job is cancelled, not failed
    hostui_test_flash = 0;
    snprintf(g_root, sizeof(g_root), "%s", main_root);
}

// S7: a slow medium: the list is late, the board's keys work meanwhile; a UI task in a long read: its lists say busy, the others answer
static void slow(void)
{
    fresh();
    g_page_hook = [] { g_page_hook = 0; hostui_test_board_key(KEY_F8); return 0; };
    const int view0 = hc_nav().view;
    const Resp r = GETR("/v1/list/files?path=/Usb0/many");
    CHECK(r.status == 200 && in(r, "m1.cor") && view0 == HVW_MENU && hc_nav().view == HVW_SET);
    hostui_test_api_stall(true);
    const Resp b = GETR("/v1/list/settings");
    CHECK(b.status == 503 && in(b, "busy"));
    CHECK(GETR("/v1/list/menu").status == 200 && GETR("/v1/state").status == 200 && GETR("/v1/ops").status == 200);
    hostui_test_api_stall(false);
    CHECK(GETR("/v1/list/settings").status == 200);
}

// ---- W2 ----------------------------------------------------------------------------------------------------------------------------------------------------
extern void hostui_test_api_loop(bool on);
extern bool hostui_test_job_pass(void);
extern lv_obj_t *hostui_test_dl_box(void);
static Resp INTENT(const std::string &body)
{
    const Resp r = send("POST /v1/ui/intent HTTP/1.1\r\nHost: x\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body);
    printf("  intent %s -> %d %s\n", body.c_str(), r.status, r.body.c_str());
    return r;
}
static std::string field(const Resp &r, const char *k)
{
    const std::string t = std::string("\"") + k + "\":\"";
    const size_t a = r.body.find(t);
    return a == std::string::npos ? "" : r.body.substr(a + t.size(), r.body.find('"', a + t.size()) - a - t.size());
}
// What the board's main loop does while a flow runs (job_pass), and nothing else
static void passes(int n)
{
    hostui_test_ui_task(true);
    while (n-- > 0 && hostui_test_job_pass()) { }
    hostui_test_ui_task(false);
}
static std::string qid(void)
{
    const Resp r = GETR("/v1/ui/state");
    const size_t a = r.body.find("\"dialog\":{\"q\":\"");
    return a == std::string::npos ? "" : r.body.substr(a + 15, r.body.find('"', a + 15) - a - 15);
}
static bool ANSWER(const char *key, const std::string &v) { return INTENT("{\"do\":\"answer\",\"q\":\"" + qid() + "\",\"" + key + "\":\"" + v + "\"}").status == 200; }
static std::string text_of(const char *p)
{
    std::string s;
    if (FILE *f = fopen((std::string(g_root) + p).c_str(), "rb")) {
        char b[4096];
        for (size_t n; (n = fread(b, 1, sizeof(b), f)) > 0;) s.append(b, n);
        fclose(f);
    }
    return s;
}
static bool there(const char *p) { struct stat st; return !stat((std::string(g_root) + p).c_str(), &st); }

class FourJob : public HcJob {
public:
    FourJob(const HcFlowEnv &e, int *g) : HcJob(e), got(g) { kind = HCJK_ASK; }
protected:
    bool run() override
    {
        HJ_BEGIN();
        state = HCJ_ASKING;
        hp_page(&pg, HCT_WARN, "Four answers?");
        hp_choice(&pg, "yes", "Yes", KEY_RETURN);
        hp_choice(&pg, "no", "No", 'n');
        hp_choice(&pg, "all", "Yes to all", 'a');
        hp_choice(&pg, "cancel", "Cancel", KEY_ESCAPE);
        hcf::draw(env, pg);
        HJ_WAIT_KEY(*got);
        return finish(true);
        HJ_END();
    }
private:
    int *got;
    HcPage pg;
};

static void questions(void)            // S3
{
    printf("-- S3 questions\n");
    fresh();
    put("/Usb0/w2/from/a.bin", 500, 1);
    put("/Usb0/w2/to/a.bin", 90, 2);
    const std::string a = text_of("/Usb0/w2/from/a.bin"), b = text_of("/Usb0/w2/to/a.bin");
    const std::string into = "{\"from\":\"/Usb0/w2/from/a.bin\",\"to\":\"/Usb0/w2/to\"}";
    Resp r = OP("files.copy", into);
    CHECK(r.status == 200 && !field(r, "job").empty());
    passes(20);
    r = GETR("/v1/ui/state");
    CHECK(in(r, "a.bin is there already. Write over it?") && in(r, "\"id\":\"yes\",\"label\":\"Write over it\"") && in(r, "\"kind\":\"choice\""));
    const std::string q = qid();
    CHECK(INTENT("{\"do\":\"answer\",\"q\":\"" + q + "\",\"choice\":\"maybe\"}").status >= 400 && hostui_test_job_active());
    CHECK(ANSWER("choice", "no"));                                                      // an HTTP call: no
    r = INTENT("{\"do\":\"answer\",\"q\":\"" + q + "\",\"choice\":\"yes\"}");
    CHECK(r.status != 200 && in(r, "gone"));
    passes(50);
    CHECK(!hostui_test_job_active() && text_of("/Usb0/w2/to/a.bin") == b);

    OP("files.copy", into);                                                             // the page's intent: yes
    passes(20);
    answer("yes");
    passes(50);
    CHECK(!hostui_test_job_active() && text_of("/Usb0/w2/to/a.bin") == a && text_of("/Usb0/w2/from/a.bin") == a);
    put("/Usb0/w2/to/a.bin", 90, 2);
    OP("files.copy", into);                                                             // the board's RETURN: yes; an answer that comes later is too late
    passes(20);
    const std::string q3 = qid();
    g_bench_ticks += 1000;                                                              // not in the question's first second
    kb_push(KEY_RETURN);
    passes(50);
    CHECK(!hostui_test_job_active() && text_of("/Usb0/w2/to/a.bin") == a && q3 != q);
    r = INTENT("{\"do\":\"answer\",\"q\":\"" + q3 + "\",\"choice\":\"no\"}");
    CHECK(r.status != 200 && in(r, "gone"));

    CHECK(OP("files.copy", "{\"from\":\"/Usb0/w2/from/a.bin\",\"to\":\"/Usb0/w2/to/b.bin\"}").status == 200);          // a full target path
    passes(50);
    CHECK(text_of("/Usb0/w2/to/b.bin") == a);
    CHECK(OP("files.move", "{\"from\":\"/Usb0/w2/to/b.bin\",\"to\":\"/SD\"}").status == 200);
    passes(50);
    CHECK(text_of("/SD/b.bin") == a && !there("/Usb0/w2/to/b.bin"));
    CHECK(OP("files.move", "{\"from\":\"/Usb0/w2/none\",\"to\":\"/SD\"}").status == 404 && OP("files.copy", "{\"from\":\"/SD/b.bin\",\"to\":\"/SD/b.bin\"}").status == 409);
    CHECK(OP("files.copy", "{\"from\":\"/SD/b.bin\",\"to\":\"/SD/nofolder/x\"}").status == 404 && OP("files.copy", "{\"from\":\"/SD/b.bin\"}").status == 400);

    // a question of four answers, as any job asks it
    int got = -1;
    hostui_test_ui_task(true);
    hc_ui_env().job(hc_ui_env().ctx, new FourJob(*hc_ui_env().fo->base, &got));
    hostui_test_ui_task(false);
    passes(5);
    CHECK(in(GETR("/v1/ui/state"), "\"id\":\"all\",\"label\":\"Yes to all\"") && ANSWER("choice", "all"));
    passes(20);
    CHECK(got == 'a' && !hostui_test_job_active());
}

static void wifi(void)                 // S3
{
    printf("-- S3 wifi.join\n");
    fresh();
    static const char KEY[] = "geheim-4711";
    g_ws.state = WN_LINK_DOWN;
    g_w_conn = 0;
    fflush(stdout);
    const int out = dup(1);
    const std::string logf = std::string(g_root) + "/wifi.log";
    CHECK(freopen(logf.c_str(), "wb", stdout) != 0);
    Resp r = OP("wifi.join", "{\"ssid\":\"home\"}");
    const Resp r2 = OP("menu.default", entry(1));
    passes(10);
    const Resp st = GETR("/v1/ui/state");
    const std::string body = "{\"do\":\"answer\",\"q\":\"" + qid() + "\",\"text\":\"" + KEY + "\"}";
    const Resp an = send("POST /v1/ui/intent HTTP/1.1\r\nHost: x\r\nContent-Length: " + std::to_string(body.size()) + "\r\n\r\n" + body);
    std::string seen = an.body;
    for (int i = 0; i < 12; i++) { passes(1); seen += GETR("/v1/ui/state").body; }
    passes(50);
    seen += GETR("/v1/ui/state").body;
    fflush(stdout);
    dup2(out, 1);
    close(out);
    const std::string log = text_of("/wifi.log");
    CHECK(r.status == 200 && !field(r, "job").empty() && r2.status == 503);
    CHECK(in(st, "\"kind\":\"text\"") && in(st, "\"hidden\":true") && in(st, "Password"));
    CHECK(an.status == 200 && !hostui_test_job_active() && g_w_conn == 1 && !strcmp(g_w_ssid, "home") && !strcmp(g_w_key, KEY) && g_w_auth == 3);
    const UicService *s = hostapi_service();
    CHECK(seen.find(KEY) == std::string::npos && log.find(KEY) == std::string::npos && log.size() > 100);
    CHECK(!memmem(s->ev, sizeof(s->ev), KEY, strlen(KEY)));
    CHECK(OP("wifi.join", "{\"ssid\":\"home\",\"key\":\"abcdefgh\"}").status == 503);          // the module joins still
    g_ws.busy = false;
    CHECK(in(OP("wifi.join", "{\"ssid\":\"home/up\",\"key\":\"abcdefgh\"}"), "Joining home/up"));
    passes(20);
    CHECK(g_w_conn == 2 && !strcmp(g_w_key, "abcdefgh"));
    g_ws.busy = false;
    g_ws.state = WN_NO_MODULE;
    CHECK(OP("wifi.join", "{\"ssid\":\"home\"}").status == 409);
}

static void asking(void)               // S4
{
    printf("-- S4 asking\n");
    fresh();
    g_rig_fh = 1;
    g_esp_ok = true;
    put("/Usb0/w2/del.bin", 50, 3);
    const struct { const char *op; std::string args; } A[] = {
        { "files.delete", "{\"path\":\"/Usb0/w2/del.bin\"}" }, { "menu.remove", entry(2) }, { "board.power_cycle", "" }, { "board.power_off", "" },
        { "flash.format", "" }, { "flash.free", "" }, { "flash.compact", "" }, { "flash.delete_copy", "" },
    };
    const int n = hostui_test_cfg_n(), esp = g_esp_calls, fmt = g_flashfmt_calls;
    for (const auto &x : A) {
        Resp r = OP(x.op, x.args);
        CHECK(r.status == 202 && !field(r, "q").empty());                              // it asks ...
        passes(3000);                                                                    // ... and no answer is no, after a minute
        CHECK(!hostui_test_job_active());
        OP(x.op, x.args);
        if (!hostui_test_job_active()) continue;                                         // (the control: nothing asks)
        answer("no");
        passes(50);
    }
    // the board's own check comes before the question: nothing to do or a damaged drive is the refusal, in its words
    g_rig_fh = 0;
    Resp fr = OP("flash.free"), co = OP("flash.compact");
    CHECK(fr.status == 409 && field(fr, "q").empty() && field(fr, "msg") == hc_fh_free_why(0));
    CHECK(co.status == 409 && field(co, "q").empty() && field(co, "msg") == hc_fh_compact_why(0));
    g_rig_fh = 1;
    g_rig_fh_torn = true;
    co = OP("flash.compact");
    CHECK(co.status == 409 && in(co, "amaged") && !hostui_test_job_active());
    g_rig_fh_torn = false;
    // a long name: the question is whole, its beginning is left out
    const std::string lng(180, 'n');
    put(("/Usb0/w2/" + lng + ".bin").c_str(), 5, 3);
    CHECK(OP("files.delete", "{\"path\":\"/Usb0/w2/" + lng + ".bin\"}").status == 202 && in(GETR("/v1/ui/state"), "nnn.bin?\""));
    answer("no");
    passes(50);
    CHECK(there("/Usb0/w2/del.bin") && hostui_test_cfg_n() == n && g_esp_calls == esp && g_flashfmt_calls == fmt && g_rig_fh_copy);
    CHECK(OP("files.delete", "{\"path\":\"/Usb0/w2/del.bin\"}").status == 202 && hostui_test_job_active() && hostapi_asking() && ANSWER("choice", "yes"));
    passes(50);
    CHECK(!there("/Usb0/w2/del.bin") && OP("files.delete", "{\"path\":\"/Usb0/w2/del.bin\"}").status == 404);
    Resp deep = OP("files.delete", "{\"path\":\"/Usb0/w2\"}");                               // T393: the walk has the whole name, as on the board: its path is too long, nothing is asked
    CHECK(deep.status == 409 && in(deep, "path too long") && there(("/Usb0/w2/" + lng + ".bin").c_str()));
    std::remove((std::string(g_root) + "/Usb0/w2/" + lng + ".bin").c_str());
    CHECK(OP("files.delete", "{\"path\":\"/Usb0/w2\"}").status == 202 && in(GETR("/v1/ui/state"), "Delete w2 and the "));      // T393 D9: a folder with its content, after its question
    answer("no");
    passes(50);
    {   // an intent that opened its question: r=asked with its q and no refusal beside it
        const Resp asked = INTENT("{\"do\":\"op\",\"item\":\"files.delete\",\"args\":{\"path\":\"/Usb0/w2\"}}");
        CHECK(field(asked, "r") == "asked" && !field(asked, "q").empty() && field(asked, "why").empty());
        answer("no");
        passes(50);
    }

    // format: the medium's name as a text, a wrong one asks again, then the last question
    const int f0 = g_fmt_calls;
    CHECK(OP("files.format", "{\"medium\":\"Usb0\"}").status == 200);
    passes(20);
    CHECK(in(GETR("/v1/ui/state"), "\"kind\":\"text\""));
    const std::string q1 = qid();
    CHECK(ANSWER("text", "Usb1"));
    passes(60);
    CHECK(qid() != "" && qid() != q1 && g_fmt_calls == f0);
    CHECK(ANSWER("text", "Usb0"));
    passes(60);
    CHECK(in(GETR("/v1/ui/state"), "Last question") && g_fmt_calls == f0);
    passes(3000);                                                                        // no answer: no
    CHECK(g_fmt_calls == f0);
    for (int i = 0; i < 4 && hostui_test_job_active(); i++) { kb_push(KEY_ESCAPE); passes(100); }
    CHECK(!hostui_test_job_active());
}

// The page after a write that failed waits for ever: "no" there leaves a flash that does not boot
static void repair(void)
{
    printf("-- S4 a write that failed is repaired after minutes\n");
    char main_root[400];
    snprintf(main_root, sizeof(main_root), "%s", g_root);
    static const char *const JOB[][3] = { { "_txu", "firmware.update", "/Usb0/upd/both.txu" }, { "_fwr", "firmware.restore", "/Usb0/fw/backup.cor" } };
    for (const auto &j : JOB) {
        snprintf(g_root, sizeof(g_root), "%.390s%s", main_root, j[0]);
        fresh(0);
        BadFlash *fl = new BadFlash;
        hostui_test_flash = fl;
        CHECK(OP(j[1], std::string("{\"path\":\"") + j[2] + "\"}").status == 200);
        for (int i = 0; i < 6 && !fl->writes && hostui_test_job_active(); i++) {
            passes(200);
            if (!fl->writes && !qid().empty()) ANSWER("choice", "yes");
        }
        passes(50);
        const std::string q = qid();
        CHECK(fl->writes > 0 && !q.empty() && in(GETR("/v1/ui/state"), "Write again"));
        passes(12000);                                                                   // four times what a question before the write waits (asking())
        CHECK(hostui_test_job_active() && qid() == q);
        fl->bad = false;
        const int w = fl->writes;
        CHECK(ANSWER("choice", "yes"));
        passes(200);
        CHECK(fl->writes > w + 100 && !in(GETR("/v1/ui/state"), "Write again"));
        for (int i = 0; i < 6 && hostui_test_job_active(); i++) { kb_push(KEY_ESCAPE); passes(200); }
        hostui_test_flash = 0;
    }
    snprintf(g_root, sizeof(g_root), "%s", main_root);
}

static Resp g_mid[3];
static std::string g_mid_job;
static bool g_mid_box;
// In the middle of a job, on the UI task: what a client gets now, then it cancels
static void middle(void)
{
    hostui_test_ui_task(false);
    hostui_test_api_loop(false);        // the job stands in its step: its page's pump answers, no pass of the loop
    g_mid[0] = GETR("/v1/ui/state");
    g_mid[1] = OP("menu.default", entry(1));
    g_mid[2] = INTENT("{\"do\":\"cancel\",\"job\":\"" + g_mid_job + "\"}");
    g_mid_box = hostui_test_dl_box() && lv_obj_is_visible(hostui_test_dl_box());
    hostui_test_api_loop(true);
    hostui_test_ui_task(true);
}
class CancelFlash : public CountFlash {
public:
    bool seen = false;
    bool write_page(int p, const void *b) { if (!seen) { seen = true; middle(); } return CountFlash::write_page(p, b); }
};

static void install(void)              // S5
{
    printf("-- S5 install\n");
    char main_root[400];
    snprintf(main_root, sizeof(main_root), "%s", g_root);
    snprintf(g_root, sizeof(g_root), "%.390s_dl", main_root);
    fresh("default=0\ncore=/SD/cores/trx64u.cor|TRX64 Ultimate (C64)||0\ncore=/SD/cores/vc20.cor|VC-20 (PAL)||0\n");
    CHECK(OP("cores.install", "{\"id\":\"nes@0\"}").status == 409);                       // not read yet
    {   // T391 S7: a host that is not newer than the one that runs is refused, with the same words as at the board; nothing is downloaded
        const std::string idx = std::string(g_root) + "_reg/github.com/trx64-mc/registry/releases/download/index/index-t50.json";
        std::string was, now;
        { FILE *f = fopen(idx.c_str(), "rb"); CHECK(f != 0); char buf[4096]; size_t n; while (f && (n = fread(buf, 1, sizeof(buf), f)) > 0) was.append(buf, n); if (f) fclose(f); }
        now = was;
        const size_t at = now.find("\"version\": \"0.3.5\"");                                   // the host entry is the first of the list; the rig's host is 0.3.4
        CHECK(at != std::string::npos);
        if (at != std::string::npos) now.replace(at, 18, "\"version\": \"0.3.4\"");
        { FILE *f = fopen(idx.c_str(), "wb"); if (f) { fwrite(now.data(), 1, now.size(), f); fclose(f); } }
        hostui_test_key(KEY_F5);
        hostui_test_key(KEY_F1);
        const std::string list = items(GETR("/v1/list/cores"));
        CHECK(list.find("\"kind\":\"host\",\"mark\":\"not newer\"") != std::string::npos);
        const Resp no = OP("cores.install", "{\"id\":\"host-multicore@0\"}");
        CHECK(no.status == 409 && in(no, "Not newer than the host that runs. D downloads it.") && !hostui_test_job_active() && !there("/SD/txu"));
        { FILE *f = fopen(idx.c_str(), "wb"); if (f) { fwrite(was.data(), 1, was.size(), f); fclose(f); } }
        fresh("default=0\ncore=/SD/cores/trx64u.cor|TRX64 Ultimate (C64)||0\ncore=/SD/cores/vc20.cor|VC-20 (PAL)||0\n");
    }
    hostui_test_key(KEY_F5);
    hostui_test_key(KEY_F1);
    const std::string all = items(GETR("/v1/list/cores"));
    std::string id;
    for (size_t p = 0; id.empty() && (p = all.find("{\"id\":\"", p)) != std::string::npos; p++) {
        const std::string row = all.substr(p, all.find('}', p) - p);
        const size_t z = row.find("\"size\":");
        if (row.find("\"kind\":\"core\",\"mark\":\"\"") != std::string::npos && atoi(row.c_str() + z + 7) > 1000000) id = row.substr(7, row.find('"', 7) - 7);
    }
    printf("  the large new core: %s\n", id.c_str());
    CHECK(!id.empty() && OP("cores.install", "{\"id\":\"none@0\"}").status == 404);
    const std::string file = "/SD/cores/" + id.substr(0, id.find('@')) + ".cor", arg = "{\"id\":\"" + id + "\"}";
    Resp r = OP("cores.install", arg);
    g_mid_job = field(r, "job");
    CHECK(r.status == 200 && !g_mid_job.empty());
    static int nth;
    nth = 0;
    g_rig_chunk = [] { if (++nth == 20) middle(); };
    passes(200);
    g_rig_chunk = 0;
    CHECK(nth >= 20 && nth < 30 && in(g_mid[0], "Receiving from") && in(g_mid[0], "\"kind\":\"progress\"") && g_mid_box && g_mid[1].status == 503 && g_mid[2].status == 200);
    const int left = system(("find '" + std::string(g_root) + "' -name '*.part*' | grep . > /dev/null").c_str());
    r = GETR("/v1/ui/state");
    CHECK(!hostui_test_job_active() && !there(file.c_str()) && left != 0 && in(r, "cancelled"));
    const int n = hostui_test_cfg_n();
    OP("cores.install", arg);
    passes(200);
    CHECK(there(file.c_str()) && hostui_test_cfg_n() == n + 1);

    // no medium holds cores: the medium is asked, with a choice for each
    rename((std::string(g_root) + "/SD/cores").c_str(), (std::string(g_root) + "/SD/away").c_str());
    fresh("default=0\n");
    hostui_test_key(KEY_F5);
    hostui_test_key(KEY_F1);
    OP("cores.install", arg);
    passes(200);
    r = GETR("/v1/ui/state");
    printf("  home: %s\n", r.body.substr(r.body.find("\"dialog\"")).c_str());
    static std::string during;                                                 // the answered question is gone while the file comes: asked again it would answer "no" after 60 s and end the download
    static int chunk;
    during.clear(); chunk = 0;
    g_rig_chunk = [] { if (++chunk == 20) during = GETR("/v1/ui/state").body; };
    CHECK(in(r, "Where do the cores go?") && in(r, "\"id\":\"Usb0\"") && ANSWER("choice", "Usb0"));
    passes(200);
    g_rig_chunk = 0;
    CHECK(during.find("Receiving from") != std::string::npos && during.find("Where do the cores go?") == std::string::npos);
    CHECK(!hostui_test_job_active() && there(("/Usb0" + file.substr(3)).c_str()));

    // F5's own questions, raised at the board
    hostui_test_key(KEY_F5);
    for (int i = 0; i < 40 && qid().empty(); i++) { hostui_test_key(KEY_DELETE); hostui_test_api_pass(); if (qid().empty()) hostui_test_key(KEY_DOWN); }
    CHECK(in(GETR("/v1/ui/state"), "Remove ") && ANSWER("choice", "no"));
    hostui_test_api_pass();
    CHECK(qid().empty() && there(("/Usb0" + file.substr(3)).c_str()));

    // while the flash is written a cancel is refused, with the reason
    snprintf(g_root, sizeof(g_root), "%.390s_txu", main_root);
    fresh(0);
    CancelFlash *fl = new CancelFlash;
    hostui_test_flash = fl;
    g_mid[2] = Resp();
    r = OP("firmware.update", "{\"path\":\"/Usb0/upd/both.txu\"}");
    g_mid_job = field(r, "job");
    for (int i = 0; i < 4 && !fl->writes && hostui_test_job_active(); i++) {
        passes(200);
        if (!qid().empty()) ANSWER("choice", "yes");
    }
    passes(200);
    CHECK(fl->writes > 0 && g_mid[2].status == 409 && in(g_mid[2], "cannot be stopped") && g_mid[1].status == 503);
    for (int i = 0; i < 5 && hostui_test_job_active(); i++) { kb_push(KEY_ESCAPE); passes(200); }
    CHECK(!hostui_test_job_active());
    hostui_test_flash = 0;
    snprintf(g_root, sizeof(g_root), "%s", main_root);
}

static void beside(void)               // S9, and the main loop while a job runs
{
    printf("-- S9 beside the board\n");
    fresh();
    put("/Usb0/w2/big.bin", 700, 4);
    Resp r = OP("files.copy", "{\"from\":\"/Usb0/w2/big.bin\",\"to\":\"/SD/big.bin\"}");
    g_mid_job = field(r, "job");
    g_kb_hook = [] { if (hostui_test_job_state() == 2) { g_kb_hook = 0; middle(); g_bench_ticks += 60; } };
    passes(50);
    g_kb_hook = 0;
    CHECK(in(g_mid[0], "\"kind\":\"progress\"") && in(g_mid[0], "Copying big.bin") && in(g_mid[0], "\"bar\":") && g_mid_box && in(g_mid[1], "A job is running") && g_mid[2].status == 200);
    CHECK(!hostui_test_job_active());

    // the requests wait for the main loop's own passes, which step the job: a question is up
    put("/SD/big.bin", 90, 5);
    r = OP("files.copy", "{\"from\":\"/Usb0/w2/big.bin\",\"to\":\"/SD/big.bin\"}");
    g_mid_job = field(r, "job");
    passes(20);
    CHECK(GETR("/v1/list/settings").status == 200 && GETR("/v1/list/menu").status == 200 && in(GETR("/v1/state/question.open"), "Write over it"));
    r = OP("menu.default", entry(1));
    CHECK(r.status == 503 && in(r, "A question is open") && hostui_test_cfg_def() == 0);
    CHECK(INTENT("{\"do\":\"cancel\",\"job\":\"" + g_mid_job + "\"}").status == 200);
    passes(50);
    CHECK(!hostui_test_job_active() && text_of("/SD/big.bin").size() == 90);
    OP("files.copy", "{\"from\":\"/Usb0/w2/big.bin\",\"to\":\"/SD/big.bin\"}");
    passes(20);
    CHECK(ANSWER("choice", "yes"));
    passes(50);
    CHECK(text_of("/SD/big.bin").size() == 700);

    // a name is typed at the board
    hostui_test_ui_task(true);
    hc_ui_env().flow(hc_ui_env().ctx, HUF_RENAME, "", 0);
    hostui_test_ui_task(false);
    passes(5);
    kb_push(KEY_CLEAR); kb_push('A'); kb_push('b'); kb_push('c');
    passes(20);
    CHECK(GETR("/v1/list/settings").status == 200 && GETR("/v1/list/files?path=/Usb0/w2").status == 200);
    r = OP("menu.default", entry(1));
    CHECK(r.status == 503 && in(r, "A text field is open") && in(GETR("/v1/ui/state"), "\"typed\":\"Abc"));
    kb_push(KEY_ESCAPE);
    passes(20);
    CHECK(!hostui_test_job_active());

    // the picture's question and a page of the setup say what they wait for
    fresh();
    hostui_test_ui_task(true);
    hc_wiz_open(1);
    hostui_test_ui_task(false);
    hostui_test_api_pass();
    r = GETR("/v1/ui/state");
    CHECK(in(r, "\"label\":\"End the setup\"") && ANSWER("choice", "no"));
    hostui_test_api_pass();
    CHECK(!hc_wiz_is_open());
}

// W3: the functions that had no call. What a medium holds is compared; what needs a module, a registry or a firmware the rig has not got answers with its reason.
static void w3(void)
{
    fresh();
    for (const char *n : { "menu.rename", "menu.check", "menu.check_all", "config.default", "config.rename", "config.delete", "config.create", "config.get", "config.set", "config.take",
                           "settings.pick_medium", "files.info", "files.rename", "files.mkdir", "files.set_home", "files.start", "app.open", "app.close", "firmware.convert", "folder.use", "folder.move", "cores.download",
                           "cores.remove", "cores.previous", "cores.update_all", "cores.read", "registry.add", "registry.remove", "netdrive.add", "netdrive.set", "netdrive.remove", "netdrive.test", "roms.clean",
                           "access.pin", "access.key_new", "roms.drop", "roms.folder", "esp.inspect", "setup.start", "picture.test", "wifi.scan", "wifi.last", "wifi.disconnect", "wifi.forget" }) {
        const OpDesc *d = svc_desc(n);
        CHECK(ops_of(hostops_ctx())->find_op(n) && d && d->title[0] && d->help[0] && d->word[0]);
    }
    OP("menu.rename", entry(1, ",\"name\":\"My VC-20\""));             // 409 here: the rig keeps no boot menu file to read back
    CHECK(in(GETR("/v1/list/menu"), "My VC-20"));
    CHECK(OP("files.mkdir", "{\"name\":\"/SD/w3dir\"}").status == 200 && there("/SD/w3dir"));
    put("/SD/w3dir/a.bin", 100, 1);
    CHECK(OP("files.info", "{\"path\":\"/SD/w3dir/a.bin\"}").status == 200);
    CHECK(OP("files.rename", "{\"path\":\"/SD/w3dir/a.bin\",\"name\":\"b.bin\"}").status == 200 && there("/SD/w3dir/b.bin") && !there("/SD/w3dir/a.bin"));
    CHECK(OP("files.rename", "{\"path\":\"/SD/w3dir/a.bin\",\"name\":\"c.bin\"}").status == 404);
    CHECK(OP("menu.start", entry(0, ",\"config\":\"x\",\"mode\":\"safe\"")).status == 400 && OP("menu.start", entry(0, ",\"mode\":\"odd\"")).status == 400);
    CHECK(OP("files.start", "{\"path\":\"/SD/w3dir/b.bin\"}").status == 409);
    CHECK(OP("firmware.convert", "{\"path\":\"/SD/w3dir/b.bin\"}").status == 400);
    CHECK(GETR("/v1/list/flash").status == 200 && GETR("/v1/list/configs?entry=" + id_of(0)).status == 200);
    printf("  config list: %s\n", GETR("/v1/list/config?entry=" + id_of(1)).body.substr(0, 200).c_str());
    CHECK(OP("access.pin", "{\"pin\":\"12\"}").status == 400);
    CHECK(OP("registry.remove", "{\"name\":\"nobody/here\"}").status == 404 && OP("netdrive.test", "{\"name\":\"none\"}").status == 404);
    const Resp c = OP("menu.check", entry(1));                          // a job after the reply
    CHECK(c.status == 200 && in(c, "\"job\":"));
    loop();
    CHECK(!hostui_test_job_active());
    HcUiResult ur;                                                      // the board: the auto entry by its key in F7
    hc_ui_go(HCV_EDIT);
    hc_nav_set_sel(1);
    const int def0 = hostui_test_cfg_def();
    hc_ui_input(HC_ACT_KEY(HCA_ENTRY_DEFAULT), &ur);
    CHECK(def0 == 0 && hostui_test_cfg_def() == 1);
    CHECK(OP("picture.test").status == 200 && hc_nav().view == HCV_COLORS);
}

extern void (*hostui_cv_hook)(int phase, uint64_t done, uint64_t total);
// ---- W3: what each operation does, and S2: the same action by key and by call ----------------------------------------------------------------------------------
static void KEY(int k) { hostui_test_ui_task(true); hostui_test_key(k); hostui_test_ui_task(false); passes(100); }
static void type_in(const char *t) { kb_push(KEY_CLEAR); for (; *t; t++) kb_push(*t); kb_push(KEY_RETURN); passes(100); }
// Every file below a folder with its bytes
static void walk(const std::string &dir, std::string *out)
{
    DIR *d = opendir((std::string(g_root) + dir).c_str());
    if (!d) return;
    std::vector<std::string> names;
    while (struct dirent *e = readdir(d)) if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) names.push_back(e->d_name);
    closedir(d);
    std::sort(names.begin(), names.end());
    for (const std::string &n : names) {
        struct stat st;
        const std::string q = dir + "/" + n;
        if (stat((std::string(g_root) + q).c_str(), &st)) continue;
        if (S_ISDIR(st.st_mode)) { *out += q + "/\n"; walk(q, out); }
        else *out += q + " " + std::to_string(st.st_size) + " " + (st.st_size < 4000000 ? std::to_string(std::hash<std::string>()(text_of(q.c_str()))) : "") + "\n";
    }
}
static std::string menu_text(void)
{
    std::string t = "auto " + std::to_string(hc_cfg().def) + " boot " + std::to_string(hc_cfg().boot) + "\n";
    for (int i = 0; i < hc_cfg().n; i++) t += std::string(hc_cfg().e[i].path) + "|" + hc_cfg().e[i].name + "|" + hc_cfg().e[i].defcfg + "\n";
    return t;
}
static std::string g_at;                         // the folders of the case
static std::string state_now(void) { std::string t = menu_text(); size_t a = 0; while (a < g_at.size()) { const size_t e = g_at.find(' ', a); walk(g_at.substr(a, e == std::string::npos ? e : e - a), &t); if (e == std::string::npos) break; a = e + 1; } return t; }
static void same(const char *what, const char *dirs, void (*before)(void), void (*key)(void), void (*call)(void))
{
    g_at = dirs;
    std::string at[2];
    bool moved = true;
    for (int w = 0; w < 2; w++) {
        before();
        hc_ui_go(HCV_MENU);
        g_bench_ticks += 400;                                        // after a flow the board's keys rest for 0.8 s
        const std::string b = state_now();
        (w ? call : key)();
        passes(200);
        kbn = 0;
        loop();                                                      // menu.add runs in the service's pass
        if (hc_cfgov_is_open()) KEY(KEY_ESCAPE);
        CHECK(!hostui_test_job_active());
        at[w] = state_now();
        moved = moved && at[w] != b;
    }
    const bool ok = moved && at[0] == at[1];
    printf("S2 %-28s %s\n", what, ok ? "key and call: the same" : "DIFFERENT");
    if (!ok) printf("-- key\n%s-- call\n%s", at[0].c_str(), at[1].c_str());
    CHECK(ok);
}
static void sh(std::string c) { for (size_t p; (p = c.find("%s")) != std::string::npos;) c.replace(p, 2, g_root); if (system(c.c_str())) { } }
static void rmtree(const char *p) { const std::string c = "rm -rf '" + std::string(g_root) + p + "'"; if (system(c.c_str())) { } }
static void go_to(const char *dir) { hc_browse_set_path(dir); hc_browse_load(); }
static void at_file(const char *dir, const char *name)
{
    KEY(KEY_F3);
    go_to(dir);
    bool found = false;
    for (int i = 0; i < hc_nav().bn && !found; i++) if (!strcmp(hc_nav().bl[i].name, name)) { hc_nav_set_bsel(i); found = true; }
    CHECK(found || (printf("  %s is not in %s\n", name, dir), false));
}
static void before_files(void)
{
    rmtree("/Usb0/s2");
    put("/Usb0/s2/from/a.bin", 500, 1);
    put("/Usb0/s2/to/z.bin", 9, 2);
    fresh();
}
static void before_cfg(void)
{
    rmtree("/SD/cores/trx64");
    put("/SD/cores/trx64/configs/Games.cfg", 40, 3);
    put("/SD/cores/trx64/configs/Work.cfg", 40, 4);
    fresh();
}
static void at_config(const char *name)
{
    KEY(KEY_RIGHT);
    CHECK(hc_cfgov_is_open());
    for (int i = 0; i < 8 && strcmp(hc_cfgov_cur_name(), name); i++) KEY(KEY_DOWN);
    CHECK(!strcmp(hc_cfgov_cur_name(), name));
}
static void at_entry(int i) { KEY(KEY_F7); hc_nav_set_sel(i); }

static const char DLCFG[] = "default=0\ncore=/SD/cores/trx64u.cor|TRX64 Ultimate (C64)||0\ncore=/SD/cores/vc20.cor|VC-20 (PAL)||0\n";
static const char AMIGA[] = "{\"id\":\"amiga1200@0\"}";
static void dl_tree(void) { sh("rm -rf '%s_dl'; cp -a '%s_dl0' '%s_dl'"); }
static void f5_read(void)
{
    OP("cores.read");
    for (int i = 0; i < 60 && (hc_dl_reading() || i < 3); i++) { hostui_test_api_pass(); passes(3); }
}
static void at_core(const char *id)
{
    KEY(KEY_F5);
    const std::string l = items(GETR("/v1/list/cores"));
    const size_t p = l.find(std::string("{\"id\":\"") + id);
    CHECK(p != std::string::npos);
    const int at = count(l.substr(0, p), "{\"id\":");
    for (int i = 0; i < 40; i++) KEY(KEY_UP);
    for (int i = 0; i < at; i++) KEY(KEY_DOWN);
}
static void say_yes(void)              // the flow's questions, by the first choice
{
    for (int i = 0; i < 6; i++) { passes(200); if (qid().empty()) break; ANSWER("choice", "yes"); }
    for (int i = 0; i < 6 && hostui_test_job_active(); i++) { g_bench_ticks += 400; kb_push(KEY_RETURN); passes(200); }
}
static std::string val_of(const char *name)      // a setting's value as settings.set takes it
{
    const std::string l = items(GETR("/v1/list/settings"));
    const size_t p = l.find(std::string("\"") + name + "\"");
    if (p == std::string::npos) return "?";
    const std::string row = l.substr(p, l.find("}", p) - p);
    const size_t v = row.find("\"value\":\"");
    if (v != std::string::npos) {                // the row shows "on, port 21", "512 clusters (2048 KiB)" and the medium's name
        const std::string t = row.substr(v + 9, row.find_first_of("\",(", v + 9) - v - 9);
        return !strcmp(name, "settings.fhbackup") && t != "DDR2" ? "medium" : !strcmp(name, "settings.appslot") ? t.substr(0, t.find(' ')) : t;
    }
    printf("  row %s\n", row.c_str());
    return "?";
}
extern int hostui_test_fm_page(char *out, int max);
static std::string page_now(void) { static char t[2048]; hostui_test_fm_page(t, sizeof(t)); return t; }
static void drop_job(void) { for (int i = 0; i < 6 && hostui_test_job_active(); i++) { kb_push(KEY_ESCAPE); passes(200); } kbn = 0; }

static void by_key_and_call(void)
{
    printf("-- S2 key and call\n");
    static const char *const M = "/SD/cores/trx64";
    same("config: auto (A)", M, before_cfg, [] { at_config("Games"); KEY('a'); }, [] { CHECK(OP("config.default", entry(0, ",\"config\":\"Games\"")).status == 200); });
    same("config: delete (DEL)", M, before_cfg, [] { at_config("Work"); KEY(KEY_DELETE); KEY(KEY_DELETE); },
         [] { CHECK(OP("config.delete", entry(0, ",\"config\":\"Work\"")).status == 202); passes(5); ANSWER("choice", "yes"); });
    same("config: rename (R)", M, before_cfg, [] { at_config("Work"); hostui_test_ui_task(true); hostui_test_key('r'); hostui_test_ui_task(false); passes(5); type_in("Office"); },
         [] { CHECK(OP("config.rename", entry(0, ",\"config\":\"Work\",\"name\":\"Office\"")).status == 200); });
    static const char *const F = "/Usb0/s2";
    same("F3: copy (C)", F, before_files, [] { at_file("/Usb0/s2/from", "a.bin"); KEY('c'); go_to("/Usb0/s2/to"); KEY(KEY_RETURN); },
         [] { CHECK(OP("files.copy", "{\"from\":\"/Usb0/s2/from/a.bin\",\"to\":\"/Usb0/s2/to\"}").status == 200); });
    same("F3: move (M)", F, before_files, [] { at_file("/Usb0/s2/from", "a.bin"); KEY('m'); go_to("/Usb0/s2/to"); KEY(KEY_RETURN); },
         [] { CHECK(OP("files.move", "{\"from\":\"/Usb0/s2/from/a.bin\",\"to\":\"/Usb0/s2/to\"}").status == 200); });
    same("F3: delete (DEL)", F, before_files, [] { at_file("/Usb0/s2/from", "a.bin"); KEY(KEY_DELETE); KEY(KEY_DELETE); },
         [] { CHECK(OP("files.delete", "{\"path\":\"/Usb0/s2/from/a.bin\"}").status == 202); passes(5); ANSWER("choice", "yes"); });
    same("F3: rename (E)", F, before_files, [] { at_file("/Usb0/s2/from", "a.bin"); KEY('e'); type_in("b.bin"); CHECK(!strcmp(hc_nav().bl[hc_nav().bsel].name, "b.bin")); },     // T389 D9
         [] { CHECK(OP("files.rename", "{\"path\":\"/Usb0/s2/from/a.bin\",\"name\":\"b.bin\"}").status == 200); });
    same("F3: new folder (N)", F, before_files, [] { at_file("/Usb0/s2/from", "a.bin"); KEY('n'); type_in("work"); CHECK(!strcmp(hc_nav().bl[hc_nav().bsel].name, "work")); },
         [] { CHECK(OP("files.mkdir", "{\"name\":\"/Usb0/s2/from/work\"}").status == 200); });
    same("F3: add (A)", "", before_files, [] { at_file("/Usb0/many", "m2.cor"); KEY('a'); }, [] { CHECK(OP("menu.add", "{\"path\":\"/Usb0/many/m2.cor\"}").status == 200); });
    same("F7: auto (A)", "", before_files, [] { at_entry(1); KEY('a'); }, [] { CHECK(OP("menu.default", entry(1)).status == 200); });
    same("F7: up (+)", "", before_files, [] { at_entry(2); KEY('+'); }, [] { CHECK(OP("menu.move", entry(2, ",\"to\":1")).status == 200); });
    same("F7: down (-)", "", before_files, [] { at_entry(0); KEY('-'); }, [] { CHECK(OP("menu.move", entry(0, ",\"to\":1")).status == 200); });
    same("F7: rename (C)", "", before_files, [] { at_entry(1); hostui_test_ui_task(true); hostui_test_key('c'); hostui_test_ui_task(false); passes(5); type_in("Vic"); },
         [] { OP("menu.rename", entry(1, ",\"name\":\"Vic\"")); });
    same("F7: remove (DEL)", "", before_files, [] { at_entry(2); KEY(KEY_DELETE); KEY(KEY_DELETE); }, [] { CHECK(OP("menu.remove", entry(2)).status == 202); passes(5); ANSWER("choice", "yes"); });

    // P on a .txp, and menu.add for the same file
    char main_root[400];
    snprintf(main_root, sizeof(main_root), "%s", g_root);
    snprintf(g_root, sizeof(g_root), "%.390s_txp", main_root);
    static std::string pdir;
    pdir = std::string("/SD") + (strrchr(HC_TXP_DIR, '/') ? strrchr(HC_TXP_DIR, '/') : "/patches");
    printf("  patches: %s\n", HC_TXP_DIR);
    static const char *const T = "Prkl_1.3.2s1p01.txp";
    same("F3: register (P)", HC_TXP_DIR, [] { rmtree(HC_TXP_DIR); fresh(); }, [] { at_file("/Usb0/inbox", T); KEY('p'); },
         [] { CHECK(OP("menu.add", std::string("{\"path\":\"/Usb0/inbox/") + T + "\"}").status == 200); });
    CHECK(there((std::string(HC_TXP_DIR) + "/" + T).c_str()));
    // F5: D, RETURN and DEL, and the three calls
    snprintf(g_root, sizeof(g_root), "%s", main_root);
    dl_tree();
    snprintf(g_root, sizeof(g_root), "%.390s_dl", main_root);
    static const char *const C = "/SD/cores /Usb0/cores";
    static void (*const none)(void) = [] { rmtree("/SD/cores/amiga1200.cor"); rmtree("/Usb0/cores/amiga1200.cor"); rmtree("/SD/cores/amiga1200.cor.old"); rmtree("/Usb0/cores/amiga1200.cor.old"); fresh(DLCFG); f5_read(); };
    static void (*const have)(void) = [] { none(); OP("cores.install", AMIGA); passes(300); };
    same("F5: download (D)", C, none, [] { at_core("amiga1200@0"); KEY('d'); passes(300); }, [] { CHECK(OP("cores.download", AMIGA).status == 200); passes(300); });
    same("F5: install (RETURN)", C, none, [] { at_core("amiga1200@0"); KEY(KEY_RETURN); passes(300); }, [] { CHECK(OP("cores.install", AMIGA).status == 200); passes(300); });
    same("F5: remove (DEL)", C, have, [] { at_core("amiga1200@0"); KEY(KEY_DELETE); KEY(KEY_RETURN); passes(300); },
         [] { CHECK(OP("cores.remove", AMIGA).status == 202); passes(5); ANSWER("choice", "yes"); });
    // T412 S5: B and its question, and the call; the list names both versions, DEL's question the version before
    static void (*const two)(void) = [] { have(); sh("f=$(ls '%s/SD/cores/amiga1200.cor' '%s/Usb0/cores/amiga1200.cor' 2>/dev/null | head -1); cp -a '%s/SD/cores/vc20.cor' \"$f.old\""); f5_read(); passes(300); };
    same("F5: version before (B)", C, two, [] { at_core("amiga1200@0"); KEY('b'); KEY(KEY_RETURN); passes(300); },
         [] { CHECK(OP("cores.previous", AMIGA).status == 202); passes(5); ANSWER("choice", "yes"); });
    two();
    {
        const auto row = [] { const std::string l = items(GETR("/v1/list/cores")); const size_t p = l.find("{\"id\":\"amiga1200@0"); return l.substr(p, l.find('}', p) - p); };
        const auto val = [](const std::string &r, const char *k) { const size_t p = r.find(std::string("\"") + k + "\":\"") + strlen(k) + 4; return r.substr(p, r.find('"', p) - p); };
        const std::string was = row(), now = val(was, "installed"), before = val(was, "before");
        printf("  before the change: %s\n", was.c_str());
        CHECK(!before.empty() && before != now && val(was, "skipped").empty());
        at_core("amiga1200@0");
        KEY(KEY_DELETE);
        CHECK(in(GETR("/v1/ui/state"), (" and its version before (" + before + ")").c_str()));
        KEY(KEY_ESCAPE);
        KEY('b');
        CHECK(in(GETR("/v1/ui/state"), ("from " + now + " to " + before).c_str()));
        KEY(KEY_ESCAPE);                                              // no: nothing has changed
        CHECK(row() == was);
        CHECK(OP("cores.previous", AMIGA).status == 202);
        passes(5);
        CHECK(ANSWER("choice", "yes"));
        passes(300);
        printf("  after it: %s\n", row().c_str());
        CHECK(val(row(), "installed") == before && val(row(), "before") == now);
        OP("cores.remove", AMIGA);
        passes(5);
        CHECK(ANSWER("choice", "yes"));
        passes(300);
        std::string t;
        walk("/SD/cores", &t);
        walk("/Usb0/cores", &t);
        CHECK(t.find("amiga1200.cor") == std::string::npos);
        have();
        CHECK(OP("cores.previous", AMIGA).status != 202);             // S4: there is none
    }
    sh("cp -a '%s/SD/cores' '%s_kept'");
    same("F5: update all (U)", C, [] { sh("rm -rf '%s/SD/cores'; cp -a '%s_kept' '%s/SD/cores'"); none(); }, [] { KEY(KEY_F5); KEY('u'); KEY(KEY_RETURN); passes(600); },
         [] { CHECK(OP("cores.update_all").status == 202); passes(5); ANSWER("choice", "yes"); passes(600); });

    // P on a firmware file
    snprintf(g_root, sizeof(g_root), "%.390s_cv", main_root);
    same("F3: convert (P)", "/Usb0 /SD", [] { rmtree("/SD/cores"); rmtree("/Usb0/cores"); fresh(); }, [] { at_file("/Usb0/fw", "vendor.ue2"); hostui_test_ui_task(true); hostui_test_key('p'); hostui_test_ui_task(false); say_yes(); },
         [] { CHECK(OP("firmware.convert", "{\"path\":\"/Usb0/fw/vendor.ue2\"}").status == 200); say_yes(); });

    // the settings of a stock firmware for another one
    snprintf(g_root, sizeof(g_root), "%.390s_t304", main_root);
    static const char *const TC = "default=0\ncore=/Usb0/fw/c64u-1.1.0.cor|Commodore 1.1.0||0\ncore=/Usb0/fw/c64u-1.2.1.ue2|C64 Ultimate 1.2.1||0\n";
    fresh(TC);
    static std::string took;                                         // the store of a stock firmware's settings is the board's (coresettings, units of its own)
    static const HcTakeIo io = { [](char *o, int) { o[0] = 0; }, [](const char *, const char *p) { return strstr(p, "1.1.0") != 0; },
                                 [](const char *a, const char *b, const char **) { took = std::string(a) + " > " + b; return true; } };
    hc_cfgov_take_io(&io);
    CHECK(OP("config.take", entry(1, ",\"from\":\"" + id_of(1) + "\"")).status == 409);
    CHECK(OP("config.take", entry(1, ",\"from\":\"" + id_of(0) + "\"")).status == 202 && took.empty());
    passes(5);
    CHECK(ANSWER("choice", "yes"));
    passes(50);
    CHECK(took == "/Usb0/fw/c64u-1.1.0.cor > /Usb0/fw/c64u-1.2.1.ue2");
    hc_cfgov_take_io(0);
    snprintf(g_root, sizeof(g_root), "%s", main_root);

    // F8: a row steps its value, the call names it
    for (const char *k : { "settings.boot", "settings.coreapp", "settings.corecheck", "settings.joymenu", "settings.led1", "settings.av", "settings.avcol", "settings.syncpause", "settings.confirmtime", "settings.ftp", "settings.ntp", "settings.appslot", "settings.fhbackup", "settings.showtest" }) {
        fresh();
        KEY(KEY_F8);
        const int kind = hc_set_kind_of(k);
        const std::string was = val_of(k);
        hc_nav_set_tab(hc_set_tab_of(kind));
        int kinds[64], at = -1;
        const int nk = hc_set_kinds(kinds);
        for (int i = 0; i < nk; i++) if (kinds[i] == kind) at = i;
        hc_nav_set_ssel(at);
        KEY(KEY_RIGHT);
        const std::string now = val_of(k), note = hc_nav().note;
        const Resp back = OP("settings.set", std::string("{\"name\":\"") + k + "\",\"value\":\"" + was + "\"}");
        const bool there_again = val_of(k) == was;
        const Resp again = OP("settings.set", std::string("{\"name\":\"") + k + "\",\"value\":\"" + now + "\"}");
        const bool ok = at >= 0 && now != was && back.status == 200 && there_again && again.status == 200 && val_of(k) == now && field(again, "msg") == note;
        printf("S2 F8: %-21s %s (%s, %s: %s)\n", k, ok ? "key and call: the same" : "DIFFERENT", was.c_str(), now.c_str(), note.c_str());
        CHECK(ok);
        OP("settings.set", std::string("{\"name\":\"") + k + "\",\"value\":\"" + was + "\"}");
    }

    // T415 S4, S5: Core program by every word that means the medium (the one of 0.4.0 too) and by "flash"
    for (const char *v : { "medium", "sd", "SD card", "Core medium" }) {
        CHECK(OP("settings.set", "{\"name\":\"settings.coreapp\",\"value\":\"flash\"}").status == 200 && val_of("settings.coreapp") == "Flash");
        CHECK(OP("settings.set", std::string("{\"name\":\"settings.coreapp\",\"value\":\"") + v + "\"}").status == 200 && val_of("settings.coreapp") == "Core medium");
    }

    // the MultiCore folder: H in F3 and folder.use ask the same; the move itself needs the board's media (hostsetup.cc is a stub here)
    fresh();
    put("/Usb0/s2/mc/x.txt", 5, 1);
    std::string pg[2];
    at_file("/Usb0/s2", "mc");
    KEY('h');
    pg[0] = page_now();
    drop_job();
    printf("  %s\n", OP("folder.use", "{\"path\":\"/Usb0/s2/mc\"}").body.c_str());
    passes(20);
    pg[1] = page_now();
    drop_job();
    printf("S2 F3: MultiCore folder (H)   %s\n-- %s\n-- %s\n", pg[0] == pg[1] ? "key and call: the same page" : "DIFFERENT", pg[0].c_str(), pg[1].c_str());
    CHECK(!pg[0].empty() && pg[0] == pg[1]);
    // folder.move without a path asks where to: F8's row calls it so
    fresh();
    OP("folder.move", "{}");
    passes(20);
    pg[0] = page_now();
    drop_job();
    fresh();
    hc_ui_settings_change(SK_MCFOLDER, 1);
    passes(20);
    pg[1] = page_now();
    drop_job();
    printf("F8: MultiCore folder (RETURN)   %s\n-- %s\n-- %s\n", pg[0] == pg[1] ? "key and call: the same page" : "DIFFERENT", pg[0].c_str(), pg[1].c_str());
    CHECK(!pg[0].empty() && pg[0] == pg[1]);
}

static HcNdRow g_nds[HC_ND_MAX];
static std::string g_nd_pw[HC_ND_MAX];
static int g_ndn, g_nd_tested;
static void netdrives(void)
{
    printf("-- W3 network drives\n");
    static const HcNdAccess A = {
        [](HcNdRow *o, int max) { int n = std::min(g_ndn, max); for (int i = 0; i < n; i++) o[i] = g_nds[i]; return n; },
        [](const HcNdForm *f, int at, char *, int) { if (at < 0) at = g_ndn++; if (f->pw_mode != HCND_PW_KEEP) g_nd_pw[at] = f->pw_mode == HCND_PW_NEW ? f->password : ""; g_nds[at] = f->row; g_nds[at].has_password = !g_nd_pw[at].empty(); return true; },
        [](int at, char *, int) { for (int i = at; i + 1 < g_ndn; i++) { g_nds[i] = g_nds[i + 1]; g_nd_pw[i] = g_nd_pw[i + 1]; } g_ndn--; return true; },
        [](const HcNdForm *, int) { g_nd_tested++; return true; },
        [](char *t, int n) { snprintf(t, (size_t)n, "Connected"); return 1; },
    };
    fresh();
    hc_nd_install(&A);
    hc_nd_refresh();
    CHECK(OP("netdrive.add", "{\"name\":\"nas\",\"fields\":\"type=smb\\nserver=192.0.2.7\\npath=c64\\nuser=joe\\npassword=pw=1\\naccess=write\\nstart=yes\"}").status == 200);
    CHECK(g_ndn == 1 && !strcmp(g_nds[0].name, "nas") && g_nds[0].type == HCND_SMB && !strcmp(g_nds[0].server, "192.0.2.7") && !strcmp(g_nds[0].path, "c64") && !strcmp(g_nds[0].user, "joe"));
    CHECK(g_nd_pw[0] == "pw=1" && !g_nds[0].read_only && g_nds[0].connect_at_start);
    CHECK(OP("netdrive.set", "{\"name\":\"nas\",\"fields\":\"path=games\\naccess=read\"}").status == 200 && !strcmp(g_nds[0].path, "games") && g_nds[0].read_only && g_nd_pw[0] == "pw=1");
    const Resp l = GETR("/v1/list/netdrives");
    CHECK(in(l, "\"nas\"") && !in(l, "pw=1"));
    CHECK(OP("netdrive.test", "{\"name\":\"nas\"}").status == 200 && g_nd_tested == 1);
    for (int i = 0; i < 5; i++) { hostui_test_api_pass(); passes(5); }
    CHECK(OP("netdrive.remove", "{\"name\":\"nas\"}").status == 202);
    passes(5);
    CHECK(ANSWER("choice", "yes"));
    passes(50);
    CHECK(g_ndn == 0);
    // S2: the form of the board (A on the tab, a page after the other) and the call give the same drive
    HcNdRow by_key;
    std::string pw;
    hc_ui_go(HCV_MENU);
    g_bench_ticks += 400;
    KEY(KEY_F8);
    hc_nav_set_tab(4);
    hostui_test_ui_task(true); hostui_test_key('a'); hostui_test_ui_task(false);
    for (const char *t : { "nas2", "\x01", "192.0.2.8", "Games", "joe", "a=b", "", "" }) {
        passes(20);
        g_bench_ticks += 200;
        if (t[0] == 1) kb_push(KEY_DOWN); else for (; *t; t++) kb_push(*t);
        kb_push(KEY_RETURN);
    }
    passes(100);
    CHECK(!hostui_test_job_active() && g_ndn == 1);
    by_key = g_nds[0];
    pw = g_nd_pw[0];
    g_ndn = 0;
    hc_nd_refresh();
    CHECK(OP("netdrive.add", std::string("{\"name\":\"nas2\",\"fields\":\"type=smb\\nserver=192.0.2.8\\npath=Games\\nuser=joe\\npassword=a=b\\naccess=") + (by_key.read_only ? "read" : "write") + "\\nstart=" +
             (by_key.connect_at_start ? "yes" : "no") + "\"}").status == 200);
    const HcNdRow &c = g_nds[0];
    CHECK(g_ndn == 1 && by_key.type == HCND_SMB && by_key.type == c.type && !strcmp(by_key.name, c.name) && !strcmp(by_key.server, c.server) && !strcmp(by_key.path, c.path) && !strcmp(by_key.user, c.user) &&
          by_key.read_only == c.read_only && by_key.connect_at_start == c.connect_at_start && pw == "a=b" && pw == g_nd_pw[0]);
    printf("S2 F8: network drive (A)       %s %s %s %s\n", by_key.name, by_key.server, by_key.path, by_key.user);
    g_ndn = 0;
    hc_nd_refresh();
    hc_nd_install(0);
}

static void effects(void)
{
    printf("-- W3 effects\n");
    char main_root[400];
    snprintf(main_root, sizeof(main_root), "%s", g_root);

    // the settings of a core that is not running: a .cor with a description record, in a tree of its own
    snprintf(g_root, sizeof(g_root), "%.390s_desc", main_root);
    fresh("default=0\ncore=/Usb0/w3/desc.cor|VIC-20||0\n");
    const Resp cl = GETR("/v1/list/config?entry=" + id_of(0));
    CHECK(cl.status == 200 && count(items(cl), "\"name\":") > 3);
    CHECK(OP("config.set", entry(0, ",\"key\":\"System Mode\",\"value\":\"NTSC\"")).status == 200);      // the first setting makes the core's file
    CHECK(OP("config.create", entry(0, ",\"name\":\"Mine\"")).status == 200 && in(GETR("/v1/list/configs?entry=" + id_of(0)), "\"Mine\""));
    CHECK(OP("config.create", entry(0, ",\"name\":\"Mine\"")).status >= 400);
    const Resp g0 = OP("config.get", entry(0, ",\"key\":\"System Mode\",\"config\":\"Mine\""));
    CHECK(g0.status == 200);
    const char *want = in(g0, "NTSC") ? "PAL" : "NTSC";
    CHECK(OP("config.set", entry(0, std::string(",\"key\":\"System Mode\",\"value\":\"") + want + "\",\"config\":\"Mine\"")).status == 200);
    CHECK(in(OP("config.get", entry(0, ",\"key\":\"System Mode\",\"config\":\"Mine\"")), want));
    CHECK(OP("config.default", entry(0, ",\"config\":\"Mine\"")).status == 200 && !strcmp(hc_cfg().e[0].defcfg, "Mine"));
    CHECK(OP("config.rename", entry(0, ",\"config\":\"Mine\",\"name\":\"Yours\"")).status == 200 && !strcmp(hc_cfg().e[0].defcfg, "Yours"));      // the auto config follows
    CHECK(in(OP("config.get", "{\"entry\":\"/Usb0/w3/desc.cor\",\"key\":\"System Mode\",\"config\":\"Yours\"}"), want));                            // a file by its path
    CHECK(GETR("/v1/list/configs?entry=/Usb0/w3/desc.cor").status == 200 && in(GETR("/v1/list/configs?entry=/Usb0/w3/desc.cor"), "\"Yours\""));
    CHECK(OP("config.delete", entry(0, ",\"config\":\"Yours\"")).status == 202);
    passes(5);
    CHECK(ANSWER("choice", "yes"));
    passes(50);
    CHECK(!in(GETR("/v1/list/configs?entry=" + id_of(0)), "\"Yours\"") && !hc_cfg().e[0].defcfg[0]);

    // T389 D9: the same from the board: N makes a config in the list, S opens the settings of the core and they are written by config.set
    KEY(KEY_F1);
    KEY(KEY_RIGHT);
    CHECK(hc_cfgov_is_open());
    KEY('n');
    type_in("Board");
    CHECK(hc_cfgov_is_open() && !strcmp(hc_cfgov_cur_name(), "Board") && in(GETR("/v1/list/configs?entry=" + id_of(0)), "\"Board\""));
    KEY(KEY_ESCAPE);                                              // a call gets `busy` while a list is open: read with the list closed
    const std::string get = entry(0, ",\"key\":\"System Mode\",\"config\":\"Board\"");
    const Resp before = OP("config.get", get);
    CHECK(before.status == 200);
    at_config("Board");
    KEY('s');
    CHECK(hc_setov_is_open() && !hc_cfgov_is_open());
    HcSetView sv; hc_setov_view(&sv);                            // down to the row, by its name
    for (int i = 0; i < sv.total && strcmp(sv.row[sv.sel].name, "System Mode"); i++) { hc_setov_key(KEY_DOWN); hc_setov_view(&sv); }
    CHECK(!strcmp(sv.row[sv.sel].name, "System Mode") && hc_setov_key(KEY_RIGHT) == HC_SETOV_TAKEN);
    CHECK(hc_setov_key(KEY_ESCAPE) == HC_SETOV_CLOSED);
    hc_web_cfg_back();                                            // the screen does this: the list is there again
    CHECK(hc_cfgov_is_open() && !strcmp(hc_cfgov_cur_name(), "Board"));
    KEY(KEY_ESCAPE);
    const Resp after = OP("config.get", get);
    CHECK(after.status == 200 && after.body != before.body);

    // menu.start with its two modes
    snprintf(g_root, sizeof(g_root), "%s", main_root);
    fresh();
    for (const char *m : { "safe", "defaults" }) {
        const int st = g_stage_calls;
        const Resp r = OP("menu.start", entry(0, std::string(",\"mode\":\"") + m + "\""));
        hostui_test_api_pass();
        passes(5);
        CHECK(r.status == 200 ? g_stage_calls == st + 1 : r.status == 409);
    }

    // files
    fresh();
    put("/Usb0/w3/run.txt", 20, 1);
    CHECK(OP("files.mkdir", "{\"name\":\"/Usb0/w3/new\"}").status == 200 && there("/Usb0/w3/new"));
    const Resp inf = OP("files.info", "{\"path\":\"/Usb0/many/m1.cor\"}");
    CHECK(inf.status == 200 && in(inf, "Core number 1"));
    const int st0 = g_stage_calls;
    CHECK(OP("files.start", "{\"path\":\"/Usb0/many/m1.cor\"}").status == 200);
    hostui_test_api_pass();
    CHECK(g_stage_calls == st0 + 1);

    // ROMs that belong to no core: looked for in the job, asked, deleted
    fresh();
    put("/SD/cores/nobody/old.rom", 300, 9);
    Resp r = OP("roms.clean");
    CHECK(r.status == 200 && !field(r, "job").empty() && there("/SD/cores/nobody/old.rom"));
    passes(50);
    CHECK(in(GETR("/v1/ui/state"), "belong to no core") && ANSWER("choice", "no"));
    passes(50);
    CHECK(there("/SD/cores/nobody/old.rom"));
    OP("roms.clean");
    passes(50);
    CHECK(ANSWER("choice", "yes"));
    passes(50);
    CHECK(!there("/SD/cores/nobody/old.rom") && there("/SD/cores/trx64.cor"));

    // the module
    fresh();
    g_ws.state = WN_LINK_UP; g_ws.busy = false;
    int n = g_w_rescan;
    CHECK(OP("wifi.scan").status == 200 && g_w_rescan == n + 1);
    n = g_w_last;
    CHECK(OP("wifi.last").status == 200 && g_w_last == n + 1);
    g_ws.busy = false;
    for (const char *o : { "wifi.disconnect", "wifi.forget" }) {
        int &c = !strcmp(o, "wifi.forget") ? g_w_forget : g_w_disc;
        n = c;
        r = OP(o);
        if (r.status == 202) { passes(5); CHECK(c == n && ANSWER("choice", "yes")); passes(50); }
        CHECK(c == n + 1);
        g_ws.busy = false;
    }
    n = g_w_radio_n;
    CHECK(OP("settings.set", "{\"name\":\"wifi.radio\",\"value\":\"off\"}").status == 200 && g_w_radio_n == n + 1 && g_w_radio_last == 0);

    // settings by name, and the rows of F8 (S2)
    hc_ui_go(HCV_SET);
    CHECK(OP("settings.set", "{\"name\":\"settings.ntp\",\"value\":\"off\"}").status == 200 && !ntp_state_now());
    CHECK(OP("settings.set", "{\"name\":\"settings.ntp\",\"value\":\"on\"}").status == 200 && ntp_state_now());
    CHECK(OP("settings.set", "{\"name\":\"settings.ftp\",\"value\":\"off\"}").status == 200 && !ftp_state_now().on);
    CHECK(OP("settings.set", "{\"name\":\"settings.ftp\",\"value\":\"on\"}").status == 200 && ftp_state_now().on);
    fresh();
    static std::string pin;                                          // the store itself is the unit of the settings file
    hc_ui_set_pin([](const char *t) { pin = t; return true; });
    CHECK(OP("access.pin", "{\"pin\":\"2468\"}").status == 200 && pin == "2468");

    static int keys_made;
    hc_ui_set_key([] { keys_made++; return true; });
    CHECK(OP("access.key_new").status == 202 && !keys_made);
    passes(5);
    CHECK(ANSWER("choice", "yes"));
    passes(50);
    CHECK(keys_made == 1);
    CHECK(OP("settings.pick_medium", "{\"medium\":1}").status == 409);         // no question is up; the answer itself is test_hostcore's
    CHECK(OP("menu.check_all").status == 200);
    loop();
    drop_job();
    CHECK(!hostui_test_job_active());

    // S2 without a medium: the board's power cycle and the module's radio, by key and by call
    g_esp_ok = true;
    int e0 = g_esp_calls;
    g_bench_ticks += 400;
    KEY(KEY_F8);
    hc_nav_set_tab(0);
    KEY('p');
    CHECK(g_esp_calls == e0);
    g_bench_ticks += 400;
    KEY(KEY_RETURN);
    CHECK(g_esp_calls == e0 + 1);
    CHECK(OP("board.power_cycle").status == 202);
    passes(5);
    CHECK(ANSWER("choice", "yes"));
    passes(50);
    CHECK(g_esp_calls == e0 + 2);

    // what a firmware file holds for the ESP32
    snprintf(g_root, sizeof(g_root), "%.390s_txu", main_root);
    fresh(0);
    std::string esp;
    walk("/Usb0/esp", &esp);
    esp = esp.substr(0, esp.find(' '));
    CHECK(OP("esp.inspect", "{\"path\":\"" + esp + "\"}").status == 200);
    passes(200);
    CHECK((printf("  esp.inspect %s: %s\n", esp.c_str(), page_now().c_str()), page_now().find(esp.substr(esp.rfind('/') + 1)) != std::string::npos));
    drop_job();

    // registries and F5
    snprintf(g_root, sizeof(g_root), "%s", main_root);
    dl_tree();
    snprintf(g_root, sizeof(g_root), "%.390s_dl", main_root);
    fresh(DLCFG);
    r = OP("cores.read");
    CHECK(r.status == 200);
    for (int i = 0; i < 60 && (hc_dl_reading() || i < 3); i++) { hostui_test_api_pass(); passes(3); }
    CHECK(!hc_dl_reading() && count(items(GETR("/v1/list/cores")), "\"id\":") > 3);       // F5 was never opened
    CHECK(OP("registry.add", "{\"url\":\"https://github.com/example/reg\"}").status == 200 && in(GETR("/v1/list/registry"), "example/reg"));
    CHECK(OP("registry.remove", "{\"name\":\"https://github.com/example/reg\"}").status == 202);
    passes(5);
    CHECK(ANSWER("choice", "yes"));
    passes(50);
    CHECK(!in(GETR("/v1/list/registry"), "example/reg"));
    const std::string all = items(GETR("/v1/list/cores"));
    std::string id;
    for (size_t p = 0; id.empty() && (p = all.find("{\"id\":\"", p)) != std::string::npos; p++) {
        const std::string row = all.substr(p, all.find('}', p) - p);
        if (row.find("\"kind\":\"core\",\"mark\":\"\"") != std::string::npos && atoi(row.c_str() + row.find("\"size\":") + 7) > 0) id = row.substr(7, row.find('"', 7) - 7);
    }
    printf("  a core that is not here: %s\n", id.c_str());
    static std::string file, arg;
    file = "/" + id.substr(0, id.find('@')) + ".cor";
    arg = "{\"id\":\"" + id + "\"}";
    CHECK(OP("cores.download", arg).status == 200);
    passes(300);
    std::string t;
    walk("/SD", &t);
    walk("/Usb0", &t);
    CHECK(!hostui_test_job_active() && t.find(file) != std::string::npos && !strstr(menu_text().c_str(), file.c_str()));        // on a medium, and not in the menu
    for (int i = 0; i < 2; i++) {                                 // the downloaded one goes, then an installed one
        CHECK(OP("cores.remove", arg).status == 202);
        passes(5);
        CHECK(ANSWER("choice", "yes"));
        passes(300);
        t = "";
        walk("/SD", &t);
        walk("/Usb0", &t);
        CHECK(t.find(file) == std::string::npos && !strstr(menu_text().c_str(), file.c_str()));
        if (!i) {
            OP("cores.install", arg);
            passes(300);
            CHECK(strstr(menu_text().c_str(), file.c_str()));
        }
    }
    r = OP("cores.update_all");
    CHECK(r.status == 202 || r.status == 200 || r.status == 409);
    if (r.status == 202) { passes(5); CHECK(ANSWER("choice", "yes")); passes(600); CHECK(!hostui_test_job_active()); }
    CHECK(OP("setup.start").status == 200 && hc_wiz_is_open());
    snprintf(g_root, sizeof(g_root), "%s", main_root);
}

// T393: several files and whole folders in one go, with the board's keys, the page's intents and the operations, through the real screen and job
static void t393_files(void)
{
    rmtree("/Usb0/t393");
    put("/Usb0/t393/from/a.bin", 500, 1);
    put("/Usb0/t393/from/b.bin", 600, 2);
    put("/Usb0/t393/from/c.bin", 700, 3);
    put("/Usb0/t393/from/g/1.bin", 80, 4);
    put("/Usb0/t393/from/g/sub/2.cor", 90, 5);
    put("/Usb0/t393/to/z.bin", 9, 6);
    put("/Usb0/t393/big/x.bin", 1, 1);
}
static const std::string A = "/Usb0/t393/from", B = "/Usb0/t393/to";
static void at_marked3(void)                       // F3 on the source folder with a, b and c marked
{
    at_file(A.c_str(), "a.bin");
    hc_mark_none();                                // fresh() keeps the navigation state: a mark the step before left in this folder would be taken off
    KEY(KEY_SPACE);
    KEY(KEY_SPACE);
    KEY(KEY_SPACE);
    CHECK(hc_marks().count() == 3 && hc_marked("a.bin") && hc_marked("b.bin") && hc_marked("c.bin"));
}
// T393 review: hidden files, an upload below, a cut name, the longest question
static void hidden3(const std::string &d) { put((d + "/.DS_Store").c_str(), 30, 7); put((d + "/._x").c_str(), 31, 8); put((d + "/sub/.hid").c_str(), 32, 9); }
static bool has_hidden3(const std::string &d) { return there((d + "/.DS_Store").c_str()) && there((d + "/._x").c_str()) && there((d + "/sub/.hid").c_str()); }
static int row_of(const std::string &name, bool cut)
{
    for (int i = 0; i < hc_nav().bn; i++) if (name == hc_nav().bl[i].name && hc_nav().bl[i].cut == cut) return i;
    CHECK(!"the row is not there");
    return 0;
}
static bool note_is(const char *t) { return !strcmp(hc_nav().note, t) || (printf("  note '%s'\n", hc_nav().note), false); }
static void t393_review(const char *ENT)
{
    const std::string G = A + "/g";
    // hidden files: copy, move to another medium, move on the same one, delete
    t393_files();
    hidden3(G);
    fresh(ENT);
    CHECK(OP("files.copy", "{\"from\":\"" + G + "\",\"to\":\"" + B + "\"}").status == 200);
    passes(100);
    CHECK(has_hidden3(B + "/g") && has_hidden3(G));
    CHECK(OP("files.move", "{\"from\":\"" + G + "\",\"to\":\"/SD/t393g\"}").status == 200);
    passes(100);
    CHECK(has_hidden3("/SD/t393g") && !there(G.c_str()));
    CHECK(OP("files.move", "{\"from\":\"/SD/t393g\",\"to\":\"/SD/t393h\"}").status == 200);
    passes(100);
    CHECK(has_hidden3("/SD/t393h") && !there("/SD/t393g"));
    at_file((B).c_str(), "g");
    KEY(KEY_DELETE);
    CHECK(note_is("DEL again deletes g (5 files). Other keys cancel."));
    KEY(KEY_DELETE);
    CHECK(!there((B + "/g").c_str()));
    put((A + "/only/.DS_Store").c_str(), 5, 1);                              // a folder that looks empty
    at_file(A.c_str(), "only");
    KEY(KEY_DELETE);
    KEY(KEY_DELETE);
    CHECK(!there((A + "/only").c_str()));
    rmtree("/SD/t393h");
    // a private file of the host inside, not seen in any list: refused
    put((A + "/p/a").c_str(), 5, 1);
    put((A + "/p/trx/netdrives.pw").c_str(), 5, 2);
    CHECK(OP("files.delete", "{\"path\":\"" + A + "/p\"}").status >= 400);
    CHECK(OP("files.move", "{\"from\":\"" + A + "/p\",\"to\":\"" + B + "\"}").status >= 400);
    CHECK(there((A + "/p/a").c_str()) && there((A + "/p/trx/netdrives.pw").c_str()));
    // the web page uploads into g: neither moved nor deleted
    t393_files();
    fresh(ENT);
    {
        static HttpReq q;
        memset(&q, 0, sizeof(q));
        snprintf(q.method, sizeof(q.method), "PUT");
        snprintf(q.path, sizeof(q.path), "/v1/web/fs/file");
        snprintf(q.query, sizeof(q.query), "path=%s/up.bin", G.c_str());
        q.content_length = 10;
        CHECK(webfile_plan(&q, 0) == 0 && q.sink && q.sink->open("") == 0);
        CHECK(webfile_up_below(G.c_str()));
        const Resp m = OP("files.move", "{\"from\":\"" + G + "\",\"to\":\"" + B + "\"}");
        CHECK(m.status >= 400 && in(m, "An upload goes into that folder now; wait for it."));
        CHECK(OP("files.delete", "{\"path\":\"" + G + "\"}").status >= 400);
        at_file(A.c_str(), "g");
        KEY(KEY_DELETE);
        CHECK(note_is("An upload goes into that folder now; wait for it."));
        KEY('m');
        go_to(B.c_str());
        KEY(KEY_RETURN);
        CHECK(!hostui_test_job_active() && note_is("An upload goes into that folder now; wait for it."));
        KEY(KEY_ESCAPE);
        CHECK(there((G + "/1.bin").c_str()) && !there((B + "/g").c_str()));
        q.sink->abort();
        q.sink->free_self();
        CHECK(!webfile_up_below(G.c_str()));
    }
    // a name of 55 characters and one of 70 that begins with it: the list shows both alike; the cut one is not touched, the other one is
    const std::string L = A + "/long", n55(55, 'a'), n70 = n55 + std::string(15, 'b');
    put((L + "/" + n55).c_str(), 5, 1);
    put((L + "/" + n70).c_str(), 6, 2);
    fresh(ENT);
    at_file(L.c_str(), n55.c_str());
    const char *const WHY = "The name is longer than 55 characters.";
    for (int k : { (int)KEY_SPACE, (int)KEY_DELETE, (int)'c', (int)'m', (int)'e' }) {
        hc_nav_set_bsel(row_of(n55, true));
        hc_note_clear();
        KEY(k);
        CHECK(note_is(WHY) && !hc_marks().count() && hc_nav().br_mode == HCB_NORMAL && !hostui_test_job_active());
    }
    KEY(KEY_DELETE);
    KEY(KEY_DELETE);
    CHECK(there((L + "/" + n55).c_str()) && there((L + "/" + n70).c_str()));
    passes(100);
    hostui_test_api_pass();
    CHECK(INTENT("{\"do\":\"op\",\"item\":\"browse.delete\",\"target\":\"#" + std::to_string(row_of(n55, true)) + "\"}").status >= 400);
    passes(20);
    CHECK(there((L + "/" + n55).c_str()) && there((L + "/" + n70).c_str()));
    hc_nav_set_bsel(row_of(n55, false));
    KEY(KEY_CTRL_A);
    CHECK(hc_marks().count() == 1 && note_is(WHY));
    KEY(KEY_DELETE);
    KEY(KEY_DELETE);
    CHECK(!there((L + "/" + n55).c_str()) && there((L + "/" + n70).c_str()));
    // the longest question of one file: 55 characters, a menu entry of 47
    put((L + "/" + n55).c_str(), 5, 1);
    const std::string ent = "default=0\ncore=" + L + "/" + n55 + "|" + std::string(47, 'E') + "||0\n";
    if ((L + "/" + n55).size() <= BOOT_PATH_MAX) {
        fresh(ent.c_str());
        at_file(L.c_str(), n55.c_str());
        hc_nav_set_bsel(row_of(n55, false));
        KEY(KEY_DELETE);
        const std::string note = hc_nav().note;
        CHECK((note.size() < HC_NOTE_MAX - 1 && note.find("Menu entry EEE") != std::string::npos && note.find("points at this file. Other keys cancel.") != std::string::npos) ||
              (printf("  note '%s'\n", hc_nav().note), false));
    } else {
        CHECK(!"the path does not fit a menu entry");
    }
    rmtree("/Usb0/t393");
}

// T403 S1, S5, S7: the home folder, by the operation and by the board's key
static void t403(void)
{
    fresh();
    put("/Usb0/t403/games/a.bin", 10, 1);
    CHECK(OP("files.set_home", "{\"path\":\"/Usb0/t403/games\"}").status == 200 && !strcmp(hs_home(), "/Usb0/t403/games"));
    CHECK(in(GETR("/v1/state/files.home"), "/Usb0/t403/games"));
    CHECK(OP("files.set_home", "{\"path\":\"/Usb0/t403/games/a.bin\"}").status == 404);        // not a folder
    CHECK(OP("files.set_home", "{\"path\":\"/Usb0/t403/nowhere\"}").status == 404);
    CHECK(OP("files.set_home", "{\"path\":\"/Usb0/" + std::string(170, 'a') + "\"}").status == 400 && !strcmp(hs_home(), "/Usb0/t403/games"));
    CHECK(OP("files.set_home", "{\"path\":\"/\"}").status == 200 && !hs_home()[0]);
    KEY(KEY_F3);
    go_to("/Usb0/t403");
    CHECK(OP("files.set_home").status == 200 && !strcmp(hs_home(), "/Usb0/t403"));              // no path: the folder that is shown
    go_to("/Usb0/t403/games");
    KEY('o');
    CHECK(!strcmp(hs_home(), "/Usb0/t403/games") && in(GETR("/v1/state/files.home"), "games"));
    go_to("/");                                                                                 // S2: no folder open, F3 from another view opens there
    KEY(KEY_F1);
    KEY(KEY_F3);
    CHECK(!strcmp(hc_nav().bpath, "/Usb0/t403/games"));
    go_to("/");                                                                                 // S7: a chooser opens where it does today
    KEY(KEY_F1);
    hc_ui_mc_pick_start();
    CHECK(!strcmp(hc_nav().bpath, "/"));
    KEY(KEY_ESCAPE);                                                                            // ... and back on F8
    KEY(KEY_F3);
    go_to("/");                                                                                 // S4: on the list of media the key clears
    KEY('o');
    CHECK(!hs_home()[0]);
    rmtree("/Usb0/t403");
}

// T414 S1, S13: the ROM folder by the operation and the state; the import without a path takes it
static void t414(void)
{
    fresh();
    put("/Usb0/t414/lib/kernal.bin", 8192, 5);
    hs_romdir_set("");
    {
        auto r = OP("roms.import");
        CHECK(r.status == 400 && in(r, "Set a ROM folder or give one"));
    }
    CHECK(OP("roms.folder", "{\"path\":\"/Usb0/t414/lib\"}").status == 200 && !strcmp(hs_romdir(), "/Usb0/t414/lib"));
    CHECK(in(GETR("/v1/state/roms.folder"), "/Usb0/t414/lib"));
    CHECK(OP("roms.folder", "{\"path\":\"/Usb0/t414/nowhere\"}").status == 404 && !strcmp(hs_romdir(), "/Usb0/t414/lib"));
    {
        auto r = OP("roms.import");
        CHECK(r.status == 200 && in(r, "\"job\":\""));
    }
    for (int i = 0; i < 5 && hostui_test_job_active(); i++) { loop(true); kb_push(KEY_ESCAPE); }
    loop();
    CHECK(!hostui_test_job_active());
    rmtree("/Usb0/t414/lib");
    CHECK(OP("roms.import").status == 404);
    CHECK(OP("roms.folder", "{\"path\":\"/\"}").status == 200 && !hs_romdir()[0]);
    rmtree("/Usb0/t414");
}

static void t393(void)
{
    static const char ENT[] = "default=0\ncore=/SD/cores/trx64.cor|TRX64 Ultimate (C64)||0\ncore=/Usb0/t393/from/g/sub/2.cor|In the folder||0\n";
    // S2, S3a, S3: copy, cancel, move of three marked
    t393_files();
    fresh(ENT);
    at_marked3();
    {                                                                              // D1: the screen's own labels, as the keys left them (no other key redraws first)
        char rows[1024];
        rows[0] = 0;
        hostui_test_browse_rows(rows, sizeof(rows));
        CHECK((strstr(rows, "*a.bin|") && strstr(rows, "*b.bin|") && strstr(rows, "*c.bin|")) || (printf("  rows:\n%s", rows), false));
    }
    KEY('c');
    CHECK(hc_nav().br_mode == HCB_PICK);
    go_to(B.c_str());
    KEY(KEY_ESCAPE);
    CHECK(hc_nav().br_mode == HCB_NORMAL && A == hc_nav().bpath && hc_marks().count() == 3);
    KEY('c');
    go_to(B.c_str());
    KEY(KEY_RETURN);                               // on ".."
    CHECK(!hostui_test_job_active() && text_of((B + "/a.bin").c_str()) == text_of((A + "/a.bin").c_str()) && there((B + "/b.bin").c_str()) && there((B + "/c.bin").c_str()));
    CHECK(!hc_marks().count() && !strcmp(hc_nav().note, "3 copied"));
    // S5: the files are there now. No leaves one out and goes on, All asks no more; what was left out stays marked
    at_marked3();
    KEY('m');
    go_to(B.c_str());
    KEY(KEY_RETURN);
    CHECK(hostui_test_job_active() && hostui_test_job_state() == 1);
    kb_push('n'); passes(100);
    CHECK(hostui_test_job_active() && hostui_test_job_state() == 1);
    kb_push('a'); passes(100);
    CHECK(!hostui_test_job_active() && there((A + "/a.bin").c_str()) && !there((A + "/b.bin").c_str()) && !there((A + "/c.bin").c_str()));
    CHECK(hc_marks().count() == 1 && hc_marked("a.bin") && (strstr(hc_nav().note, "2 moved, 1 left out: a.bin") || (printf("  note '%s'\n", hc_nav().note), false)));
    // S3: move, nothing in the way
    t393_files();
    rmtree(B.c_str());
    put("/Usb0/t393/to/z.bin", 9, 6);
    fresh(ENT);
    at_marked3();
    KEY('m');
    go_to(B.c_str());
    KEY(KEY_RETURN);
    CHECK(there((B + "/a.bin").c_str()) && there((B + "/c.bin").c_str()) && !there((A + "/a.bin").c_str()) && !there((A + "/b.bin").c_str()) && !there((A + "/c.bin").c_str()));
    CHECK(!hc_marks().count());
    // S4: DEL names the number; another key deletes nothing; DEL DEL deletes
    t393_files();
    fresh(ENT);
    at_marked3();
    KEY(KEY_DELETE);
    CHECK(!strcmp(hc_nav().note, "DEL again deletes the 3 marked files. Other keys cancel.") || (printf("  note '%s'\n", hc_nav().note), false));
    KEY(KEY_UP);
    KEY(KEY_DELETE);
    CHECK(there((A + "/a.bin").c_str()));
    KEY(KEY_DELETE);
    CHECK(!there((A + "/a.bin").c_str()) && !there((A + "/b.bin").c_str()) && !there((A + "/c.bin").c_str()) && there((A + "/g/1.bin").c_str()) && !hc_marks().count());
    // F3 at the board: the folder under the cursor
    at_file(A.c_str(), "g");
    KEY(KEY_DELETE);
    CHECK(!strcmp(hc_nav().note, "DEL again deletes g (2 files). Menu entry In the folder points at one of them. Other keys cancel.") || (printf("  note '%s'\n", hc_nav().note), false));
    KEY(KEY_DELETE);
    CHECK(!there((A + "/g").c_str()) && strstr(hc_nav().note, "1 menu entry now shows as missing."));
    // S7, F8: the person stops during the job
    t393_files();
    fresh(ENT);
    at_marked3();
    KEY('m');
    go_to(B.c_str());
    hostui_test_ui_task(true);
    hostui_test_key(KEY_RETURN);
    hostui_test_ui_task(false);
    for (int i = 0; i < 100 && !there((B + "/a.bin").c_str()); i++) passes(1);
    kb_push(KEY_ESCAPE);
    passes(100);
    CHECK(!hostui_test_job_active() && there((B + "/a.bin").c_str()) && !there((B + "/c.bin").c_str()) && there((A + "/c.bin").c_str()));
    CHECK((there((A + "/b.bin").c_str()) != there((B + "/b.bin").c_str())) && strstr(hc_nav().note, "Cancelled.") && hc_marks().count() >= 1);
    // S10, D8: the page. It marks, the board shows it; the list `marks`; Delete with marks asks its own question
    t393_files();
    fresh(ENT);
    at_file(A.c_str(), "a.bin");
    hc_mark_none();
    const int row = hc_nav().bsel;
    CHECK(INTENT("{\"do\":\"op\",\"item\":\"browse.mark\",\"target\":\"#" + std::to_string(row) + "\"}").status == 200);
    hostui_test_api_pass();                        // the key of the intent
    CHECK(INTENT("{\"do\":\"op\",\"item\":\"browse.mark\",\"target\":\"#" + std::to_string(row + 1) + "\"}").status == 200);
    hostui_test_api_pass();                        // the key of the intent
    CHECK(hc_marks().count() == 2 && in(GETR("/v1/ui/state"), "\"marks\":\"2/"));
    {
        const Resp m = GETR("/v1/list/marks");
        CHECK((in(m, "\"name\":\"a.bin\"") && in(m, "\"name\":\"b.bin\"")) || (printf("  marks %d %s\n", m.status, m.body.c_str()), false));
    }
    passes(100);
    hostui_test_api_pass();
    CHECK(INTENT("{\"do\":\"op\",\"item\":\"browse.delete\",\"target\":\"#" + std::to_string(row) + "\"}").status == 200);
    passes(20);
    CHECK(in(GETR("/v1/ui/state"), "Delete the 2 marked files?") && !in(GETR("/v1/ui/state"), "DEL again deletes the 2 marked files. Other keys cancel.\",\"choices"));
    answer("yes");
    passes(100);
    CHECK(!there((A + "/a.bin").c_str()) && !there((A + "/b.bin").c_str()) && there((A + "/c.bin").c_str()));
    // the operations take a folder: copy, move, delete (the question names it)
    t393_files();
    fresh(ENT);
    CHECK(OP("files.copy", "{\"from\":\"" + A + "/g\",\"to\":\"" + B + "\"}").status == 200);
    passes(100);
    CHECK(text_of((B + "/g/sub/2.cor").c_str()) == text_of((A + "/g/sub/2.cor").c_str()) && there((A + "/g/1.bin").c_str()));
    CHECK(OP("files.copy", "{\"from\":\"" + A + "\",\"to\":\"" + A + "/g/in\"}").status >= 400);       // F4
    CHECK(OP("files.move", "{\"from\":\"" + A + "/g\",\"to\":\"/SD/t393g\"}").status == 200);
    passes(100);
    CHECK(there("/SD/t393g/sub/2.cor") && !there((A + "/g").c_str()));
    CHECK(OP("files.delete", "{\"path\":\"" + B + "/g\"}").status == 202 && in(GETR("/v1/ui/state"), "Delete g and the 2 files in it?"));
    answer("no");
    passes(100);
    CHECK(there((B + "/g/1.bin").c_str()));
    CHECK(OP("files.delete", "{\"path\":\"" + B + "/g\"}").status == 202 && ANSWER("choice", "yes"));
    passes(100);
    CHECK(!there((B + "/g").c_str()));
    rmtree("/SD/t393g");
    rmtree("/Usb0/t393");
    t393_review(ENT);
}

// ---- T324: applications on the host's screen, through the main loop's own order (hostui_test_loop_pass): the board's keys by menu_getch and on_key, a client's by the service -----
namespace app324 {
static std::mutex mu;
static std::string got;                          // what the application was answered, in order
static void said(const std::string &x) { std::lock_guard<std::mutex> l(mu); got += x + ";"; }
static std::string taken() { std::lock_guard<std::mutex> l(mu); std::string r = got; got.clear(); return r; }
struct Lib : LibHost {
    void *alloc(uint32_t n) override { return malloc(n ? n : 1); }
    void release(void *p) override { free(p); }
    uint32_t addr_of(const void *p) override { return (uint32_t)(uintptr_t)p; }
    void sync_code(void *, uint32_t) override { }
    bool has_capability(const char *) override { return false; }
    const char *core_name() override { return "host"; }
    uint32_t room() override { return 8u << 20; }
    int call_register(const Entry &, const LibApi *, LibRecord *) override { return 0; }
    int call_main(const Entry &, const LibApi *api, AppCtx *ctx) override
    {
        if (!strcmp(ctx->action, "ask")) {
            api->dlg->message("Test", "A message.");
            said("message");
            said(api->dlg->confirm("Test", "Yes or no?") ? "yes" : "no");
            static const char *const items[3] = { "one", "two", "three" };
            said("choose=" + std::to_string(api->dlg->choose("Pick", items, 3, 0)));
            return 0;
        }
        while (!api->job->stop_requested()) { std::this_thread::sleep_for(std::chrono::milliseconds(2)); }
        return 0;
    }
};
struct Clock : FakeIo {
    uint32_t now_ms() override { using namespace std::chrono; return (uint32_t)duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count(); }
};
template <class P> static bool pump(P p)
{
    for (int i = 0; i < 600; i++) {
        hostui_test_loop_pass();
        if (p()) return true;
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return false;
}
static std::vector<uint8_t> slurp(const std::string &p)
{
    std::vector<uint8_t> d;
    if (FILE *f = fopen(p.c_str(), "rb")) {
        for (int c; (c = fgetc(f)) != EOF;) d.push_back((uint8_t)c);
        fclose(f);
    }
    return d;
}
static bool busy() { return hostapps_apphost()->busy(); }
}  // namespace app324

static void apps(const std::string &dir)
{
    using namespace app324;
    printf("-- T324 applications and the host's screen\n");
    fresh();
    if (hc_wiz_is_open()) {                                                    // an earlier part left the setup up
        answer("no");
        hostui_test_api_pass();
        g_bench_ticks += 1000;                                                 // the board's keys are not heard for 0.8 s after a client's answer
    }
    g_gw_model = true;                                                         // a new picture mode waits for its key
    fresh_video(VID_SYS_PAL50, VID_HDMI_1080P);
    static FakeFs fs;
    static Lib lib;
    static HostOs &os = *new HostOs;
    static Clock io;
    static SvcNet net;
    fs.put("/SD/cores/apps/tapp.u2a", slurp(dir + "/tapp.u2a"));
    fs.put("/SD/cores/apps/scr.u2a", slurp(dir + "/scr.u2a"));
    HostAppsEnv env;
    memset(&env, 0, sizeof(env));
    env.fs = &fs; env.lh = &lib; env.os = &os; env.io = &io; env.net = &net;
    hostui_test_apps(env);
    hostui_test_view(1);                                                       // the File Browser lies under the application

    // the application's own question, list and choice are the host's pages: the board's keys are the application's, not the File Browser's
    CHECK(OP("app.open", "{\"app\":\"tapp\",\"action\":\"ask\"}").status == 200);
    CHECK(pump([] { return hostui_test_apps_page() && hostapi_asking(); }));
    const int bsel = hc_nav().bsel;
    std::string seen;
    kb_push(KEY_RETURN);
    CHECK(pump([&] { seen += taken(); return seen.find("message;") != std::string::npos && hostui_test_apps_page(); }));
    hostui_test_loop_pass();
    kb_push('y');
    CHECK(pump([&] { seen += taken(); return seen.find("yes;") != std::string::npos && hostui_test_apps_page(); }));
    hostui_test_loop_pass();
    kb_push(KEY_DOWN);
    kb_push(KEY_RETURN);
    CHECK(pump([&] { seen += taken(); return !busy(); }));
    CHECK(seen == "message;yes;choose=1;" || (printf("  got %s\n", seen.c_str()), false));
    CHECK(hc_nav().bsel == bsel && hc_nav().view == HCV_BROWSE);
    CHECK(pump([] { return !hostui_test_apps_page(); }));

    // nothing open: app.close says so
    Resp r = OP("app.close");
    CHECK(r.status != 200 && in(r, "No application is open."));

    // a client's job over an application's screens: the screens step aside, the job asks and takes the answer, the application comes back
    CHECK(OP("app.open", "{\"app\":\"scr\"}").status == 200);
    CHECK(pump([] { return hostui_test_apps_screen(); }));
    CHECK(OP("files.format", "{\"medium\":\"Usb0\"}").status == 200);
    CHECK(pump([] { return hostui_test_job_active() && !hostui_test_apps_screen() && in(GETR("/v1/ui/state"), "\"kind\":\"text\""); }));
    char page[2000];
    hostui_test_fm_page(page, sizeof(page));
    CHECK(strstr(page, "|open=1|"));
    for (int i = 0; i < 6 && hostui_test_job_active(); i++) {
        kb_push(KEY_ESCAPE);
        for (int n = 0; n < 100; n++) hostui_test_loop_pass();
    }
    CHECK(!hostui_test_job_active());
    CHECK(pump([] { return hostui_test_apps_screen(); }) && busy());

    // the question about the picture is seen and answered over an application's screens
    const int was = hc_picture_hdmi();
    hostui_test_web_publish();
    const std::string mode = "hdmi=" + std::to_string((int)VID_HDMI_720P);
    send("POST /v1/video HTTP/1.1\r\nHost: x\r\nContent-Length: " + std::to_string(mode.size()) + "\r\n\r\n" + mode);
    CHECK(pump([] { return hv_state()->pending && !hostui_test_apps_screen(); }));
    CHECK(hostapi_asking());
    hostui_test_loop_pass();
    char t[96], l0[96], l1[96], k[96];
    int y0, y1, y2, cx, cy;
    CHECK(hostui_test_pq(t, l0, l1, k, sizeof(t), &y0, &y1, &y2, &cx, &cy));
    kb_push(KEY_LEFT);                                                         // go back
    CHECK(pump([] { return !hv_state()->pending && hostui_test_apps_screen(); }));
    CHECK(hc_picture_hdmi() == was);

    // app.close: asked for at once, done by the loop. From a client, then from the application's own row (the menu that runs the operation is the one it closes)
    r = OP("app.close");
    CHECK(r.status == 200 && in(r, "Closing scr ...") && busy());
    CHECK(pump([] { return !busy() && !hostui_test_apps_screen(); }));
    CHECK(OP("app.open", "{\"app\":\"scr\"}").status == 200);
    CHECK(pump([] { return hostui_test_apps_screen(); }));
    hostui_test_loop_pass();
    kb_push(KEY_RETURN);                                                       // the row "Close"
    CHECK(pump([] { return !busy() && !hostui_test_apps_screen(); }));

    hostapps_reset();
    os.join_all();
    g_gw_model = false;
}

// T324 D16 (S17, S18): F6 is there only with an application that asks for it; app.add by key A and from a client. The applications are packed by render/run.sh; the card of the
// applications is the tree itself (TreeFs reads the two folders again at every look), the File Browser's copy writes there.
namespace app324 {
struct TreeFs : FakeFs {
    void sync()
    {
        for (const char *dir : { "/SD/MultiCore/cores/apps", "/SD/cores/apps", "/SD/d16" }) {
            const std::string low = lower(dir) + "/";
            for (auto it = files.begin(); it != files.end();) {
                if (it->first.compare(0, low.size(), low) == 0) { names.erase(it->first); it = files.erase(it); } else ++it;
            }
            if (DIR *d = opendir((std::string(g_root) + dir).c_str())) {
                while (struct dirent *e = readdir(d)) {
                    if (e->d_name[0] != '.') {
                        const std::string path = std::string(dir) + "/" + e->d_name;
                        put(path, slurp(std::string(g_root) + path));
                    }
                }
                closedir(d);
            }
        }
    }
    int list(const char *dir, FsEntry *out, int max) override { sync(); return FakeFs::list(dir, out, max); }
    CoreFile *open(const char *path, bool write) override { sync(); return FakeFs::open(path, write); }
    bool stat(const char *path, uint64_t *size, bool *dir) override { sync(); return FakeFs::stat(path, size, dir); }
};
}  // namespace app324

static void apps_d16(const std::string &dir)
{
    using namespace app324;
    printf("-- T324 D16: F6 and app.add\n");
    fresh();
    if (hc_wiz_is_open()) {
        answer("no");
        hostui_test_api_pass();
        g_bench_ticks += 1000;
    }
    static TreeFs fs;
    static Lib lib;
    static HostOs &os = *new HostOs;
    static Clock io;
    static SvcNet net;
    HostAppsEnv env;
    memset(&env, 0, sizeof(env));
    env.fs = &fs; env.lh = &lib; env.os = &os; env.io = &io; env.net = &net;
    const std::string APPS = "/SD/MultiCore/cores/apps";
    rmtree("/SD/MultiCore/cores/apps");
    rmtree("/SD/d16");
    sh("mkdir -p '%s/SD/d16' '%s/SD/MultiCore'");
    auto lay = [&](const char *from, const std::string &to) { sh("cp '" + dir + "/" + from + "' '%s" + to + "'"); };
    const char *const SRC[] = { "page", "page2", "plain", "cores", "libx", "newb", "reg", "badname", "a8" };
    for (const char *n : SRC) lay((std::string(n) + ".u2a").c_str(), std::string("/SD/d16/") + n + ".u2a");
    put("/SD/d16/junk.u2a", 300, 1);
    const std::string v1 = text_of("/SD/d16/page.u2a"), v2 = text_of("/SD/d16/page2.u2a");
    CHECK(v1.size() && v2.size() && v1 != v2);
    hostui_test_apps(env);
    hostui_test_view(0);
    auto state = [] { return GETR("/v1/ui/state"); };
    auto look = [] { hostapps_rescan(); for (int i = 0; i < 5; i++) hostui_test_loop_pass(); };
    auto add = [](const std::string &p) { return OP("app.add", "{\"path\":\"" + p + "\"}"); };
    auto refused = [&](const std::string &p, const char *why) {
        const Resp r = add("/SD/d16/" + p);
        CHECK(r.status != 200 && in(r, why));
    };

    // no MultiCore folder and no cores folder on any medium: refused
    rmtree("/SD/MultiCore/cores");
    rmtree("/SD/cores");
    refused("page.u2a", "Not added: there is no MultiCore folder.");
    // no pointer, but a cores folder (the root layout): its apps folder takes it
    sh("mkdir -p '%s/SD/cores'");
    fs.mkdir("/SD/cores");
    sh("[ -e '%s/sd' ] || ln -s SD '%s/sd'");                        // without a list of volumes the media are spelt in small letters; the board's file system does not tell them apart, Linux does
    {
        const Resp r = add("/SD/d16/page.u2a");
        CHECK(r.status == 200 || r.status == 202);
    }
    passes(100);
    CHECK(text_of("/SD/cores/apps/page.u2a") == v1);
    sh("[ ! -L '%s/sd' ] || rm '%s/sd'");
    rmtree("/SD/cores");
    fs.remove("/SD/cores/apps/page.u2a");
    fs.remove("/SD/cores/apps");
    fs.remove("/SD/cores");
    setloc_set_pointer(SETM_SD, true, 0x1234, "/MultiCore");
    snprintf(setloc_global().root, sizeof(setloc_global().root), "/SD");
    setloc_set_state(SETS_THERE);
    look();

    // S17: nothing asks: no row, no key, no area
    CHECK(!in(state(), "\"id\":\"apps\""));
    CHECK(!trx_host_nav_item(5));
    KEY(KEY_F6);
    CHECK(!hostui_test_apps_screen() && hc_nav().view == HCV_MENU);

    // S18: by key A in the File Browser
    at_file("/SD/d16", "page.u2a");
    KEY('a');
    passes(100);
    CHECK(note_is("page 0.1 is in the apps folder. Start it with F6."));
    CHECK(text_of((APPS + "/page.u2a").c_str()) == v1);

    // S17: the row, the key and the area are there
    look();
    CHECK(trx_host_nav_item(5) != 0);
    CHECK(in(state(), "{\"id\":\"apps\",\"title\":\"Apps\",\"key\":\"f6\",\"active\":false,\"open\":false,\"rev\":"));
    KEY(KEY_F6);
    // D17: a host page like the others: the rail stays, the state has its screen, its rows and its legend
    CHECK(hc_nav().view == HCV_APPS && !hostui_test_apps_screen() && trx_host_nav_item(5) != 0);
    CHECK(in(state(), "\"screen\":\"apps\"") && in(state(), "\"title\":\"Apps\""));
    CHECK(in(state(), "\"key\":\"f6\",\"active\":true"));
    CHECK(in(state(), "\"id\":\"app:page\"") && in(state(), "\"ver\":\"0.1\""));
    CHECK(in(state(), "UP/DOWN select    RETURN open    <- back"));
    KEY(KEY_F1);
    CHECK(hc_nav().view == HCV_MENU);
    KEY(KEY_F6);
    KEY(KEY_ESCAPE);                                                          // the C64's left arrow
    CHECK(hc_nav().view == HCV_MENU);
    KEY(KEY_F6);
    // the last application goes while the page is up: the page closes, and the row with it
    rmtree("/SD/MultiCore/cores/apps");
    sh("mkdir -p '%s/SD/MultiCore/cores/apps'");
    look();
    CHECK(pump([] { return hc_nav().view == HCV_MENU; }));
    look();
    CHECK(!trx_host_nav_item(5) && !in(state(), "\"id\":\"apps\""));

    // S18: a newer one over an older one, with the question; no is no
    lay("page.u2a", APPS + "/page.u2a");
    look();
    CHECK(add("/SD/d16/page2.u2a").status == 200);
    passes(20);
    CHECK(in(state(), "page 0.1 is there already. Replace it with 0.2?"));
    answer("no");
    passes(100);
    CHECK(note_is("Not done. Nothing was changed.") && text_of((APPS + "/page.u2a").c_str()) == v1);
    CHECK(add("/SD/d16/page2.u2a").status == 200);
    passes(20);
    answer("yes");
    passes(100);
    CHECK(note_is("page 0.2 is in the apps folder. Start it with F6.") && text_of((APPS + "/page.u2a").c_str()) == v2);
    CHECK(!there((APPS + "/page2.u2a").c_str()));
    // the old copy under another file name is the one replaced
    sh("mv '%s/SD/MultiCore/cores/apps/page.u2a' '%s/SD/MultiCore/cores/apps/oldname.u2a'");
    look();
    CHECK(add("/SD/d16/page.u2a").status == 200);
    passes(20);
    answer("yes");
    passes(100);
    CHECK(text_of((APPS + "/oldname.u2a").c_str()) == v1 && !there((APPS + "/page.u2a").c_str()));
    // the file itself again
    CHECK(add(APPS + "/oldname.u2a").status == 200);
    passes(100);
    CHECK(note_is("page is in the apps folder already."));
    // not on the page: copied, and the note says so
    CHECK(add("/SD/d16/plain.u2a").status == 200);
    passes(100);
    CHECK(note_is("plain 0.1 is in the apps folder. It starts with its files, not from F6."));
    CHECK(add("/SD/d16/cores.u2a").status == 200);
    passes(100);
    CHECK(note_is("cores 0.1 is in the apps folder. It runs in cores only."));

    // S18: each refusal, nothing written
    refused("libx.u2a", "Not added: this is a library, not an application.");
    refused("junk.u2a", "Not added: this is not a valid application file.");
    refused("badname.u2a", "Not added: the name in the file is not 1 to 15 of a-z, 0-9 and _.");
    refused("reg.u2a", "Not added: registry is a part of the host.");
    refused("newb.u2a", "Not added: newb needs base 99.0, this host has 4.");
    CHECK(!there((APPS + "/libx.u2a").c_str()) && !there((APPS + "/junk.u2a").c_str()) && !there((APPS + "/newb.u2a").c_str()));
    put((APPS + "/a8.u2a").c_str(), 300, 1);
    look();
    refused("a8.u2a", "Not added: a8.u2a in the apps folder is another file.");
    sh("rm '%s/SD/MultiCore/cores/apps/a8.u2a'");
    for (int i = 0; i < 5; i++) lay(("a" + std::to_string(i) + ".u2a").c_str(), APPS + "/a" + std::to_string(i) + ".u2a");
    look();                                                                   // page, plain, cores and a0 .. a4: eight
    refused("a8.u2a", "Not added: 8 applications are there already.");
    CHECK(add("/SD/d16/page2.u2a").status == 200);                            // a replacement is always allowed
    passes(20);
    answer("yes");
    passes(100);
    CHECK(text_of((APPS + "/oldname.u2a").c_str()) == v2);

    hostapps_reset();
    os.join_all();
    setloc_set_pointer(SETM_FLASH, false, 0, "");
    rmtree("/SD/MultiCore");
    rmtree("/SD/d16");
}

extern bool g_rig_rc_pend;
extern std::set<std::string> g_rig_rc_seen;
extern int g_rig_rc_reads;
// T407 S6, S8: the screen while files are read in steps, the keys, leaving F5, the page's state, the cursor
static void t407_steps(void)
{
    char main_root[sizeof(g_root)];
    snprintf(main_root, sizeof(main_root), "%s", g_root);
    printf("-- T407 S6, S8: F5 while the cores are read\n");
    dl_tree();
    snprintf(g_root, sizeof(g_root), "%.390s_dl", main_root);
    put("/SD/cores/vc20.cor", 300, 1);
    fresh(DLCFG);
    f5_read();
    KEY(KEY_F1);
    g_rig_rc_pend = true;
    g_rig_rc_seen.clear();
    g_rig_rc_reads = 0;
    static HcDlView v;
    hostui_test_key(KEY_F5);                          // no pass of the main loop yet: nothing is read
    hc_dl_view(&v);
    CHECK(v.state == HDL_LIST && v.prog_n == 0);                                     // before half a second: no bar
    g_bench_ticks += 200;
    hc_dl_view(&v);
    const int total = v.prog_n;
    CHECK(total > 0 && v.prog_k == 1 && strstr(v.sub, "reading core 1 of "));
    CHECK(in(GETR("/v1/list/cores"), "\"cores\":{\"k\":"));
    const int sel = v.sel;
    hostui_test_key(KEY_DOWN);
    hc_dl_view(&v);
    CHECK(v.sel == sel + 1);                                                         // the keys work
    KEY(KEY_UP);
    KEY(KEY_F1);                                                                     // leaving F5 stops the steps
    const int reads = g_rig_rc_reads;
    passes(300);
    CHECK(!hc_dl_link() && g_rig_rc_reads == reads);
    g_rig_rc_seen.clear();
    at_core("amiga1200@0");
    hc_dl_view(&v);
    const std::string on = v.row[v.sel - v.first].name;
    CHECK(v.prog_n == 0 || v.prog_k >= 1);
    for (int i = 0; i < 200 && hc_dl_link(); i++) { }   // what the main loop's dl_link_pass calls while no key is near
    hc_dl_view(&v);
    CHECK(g_rig_rc_reads > reads && v.prog_n == 0 && !strstr(v.sub, "reading core"));
    CHECK(on == v.row[v.sel - v.first].name);                                        // S6: the cursor stays on its entry
    CHECK(!in(GETR("/v1/list/cores"), "\"cores\":{\"k\":"));
    KEY(KEY_F1);
    g_rig_rc_pend = false;
    snprintf(g_root, sizeof(g_root), "%s", main_root);
    dl_tree();                                        // the later parts find the tree as it was made
    fresh();
}

int main(int argc, char **argv)
{
    test_use_part_50t();
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (argc < 3) return 2;
    snprintf(g_root, sizeof(g_root), "%s", argv[2]);
    g_bodies = fopen((std::string(argv[1]) + "/bodies.txt").c_str(), "wb");
    static const WebFs fs = { hostfs_media, slow_page, hostfs_why, 0, 0 };
    webapi_set_fs(&fs);
    static const WebFileEnv fenv = { hostfs_fo(), no_private, nop, nop, 0, 0 };
    webfile_set_env(&fenv);
    sh("rm -rf '%s_dl0'; cp -a '%s_dl' '%s_dl0'");                     // the registry's tree as it was made, for the part of W3
    if (argc > 3) { hostui_test_api_loop(true); if (!strcmp(argv[3], "repair")) repair(); else if (!strcmp(argv[3], "w3")) { by_key_and_call(); netdrives(); effects(); } else asking(); printf("test_hostops: %d checks, %d failed\n", checks, fails); return fails != 0; }      // the controls of S4
    lists();
    operations();
    update();
    t407_steps();
    slow();
    hostui_test_api_loop(true);         // from here a request waits for the main loop's own passes
    questions();
    t393();                            // early: the later parts leave pages open (Setup)
    t403();
    t414();
    wifi();
    asking();
    repair();
    install();
    beside();
    w3();
    by_key_and_call();
    netdrives();
    effects();
    apps(std::string(argv[1]) + "/apps");            // last: the applications' files take the place of the host's file system
    apps_d16(std::string(argv[1]) + "/apps");
    fclose(g_bodies);
    printf("test_hostops: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
