// The host application's routes on the shared transport (T192.1 Q5, S19): every route of the T106 web UI answers with the status and the body shape it had on
// Gideon's HTTPServer, and /v1/ws speaks `hello`. The requests are raw bytes through the same reader the board's sockets feed.
#include "webnet.h"
#include "webui.h"
#include "webpkg.h"
#include "webapi.h"
#include "hostreport_live.h"
#include "videomode.h"
#include "wsproto.h"
#include "webfile.h"
#include "web_ramfs.h"
#include "uic.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <string>

static int checks, fails;
static bool g_nomem;                                       // M6: the allocator of what a request makes (netalloc.h) fails while this is set
extern "C" void *webnet_test_alloc(size_t n) { return g_nomem ? 0 : malloc(n); }
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

// the report's board side, replaced: one text, the maker held until released
static bool g_held;
static int g_released;
static const char g_report[] = "TRX64 host bug report\nsection one\n";
const char *hostreport_make(const WebSnapshot *, int *len)
{
    if (g_held) return 0;
    g_held = true;
    *len = (int)strlen(g_report);
    return g_report;
}
void hostreport_release(void) { g_held = false; g_released++; }
uint32_t hostreport_fattime(bool *valid) { *valid = true; return ((2026 - 1980) << 25) | (10 << 21) | (30 << 16) | (14 << 11) | (5 << 5) | 5; }

static WebSnapshot snap(void)
{
    WebSnapshot s;
    memset(&s, 0, sizeof(s));
    snprintf(s.app, sizeof(s.app), "6a20094");
    snprintf(s.ip, sizeof(s.ip), "192.168.2.44");
    s.net = true; s.usb = true; s.sd = true;
    snprintf(s.media, sizeof(s.media), "Usb1, Sd");
    s.vid_sys = VID_SYS_PAL50;
    s.vid_hdmi = VID_HDMI_1080P;
    s.vid_mask = 0x0007;                    // T164: the screen names 576p, 720p and 1080p at 50 Hz
    s.vid_def = -1;
    s.boot = BOOT_AUTO;
    s.def = 0;
    s.n = 2;
    snprintf(s.name[0], WEB_NAME_MAX, "TRX64 Ultimate <C64>");
    snprintf(s.path[0], WEB_PATH_MAX, "/Usb1/cores/trx64.cor");
    snprintf(s.state[0], 16, "ok");
    s.startable[0] = true;
    snprintf(s.name[1], WEB_NAME_MAX, "Atari 800 XL");
    snprintf(s.path[1], WEB_PATH_MAX, "/Usb1/cores/atari800.cor");
    snprintf(s.state[1], 16, "missing");
    s.startable[1] = false;
    return s;
}


struct Resp {
    int n;
    bool ws;
    int status;
    std::string head, body;
    std::string hdr(const char *name) const
    {
        size_t p = head.find(std::string("\r\n") + name + ": ");
        if (p == std::string::npos) return "";
        p += 4 + strlen(name);
        return head.substr(p, head.find("\r\n", p) - p);
    }
};

static char out[65536];                     // the page with its head; the board has more (webui.cc cfg.out_max: WEB_PAGE_MAX or the report)

static const char *g_peer = "";
static Resp ask(const std::string &raw, int cap = sizeof(out))
{
    Resp r;
    HttpReq q;
    http_init(&q);
    snprintf(q.peer, sizeof(q.peer), "%s", g_peer);
    http_feed(&q, raw.data(), (int)raw.size());
    r.ws = false;
    r.n = q.state == HS_READY ? webnet_serve(q, out, cap, &r.ws) : webnet_serve_bad(q, out, cap);
    r.status = 0;
    if (r.n > 0) {
        std::string all(out, r.n);
        size_t e = all.find("\r\n\r\n");
        r.head = all.substr(0, e);
        r.body = all.substr(e + 4);
        r.status = atoi(all.c_str() + 9);
    }
    return r;
}

static std::string get(const char *path) { return std::string("GET ") + path + " HTTP/1.1\r\nHost: x\r\n\r\n"; }
static std::string post(const char *path, const char *body)
{
    char cl[32];
    snprintf(cl, sizeof(cl), "%d", (int)strlen(body));
    return std::string("POST ") + path + " HTTP/1.1\r\nHost: x\r\nContent-Length: " + cl + "\r\n\r\n" + body;
}

static std::string g_tok;
static std::string postt(const char *path, const char *body)
{
    char cl[32];
    snprintf(cl, sizeof(cl), "%d", (int)strlen(body));
    return std::string("POST ") + path + " HTTP/1.1\r\nHost: x\r\nX-Trx-Token: " + g_tok + "\r\nContent-Length: " + cl + "\r\n\r\n" + body;
}

static std::string gett(const std::string &path)
{
    return "GET " + path + " HTTP/1.1\r\nHost: x\r\nX-Trx-Token: " + g_tok + "\r\n\r\n";
}

// the media of the page's reads: a stand-in for hostfs (webapi.h's seam)
static int fs_media(HostDirEntry *out, int max)
{
    memset(out, 0, 2 * sizeof(*out));
    snprintf(out[0].name, sizeof(out[0].name), "SD");
    snprintf(out[1].name, sizeof(out[1].name), "Flash");
    return max < 2 ? max : 2;
}
// a folder of 1000 entries: f0000.bin is a folder, the rest files, in the order of the host's listing; the page starts after the cursor
static int fs_page(const char *path, const char *after, bool after_dir, HostPageEntry *out, int n, int *total)
{
    if (strncmp(path, "/SD", 3)) {
        return -1;
    }
    if (!strcmp(path, "/SD/damaged")) {                      // one entry was read, then the folder broke (hostpage_part)
        memset(&out[0], 0, sizeof(out[0]));
        snprintf(out[0].name, sizeof(out[0].name), "ok.prg");
        *total = 1;
        return -2;
    }
    const int all = 1000;
    int got = 0;
    for (int i = 0; i < all && got < n; i++) {
        char name[32];
        snprintf(name, sizeof(name), "f%04d.bin", i);
        const bool dir = i == 0;
        if (after[0] && !(dir != after_dir ? after_dir : strcasecmp(name, after) > 0)) continue;
        memset(&out[got], 0, sizeof(out[got]));
        snprintf(out[got].name, sizeof(out[got].name), "%s", name);
        out[got].size = (uint32_t)i;
        out[got].dir = dir;
        got++;
    }
    *total = all;
    return got;
}
static void fs_why(const char *, char *out, int n) { snprintf(out, n, "Nothing there."); }
static bool fs_icon(const char *path, uint8_t *out, uint32_t *tag)
{
    *tag = 0xabcd1234u;
    if (strstr(path, "atari")) return false;                // no icon part in that file
    for (int i = 0; i < 2048; i++) out[i] = (uint8_t)(i * 5);
    return true;
}
static bool g_model_busy;
static bool fs_model(int kind, const char *query, char *out, int cap, int *status, int *n)
{
    if (g_model_busy) { *status = 503; return false; }
    *status = 200;
    *n = snprintf(out, cap, "{\"kind\":%d,\"q\":\"%s\"}", kind, query);
    return true;
}
static const WebFs g_webfs = { fs_media, fs_page, fs_why, fs_model, fs_icon, 0 };

// ---- the UI service behind /v1/ui/ (T192 D21): a minimal domain, the real uicore ------------------------------------------------------------------
static uint32_t u_t = 100;
static std::string u_file;
static bool u_have;
static uint32_t u_now(void *) { return u_t; }
static void u_nop(void *) { }
static UicService u_svc;
static char u_snapbuf[4096];
static void u_pump(void);
static void u_sleep(void *, int ms) { u_t += ms; u_pump(); }
static bool u_ui(void *) { return true; }
static int u_ent(void *, uint8_t *o, int n) { for (int i = 0; i < n && i < 16; i++) o[i] = (uint8_t)(i * 3 + 7); return n < 16 ? n : 16; }
static bool u_bad;
static int u_load(void *, char *b, int c) { if (u_bad) return UIC_FILE_BAD; if (!u_have) return -1; int n = (int)u_file.size(); if (n > c) n = c; memcpy(b, u_file.data(), n); return n; }
static bool u_save(void *, const char *b, int n) { u_file.assign(b, n); u_have = true; return true; }
static int u_rm(void *) { const int r = u_have; u_have = false; return r; }
struct UDom : UicDomain {
    bool pending = false, removed = false;
    int row = -1;
    const char *app() override { return "host"; }
    const char *keys_owner() override { return "menu"; }
    void snapshot(UicW &w) override { w.ks("screen", "menu"); }
    void intent(const UicIntent &in, UicReply *r) override {
        if (in.kind == UD_OP && !strcmp(in.item, "entry.remove")) {          // the host's destructive op: asks, the answer runs it (hostdomain.cc does the same)
            row = atoi(in.target + 1);
            UicQuestion q;
            memset(&q, 0, sizeof(q));
            snprintf(q.text, sizeof(q.text), "Remove this entry from the boot menu? Row %d", row);
            q.destructive = true;
            pending = true;
            uic_ask(&u_svc, q, r->q);
            r->r = UR_ASKED;
            return;
        }
        r->r = UR_TAKEN;
    }
    bool question(UicQuestion *q) override {
        if (!pending) return false;
        snprintf(q->text, sizeof(q->text), "Remove this entry from the boot menu? Row %d", row);
        q->destructive = true;
        return true;
    }
    void answer(const char *c) override { pending = false; if (!strcmp(c, "yes")) removed = true; }
};
static UDom u_dom;
UicService *g_pump_svc = &u_svc;
static void u_pump(void) { uic_service(g_pump_svc); }


// T360 A (T200 S2): a board that asks. The first request makes a question with a code, nothing is handed out before a yes, a no or a silence refuses, another asker waits, only
// the asker with the same secret gets the token (once), and "remove all web access" makes every browser ask again.
struct ADom : UDom {
    bool asked = false;
    std::string code;
    bool grant_asks() override { return true; }
    bool can = true;
    std::string from;
    bool grant_begin(const char *c, const char *f) override { if (!can) return false; asked = true; code = c; from = f; return true; }
    void grant_end() override { asked = false; }
};
static void grant_flow(void)
{
    static ADom d;
    static UicService svc;
    static char snapbuf[4096];
    UicPort port;
    memset(&port, 0, sizeof(port));
    port.now_ms = u_now; port.lock = u_nop; port.unlock = u_nop; port.sleep_ms = u_sleep; port.on_ui_task = u_ui; port.entropy = u_ent;
    port.file_load = u_load; port.file_save = u_save; port.file_remove = u_rm;
    u_have = false;
    u_file.clear();
    uic_init(&svc, &port, &d, snapbuf, sizeof(snapbuf));
    webnet_set_service(&svc);
    // u_pump drives u_svc: point it at this one for the flow
    extern UicService *g_pump_svc;
    g_pump_svc = &svc;
    Resp r = ask(get("/v1/ui/hello"));
    CHECK(r.body.find("\"asks\":true") != std::string::npos && r.body.find("\"grant\":true") != std::string::npos);
    r = ask(post("/v1/ui/grant", ""));
    CHECK(r.status == 400 && !d.asked && !u_have);                       // no secret: nothing is asked and nothing is given
    r = ask(post("/v1/ui/grant", "{\"secret\":\"short\"}"));
    CHECK(r.status == 400 && !d.asked);
    r = ask(post("/v1/ui/grant", "{\"secret\":\"asker-one-secret1\"}"));
    CHECK(r.status == 400);                                              // a dash is no letter or digit
    r = ask(post("/v1/ui/grant", "{\"secret\":\"askerOne12345\"}"));
    CHECK(r.status == 202 && d.asked && d.code.size() == 4 && r.body.find("\"code\":\"" + d.code + "\"") != std::string::npos && !u_have);
    r = ask(post("/v1/ui/grant", "{\"secret\":\"askerOne12345\"}"));
    CHECK(r.status == 202 && !u_have);                                   // the same asker polls: still asked
    r = ask(post("/v1/ui/grant", "{\"secret\":\"askerTwo12345\"}"));
    CHECK(r.status == 503 && !u_have);                                   // another asker waits
    uic_grant_result(&svc, d.code.c_str(), false);                                       // no at the board
    r = ask(post("/v1/ui/grant", "{\"secret\":\"askerTwo12345\"}"));
    CHECK(r.status == 503 && r.body.find("ask again in 10 seconds") != std::string::npos);   // the same device with another secret: no word about the answer, and a pause after the refusal
    r = ask(post("/v1/ui/grant", "{\"secret\":\"askerOne12345\"}"));
    CHECK(r.status == 403 && !u_have);
    r = ask(post("/v1/ui/grant", "{\"secret\":\"askerOne12345\"}"));
    CHECK(r.status == 503);                                              // ... which holds for the first one too
    d.asked = false;
    u_t += 10000;
    // a yes
    r = ask(post("/v1/ui/grant", "{\"secret\":\"askerThree123\"}"));
    CHECK(r.status == 202 && d.asked);
    uic_grant_result(&svc, d.code.c_str(), true);
    r = ask(post("/v1/ui/grant", "{\"secret\":\"someoneElse123\"}"));
    CHECK(r.status == 403 && r.body.find("\"token\"") == std::string::npos);   // a token exists: nobody else gets it
    r = ask(post("/v1/ui/grant", "{\"secret\":\"askerThree123\"}"));
    size_t at = r.body.find("\"token\":\"");
    CHECK(r.status == 200 && at != std::string::npos && u_have);
    std::string tok = r.body.substr(at + 9, 32);
    CHECK(u_file.substr(0, 32) == tok);
    r = ask(post("/v1/ui/grant", "{\"secret\":\"askerThree123\"}"));
    CHECK(r.status == 202 && r.body.find(tok) == std::string::npos);                  // the token was given once: another request asks the board again
    uic_grant_result(&svc, d.code.c_str(), false);
    r = ask("GET /v1/ui/state HTTP/1.1\r\nHost: x\r\nAuthorization: Bearer " + tok + "\r\n\r\n");
    CHECK(r.status == 200);
    // remove all web access
    CHECK(uic_revoke(&svc) == UIC_REVOKE_DONE && !u_have);
    r = ask("GET /v1/ui/state HTTP/1.1\r\nHost: x\r\nAuthorization: Bearer " + tok + "\r\n\r\n");
    CHECK(r.status == 401);
    r = ask(post("/v1/ui/grant", "{\"secret\":\"askerFour1234\"}"));
    CHECK(r.status == 503);                                              // this device was refused a moment ago
    u_t += 10000;
    r = ask(post("/v1/ui/grant", "{\"secret\":\"askerFour1234\"}"));
    CHECK(r.status == 202);                                              // everybody asks again
    uic_grant_result(&svc, d.code.c_str(), false);
    // review 1: the answer is for the code that was on the screen, in its time, and a device that was refused waits longer every time while another one may ask
    const uint32_t T = u_t += 3000000;
    (void)T;
    g_peer = "192.0.2.7";
    r = ask(post("/v1/ui/grant", "{\"secret\":\"deviceSeven77\"}"));
    CHECK(r.status == 202 && d.from == "192.0.2.7");
    const std::string first = d.code;
    u_t += 61000;
    uic_service(&svc);
    r = ask(post("/v1/ui/grant", "{\"secret\":\"deviceSeven77\"}"));
    CHECK(r.status == 202);                                              // a second of grace after the board's 60
    u_t += 2000;
    uic_service(&svc);
    CHECK(!d.asked);                                                     // over, without anybody asking again: the board takes the question away
    uic_grant_result(&svc, first.c_str(), true);
    r = ask(post("/v1/ui/grant", "{\"secret\":\"deviceSeven77\"}"));
    CHECK(r.status == 403 && !u_have);                                   // a late yes gives nothing
    g_peer = "192.0.2.8";
    r = ask(post("/v1/ui/grant", "{\"secret\":\"deviceEight88\"}"));
    CHECK(r.status == 202 && d.from == "192.0.2.8" && d.code != first);  // the pause is the other device's
    uic_grant_result(&svc, first.c_str(), true);                         // the RETURN for the first code, pressed when the second one had taken its place
    r = ask(post("/v1/ui/grant", "{\"secret\":\"deviceEight88\"}"));
    CHECK(r.status == 202 && !u_have);
    uic_grant_result(&svc, d.code.c_str(), true);
    r = ask(post("/v1/ui/grant", "{\"secret\":\"deviceEight88\"}"));
    CHECK(r.status == 200 && u_have);
    g_peer = "192.0.2.7";
    for (uint32_t pause = 10000, k = 0; k < 8; k++) {                    // 10 s (the question nobody answered), 20, 40 ... at most 600 s
        u_t += pause - 200;
        r = ask(post("/v1/ui/grant", "{\"secret\":\"deviceSeven77\"}"));
        if (k) CHECK(r.status == 503);
        u_t += 1000;
        r = ask(post("/v1/ui/grant", "{\"secret\":\"deviceSeven77\"}"));
        CHECK(r.status == 202);
        uic_grant_result(&svc, d.code.c_str(), false);
        CHECK(ask(post("/v1/ui/grant", "{\"secret\":\"deviceSeven77\"}")).status == 403);
        pause = pause * 2 > 600000 ? 600000 : pause * 2;
    }
    g_peer = "";
    CHECK(uic_revoke(&svc) == UIC_REVOKE_DONE && !u_have);
    u_t += 3000000;
    d.can = false;                                                       // a board that asks and cannot now: no token unasked
    r = ask(post("/v1/ui/grant", "{\"secret\":\"askerFive12345\"}"));
    CHECK(r.status == 503 && !u_have);
    d.can = true;
    u_bad = true;                                                        // the token file cannot be read: no new token over it, and the one in memory stays
    r = ask(post("/v1/ui/grant", "{\"secret\":\"askerFive12345\"}"));
    CHECK(r.status == 503 && r.body.find("cannot be read") != std::string::npos);
    u_bad = false;
    g_pump_svc = &u_svc;
    webnet_set_service(0);
}

static void upload_flow(void);
static void ui_routes(void)
{
    UicPort port;
    memset(&port, 0, sizeof(port));
    port.now_ms = u_now; port.lock = u_nop; port.unlock = u_nop; port.sleep_ms = u_sleep; port.on_ui_task = u_ui; port.entropy = u_ent;
    port.file_load = u_load; port.file_save = u_save; port.file_remove = u_rm;
    uic_init(&u_svc, &port, &u_dom, u_snapbuf, sizeof(u_snapbuf));
    webnet_set_service(&u_svc);
    CHECK(webnet_service() == &u_svc);
    // the routes of before the service stay open, with no token
    Resp r = ask(get("/v1/status"));
    CHECK(r.status == 200);
    r = ask(get("/"));
    CHECK(r.status == 200 && r.hdr("Content-Type") == "text/html; charset=utf-8");
    // the service's: hello is public, state needs the token, grant hands it out once
    r = ask(get("/v1/ui/hello"));
    CHECK(r.status == 200 && r.body.find("\"app\":\"host\"") != std::string::npos && r.body.find("\"grant\":true") != std::string::npos);
    r = ask(get("/v1/ui/state"));
    CHECK(r.status == 401);
    r = ask(post("/v1/ui/grant", ""));
    CHECK(r.status == 200);
    size_t at = r.body.find("\"token\":\"");
    CHECK(at != std::string::npos);
    std::string tok = r.body.substr(at + 9, 32);
    CHECK(tok.size() == 32 && u_have && u_file.substr(0, 32) == tok);
    g_tok = tok;
    r = ask(post("/v1/ui/grant", ""));
    CHECK(r.status == 403);
    r = ask(get("/v1/ui/state"));
    CHECK(r.status == 401);
    r = ask(get(("/v1/ui/state?t=" + tok).c_str()));
    CHECK(r.status == 200 && r.body.find("\"screen\":\"menu\"") != std::string::npos && r.body.find("\"app\":\"host\"") != std::string::npos);
    r = ask("GET /v1/ui/state HTTP/1.1\r\nHost: x\r\nAuthorization: Bearer " + tok + "\r\n\r\n");
    CHECK(r.status == 200);
    r = ask("GET /v1/ui/state HTTP/1.1\r\nHost: x\r\nX-Trx-Token: " + tok + "\r\n\r\n");
    CHECK(r.status == 200);
    r = ask(post(("/v1/ui/intent?t=" + tok).c_str(), "{\"do\":\"key\",\"key\":\"f1\"}"));
    CHECK(r.status == 200 && r.body.find("\"r\":\"taken\"") != std::string::npos);
    r = ask(post("/v1/ui/intent", "{\"do\":\"key\",\"key\":\"f1\"}"));
    CHECK(r.status == 401);                                              // no token, no intent
    // the socket: the upgrade of /v1/ui/ws needs the token, the old /v1/ws does not
    std::string up = "GET /v1/ui/ws HTTP/1.1\r\nHost: x\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n";
    r = ask(up);
    CHECK(!r.ws && r.status == 401);
    std::string up2 = up;
    up2.replace(up2.find("/v1/ui/ws"), 9, ("/v1/ui/ws?t=" + tok).c_str());
    r = ask(up2);
    CHECK(r.ws && r.status == 101);
    {                                                                    // "Remove all web access" between the token check and the claim of the same socket: that socket does not live on
        WebnetPage first, between, after;
        webnet_page_claim(&first);                                       // the upgrade above
        CHECK(!webnet_page_gone(&first));
        r = ask(up2);
        CHECK(r.ws && r.status == 101);                                  // the token was checked ...
        webnet_drop_pages();                                             // ... the web access is removed here ...
        webnet_page_claim(&between);                                     // ... and the socket claims the page
        CHECK(webnet_page_gone(&between));
        r = ask(up2);                                                    // (the bench's token is still valid): a socket whose check came after the removal lives
        webnet_page_claim(&after);
        CHECK(r.ws && !webnet_page_gone(&after));
    }
    up2 = up;
    up2.replace(up2.find("/v1/ui/ws"), 9, "/v1/ws");
    r = ask(up2);
    CHECK(r.ws && r.status == 101);
    // a session of the socket: hello, the snapshot, then intents
    UicClient *c = webnet_ui_open();
    CHECK(c != 0);
    char m[2048];
    int n = webnet_ui_next(c, m, sizeof(m));
    CHECK(n > 0 && std::string(m, n).find("\"t\":\"hello\"") != std::string::npos);
    n = webnet_ui_handle(c, "{\"do\":\"key\",\"key\":\"f3\"}", 27, m, sizeof(m));
    CHECK(n > 0 && std::string(m, n).find("\"r\":\"taken\"") != std::string::npos);
    CHECK(!webnet_ui_done(c));
    webnet_ui_close(c);
    // T360 D14: one page at a time: the newest claim wins, the page before is told once and gone; a claim by the same page again is its own (a reconnect) and takes the page back
    {
        WebnetPage a, b;
        char m[64];
        webnet_page_claim(&a);
        CHECK(webnet_page_next(&a, m, sizeof(m)) == 0 && !webnet_page_gone(&a));
        webnet_page_claim(&b);
        CHECK(webnet_page_next(&b, m, sizeof(m)) == 0 && !webnet_page_gone(&b));          // the newest is not told
        int n = webnet_page_next(&a, m, sizeof(m));
        CHECK(n > 0 && std::string(m, n) == "{\"t\":\"taken\"}" && webnet_page_gone(&a));
        CHECK(webnet_page_next(&a, m, sizeof(m)) == 0);                                  // once
        webnet_page_claim(&a);                                                           // "Use it here": a new session of the first page
        CHECK(webnet_page_next(&a, m, sizeof(m)) == 0 && !webnet_page_gone(&a));
        n = webnet_page_next(&b, m, sizeof(m));
        CHECK(n > 0 && webnet_page_gone(&b));
        CHECK(!webnet_page_gone(&a));                                                    // the web access is removed at the board: the open page ends without being told of another device
        webnet_drop_pages();
        CHECK(webnet_page_next(&a, m, sizeof(m)) == 0 && webnet_page_gone(&a));
        webnet_page_claim(&a);
        CHECK(!webnet_page_gone(&a));
    }
    // D19a on the T106 page: the remove form asks, nothing runs before Yes; the page shows the question with Yes / No that answer it
    {
        WebCmd none;
        r = ask(postt("/v1/menu/remove", "index=1"));
        CHECK(r.status == 202 && r.body.find("nothing is removed before Yes") != std::string::npos);
        CHECK(r.hdr("Content-Type") == "application/json" && r.body.find("\"question\":\"Remove this entry from the boot menu? Row 1\"") != std::string::npos);
        CHECK(!u_dom.removed && u_dom.pending);                          // asked, nothing removed
        CHECK(!web_take(&none));                                         // and no command waits in the page's mailbox
        size_t qa = r.body.find("\"q\":\"");
        CHECK(qa != std::string::npos);
        std::string qid = r.body.substr(qa + 5, r.body.find('"', qa + 5) - (qa + 5));
        r = ask(get("/v1/status"));                                      // the JSON shows the open question on any later view
        CHECK(r.status == 200 && r.body.find("\"question\":{") != std::string::npos);
        r = ask(postt("/v1/answer", ("q=" + qid + "&choice=maybe").c_str()));
        CHECK(r.status == 400);
        r = ask(postt("/v1/answer", "q=q999&choice=yes"));
        CHECK(r.status == 409 && !u_dom.removed);                        // not the page's question
        r = ask(postt("/v1/answer", ("q=" + qid + "&choice=no").c_str()));
        CHECK(r.status == 200 && r.body.find("answered: no") != std::string::npos);
        CHECK(!u_dom.removed && !u_dom.pending);                         // no: intact
        r = ask(get("/v1/status"));
        CHECK(r.body.find("\"question\":{") == std::string::npos);        // the question is gone
        r = ask(postt("/v1/answer", ("q=" + qid + "&choice=yes").c_str()));
        CHECK(r.status == 409 && !u_dom.removed);                        // a late answer does nothing
        r = ask(postt("/v1/menu/remove", "index=9"));
        CHECK(r.status == 400);
        r = ask(postt("/v1/menu/remove", "index=0"));
        CHECK(r.status == 202 && !u_dom.removed);
        qa = r.body.find("\"q\":\"");
        qid = r.body.substr(qa + 5, r.body.find('"', qa + 5) - (qa + 5));
        r = ask(postt("/v1/answer", ("q=" + qid + "&choice=yes").c_str()));
        CHECK(r.status == 200 && u_dom.removed);                         // yes: removed
        // the JSON of the page's facts names the open question too
        u_dom.removed = false;
        r = ask(postt("/v1/menu/remove", "index=1"));
        r = ask(get("/v1/status"));
        CHECK(r.body.find("\"question\":{") != std::string::npos);
    }
    // T360 A (T200 S1): every route that changes the board refuses without the token (401, nothing changed) and works with it; a request of another site is 403 with or without it
    {
        const char *chg[] = { "/v1/boot", "/v1/menu/remove", "/v1/default", "/v1/video", "/v1/answer", "/v1/powercycle", "/v1/ui/intent", "/v1/web/anything" };
        for (unsigned i = 0; i < sizeof(chg) / sizeof(chg[0]); i++) {
            r = ask(post(chg[i], "index=0&hdmi=0&q=q1&choice=no"));
            CHECK(r.status == 401 && r.body.find("access token") != std::string::npos);
            r = ask(std::string("POST ") + chg[i] + " HTTP/1.1\r\nHost: x\r\nOrigin: http://evil.example\r\nX-Trx-Token: " + tok + "\r\nContent-Length: 0\r\n\r\n");
            CHECK(r.status == 403);
            r = ask(std::string("POST ") + chg[i] + " HTTP/1.1\r\nHost: x\r\nSec-Fetch-Site: cross-site\r\nX-Trx-Token: " + tok + "\r\nContent-Length: 0\r\n\r\n");
            CHECK(r.status == 403);
        }
        r = ask(std::string("POST /v1/video HTTP/1.1\r\nHost: x\r\nOrigin: http://x\r\nX-Trx-Token: ") + tok + "\r\nContent-Length: 6\r\n\r\nhdmi=9");
        CHECK(r.status != 401 && r.status != 403);                       // the page's own origin with the token passes the guard
        r = ask(get("/v1/report"));
        CHECK(r.status == 401);                                          // the log needs the token
        for (const char *w : { "/v1/web/menu", "/v1/web/fs/volumes", "/v1/web/fs/list?path=/SD", "/v1/web/anything" }) {
            CHECK(ask(get(w)).status == 401);                            // so do the page's reads (they list files)
            CHECK(ask(std::string("GET ") + w + " HTTP/1.1\r\nHost: x\r\nOrigin: http://evil.example\r\nX-Trx-Token: " + tok + "\r\n\r\n").status == 403);
        }
        r = ask(get("/v1/status"));
        CHECK(r.status == 200);                                          // the open read-only facts stay
        // review 4: a '?' or '#' that came percent-encoded is no way round the token, and no path at all
        for (const char *w : { "/v1/report%3Fx", "/v1/report%3fx=1", "/v1/report%23x", "/v1/web/menu%3Fx", "/%3F", "/v1/status%3F" }) {
            r = ask(get(w));
            CHECK(r.status == 400 && r.body.find("TRX64 host") == std::string::npos);
            CHECK(ask(gett(w)).status == 400);
        }
        CHECK(ask(gett("/v1/report?x=1")).status != 401 && ask(get("/v1/report?x=%3F")).status == 401);
        // review 5: the names the host answers to; a name of the internet that points here is refused whatever it asks for
        for (const char *h : { "192.0.2.20", "192.0.2.1:80", "localhost:8080", "c64u", "C64U" ".local", "c64u" ".lan", "c64u.fritz" ".box", "fritz" ".box", "c64u.home" ".arpa", "c64u" ".local.", "" }) {
            CHECK(uic_host_ok(h));
        }
        for (const char *h : { "evil.example", "192.0.2.20.evil.example", "1.2.3", "1.2.3.4.5", "1.2.3.400", "local.evil.example", "xfritz" ".box", "evil.local.example:80", "[::1]", "a b", ".", "x..y@z",
                               "aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaa.local.evil.example" }) {
            if (uic_host_ok(h)) printf("taken: %s\n", h);
            CHECK(!uic_host_ok(h));
        }
        for (const char *w : { "GET /", "GET /v1/ui/hello", "GET /v1/status", "POST /v1/ui/grant", "GET /v1/web/menu" }) {
            r = ask(std::string(w) + " HTTP/1.1\r\nHost: evil.example\r\nOrigin: http://evil.example\r\nX-Trx-Token: " + tok + "\r\nContent-Length: 0\r\n\r\n");
            CHECK(r.status == 403 && r.body.find("does not answer to this name") != std::string::npos);
        }
        r = ask(std::string("POST /v1/ui/grant HTTP/1.1\r\nHost: x\r\nOrigin: http://evil.example\r\nContent-Length: 0\r\n\r\n"));
        CHECK(r.status == 403);                                          // another site cannot ask for a token either
    }
    upload_flow();                                                       // with the service up: the token decides
    webnet_set_service(0);
    r = ask(get("/v1/ui/state"));                                         // no service: the path is the page
    CHECK(r.status == 405 || r.status == 200 || r.status == 404);
}


// T360 B: the upload end to end - the real reader with the planner of the board's transport, the guard (token), the sink on a RAM disk, the answer of webnet_serve
static int plan_up(void *, HttpReq *q) { return strcmp(q->method, "PUT") ? -1 : webfile_plan(q, webnet_guard(*q)); }
static std::string g_put_why;
static Resp put_req(const std::string &query, const Bytes &body, size_t blk, long announce = -1, const char *tok = 0, long cut = -1)
{
    std::string head = "PUT /v1/web/fs/file?" + query + " HTTP/1.1\r\nHost: x\r\nX-Trx-Token: " + (tok ? tok : g_tok.c_str()) + "\r\nContent-Length: " +
                       std::to_string(announce >= 0 ? announce : (long)body.size()) + "\r\n\r\n";
    std::string all = head + std::string((const char *)body.data(), body.size());
    HttpReq *q = new HttpReq;
    http_init(q);
    q->plan = plan_up;
    size_t lim = cut >= 0 ? head.size() + (size_t)cut : all.size();
    for (size_t i = 0; i < lim && q->state != HS_BAD && q->state != HS_READY; i += blk) {
        http_feed(q, all.data() + i, (int)(blk < lim - i ? blk : lim - i));
    }
    Resp r;
    r.ws = false;
    r.status = 0;
    r.n = q->state == HS_READY ? webnet_serve(*q, out, sizeof(out), &r.ws) : q->state == HS_BAD ? webnet_serve_bad(*q, out, sizeof(out)) : 0;
    if (r.n > 0) {
        std::string a(out, r.n);
        size_t e = a.find("\r\n\r\n");
        r.head = a.substr(0, e);
        r.body = a.substr(e + 4);
        r.status = atoi(a.c_str() + 9);
    }
    http_release(q);
    delete q;
    return r;
}

static void upload_flow(void)
{
    RamFs fs;
    fs.dirs = { "/SD", "/SD/games", "/Flash" };
    static WebFileEnv env;
    env = { &fs, 0, 0, 0 };
    webfile_set_env(&env);
    Bytes b(300000);
    for (size_t i = 0; i < b.size(); i++) b[i] = (uint8_t)(i * 7 + (i >> 8));
    Resp r = put_req("path=%2FSD%2Fgames%2Fa.d64", b, 1460);                      // the whole way: token, plan, sink, rename, answer
    CHECK(r.status == 201 && r.body.find("\"ok\":true") != std::string::npos && r.body.find("\"size\":300000") != std::string::npos && r.body.find("/SD/games/a.d64") != std::string::npos);
    CHECK(fs.files.count("/SD/games/a.d64") && fs.files["/SD/games/a.d64"] == b && fs.parts() == 0);
    r = put_req("path=%2FSD%2Fgames%2Fa.d64", b, 4000);                           // exists: refused at the head, with its sentence
    CHECK(r.status == 409 && r.body.find("A file of that name is there already.") != std::string::npos && fs.files["/SD/games/a.d64"] == b);
    Bytes c(1000, 9);
    r = put_req("path=%2FSD%2Fgames%2Fa.d64&overwrite=1", c, 700);
    CHECK(r.status == 201 && fs.files["/SD/games/a.d64"] == c);
    r = put_req("path=%2FSD%2Fgames%2Fb.d64", c, 700, -1, "wrong");                // no token: nothing is made
    CHECK(r.status == 401 && !fs.files.count("/SD/games/b.d64") && fs.parts() == 0);
    r = put_req("path=%2FSD%2Fgames%2Fb.d64", b, 1460, -1, 0, 100000);             // cut: the connection ends before the body
    CHECK(r.n == 0 && !fs.files.count("/SD/games/b.d64"));
    fs.cap = fs.used() + 1000;                                                     // a full medium
    r = put_req("path=%2FSD%2Fgames%2Fc.d64", b, 1460);
    CHECK(r.status == 507 && r.body.find("not enough room") != std::string::npos && !fs.files.count("/SD/games/c.d64") && fs.parts() == 0);
    fs.cap = 1u << 24;
    r = put_req("path=%2FSD%2Fgames%2Fe.bin", Bytes(), 1);                         // an empty file
    CHECK(r.status == 201 && fs.files.count("/SD/games/e.bin") && fs.files["/SD/games/e.bin"].empty());
    // the pre-check: the same answers before any body is sent
    r = ask(gett("/v1/web/fs/check?path=%2FSD%2Fgames%2Fnew.d64&size=3500000"));
    CHECK(r.status == 200 && r.body == "{\"ok\":true}");
    r = ask(gett("/v1/web/fs/check?path=%2FSD%2Fgames%2Fa.d64&size=10"));
    CHECK(r.status == 409);
    r = ask(gett("/v1/web/fs/check?path=%2FSD%2Fgames%2Fa.d64&size=10&overwrite=1"));
    CHECK(r.status == 200);
    r = ask(gett("/v1/web/fs/check?path=%2FSD%2Fgames%2Fnew.d64&size=999999999"));
    CHECK(r.status == 507);
    r = ask(gett("/v1/web/fs/check?path=%2FFlash%2Fbig.bin&size=70000"));
    CHECK(r.status == 413);
    r = ask(gett("/v1/web/fs/check?path=%2FSD%2Fgames%2Fnew.d64"));
    CHECK(r.status == 400);
    r = ask(gett("/v1/web/fs/check?path=%2FSD%2Fnope%2Fnew.d64&size=1"));
    CHECK(r.status == 404);
    r = ask(get("/v1/web/fs/check?path=%2FSD%2Fgames%2Fnew.d64&size=1"));          // the token is needed
    CHECK(r.status == 401);
    CHECK(fs.open_handles == 0);
    webfile_set_env(&(const WebFileEnv &)WebFileEnv{ 0, 0, 0, 0 });
}

int main(void)
{
    WebSnapshot s = snap();
    web_publish(&s);

    // every answer: Content-Length is the body, the server names itself, the connection closes
    const char *routes[] = { "/", "/index.html", "/anything/at/all", "/v1/status", "/v1/status?x=1", "/v1/report", "/v1/video", "/v1/boot", "/v1/nope", "/v1/ws" };
    for (unsigned i = 0; i < sizeof(routes) / sizeof(routes[0]); i++) {
        Resp r = ask(get(routes[i]));
        CHECK(r.n > 0 && r.status > 0);
        CHECK(atoi(r.hdr("Content-Length").c_str()) == (int)r.body.size());
        CHECK(r.hdr("Server") == "TRX64 host" && r.hdr("Connection") == "close");
    }

    // M6: no memory for the request's view is a 503, not a halt; a service session that cannot be allocated is none
    g_nomem = true;
    {
        Resp r = ask(get("/v1/status"));
        CHECK(r.status == 503);
        r = ask(get("/"));
        CHECK(r.status == 503);
        CHECK(webnet_ui_open() == 0);
    }
    g_nomem = false;
    CHECK(ask(get("/v1/status")).status == 200);

    // the page (T360 D8): one document; "/" and every path without a file name are the packed index.html, with the policy that names the hashes of its script and its style and nothing else
    {
        for (const char *p : { "/", "/index.html", "/anything/at/all", "/?x=1" }) {
            Resp r = ask(get(p));
            CHECK(r.status == 200 && r.hdr("Content-Type") == "text/html; charset=utf-8" && r.hdr("Content-Encoding") == "gzip");
            const std::string csp = r.hdr("Content-Security-Policy");
            CHECK(r.hdr("Cache-Control") == "no-cache" && csp == webpkg_csp() && csp.find("default-src 'none'") == 0 && csp.find("script-src 'sha256-") != std::string::npos && csp.find("style-src 'sha256-") != std::string::npos);
            CHECK(csp.find("unsafe") == std::string::npos && csp.find("http") == std::string::npos);
            const WebPkgFile *f = webpkg_find("index.html");
            CHECK(f && r.body.size() == f->gz_len && memcmp(r.body.data(), f->gz, f->gz_len) == 0);
        }
        CHECK(webpkg_count() == 1);                                   // one document: a browser needs one request
        CHECK(ask(get("/w/00000000/app.js")).status == 404);          // the files of the old layout are gone
        CHECK(ask(get("/app.js")).status == 404);
        CHECK(ask(get("/favicon.ico")).status == 404);
        CHECK(ask(get("/v1/nothing")).status == 405);
    }
    // T360 B/3: the page's reads need the token and are the host's facts
    {
        webapi_set_fs(&g_webfs);
        Resp r = ask(gett("/v1/web/menu"));
        CHECK(r.status == 200 && r.hdr("Content-Type") == "application/json" && r.hdr("Cache-Control") == "no-store");
        char id0[16], id1[16];
        webapi_make_id(0, s.path[0], id0);
        webapi_make_id(1, s.path[1], id1);
        CHECK(r.body.find("\"rev\":" + std::to_string(webapi_snap_rev(&s)) + ",") != std::string::npos);
        CHECK(r.body.find(std::string("\"id\":\"") + id0 + "\",\"file\":\"trx64.cor\",\"name\":\"TRX64 Ultimate <C64>\"") != std::string::npos);
        CHECK(r.body.find(std::string("\"id\":\"") + id1 + "\",\"file\":\"atari800.cor\"") != std::string::npos && r.body.find("\"startable\":false") != std::string::npos);
        CHECK(r.body.find("\"boot\":\"auto\",\"def\":\"" + std::string(id0) + "\"") != std::string::npos);
        BootCfg bc;
        memset(&bc, 0, sizeof(bc));
        bc.n = 2; bc.def = s.def; bc.boot = s.boot;
        for (int i = 0; i < 2; i++) { snprintf(bc.e[i].name, sizeof(bc.e[i].name), "%s", s.name[i]); snprintf(bc.e[i].path, sizeof(bc.e[i].path), "%s", s.path[i]); }
        CHECK(webapi_find(&bc, id1) == 1 && webapi_find(&bc, "e1-0000") == -1 && webapi_find(&bc, "e9-0000") == -1);
        {                                                             // a rename, a new state and another number of configs are new revisions
            WebSnapshot *t = new WebSnapshot(s);
            const unsigned r0 = webapi_snap_rev(t);
            snprintf(t->name[1], sizeof(t->name[1]), "Renamed");
            const unsigned r1 = webapi_snap_rev(t);
            t->configs[1]++;
            const unsigned r2 = webapi_snap_rev(t);
            snprintf(t->state[1], sizeof(t->state[1]), "gone");
            const unsigned r3 = webapi_snap_rev(t);
            CHECK(r0 != r1 && r1 != r2 && r2 != r3);
            delete t;
        }
        // icons: 2048 bytes with an ETag; the same ETag in If-None-Match answers 304 without a body; an entry without an icon part and an unknown id are 404
        r = ask(gett(std::string("/v1/web/icon?id=") + id0));
        CHECK(r.status == 200 && r.body.size() == 2048 && (uint8_t)r.body[3] == 15 && r.hdr("ETag") == "\"abcd1234\"" && r.hdr("Cache-Control") == "private, no-cache");
        r = ask("GET /v1/web/icon?id=" + std::string(id0) + " HTTP/1.1\r\nHost: x\r\nX-Trx-Token: " + g_tok + "\r\nIf-None-Match: \"abcd1234\"\r\n\r\n");
        CHECK(r.status == 304 && r.body.empty() && r.hdr("ETag") == "\"abcd1234\"");
        r = ask("GET /v1/web/icon?id=" + std::string(id0) + " HTTP/1.1\r\nHost: x\r\nX-Trx-Token: " + g_tok + "\r\nIf-None-Match: \"0000\"\r\n\r\n");
        CHECK(r.status == 200 && r.body.size() == 2048);
        CHECK(ask(gett(std::string("/v1/web/icon?id=") + id1)).status == 404);
        CHECK(ask(gett("/v1/web/icon?id=e0-0000")).status == 404 && ask(gett("/v1/web/icon?id=e7-0000")).status == 404 && ask(gett("/v1/web/icon")).status == 404);
        // the host's own models through the UI task: the registry (the query goes on), a core's ROM needs (the entry's path goes on), F8's rows; a busy board is 503
        r = ask(gett("/v1/web/registry?read=1"));
        CHECK(r.status == 200 && r.body == "{\"kind\":1,\"q\":\"read=1\"}" && r.hdr("Cache-Control") == "no-store");
        r = ask(gett(std::string("/v1/web/roms?id=") + id0));
        CHECK(r.status == 200 && r.body == "{\"kind\":2,\"q\":\"/Usb1/cores/trx64.cor\"}");
        CHECK(ask(gett("/v1/web/roms?id=e0-0000")).status == 404 && ask(gett("/v1/web/roms")).status == 404 && ask(gett("/v1/web/roms?id=e9-1234")).status == 404);
        r = ask(gett("/v1/web/settings"));
        CHECK(r.status == 200 && r.body.find("\"kind\":3") != std::string::npos);
        g_model_busy = true;
        CHECK(ask(gett("/v1/web/registry")).status == 503 && ask(gett("/v1/web/settings")).status == 503);
        g_model_busy = false;
        r = ask(gett("/v1/web/fs/volumes"));
        CHECK(r.status == 200 && r.body == "{\"volumes\":[{\"name\":\"SD\",\"path\":\"/SD\"},{\"name\":\"Flash\",\"path\":\"/Flash\"}]}");
        r = ask(gett("/v1/web/fs/list?path=%2FSD%2Fcores&n=3"));
        CHECK(r.status == 200 && r.body.find("\"total\":1000,\"items\":[{\"n\":\"f0000.bin\",\"dir\":true,\"size\":0},{\"n\":\"f0001.bin\"") != std::string::npos);
        CHECK(r.body.find("\"cut\"") == std::string::npos);
        r = ask(gett("/v1/web/fs/list?path=/SD/damaged"));                     // T358 review: what was read, and that it is not all
        CHECK(r.status == 200 && r.body.find("\"total\":1,\"cut\":true,\"items\":[{\"n\":\"ok.prg\"") != std::string::npos);
        r = ask(gett("/v1/web/fs/list?path=/SD/&after=f0499.bin&n=2"));        // the page after the entry the client holds: any depth in a folder, no walk cap
        CHECK(r.status == 200 && r.body.find("\"path\":\"/SD\"") != std::string::npos && r.body.find("\"items\":[{\"n\":\"f0500.bin\"") != std::string::npos && r.body.find("f0502") == std::string::npos);
        r = ask(gett("/v1/web/fs/list?path=/SD&after=f0998.bin&n=100"));
        CHECK(r.status == 200 && r.body.find("f0999.bin") != std::string::npos && r.body.find("f0998") == std::string::npos);
        CHECK(ask(gett("/v1/web/fs/list?path=/SD/../Flash")).status == 400 && ask(gett("/v1/web/fs/list?path=/SD//x")).status == 400 && ask(gett("/v1/web/fs/list?path=SD")).status == 400);
        CHECK(ask(gett("/v1/web/fs/list")).status == 400 && ask(gett("/v1/web/fs/list?path=/SD&n=0")).status == 400 && ask(gett("/v1/web/fs/list?path=/SD&after=")).status == 400);
        r = ask(gett("/v1/web/fs/list?path=/Usb1"));
        CHECK(r.status == 503 && r.body.find("Nothing there.") != std::string::npos);
        CHECK(ask(gett("/v1/web/nothing")).status == 404);
        char o[16];
        CHECK(webapi_path_ok("/", o, sizeof(o)) && !strcmp(o, "/") && webapi_path_ok("/SD/a.b/", o, sizeof(o)) && !strcmp(o, "/SD/a.b") && !webapi_path_ok("/SD/./x", o, sizeof(o)) && !webapi_path_ok("/SD/x\\y", o, sizeof(o)));
        webapi_set_fs(0);
        CHECK(ask(gett("/v1/web/fs/volumes")).status == 503);
    }
    // GET /v1/status: the JSON of web_json
    {
        char want[16384];
        int wn = web_json(&s, web_note(), want, sizeof(want));
        Resp r = ask(get("/v1/status"));
        CHECK(r.status == 200 && r.hdr("Content-Type") == "application/json" && r.body == std::string(want, wn));
        CHECK(r.body.find("host_key") == std::string::npos && r.body.find("\"menu\":[") != std::string::npos);
        r = ask(get("/v1/status?pretty=1"));
        CHECK(r.status == 200 && r.body == std::string(want, wn));
    }
    // GET /v1/report: the text, a download name from the clock; the maker is released
    {
        int rel = g_released;
        Resp r = ask(get("/v1/report"));
        CHECK(r.status == 200 && r.hdr("Content-Type") == "text/plain; charset=utf-8" && r.body == g_report);
        CHECK(r.hdr("Content-Disposition") == "attachment; filename=\"20261030-140510.txt\"");
        CHECK(g_released == rel + 1 && !g_held);
        g_held = true;                                          // another report in the making
        r = ask(get("/v1/report"));
        CHECK(r.status == 503 && r.body == "{\"error\":503}\n");
        g_held = false;
        r = ask(get("/v1/report"), 200);                        // does not fit: -1 (the transport answers 507), and the maker is released
        CHECK(r.n == -1 && !g_held);
    }
    // other GETs under /v1/ are 405 as before; a PUT or DELETE is 404 JSON
    for (const char *p : { "/v1/video", "/v1/boot", "/v1/nope", "/v1/menu/remove", "/v1/default" }) {
        Resp r = ask(get(p));
        CHECK(r.status == 405 && r.body == "{\"error\":405}\n" && r.hdr("Content-Type") == "application/json");
    }
    for (const char *m : { "PUT", "DELETE", "HEAD", "PATCH" }) {
        Resp r = ask(std::string(m) + " /v1/status HTTP/1.1\r\nHost: x\r\n\r\n");
        CHECK(r.status == 404 && r.body == "{\"error\":404}\n");
    }
    // POST: the forms. 200 with the page and the note, the command in the mailbox
    {
        WebCmd c;
        while (web_take(&c)) { }
        Resp r = ask(post("/v1/video", "hdmi=1"));
        CHECK(r.status == 200 && r.hdr("Content-Type") == "application/json" && r.body.find("accepted - the menu applies it in a moment") != std::string::npos);
        CHECK(web_take(&c) && c.kind == WEB_VIDEO && c.b == 1);
        CHECK(!web_take(&c));
        r = ask(post("/v1/boot", "index=0"));
        CHECK(r.status == 200 && web_take(&c) && c.kind == WEB_BOOT && c.a == 0);
        r = ask(post("/v1/menu/remove", "index=1"));
        CHECK(r.status == 200 && web_take(&c) && c.kind == WEB_REMOVE && c.a == 1);
        r = ask(post("/v1/default", "index=0"));
        CHECK(r.status == 200 && web_take(&c) && c.kind == WEB_DEFAULT && c.a == 0);
        r = ask(post("/v1/countdown", "seconds=12"));                 // T290 D8: the countdown is gone with the setting
        CHECK(r.status == 404 && !web_take(&c));
        r = ask("POST /v1/default?index=0 HTTP/1.1\r\nHost: x\r\n\r\n");        // a form that rode in the query string
        CHECK(r.status == 200 && web_take(&c) && c.kind == WEB_DEFAULT && c.a == 0);
        r = ask(post("/v1/video", "hdmi=-1"));
        CHECK(r.status == 200 && web_take(&c) && c.kind == WEB_VIDEO && c.b == -1);
        // a command still waiting: the next POST is told 409 and the first stays
        r = ask(post("/v1/default", "index=0"));
        CHECK(r.status == 200);
        r = ask(post("/v1/default", "index=1"));
        CHECK(r.status == 409 && r.body == "{\"error\":409}\n");
        CHECK(web_take(&c) && c.kind == WEB_DEFAULT && c.a == 0 && !web_take(&c));
        r = ask(post("/v1/default", "index=1"));
        CHECK(r.status == 200 && web_take(&c) && c.a == 1);
        // refused: nothing in the mailbox
        r = ask(post("/v1/boot", "index=1"));                   // in the menu, not startable
        CHECK(r.status == 409 && r.body == "{\"error\":409}\n" && !web_take(&c));
        r = ask(post("/v1/boot", "index=9"));
        CHECK(r.status == 400 && r.body == "{\"error\":400}\n" && !web_take(&c));
        r = ask(post("/v1/default", "index=99"));
        CHECK(r.status == 400 && !web_take(&c));
        r = ask(post("/v1/video", "hdmi=99"));
        CHECK(r.status == 400 && !web_take(&c));
        r = ask(post("/v1/format", "medium=Usb0"));
        CHECK(r.status == 404 && r.body == "{\"error\":404}\n" && !web_take(&c));
        r = ask(post("/", "x=1"));
        CHECK(r.status == 404 && !web_take(&c));
    }
    // a request that never became ready: its status, JSON
    {
        Resp r = ask("GET /v1/status HTTP/1.1\r\nTransfer-Encoding: chunked\r\n\r\n");
        CHECK(r.status == 501 && r.body == "{\"error\":501,\"why\":\"Chunked requests are not read here\"}\n");      // T360 B: the reader's reason goes with it
        r = ask("NONSENSE\r\n\r\n");
        CHECK(r.status == 400 && r.body == "{\"error\":400}\n");
        r = ask("POST /v1/boot HTTP/1.1\r\nContent-Length: 5000\r\n\r\n");
        CHECK(r.status == 413);
    }
    // WebSocket: the upgrade (RFC 6455 sample key), hello first, hello as a call, other methods -32601
    {
        const char *up = "GET /v1/ws HTTP/1.1\r\nHost: x\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Key: dGhlIHNhbXBsZSBub25jZQ==\r\nSec-WebSocket-Version: 13\r\n\r\n";
        Resp r = ask(up);
        CHECK(r.ws && r.status == 101 && r.hdr("Sec-WebSocket-Accept") == "s3pPLMBiTxaQ9kYGzzhZRbK+xOo=" && r.hdr("Upgrade") == "websocket");
        r = ask(get("/v1/ws"));
        CHECK(!r.ws && r.status == 405);                         // no upgrade asked: as before
        r = ask(std::string(up).replace(0, 10, "GET /v1/xx"));
        CHECK(!r.ws && r.status == 405);
        CHECK(webnet_authorized(*(HttpReq *)calloc(1, sizeof(HttpReq))));

        WebnetWs w;
        webnet_ws_open(&w);
        char m[1024];
        int n = webnet_ws_next(&w, m, sizeof(m));
        std::string h(m, n);
        CHECK(n > 0 && h.find("\"method\":\"hello\"") != std::string::npos && h.find("\"role\":\"host\"") != std::string::npos &&
              h.find("\"app\":\"6a20094\"") != std::string::npos && h.find("host_key") == std::string::npos && h.find("\"transport\":1") != std::string::npos);
        CHECK(webnet_ws_next(&w, m, sizeof(m)) == 0);            // once
        const char *call = "{\"jsonrpc\":\"2.0\",\"id\":7,\"method\":\"hello\"}";
        n = webnet_ws_handle(&w, call, (int)strlen(call), m, sizeof(m));
        h.assign(m, n);
        CHECK(n > 0 && h.find("\"id\":7") != std::string::npos && h.find("\"result\":{") != std::string::npos && h.find("\"role\":\"host\"") != std::string::npos);
        const char *other = "{\"jsonrpc\":\"2.0\",\"id\":\"a\",\"method\":\"ui.state\"}";
        n = webnet_ws_handle(&w, other, (int)strlen(other), m, sizeof(m));
        h.assign(m, n);
        CHECK(n > 0 && h.find("-32601") != std::string::npos && h.find("\"id\":\"a\"") != std::string::npos);
        const char *note = "{\"jsonrpc\":\"2.0\",\"method\":\"hello\"}";
        CHECK(webnet_ws_handle(&w, note, (int)strlen(note), m, sizeof(m)) == 0);   // a notification gets no answer
        n = webnet_ws_handle(&w, "{nope", 5, m, sizeof(m));
        h.assign(m, n);
        CHECK(n > 0 && h.find("\"error\"") != std::string::npos);
        CHECK(webnet_ws_handle(&w, call, (int)strlen(call), m, 20) == -1);             // does not fit
    }
    ui_routes();
    grant_flow();
    printf("test_webnet: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
