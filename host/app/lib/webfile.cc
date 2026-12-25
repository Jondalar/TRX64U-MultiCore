#include "webfile.h"
#include "webapi.h"
#include "setloc_secrets.h"
#include "netalloc.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static WebFileEnv g_env;
void webfile_set_env(const WebFileEnv *env) { g_env = *env; }

static int g_uploading, g_downloads;       // under the critical section
static bool take(int *counter, int max)
{
    if (g_env.crit_enter) g_env.crit_enter();
    bool ok = *counter < max;
    if (ok) (*counter)++;
    if (g_env.crit_exit) g_env.crit_exit();
    return ok;
}
static void give(int *counter)
{
    if (g_env.crit_enter) g_env.crit_enter();
    (*counter)--;
    if (g_env.crit_exit) g_env.crit_exit();
}

bool webfile_name_ok(const char *name)
{
    size_t n = strlen(name);
    if (n < 1 || n > 255 || name[0] == ' ' || name[n - 1] == ' ' || name[n - 1] == '.') {
        return false;
    }
    for (size_t i = 0; i < n; i++) {
        unsigned char c = (unsigned char)name[i];
        if (c < 0x20 || c == 0x7F || strchr("\\/:*?\"<>|", c)) {
            return false;
        }
    }
    return true;
}

static bool ends_part(const char *s)
{
    size_t n = strlen(s);
    return n >= 5 && !strcasecmp(s + n - 5, ".part");
}

static struct {
    volatile bool active, cancel, done;
    char name[96], last[220];
    volatile uint64_t got, total;
} g_up;
bool webfile_up_state(WebUpState *s)
{
    if (!g_up.active) {
        return false;
    }
    snprintf(s->name, sizeof(s->name), "%s", g_up.name);
    s->got = g_up.got;
    s->total = g_up.total;
    return true;
}
void webfile_up_cancel(void) { g_up.cancel = true; }
bool webfile_up_finished(char *path, int cap)
{
    if (!g_up.done) {
        return false;
    }
    g_up.done = false;
    snprintf(path, (size_t)cap, "%s", g_up.last);
    return true;
}

namespace {

struct Target {
    char path[220];
    char parent[220];
    const char *name;
};

// Splits and checks a path that has to be a file inside a folder of a volume. 0 or the status; *why is a static text.
int check_target(const char *raw, Target *t, const char **why)
{
    if (!raw || !webapi_path_ok(raw, t->path, sizeof(t->path))) {
        *why = "That is not a path of a drive.";
        return 400;
    }
    const char *slash = strrchr(t->path, '/');
    if (slash == t->path || !slash[1]) {
        *why = "A file lies inside a drive, not beside it.";
        return 400;
    }
    t->name = slash + 1;
    for (char *p = t->path + 1, *e; p; p = e ? e + 1 : 0) {      // every segment
        e = strchr(p, '/');
        char seg[260];
        size_t l = e ? (size_t)(e - p) : strlen(p);
        if (l >= sizeof(seg)) {
            *why = "A name is too long.";
            return 400;
        }
        memcpy(seg, p, l);
        seg[l] = 0;
        if (!webfile_name_ok(seg)) {
            *why = "A name holds a character the drives cannot keep.";
            return 400;
        }
    }
    if (ends_part(t->name)) {
        *why = "A name ending in .part is the host's own for unfinished uploads.";
        return 400;
    }
    size_t pl = (size_t)(slash - t->path);
    memcpy(t->parent, t->path, pl);
    t->parent[pl] = 0;
    if (setloc_secret_name(t->path, strlen(t->path)) || (g_env.is_private && g_env.is_private(t->path))) {
        *why = "That file belongs to the host and is not offered.";
        return 403;
    }
    return 0;
}

bool in_flash(const char *path)
{
    return !strncasecmp(path, "/Flash", 6) && (path[6] == '/' || !path[6]);
}

bool folder_there(FoFs *fs, const char *parent)
{
    FoStat st;
    if (fs->stat(parent, &st)) {
        return st.dir;
    }
    return !strchr(parent + 1, '/') && fs->dir_entries(parent) >= 0;     // a drive itself may not answer stat
}

class UpSink : public HttpSink {
public:
    Target t;
    char part[230];
    uint64_t expect, got;
    void *h;
    bool replace, made;
    int open(const char *) override
    {
        h = g_env.fs->open_write(part);
        if (!h) {
            return 507;
        }
        made = true;
        snprintf(g_up.name, sizeof(g_up.name), "%s", t.name);
        g_up.got = 0;
        g_up.total = expect;
        g_up.cancel = false;
        g_up.active = true;
        return 0;
    }
    int write(const char *d, int n) override
    {
        if (g_up.cancel) {
            return 423;                                      // BACK at the board: the request ends, abort() removes the part
        }
        if (!h || got + (uint64_t)n > expect) {
            return 413;
        }
        if (!g_env.fs->write(h, d, (uint32_t)n)) {
            return 507;
        }
        got += (uint64_t)n;
        g_up.got = got;
        return 0;
    }
    int close() override
    {
        FoFs *fs = g_env.fs;
        bool ok = h && fs->close(h);
        h = 0;
        if (!ok) {
            return 507;
        }
        FoStat st;
        if (got != expect || !fs->stat(part, &st) || st.size != expect) {
            return 400;                                      // not the announced length: the part goes in abort()
        }
        char old[236];                                       // the file that is replaced stays (under a name of the host's own) until the new one is in its place: a failed rename puts it back
        snprintf(old, sizeof(old), "%s.old.part", t.path);
        const bool had = replace && fs->stat(t.path, &st) && !st.dir;
        if (had) {
            fs->remove(old);
            if (!fs->rename(t.path, old)) {
                return 507;
            }
        }
        if (!fs->rename(part, t.path)) {
            if (had) {
                fs->rename(old, t.path);
            }
            return 507;
        }
        if (had) {
            fs->remove(old);
        }
        made = false;
        snprintf(g_up.last, sizeof(g_up.last), "%s", t.path);
        g_up.done = true;
        if (g_env.changed) {
            g_env.changed();
        }
        return 0;
    }
    void abort() override
    {
        if (h) {
            g_env.fs->close(h);
            h = 0;
        }
        if (made) {
            g_env.fs->remove(part);
            made = false;
        }
    }
    const char *path() const override { return t.path; }
    void free_self() override
    {
        abort();                                             // a request that ended with the part still there (released unfinished)
        g_up.active = false;
        give(&g_uploading);
        net_delete(this);
    }
};

}

static int plan_core(const char *query, bool chunked, long long len, int guard_code, UpSink **out, const char **why, bool dry = false)
{
    *why = "";
    if (guard_code) {
        *why = guard_code == 403 ? "The request comes from another web page or site." : "This route needs the access token.";
        return guard_code;
    }
    if (!g_env.fs) {
        *why = "No files on this host.";
        return 503;
    }
    if (chunked || len < 0) {
        *why = "An upload needs its length announced (Content-Length).";
        return 411;
    }
    Target t;
    char raw[220], v[8];
    int st = check_target(webapi_qfield(query, "path", raw, sizeof(raw)) ? raw : 0, &t, why);
    if (st) {
        return st;
    }
    const bool replace = webapi_qfield(query, "overwrite", v, sizeof(v)) && !strcmp(v, "1");
    if (in_flash(t.path) && (uint64_t)len > WEBFILE_FLASH_MAX) {
        *why = "The flash drive takes small files only; use SD, USB or a network drive.";
        return 413;
    }
    if (!folder_there(g_env.fs, t.parent)) {
        *why = "That folder is not there (a drive pulled out, or a folder that was never made).";
        return 404;
    }
    FoStat old;
    if (g_env.fs->stat(t.path, &old) && (old.dir || !replace)) {
        *why = old.dir ? "A folder of that name is there." : "A file of that name is there already.";
        return 409;
    }
    uint64_t room = 0;
    if (!g_env.fs->free_bytes(t.parent, &room) || room < (uint64_t)len + WEBFILE_SLACK) {
        *why = "There is not enough room on that drive.";
        return 507;
    }
    if (dry) {                                    // the pre-check: everything above, but no slot taken and no sink made
        if (g_uploading >= 1) {
            *why = "Another upload is running; wait for it.";
            return 423;
        }
        return 0;
    }
    if (!take(&g_uploading, 1)) {
        *why = "Another upload is running; wait for it.";
        return 423;
    }
    UpSink *s = net_new<UpSink>();
    if (!s) {
        give(&g_uploading);
        *why = "No memory.";
        return 503;
    }
    s->t = t;
    s->t.name = s->t.path + (t.name - t.path);
    snprintf(s->part, sizeof(s->part), "%s.part", t.path);
    s->expect = (uint64_t)len;
    s->got = 0;
    s->h = 0;
    s->replace = replace;
    s->made = false;
    *out = s;
    return 0;
}

int webfile_precheck(const char *query, int guard_code, const char **why)
{
    char sz[24];
    if (!webapi_qfield(query, "size", sz, sizeof(sz)) || !sz[0] || strspn(sz, "0123456789") != strlen(sz) || strlen(sz) > 15) {
        *why = "The size of the file is missing.";
        return 400;
    }
    UpSink *none = 0;
    return plan_core(query, false, atoll(sz), guard_code, &none, why, true);
}

int webfile_check(const char *raw, char *out, int cap, const char **why)
{
    Target t;
    int st = check_target(raw, &t, why);
    if (!st) {
        snprintf(out, (size_t)cap, "%s", t.path);
    }
    return st;
}

int webfile_plan(HttpReq *q, int guard_code)
{
    if (strcmp(q->method, "PUT") || strcmp(q->path, "/v1/web/fs/file")) {
        return -1;
    }
    UpSink *s = 0;
    const char *why;
    int st = plan_core(q->query, q->chunked, q->content_length, guard_code, &s, &why);
    q->bad_why = why[0] ? why : 0;
    if (!st) {
        q->sink = s;
    }
    return st;
}

int webfile_put_empty(const HttpReq &q, int guard_code, const char **why, char *path_out, int cap)
{
    UpSink *s = 0;
    int st = plan_core(q.query, false, 0, guard_code, &s, why);
    if (st) {
        return st;
    }
    int r = s->open("");
    if (!r) {
        r = s->close();
    }
    if (r) {
        *why = "The file could not be made.";
    } else {
        snprintf(path_out, (size_t)cap, "%s", s->t.path);
    }
    s->free_self();
    return r;
}

bool webfile_upload_result(const HttpReq &q, const char **path, uint64_t *size)
{
    if (strcmp(q.method, "PUT") || strcmp(q.path, "/v1/web/fs/file") || !q.sink) {
        return false;
    }
    UpSink *s = static_cast<UpSink *>(q.sink);
    *path = s->t.path;
    *size = s->got;
    return true;
}

// ---- download -------------------------------------------------------------------------------------------------------------------

namespace {

void safe_name(const char *name, char *out, int cap)
{
    int o = 0;
    for (const char *p = name; *p && o < cap - 1; p++) {
        unsigned char c = (unsigned char)*p;
        out[o++] = (c < 0x20 || c > 0x7E || strchr("\"\\;/", c)) ? '_' : (char)c;
    }
    out[o] = 0;
}

class Down : public NetStream {
public:
    char head_[560];
    int head_len;
    void *h;
    bool counted;
    Down() : head_len(0), h(0), counted(false) { }
    int head(char *out, int cap) override
    {
        if (head_len > cap) {
            return -1;
        }
        memcpy(out, head_, head_len);
        return head_len;
    }
    int read(char *out, int cap) override
    {
        return h ? g_env.fs->read(h, out, (uint32_t)cap) : 0;
    }
    void free_self() override
    {
        if (h) {
            g_env.fs->close(h);
        }
        if (counted) {
            give(&g_downloads);
        }
        net_delete(this);
    }
};

NetStream *refusal(int st, const char *why)
{
    Down *d = net_new<Down>();
    if (!d) {
        return 0;
    }
    const char *name = st == 400 ? "400 Bad Request" : st == 401 ? "401 Unauthorized" : st == 403 ? "403 Forbidden" : st == 404 ? "404 Not Found" :
                       st == 423 ? "423 Locked" : st == 503 ? "503 Service Unavailable" : "500 Internal Server Error";
    char body[200];
    int bl = snprintf(body, sizeof(body), "{\"error\":%d,\"why\":\"%s\"}", st, why);
    d->head_len = snprintf(d->head_, sizeof(d->head_), "HTTP/1.1 %s\r\nServer: TRX64 host\r\nContent-Type: application/json\r\nContent-Length: %d\r\nConnection: close\r\n\r\n%s", name, bl, body);
    return d;
}

}

NetStream *webfile_open_download(const HttpReq &q, int guard_code)
{
    if (strcmp(q.method, "GET") || strcmp(q.path, "/v1/web/fs/file")) {
        return 0;
    }
    if (guard_code) {
        return refusal(guard_code, guard_code == 403 ? "The request comes from another web page or site." : "This route needs the access token.");
    }
    if (!g_env.fs) {
        return refusal(503, "No files on this host.");
    }
    Target t;
    char raw[220];
    const char *why = "";
    int st = check_target(webapi_qfield(q.query, "path", raw, sizeof(raw)) ? raw : 0, &t, &why);
    if (st) {
        return refusal(st, why);
    }
    FoStat fst;
    if (!g_env.fs->stat(t.path, &fst) || fst.dir) {
        return refusal(404, "That file is not there.");
    }
    if (!take(&g_downloads, WEBFILE_DL_MAX)) {
        return refusal(423, "Two downloads are running; wait for one.");
    }
    Down *d = net_new<Down>();
    if (!d) {
        give(&g_downloads);
        return 0;
    }
    d->counted = true;
    d->h = g_env.fs->open_read(t.path);
    if (!d->h) {
        d->free_self();
        return refusal(404, "That file cannot be read.");
    }
    char safe[260];
    safe_name(t.name, safe, sizeof(safe));
    char lens[24];
    webapi_u64(lens, fst.size);                                           // the board's printf has no %llu
    d->head_len = snprintf(d->head_, sizeof(d->head_), "HTTP/1.1 200 OK\r\nServer: TRX64 host\r\nContent-Type: application/octet-stream\r\nContent-Length: %s\r\n"
                           "Content-Disposition: attachment; filename=\"%s\"\r\nX-Content-Type-Options: nosniff\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n",
                           lens, safe);
    if (d->head_len >= (int)sizeof(d->head_)) {
        d->free_self();
        return refusal(400, "The name is too long to send.");
    }
    return d;
}
