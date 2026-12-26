// T360: what the page reads from the host's own models on the UI task (hostdomain.cc's bridge): the ROM needs of a core file against what is on the medium. Generic: the rows
// are the core's own record (CmFs::core_roms, the core table), nothing here names a core (T192 D24).
#include "host_core_web.h"
#include "coretable.h"
#include "coremaint.h"
#include "svcjson.h"
#include "host_core_rows.h"
#include "host_core_dl.h"
#include "host_core_nd.h"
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
                const int cut = len < 63 ? len : 63;                   // the board's printf has no "%.*s"
                memcpy(one, s, cut);
                one[cut] = 0;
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

// F8's tab of a settings field, as the board lists it (hc_set_kinds_of_tab): the page groups the rows by the board's five tabs. A row that is on no tab in this build (Protect without
// the flash lock) is not offered; the registry and drive rows of a field that stands for several (SK_SRC0 + i, SK_ND0 + i) are on their tab whatever their count.
bool hc_web_set_tab(const char *field, int *tab)
{
    const int k = hc_set_kind_of(field);
    if (k < 0) {
        return false;
    }
    int t = hc_set_tab_of(k);
    if (t < 0 && k >= SK_SRC0 && k < SK_SRCEND) {
        t = 3;
    } else if (t < 0 && k >= SK_ND0) {
        t = 4;
    }
    *tab = t;
    return t >= 0;
}

const char *hc_web_tab_title(int tab) { return hc_set_tab_title(tab); }

// The rows of F8 as the board lists them, tab by tab, in its order (hc_set_kinds_of_tab) with the place of its divider (hc_set_divider): `"order":[{"div":n,"rows":[...]}, ...]`. A row is
// its id (the key of its field; a field that stands for several carries its place, "settings.source#1"); a registry row carries the source's own words, a drive row its columns. The
// page keeps no list of its own: it draws these ids in this order and takes each row's value and actions from the declaration's item of the same id.
int hc_web_set_order(char *out, int cap)
{
    int p = 0;
    bool ok = json_put(out, cap, &p, "\"order\":[");
    for (int t = 0; ok && t < HC_SET_TABS; t++) {
        int k[HC_SET_KINDS_CAP];
        const int n = hc_set_kinds_of_tab(t, k);
        ok = json_put(out, cap, &p, "%s{\"div\":%d,\"rows\":[", t ? "," : "", hc_set_divider(t));
        for (int i = 0; ok && i < n; i++) {
            char key[48];
            hc_set_key_at(k[i], key, sizeof(key));
            ok = json_put(out, cap, &p, "%s{\"id\":", i ? "," : "") && json_put_string(out, cap, &p, key);
            if (ok && k[i] >= SK_SRC0 && k[i] < SK_SRCEND) {
                const int r = k[i] - SK_SRC0;
                ok = json_put(out, cap, &p, ",\"name\":") && json_put_string(out, cap, &p, hc_reg_name(r)) && json_put(out, cap, &p, ",\"url\":") && json_put_string(out, cap, &p, hc_reg_url(r)) &&
                     json_put(out, cap, &p, ",\"official\":%s,\"read\":%s,\"why\":", hc_reg_official(r) ? "true" : "false", hc_reg_read_ok(r) ? "true" : "false") &&
                     json_put_string(out, cap, &p, hc_reg_read_why(r));
            } else if (ok && k[i] >= SK_ND0 && k[i] < SK_COUNT) {
                const HcNdRow *d = hc_nd_row(k[i] - SK_ND0);
                char v[96];
                v[0] = 0;
                if (d) {
                    hc_nd_value(*d, v, sizeof(v));
                    for (char *c = v; *c; c++) {
                        if (*c == '\t') {
                            *c = '/';
                        }
                    }
                }
                ok = json_put(out, cap, &p, ",\"name\":") && json_put_string(out, cap, &p, d ? d->name : "") && json_put(out, cap, &p, ",\"value\":") && json_put_string(out, cap, &p, v);
            }
            ok = ok && json_put(out, cap, &p, "}");
        }
        ok = ok && json_put(out, cap, &p, "]}");
    }
    ok = ok && json_put(out, cap, &p, "]");
    return ok ? p : -1;
}
