#include "webapi.h"
#include "svcjson.h"
#include <stdlib.h>
#include <string.h>
#include "netalloc.h"

static unsigned fnv(unsigned h, const char *s)
{
    for (; *s; s++) {
        h = (h ^ (unsigned char)*s) * 16777619u;
    }
    return (h ^ 0xFFu) * 16777619u;
}

static unsigned rev_head(int boot, int def, int n)
{
    unsigned h = 2166136261u;
    h = (h ^ (unsigned)boot) * 16777619u;
    h = (h ^ (unsigned)(def + 1)) * 16777619u;
    return (h ^ (unsigned)n) * 16777619u;
}

unsigned webapi_menu_rev(const BootCfg *c)
{
    unsigned h = rev_head(c->boot, c->def, c->n);
    for (int i = 0; i < c->n; i++) {
        h = fnv(fnv(h, c->e[i].name), c->e[i].path);
    }
    return h;
}

unsigned webapi_snap_rev(const WebSnapshot *s)
{
    unsigned h = rev_head(s->boot, s->def, s->n);
    for (int i = 0; i < s->n; i++) {
        h = fnv(fnv(h, s->name[i]), s->path[i]);
    }
    return h;
}

void webapi_make_id(int i, const char *path, char out[16])
{
    snprintf(out, 16, "e%d-%04x", i, fnv(2166136261u, path) & 0xFFFF);
}

void webapi_entry_id(const BootCfg *c, int i, char out[16]) { webapi_make_id(i, c->e[i].path, out); }

int webapi_find(const BootCfg *c, const char *id)
{
    if (!id || id[0] != 'e') {
        return -1;
    }
    int i = atoi(id + 1);
    if (i < 0 || i >= c->n) {
        return -1;
    }
    char want[16];
    webapi_entry_id(c, i, want);
    return strcmp(want, id) ? -1 : i;
}

bool webapi_path_ok(const char *path, char *out, int max)
{
    int n = (int)strlen(path);
    if (n < 1 || n > 200 || path[0] != '/' || n >= max) {
        return false;
    }
    for (int i = 0; i < n; i++) {
        if ((unsigned char)path[i] < 0x20 || path[i] == 0x7F || path[i] == '\\') {
            return false;
        }
        if (path[i] == '/' && i + 1 < n && path[i + 1] == '/') {
            return false;
        }
    }
    for (const char *p = path; *p; ) {                          // a segment of dots is no name
        const char *e = strchr(p + 1, '/');
        int len = (int)((e ? e : path + n) - p) - 1;
        if (len == 1 && p[1] == '.') return false;
        if (len == 2 && p[1] == '.' && p[2] == '.') return false;
        if (!e) break;
        p = e;
    }
    memcpy(out, path, n + 1);
    if (n > 1 && out[n - 1] == '/') {
        out[n - 1] = 0;
    }
    return true;
}

static const WebFs *g_fs;
void webapi_set_fs(const WebFs *fs) { g_fs = fs; }

static int fail(char *out, int cap, int *status, int code, const char *why)
{
    *status = code;
    int p = 0;
    return json_put(out, cap, &p, "{\"error\":%d,\"why\":", code) && json_put_string(out, cap, &p, why) && json_put(out, cap, &p, "}") ? p : -1;
}

int webapi_menu(const WebSnapshot *s, char *out, int cap, int *status)
{
    int p = 0;
    char id[16];
    bool ok = json_put(out, cap, &p, "{\"rev\":%u,\"boot\":\"%s\",\"def\":", webapi_snap_rev(s), s->boot == BOOT_LAST ? "last" : s->boot == BOOT_MENU ? "menu" : "auto");
    if (s->def >= 0 && s->def < s->n) {
        webapi_make_id(s->def, s->path[s->def], id);
        ok = ok && json_put_string(out, cap, &p, id);
    } else {
        ok = ok && json_put(out, cap, &p, "\"\"");
    }
    ok = ok && json_put(out, cap, &p, ",\"entries\":[");
    for (int i = 0; ok && i < s->n; i++) {
        webapi_make_id(i, s->path[i], id);
        const char *file = strrchr(s->path[i], '/');
        file = file ? file + 1 : s->path[i];
        ok = json_put(out, cap, &p, "%s{\"id\":\"%s\",\"file\":", i ? "," : "", id) && json_put_string(out, cap, &p, file) && json_put(out, cap, &p, ",\"name\":") &&
             json_put_string(out, cap, &p, s->name[i]) && json_put(out, cap, &p, ",\"path\":") && json_put_string(out, cap, &p, s->path[i]) &&
             json_put(out, cap, &p, ",\"state\":") && json_put_string(out, cap, &p, s->state[i][0] ? s->state[i] : "unknown") &&
             json_put(out, cap, &p, ",\"startable\":%s,\"configs\":%d}", s->startable[i] ? "true" : "false", s->configs[i]);
    }
    ok = ok && json_put(out, cap, &p, "]}");
    *status = 200;
    return ok ? p : -1;
}

int webapi_volumes(char *out, int cap, int *status)
{
    if (!g_fs) {
        return fail(out, cap, status, 503, "No files on this host.");
    }
    HostDirEntry *e = (HostDirEntry *)NET_ALLOC(32 * sizeof(HostDirEntry));
    if (!e) {
        return fail(out, cap, status, 503, "No memory.");
    }
    int n = g_fs->media(e, 32);
    int p = 0;
    bool ok = json_put(out, cap, &p, "{\"volumes\":[");
    for (int i = 0; ok && i < n; i++) {
        char path[64];
        snprintf(path, sizeof(path), "/%s", e[i].name);
        ok = json_put(out, cap, &p, "%s{\"name\":", i ? "," : "") && json_put_string(out, cap, &p, e[i].name) && json_put(out, cap, &p, ",\"path\":") &&
             json_put_string(out, cap, &p, path) && json_put(out, cap, &p, "}");
    }
    ok = ok && json_put(out, cap, &p, "]}");
    free(e);
    *status = 200;
    return ok ? p : -1;
}

bool webapi_qfield(const char *q, const char *key, char *out, int max)
{
    int kl = (int)strlen(key);
    for (const char *p = q; p && *p;) {
        const char *amp = strchr(p, '&');
        if (!strncmp(p, key, kl) && p[kl] == '=') {
            const char *v = p + kl + 1;
            int len = (int)((amp ? amp : v + strlen(v)) - v), o = 0;
            for (int i = 0; i < len && o < max - 1; i++) {
                if (v[i] == '%' && i + 2 < len) {
                    char h[3] = { v[i + 1], v[i + 2], 0 };
                    long c = strtol(h, 0, 16);
                    if (c == 0) {
                        return false;                       // %00 would cut the value short; no name or path holds a NUL
                    }
                    out[o++] = (char)c;
                    i += 2;
                } else {
                    out[o++] = v[i] == '+' ? ' ' : v[i];
                }
            }
            out[o] = 0;
            return true;
        }
        p = amp ? amp + 1 : 0;
    }
    return false;
}

#define WEBAPI_PAGE_MAX 200
#define WEBAPI_WALK_MAX 800          // a page is cut from the first skip + n entries of the folder: what one request may hold (HostDirEntry 80 bytes each)

int webapi_list(const char *query, char *out, int cap, int *status)
{
    char raw[220], path[220], v[16];
    if (!g_fs) {
        return fail(out, cap, status, 503, "No files on this host.");
    }
    if (!webapi_qfield(query, "path", raw, sizeof(raw)) || !webapi_path_ok(raw, path, sizeof(path))) {
        return fail(out, cap, status, 400, "That is not a path of a drive.");
    }
    int skip = webapi_qfield(query, "skip", v, sizeof(v)) ? atoi(v) : 0, n = webapi_qfield(query, "n", v, sizeof(v)) ? atoi(v) : 100;
    if (skip < 0 || n < 1) {
        return fail(out, cap, status, 400, "skip and n are counts.");
    }
    if (n > WEBAPI_PAGE_MAX) {
        n = WEBAPI_PAGE_MAX;
    }
    if (skip + n > WEBAPI_WALK_MAX) {
        return fail(out, cap, status, 400, "This folder is too long to page further; use a smaller folder or the FTP port.");
    }
    HostDirEntry *e = (HostDirEntry *)NET_ALLOC((skip + n) * sizeof(HostDirEntry));
    if (!e) {
        return fail(out, cap, status, 503, "No memory.");
    }
    int total = 0, got = g_fs->list(path, e, skip + n, false, &total);
    if (got < 0) {
        char why[160];
        g_fs->why(path, why, sizeof(why));
        free(e);
        return fail(out, cap, status, strcmp(path, "/") && !path[1] ? 404 : 503, why);
    }
    int p = 0;
    bool ok = json_put(out, cap, &p, "{\"path\":") && json_put_string(out, cap, &p, path) && json_put(out, cap, &p, ",\"total\":%d,\"skip\":%d,\"items\":[", total > got ? total : got, skip);
    for (int i = skip; ok && i < got; i++) {
        ok = json_put(out, cap, &p, "%s{\"n\":", i > skip ? "," : "") && json_put_string(out, cap, &p, e[i].name) &&
             json_put(out, cap, &p, ",\"dir\":%s,\"size\":%u}", e[i].dir ? "true" : "false", (unsigned)e[i].size);
    }
    ok = ok && json_put(out, cap, &p, "]}");
    free(e);
    *status = 200;
    return ok ? p : -1;
}
