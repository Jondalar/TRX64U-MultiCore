// The setup wizard's pure parts (wizard.h, T294).
#include "wizard.h"
#include <stdlib.h>
#include "corefolder.h"
#include "cfgfile.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>

static const char g_default_flow[] =
#include "wizflow_default.inc"
    ;

const char *wz_flow_default_text(void) { return g_default_flow; }

// ---- the flow ------------------------------------------------------------------------------------------------------------------------
namespace {

struct Reader {
    const char *p, *end;
    int line;
    char *why;
    int whylen;
    WzFlow *out;
    bool fail(const char *what)
    {
        snprintf(why, whylen, "line %d: %s", line, what);
        return false;
    }
};

const char *skip_ws(const char *p, const char *end)
{
    while (p < end && (*p == ' ' || *p == '\t' || *p == '\r')) {
        p++;
    }
    return p;
}

// After a value: only spaces and a comment may follow on the line.
bool rest_empty(const char *p, const char *end)
{
    p = skip_ws(p, end);
    return p >= end || *p == '\n' || *p == '#';
}

// A basic string at *pp (on its opening quote) into buf; *pp after the closing quote.
bool read_string(Reader &r, const char **pp, char *buf, int cap)
{
    const char *p = *pp + 1;
    int n = 0;
    while (p < r.end && *p != '"' && *p != '\n') {
        char c = *p++;
        if (c == '\\' && p < r.end) {
            char e = *p++;
            c = e == 'n' ? '\n' : e == 't' ? '\t' : e == '"' ? '"' : e == '\\' ? '\\' : 0;
            if (!c) {
                return r.fail("an escape the reader does not take");
            }
        }
        if (n >= cap - 1) {
            return r.fail("a string longer than a line of the page");
        }
        buf[n++] = c;
    }
    if (p >= r.end || *p != '"') {
        return r.fail("a string without its closing quote");
    }
    buf[n] = 0;
    *pp = p + 1;
    return true;
}

const char *keep(Reader &r, const char *s)
{
    int l = (int)strlen(s);
    if (r.out->used + l + 1 > WZ_POOL) {
        return 0;
    }
    char *d = r.out->pool + r.out->used;
    memcpy(d, s, (size_t)l + 1);
    r.out->used += l + 1;
    return d;
}

// The value of a key: a string, an array of strings (over several lines), or a bare word (a number, true / false: kept as text). `lines`: how many strings an array held.
bool read_value(Reader &r, const char **pp, char *buf, int cap, int *lines)
{
    const char *p = skip_ws(*pp, r.end);
    *lines = 0;
    buf[0] = 0;
    if (p < r.end && *p == '"') {
        if (!read_string(r, &p, buf, cap)) {
            return false;
        }
        *lines = 1;
    } else if (p < r.end && *p == '[') {
        p++;
        int n = 0;
        for (;;) {
            p = skip_ws(p, r.end);
            if (p < r.end && *p == '#') {
                while (p < r.end && *p != '\n') {
                    p++;
                }
            }
            if (p < r.end && *p == '\n') {
                p++;
                r.line++;
                continue;
            }
            if (p >= r.end) {
                return r.fail("an array without its closing bracket");
            }
            if (*p == ']') {
                p++;
                break;
            }
            if (*p != '"') {
                return r.fail("an array holds strings only");
            }
            char s[WZ_LINE + 1];
            if (!read_string(r, &p, s, sizeof(s))) {
                return false;
            }
            if (++*lines > WZ_LINES) {
                return r.fail("more lines than a page holds");
            }
            int l = (int)strlen(s);
            if (n + (n ? 1 : 0) + l >= cap) {
                return r.fail("more text than a page holds");
            }
            if (*lines > 1) {
                buf[n++] = '\n';
            }
            memcpy(buf + n, s, (size_t)l + 1);
            n += l;
            p = skip_ws(p, r.end);
            if (p < r.end && *p == ',') {
                p++;
            }
        }
    } else {
        int n = 0;
        while (p < r.end && *p != '\n' && *p != '#' && *p != ' ' && *p != '\t' && *p != '\r' && n < cap - 1) {
            buf[n++] = *p++;
        }
        buf[n] = 0;
        if (!n) {
            return r.fail("a key without a value");
        }
    }
    if (!rest_empty(p, r.end)) {
        return r.fail("something after the value");
    }
    *pp = p;
    return true;
}

}  // namespace

bool wz_flow_parse(const char *text, int len, WzFlow *out, char *why, int whylen)
{
    memset(out, 0, sizeof(*out));
    why[0] = 0;
    Reader r = { text, text + len, 1, why, whylen, out };
    WzStep *cur = 0;
    static char val[WZ_LINES * (WZ_LINE + 1) + 1];
    bool ok = true;
    const char *p = text;
    while (ok && p < r.end) {
        p = skip_ws(p, r.end);
        if (p < r.end && *p == '\n') {
            p++;
            r.line++;
            continue;
        }
        if (p >= r.end) {
            break;
        }
        if (*p == '#') {
            while (p < r.end && *p != '\n') {
                p++;
            }
            continue;
        }
        if (*p == '[') {
            if (r.end - p >= 8 && !strncmp(p, "[[step]]", 8) && rest_empty(p + 8, r.end)) {
                if (out->n >= WZ_STEPS) {
                    ok = r.fail("more than 12 steps");
                    break;
                }
                cur = &out->step[out->n++];
                cur->type = 0xFF;
                cur->title = cur->text = cur->setting = cur->value = cur->yes = cur->no = "";
                while (p < r.end && *p != '\n') {
                    p++;
                }
                continue;
            }
            ok = r.fail("a table other than [[step]]");
            break;
        }
        char key[32];
        int k = 0;
        while (p < r.end && (((*p | 0x20) >= 'a' && (*p | 0x20) <= 'z') || (*p >= '0' && *p <= '9') || *p == '_' || *p == '-') && k < (int)sizeof(key) - 1) {
            key[k++] = *p++;
        }
        key[k] = 0;
        p = skip_ws(p, r.end);
        if (!k || p >= r.end || *p != '=') {
            ok = r.fail("not a key = value line");
            break;
        }
        p++;
        int lines = 0;
        if (!read_value(r, &p, val, sizeof(val), &lines)) {
            ok = false;
            break;
        }
        if (!cur) {
            continue;                                           // a key before the first step (a version, a note): nothing the host uses
        }
        const char **dst = !strcmp(key, "title") ? &cur->title : !strcmp(key, "text") ? &cur->text : !strcmp(key, "setting") ? &cur->setting
                         : !strcmp(key, "value") ? &cur->value : !strcmp(key, "yes") ? &cur->yes : !strcmp(key, "no") ? &cur->no : 0;
        if (!strcmp(key, "type")) {
            static const char *const types[] = { "info", "picture", "folders", "roms" };
            for (int t = 0; t < 4; t++) {
                if (!strcmp(val, types[t])) {
                    cur->type = (uint8_t)t;
                }
            }
            if (cur->type == 0xFF) {
                char m[80];
                snprintf(m, sizeof(m), "type \"%s\" is not a step (info, picture, folders, roms)", val);
                ok = r.fail(m);
            }
        } else if (dst) {
            if (dst != &cur->text && (lines != 1 || strlen(val) > WZ_LINE)) {
                ok = r.fail("this key takes one string of one line");
            } else if (!(*dst = keep(r, val))) {
                ok = r.fail("the file holds more text than the host keeps");
            }
        }
    }
    for (int i = 0; ok && i < out->n; i++) {
        const WzStep &s = out->step[i];
        char m[80];
        if (s.type == 0xFF) {
            snprintf(m, sizeof(m), "step %d has no type", i + 1);
        } else if (!s.title[0]) {
            snprintf(m, sizeof(m), "step %d has no title", i + 1);
        } else if (s.type == WZT_PICTURE && (!s.setting[0] || !s.value[0] || !s.yes[0] || !s.no[0])) {
            snprintf(m, sizeof(m), "the picture step needs setting, value, yes and no");
        } else {
            continue;
        }
        r.line = 0;
        snprintf(why, whylen, "%s", m);
        ok = false;
    }
    if (ok && !out->n) {
        snprintf(why, whylen, "no [[step]]");
        ok = false;
    }
    if (!ok) {
        memset(out, 0, sizeof(*out));
    }
    return ok;
}

void wz_flow_default(WzFlow *out)
{
    char why[96];
    wz_flow_parse(g_default_flow, (int)strlen(g_default_flow), out, why, sizeof(why));
}

// ---- a core's .cfg -------------------------------------------------------------------------------------------------------------------
namespace {

// One line of the text: [a, b) without its newline; *next the start of the next line.
bool line_at(const char *t, int n, int at, int *b, int *next)
{
    if (at >= n) {
        return false;
    }
    int e = at;
    while (e < n && t[e] != '\n') {
        e++;
    }
    *b = e;
    *next = e < n ? e + 1 : e;
    return true;
}

// "[name]" on the line (spaces around ignored): its name compared with store.
bool is_section(const char *t, int a, int b, const char *store, bool *any)
{
    while (a < b && (t[a] == ' ' || t[a] == '\t')) {
        a++;
    }
    while (b > a && (t[b - 1] == ' ' || t[b - 1] == '\t' || t[b - 1] == '\r')) {
        b--;
    }
    *any = b - a >= 2 && t[a] == '[' && t[b - 1] == ']';
    if (!*any) {
        return false;
    }
    char nm[96];
    int l = b - a - 2;
    if (l >= (int)sizeof(nm)) {
        return false;
    }
    memcpy(nm, t + a + 1, (size_t)l);
    nm[l] = 0;
    return cfgfile_label_equal(nm, store);
}

// "key=value" on the line with this key: true and where the value starts.
bool is_item(const char *t, int a, int b, const char *key, int *vstart)
{
    const char *eq = (const char *)memchr(t + a, '=', (size_t)(b - a));
    if (!eq || t[a] == '#' || t[a] == ';') {
        return false;
    }
    char k[128];
    int l = (int)(eq - (t + a));
    if (l >= (int)sizeof(k)) {
        return false;
    }
    memcpy(k, t + a, (size_t)l);
    k[l] = 0;
    *vstart = (int)(eq - t) + 1;
    return cfgfile_label_equal(k, key);
}

struct Out {
    char *o;
    int cap, n;
    bool ok;
    void add(const char *s, int l)
    {
        if (!ok || n + l >= cap) {
            ok = false;
            return;
        }
        memcpy(o + n, s, (size_t)l);
        n += l;
        o[n] = 0;
    }
    void adds(const char *s) { add(s, (int)strlen(s)); }
};

}  // namespace

int wz_cfg_set(const char *in, int n, char *out, int cap, const char *store, const char *key, const char *value)
{
    Out o = { out, cap, 0, cap > 0 };
    if (cap > 0) {
        out[0] = 0;
    }
    char item[256];
    int il = snprintf(item, sizeof(item), "%s=%s\n", key, value);
    if (il <= 0 || il >= (int)sizeof(item)) {
        return -1;
    }
    // where the section is, the item in it (its first line), and the byte after the section's last line that is not blank (the item goes there)
    bool in_store = false, found = false;
    int ia = -1, inext = -1, ins = -1;
    int at = 0, b, next;
    while (line_at(in, n, at, &b, &next)) {
        bool any;
        bool sec = is_section(in, at, b, store, &any);
        if (any) {
            in_store = sec && !found;                              // the first section of that name is the one the core reads into
            found = found || sec;
        }
        bool blank = true;
        for (int i = at; i < b; i++) {
            blank = blank && (in[i] == ' ' || in[i] == '\t' || in[i] == '\r');
        }
        int vs;
        if (in_store && !any && ia < 0 && is_item(in, at, b, key, &vs)) {
            ia = at;
            inext = next;
        }
        if (in_store && !blank) {
            ins = next;
        }
        at = next;
    }
    if (ia >= 0) {
        o.add(in, ia);
        o.adds(item);
        o.add(in + inext, n - inext);
    } else if (found) {
        o.add(in, ins);
        if (ins > 0 && in[ins - 1] != '\n') {
            o.add("\n", 1);                                        // the section's last line ended the file without a newline
        }
        o.adds(item);
        o.add(in + ins, n - ins);
    } else {
        o.add(in, n);
        if (n > 0 && in[n - 1] != '\n') {
            o.add("\n", 1);
        }
        if (n > 0) {
            o.add("\n", 1);
        }
        char head[100];
        snprintf(head, sizeof(head), "[%s]\n", store);
        o.adds(head);
        o.adds(item);
        o.add("\n", 1);                                            // a section is closed with a blank line (cfgfile_end)
    }
    return o.ok ? o.n : -1;
}

bool wz_cfg_get(const char *in, int n, const char *store, const char *key, char *out, int cap)
{
    bool in_store = false;
    int at = 0, b, next;
    while (line_at(in, n, at, &b, &next)) {
        bool any;
        bool sec = is_section(in, at, b, store, &any);
        if (any) {
            in_store = sec;
        }
        int vs;
        if (in_store && !any && is_item(in, at, b, key, &vs)) {
            while (vs < b && (in[vs] == ' ' || in[vs] == '\t')) {
                vs++;
            }
            int e = b;
            while (e > vs && (in[e - 1] == ' ' || in[e - 1] == '\t' || in[e - 1] == '\r')) {
                e--;
            }
            int l = e - vs < cap - 1 ? e - vs : cap - 1;
            memcpy(out, in + vs, (size_t)l);
            out[l] = 0;
            return true;
        }
        at = next;
    }
    return false;
}

namespace {

// The whole file into buf (at most cap - 1 bytes, 0-terminated): its length, 0 when it is not there, -1 on a read error or when it does not fit.
int load(FoFs &fs, const char *path, char *buf, int cap)
{
    FoStat st;
    buf[0] = 0;
    if (!fs.stat(path, &st)) {
        return 0;
    }
    if (st.dir || st.size >= (uint64_t)cap) {
        return -1;
    }
    void *h = fs.open_read(path);
    if (!h) {
        return -1;
    }
    int n = 0, got;
    while (n < cap - 1 && (got = fs.read(h, buf + n, (uint32_t)(cap - 1 - n))) > 0) {
        n += got;
    }
    bool ok = fs.close(h) && got >= 0;
    buf[n] = 0;
    return ok ? n : -1;
}

}  // namespace

bool wz_cfg_read(FoFs &fs, const char *cor_path, const char *store, const char *key, char *out, int cap)
{
    char cfg[CM_PATH + 64];
    out[0] = 0;
    if (!corefolder_cfg(cor_path, cfg, sizeof(cfg))) {
        return false;
    }
    char *buf = (char *)malloc(WZ_CFG_MAX);       // the read buffer exists only for this call (T294 RAM: nothing of the wizard is static but its state)
    if (!buf) {
        return false;
    }
    int n = load(fs, cfg, buf, WZ_CFG_MAX);
    bool ok = n > 0 && wz_cfg_get(buf, n, store, key, out, cap);
    free(buf);
    return ok;
}

// ---- the core folders ----------------------------------------------------------------------------------------------------------------------
namespace {
const char *const SUBS[] = { 0, "roms", "saves", "configs" };

bool sub_path(const char *cor_path, int i, char *out, int cap)
{
    return i == 0 ? corefolder_dir(cor_path, out, cap) : corefolder_sub(cor_path, SUBS[i], out, cap);
}
}  // namespace

bool wz_folder_missing(FoFs &fs, const char *cor_path)
{
    for (int i = 0; i < 4; i++) {
        char p[CM_PATH + 16];
        FoStat st;
        if (!sub_path(cor_path, i, p, sizeof(p)) || !fs.stat(p, &st) || !st.dir) {
            return true;
        }
    }
    return false;
}

bool wz_folder_make(FoFs &fs, const char *cor_path, char *failed, int fcap)
{
    failed[0] = 0;
    for (int i = 0; i < 4; i++) {
        char p[CM_PATH + 16];
        FoStat st;
        if (!sub_path(cor_path, i, p, sizeof(p))) {
            snprintf(failed, fcap, "%s", cor_path);
            return false;
        }
        if (fs.stat(p, &st) && st.dir) {
            continue;                                              // what exists stays
        }
        if (!fs.make_dir(p)) {
            snprintf(failed, fcap, "%s", p);
            return false;
        }
    }
    return true;
}

// ---- the cores -----------------------------------------------------------------------------------------------------------------------------
int wz_cores(CmFs &fs, WzCore *out, int max, int *found)
{
    static CmEntry media[8], ents[CM_DIR];
    int n = 0, total = 0;
    int nm = fs.list("/", media, 8);
    for (int i = 0; i < nm; i++) {
        if (!media[i].dir || !strcasecmp(media[i].name, "flash")) {
            continue;                                              // the flash: Gideon's firmware keeps its files there (as cm_scan)
        }
        char dir[CM_PATH];
        snprintf(dir, sizeof(dir), "/%s/cores", media[i].name);
        int ne = fs.list(dir, ents, CM_DIR);
        for (int k = 0; k < ne; k++) {
            size_t l = strlen(ents[k].name);
            if (ents[k].dir || l <= 4 || strcasecmp(ents[k].name + l - 4, ".cor")) {
                continue;
            }
            total++;
            if (n < max) {
                snprintf(out[n].medium, sizeof(out[n].medium), "%s", media[i].name);
                snprintf(out[n].file, sizeof(out[n].file), "%s", ents[k].name);
                n++;
            }
        }
    }
    if (found) {
        *found = total;
    }
    return n;
}

void wz_core_path(const WzCore &c, char *out, int cap)
{
    snprintf(out, cap, "/%s/cores/%s", c.medium, c.file);
}
