// T360 B/1: the page's file transfer (host/app/lib/webfile.cc) driven through the real HTTP reader (coreapp/src/httpreq.cc) over a RAM disk: an upload goes to
// "<file>.part" and is renamed when complete, a cut connection or a failed write leaves nothing under the real name, the room is checked first, one upload at a time,
// /Flash takes small files only, odd names, traversal and secret files are refused; a download streams a file in blocks, byte for byte.
#include "webfile.h"
#include "webapi.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <map>
#include <set>
#include <string>
#include <vector>

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

typedef std::vector<uint8_t> Bytes;

struct RamFs : FoFs {
    struct H { std::string path; size_t pos; };
    std::map<std::string, Bytes> files;
    std::set<std::string> dirs;
    uint64_t cap = 1u << 24;
    int64_t fail_write_after = -1;
    bool fail_rename = false, fail_close = false;
    int renames = 0, open_handles = 0, opens = 0;
    uint64_t used() { uint64_t u = 0; for (auto &f : files) u += f.second.size(); return u; }
    bool stat(const char *p, FoStat *st)
    {
        if (files.count(p)) { st->dir = false; st->size = files[p].size(); return true; }
        if (dirs.count(p)) { st->dir = true; st->size = 0; return true; }
        return false;
    }
    int dir_entries(const char *p) { return dirs.count(p) ? 0 : -1; }
    bool free_bytes(const char *, uint64_t *b) { *b = cap - used(); return true; }
    bool same_volume(const char *, const char *) { return true; }
    void *open_read(const char *p) { if (!files.count(p)) return 0; open_handles++; return new H{ p, 0 }; }
    void *open_write(const char *p) { opens++; files[p] = Bytes(); open_handles++; return new H{ p, 0 }; }
    int read(void *hh, void *buf, uint32_t n)
    {
        H *h = (H *)hh; Bytes &b = files[h->path];
        size_t k = b.size() - h->pos < n ? b.size() - h->pos : n;
        memcpy(buf, b.data() + h->pos, k); h->pos += k; return (int)k;
    }
    bool write(void *hh, const void *buf, uint32_t n)
    {
        H *h = (H *)hh;
        if (fail_write_after >= 0 && (int64_t)(files[h->path].size() + n) > fail_write_after) return false;
        if (used() + n > cap) return false;
        Bytes &b = files[h->path]; b.insert(b.end(), (const uint8_t *)buf, (const uint8_t *)buf + n); return true;
    }
    bool close(void *hh) { delete (H *)hh; open_handles--; return !fail_close; }
    bool remove(const char *p) { return files.erase(p) > 0; }
    bool rename(const char *a, const char *b) { if (fail_rename || !files.count(a) || files.count(b)) return false; files[b] = files[a]; files.erase(a); renames++; return true; }
    int parts() { int n = 0; for (auto &f : files) if (f.first.size() > 5 && !f.first.compare(f.first.size() - 5, 5, ".part")) n++; return n; }
};

static RamFs *g_fs;
static bool is_priv(const char *p) { return strcasestr(p, "/priv/") != 0; }
static int g_guard;

static Bytes pattern(size_t n, int seed)
{
    Bytes b(n);
    for (size_t i = 0; i < n; i++) b[i] = (uint8_t)((i * 31 + seed + (i >> 9)) & 0xFF);
    return b;
}

static void setup()
{
    delete g_fs;
    g_fs = new RamFs;
    g_fs->dirs = { "/SD", "/SD/games", "/Flash", "/Flash/trx", "/USB1" };
    static WebFileEnv env;
    env = { g_fs, is_priv, 0, 0 };
    webfile_set_env(&env);
    g_guard = 0;
}

static int plan_tramp(void *, HttpReq *q) { return webfile_plan(q, g_guard); }

// The request as bytes in blocks of `blk`; `cut`: only the first `cut` bytes arrive. Returns the reader's state; the HttpReq is released like the transport does.
struct Run { int state, status; std::string why; const char *path; uint64_t size; };
static Run put(const std::string &query, const Bytes &body, size_t blk, long cut, long announce = -1, const char *extra = "")
{
    std::string head = "PUT /v1/web/fs/file?" + query + " HTTP/1.1\r\nHost: x\r\nContent-Length: " + std::to_string(announce >= 0 ? announce : (long)body.size()) + "\r\n" + extra + "\r\n";
    std::string all = head + std::string((const char *)body.data(), body.size());
    HttpReq *q = new HttpReq;
    http_init(q);
    q->plan = plan_tramp;
    size_t lim = cut >= 0 ? (size_t)cut + head.size() : all.size();
    if (lim > all.size()) lim = all.size();
    for (size_t i = 0; i < lim && q->state != HS_BAD && q->state != HS_READY; i += blk) {
        size_t n = blk < lim - i ? blk : lim - i;
        http_feed(q, all.data() + i, (int)n);
    }
    Run r; r.state = q->state; r.status = q->bad_status; r.why = q->bad_why ? q->bad_why : ""; r.path = ""; r.size = 0;
    if (q->state == HS_READY) {
        const char *p; uint64_t sz;
        if (webfile_upload_result(*q, &p, &sz)) { r.path = "yes"; r.size = sz; }
    }
    http_release(q);
    delete q;
    return r;
}

static std::string drain(NetStream *s, size_t blk, std::string *head)
{
    char b[8192];
    int h = s->head(b, sizeof(b));
    if (head) *head = std::string(b, h > 0 ? h : 0);
    std::string out;
    for (;;) { int n = s->read(b, (int)blk); if (n <= 0) break; out.append(b, n); }
    return out;
}

static NetStream *get(const std::string &query, int guard = 0)
{
    HttpReq *q = new HttpReq;
    http_init(q);
    std::string req = "GET /v1/web/fs/file?" + query + " HTTP/1.1\r\nHost: x\r\n\r\n";
    http_feed(q, req.data(), (int)req.size());
    NetStream *s = webfile_open_download(*q, guard);
    delete q;
    return s;
}

int main()
{
    // A: the upload as the transport feeds it (256-byte pieces), 3.5 MB and 800 KB
    setup();
    g_fs->cap = 64u << 20;
    Bytes big = pattern(3500000, 3), mid = pattern(800 * 1024, 9);
    Run r = put("path=/SD/games/big.cor", big, 256, -1);
    CHECK(r.state == HS_READY && r.size == big.size());
    CHECK(g_fs->files["/SD/games/big.cor"] == big);
    CHECK(g_fs->parts() == 0 && g_fs->renames == 1 && g_fs->open_handles == 0);
    r = put("path=/SD/games/mid.d64", mid, 1460, -1);
    CHECK(r.state == HS_READY && g_fs->files["/SD/games/mid.d64"] == mid);
    // A2: an empty body never reaches the sink
    setup();
    {
        HttpReq *q = new HttpReq;
        http_init(q);
        q->plan = plan_tramp;
        std::string rq = "PUT /v1/web/fs/file?path=/SD/e.txt HTTP/1.1\r\nHost: x\r\nContent-Length: 0\r\n\r\n";
        http_feed(q, rq.data(), (int)rq.size());
        CHECK(q->state == HS_READY && !q->sink);
        const char *why; char made[220];
        CHECK(webfile_put_empty(*q, 0, &why, made, sizeof(made)) == 0 && !strcmp(made, "/SD/e.txt") && g_fs->files.count("/SD/e.txt") && g_fs->files["/SD/e.txt"].empty());
        CHECK(webfile_put_empty(*q, 0, &why, made, sizeof(made)) == 409);       // not replaced
        delete q;
    }
    // B: a cut connection in the middle leaves no file under the real name and no part
    setup();
    r = put("path=/SD/games/cut.cor", big, 256, 1500000);
    CHECK(r.state == HS_BODY);                                                  // the reader is waiting; the transport then calls http_release
    CHECK(!g_fs->files.count("/SD/games/cut.cor") && g_fs->parts() == 0 && g_fs->open_handles == 0);
    // B2: cut over an existing file with overwrite: the old file is untouched
    g_fs->files["/SD/games/old.cor"] = pattern(1000, 1);
    r = put("path=/SD/games/old.cor&overwrite=1", big, 256, 700000);
    CHECK(g_fs->files["/SD/games/old.cor"] == pattern(1000, 1) && g_fs->parts() == 0);
    r = put("path=/SD/games/old.cor&overwrite=1", mid, 512, -1);
    CHECK(r.state == HS_READY && g_fs->files["/SD/games/old.cor"] == mid && g_fs->parts() == 0);
    // B3: exists without overwrite
    r = put("path=/SD/games/old.cor", mid, 512, -1);
    CHECK(r.state == HS_BAD && r.status == 409 && g_fs->files["/SD/games/old.cor"] == mid);
    // B4: a folder of that name
    r = put("path=/SD/games&overwrite=1", mid, 512, -1);
    CHECK(r.status == 400 || r.status == 409);
    // C: the medium is full: refused before the first byte, nothing written; and full during the write (a medium that lies about its room)
    setup();
    g_fs->cap = 100000;
    r = put("path=/SD/games/x.bin", pattern(200000, 1), 256, -1);
    CHECK(r.state == HS_BAD && r.status == 507 && g_fs->files.empty() && g_fs->parts() == 0 && g_fs->opens == 0);      // refused before a file was made
    g_fs->cap = 300000;
    g_fs->fail_write_after = 50000;
    r = put("path=/SD/games/y.bin", pattern(200000, 1), 256, -1);
    CHECK(r.state == HS_BAD && r.status == 507 && !g_fs->files.count("/SD/games/y.bin") && g_fs->parts() == 0 && g_fs->open_handles == 0);
    g_fs->fail_write_after = -1;
    // C2: close fails, rename fails: no real name, no part
    g_fs->fail_close = true;
    r = put("path=/SD/games/z.bin", pattern(5000, 1), 256, -1);
    CHECK(r.state == HS_BAD && r.status == 507 && !g_fs->files.count("/SD/games/z.bin") && g_fs->parts() == 0);
    g_fs->fail_close = false;
    g_fs->fail_rename = true;
    r = put("path=/SD/games/z.bin", pattern(5000, 1), 256, -1);
    CHECK(r.state == HS_BAD && r.status == 507 && !g_fs->files.count("/SD/games/z.bin") && g_fs->parts() == 0);
    g_fs->fail_rename = false;
    // D: a body longer than announced is cut off at the announced length by the reader; shorter = the reader waits (cut). A chunked body is refused (411)
    r = put("path=/SD/games/c.bin", pattern(100, 1), 64, -1, 1000, "");
    CHECK(r.state == HS_BODY && g_fs->parts() == 0);
    {
        HttpReq *q = new HttpReq;
        http_init(q);
        q->plan = plan_tramp;
        std::string rq = "PUT /v1/web/fs/file?path=/SD/ch.bin HTTP/1.1\r\nHost: x\r\nTransfer-Encoding: chunked\r\n\r\n3\r\nabc\r\n0\r\n\r\n";
        http_feed(q, rq.data(), (int)rq.size());
        CHECK(q->state == HS_BAD && q->bad_status == 411);
        http_release(q);
        delete q;
    }
    // E: one upload at a time: the second is 423 while the first is open, and goes through after it
    setup();
    {
        std::string h1 = "PUT /v1/web/fs/file?path=/SD/one.bin HTTP/1.1\r\nHost: x\r\nContent-Length: 10\r\n\r\nabc";
        HttpReq *a = new HttpReq;
        http_init(a);
        a->plan = plan_tramp;
        http_feed(a, h1.data(), (int)h1.size());
        CHECK(a->state == HS_BODY);
        Run b = put("path=/SD/two.bin", pattern(10, 1), 256, -1);
        CHECK(b.state == HS_BAD && b.status == 423);
        http_release(a);                                                        // the first is cut
        delete a;
        Run c = put("path=/SD/two.bin", pattern(10, 1), 256, -1);
        CHECK(c.state == HS_READY && g_fs->files.count("/SD/two.bin") && !g_fs->files.count("/SD/one.bin") && g_fs->parts() == 0);
    }
    // F: /Flash takes small files only
    setup();
    r = put("path=/Flash/trx/a.cfg", pattern(60000, 1), 256, -1);
    CHECK(r.state == HS_READY && g_fs->files.count("/Flash/trx/a.cfg"));
    r = put("path=/Flash/trx/b.cor", pattern(70000, 1), 256, -1);
    CHECK(r.state == HS_BAD && r.status == 413 && !g_fs->files.count("/Flash/trx/b.cor"));
    // G: names and paths
    setup();
    const char *bad[] = { "path=/SD/../etc/x", "path=/SD/a/../../x", "path=/SD//x", "path=SD/x", "path=/SD/a%5Cb", "path=/SD/a%3Ab", "path=/SD/a%2Ab", "path=/SD/a%3Fb", "path=/SD/a%22b",
                          "path=/SD/a%3Cb", "path=/SD/a%7Cb", "path=/SD/a%00b", "path=/SD/a%0Ab", "path=/SD/x.", "path=/SD/%20x", "path=/SD/x%20", "path=/SD/up.part", "path=/SD/UP.PART",
                          "path=/SD", "path=/", "path=", "", "path=/SD/." , "path=/SD/..", "path=/NOPE/x", "path=/SD/nofolder/x" };
    for (const char *qs : bad) {
        r = put(qs, pattern(10, 1), 256, -1);
        if (!(r.state == HS_BAD && (r.status == 400 || r.status == 404))) printf("not refused: %s -> %d\n", qs, r.status);
        CHECK(r.state == HS_BAD && (r.status == 400 || r.status == 404));
    }
    CHECK(g_fs->files.empty());
    std::string longname = "path=/SD/" + std::string(256, 'a');
    { int st = put(longname, pattern(10, 1), 256, -1).status; CHECK(st == 400 || st == 414); }
    r = put("path=/SD/Caf%C3%A9%20%281%29.d64", pattern(100, 1), 256, -1);        // UTF-8, blanks and brackets are fine
    CHECK(r.state == HS_READY && g_fs->files.count("/SD/Caf\xC3\xA9 (1).d64"));
    // H: secret files and the file manager's private rule
    r = put("path=/Flash/trx/ui.token&overwrite=1", pattern(10, 1), 256, -1);
    CHECK(r.state == HS_BAD && r.status == 403);
    r = put("path=/USB1/x/TRX/NETDRIVES.PW&overwrite=1", pattern(10, 1), 256, -1);
    CHECK(r.status == 403 || r.status == 404);
    g_fs->dirs.insert("/SD/priv");
    r = put("path=/SD/priv/a.bin", pattern(10, 1), 256, -1);
    CHECK(r.state == HS_BAD && r.status == 403);
    g_fs->files["/SD/priv/a.bin"] = pattern(3, 1);
    CHECK(webfile_open_download(*[] { static HttpReq q; http_init(&q); const char *m = "GET /v1/web/fs/file?path=/SD/priv/a.bin HTTP/1.1\r\nHost: x\r\n\r\n"; http_feed(&q, m, (int)strlen(m)); return &q; }(), 0) != 0);
    {
        std::string head; NetStream *s = get("path=/SD/priv/a.bin");
        CHECK(s && drain(s, 100, &head).empty() && head.find("403") != std::string::npos);
        s->free_self();
        g_fs->dirs.insert("/Flash/trx");
        g_fs->files["/Flash/trx/ui.token"] = pattern(3, 1);
        s = get("path=/Flash/trx/ui.token");
        CHECK(s && drain(s, 100, &head).empty() && head.find("403") != std::string::npos);
        s->free_self();
    }
    // I: the token: a refused guard answers before anything is made
    g_guard = 401;
    r = put("path=/SD/t.bin", pattern(10, 1), 256, -1);
    CHECK(r.state == HS_BAD && r.status == 401 && !g_fs->files.count("/SD/t.bin"));
    g_guard = 403;
    CHECK(put("path=/SD/t.bin", pattern(10, 1), 256, -1).status == 403);
    g_guard = 0;
    // J: downloads: byte for byte, in blocks of any size, the head says the length and a safe name; a missing file is 404; two at a time
    setup();
    g_fs->files["/SD/games/na;me x.bin"] = big;
    {
        std::string head;
        NetStream *s = get("path=/SD/games/na%3Bme%20x.bin");
        CHECK(s != 0);
        std::string body = drain(s, 4096, &head);
        CHECK(body.size() == big.size() && !memcmp(body.data(), big.data(), big.size()));
        CHECK(head.find("200 OK") != std::string::npos && head.find("Content-Length: 3500000") != std::string::npos);
        CHECK(head.find("filename=\"na_me x.bin\"") != std::string::npos && head.find("attachment") != std::string::npos);
        s->free_self();
        CHECK(g_fs->open_handles == 0);
        s = get("path=/SD/games/nothere.bin");
        CHECK(s && drain(s, 4096, &head).empty() && head.find("404") != std::string::npos);
        s->free_self();
        s = get("path=/SD/games");
        CHECK(s && drain(s, 4096, &head).empty() && head.find("404") != std::string::npos);
        s->free_self();
        g_fs->files["/SD/a.bin"] = pattern(10, 1);
        NetStream *s1 = get("path=/SD/a.bin"), *s2 = get("path=/SD/a.bin"), *s3 = get("path=/SD/a.bin");
        std::string h3;
        drain(s3, 100, &h3);
        CHECK(h3.find("423") != std::string::npos);
        s1->free_self(); s2->free_self(); s3->free_self();
        s1 = get("path=/SD/a.bin");
        CHECK(drain(s1, 3, &head).size() == 10 && head.find("200 OK") != std::string::npos);
        s1->free_self();
        s1 = get("path=/SD/a.bin", 401);
        CHECK(s1 && drain(s1, 100, &head).empty() && head.find("401") != std::string::npos);
        s1->free_self();
        CHECK(g_fs->open_handles == 0);
    }
    // K: the name rule alone
    CHECK(webfile_name_ok("a b.d64") && webfile_name_ok("x") && !webfile_name_ok("") && !webfile_name_ok("a:b") && !webfile_name_ok("tail.") && !webfile_name_ok(" lead"));
    printf("webfile: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
