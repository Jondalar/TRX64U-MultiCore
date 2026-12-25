// T360: what the page reads from the host's own models on the UI task (hostdomain.cc's bridge): the ROM needs of a core file against what is on the medium. Generic: the rows
// are the core's own record (CmFs::core_roms, the core table), nothing here names a core (T192 D24).
#include "host_core_web.h"
#include "coretable.h"
#include "coremaint.h"
#include "svcjson.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <stdlib.h>

static bool has_name(const CmEntry *e, int n, const char *name, int len)
{
    for (int i = 0; i < n; i++) {
        if (!e[i].dir && (int)strlen(e[i].name) == len && !strncasecmp(e[i].name, name, (size_t)len)) {
            return true;
        }
    }
    return false;
}

// A set of variants (flags bit 4) is present when any of its files is; a row with several names is present when one of them is.
int hc_web_roms_json(const char *cor_path, char *out, int cap, int *status)
{
    *status = 200;
    CmFs *fs = host_cores();
    CmRows *rows = new CmRows;
    if (!rows) {
        *status = 503;
        return snprintf(out, (size_t)cap, "{\"error\":503,\"why\":\"No memory.\"}");
    }
    const bool known = fs->core_roms(cor_path, rows);
    char dir[200];
    snprintf(dir, sizeof(dir), "%s", cor_path);
    char *dot = strrchr(dir, '.');
    if (dot) {
        *dot = 0;
    }
    char roms[220];
    snprintf(roms, sizeof(roms), "%s/roms", dir);
    CmEntry *ent = (CmEntry *)malloc(sizeof(CmEntry) * 96);
    int ne = ent ? fs->list(roms, ent, 96) : -1;
    if (ne < 0) {
        ne = 0;
    }
    int p = 0;
    bool ok = json_put(out, cap, &p, "{\"known\":%s,\"folder\":", known ? "true" : "false") && json_put_string(out, cap, &p, roms) && json_put(out, cap, &p, ",\"rows\":[");
    int need = 0, have = 0;
    for (int i = 0; ok && known && i < rows->n; i++) {
        bool present = false;
        const char *names = rows->names[i];
        ok = json_put(out, cap, &p, "%s{\"role\":", i ? "," : "") && json_put_string(out, cap, &p, rows->role[i]) && json_put(out, cap, &p, ",\"names\":[");
        bool first = true;
        for (const char *s = names; *s;) {
            const char *e = strchr(s, '|');
            const int len = e ? (int)(e - s) : (int)strlen(s);
            if (len > 0) {
                if (ent && has_name(ent, ne, s, len)) {
                    present = true;
                }
                char one[64];
                snprintf(one, sizeof(one), "%.*s", len < 63 ? len : 63, s);
                ok = ok && json_put(out, cap, &p, "%s", first ? "" : ",") && json_put_string(out, cap, &p, one);
                first = false;
            }
            s = e ? e + 1 : s + len;
        }
        const bool req = (rows->req[i].flags & 1) != 0;
        if (req) {
            need++;
            have += present ? 1 : 0;
        }
        ok = ok && json_put(out, cap, &p, "],\"required\":%s,\"present\":%s}", req ? "true" : "false", present ? "true" : "false");
    }
    ok = ok && json_put(out, cap, &p, "],\"need\":%d,\"have\":%d}", need, have);
    free(ent);
    delete rows;
    if (!ok) {
        *status = 507;
        return -1;
    }
    return p;
}
