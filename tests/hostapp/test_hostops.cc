// T389 W1: the host's operations, lists and states over HTTP, with the real screen, model and service underneath (the rig of the render bench): every request goes through webnet_serve
// and the one door (UD_OP). Every answer is written to <out>/bodies.txt, one a line; the caller reads each as JSON.
//   test_hostops <out> <tree of render/mktree.py>
#include "fw_part.h"
#include "host_rig.h"
#include "host_core_dl.h"
#include "host_core_nav.h"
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
#include <sys/stat.h>
#include <unistd.h>

extern void hostui_test_init(const char *cfgtext);
extern int hostui_test_cfg_n(void);
extern int hostui_test_cfg_def(void);
extern const char *hostui_test_cfg_path(int i);
extern void hostui_test_api_init(void);
extern void hostui_test_api_stall(bool on);
extern int hostui_test_api_pass(void);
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
    CHECK(r->nops() == 22 && r->nstates() == 16);
    for (int i = 0; i < r->nops(); i++) {                                     // S1: every operation is described
        const Resp one = GETR(std::string("/v1/ops/") + r->op_at(i)->name);
        CHECK(one.status == 200 && in(o, r->op_at(i)->name) && in(one, "\"title\":\"") && in(one, "\"help\":\"") && (in(one, "\"word\":\"/") || in(one, "\"word\":\"!")));
    }
    CHECK(GETR("/v1/ops/no.such").status == 404 && OP("no.such").status == 404);
    o = GETR("/v1/info");
    CHECK(o.status == 200 && in(o, "\"api\":2") && in(o, "\"app\":\"host\"") && in(o, "\"ops\":22"));

    o = GETR("/v1/state");
    CHECK(o.status == 200 && in(o, "host.version") && in(o, "\"menu.entries\"") && in(o, "question.open"));
    CHECK(in(GETR("/v1/state/menu.auto"), "TRX64 Ultimate (C64)") && in(GETR("/v1/state/menu.entries"), "\"3\""));
    CHECK(GETR("/v1/state/no.such").status == 404);
    o = GETR("/v1/list");
    for (const char *n : { "menu", "media", "files", "cores", "registry", "netdrives", "roms", "configs", "wifi", "settings" }) CHECK(in(o, (std::string("\"") + n + "\"").c_str()));
    CHECK(GETR("/v1/list/no.such").status == 404);

    // S1: one writer: what a list has is, byte for byte, in the page's own address
    o = GETR("/v1/list/menu");
    CHECK(o.status == 200 && count(items(o), "\"id\":") == hostui_test_cfg_n() && in(GETR("/v1/web/menu"), items(o).c_str()) && in(o, ("\"auto\":\"" + id_of(0) + "\"").c_str()));
    CHECK(count(items(GETR("/v1/list/menu?from=2")), "\"id\":") == 1);
    o = GETR("/v1/list/media");
    CHECK(o.status == 200 && in(o, "SD") && in(GETR("/v1/web/fs/volumes"), items(o).c_str()));
    o = GETR("/v1/list/files?path=/Usb0/many");
    CHECK(o.status == 200 && in(o, "m1.cor") && in(GETR("/v1/web/fs/list?path=/Usb0/many"), items(o).c_str()));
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
    CHECK(o.status == 200 && in(o, "\"state\":\"") && in(GETR("/v1/web/registry"), items(o).c_str()));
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
    CHECK(o.status == 200 && in(o, "\"settings.boot\"") && in(GETR("/v1/web/settings"), items(o).c_str()));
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
    loop(true);
    kb_push(KEY_RETURN);
    loop();
    CHECK(hostui_test_cfg_n() == 1 && !hostui_test_job_active() && !in(GETR("/v1/state/question.open"), "Remove"));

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
    for (int i = 0; i < 5 && hostui_test_job_active(); i++) { kb_push(KEY_ESCAPE); loop(true); }
    CHECK(!hostui_test_job_active() && fl->writes == 0 && hostui_test_up_writes() == w);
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
    CHECK(OP("files.delete", "{\"path\":\"/Usb0/w2/del.bin\"}").status == 202 && hostui_test_job_active() && ANSWER("choice", "yes"));
    passes(50);
    CHECK(!there("/Usb0/w2/del.bin") && OP("files.delete", "{\"path\":\"/Usb0/w2/del.bin\"}").status == 404 && OP("files.delete", "{\"path\":\"/Usb0/w2\"}").status == 409);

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
    CHECK(in(r, "Where do the cores go?") && in(r, "\"id\":\"Usb0\"") && ANSWER("choice", "Usb0"));
    passes(200);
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

int main(int argc, char **argv)
{
    test_use_part_50t();
    setvbuf(stdout, NULL, _IOLBF, 0);
    if (argc < 3) return 2;
    snprintf(g_root, sizeof(g_root), "%s", argv[2]);
    g_bodies = fopen((std::string(argv[1]) + "/bodies.txt").c_str(), "wb");
    static const WebFs fs = { hostfs_media, slow_page, hostfs_why, hostapi_web_read, 0, 0 };
    webapi_set_fs(&fs);
    static const WebFileEnv fenv = { hostfs_fo(), no_private, nop, nop, 0, 0 };
    webfile_set_env(&fenv);
    if (argc > 3) { hostui_test_api_loop(true); if (!strcmp(argv[3], "repair")) repair(); else asking(); printf("test_hostops: %d checks, %d failed\n", checks, fails); return fails != 0; }      // the controls of S4
    lists();
    operations();
    update();
    slow();
    hostui_test_api_loop(true);         // from here a request waits for the main loop's own passes
    questions();
    wifi();
    asking();
    repair();
    install();
    beside();
    fclose(g_bodies);
    printf("test_hostops: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
