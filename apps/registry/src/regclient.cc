// The host's registry client (T239.4.2), logic only: regclient.h says what it is and what it needs. No core is named here (T192 D24).
#include "regclient.h"
#include "corerepair.h"
#include "setloc.h"
#include "regabi.h"
#include "sha256.h"
#include "semver.h"
#include "miniz_tinfl.h"            // T374: the inflater alone (apps/miniz)
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static void copy(char *d, int cap, const char *s)
{
    snprintf(d, cap, "%s", s ? s : "");
}

#define UPDATE_MAX 512           // T412 D2: the biggest <id>.update read; a larger one is not ours and is left alone

// T347 D9: the one comparison in flight: the file open, the SHA-256 so far, and what it was opened for (rows can be made again under it: it checks them at every slice).
struct RcLink {
    int scan;                      // the next row to look at
    int ent, row;                  // the entry and the row being compared
    char cor[FO_PATH_MAX];
    void *h;
    uint8_t *buf;
    sha256_t sha;
    uint64_t done, size;
    uint32_t mtime;
};

const char *rc_result_str(int r)
{
    switch (r) {
    case RCR_OK: return "done";
    case RCR_GATE: return "the registry is not reachable: see the four checks";
    case RCR_NO_INDEX: return "no registry gave a list";
    case RCR_BAD_ROW: return "that does not apply here";
    case RCR_HOME_ASK: return "choose the medium for the cores first";
    case RCR_MENU_FULL: return "the boot menu is full";
    case RCR_NO_ROOM: return "not enough room on the medium";
    case RCR_DOWNLOAD: return "the download failed";
    case RCR_SIZE: return "the file is not the size the registry names";
    case RCR_HASH: return "the file does not match the registry's SHA-256";
    case RCR_NOT_COR: return "the file is not a core this host reads";
    case RCR_WRITE: return "a file could not be written";
    case RCR_OTHER_SOURCE: return "installed from another registry";
    case RCR_CURRENT: return "already installed at this version";
    case RCR_NOT_INSTALLED: return "not installed";
    case RCR_READING: return "still being read";
    case RCR_MENU: return "the boot menu line could not be changed";
    case RCR_RECORD: return "installed, but its source could not be recorded";
    case RCR_BAD_URL: return "not a GitHub repository address";
    case RCR_DUPLICATE: return "that registry is in the list already";
    case RCR_FIXED: return "the official registry stays";
    case RCR_FULL: return "the list of registries is full";
    case RCR_SAVE: return "it could not be stored";
    case RCR_HOME_GONE: return "the medium of the boot menu does not answer";
    case RCR_NO_BEFORE: return "there is no version before";
    case RCR_NO_FIT: return "it needs another firmware than the installed patch";
    }
    return "?";
}

// T407: what a pass over the rows asks of the board, counted and timed for the log
namespace {
enum { T_STAT, T_DIRS, T_COR, T_SOURCE, T_BITS, T_N };
struct RcTimes {
    uint32_t n[T_N], ms[T_N];
} g_times;
struct Timed {
    RcEnv &e;
    int k;
    uint32_t t0;
    Timed(RcEnv &env, int what) : e(env), k(what), t0(env.ms()) { }
    ~Timed() { g_times.n[k]++; g_times.ms[k] += e.ms() - t0; }
};
}  // namespace

// ---- the home medium (D6, S16) ----------------------------------------------------------------------------------------------------------------------

// "/SD/cores/x.cor" -> "SD"
static bool medium_of(const char *path, char *out, int cap)
{
    if (path[0] != '/') {
        return false;
    }
    int n = setloc_volume_len(path + 1);                // "SD" or "SD/Part2" (T358 D15)
    if (n <= 0 || n >= cap) {
        return false;
    }
    memcpy(out, path + 1, n);
    out[n] = 0;
    return strcasecmp(out, "Flash") != 0;
}

bool rc_home_medium(const BootCfg &cfg, char *out, int cap)
{
    if (cfg.def >= 0 && cfg.def < cfg.n && medium_of(cfg.e[cfg.def].path, out, cap)) {
        return true;
    }
    char name[RC_MEDIA + 2][RC_MEDIUM_MAX];
    int count[RC_MEDIA + 2], nm = 0;
    for (int i = 0; i < cfg.n; i++) {
        char m[RC_MEDIUM_MAX];
        if (!medium_of(cfg.e[i].path, m, sizeof(m))) {
            continue;
        }
        int k = 0;
        while (k < nm && strcasecmp(name[k], m)) {
            k++;
        }
        if (k == nm) {
            if (nm == RC_MEDIA + 2) {
                continue;
            }
            copy(name[nm], RC_MEDIUM_MAX, m);
            count[nm++] = 0;
        }
        count[k]++;
    }
    int best = -1;
    for (int k = 0; k < nm; k++) {
        if (best < 0 || count[k] > count[best]) {
            best = k;
        }
    }
    if (best < 0 || (int)strlen(name[best]) >= cap) {
        return false;
    }
    strcpy(out, name[best]);
    return true;
}

// ---- source addresses ---------------------------------------------------------------------------------------------------------------------------

static bool owner_ok(const char *s, int n)
{
    if (n < 1 || n > 39 || s[0] == '-') {
        return false;
    }
    for (int i = 0; i < n; i++) {
        char c = s[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-')) {
            return false;
        }
    }
    return true;
}

static bool repo_ok(const char *s, int n)
{
    if (n < 1 || n > 100 || (n == 1 && s[0] == '.') || (n == 2 && s[0] == '.' && s[1] == '.')) {
        return false;
    }
    for (int i = 0; i < n; i++) {
        char c = s[i];
        if (!((c >= '0' && c <= '9') || (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '-' || c == '_' || c == '.')) {
            return false;
        }
    }
    return true;
}

bool rc_source_url(const char *typed, char *out, int cap, char *name, int ncap)
{
    char t[RC_URL_MAX];
    while (*typed == ' ' || *typed == '\t') {
        typed++;
    }
    if (strlen(typed) >= sizeof(t)) {
        return false;
    }
    strcpy(t, typed);
    int n = (int)strlen(t);
    while (n > 0 && (t[n - 1] == ' ' || t[n - 1] == '\t' || t[n - 1] == '\r' || t[n - 1] == '\n' || t[n - 1] == '/')) {
        t[--n] = 0;
    }
    if (n > 4 && !strcasecmp(t + n - 4, ".git")) {
        t[n -= 4] = 0;
    }
    const char *p = t;
    if (!strncasecmp(p, "https://", 8)) {
        p += 8;
    }
    if (strncasecmp(p, "github.com/", 11)) {
        return false;
    }
    p += 11;
    const char *sl = strchr(p, '/');
    if (!sl || strchr(sl + 1, '/')) {
        return false;
    }
    int on = (int)(sl - p), rn = (int)strlen(sl + 1);
    if (!owner_ok(p, on) || !repo_ok(sl + 1, rn)) {
        return false;
    }
    char nm[RC_NAME_MAX];                                    // no "%.*s": the board's printf (small_printf.cc) has no precision
    if (on + 1 + rn >= (int)sizeof(nm)) {
        return false;
    }
    memcpy(nm, p, on);
    nm[on] = '/';
    memcpy(nm + on + 1, sl + 1, rn + 1);
    char u[RC_URL_MAX];
    int w = snprintf(u, sizeof(u), "https://github.com/%s", nm);
    if (w < 0 || w >= cap || w >= (int)sizeof(u) || (int)strlen(nm) >= ncap) {
        return false;
    }
    strcpy(out, u);
    strcpy(name, nm);
    return true;
}

// ---- a small JSON reader for the index (the registry's indexgen.py writes format 1) -----------------------------------------------------------

namespace {

struct Js {
    const char *p, *e;
};

void ws(Js &j)
{
    while (j.p < j.e && (*j.p == ' ' || *j.p == '\t' || *j.p == '\n' || *j.p == '\r')) {
        j.p++;
    }
}

// A string at j.p; copied into out (cut at cap-1, *over says it was cut). False when it is not a string or does not end.
bool js_str(Js &j, char *out, int cap, bool *over)
{
    ws(j);
    if (j.p >= j.e || *j.p != '"') {
        return false;
    }
    j.p++;
    int n = 0;
    *over = false;
    while (j.p < j.e && *j.p != '"') {
        char c = *j.p++;
        if (c == '\\') {
            if (j.p >= j.e) {
                return false;
            }
            c = *j.p++;
            if (c == 'u') {
                if (j.e - j.p < 4) {
                    return false;
                }
                j.p += 4;
                c = '?';
            } else if (c == 'n' || c == 't' || c == 'r' || c == 'b' || c == 'f') {
                c = ' ';
            }
        }
        if (n + 1 < cap) {
            out[n++] = c;
        } else {
            *over = true;
        }
    }
    if (j.p >= j.e) {
        return false;
    }
    j.p++;
    if (cap > 0) {
        out[n] = 0;
    }
    return true;
}

bool js_skip(Js &j, int depth = 0);

bool js_skip(Js &j, int depth)
{
    ws(j);
    if (j.p >= j.e || depth > 8) {
        return false;
    }
    if (*j.p == '"') {
        char junk[2];
        bool over;
        return js_str(j, junk, sizeof(junk), &over);
    }
    if (*j.p == '{' || *j.p == '[') {
        char close = *j.p == '{' ? '}' : ']';
        j.p++;
        ws(j);
        if (j.p < j.e && *j.p == close) {
            j.p++;
            return true;
        }
        for (;;) {
            if (close == '}') {
                char junk[2];
                bool over;
                if (!js_str(j, junk, sizeof(junk), &over)) {
                    return false;
                }
                ws(j);
                if (j.p >= j.e || *j.p++ != ':') {
                    return false;
                }
            }
            if (!js_skip(j, depth + 1)) {
                return false;
            }
            ws(j);
            if (j.p >= j.e) {
                return false;
            }
            if (*j.p == ',') {
                j.p++;
                continue;
            }
            if (*j.p == close) {
                j.p++;
                return true;
            }
            return false;
        }
    }
    const char *s = j.p;                                         // number, true, false, null
    while (j.p < j.e && *j.p != ',' && *j.p != '}' && *j.p != ']' && *j.p != ' ' && *j.p != '\n' && *j.p != '\r' && *j.p != '\t') {
        j.p++;
    }
    return j.p > s;
}

// An unsigned whole number at j.p. False for anything else.
bool js_uint(Js &j, uint32_t *out)
{
    ws(j);
    const char *s = j.p;
    uint64_t v = 0;
    while (j.p < j.e && *j.p >= '0' && *j.p <= '9') {
        v = v * 10 + (uint64_t)(*j.p - '0');
        if (v > 0xFFFFFFFFull) {
            return false;
        }
        j.p++;
    }
    if (j.p == s || (j.p < j.e && (*j.p == '.' || *j.p == 'e' || *j.p == 'E'))) {
        return false;
    }
    *out = (uint32_t)v;
    return true;
}

bool id_ok(const char *s)
{
    int n = (int)strlen(s);
    if (n < 1 || n >= RC_ID_MAX) {
        return false;
    }
    for (int i = 0; i < n; i++) {
        char c = s[i];
        bool alnum = (c >= '0' && c <= '9') || (c >= 'a' && c <= 'z');
        if (!alnum && !(i > 0 && (c == '_' || c == '-'))) {
            return false;
        }
    }
    return true;
}

bool sha_ok(const char *s)
{
    if (strlen(s) != 64) {
        return false;
    }
    for (int i = 0; i < 64; i++) {
        if (!((s[i] >= '0' && s[i] <= '9') || (s[i] >= 'a' && s[i] <= 'f'))) {
            return false;
        }
    }
    return true;
}

int hexv(char c)
{
    return c >= '0' && c <= '9' ? c - '0' : c >= 'a' && c <= 'f' ? c - 'a' + 10 : -1;
}

// T512 D2: the "older" list of an entry: [{"version": .., "size": n, "sha256": ".."}, ...]. The rows that are whole (a size and 64 lower case hex digits) are kept, the first
// RC_OLDER of them; the rest is read past. False only when the text is not JSON; a list of another shape is skipped, an earlier file is a hint and never an error.
bool js_older(Js &j, RcOlder *out, int *n)
{
    *n = 0;
    ws(j);
    if (j.p >= j.e || *j.p != '[') {
        return js_skip(j);
    }
    j.p++;
    ws(j);
    while (j.p < j.e && *j.p != ']') {
        if (*j.p != '{') {
            if (!js_skip(j)) {
                return false;
            }
        } else {
            j.p++;
            uint32_t size = 0;
            char sha[65] = "";
            bool has_size = false, has_sha = false;
            ws(j);
            while (j.p < j.e && *j.p != '}') {
                char k[12];
                bool over;
                if (!js_str(j, k, sizeof(k), &over)) {
                    return false;
                }
                ws(j);
                if (j.p >= j.e || *j.p++ != ':') {
                    return false;
                }
                bool ok;
                if (!strcmp(k, "size") && !over) {
                    has_size = js_uint(j, &size);
                    ok = has_size || js_skip(j);
                } else if (!strcmp(k, "sha256") && !over) {
                    const bool str = js_str(j, sha, sizeof(sha), &over);
                    has_sha = str && !over;
                    ok = str || js_skip(j);
                } else {
                    ok = js_skip(j);
                }
                if (!ok) {
                    return false;
                }
                ws(j);
                if (j.p < j.e && *j.p == ',') {
                    j.p++;
                    ws(j);
                }
            }
            if (j.p >= j.e) {
                return false;
            }
            j.p++;                                                    // '}'
            if (has_size && has_sha && size > 0 && sha_ok(sha) && *n < RC_OLDER) {
                out[*n].size = size;
                for (int i = 0; i < 32; i++) {
                    out[*n].sha[i] = (uint8_t)(hexv(sha[2 * i]) << 4 | hexv(sha[2 * i + 1]));
                }
                (*n)++;
            }
        }
        ws(j);
        if (j.p < j.e && *j.p == ',') {
            j.p++;
            ws(j);
        }
    }
    if (j.p >= j.e) {
        return false;
    }
    j.p++;                                                            // ']'
    return true;
}

}  // namespace

void RegClient::skipped(int src, const char *id, const char *why)
{
    if (nskip_ < RC_SKIPS) {
        skip_[nskip_].src = src;
        copy(skip_[nskip_].id, RC_ID_MAX, id);
        copy(skip_[nskip_].why, RC_WHY, why);
        nskip_++;
    }
    char l[160];
    snprintf(l, sizeof(l), "registry: skipped %s of %s: %s", id[0] ? id : "an entry", src_[src].name, why);
    env_.log(l);
}

// The accepted entries of `src`, or -1 with src_[src].why (the file is no index of this part).
// T379: the order of a patch's versions: x.y.z, or x.y.zsApB ("1.2.1s2p24"), where the number after `p` counts up within one firmware; a plain x.y.z comes before
// every patch on it. An author's second line on newer sources ends in nC ("1.2.1s2p24n1") and is an entry of its own. Any other form is no version of a patch. The registry orders the same way (tools/patchver.py there).
static bool patch_key(const char *v, uint32_t k[6])
{
    static const char sep[5] = { '.', '.', 's', 'p', 'n' };
    uint32_t n[6] = { 0, 0, 0, 0, 0, 0 };
    int i = 0;
    for (;; i++) {
        int digits = 0;
        while (*v >= '0' && *v <= '9' && digits < 9) {
            n[i] = n[i] * 10 + (uint32_t)(*v++ - '0');
            digits++;
        }
        if (!digits) {
            return false;
        }
        if (!*v) {
            break;
        }
        if (i == 5 || *v != sep[i]) {
            return false;
        }
        v++;
    }
    if (i != 2 && i != 4 && i != 5) {
        return false;
    }
    k[0] = n[0];
    k[1] = n[1];
    k[2] = n[2];
    k[3] = i >= 4 ? n[4] + 1 : 0;
    k[4] = n[3];
    k[5] = n[5];
    return true;
}

// Is `a`, a version the index names, newer than the installed `b`? One that cannot be compared counts as newer when it differs.
static bool patch_newer(const char *a, const char *b)
{
    uint32_t x[6], y[6];
    if (!patch_key(a, x) || !patch_key(b, y)) {
        return strcmp(a, b) != 0;
    }
    for (int i = 0; i < 6; i++) {
        if (x[i] != y[i]) {
            return x[i] > y[i];
        }
    }
    return false;
}

int RegClient::parse_index(int src, const char *text, int n, const char *part)
{
    Js j = { text, text + n };
    ws(j);
    if (j.p >= j.e || *j.p++ != '{') {
        copy(src_[src].why, RC_WHY, "not an index file");
        return -1;
    }
    long format = -1;
    char gotpart[8] = "";
    bool have_entries = false;
    int taken = 0;
    ws(j);
    while (j.p < j.e && *j.p != '}') {
        char key[24];
        bool over;
        if (!js_str(j, key, sizeof(key), &over)) {
            copy(src_[src].why, RC_WHY, "not an index file");
            return -1;
        }
        ws(j);
        if (j.p >= j.e || *j.p++ != ':') {
            copy(src_[src].why, RC_WHY, "not an index file");
            return -1;
        }
        if (!strcmp(key, "format")) {
            uint32_t v;
            if (js_uint(j, &v)) {
                format = (long)v;
            } else {
                format = -2;
                js_skip(j);
            }
        } else if (!strcmp(key, "part")) {
            if (!js_str(j, gotpart, sizeof(gotpart), &over)) {
                copy(src_[src].why, RC_WHY, "not an index file");
                return -1;
            }
        } else if (!strcmp(key, "entries") || !strcmp(key, "patches") || (!strcmp(key, "firmware") && src_[src].official)) {      // T374: the makers' firmware in a list of its own, taken from the official registry only
            const bool fwl = key[0] == 'f';
            const bool ptl = key[0] == 'p';                                 // T379: the patches in a list of their own: a host before it skips the key
            have_entries = have_entries || (!fwl && !ptl);
            ws(j);
            if (j.p >= j.e || *j.p++ != '[') {
                copy(src_[src].why, RC_WHY, "entries is not a list");
                return -1;
            }
            ws(j);
            while (j.p < j.e && *j.p != ']') {
                if (*j.p != '{') {
                    copy(src_[src].why, RC_WHY, "an entry is not an object");
                    return -1;
                }
                j.p++;
                RcEntry e;
                memset(&e, 0, sizeof(e));
                e.src = src;
                e.listed = RCL_STABLE;
                char kind[8] = "", listed[8] = "", idc[12] = "", why[RC_WHY] = "";
                uint32_t vk[6];
                RcOlder oldr[RC_OLDER];
                int nold = 0;
                bool has_size = false, has_ver = false, has_url = false, has_sha = false, has_name = false, has_kind = false;
                ws(j);
                while (j.p < j.e && *j.p != '}') {
                    char k[16];
                    if (!js_str(j, k, sizeof(k), &over)) {
                        copy(src_[src].why, RC_WHY, "not an index file");
                        return -1;
                    }
                    ws(j);
                    if (j.p >= j.e || *j.p++ != ':') {
                        copy(src_[src].why, RC_WHY, "not an index file");
                        return -1;
                    }
                    bool ok = true, cut = false;
                    if (!strcmp(k, "id")) {
                        ok = js_str(j, e.id, sizeof(e.id), &cut);
                    } else if (!strcmp(k, "name")) {
                        ok = js_str(j, e.name, sizeof(e.name), &cut);
                        has_name = true;
                    } else if (!strcmp(k, "kind")) {
                        ok = js_str(j, kind, sizeof(kind), &cut);
                        has_kind = true;
                    } else if (!strcmp(k, "listed")) {
                        ok = js_str(j, listed, sizeof(listed), &cut);
                    } else if (!strcmp(k, "version")) {
                        ok = js_str(j, e.version, sizeof(e.version), &cut);
                        has_ver = true;
                    } else if (!strcmp(k, "url")) {
                        ok = js_str(j, e.url, sizeof(e.url), &cut);
                        has_url = true;
                    } else if (!strcmp(k, "sha256")) {
                        ok = js_str(j, e.sha256, sizeof(e.sha256), &cut);
                        has_sha = true;
                    } else if (!strcmp(k, "idcode")) {
                        ok = js_str(j, idc, sizeof(idc), &cut);
                    } else if (!strcmp(k, "older")) {                          // T512 D2: earlier files; every reader before it skips the key
                        ok = js_older(j, oldr, &nold);
                    } else if (ptl && !strcmp(k, "fw")) {
                        ok = js_str(j, e.fwid, sizeof(e.fwid), &cut);
                    } else if (ptl && !strcmp(k, "fwname")) {
                        ok = js_str(j, e.fwname, sizeof(e.fwname), &cut);
                    } else if (ptl && !strcmp(k, "fwver")) {
                        ok = js_str(j, e.fwver, sizeof(e.fwver), &cut);
                    } else if (ptl && !strcmp(k, "bits")) {
                        ok = js_str(j, e.bits, sizeof(e.bits), &cut);
                    } else if (fwl && !strcmp(k, "site")) {
                        ok = js_str(j, e.site, sizeof(e.site), &cut);
                    } else if (fwl && !strcmp(k, "offset")) {
                        ok = js_uint(j, &e.offset);
                    } else if (fwl && !strcmp(k, "packed")) {
                        ok = js_uint(j, &e.packed);
                    } else if (fwl && !strcmp(k, "unpacked")) {
                        ok = js_uint(j, &e.unpacked);
                    } else if (!strcmp(k, "size")) {
                        ok = js_uint(j, &e.size);
                        has_size = true;
                        if (!ok && !why[0]) {
                            copy(why, sizeof(why), "size is not a whole number");
                            ok = js_skip(j);
                        }
                    } else {
                        ok = js_skip(j);
                    }
                    if (!ok) {
                        copy(src_[src].why, RC_WHY, "not an index file");
                        return -1;
                    }
                    if (cut && !why[0]) {
                        snprintf(why, sizeof(why), "%s is too long", k);
                    }
                    ws(j);
                    if (j.p < j.e && *j.p == ',') {
                        j.p++;
                        ws(j);
                    }
                }
                if (j.p >= j.e) {
                    copy(src_[src].why, RC_WHY, "the index ends inside an entry");
                    return -1;
                }
                j.p++;                                                    // '}'
                if (!why[0]) {
                    if (!e.id[0] || !id_ok(e.id)) {
                        copy(why, sizeof(why), "no usable id");
                    } else if (!has_name || !e.name[0]) {
                        copy(why, sizeof(why), "no name");
                    } else if (ptl && (!has_kind || strcmp(kind, "patch") || strlen(e.id) > RC_PATCH_ID_MAX)) {
                        copy(why, sizeof(why), "not a patch entry");
                    } else if (!fwl && !ptl && (!has_kind || (strcmp(kind, "core") && strcmp(kind, "host")))) {
                        copy(why, sizeof(why), "kind is neither core nor host");
                    } else if (!has_ver || !e.version[0]) {
                        copy(why, sizeof(why), "no version");
                    } else if (ptl && !patch_key(e.version, vk)) {
                        copy(why, sizeof(why), "its version is not a patch's");
                    } else if (ptl && (!id_ok(e.fwid) || !e.fwname[0] || !e.fwver[0] || !sha_ok(e.bits))) {
                        copy(why, sizeof(why), "it names no firmware");
                    } else if (!has_url || strncmp(e.url, "https://", 8)) {
                        copy(why, sizeof(why), "no https url");
                    } else if (strncasecmp(e.url, "https://github.com/", 19) && !(fwl && !strncasecmp(e.url, "https://downloads.commodore.net/", 32))) {
                        copy(why, sizeof(why), "its file is not on github.com");   // T239.4 D3: an entry's file is a GitHub release asset
                    } else if (!has_size || e.size == 0) {
                        copy(why, sizeof(why), "no size");
                    } else if (fwl && (!e.site[0] || !e.packed || !e.unpacked || e.unpacked > RC_FW_MAX || e.offset >= e.size || e.packed > e.size - e.offset)) {
                        copy(why, sizeof(why), "its place in the zip is not usable");
                    } else if (!has_sha || !sha_ok(e.sha256)) {
                        copy(why, sizeof(why), "no SHA-256");
                    } else if (listed[0] && strcmp(listed, "stable") && strcmp(listed, "test") && strcmp(listed, "hidden")) {
                        snprintf(why, sizeof(why), "listed is '%s'", listed);
                    } else if (idc[0] && strlen(idc) != 8) {
                        copy(why, sizeof(why), "idcode is not 8 hex digits");
                    }
                }
                if (!why[0]) {
                    for (int i = 0; i < nent_; i++) {
                        if (ent_[i].src == src && !strcmp(ent_[i].id, e.id)) {
                            copy(why, sizeof(why), "the id is there twice");
                        }
                    }
                }
                if (!why[0] && nent_ >= RC_ENTRIES) {
                    snprintf(why, sizeof(why), "more than %d entries", RC_ENTRIES);
                }
                if (why[0]) {
                    skipped(src, e.id, why);
                } else {
                    e.kind = ptl ? RCK_PATCH : !fwl && !strcmp(kind, "host") ? RCK_HOST : RCK_CORE;
                    e.fw = fwl;
                    e.listed = !strcmp(listed, "hidden") ? RCL_HIDDEN : !strcmp(listed, "test") ? RCL_TEST : RCL_STABLE;
                    e.idcode = idc[0] ? (uint32_t)strtoul(idc, 0, 16) : 0;
                    if (nold > 0 && e.kind == RCK_CORE && !old_) {
                        old_ = (RcOlder *)calloc((size_t)RC_ENTRIES * RC_OLDER, sizeof(RcOlder));
                    }
                    e.nolder = (e.kind == RCK_CORE && old_) ? nold : 0;
                    if (e.nolder) {
                        memcpy(&old_[nent_ * RC_OLDER], oldr, (size_t)nold * sizeof(RcOlder));
                    }
                    ent_[nent_++] = e;
                    taken++;
                }
                ws(j);
                if (j.p < j.e && *j.p == ',') {
                    j.p++;
                    ws(j);
                }
            }
            if (j.p >= j.e) {
                copy(src_[src].why, RC_WHY, "the index ends inside the list");
                return -1;
            }
            j.p++;                                                        // ']'
        } else if (!js_skip(j)) {
            copy(src_[src].why, RC_WHY, "not an index file");
            return -1;
        }
        ws(j);
        if (j.p < j.e && *j.p == ',') {
            j.p++;
            ws(j);
        }
    }
    if (format != 1) {
        snprintf(src_[src].why, RC_WHY, "index format %d is not read by this host", (int)format);   // no "%ld" on the board
        return -1;
    }
    if (!have_entries) {
        copy(src_[src].why, RC_WHY, "no entries");
        return -1;
    }
    if (gotpart[0] && strcmp(gotpart, part)) {
        snprintf(src_[src].why, RC_WHY, "the index is for part %s, this board is %s", gotpart, part);
        return -1;
    }
    return taken;
}

// ---- files -------------------------------------------------------------------------------------------------------------------------------------

namespace {

bool is_file(FoFs &fs, const char *path)
{
    FoStat st;
    return fs.stat(path, &st) && !st.dir;
}

// T412: both renames of a replace failed: nothing touches the two files until F5 is opened again, which repairs them
bool is_cut(FoFs &fs, const char *cor, RcOutcome *o)
{
    if (!core_cut(fs, cor)) {
        return false;
    }
    snprintf(o->why, RC_WHY, "%s could not be written; F5 sorts it out when it opens", cor);
    return true;
}

int read_text(FoFs &fs, const char *path, char *buf, int cap)
{
    void *h = fs.open_read(path);
    if (!h) {
        return -1;
    }
    int n = 0;
    for (;;) {
        int r = fs.read(h, buf + n, (uint32_t)(cap - 1 - n));
        if (r <= 0) {
            break;
        }
        n += r;
        if (n >= cap - 1) {
            break;
        }
    }
    fs.close(h);
    buf[n] = 0;
    return n;
}

// The SHA-256 of a file as the medium gives it back, and its size (the .part left over from a cut download, load()). false: it cannot be read.
bool file_sha(FoFs &fs, const char *path, char hex[65], uint64_t *size)
{
    void *h = fs.open_read(path);
    uint8_t *buf = h ? (uint8_t *)malloc(4096) : 0;
    if (!buf) {
        if (h) {
            fs.close(h);
        }
        return false;
    }
    sha256_t c;
    sha256_init(&c);
    *size = 0;
    int r;
    while ((r = fs.read(h, buf, 4096)) > 0) {
        sha256_update(&c, buf, (uint32_t)r);
        *size += (uint32_t)r;
    }
    free(buf);
    fs.close(h);
    if (r < 0) {
        return false;
    }
    uint8_t dig[32];
    sha256_final(&c, dig);
    sha256_hex(dig, hex);
    return true;
}

bool write_text(FoFs &fs, const char *path, const char *text)
{
    void *h = fs.open_write(path);
    if (!h) {
        return false;
    }
    bool ok = fs.write(h, text, (uint32_t)strlen(text));
    return fs.close(h) && ok;
}

// "key=value" line of a small record: the value, "" when there is none
void rec_get(const char *text, const char *key, char *out, int cap)
{
    out[0] = 0;
    size_t kl = strlen(key);
    const char *p = text;
    while (*p) {
        const char *e = strchr(p, '\n');
        int len = e ? (int)(e - p) : (int)strlen(p);
        if ((size_t)len > kl && !strncmp(p, key, kl) && p[kl] == '=') {
            int vl = len - (int)kl - 1;
            while (vl > 0 && (p[kl + vl] == '\r' || p[kl + vl] == ' ')) {
                vl--;
            }
            if (vl >= cap) {
                vl = cap - 1;
            }
            memcpy(out, p + kl + 1, vl);
            out[vl] = 0;
            return;
        }
        if (!e) {
            break;
        }
        p = e + 1;
    }
}

int cmp_path(const char *a, const char *b) { return strcasecmp(a, b); }

}  // namespace

// ---- the client -------------------------------------------------------------------------------------------------------------------------------

RegClient::RegClient(RcEnv &env)
    : env_(env), nsrc_(0), nent_(0), nrows_(0), nskip_(0), nloose_(0), prog_(0), prog_ctx_(0), aprog_(0), aprog_ctx_(0), batch_(false), watch_(0), read_(0),
      read_utc_(0), wstep_(0), sess_in_(false), snap_(0), npend_(0), tpend_(0), seen_(0), nseen_(0), extra_(0), nextra_(0), noted_(false), relist_(false), kfsize_(0),
      kfmtime_(0), link_(0), old_(0)
{
    kfpath_[0] = 0;
    memset(srcsum_, 0, sizeof(srcsum_));
    memset(kbody_, 0, sizeof(kbody_));
    memset(klen_, 0, sizeof(klen_));
    memset(ketag_, 0, sizeof(ketag_));
    iwhy_[0] = 0;
    memset(src_, 0, sizeof(src_));
    memset(ent_, 0, sizeof(ent_));
    memset(rows_, 0, sizeof(rows_));
    memset(loose_, 0, sizeof(loose_));
    memset(skip_, 0, sizeof(skip_));
    home_[0] = 0;
    load_sources();
}

static bool g_sources_bad;                                              // the file of the added sources is there and could not be read: it is not written over

static void text_sum(const char *t, int n, uint8_t out[32])
{
    sha256_t c;
    sha256_init(&c);
    sha256_update(&c, (const uint8_t *)t, n > 0 ? (uint32_t)n : 0);
    sha256_final(&c, out);
}

void RegClient::load_sources()
{
    nsrc_ = 1;
    copy(src_[0].url, RC_URL_MAX, RC_OFFICIAL_URL);
    char nm[RC_NAME_MAX], u[RC_URL_MAX];
    rc_source_url(RC_OFFICIAL_URL, u, sizeof(u), nm, sizeof(nm));
    copy(src_[0].name, sizeof(src_[0].name), nm);
    src_[0].official = true;
    static char text[RC_SOURCES * (RC_URL_MAX + 2) + 8];
    int n = env_.sources_load(text, (int)sizeof(text) - 1);
    g_sources_bad = n < -1;
    text_sum(text, n, srcsum_);
    if (n <= 0) {
        return;
    }
    text[n] = 0;
    const char *p = text;
    while (*p && nsrc_ < RC_SOURCES) {
        const char *e = strchr(p, '\n');
        char line[RC_URL_MAX + 2];
        int len = e ? (int)(e - p) : (int)strlen(p);
        if (len < (int)sizeof(line)) {
            memcpy(line, p, len);
            line[len] = 0;
            char url[RC_URL_MAX], name[RC_NAME_MAX];
            bool dup = false;
            if (rc_source_url(line, url, sizeof(url), name, sizeof(name))) {
                for (int i = 0; i < nsrc_; i++) {
                    dup = dup || !cmp_path(src_[i].url, url);
                }
                if (!dup) {
                    RcSource &s = src_[nsrc_++];
                    copy(s.url, sizeof(s.url), url);
                    copy(s.name, sizeof(s.name), name);
                }
            }
        }
        if (!e) {
            break;
        }
        p = e + 1;
    }
}

bool RegClient::save_sources()
{
    static char text[RC_SOURCES * (RC_URL_MAX + 2) + 8];
    int n = 0;
    for (int i = 1; i < nsrc_; i++) {
        n += snprintf(text + n, sizeof(text) - n, "%s\n", src_[i].url);
    }
    if (!env_.sources_save(text, n)) {
        return false;
    }
    text_sum(text, n, srcsum_);
    relist_ = true;                                                  // F7: the kept file names the old list
    return true;
}

RcResult RegClient::source_add(const char *typed)
{
    char url[RC_URL_MAX], name[RC_NAME_MAX];
    if (!rc_source_url(typed, url, sizeof(url), name, sizeof(name))) {
        return RCR_BAD_URL;
    }
    if (g_sources_bad) {
        load_sources();
        if (g_sources_bad) {
            return RCR_SAVE;
        }
    }
    for (int i = 0; i < nsrc_; i++) {
        if (!cmp_path(src_[i].url, url)) {
            return RCR_DUPLICATE;
        }
    }
    if (nsrc_ >= RC_SOURCES) {
        return RCR_FULL;
    }
    RcSource &s = src_[nsrc_];
    memset(&s, 0, sizeof(s));
    copy(s.url, sizeof(s.url), url);
    copy(s.name, sizeof(s.name), name);
    kept_drop(nsrc_);
    nsrc_++;
    if (!save_sources()) {
        nsrc_--;
        return RCR_SAVE;
    }
    return RCR_OK;
}

RcResult RegClient::source_remove(int i)
{
    link_stop();                                                        // T347 D9: a comparison in flight ends with anything that changes rows or files
    if (i < 0 || i >= nsrc_) {
        return RCR_BAD_ROW;
    }
    if (src_[i].official) {
        return RCR_FIXED;
    }
    RcSource keep = src_[i];
    for (int k = i; k + 1 < nsrc_; k++) {
        src_[k] = src_[k + 1];
    }
    nsrc_--;
    if (!save_sources()) {
        for (int k = nsrc_; k > i; k--) {
            src_[k] = src_[k - 1];
        }
        src_[i] = keep;
        nsrc_++;
        return RCR_SAVE;
    }
    kept_drop(i);
    for (int k = i; k < nsrc_; k++) {
        kbody_[k] = kbody_[k + 1];
        klen_[k] = klen_[k + 1];
        copy(ketag_[k], RC_ETAG_MAX, ketag_[k + 1]);
    }
    kbody_[nsrc_] = 0;
    int drop = i;                                          // the entries of that source go; the later sources move up one
    int w = 0;
    for (int k = 0; k < nent_; k++) {
        if (ent_[k].src == drop) {
            continue;
        }
        ent_[w] = ent_[k];
        if (old_ && w != k) {
            memcpy(&old_[w * RC_OLDER], &old_[k * RC_OLDER], RC_OLDER * sizeof(RcOlder));
        }
        if (ent_[w].src > drop) {
            ent_[w].src--;
        }
        w++;
    }
    nent_ = w;
    nskip_ = 0;
    rows_make(false);
    return RCR_OK;
}

RcResult RegClient::set_show_test(bool on)
{
    link_stop();                                                        // T347 D9: a comparison in flight ends with anything that changes rows or files
    if (!env_.set_show_test(on)) {
        return RCR_SAVE;
    }
    rows_make(false);
    return RCR_OK;
}

bool RegClient::gate(HttpsGate *g)
{
    memset(g, 0, sizeof(*g));
    return https_gate(g);
}

namespace {

// D10: the screen's watch, written by the task that runs the transfer (regclient.h RcWatch: `seq` odd while it is written)
void wput(RcWatch *w, int step, const char *host, uint32_t done, uint32_t total)
{
    if (!w) {
        return;
    }
    w->seq = w->seq + 1;
    __sync_synchronize();
    w->step = step;
    if (host) {
        copy(w->host, (int)sizeof(w->host), host);
    }
    w->done = done;
    w->total = total;
    __sync_synchronize();
    w->seq = w->seq + 1;
}

struct Buf {
    char *p;
    int n, cap;
    bool over;
    RcWatch *w;
};

int buf_sink(void *c, const uint8_t *d, size_t n)
{
    Buf *b = (Buf *)c;
    if (b->n + (int)n > b->cap) {
        b->over = true;
        return 1;
    }
    memcpy(b->p + b->n, d, n);
    b->n += (int)n;
    if (b->w) {
        wput(b->w, RCS_INDEX, 0, (uint32_t)b->n, b->w->total);
    }
    return 0;
}

// The kept file (D10, T407 D5): "TRXRIDX2", the FPGA part, the second it was read, the sources (address, read or not, why not, the server's mark, the index as
// it came), the SHA-256 of all of it. Numbers little endian; a text is its length (16 bits) and its bytes. It counts over a host update: it holds what came from
// the server, and it is parsed anew.
const char KEEP_MAGIC[8] = { 'T', 'R', 'X', 'R', 'I', 'D', 'X', '2' };

struct Out {
    uint8_t *p;
    uint32_t n, cap;
    void put(const void *d, uint32_t k)
    {
        if (n + k <= cap) {
            memcpy(p + n, d, k);
        }
        n += k;
    }
    void u32(uint32_t v)
    {
        const uint8_t b[4] = { (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16), (uint8_t)(v >> 24) };
        put(b, 4);
    }
    void str(const char *t)
    {
        const uint32_t k = (uint32_t)strlen(t);
        const uint8_t b[2] = { (uint8_t)k, (uint8_t)(k >> 8) };
        put(b, 2);
        put(t, k);
    }
};

struct In {
    const uint8_t *p, *e;
    bool bad;
    const uint8_t *take(uint32_t k)
    {
        if (bad || (uint32_t)(e - p) < k) {
            bad = true;
            return 0;
        }
        const uint8_t *r = p;
        p += k;
        return r;
    }
    uint32_t u32()
    {
        const uint8_t *b = take(4);
        return b ? (uint32_t)b[0] | (uint32_t)b[1] << 8 | (uint32_t)b[2] << 16 | (uint32_t)b[3] << 24 : 0;
    }
    bool str(char *out, int cap)
    {
        const uint8_t *b = take(2);
        const uint32_t k = b ? (uint32_t)b[0] | (uint32_t)b[1] << 8 : 0;
        const uint8_t *t = take(k);
        if (!t || (int)k >= cap) {
            bad = true;
            out[0] = 0;
            return false;
        }
        memcpy(out, t, k);
        out[k] = 0;
        return true;
    }
};

const char *part_of(int fpga_type) { return fpga_type == 2 ? "t50" : fpga_type == 3 ? "t100" : 0; }

// A whole small file into the heap (one byte more, a 0 after it); null when it is not there or is bigger than cap
uint8_t *read_all(FoFs &fs, const char *path, uint32_t cap, uint32_t *n)
{
    FoStat st;
    *n = 0;
    if (!fs.stat(path, &st) || st.dir || st.size > cap) {
        return 0;
    }
    uint8_t *b = (uint8_t *)malloc((size_t)st.size + 1);
    void *h = b ? fs.open_read(path) : 0;
    if (!h) {
        free(b);
        return 0;
    }
    uint32_t k = 0;
    int r;
    while (k < st.size && (r = fs.read(h, b + k, (uint32_t)st.size - k)) > 0) {
        k += (uint32_t)r;
    }
    fs.close(h);
    b[k] = 0;
    *n = k;
    return b;
}

// The settings folder of the host (RcEnv::keep_file, sessions_file): made when it is not there
bool write_flash(FoFs &fs, const char *path, const uint8_t *d, uint32_t n)
{
    char dir[FO_PATH_MAX];
    copy(dir, sizeof(dir), path);
    char *sl = strrchr(dir, '/');
    if (sl) {
        *sl = 0;
        FoStat st;
        if (!fs.stat(dir, &st)) {
            fs.make_dir(dir);
        }
    }
    void *h = fs.open_write(path);
    if (!h) {
        return false;
    }
    const bool ok = fs.write(h, d, n);
    return fs.close(h) && ok;
}

}  // namespace

// What index_read got (on the heap until index_take): per source read or not, why not, and the index as it came
struct RcRead {
    RcResult r;
    uint32_t utc;
    const char *part;
    bool ok[RC_SOURCES];
    char why[RC_SOURCES][RC_WHY];
    char *body[RC_SOURCES];
    int len[RC_SOURCES];
    bool same[RC_SOURCES];                       // E9: as the kept one (304, or the same bytes)
    char etag[RC_SOURCES][RC_ETAG_MAX];
};

static void read_free(RcRead *rd)
{
    if (rd) {
        for (int i = 0; i < RC_SOURCES; i++) {
            free(rd->body[i]);
        }
        free(rd);
    }
}

// T407: F5 is left and the host keeps the client for the next opening: nothing runs on, no connection stays, the table is on the card (F9)
void RegClient::park()
{
    link_stop();
    env_.cor_save();
    noted_ = false;
    free(extra_);
    extra_ = 0;
    nextra_ = 0;
    home_[0] = 0;                                                   // the answer to "which medium" holds until F5 is left
    https_close_all();                                              // T331 P1 (#447): F5 closes: the kept TLS connections end
}

// T407: the next opening of a kept client: only the folders are listed and the rows made. False (the caller makes a new client): there is no list, the added
// registries are not the ones it has, or the kept file is not the one it read or wrote (another card, removed, written by someone else).
bool RegClient::resume()
{
    static char text[RC_SOURCES * (RC_URL_MAX + 2) + 8];
    const char *kf = env_.keep_file();
    uint64_t size = 0;
    uint32_t mtime = 0;
    if (relist_ || !read_utc_ || !kf || strcmp(kf, kfpath_) || !env_.file_date(kf, &size, &mtime) || size != kfsize_ || mtime != kfmtime_) {
        return false;
    }
    const uint32_t t0 = env_.ms();
    uint8_t sum[32];
    const int n = env_.sources_load(text, (int)sizeof(text) - 1);
    text_sum(text, n, sum);
    if (n < -1 || memcmp(sum, srcsum_, 32)) {
        return false;
    }
    iwhy_[0] = 0;
    const uint32_t t1 = env_.ms();
    scan();
    repair_cut();                                                       // T412 D4
    const uint32_t t2 = env_.ms();
    rows_make(false);
    const uint32_t t3 = env_.ms();
    if (!npend_) {
        env_.cor_save();
    }
    char l[160];
    snprintf(l, sizeof(l), "registry: time: kept client: checks %u ms, folders %u ms, rows %u ms, table %u ms", (unsigned)(t1 - t0), (unsigned)(t2 - t1), (unsigned)(t3 - t2),
             (unsigned)(env_.ms() - t3));
    env_.log(l);
    return true;
}

// The kept file as this client knows it (resume)
void RegClient::stamp_take(const char *kf)
{
    copy(kfpath_, sizeof(kfpath_), kf);
    if (!env_.file_date(kf, &kfsize_, &kfmtime_)) {
        kfpath_[0] = 0;
    }
}

RegClient::~RegClient()
{
    park();
    free(seen_);
    free(link_);
    free(old_);
    snap_free();
    for (int i = 0; i < RC_SOURCES; i++) {
        free(kbody_[i]);
    }
    read_free(read_);
}

// D11: the TLS sessions of the file, once per client (F5 opens; an action that runs without F5's list); a file that does not decode is ignored, and the
// next image is written over it
void RegClient::sessions_in()
{
    if (sess_in_) {
        return;
    }
    sess_in_ = true;
    const char *sf = env_.sessions_file();
    if (!sf) {
        return;                                                     // T358 review F1: the medium of the settings is not there: the sessions are kept in memory only
    }
    uint32_t n = 0;
    uint8_t *b = read_all(env_.fs(), sf, HTTPS_SESSIONS_IMAGE, &n);
    const int k = https_sessions_take(b ? b : (const uint8_t *)"", b ? n : 0);
    free(b);
    if (b && k < 0) {
        char l[96];
        snprintf(l, sizeof(l), "registry: %s does not decode: ignored, the next one is written over it", sf);
        env_.log(l);
    }
}

// D11: the sessions to the file when one came or went; none left: the file goes. Only on the flash drive; the bytes never reach the log.
void RegClient::sessions_out()
{
    const char *sf = env_.sessions_file();
    if (!sf || !https_sessions_changed()) {
        return;
    }
    uint8_t *b = (uint8_t *)malloc(HTTPS_SESSIONS_IMAGE);
    const int n = b ? https_sessions_image(b, HTTPS_SESSIONS_IMAGE) : -1;
    FoFs &fs = env_.fs();
    char l[120];
    if (n > 0 && b[8] == 0) {                                       // the count: no session left
        fs.remove(sf);
    } else if (n > 0) {
        snprintf(l, sizeof(l), "registry: %d TLS session%s kept in %s", b[8], b[8] == 1 ? "" : "s", sf);
        if (write_flash(fs, sf, b, (uint32_t)n)) {
            env_.log(l);
        } else {
            snprintf(l, sizeof(l), "registry: %s could not be written", sf);
            env_.log(l);
        }
    }
    free(b);
}

RcResult RegClient::load()
{
    link_stop();                                                        // T347 D9: a comparison in flight ends with anything that changes rows or files
    HttpsGate g;
    sessions_in();
    index_read(&g);
    snap_free();                                                        // the folders as they are now
    const RcResult r = index_take();
    if (npend_) {                                                       // on one task, with nothing shown meanwhile: everything is read now
        rows_make(true);
    }
    env_.cor_save();
    return r;
}

// D10: the kept list. Refused (false, nothing changes but the log line): not there, does not decode (its SHA-256), another host or app build, another FPGA
// part, another list of sources, an index that no longer parses.
bool RegClient::index_kept()
{
    const uint32_t ts = env_.ms();
    sessions_in();
    const char *kf = env_.keep_file();
    if (!kf) {
        return false;                                               // T358 review F1: no medium for the settings: nothing is kept, nothing is read
    }
    FoFs &fs = env_.fs();
    uint32_t n = 0;
    const uint32_t t0 = env_.ms();
    uint8_t *b = read_all(fs, kf, RC_KEEP_MAX, &n);
    if (!b) {
        return false;
    }
    const uint32_t t_read = env_.ms();
    uint32_t t_sum = t_read;
    const char *why = 0;
    char t[RC_URL_MAX];
    const char *part = part_of(env_.fpga_type());
    uint8_t dig[32];
    if (n < sizeof(KEEP_MAGIC) + 32) {
        why = "too short";
    } else {
        sha256_t c;
        sha256_init(&c);
        sha256_update(&c, b, n - 32);
        sha256_final(&c, dig);
        t_sum = env_.ms();
        if (memcmp(dig, b + n - 32, 32) || memcmp(b, KEEP_MAGIC, sizeof(KEEP_MAGIC))) {
            why = "it does not decode";
        }
    }
    In in = { b + sizeof(KEEP_MAGIC), b + n - 32, false };
    uint32_t utc = 0;
    const uint8_t *body[RC_SOURCES];
    uint32_t len[RC_SOURCES];
    bool ok[RC_SOURCES];
    char swhy[RC_SOURCES][RC_WHY];
    char etag[RC_SOURCES][RC_ETAG_MAX];
    if (!why && (!in.str(t, sizeof(t)) || !part || strcmp(t, part))) {
        why = "it is of another FPGA part";
    }
    if (!why) {
        utc = in.u32();
        if (in.u32() != (uint32_t)nsrc_) {
            why = "the list of registries changed";
        }
    }
    for (int i = 0; !why && i < nsrc_; i++) {
        if (!in.str(t, sizeof(t)) || strcmp(t, src_[i].url)) {
            why = "the list of registries changed";
            break;
        }
        const uint8_t *o = in.take(1);
        ok[i] = o && *o;
        in.str(swhy[i], RC_WHY);
        in.str(etag[i], RC_ETAG_MAX);
        len[i] = in.u32();
        body[i] = in.take(len[i]);
        if (in.bad) {
            why = "it does not decode";
        }
    }
    if (!why && in.p != in.e) {
        why = "it does not decode";
    }
    if (!why) {
        nent_ = 0;
        nskip_ = 0;
        for (int i = 0; i < nsrc_ && !why; i++) {
            src_[i].ok = false;
            copy(src_[i].why, RC_WHY, swhy[i]);
            if (!ok[i]) {
                continue;
            }
            char *tx = (char *)malloc(len[i] + 1);                  // parse_index reads a text with a 0 after it
            if (!tx) {
                why = "no heap";
                break;
            }
            memcpy(tx, body[i], len[i]);
            tx[len[i]] = 0;
            const int before = nent_;
            if (parse_index(i, tx, (int)len[i], part) < 0) {
                nent_ = before;
                why = "an index in it no longer parses";
                free(tx);
            } else {
                src_[i].ok = true;
                kept_drop(i);
                kbody_[i] = tx;
                klen_[i] = (int)len[i];
                copy(ketag_[i], RC_ETAG_MAX, etag[i]);
            }
        }
        if (why) {
            nent_ = 0;
            nskip_ = 0;
            for (int i = 0; i < nsrc_; i++) {
                src_[i].ok = false;
                src_[i].why[0] = 0;
                kept_drop(i);
            }
        }
    }
    free(b);
    if (why) {
        char l[160];
        snprintf(l, sizeof(l), "registry: %s is not taken (%s): the list is read anew", kf, why);
        env_.log(l);
        return false;
    }
    read_utc_ = utc;
    relist_ = false;
    stamp_take(kf);
    const uint32_t t_parsed = env_.ms();
    scan();
    repair_cut();                                                       // T412 D4: also without a network
    rows_make(false);                                                   // from the card: what is not kept yet is read in steps
    if (!npend_) {
        env_.cor_save();
    }
    char l[160];
    snprintf(l, sizeof(l), "registry: time: kept index: sessions %u ms, read %u ms, checksum %u ms, parse %u ms, rows %u ms", (unsigned)(t0 - ts), (unsigned)(t_read - t0),
             (unsigned)(t_sum - t_read), (unsigned)(t_parsed - t_sum), (unsigned)(env_.ms() - t_parsed));
    env_.log(l);
    return true;
}

int RegClient::watch_cb(void *ctx, int what, const char *host, int64_t n)
{
    RegClient *c = (RegClient *)ctx;
    RcWatch *w = c->watch_;
    const bool on = c->wstep_ == RCS_FILE && w && w->from;                    // D13: a resumed download counts on from the byte it asks from
    if (what == HTTPS_W_CONNECT) {
        wput(w, RCS_CONNECT, host, on ? w->from : 0, on ? w->total : 0);
    } else if (what == HTTPS_W_BODY) {
        wput(w, c->wstep_, 0, on ? w->from : 0, on ? w->total : n > 0 && n < 0x7fffffff ? (uint32_t)n : 0);
    }
    if (c->wstep_ == RCS_FILE && c->prog_ && w && w->step == RCS_CONNECT) {   // a download runs on the screen's task: while it connects the screen paints too,
        if (c->prog_(c->prog_ctx_, w->done, w->total)) {                      // and <- stops it there (in the bytes the sink calls it)
            return 1;
        }
    }
    return w && w->cancel ? 1 : 0;
}

// D10: the network half: no file, nothing the screen shows (count, row, entry, source) is touched; it may run on a task of its own
RcResult RegClient::index_read(HttpsGate *g)
{
    read_free(read_);
    read_ = (RcRead *)calloc(1, sizeof(RcRead));
    RcRead *rd = read_;
    if (!rd) {
        memset(g, 0, sizeof(*g));
        return RCR_NO_INDEX;
    }
    rd->r = RCR_NO_INDEX;
    wput(watch_, RCS_CHECKS, 0, 0, 0);
    if (!gate(g)) {
        rd->r = RCR_GATE;
        return rd->r;
    }
    rd->part = part_of(env_.fpga_type());
    char *scratch = rd->part ? (char *)malloc(RC_INDEX_MAX + 1) : 0;
    wstep_ = RCS_INDEX;
    https_watch(watch_cb, this);
    int good = 0;
    bool stop = false;
    for (int i = 0; i < nsrc_ && !stop; i++) {
        if (!rd->part) {
            copy(rd->why[i], RC_WHY, "this board's FPGA part has no registry index");
            continue;
        }
        if (!scratch) {
            copy(rd->why[i], RC_WHY, "no heap for the index");
            continue;
        }
        if (watch_) {
            RcWatch *w = watch_;
            w->seq = w->seq + 1;
            __sync_synchronize();
            w->src = i;
            w->nsrc = nsrc_;
            copy(w->name, (int)sizeof(w->name), src_[i].name);
            __sync_synchronize();
            w->seq = w->seq + 1;
        }
        char url[RC_URL_MAX + 48];
        snprintf(url, sizeof(url), "%s/releases/download/index/index-%s.json", src_[i].url, rd->part);
        Buf b = { scratch, 0, RC_INDEX_MAX, false, watch_ };
        char why[RC_WHY] = "";
        int st = https_get_marked(url, kbody_[i] ? ketag_[i] : "", rd->etag[i], RC_ETAG_MAX, buf_sink, &b, why, sizeof(why));
        if (st == 304 && kbody_[i] && klen_[i] <= RC_INDEX_MAX) {       // E9: nothing came: the kept one is the server's
            memcpy(scratch, kbody_[i], (size_t)klen_[i]);
            b.n = klen_[i];
            copy(rd->etag[i], RC_ETAG_MAX, ketag_[i]);
            st = 200;
        }
        if (watch_ && watch_->cancel) {
            stop = true;
            copy(rd->why[i], RC_WHY, "cancelled");
        } else if (b.over) {
            copy(rd->why[i], RC_WHY, "the index file is too big");
        } else if (st != 200) {
            if (st < 0) {
                copy(rd->why[i], RC_WHY, why[0] ? why : "no answer");
            } else {
                snprintf(rd->why[i], RC_WHY, "HTTP %d", st);
            }
        } else if ((rd->body[i] = (char *)malloc((size_t)b.n + 1)) == 0) {
            copy(rd->why[i], RC_WHY, "no heap for the index");
        } else {
            memcpy(rd->body[i], scratch, (size_t)b.n);
            rd->body[i][b.n] = 0;
            rd->len[i] = b.n;
            rd->ok[i] = true;
            rd->same[i] = kbody_[i] && klen_[i] == b.n && !memcmp(kbody_[i], scratch, (size_t)b.n);
            good++;
        }
    }
    https_watch(0, 0);
    free(scratch);
    rd->utc = https_utc();
    rd->r = stop ? RCR_DOWNLOAD : good ? RCR_OK : RCR_NO_INDEX;
    return rd->r;
}

// D10: on the screen's task after index_read: a read that got an index is the list (each index parsed as it came), the kept file and the sessions are
// written; one that got none (the checks, no source, cancelled) changes no row and says why in index_why()
RcResult RegClient::index_take()
{
    link_stop();                                                        // T347 D9: a comparison in flight ends with anything that changes rows or files
    RcRead *rd = read_;
    read_ = 0;
    iwhy_[0] = 0;
    if (!rd) {
        copy(iwhy_, RC_WHY, "no heap for the read");
        return RCR_NO_INDEX;
    }
    const RcResult r = rd->r;
    char l[200];
    for (int i = 0; i < nsrc_ && r != RCR_GATE; i++) {
        if (!rd->ok[i] && rd->why[i][0]) {
            snprintf(l, sizeof(l), "registry: %s: %s", src_[i].name, rd->why[i]);
            env_.log(l);
        }
    }
    bool unchanged = r == RCR_OK && read_utc_ != 0 && !relist_;       // F7: another list of registries is written, also when every one answers 304
    for (int i = 0; i < nsrc_ && unchanged; i++) {
        unchanged = rd->ok[i] ? rd->same[i] && src_[i].ok : !src_[i].ok;
    }
    if (unchanged) {                                                    // E9, S5: the registries are as they were: nothing is taken in, nothing written
        read_utc_ = rd->utc;
        for (int i = 0; i < nsrc_; i++) {
            copy(src_[i].why, RC_WHY, rd->why[i]);
        }
        read_free(rd);
        if (!snap_) {
            scan();
        }
        clean_cut();
        rows_make(false);
        env_.log("registry: no registry has changed");
        sessions_out();
        return RCR_OK;
    }
    if (r == RCR_OK) {
        const uint32_t t0 = env_.ms();
        nent_ = 0;
        nskip_ = 0;
        int good = 0;
        for (int i = 0; i < nsrc_; i++) {
            src_[i].ok = false;
            copy(src_[i].why, RC_WHY, rd->why[i]);
            if (!rd->ok[i]) {
                continue;
            }
            const int before = nent_;
            if (parse_index(i, rd->body[i], rd->len[i], rd->part) < 0) {
                nent_ = before;
                rd->ok[i] = false;                                    // not kept either
                snprintf(l, sizeof(l), "registry: %s: %s", src_[i].name, src_[i].why);
                env_.log(l);
            } else {
                src_[i].ok = true;
                good++;
            }
        }
        const uint32_t t_parsed = env_.ms();
        if (good) {
            read_utc_ = rd->utc;
            keep_save(rd);
        } else {
            read_utc_ = 0;
            nent_ = 0;
        }
        const uint32_t t_kept = env_.ms();
        for (int i = 0; i < nsrc_; i++) {                              // what the file holds now
            kept_drop(i);
            if (good && rd->ok[i]) {
                kbody_[i] = rd->body[i];
                klen_[i] = rd->len[i];
                copy(ketag_[i], RC_ETAG_MAX, rd->etag[i]);
                rd->body[i] = 0;
            }
        }
        read_free(rd);
        if (!snap_) {
            scan();
        }
        clean_cut();
        const uint32_t t_cut = env_.ms();
        rows_make(false);
        snprintf(l, sizeof(l), "registry: time: index taken: parse %u ms, keep %u ms, cut downloads %u ms, rows %u ms", (unsigned)(t_parsed - t0), (unsigned)(t_kept - t_parsed),
                 (unsigned)(t_cut - t_kept), (unsigned)(env_.ms() - t_cut));
        env_.log(l);
        sessions_out();
        return good ? RCR_OK : RCR_NO_INDEX;
    }
    if (r == RCR_DOWNLOAD) {
        copy(iwhy_, RC_WHY, "cancelled");
    } else if (r == RCR_NO_INDEX) {
        for (int i = 0; i < nsrc_ && !iwhy_[0]; i++) {
            if (rd->why[i][0]) {
                snprintf(iwhy_, RC_WHY, "%s: %s", src_[i].name, rd->why[i]);
            }
        }
    }
    if (!read_utc_) {                                               // no list (none kept): the sources say why, as before D10
        nent_ = 0;
        nskip_ = 0;
        for (int i = 0; i < nsrc_; i++) {
            src_[i].ok = false;
            copy(src_[i].why, RC_WHY, rd->why[i]);
        }
        scan();
        rows_make(false);
    }
    read_free(rd);
    if (r != RCR_GATE) {
        sessions_out();
    }
    return r;
}

// D10: the indexes of the list as they came (rd: the read that made the list), to the file RcEnv::keep_file names
void RegClient::keep_save(const RcRead *rd)
{
    const char *kf = env_.keep_file();
    if (!kf) {
        return;                                                     // T358 review F1: kept in memory only
    }
    Out o = { 0, 0, 0 };
    for (int pass = 0; pass < 2; pass++) {                          // the size, then the bytes
        o.put(KEEP_MAGIC, sizeof(KEEP_MAGIC));
        o.str(rd->part);
        o.u32(read_utc_);
        o.u32((uint32_t)nsrc_);
        for (int i = 0; i < nsrc_; i++) {
            o.str(src_[i].url);
            const uint8_t ok = rd->ok[i] ? 1 : 0;
            o.put(&ok, 1);
            o.str(rd->ok[i] ? "" : src_[i].why);
            o.str(rd->ok[i] ? rd->etag[i] : "");
            o.u32(rd->ok[i] ? (uint32_t)rd->len[i] : 0);
            if (rd->ok[i]) {
                o.put(rd->body[i], (uint32_t)rd->len[i]);
            }
        }
        if (pass == 0) {
            if (o.n + 32 > RC_KEEP_MAX || (o.p = (uint8_t *)malloc(o.n + 32)) == 0) {
                env_.log("registry: the list is too big to be kept on the flash drive");
                return;
            }
            o.cap = o.n + 32;
            o.n = 0;
        }
    }
    sha256_t c;
    sha256_init(&c);
    sha256_update(&c, o.p, o.n);
    sha256_final(&c, o.p + o.n);
    if (!write_flash(env_.fs(), kf, o.p, o.n + 32)) {
        char l[96];
        snprintf(l, sizeof(l), "registry: %s could not be written", kf);
        env_.log(l);
    } else {
        relist_ = false;
        stamp_take(kf);
        const char *was = env_.keep_old();                            // E10: the place before caches/
        if (was && strcmp(was, kf) && is_file(env_.fs(), was)) {
            env_.fs().remove(was);
        }
    }
    free(o.p);
}

// What an interrupted download or replace left behind (S18): repair_cut, which gives a version before its name back; then a .part goes, unless there is still no .cor
// and it is the entry's file, size and SHA-256 as the medium gives it back: then a replace whose restore failed left the checked download, and it takes the
// name (review A4). A cut host download in <medium>/txu (<id>-<version>.txu.part) goes too (review A5).
void RegClient::clean_cut()
{
    repair_cut();
    char media[RC_MEDIA][RC_MEDIUM_MAX];
    int nm = env_.media(media, RC_MEDIA);
    FoFs &fs = env_.fs();
    for (int k = 0; k < nent_; k++) {
        if (ent_[k].kind == RCK_PATCH) {
            patch_clean(ent_[k]);
        }
        if (ent_[k].kind != RCK_CORE) {
            continue;
        }
        for (int m = 0; m < nm; m++) {
            char cor[FO_PATH_MAX], part_p[FO_PATH_MAX], old[FO_PATH_MAX], l[200], cd[RC_CDIR_MAX];
            cores_dir(media[m], ent_[k].id, cd, sizeof(cd));
            snprintf(cor, sizeof(cor), "%s/%s.cor", cd, ent_[k].id);
            snprintf(part_p, sizeof(part_p), "%s.part", cor);
            snprintf(old, sizeof(old), "%s.old", cor);
            bool has_cor = has_file(cor);
            if (ent_[k].fw && has_file(old)) {                             // a maker's firmware keeps no version before (T413 decides that): an .old is a rest
                if (has_cor) {
                    fs.remove(old);
                    snap_del(old);
                } else if (fs.rename(old, cor)) {
                    snap_del(old);
                    snap_put(cor, false);
                    snprintf(l, sizeof(l), "registry: %s was cut in a replace; the old file is back", cor);
                    env_.log(l);
                    env_.touched(cor);
                    has_cor = true;
                }
            }
            if (ent_[k].fw) {                                              // T374: a firmware that was cut on its way
                char tmp[FO_PATH_MAX];
                static const char *const end[3] = { "fwz.part", "fwz", "fwb" };
                for (int q = 0; q < 3; q++) {
                    snprintf(tmp, sizeof(tmp), "%s/%s.%s", cd, ent_[k].id, end[q]);
                    if (has_file(tmp)) {
                        fs.remove(tmp);
                        snap_del(tmp);
                    }
                }
            }
            if (has_file(part_p)) {
                char hex[65], ver[RC_VER_MAX];
                uint64_t size = 0;
                int hooks = 0;
                if (!has_cor && file_sha(fs, part_p, hex, &size) && size == ent_[k].size && !strcmp(hex, ent_[k].sha256)
                    && env_.cor_info(part_p, ver, sizeof(ver), &hooks) && fs.rename(part_p, cor)) {
                    snap_del(part_p);
                    snap_put(cor, false);
                    snprintf(l, sizeof(l), "registry: %s was cut in a replace; the checked download takes the name", cor);
                    env_.log(l);
                    env_.touched(cor);
                    char why[RC_WHY];
                    if (core_line_follow(env_, cor, why, sizeof(why)) < 0) {
                        snprintf(l, sizeof(l), "registry: the menu line of %s did not follow: %s", cor, why);
                        env_.log(l);
                    }
                } else if (has_cor || !has_file(old)) {                    // an .old that could not take its name needs the .part: the next look tries again
                    fs.remove(part_p);
                    snap_del(part_p);
                }
            }
        }
    }
    static char parts[RC_PARTS][RC_FILE_MAX];
    for (int m = 0; m < nm; m++) {
        char dir[2][FO_PATH_MAX];
        snprintf(dir[0], sizeof(dir[0]), "/%s/txu", media[m]);
        txu_dir(media[m], dir[1], sizeof(dir[1]));
        for (int d = 0; d < (strcasecmp(dir[0], dir[1]) ? 2 : 1); d++) {
            const int np = env_.files(dir[d], ".txu.part", parts, RC_PARTS);
            for (int i = 0; i < np; i++) {
                char p[FO_PATH_MAX], l[240];
                snprintf(p, sizeof(p), "%s/%s", dir[d], parts[i]);
                snprintf(l, sizeof(l), "registry: %s, a cut host download, %s", p, fs.remove(p) ? "is deleted" : "could not be deleted");
                env_.log(l);
            }
        }
    }
}

// ---- T407: the folders as last listed -------------------------------------------------------------------------------------------------------------
// Every cores folder of every medium and the patches folders, each listed once. What is installed, and everything else the rows ask of a file in these folders, is
// answered from the lists: no directory call per entry.

#define RC_SNAP_DIRS (RC_MEDIA * 2 + 2)

struct RcPatchSeen {                                   // F12: what an installed patch and its record say, while the listing gives the same size and date
    char path[FO_PATH_MAX];
    uint32_t size, mtime, ssize, smtime;
    char ver[RC_VER_MAX], bits[65], url[RC_URL_MAX], name[48];
};
struct RcExtra {                                       // F15: a core a step read and the full table did not keep: known while this opening lasts
    char path[FO_PATH_MAX];
    uint32_t size, mtime;
    RcCor c;
};

struct RcDirSnap {
    char path[RC_CDIR_MAX];
    RcFile *f;
    int n, cap;
    bool cores;                                        // a cores folder (not a patches folder)
};
struct RcSnap {
    int nm;
    char media[RC_MEDIA][RC_MEDIUM_MAX];
    int first[RC_MEDIA], count[RC_MEDIA];             // the medium's cores folders in d[]
    int nd;
    RcDirSnap d[RC_SNAP_DIRS];
};

static bool snap_add(RcDirSnap &d, const RcFile &f)
{
    if (d.n == d.cap) {
        const int cap = d.cap ? d.cap * 2 : 32;
        RcFile *g = (RcFile *)realloc(d.f, (size_t)cap * sizeof(RcFile));
        if (!g) {
            return false;
        }
        d.f = g;
        d.cap = cap;
    }
    d.f[d.n++] = f;
    return true;
}
static int snap_name(const RcDirSnap &d, const char *name)
{
    for (int i = 0; i < d.n; i++) {
        if (!strcasecmp(d.f[i].name, name)) {
            return i;
        }
    }
    return -1;
}
static void snap_put_listed(void *ctx, const RcFile &f) { snap_add(*(RcDirSnap *)ctx, f); }
static void snap_put_known(void *ctx, const RcFile &f)       // E6: only what the broken listing did not show
{
    RcDirSnap &d = *(RcDirSnap *)ctx;
    if (snap_name(d, f.name) < 0) {
        snap_add(d, f);
    }
}
// "<id>.cor" -> "<id>" (false: another name)
static bool cor_stem(const char *name, char *id, int cap)
{
    const int n = (int)strlen(name) - 4;
    if (n < 1 || n >= cap || strcasecmp(name + n, ".cor")) {
        return false;
    }
    memcpy(id, name, (size_t)n);
    id[n] = 0;
    return true;
}

void RegClient::kept_drop(int i)
{
    free(kbody_[i]);
    kbody_[i] = 0;
    klen_[i] = 0;
    ketag_[i][0] = 0;
}

void RegClient::snap_free()
{
    for (int i = 0; snap_ && i < snap_->nd; i++) {
        free(snap_->d[i].f);
    }
    free(snap_);
    snap_ = 0;
}

void RegClient::scan()
{
    snap_free();
    snap_ = (RcSnap *)calloc(1, sizeof(RcSnap));
    tpend_ = 0;
    if (!snap_) {
        return;
    }
    RcSnap &s = *snap_;
    const uint32_t t0 = env_.ms();
    s.nm = env_.media(s.media, RC_MEDIA);
    const uint32_t t_media = env_.ms();
    uint32_t t_list = 0, t_table = 0;
    for (int m = 0; m < s.nm; m++) {
        char d[2][RC_CDIR_MAX];
        const int n = env_.cores_dirs(s.media[m], d);
        s.first[m] = s.nd;
        s.count[m] = n;
        for (int i = 0; i < n; i++) {
            copy(s.d[s.nd].path, RC_CDIR_MAX, d[i]);
            s.d[s.nd++].cores = true;
        }
    }
    char pf[2][RC_CDIR_MAX];
    const int np = env_.patch_folders(pf);
    for (int i = 0; i < np && s.nd < RC_SNAP_DIRS; i++) {
        copy(s.d[s.nd++].path, RC_CDIR_MAX, pf[i]);
    }
    const uint32_t t_dirs = env_.ms();
    for (int i = 0; i < s.nd; i++) {
        RcDirSnap &d = s.d[i];
        const uint32_t a = env_.ms();
        const int r = env_.scan(d.path, snap_put_listed, &d);
        const uint32_t b = env_.ms();
        t_list += b - a;
        if (!d.cores) {
            continue;
        }
        env_.cor_seen(d.path, d.f, d.n, r == 0);
        if (r) {
            env_.cor_known(d.path, snap_put_known, &d);
        }
        t_table += env_.ms() - b;
    }
    char l[160];
    snprintf(l, sizeof(l), "registry: time: folders: media %u ms, which folders %u ms, listings %u ms, core table %u ms", (unsigned)(t_media - t0), (unsigned)(t_dirs - t_media),
             (unsigned)t_list, (unsigned)t_table);
    env_.log(l);
}

// The file or folder of a listed folder; null: not in it (*dir >= 0), or that folder is not one of the listed (*dir -1)
RcFile *RegClient::snap_file(const char *path, int *dir) const
{
    *dir = -1;
    const char *sl = strrchr(path, '/');
    for (int i = 0; snap_ && sl && i < snap_->nd; i++) {
        const RcDirSnap &d = snap_->d[i];
        if ((int)strlen(d.path) != (int)(sl - path) || strncasecmp(d.path, path, (size_t)(sl - path))) {
            continue;
        }
        *dir = i;
        const int k = snap_name(d, sl + 1);
        return k < 0 ? 0 : &d.f[k];
    }
    return 0;
}
bool RegClient::has_file(const char *path)
{
    int d;
    const RcFile *f = snap_file(path, &d);
    if (d >= 0) {
        return f && !f->dir;
    }
    Timed t(env_, T_STAT);
    return is_file(env_.fs(), path);
}
bool RegClient::has_dir(const char *path)
{
    int d;
    const RcFile *f = snap_file(path, &d);
    if (d >= 0) {
        return f && f->dir;
    }
    FoStat st;
    Timed t(env_, T_STAT);
    return env_.fs().stat(path, &st) && st.dir;
}
// What an action wrote or removed: the list follows without the folder being read again
void RegClient::snap_put(const char *path, bool dir)
{
    int d;
    RcFile *f = snap_file(path, &d);
    if (d < 0) {
        return;
    }
    RcFile n;
    memset(&n, 0, sizeof(n));
    copy(n.name, sizeof(n.name), strrchr(path, '/') + 1);
    n.dir = dir;
    if (!dir) {
        uint64_t size = 0;
        uint32_t mtime = 0;
        if (env_.file_date(path, &size, &mtime)) {
            n.size = (uint32_t)size;
            n.mtime = mtime;
        }
    }
    if (f) {
        *f = n;
    } else {
        snap_add(snap_->d[d], n);
    }
}
void RegClient::snap_del(const char *path)
{
    int d;
    RcFile *f = snap_file(path, &d);
    if (f) {
        *f = snap_->d[d].f[--snap_->d[d].n];
    }
}

// T412 D4: every cores folder by what lies in it, not by the index: also a core no index lists, and one in a medium's second cores folder. The listing answers for a
// core whose line fits; only the others cost directory entries. It deletes nothing.
void RegClient::repair_cut()
{
    for (int i = 0; snap_ && i < snap_->nd; i++) {
        const RcDirSnap &d = snap_->d[i];
        for (int k = 0; d.cores && k < d.n; k++) {
            char cor[FO_PATH_MAX];
            const int n = (int)strlen(d.f[k].name);
            const int tail = n > 8 && !strcasecmp(d.f[k].name + n - 8, ".cor.old") ? 4 : n > 9 && !strcasecmp(d.f[k].name + n - 9, ".cor.part") ? 5 : 0;
            if (!tail || d.f[k].dir) {
                continue;
            }
            snprintf(cor, sizeof(cor), "%s/%s", d.path, d.f[k].name);
            cor[strlen(cor) - tail] = 0;
            int at;
            const RcFile *c = snap_file(cor, &at);
            if (c && core_line_fits(env_.boot(), cor, c->size, c->mtime)) {
                continue;
            }
            if (repair_core(cor) && !c) {
                k = -1;                                                     // the list has moved
            }
        }
    }
}

// T412 D4 for one core, with the folder's list: true when a file or the line changed
bool RegClient::repair_core(const char *cor)
{
    CoreFiles f;
    core_repair(env_, cor, &f);
    if (f.changed && f.cor) {
        char old[FO_PATH_MAX];
        snprintf(old, sizeof(old), "%s.old", cor);
        if (!f.old) {                                                       // it has its name back
            snap_del(old);
        }
        snap_put(cor, false);                                               // also when the list still has the file that was there before
    }
    return f.changed;
}

// T379: the patches folder that holds <id>.txp, else the one a new patch goes to
bool RegClient::patch_dir(char *out, int cap, const char *id)
{
    char pf[2][RC_CDIR_MAX], p[FO_PATH_MAX];
    const int n = env_.patch_folders(pf);
    if (!n) {
        return env_.patches_dir(out, cap, id);
    }
    int k = 0;
    if (n > 1) {
        snprintf(p, sizeof(p), "%s/%s.txp", pf[0], id);
        if (!has_file(p)) {
            snprintf(p, sizeof(p), "%s/%s.txp", pf[1], id);
            k = has_file(p) ? 1 : 0;
        }
    }
    return snprintf(out, (size_t)cap, "%s", pf[k]) < cap;
}

// T383: the txu folder of `medium`, beside its cores folder: "/SD/MultiCore/txu", in the root layout "/SD/txu"
void RegClient::txu_dir(const char *medium, char *dir, int cap)
{
    char c[RC_CDIR_MAX];
    cores_dir(medium, "", c, sizeof(c));
    char *sl = strrchr(c, '/');
    if (sl) {
        *sl = 0;
    }
    snprintf(dir, (size_t)cap, "%s/txu", c);
}

// T358 D12: the cores folder of `medium` that holds <id>.cor (either layout); none holds it: the first folder of the medium, where a new file goes.
void RegClient::cores_dir(const char *medium, const char *id, char *dir, int cap)
{
    if (!snap_) {
        scan();
    }
    for (int m = 0; snap_ && m < snap_->nm; m++) {
        if (strcasecmp(snap_->media[m], medium) || !snap_->count[m]) {
            continue;
        }
        char name[RC_ID_MAX + 8];
        snprintf(name, sizeof(name), "%s.cor", id);
        for (int i = snap_->first[m]; i < snap_->first[m] + snap_->count[m]; i++) {
            if (snap_name(snap_->d[i], name) >= 0) {
                copy(dir, cap, snap_->d[i].path);
                return;
            }
        }
        copy(dir, cap, snap_->d[snap_->first[m]].path);
        return;
    }
    char d[2][RC_CDIR_MAX];
    env_.cores_dirs(medium, d);
    copy(dir, cap, d[0]);
}

// The medium that holds <id>.cor (the first of the media), 1 and `medium` filled; 0 when none.
int RegClient::find_cor(const char *id, char *medium)
{
    char name[RC_ID_MAX + 8];
    snprintf(name, sizeof(name), "%s.cor", id);
    for (int m = 0; snap_ && m < snap_->nm; m++) {
        for (int i = snap_->first[m]; i < snap_->first[m] + snap_->count[m]; i++) {
            const int k = snap_name(snap_->d[i], name);
            if (k >= 0 && !snap_->d[i].f[k].dir) {
                copy(medium, RC_MEDIUM_MAX, snap_->media[m]);
                return 1;
            }
        }
    }
    return 0;
}

// T412 D3: is the listed version newer than `than`? A version that is no SemVer cannot be ordered: another one counts as newer.
static bool version_newer(const char *listed, const char *than)
{
    const int c = semver_cmp(listed, than);
    return c == 1 || (c == SEMVER_NONE && strcmp(listed, than));
}

// T412 D2: the record <id>.update of the .cor `cor`, whole. Its length; 0 when there is none or it is empty; -1 when it is there and cannot be read whole (then it is not written).
static int update_read(FoFs &fs, const char *cor, char *path, int pcap, char *text, int cap)
{
    text[0] = 0;
    FoStat st;
    if (!core_update_path(cor, path, pcap)) {
        return -1;
    }
    if (!fs.stat(path, &st)) {
        return 0;
    }
    const int n = st.dir || st.size >= (uint64_t)cap ? -1 : read_text(fs, path, text, cap);
    return n >= 0 && (uint64_t)n == st.size ? n : -1;
}

// The version the person went back from ("" when none is skipped)
static void skip_get(FoFs &fs, const char *cor, char *out, int cap)
{
    char path[FO_PATH_MAX], text[UPDATE_MAX];
    out[0] = 0;
    if (update_read(fs, cor, path, sizeof(path), text, sizeof(text)) > 0) {
        rec_get(text, "skip", out, cap);
    }
}

// skip=<version>, "" takes it out; every other line stays. Nothing is written when nothing changes.
static bool skip_set(FoFs &fs, const char *cor, const char *version)
{
    char path[FO_PATH_MAX], text[UPDATE_MAX], now[RC_VER_MAX], next[UPDATE_MAX + RC_VER_MAX + 8];
    if (update_read(fs, cor, path, sizeof(path), text, sizeof(text)) < 0) {
        return false;
    }
    rec_get(text, "skip", now, sizeof(now));
    if (!strcmp(now, version)) {
        return true;
    }
    size_t k = 0;
    for (const char *p = text; *p;) {
        const char *e = strchr(p, '\n');
        const size_t l = e ? (size_t)(e - p) : strlen(p);
        if (l && strncmp(p, "skip=", 5)) {
            memcpy(next + k, p, l);
            k += l;
            next[k++] = '\n';
        }
        p += l + (e ? 1 : 0);
    }
    next[k] = 0;
    if (version[0]) {
        snprintf(next + k, sizeof(next) - k, "skip=%s\n", version);
    }
    if (!next[0]) {
        return fs.remove(path);
    }
    if (strlen(next) >= UPDATE_MAX) {                                   // update_read would not take it
        return false;
    }
    char folder[FO_PATH_MAX];
    FoStat st;
    copy(folder, sizeof(folder), path);
    *strrchr(folder, '/') = 0;
    if (!fs.stat(folder, &st) && !fs.make_dir(folder)) {
        return false;
    }
    void *h = fs.open_write(path);
    if (!h) {                                                           // refused: the record is as it was
        return false;
    }
    const bool ok = fs.write(h, next, (uint32_t)strlen(next));
    if (fs.close(h) && ok) {
        return true;
    }
    if (text[0]) {                                                      // opening it emptied the file: the other lines go back
        write_text(fs, path, text);
    } else {
        fs.remove(path);
    }
    return false;
}

// What is known of <cdir>/<id>.cor and its source record (`text`, "" none): 0 it is not read yet (without `read`: the file is marked for a step), 1 answered.
int RegClient::core_info(const char *cdir, const char *id, bool read, RcCor *c, char *text, int cap)
{
    char p[FO_PATH_MAX], folder[FO_PATH_MAX];
    snprintf(p, sizeof(p), "%s/%s.cor", cdir, id);
    snprintf(folder, sizeof(folder), "%s/%s", cdir, id);
    text[0] = 0;
    memset(c, 0, sizeof(*c));
    int d;
    RcFile *f = snap_file(p, &d);
    if (!f) {
        return 1;
    }
    const bool tried = f->state == 2, rec = has_dir(folder);
    bool have;
    {
        Timed t(env_, T_COR);
        have = env_.cor_row(p, f->size, f->mtime, read, c);
    }
    for (int i = 0; !have && i < nextra_; i++) {
        const RcExtra &x = extra_[i];
        if (x.size == f->size && x.mtime == f->mtime && !strcasecmp(x.path, p)) {
            *c = x.c;
            have = true;
        }
    }
    if (!have) {
        memset(c, 0, sizeof(*c));
        if (!read && !tried) {
            f->state = 1;
            return 0;
        }
    }
    if (c->have_source) {
        copy(text, cap, c->source);
    } else if (rec) {
        if (c->need_source && !read && !tried) {
            f->state = 1;
            return 0;
        }
        char r[FO_PATH_MAX];
        snprintf(r, sizeof(r), "%s/%s.source", folder, id);
        Timed t(env_, T_SOURCE);
        if (read_text(env_.fs(), r, text, (uint32_t)cap) <= 0) {
            text[0] = 0;
        }
        env_.cor_note(p, text, 0);
    }
    char old[FO_PATH_MAX];                                          // T412 D5: kept while the .old is the one that was read
    snprintf(old, sizeof(old), "%s.old", p);
    const RcFile *b = snap_file(old, &d);
    const uint32_t bsize = b ? b->size : 0, bmtime = b ? b->mtime : 0;
    if (!(c->have_before && c->old_size == bsize && c->old_mtime == bmtime)) {
        if (c->kept && !read && !tried) {
            f->state = 1;
            return 0;
        }
        int hooks = 0;
        Timed t(env_, T_COR);
        if (!b || !env_.cor_info(old, c->before, sizeof(c->before), &hooks)) {
            c->before[0] = 0;
        }
        c->skip[0] = 0;
        if (rec) {
            skip_get(env_.fs(), p, c->skip, sizeof(c->skip));
        }
        c->have_before = true;
        c->old_size = bsize;
        c->old_mtime = bmtime;
        env_.cor_before(p, *c);
    }
    return 1;
}

// T328 D19: the rows of the installed cores no index lists. A core counts when its .cor is in <medium>/cores (the first medium that holds it, as for a
// listed core) and its folder holds <id>.source: the client installed it. No shown row has its id, and the source its record names is
// not in the list, or is and was read (a source in the list that was not read cannot say whether it still lists the core: no row). A core without a
// record that no index lists is not a row.
void RegClient::list_loose(bool read)
{
    nloose_ = 0;
    bool over = false;
    for (int m = 0; snap_ && m < snap_->nm; m++) {
      for (int dd = snap_->first[m]; dd < snap_->first[m] + snap_->count[m]; dd++) {
        const RcDirSnap &sd = snap_->d[dd];
        for (int k = 0; k < sd.n; k++) {
            char id[RC_ID_MAX];
            if (!sd.f[k].dir || strlen(sd.f[k].name) >= sizeof(id)) {
                continue;
            }
            copy(id, sizeof(id), sd.f[k].name);
            bool listed = !id_ok(id);
            for (int j = 0; j < nloose_ && !listed; j++) {              // the same id in both folders of one medium: one row
                listed = !strcmp(loose_[j].id, id);
            }
            for (int i = 0; i < nrows_ && !listed; i++) {               // an entry whose row is not shown (hidden, or a test entry dropped in rows_make()) lists nothing (review A6)
                listed = rows_[i].entry >= 0 && ent_[rows_[i].entry].kind == RCK_CORE && !strcmp(ent_[rows_[i].entry].id, id);
            }
            char medium[RC_MEDIUM_MAX];
            if (listed || !find_cor(id, medium) || strcasecmp(medium, snap_->media[m])) {
                continue;
            }
            char cor[FO_PATH_MAX], text[RC_URL_MAX + 96], url[RC_URL_MAX], name[48];
            char cdir[RC_CDIR_MAX];
            cores_dir(medium, id, cdir, sizeof(cdir));
            snprintf(cor, sizeof(cor), "%s/%s.cor", cdir, id);
            RcCor c;
            if (!core_info(cdir, id, read, &c, text, sizeof(text)) || !text[0]) {
                continue;                                               // not read yet (a step does), or no record
            }
            rec_get(text, "url", url, sizeof(url));
            rec_get(text, "name", name, sizeof(name));
            int owner = -1;
            for (int s = 0; s < nsrc_ && url[0]; s++) {
                if (!cmp_path(src_[s].url, url)) {
                    owner = s;
                }
            }
            if (owner >= 0 && !src_[owner].ok) {
                continue;
            }
            if (nloose_ >= RC_LOOSE) {
                over = true;
                continue;
            }
            RcLoose &l = loose_[nloose_];
            RcRow &r = rows_[nrows_];
            memset(&l, 0, sizeof(l));
            memset(&r, 0, sizeof(r));
            copy(l.id, sizeof(l.id), id);
            copy(l.source, sizeof(l.source), name[0] ? name : url);
            copy(l.name, sizeof(l.name), c.ok && c.name[0] ? c.name : id);
            copy(r.installed, sizeof(r.installed), c.ok ? c.version : "");
            copy(r.before, sizeof(r.before), c.before);
            copy(r.skipped, sizeof(r.skipped), c.skip);
            copy(r.origin, sizeof(r.origin), l.source);
            r.entry = -1;
            r.loose = nloose_++;
            r.mark = RCM_NOSOURCE;
            r.flags = RCF_INSTALLED;
            copy(r.medium, sizeof(r.medium), medium);
            int idx[BOOT_MAX];
            if (fo_boot_refs(env_.boot(), cor, idx, BOOT_MAX) > 0) {
                r.flags |= RCF_IN_MENU;
            }
            nrows_++;
        }
      }
    }
    if (over) {
        char l[120];
        snprintf(l, sizeof(l), "registry: more than %d installed cores that no index lists; the rest have no row", RC_LOOSE);
        env_.log(l);
    }
}

// The row of an installed core whose record names the source `owner`
static void bind_row(RcRow &r, const RcEntry &e, int owner, const RcSource &s)
{
    copy(r.origin, sizeof(r.origin), s.name);
    if (owner != e.src) {
        r.mark = RCM_NONE;                                               // S22: the id belongs to another source
        r.flags |= RCF_OTHER_SOURCE;
        return;
    }
    // T374: a maker's version ("3.15a") is no SemVer: another one is an update
    const bool newer = e.fw ? strcmp(e.version, r.installed) != 0 : version_newer(e.version, r.installed);
    r.mark = !newer ? RCM_INSTALLED : r.skipped[0] && !version_newer(e.version, r.skipped) ? RCM_SKIPPED : RCM_UPDATE;   // T412 D3
}

void RegClient::refresh()
{
    link_stop();
    scan();
    rows_make(false);
    env_.cor_save();
}

// The row of entry i, from the folders as listed and boot.cfg
void RegClient::row_fill(RcRow &r, int i, bool read)
{
    const RcEntry &e = ent_[i];
    memset(&r, 0, sizeof(r));
    r.entry = i;
    r.loose = -1;
    r.mark = RCM_NONE;
    if (e.listed == RCL_TEST) {
        r.flags |= RCF_TEST;
        r.mark = RCM_TEST;
    }
    if (e.kind == RCK_HOST) {
        r.mark = RCM_HOST;
        int c = semver_cmp(e.version, env_.host_version());
        if (c == 1 || c == SEMVER_NONE) {
            r.flags |= RCF_HOST_NEWER;
        }
    } else if (e.kind == RCK_PATCH) {
        patch_row(r, e, read);
    } else if (find_cor(e.id, r.medium)) {
        char cor[FO_PATH_MAX], text[RC_URL_MAX + 96];
        char cdir[RC_CDIR_MAX];
        cores_dir(r.medium, e.id, cdir, sizeof(cdir));
        snprintf(cor, sizeof(cor), "%s/%s.cor", cdir, e.id);
        r.flags |= RCF_INSTALLED;
        int idx[BOOT_MAX];
        if (fo_boot_refs(env_.boot(), cor, idx, BOOT_MAX) > 0) {
            r.flags |= RCF_IN_MENU;
        }
        RcCor c;
        if (!core_info(cdir, e.id, read, &c, text, sizeof(text))) {
            r.flags |= RCF_PENDING;                                  // E5: no mark and no version until a step has read it
            r.mark = RCM_NONE;
            return;
        }
        copy(r.installed, sizeof(r.installed), c.ok ? c.version : "");
        if (!e.fw) {
            copy(r.before, sizeof(r.before), c.before);
            copy(r.skipped, sizeof(r.skipped), c.skip);
        }
        char url[RC_URL_MAX] = "", rname[48] = "";
        if (text[0]) {
            rec_get(text, "url", url, sizeof(url));
            rec_get(text, "name", rname, sizeof(rname));
        }
        int owner = -1;
        for (int s = 0; s < nsrc_ && url[0]; s++) {
            if (!cmp_path(src_[s].url, url)) {
                owner = s;
            }
        }
        if (e.fw && owner >= 0) {                                    // T374: the version the list named when this .cor was made; the .cor says what the firmware calls itself
            rec_get(text, "version", r.installed, sizeof(r.installed));
        }
        if (owner >= 0) {                                            // Alex 2026-12-18: the Registry cell of an installed core is its origin, "-" when it has no record
            bind_row(r, e, owner, src_[owner]);
            if (e.fw) {
                copy(r.origin, sizeof(r.origin), e.site);
            }
        } else if (url[0]) {
            copy(r.origin, sizeof(r.origin), rname[0] ? rname : url);
        }
        if (owner < 0) {
            r.mark = RCM_NOSOURCE;                                   // no record, or a source that is not in the list any more (T328 D18)
        }
    }
}

// The rows from the list of entries, the folders as listed and boot.cfg. Without `read` a file that is not kept is not opened: its row is pending (E5).
void RegClient::rows_make(bool read)
{
    link_stop();                                                        // T347 D9: a comparison in flight ends with anything that changes rows or files
    const uint32_t t0 = env_.ms();
    if (!snap_) {
        scan();
    }
    for (int i = 0; snap_ && i < snap_->nd; i++) {
        for (int k = 0; k < snap_->d[i].n; k++) {
            if (snap_->d[i].f[k].state == 1) {
                snap_->d[i].f[k].state = 0;
            }
        }
    }
    memset(&g_times, 0, sizeof(g_times));
    nrows_ = 0;
    for (int i = 0; i < nent_; i++) {
        if (ent_[i].listed != RCL_HIDDEN) {
            row_fill(rows_[nrows_++], i, read);
        }
    }
    // T391 D6, Show test entries off: a test entry keeps its row only for an installed core or patch. With a source record the record must name this
    // registry. Without a record no other shown row may have the id (a core another registry lists normally would get a second row).
    if (!env_.show_test()) {
        int n = 0;
        for (int i = 0; i < nrows_; i++) {
            const RcRow &r = rows_[i];
            const RcEntry &e = ent_[r.entry];
            bool keep = e.listed != RCL_TEST;
            if (!keep && (r.flags & RCF_INSTALLED) && !(r.flags & RCF_OTHER_SOURCE)) {
                keep = r.mark != RCM_NOSOURCE;
                if (!keep && !r.origin[0]) {                              // no record
                    keep = true;
                    for (int j = 0; j < nrows_ && keep; j++) {            // the rows kept so far, and the ones behind that stay in any case
                        const bool shown = j < n || (j > i && ent_[rows_[j].entry].listed != RCL_TEST);
                        keep = !shown || strcmp(ent_[rows_[j].entry].id, e.id);
                    }
                }
            }
            if (keep) {
                rows_[n++] = rows_[i];
            }
        }
        nrows_ = n;
    }
    list_loose(read);
    npend_ = 0;
    for (int i = 0; snap_ && i < snap_->nd; i++) {
        for (int k = 0; k < snap_->d[i].n; k++) {
            npend_ += snap_->d[i].f[k].state == 1;
        }
    }
    if (npend_ > tpend_) {
        tpend_ = npend_;
    }
    // the host update first, then the cores by name (T328 D16); a core no index lists after a listed one of the same name
    for (int a = 1; a < nrows_; a++) {
        RcRow t = rows_[a];
        const bool th = t.entry >= 0 && ent_[t.entry].kind == RCK_HOST;
        const char *tn = t.entry >= 0 ? ent_[t.entry].name : loose_[t.loose].name;
        const int ts = t.entry >= 0 ? ent_[t.entry].src : RC_SOURCES;
        int b = a - 1;
        while (b >= 0) {
            const RcRow &o = rows_[b];
            const bool bh = o.entry >= 0 && ent_[o.entry].kind == RCK_HOST;
            const char *bn = o.entry >= 0 ? ent_[o.entry].name : loose_[o.loose].name;
            const int bs = o.entry >= 0 ? ent_[o.entry].src : RC_SOURCES;
            bool before = th != bh ? th : (strcasecmp(tn, bn) ? strcasecmp(tn, bn) < 0 : ts < bs);
            if (!before) {
                break;
            }
            rows_[b + 1] = rows_[b];
            b--;
        }
        rows_[b + 1] = t;
    }
    char l[200];
    snprintf(l, sizeof(l), "registry: time: %d rows %u ms (number/ms): stat %u/%u, cores folders %u/%u, .cor %u/%u, source %u/%u, firmware in menu %u/%u", nrows_, (unsigned)(env_.ms() - t0),
             (unsigned)g_times.n[T_STAT], (unsigned)g_times.ms[T_STAT], (unsigned)g_times.n[T_DIRS], (unsigned)g_times.ms[T_DIRS], (unsigned)g_times.n[T_COR], (unsigned)g_times.ms[T_COR],
             (unsigned)g_times.n[T_SOURCE], (unsigned)g_times.ms[T_SOURCE], (unsigned)g_times.n[T_BITS], (unsigned)g_times.ms[T_BITS]);
    env_.log(l);
}

// ---- T347 D9, T512 D3: the link of a core that came another way ---------------------------------------------------------------------------------------

// Does a file of this size exist among the entry's: the file it names now, or one of the earlier files its index lists (T512 D2)?
bool RegClient::size_known(int ent, uint64_t size) const
{
    if (size == ent_[ent].size) {
        return true;
    }
    for (int k = 0; k < ent_[ent].nolder && old_; k++) {
        if (old_[ent * RC_OLDER + k].size == size) {
            return true;
        }
    }
    return false;
}

// Is this file (size, SHA-256) the entry's file now, or one of its earlier files?
bool RegClient::known_file(int ent, uint64_t size, const char *hex, const uint8_t dig[32]) const
{
    if (size == ent_[ent].size && !strcmp(hex, ent_[ent].sha256)) {
        return true;
    }
    for (int k = 0; k < ent_[ent].nolder && old_; k++) {
        const RcOlder &o = old_[ent * RC_OLDER + k];
        if (o.size == size && !memcmp(o.sha, dig, 32)) {
            return true;
        }
    }
    return false;
}

void RegClient::link_stop()
{
    if (!link_) {
        return;
    }
    if (link_->h) {
        env_.fs().close(link_->h);
        link_->h = 0;
    }
    free(link_->buf);
    link_->buf = 0;
    link_->scan = 0;
}

// The record of a file that is the entry's (now or earlier), and the rows of its core. Nothing is written when a record is there, or the file changed meanwhile.
int RegClient::link_bind(const char *cor, int ent, uint64_t size, uint32_t mtime, const char *hex)
{
    FoFs &fs = env_.fs();
    uint64_t size2 = 0;
    uint32_t mtime2 = 0;
    char folder[FO_PATH_MAX], rec[FO_PATH_MAX], text[RC_URL_MAX + 96];
    const RcEntry &en = ent_[ent];
    copy(folder, sizeof(folder), cor);
    folder[strlen(folder) - 4] = 0;                                     // "<cores folder>/<id>.cor" -> "<cores folder>/<id>": the folder of the core, as act() names it
    snprintf(rec, sizeof(rec), "%s/%s.source", folder, en.id);
    if (!env_.file_date(cor, &size2, &mtime2) || size2 != size || mtime2 != mtime || read_text(fs, rec, text, sizeof(text)) > 0) {
        env_.link_remember(cor, size, mtime);
        snap_put(cor, false);                                           // another file lies there now: the next pass sees its date
        return RCLK_WORK;
    }
    FoStat st;
    snprintf(text, sizeof(text), "url=%s\nname=%s\n", src_[en.src].url, src_[en.src].name);
    if ((!fs.stat(folder, &st) && !fs.make_dir(folder)) || !write_text(fs, rec, text)) {
        env_.link_remember(cor, size, mtime);                           // not written: not tried again for this file
        env_.log("registry: a core was the entry's, its source record could not be written");
        return RCLK_WORK;
    }
    snap_put(folder, true);
    env_.cor_note(cor, text, hex);
    for (int i = 0; i < nextra_; i++) {                                 // F15: a core the full table does not hold has the new record too
        if (!strcasecmp(extra_[i].path, cor)) {
            extra_[i].c.have_source = strlen(text) < sizeof(extra_[i].c.source);
            copy(extra_[i].c.source, sizeof(extra_[i].c.source), extra_[i].c.have_source ? text : "");
        }
    }
    noted_ = true;                                                      // F11: written once, at the end of the comparison or when F5 is left
    char l[200];
    snprintf(l, sizeof(l), "registry: %s is a file of %s: source record written (bound)", en.id, src_[en.src].name);
    env_.log(l);
    for (int i = 0; i < nrows_; i++) {                                  // only the rows of this core: a card can hold a whole release without records
        RcRow &row = rows_[i];
        if (row.entry >= 0 && ent_[row.entry].kind == RCK_CORE && (row.flags & RCF_INSTALLED) && !strcasecmp(ent_[row.entry].id, en.id)) {
            bind_row(row, ent_[row.entry], en.src, src_[en.src]);
        }
    }
    return RCLK_LINKED;
}

static void hex_bytes(const char *hex, uint8_t out[32])
{
    for (int i = 0; i < 64; i++) {
        const char c = hex[i];
        const int v = c <= '9' ? c - '0' : (c | 32) - 'a' + 10;
        out[i / 2] = (uint8_t)(i & 1 ? out[i / 2] | v : v << 4);
    }
}

// T407 E8: one file the rows wait for is read (its .cor and its record), and the rows that wait for it are filled; with the last one all rows are made again
int RegClient::read_step()
{
    char id[RC_ID_MAX], text[RC_URL_MAX + 96];
    bool read_one = false;
    for (int i = 0; snap_ && i < snap_->nd && !read_one; i++) {
        RcDirSnap &d = snap_->d[i];
        for (int k = 0; k < d.n && !read_one; k++) {
            if (d.f[k].state != 1 || !cor_stem(d.f[k].name, id, sizeof(id))) {
                continue;
            }
            d.f[k].state = 2;
            read_one = true;
            noted_ = true;
            RcCor c;
            core_info(d.path, id, true, &c, text, sizeof(text));
            char p[FO_PATH_MAX];
            snprintf(p, sizeof(p), "%s/%s.cor", d.path, id);
            RcCor kept;
            if (c.ok && !env_.cor_row(p, d.f[k].size, d.f[k].mtime, false, &kept)) {      // F15: the table is full
                RcExtra *x = (RcExtra *)realloc(extra_, (size_t)(nextra_ + 1) * sizeof(RcExtra));
                if (x) {
                    extra_ = x;
                    RcExtra &n = extra_[nextra_++];
                    copy(n.path, sizeof(n.path), p);
                    n.size = d.f[k].size;
                    n.mtime = d.f[k].mtime;
                    n.c = c;
                    n.c.need_source = false;
                    n.c.have_source = strlen(text) < sizeof(n.c.source);
                    copy(n.c.source, sizeof(n.c.source), n.c.have_source ? text : "");
                }
            }
        }
    }
    if (read_one) {
        for (int i = 0; i < nrows_; i++) {
            const int e = rows_[i].entry;
            if (e >= 0 && (rows_[i].flags & RCF_PENDING) && !strcmp(ent_[e].kind == RCK_PATCH ? ent_[e].fwid : ent_[e].id, id)) {
                row_fill(rows_[i], e, false);
            }
        }
    }
    npend_ = 0;
    for (int i = 0; snap_ && i < snap_->nd; i++) {
        for (int k = 0; k < snap_->d[i].n; k++) {
            npend_ += read_one && snap_->d[i].f[k].state == 1;
        }
    }
    if (!npend_) {
        rows_make(false);
        env_.cor_save();                                                // E11: written once, when the steps have finished
        noted_ = false;
    }
    return RCLK_ROW;
}

int RegClient::link_step()
{
    if (batch_ || read_) {
        return RCLK_IDLE;
    }
    if (npend_ > 0) {
        return read_step();
    }
    if (!link_) {
        link_ = (RcLink *)calloc(1, sizeof(RcLink));                    // malloc, as the rest of the app: it links no operator new
        if (!link_) {
            return RCLK_IDLE;
        }
    }
    RcLink &L = *link_;
    FoFs &fs = env_.fs();
    if (!L.h) {
        for (; L.scan < nrows_; L.scan++) {
            const RcRow &r = rows_[L.scan];
            if (r.entry < 0 || ent_[r.entry].kind != RCK_CORE || !(r.flags & RCF_INSTALLED) || r.mark != RCM_NOSOURCE || !r.installed[0]) {
                continue;
            }
            const RcEntry &e = ent_[r.entry];
            char cor[FO_PATH_MAX], rec[FO_PATH_MAX], text[RC_URL_MAX + 96];
            char cdir[RC_CDIR_MAX];
            cores_dir(r.medium, e.id, cdir, sizeof(cdir));
            snprintf(cor, sizeof(cor), "%s/%s.cor", cdir, e.id);
            snprintf(rec, sizeof(rec), "%s/%s", cdir, e.id);
            const bool folder = has_dir(rec);
            snprintf(rec, sizeof(rec), "%s/%s/%s.source", cdir, e.id, e.id);
            int d;
            const RcFile *f = snap_file(cor, &d);
            if (!f || !size_known(r.entry, f->size) || env_.link_seen(cor, f->size, f->mtime) || (folder && read_text(fs, rec, text, sizeof(text)) > 0)) {
                continue;                                              // a size no file of the entry has (nothing is read), compared before, or a record that names a source this list does not hold: the person's, left alone
            }
            const uint32_t size = f->size, mtime = f->mtime;
            RcCor c;
            if (env_.cor_row(cor, size, mtime, false, &c) && strlen(c.sha) == 64) {   // T407: the file's SHA-256 is kept: nothing is hashed again
                uint8_t dig[32];
                hex_bytes(c.sha, dig);
                const int ent = r.entry;
                L.scan++;
                if (!known_file(ent, size, c.sha, dig)) {
                    env_.link_remember(cor, size, mtime);
                    return RCLK_WORK;
                }
                return link_bind(cor, ent, size, mtime, c.sha);
            }
            void *h = fs.open_read(cor);
            uint8_t *buf = h ? (uint8_t *)malloc(4096) : 0;
            if (!buf) {
                if (h) {
                    fs.close(h);
                }
                continue;
            }
            L.h = h;
            L.buf = buf;
            L.ent = r.entry;
            L.row = L.scan++;
            copy(L.cor, sizeof(L.cor), cor);
            L.size = size;
            L.mtime = mtime;
            L.done = 0;
            sha256_init(&L.sha);
            return RCLK_WORK;
        }
        if (noted_) {
            noted_ = false;
            env_.cor_save();
        }
        return RCLK_IDLE;
    }
    if (L.row >= nrows_ || rows_[L.row].entry != L.ent || rows_[L.row].mark != RCM_NOSOURCE) {
        link_stop();                                                    // the rows were made again under it
        return RCLK_WORK;
    }
    int r = 1;
    for (uint32_t got = 0; got < RC_LINK_SLICE && r > 0; got += (uint32_t)r) {
        r = fs.read(L.h, L.buf, 4096);
        if (r > 0) {
            sha256_update(&L.sha, L.buf, (uint32_t)r);
            L.done += (uint32_t)r;
        }
    }
    if (r > 0) {
        return RCLK_WORK;
    }
    uint8_t dig[32];
    char hex[65] = "";
    if (r == 0) {
        sha256_final(&L.sha, dig);
        sha256_hex(dig, hex);
    }
    char cor[FO_PATH_MAX];
    copy(cor, sizeof(cor), L.cor);
    const uint64_t size = L.size;
    const uint32_t mtime = L.mtime;
    const int ent = L.ent;
    uint64_t now_size = 0;
    uint32_t now_mtime = 0;
    const bool changed = env_.file_date(cor, &now_size, &now_mtime) && (now_size != size || now_mtime != mtime);   // F10: written while it was read: the hash is of a mix
    const bool read_whole = r == 0 && L.done == L.size && !changed;
    const bool whole = read_whole && known_file(L.ent, L.size, hex, dig);
    link_stop();
    if (read_whole) {
        env_.cor_note(cor, 0, hex);                                     // T407: kept, so the file is not hashed again
        noted_ = true;
    }
    if (!whole) {
        env_.link_remember(cor, size, mtime);
        if (changed) {
            snap_put(cor, false);                                       // the next pass sees its date
        }
        return RCLK_WORK;
    }
    return link_bind(cor, ent, size, mtime, hex);
}

// ---- the actions ------------------------------------------------------------------------------------------------------------------------------

RcResult RegClient::home(char *medium, int cap)
{
    char media[RC_MEDIA][RC_MEDIUM_MAX];
    int nm = env_.media(media, RC_MEDIA);
    char h[RC_MEDIUM_MAX];
    const int named = env_.folder_medium(h, sizeof(h));                 // T404 D10: a new file goes into the MultiCore folder, wherever the auto core lies
    if (named) {
        bool there = false;
        for (int m = 0; m < nm; m++) {
            if (!strcasecmp(media[m], h)) {
                copy(h, sizeof(h), media[m]);
                there = named == 1;
            }
        }
        if ((int)strlen(h) >= cap) {
            return RCR_HOME_ASK;
        }
        strcpy(medium, h);
        return there ? RCR_OK : RCR_HOME_GONE;
    }
    bool have = rc_home_medium(env_.boot(), h, sizeof(h));
    if (have) {
        have = false;
        for (int m = 0; m < nm; m++) {
            if (!strcasecmp(media[m], h)) {
                copy(h, sizeof(h), media[m]);
                have = true;
            }
        }
        if (!have) {                                                    // T404 D5: a stick that is silent is not a reason to put the cores somewhere else
            if ((int)strlen(h) < cap) {
                strcpy(medium, h);
                return RCR_HOME_GONE;
            }
            return RCR_HOME_ASK;
        }
    }
    if (!have && home_[0]) {
        copy(h, sizeof(h), home_);
        have = true;
    }
    if (!have || (int)strlen(h) >= cap) {
        return RCR_HOME_ASK;
    }
    strcpy(medium, h);
    return RCR_OK;
}

// "Usb1" -> "USB1 does not answer. ...": the words of the refusal (T404 D5)
static void home_gone(RcResult r, const char *medium, RcOutcome *o)
{
    if (r != RCR_HOME_GONE) {
        return;
    }
    char n[RC_MEDIUM_MAX];
    copy(n, sizeof(n), medium);
    const bool usb = !strncasecmp(n, "usb", 3);
    if (usb) {
        memcpy(n, "USB", 3);
    }
    snprintf(o->why, RC_WHY, "%s does not answer. Nothing was changed. Check the %s or restart.", n, usb ? "stick" : "card");
}

void RegClient::set_home(const char *medium)
{
    copy(home_, sizeof(home_), medium);
}

namespace {

struct Dl {
    FoFs *fs;
    void *h;
    const char *path;                                               // D13: the .part, emptied when the file starts anew
    sha256_t sha;                                                   // of the bytes of the .part from its first byte on, also across the tries (D13)
    uint32_t got, want;
    bool werr, over, cancel;
    bool fresh;                                                     // D13: no byte of this try has come yet
    bool anew;                                                      // D13: this try's answer began at another byte: the .part was emptied, nothing of it taken
    int64_t start;                                                  // D13: where the body of this try's answer begins in the file (https_get_from)
    int (*prog)(void *, uint32_t, uint32_t);
    void *pctx;
    RcWatch *w;                                                     // D10: the screen's overlay
};

// D13: the try a download is at and the byte it asks from, for the overlay
void wtry(RcWatch *w, int k, uint32_t from)
{
    if (!w) {
        return;
    }
    w->seq = w->seq + 1;
    __sync_synchronize();
    w->attempt = k;
    w->attempts = RC_TRIES;
    w->from = from;
    __sync_synchronize();
    w->seq = w->seq + 1;
}

// D13: the file starts anew: the .part emptied (open_write empties it), the hash begun again
bool dl_restart(Dl *s)
{
    if (s->h) {
        s->fs->close(s->h);
    }
    s->h = s->fs->open_write(s->path);
    sha256_init(&s->sha);
    s->got = 0;
    if (!s->h) {
        s->werr = true;
        return false;
    }
    return true;
}

int dl_sink(void *c, const uint8_t *d, size_t n)
{
    Dl *s = (Dl *)c;
    if (s->fresh) {                                                 // D13: the first bytes of a try continue the .part only when they begin where it ends
        s->fresh = false;
        if (s->start != (int64_t)s->got) {
            const bool whole = s->start == 0;                       // a 200 (the server ignored the range), or a 206 from the first byte: the file anew
            if (!dl_restart(s)) {
                return 1;
            }
            if (!whole) {                                           // a 206 from another byte: none of it is taken; the next try asks for the whole file
                s->anew = true;
                return 1;
            }
        }
    }
    if ((uint64_t)s->got + n > s->want) {
        s->over = true;
        return 1;
    }
    if (!s->fs->write(s->h, d, (uint32_t)n)) {
        s->werr = true;
        return 1;
    }
    sha256_update(&s->sha, d, (uint32_t)n);
    s->got += (uint32_t)n;
    wput(s->w, RCS_FILE, 0, s->got, s->want);
    if (s->prog && s->prog(s->pctx, s->got, s->want)) {
        s->cancel = true;
        return 1;
    }
    return 0;
}

}  // namespace

// The download of `e` to part_path, checked (size and SHA-256 of the bytes received, and for a .cor that this host
// reads it), then named final_path; an existing final_path is replaced by a rename of it to <final>.old and back out of the way (the old file is there until
// the new one has its name). Nothing is left but the final file: the .part goes on every failure but one - when the new file cannot take the name and the
// old one cannot come back either, both stay (.part and .old) and load() sorts them out. RCR_WRITE names the file in o->why.
// D13: a body that breaks off keeps the .part (its handle stays open) and the client asks github.com again from the bytes it holds, at most RC_TRIES - 1
// times after the first try; the first try is resumed only when its body broke off, a later one also after any other failure. A cancel ends it at once.
RcResult RegClient::fetch(const RcEntry &e, const char *dir, const char *part_path, const char *final_path, RcOutcome *o, bool is_cor)
{
    FoFs &fs = env_.fs();
    uint64_t freeb = 0;
    if (fs.free_bytes(dir, &freeb) && freeb < (uint64_t)e.size + 65536u) {
        return RCR_NO_ROOM;
    }
    Dl d;
    memset(&d, 0, sizeof(d));
    d.fs = &fs;
    d.path = part_path;
    d.want = e.size;
    d.prog = prog_;
    d.pctx = prog_ctx_;
    d.w = watch_;
    sha256_init(&d.sha);
    d.h = fs.open_write(part_path);
    if (!d.h) {
        const char *busy = fs.busy_why();                           // the flash drive's lock is held by another job (the boot check): that is the reason, not the file
        if (busy) {
            snprintf(o->why, RC_WHY, "Not saved: %s", busy);
        } else {
            snprintf(o->why, RC_WHY, "%s could not be created", part_path);
        }
        return RCR_WRITE;
    }
    char why[RC_WHY] = "";
    wstep_ = RCS_FILE;
    sessions_in();                                                  // D11
    https_watch(watch_cb, this);                                    // D10: the overlay names the connection; <- stops it there too
    int st = -1;
    bool stop = false;
    uint32_t from = 0;
    for (int t = 1;; t++) {                                         // D13: each try asks github.com again (the asset host's URL is signed and runs out)
        from = d.got;
        wtry(watch_, t, from);
        wput(watch_, RCS_FILE, "", from, e.size);                   // no host yet: "Starting the download" until it connects
        if (t > 1) {
            char l[160];
            snprintf(l, sizeof(l), "registry: %s: try %d of %d asks from byte %u of %u", e.id, t, RC_TRIES, (unsigned)from, (unsigned)e.size);
            env_.log(l);
        }
        d.fresh = true;
        d.anew = false;
        d.start = -1;
        why[0] = 0;
        st = https_get_from(e.url, from, &d.start, dl_sink, &d, why, sizeof(why));
        stop = d.cancel || !strcmp(why, "Cancelled");               // <- in the bytes, or (D10) while it connects: nothing goes on
        if (stop || d.werr || d.over) {
            break;
        }
        if (from && (d.anew || d.start == 0)) {
            char l[160];
            snprintf(l, sizeof(l), "registry: %s: the answer to byte %u began at byte %d: the .part starts anew", e.id, (unsigned)from, (int)d.start);
            env_.log(l);
        }
        if ((st == 200 || st == 206) && !d.anew) {                  // the body came whole; the checks below say what it is worth
            break;
        }
        const bool broke = st < 0 && d.start >= 0 && !d.anew;      // the body began and broke off (an error, the peer closed, a time limit of D3)
        if ((t == 1 && !broke) || t == RC_TRIES) {
            break;
        }
        char l[200];
        snprintf(l, sizeof(l), "registry: %s: try %d of %d ended with %u of %u bytes in the .part: %s", e.id, t, RC_TRIES, (unsigned)d.got, (unsigned)e.size,
                 why[0] ? why : "no answer");
        env_.log(l);
    }
    https_watch(0, 0);
    if (!batch_) {
        sessions_out();                                             // update_all: once at its end
    }
    bool closed = d.h ? fs.close(d.h) : false;
    RcResult r = RCR_OK;
    if (stop) {
        copy(o->why, RC_WHY, "cancelled");
        r = RCR_DOWNLOAD;
    } else if (d.werr) {
        snprintf(o->why, RC_WHY, "%s could not be written", part_path);
        r = RCR_WRITE;
    } else if (d.over) {
        r = RCR_SIZE;
    } else if (d.anew) {
        snprintf(o->why, RC_WHY, "the answer to the resume did not begin at byte %u", (unsigned)from);
        r = RCR_DOWNLOAD;
    } else if (st != 200 && st != 206) {
        if (st < 0) {
            copy(o->why, RC_WHY, why[0] ? why : "no answer");
        } else {
            snprintf(o->why, RC_WHY, "HTTP %d", st);
        }
        r = RCR_DOWNLOAD;
    } else if (!closed) {
        snprintf(o->why, RC_WHY, "%s could not be written", part_path);
        r = RCR_WRITE;
    } else if (d.got != e.size) {
        r = RCR_SIZE;
    } else {
        uint8_t dig[32];
        char hex[65];
        sha256_final(&d.sha, dig);
        sha256_hex(dig, hex);
        if (strcmp(hex, e.sha256)) {
            r = RCR_HASH;                                           // the stream's SHA-256 is the proof; the file is not read back from the medium (T331 P2, #444)
        }
    }
    if (r == RCR_OK && e.kind == RCK_PATCH) {                       // T379: the host reads it, and it is for the bitstream the entry names
        char ver[RC_VER_MAX], bits[65];
        if (!env_.txp_info(part_path, ver, sizeof(ver), bits) || strcmp(bits, e.bits)) {
            copy(o->why, RC_WHY, "the file is not the patch the registry names");
            r = RCR_NOT_COR;
        }
    }
    if (r == RCR_OK && is_cor) {
        char ver[RC_VER_MAX];
        int hooks = 0;
        if (!env_.cor_info(part_path, ver, sizeof(ver), &hooks)) {
            r = RCR_NOT_COR;
        } else {
            o->hooks = hooks;
        }
    }
    if (r != RCR_OK) {
        fs.remove(part_path);
        return r;
    }
    char old[FO_PATH_MAX];
    snprintf(old, sizeof(old), "%s.old", final_path);
    bool had = is_file(fs, final_path);
    if (had) {
        if (is_file(fs, old)) {
            fs.remove(old);
        }
        if (!fs.rename(final_path, old)) {
            fs.remove(part_path);
            snprintf(o->why, RC_WHY, "%s could not be replaced", final_path);
            return RCR_WRITE;
        }
    }
    if (!fs.rename(part_path, final_path)) {
        if (had && !fs.rename(old, final_path)) {                   // review A4: the old file did not come back: both stay as they are. load() gives the old one its name back, or the checked download when there is no old one
            snprintf(o->why, RC_WHY, "%s could not be written; F5 sorts it out when it opens", final_path);
            return RCR_WRITE;
        }
        fs.remove(part_path);
        snprintf(o->why, RC_WHY, "%s could not be written", final_path);
        return RCR_WRITE;
    }
    if (had) {
        if (!is_cor) {
            fs.remove(old);
        }
        o->replaced = true;
    }
    return RCR_OK;
}

// ---- T374: a maker's firmware: the zip from the maker's site, the file for this machine out of it, the .cor of that ----------------------------------------

namespace {
struct FwBar {                                                          // one bar over the three steps
    int (*prog)(void *, uint32_t, uint32_t);
    void *pctx;
    RcWatch *w;
    bool cancel;
};

int fw_step(FwBar &b, int step, uint32_t base, uint32_t done, uint32_t total)
{
    if (b.w) {
        b.w->base = base;                                               // before wput: the screen takes the watch whole, a frame with the old base is one bar step off at most
    }
    wput(b.w, step, 0, done, total);
    if ((b.prog && b.prog(b.pctx, done, total)) || (b.w && b.w->cancel)) {
        b.cancel = true;
    }
    return b.cancel ? 1 : 0;
}

struct FwMake { FwBar *b; uint32_t base, span; };
int fw_make_cb(void *c, uint32_t done, uint32_t total)
{
    FwMake &m = *(FwMake *)c;
    return fw_step(*m.b, RCS_MAKE, m.base, total ? (uint32_t)((uint64_t)done * m.span / total) : 0, m.span);
}

// `n` packed bytes of the zip from `at` on, inflated into `out`: exactly `want` bytes, or it is an error. The zip was checked as a whole by its SHA-256 before.
RcResult fw_unpack(FoFs &fs, const char *zip, uint32_t at, uint32_t n, const char *out, uint32_t want, FwBar &bar, uint32_t base, char *why)
{
    enum { IN = 16384 };
    tinfl_decompressor *inf = (tinfl_decompressor *)malloc(sizeof(tinfl_decompressor));
    uint8_t *in = (uint8_t *)malloc(IN), *dict = (uint8_t *)malloc(TINFL_LZ_DICT_SIZE);
    void *hi = fs.open_read(zip), *ho = hi && inf && in && dict ? fs.open_write(out) : 0;
    RcResult r = RCR_OK;
    uint32_t got = 0;
    if (!ho) {
        snprintf(why, RC_WHY, !inf || !in || !dict ? "not enough memory to unpack" : "%s could not be opened", hi ? out : zip);
        r = RCR_WRITE;
    } else {
        tinfl_init(inf);
        size_t have = 0, ip = 0, dp = 0;
        uint32_t skip = at;
        tinfl_status st = TINFL_STATUS_NEEDS_MORE_INPUT;
        while (r == RCR_OK && st != TINFL_STATUS_DONE) {
            if (ip == have && (skip || n)) {
                const uint32_t room = skip ? skip : n;
                const int k = fs.read(hi, in, room < IN ? room : IN);
                if (k <= 0) {
                    snprintf(why, RC_WHY, "%s could not be read", zip);
                    r = RCR_WRITE;
                    break;
                }
                if (skip) {
                    skip -= (uint32_t)k;
                    if (fw_step(bar, RCS_UNPACK, base, 0, want)) {
                        break;
                    }
                    continue;
                }
                n -= (uint32_t)k;
                have = (size_t)k;
                ip = 0;
            }
            size_t il = have - ip, ol = TINFL_LZ_DICT_SIZE - dp;
            st = tinfl_decompress(inf, in + ip, &il, dict, dict + dp, &ol, n ? TINFL_FLAG_HAS_MORE_INPUT : 0);
            ip += il;
            if (st < 0 || (uint64_t)got + ol > want || (st == TINFL_STATUS_NEEDS_MORE_INPUT && !n && ip == have)) {
                snprintf(why, RC_WHY, "the file in the zip does not unpack");
                r = RCR_NOT_COR;
                break;
            }
            if (ol && !fs.write(ho, dict + dp, (uint32_t)ol)) {
                snprintf(why, RC_WHY, "%s could not be written", out);
                r = RCR_WRITE;
                break;
            }
            got += (uint32_t)ol;
            dp = (dp + ol) & (TINFL_LZ_DICT_SIZE - 1);
            if (ol && fw_step(bar, RCS_UNPACK, base, got, want)) {
                break;
            }
        }
        if (r == RCR_OK && !bar.cancel && got != want) {
            snprintf(why, RC_WHY, "the file in the zip is not as long as the list says");
            r = RCR_NOT_COR;
        }
    }
    if (ho && !fs.close(ho) && r == RCR_OK) {
        snprintf(why, RC_WHY, "%s could not be written", out);
        r = RCR_WRITE;
    }
    if (hi) {
        fs.close(hi);
    }
    free(inf);
    free(in);
    free(dict);
    return r;
}
}  // namespace

RcResult RegClient::fetch_fw(const RcEntry &e, const char *dir, const char *cor, RcOutcome *o)
{
    FoFs &fs = env_.fs();
    char zip[FO_PATH_MAX], part[FO_PATH_MAX], bin[FO_PATH_MAX];
    snprintf(zip, sizeof(zip), "%s/%s.fwz", dir, e.id);
    snprintf(part, sizeof(part), "%s.part", zip);
    snprintf(bin, sizeof(bin), "%s/%s.fwb", dir, e.id);
    // the most that lies there at one time: zip and unpacked file, or (the zip is gone then) the unpacked file and the new .cor
    const uint64_t need = (uint64_t)e.unpacked + (e.size > e.unpacked ? e.size : e.unpacked) + 131072u;
    uint64_t freeb = 0;
    if (fs.free_bytes(dir, &freeb) && freeb < need) {
        snprintf(o->why, RC_WHY, "It needs %u MB free for the moment, the medium has %u MB", (unsigned)((need + 1048575u) >> 20), (unsigned)(freeb >> 20));
        return RCR_NO_ROOM;
    }
    FwBar bar = { prog_, prog_ctx_, watch_, false };
    if (watch_) {
        watch_->base = 0;
        watch_->all = e.size + 4u * e.unpacked;                          // the converter reads, writes and reads back: three times the file, about
    }
    RcResult r = fetch(e, dir, part, zip, o, false);
    if (r == RCR_HASH || r == RCR_SIZE) {
        snprintf(o->why, RC_WHY, "%s has another file there now; the list is renewed once a day", e.site);
    }
    if (r == RCR_OK) {
        r = fw_unpack(fs, zip, e.offset, e.packed, bin, e.unpacked, bar, e.size, o->why);
        fs.remove(zip);
    }
    if (r == RCR_OK && !bar.cancel) {
        FwMake m = { &bar, e.size + e.unpacked, 3u * e.unpacked };
        const bool had = is_file(fs, cor);
        r = (RcResult)env_.fw_make(bin, cor, fw_make_cb, &m, o->why, RC_WHY);
        o->replaced = had && r == RCR_OK;
    }
    if (is_file(fs, bin)) {
        fs.remove(bin);
    }
    if (bar.cancel && r == RCR_OK) {                                      // the .cor that was there is untouched: the converter had not begun
        copy(o->why, RC_WHY, "cancelled");
        r = RCR_DOWNLOAD;
    }
    if (watch_) {
        watch_->all = 0;
        watch_->base = 0;
    }
    return r;
}

// The folder `dir` is there, or is made
static bool dir_ready(FoFs &fs, const char *dir)
{
    FoStat st;
    if (fs.stat(dir, &st)) {
        return true;
    }
    char up[FO_PATH_MAX];                                              // T358 D12: "/<medium>/MultiCore/cores": the folder above it first (a person may have removed it)
    copy(up, sizeof(up), dir);
    char *s = strrchr(up, '/');
    if (s && s > up + 1 + setloc_volume_len(up + 1)) {
        *s = 0;
        if (!fs.stat(up, &st)) {
            fs.make_dir(up);
        }
    }
    return fs.make_dir(dir);
}

// ---- T379: a patch (.txp) on a maker's firmware: <patches>/<id>.txp, its source record <patches>/<id>.source beside it. The name stays over an update, so a boot
// menu entry that starts with it ("@<id>.txp") starts with the new one.

// The row of a patch: the installed file, where it came from, and whether its firmware is there
void RegClient::patch_row(RcRow &r, const RcEntry &e, bool read)
{
    char dir[RC_CDIR_MAX], p[FO_PATH_MAX], bits[65];
    bool in_menu;
    {
        Timed t(env_, T_BITS);
        in_menu = env_.bits_in_menu(e.bits);
    }
    if (in_menu) {
        r.fit = RCP_FITS;
    } else {
        r.fit = RCP_NOFW;
        char medium[RC_MEDIUM_MAX];
        if (find_cor(e.fwid, medium)) {                                // F5 installed this maker's firmware (T374): which one?
            char cdir[RC_CDIR_MAX], text[RC_URL_MAX + 96];
            cores_dir(medium, e.fwid, cdir, sizeof(cdir));
            RcCor c;
            if (!core_info(cdir, e.fwid, read, &c, text, sizeof(text))) {
                r.flags |= RCF_PENDING;
            }
            r.fit = c.bits[0] && !strcmp(c.bits, e.bits) ? RCP_NOMENU : RCP_OTHER;
            copy(r.fwhave, sizeof(r.fwhave), c.ok ? c.version : "");
            if (text[0]) {                                             // the version its maker's page named
                char v[RC_VER_MAX];
                rec_get(text, "version", v, sizeof(v));
                if (v[0]) {
                    copy(r.fwhave, sizeof(r.fwhave), v);
                }
            }
        }
    }
    const int unfit = r.fit == RCP_OTHER ? RCM_NOFIT : RCM_NEEDFW;
    if (patch_dir(dir, sizeof(dir), e.id)) {
        snprintf(p, sizeof(p), "%s/%s.txp", dir, e.id);
        if (has_file(p)) {
            r.flags |= RCF_INSTALLED;
            const char *sl = strchr(dir + 1, '/');
            int mn = sl ? (int)(sl - dir - 1) : (int)strlen(dir + 1);      // no "%.*s": the board's printf has no precision
            mn = mn < (int)sizeof(r.medium) - 1 ? mn : (int)sizeof(r.medium) - 1;
            memcpy(r.medium, dir + 1, mn);
            r.medium[mn] = 0;
            if (r.flags & RCF_PENDING) {                                   // F14: installed and where; the mark follows
                return;
            }
            char url[RC_URL_MAX] = "", name[48] = "";
            patch_seen(p, dir, e.id, r.installed, bits, url, name);
            if (bits[0] && env_.bits_in_menu(bits)) {
                r.flags |= RCF_HOLDS;
            }
            int owner = -1;
            for (int s = 0; s < nsrc_ && url[0]; s++) {
                if (!cmp_path(src_[s].url, url)) {
                    owner = s;
                }
            }
            copy(r.origin, sizeof(r.origin), owner >= 0 ? src_[owner].name : name[0] ? name : url);
            if (patch_newer(e.version, r.installed)) {
                r.flags |= RCF_NEWER;
            }
            if (owner < 0) {
                r.mark = RCM_NOSOURCE;
            } else if (owner != e.src) {
                r.mark = RCM_NONE;
                r.flags |= RCF_OTHER_SOURCE;
            } else if (r.fit == RCP_FITS) {
                r.mark = (r.flags & RCF_NEWER) ? RCM_UPDATE : RCM_INSTALLED;
            } else {
                r.mark = (r.flags & RCF_HOLDS) ? RCM_INSTALLED : unfit;   // the maker's firmware is as it was for the installed file; the entry's needs another
            }
            return;
        }
    }
    if (r.fit != RCP_FITS && !(r.flags & RCF_PENDING)) {
        r.mark = unfit;
    }
}

// F12: the installed patch `txp` of <dir> and its record: opened when new or changed (their size and date in the listing), else from what was read before
void RegClient::patch_seen(const char *txp, const char *dir, const char *id, char *ver, char *bits, char *url, char *name)
{
    char rec[FO_PATH_MAX];
    snprintf(rec, sizeof(rec), "%s/%s.source", dir, id);
    int d;
    const RcFile *f = snap_file(txp, &d);
    const RcFile *s = snap_file(rec, &d);
    const uint32_t size = f ? f->size : 0, mtime = f ? f->mtime : 0, ssize = s ? s->size : 0, smtime = s ? s->mtime : 0;
    RcPatchSeen *at = 0;
    for (int i = 0; i < nseen_ && !at; i++) {
        at = !strcasecmp(seen_[i].path, txp) ? &seen_[i] : 0;
    }
    if (f && at && at->size == size && at->mtime == mtime && at->ssize == ssize && at->smtime == smtime) {
        copy(ver, RC_VER_MAX, at->ver);
        copy(bits, 65, at->bits);
        copy(url, RC_URL_MAX, at->url);
        copy(name, 48, at->name);
        return;
    }
    if (!env_.txp_info(txp, ver, RC_VER_MAX, bits)) {
        ver[0] = 0;
        bits[0] = 0;
    }
    char text[RC_URL_MAX + 96];
    if (has_file(rec) && read_text(env_.fs(), rec, text, sizeof(text)) > 0) {
        rec_get(text, "url", url, RC_URL_MAX);
        rec_get(text, "name", name, 48);
    }
    if (!f) {
        return;                                                         // not in a listing: nothing says when it changes
    }
    if (!at) {
        RcPatchSeen *g = (RcPatchSeen *)realloc(seen_, (size_t)(nseen_ + 1) * sizeof(RcPatchSeen));
        if (!g) {
            return;
        }
        seen_ = g;
        at = &seen_[nseen_++];
    }
    copy(at->path, sizeof(at->path), txp);
    at->size = size;
    at->mtime = mtime;
    at->ssize = ssize;
    at->smtime = smtime;
    copy(at->ver, sizeof(at->ver), ver);
    copy(at->bits, sizeof(at->bits), bits);
    copy(at->url, sizeof(at->url), url);
    copy(at->name, sizeof(at->name), name);
}

void RegClient::seen_drop(const char *txp)
{
    for (int i = 0; i < nseen_; i++) {
        if (!strcasecmp(seen_[i].path, txp)) {
            seen_[i] = seen_[--nseen_];
            return;
        }
    }
}

// A replace that a power cut stopped: as clean_cut does for a .cor
void RegClient::patch_clean(const RcEntry &e)
{
    char dir[RC_CDIR_MAX], txp[FO_PATH_MAX], old[FO_PATH_MAX], part[FO_PATH_MAX], hex[65];
    if (!patch_dir(dir, sizeof(dir), e.id)) {
        return;
    }
    FoFs &fs = env_.fs();
    snprintf(txp, sizeof(txp), "%s/%s.txp", dir, e.id);
    snprintf(old, sizeof(old), "%s.old", txp);
    snprintf(part, sizeof(part), "%s.part", txp);
    bool has = has_file(txp), changed = false;
    uint64_t size = 0;
    if (!has && has_file(part) && file_sha(fs, part, hex, &size) && size == e.size && !strcmp(hex, e.sha256) && fs.rename(part, txp)) {
        has = changed = true;
    }
    if (has_file(old)) {
        if (has) {
            fs.remove(old);
        } else if (fs.rename(old, txp)) {
            changed = true;
        }
        snap_del(old);
    }
    if (has_file(part)) {
        fs.remove(part);
        snap_del(part);
    }
    if (changed) {
        snap_put(txp, false);
        char l[200];
        snprintf(l, sizeof(l), "registry: %s was cut in a replace; it is back", txp);
        env_.log(l);
        env_.patch_changed(txp + strlen(dir) + 1, false);
    }
}

RcResult RegClient::patch_act(int row, RcOutcome *o)
{
    const RcRow &r = rows_[row];
    const RcEntry &e = ent_[r.entry];
    if (r.flags & RCF_OTHER_SOURCE) {
        return RCR_OTHER_SOURCE;
    }
    const bool there = (r.flags & RCF_INSTALLED) != 0, was_nosource = r.mark == RCM_NOSOURCE;
    if (there && !was_nosource && !(r.flags & RCF_NEWER)) {
        return RCR_CURRENT;
    }
    if ((r.flags & RCF_HOLDS) && r.fit != RCP_FITS) {
        snprintf(o->why, RC_WHY, "it needs %s %s; the installed %s fits and stays", e.fwname, e.fwver, r.installed);
        return RCR_NO_FIT;
    }
    char dir[RC_CDIR_MAX], txp[FO_PATH_MAX], part[FO_PATH_MAX], rec[FO_PATH_MAX], text[RC_URL_MAX + 96], l[200];
    char mc[RC_MEDIUM_MAX];
    if (!there && env_.folder_medium(mc, sizeof(mc)) && home(mc, sizeof(mc)) == RCR_HOME_GONE) {    // T404 D10: a new patch has one place
        home_gone(RCR_HOME_GONE, mc, o);
        return RCR_HOME_GONE;
    }
    if (!patch_dir(dir, sizeof(dir), e.id)) {
        copy(o->why, RC_WHY, "the patch needs a MultiCore folder: make one in F8");
        return RCR_WRITE;
    }
    HttpsGate g;
    if (!gate(&g)) {
        copy(o->why, RC_WHY, g.why);
        return RCR_GATE;
    }
    FoFs &fs = env_.fs();
    if (!dir_ready(fs, dir)) {
        snprintf(o->why, RC_WHY, "the folder %s could not be made", dir);
        return RCR_WRITE;
    }
    snprintf(txp, sizeof(txp), "%s/%s.txp", dir, e.id);
    snprintf(part, sizeof(part), "%s.part", txp);
    snprintf(rec, sizeof(rec), "%s/%s.source", dir, e.id);
    const RcResult fr = fetch(e, dir, part, txp, o, false);
    if (fr != RCR_OK) {
        return fr;
    }
    copy(o->path, sizeof(o->path), txp);
    snprintf(text, sizeof(text), "url=%s\nname=%s\n", src_[e.src].url, src_[e.src].name);
    const RcResult res = write_text(fs, rec, text) ? RCR_OK : RCR_RECORD;
    o->bound = was_nosource && res == RCR_OK;
    env_.patch_changed(txp + strlen(dir) + 1, false);
    snap_put(txp, false);
    snap_put(rec, false);
    seen_drop(txp);
    snprintf(l, sizeof(l), "registry: patch %s %s from %s -> %s%s", e.id, e.version, src_[e.src].name, txp, o->replaced ? " (replaced)" : "");
    env_.log(l);
    if (!batch_) {
        rows_make(false);
        env_.cor_save();
    }
    return res;
}

RcResult RegClient::patch_remove(int row, RcOutcome *o)
{
    const RcRow &r = rows_[row];
    char dir[RC_CDIR_MAX], rec[FO_PATH_MAX], l[200];
    if (!(r.flags & RCF_INSTALLED) || !patch_dir(dir, sizeof(dir), ent_[r.entry].id)) {
        return RCR_NOT_INSTALLED;
    }
    if (r.flags & RCF_OTHER_SOURCE) {
        return RCR_OTHER_SOURCE;
    }
    FoFs &fs = env_.fs();
    const char *id = ent_[r.entry].id;
    snprintf(o->path, sizeof(o->path), "%s/%s.txp", dir, id);
    snprintf(rec, sizeof(rec), "%s/%s.source", dir, id);
    if (!fs.remove(o->path)) {
        snprintf(o->why, RC_WHY, "%s.txp could not be deleted", id);
        return RCR_WRITE;
    }
    if (is_file(fs, rec)) {
        fs.remove(rec);
    }
    snap_del(o->path);
    snap_del(rec);
    env_.patch_changed(o->path + strlen(dir) + 1, true);
    snprintf(l, sizeof(l), "registry: removed %s", o->path);
    env_.log(l);
    rows_make(false);
    return RCR_OK;
}

RcResult RegClient::act(int row, bool menu, RcOutcome *o)
{
    link_stop();                                                        // T347 D9: a comparison in flight ends with anything that changes rows or files
    memset(o, 0, sizeof(*o));
    if (row >= 0 && row < nrows_ && rows_[row].entry >= 0 && ent_[rows_[row].entry].kind == RCK_PATCH) {
        if (rows_[row].flags & RCF_PENDING) {
            return RCR_READING;
        }
        return patch_act(row, o);
    }
    if (row < 0 || row >= nrows_ || rows_[row].entry < 0 || ent_[rows_[row].entry].kind != RCK_CORE) {
        return RCR_BAD_ROW;
    }
    const RcRow &r = rows_[row];
    const RcEntry &e = ent_[r.entry];
    if (r.flags & RCF_PENDING) {
        return RCR_READING;
    }
    if (r.flags & RCF_OTHER_SOURCE) {
        return RCR_OTHER_SOURCE;
    }
    if (r.mark == RCM_INSTALLED) {
        return RCR_CURRENT;
    }
    char medium[RC_MEDIUM_MAX];
    if (r.flags & RCF_INSTALLED) {
        copy(medium, sizeof(medium), r.medium);                      // an update or a bind replaces the file where it is
    } else {
        RcResult hr = home(medium, sizeof(medium));
        if (hr != RCR_OK) {
            home_gone(hr, medium, o);
            return hr;
        }
        auto listed = [&]() {
            for (int m = 0; snap_ && m < snap_->nm; m++) {
                if (!strcasecmp(snap_->media[m], medium)) {
                    return true;
                }
            }
            return !snap_;
        };
        if (!listed()) {                                             // it came up after the folders were listed (T404): what lies there is not in the rows yet
            const int en = r.entry;
            scan();
            rows_make(false);
            for (int i = 0; i < nrows_ && listed(); i++) {
                if (rows_[i].entry == en) {
                    return act(i, menu, o);                          // the row as it is now: installed there already, still to be read, or new
                }
            }
            return RCR_READING;
        }
    }
    char dir[FO_PATH_MAX], cor[FO_PATH_MAX], part[FO_PATH_MAX], folder[FO_PATH_MAX], rec[FO_PATH_MAX];
    cores_dir(medium, e.id, dir, sizeof(dir));                     // T358: the folder that holds it (an update replaces where it is), else the first of the medium
    snprintf(cor, sizeof(cor), "%s/%s.cor", dir, e.id);
    snprintf(part, sizeof(part), "%s.part", cor);
    snprintf(folder, sizeof(folder), "%s/%s", dir, e.id);
    snprintf(rec, sizeof(rec), "%s/%s.source", folder, e.id);
    int idx[BOOT_MAX];
    bool in_menu = fo_boot_refs(env_.boot(), cor, idx, BOOT_MAX) > 0;
    if (menu && !in_menu && env_.boot().n >= BOOT_MAX) {
        snprintf(o->why, RC_WHY, "Menu full (%d/%d): remove one in F7 first.", env_.boot().n, BOOT_MAX);
        return RCR_MENU_FULL;                                          // S13: before anything is fetched or written
    }
    HttpsGate g;
    if (!gate(&g)) {
        copy(o->why, RC_WHY, g.why);
        return RCR_GATE;
    }
    FoFs &fs = env_.fs();
    FoStat st;
    if (!dir_ready(fs, dir)) {
        snprintf(o->why, RC_WHY, "the folder %s could not be made", dir);
        return RCR_WRITE;
    }
    char old[FO_PATH_MAX];
    snprintf(old, sizeof(old), "%s.old", cor);
    char before[RC_VER_MAX];
    copy(before, sizeof(before), r.installed);
    if (!e.fw && is_cut(fs, cor, o)) {                                 // T412: a new download would take the .part, and with it the way back
        return RCR_WRITE;
    }
    bool was_nosource = r.mark == RCM_NOSOURCE;
    RcResult fr = e.fw ? fetch_fw(e, dir, cor, o) : fetch(e, dir, part, cor, o, true);
    if (fr != RCR_OK) {
        if (!is_file(fs, old)) {                                       // it makes room for the next one just before the renames
            snap_del(old);
        }
        return fr;
    }
    copy(o->path, sizeof(o->path), cor);
    snap_put(cor, false);
    snap_del(part);
    if (!e.fw && o->replaced) {
        snap_put(old, false);                                          // T412 D1
    }
    if (o->hooks) {
        char l[160];
        snprintf(l, sizeof(l), "registry: %s carries %d install hook record%s; none run (T239.4.2 D7)", e.id, o->hooks, o->hooks == 1 ? "" : "s");
        env_.log(l);
    }
    RcResult res = RCR_OK;
    char text[RC_URL_MAX + 96] = "";
    if (!fs.stat(folder, &st) && !fs.make_dir(folder)) {
        res = RCR_RECORD;
    } else {
        snap_put(folder, true);
        int tn = snprintf(text, sizeof(text), "url=%s\nname=%s\n", src_[e.src].url, src_[e.src].name);
        if (e.fw && tn > 0 && tn < (int)sizeof(text)) {
            snprintf(text + tn, sizeof(text) - (size_t)tn, "version=%s\n", e.version);
        }
        if (!write_text(fs, rec, text)) {
            res = RCR_RECORD;
        }
    }
    const bool ended = e.fw || skip_set(fs, cor, "");                  // T412 D3: an install ends the skip; the install stands when the record cannot be written
    if (!ended) {
        env_.log("registry: the skipped version could not be taken out of the record");
    }
    env_.touched(cor);                                                 // E4: after the record, so the table's new row and the record agree
    {
        int d;
        const RcFile *f = snap_file(cor, &d);
        RcCor c;
        if (f && env_.cor_row(cor, f->size, f->mtime, true, &c)) {     // the SHA-256 is the entry's (fetch() proved it); a maker's firmware is made here, its file is not the entry's
            env_.cor_note(cor, res == RCR_OK ? text : 0, e.fw ? 0 : e.sha256);
            const RcFile *b = snap_file(old, &d);
            if (ended && (!b || o->replaced)) {               // T412 D5: known without opening the .old; else a step reads both
                copy(c.before, sizeof(c.before), b && !e.fw ? before : "");
                c.skip[0] = 0;
                c.have_before = true;
                c.old_size = b ? b->size : 0;
                c.old_mtime = b ? b->mtime : 0;
                env_.cor_before(cor, c);
            }
        }
    }
    o->bound = was_nosource && res == RCR_OK;
    if (menu || in_menu) {                                             // I puts a line in; a line that is there follows the new file (its hash, size and date)
        char why[RC_WHY] = "";
        if (in_menu ? core_line_follow(env_, cor, why, sizeof(why)) < 0 : env_.boot_add(cor, why, sizeof(why)) != 0) {
            copy(o->why, RC_WHY, why);
            res = RCR_MENU;
        } else {
            o->added = menu && !in_menu;
        }
    }
    char l[200];
    snprintf(l, sizeof(l), "registry: %s %s from %s -> %s%s%s", e.id, e.version, src_[e.src].name, cor, o->replaced ? " (replaced)" : "", o->bound ? " (bound)" : "");
    env_.log(l);
    if (!batch_) {
        rows_make(false);                                              // F4: what still waits is read in the steps
        env_.cor_save();                                               // E11: before a core can be started
    }
    return res;
}

RcResult RegClient::install(int row, RcOutcome *o) { return act(row, true, o); }

int RegClient::update_count() const
{
    int n = 0;
    for (int i = 0; i < nrows_; i++) {
        if (rows_[i].mark == RCM_UPDATE && rows_[i].entry >= 0 && ent_[rows_[i].entry].kind != RCK_HOST && !(rows_[i].flags & RCF_OTHER_SOURCE)) {
            n++;
        }
    }
    return n;
}

// The rows keep their order over act(): refresh() runs once at the end, so the marks of the cores not yet reached are those of the start.
RcResult RegClient::update_all(RcAllOutcome *o)
{
    link_stop();                                                        // T347 D9: a comparison in flight ends with anything that changes rows or files
    memset(o, 0, sizeof(*o));
    o->total = update_count();
    int k = 0;
    RcResult ret = RCR_OK;
    batch_ = true;
    for (int i = 0; i < nrows_; i++) {
        const RcRow &r = rows_[i];
        if (r.mark != RCM_UPDATE || r.entry < 0 || ent_[r.entry].kind == RCK_HOST || (r.flags & RCF_OTHER_SOURCE)) {
            continue;
        }
        k++;
        const char *id = ent_[r.entry].id;
        if (aprog_ && aprog_(aprog_ctx_, k, o->total, i)) {            // the row, not the id: two sources may list one id (review A7)
            o->cancelled = true;
            break;
        }
        RcOutcome oc;
        RcResult res = act(i, false, &oc);                     // as D: a menu line that is there follows the new file, none is added
        if (res == RCR_DOWNLOAD && !strcmp(oc.why, "cancelled")) {
            o->cancelled = true;
            break;
        }
        if (res == RCR_OK) {
            o->updated++;
            continue;
        }
        o->failed++;
        if (o->nfail < RC_FAILS) {
            copy(o->fail[o->nfail].id, RC_ID_MAX, id);
            o->fail[o->nfail].result = res;
            copy(o->fail[o->nfail].why, RC_WHY, oc.why);
            o->nfail++;
        }
        if (res == RCR_GATE) {
            ret = RCR_GATE;                                            // the gate is the same for every core: nothing more can be fetched
            break;
        }
    }
    batch_ = false;
    sessions_out();                                                    // D11: once for the run
    rows_make(false);
    env_.cor_save();
    return ret;
}
RcResult RegClient::download(int row, RcOutcome *o) { return act(row, false, o); }

RcResult RegClient::remove(int row, RcOutcome *o)
{
    link_stop();                                                        // T347 D9: a comparison in flight ends with anything that changes rows or files
    memset(o, 0, sizeof(*o));
    if (row >= 0 && row < nrows_ && rows_[row].entry >= 0 && ent_[rows_[row].entry].kind == RCK_PATCH) {
        if (rows_[row].flags & RCF_PENDING) {
            return RCR_READING;
        }
        return patch_remove(row, o);
    }
    if (row < 0 || row >= nrows_ || (rows_[row].entry >= 0 && ent_[rows_[row].entry].kind != RCK_CORE)) {
        return RCR_BAD_ROW;
    }
    const RcRow &r = rows_[row];
    const char *id = r.entry >= 0 ? ent_[r.entry].id : loose_[r.loose].id;   // T328 D19: a core no index lists is removed as a listed one
    if (!(r.flags & RCF_INSTALLED)) {
        return RCR_NOT_INSTALLED;
    }
    if (r.flags & RCF_PENDING) {
        return RCR_READING;
    }
    if (r.flags & RCF_OTHER_SOURCE) {
        return RCR_OTHER_SOURCE;
    }
    FoFs &fs = env_.fs();
    char cor[FO_PATH_MAX], rec[FO_PATH_MAX];
    char cdir[RC_CDIR_MAX];
    cores_dir(r.medium, id, cdir, sizeof(cdir));
    snprintf(cor, sizeof(cor), "%s/%s.cor", cdir, id);
    snprintf(rec, sizeof(rec), "%s/%s/%s.source", cdir, id, id);
    copy(o->path, sizeof(o->path), cor);
    if (is_cut(env_.fs(), cor, o)) {
        return RCR_WRITE;
    }
    for (int guard = 0; guard < BOOT_MAX; guard++) {                   // the boot menu line first: a failed save stops here with every file still there
        int idx[BOOT_MAX];
        if (fo_boot_refs(env_.boot(), cor, idx, BOOT_MAX) <= 0) {
            break;
        }
        if (env_.boot_remove(idx[0]) != 0) {
            return RCR_MENU;
        }
    }
    RcResult res = RCR_OK;
    char rest[FO_PATH_MAX];
    static const char *const end[] = { ".part", ".old" };
    if (!fs.remove(cor)) {
        snprintf(o->why, RC_WHY, "%s could not be deleted", cor);
        res = RCR_WRITE;
    } else {
        snap_del(cor);
    }
    const bool gone = res == RCR_OK;
    if (is_file(fs, rec)) {                                            // the source record only: <id>.cfg, roms/, saves/ and configs/ are the core's own
        if (!fs.remove(rec)) {
            if (res == RCR_OK) {
                snprintf(o->why, RC_WHY, "%s could not be deleted", rec);
            }
            res = RCR_WRITE;
        } else {
            snap_del(rec);
        }
    }
    if (gone) {                                                         // T412: the version before and its record
        if (!core_rests_remove(fs, cor)) {
            if (res == RCR_OK) {
                snprintf(o->why, RC_WHY, "the version before of %s could not be deleted", id);
            }
            res = RCR_WRITE;
        }
        for (int i = 0; i < 2; i++) {
            snprintf(rest, sizeof(rest), "%s%s", cor, end[i]);
            if (!is_file(fs, rest)) {
                snap_del(rest);
            }
        }
    }
    env_.touched(cor);
    char l[200];
    snprintf(l, sizeof(l), "registry: removed %s (%s)", cor, res == RCR_OK ? "its folder is kept" : "failed");
    env_.log(l);
    rows_make(false);                                                   // F4: cores that wait are read by the steps, not here
    env_.cor_save();
    return res;
}

// T412 D3: <id>.cor and <id>.cor.old change places over <id>.cor.part, one rename after the other, so that core_repair finds one of the two versions after a cut
RcResult RegClient::previous(int row, RcOutcome *o)
{
    link_stop();                                                        // T347 D9: a comparison in flight ends with anything that changes rows or files
    memset(o, 0, sizeof(*o));
    if (row < 0 || row >= nrows_ || (rows_[row].entry >= 0 && (ent_[rows_[row].entry].kind != RCK_CORE || ent_[rows_[row].entry].fw))) {
        return RCR_BAD_ROW;                                              // a patch and a maker's firmware: T413
    }
    const RcRow &r = rows_[row];
    const char *id = r.entry >= 0 ? ent_[r.entry].id : loose_[r.loose].id;
    if (!(r.flags & RCF_INSTALLED)) {
        return RCR_NOT_INSTALLED;
    }
    if (r.flags & RCF_PENDING) {
        return RCR_READING;
    }
    if (r.flags & RCF_OTHER_SOURCE) {
        return RCR_OTHER_SOURCE;
    }
    FoFs &fs = env_.fs();
    char dir[RC_CDIR_MAX], cor[FO_PATH_MAX], old[FO_PATH_MAX], part[FO_PATH_MAX], before[RC_VER_MAX], now[RC_VER_MAX], skip[RC_VER_MAX], l[200];
    cores_dir(r.medium, id, dir, sizeof(dir));
    snprintf(cor, sizeof(cor), "%s/%s.cor", dir, id);
    snprintf(old, sizeof(old), "%s.old", cor);
    snprintf(part, sizeof(part), "%s.part", cor);
    copy(o->path, sizeof(o->path), cor);
    int hooks = 0;
    if (is_cut(fs, cor, o)) {                                            // the .part is the installed version, not the rest of a download
        return RCR_WRITE;
    }
    if (!is_file(fs, cor)) {
        snprintf(o->why, RC_WHY, "%s is missing", cor);
        return RCR_WRITE;
    }
    if (!is_file(fs, old)) {
        return RCR_NO_BEFORE;
    }
    if (!env_.cor_info(old, before, sizeof(before), &hooks)) {
        copy(o->why, RC_WHY, "the version before is not a core this host reads");
        return RCR_NOT_COR;
    }
    if (!env_.cor_info(cor, now, sizeof(now), &hooks)) {
        now[0] = 0;
    }
    skip_get(fs, cor, skip, sizeof(skip));
    if (!skip_set(fs, cor, now[0] && strcmp(skip, before) && version_newer(now, before) ? now : "")) {
        copy(o->why, RC_WHY, "the skipped version could not be stored");
        return RCR_RECORD;
    }
    if ((is_file(fs, part) && !fs.remove(part)) || !fs.rename(cor, part)) {   // a .part that is there is the rest of a cut download
        skip_set(fs, cor, skip);
        snprintf(o->why, RC_WHY, "%s could not be replaced", cor);
        return RCR_WRITE;
    }
    if (!fs.rename(old, cor)) {
        const bool back = fs.rename(part, cor);
        skip_set(fs, cor, skip);
        snprintf(o->why, RC_WHY, "%s could not be written%s", cor, back ? "" : "; F5 sorts it out when it opens");
        return RCR_WRITE;
    }
    o->replaced = true;
    RcResult res = RCR_OK;
    if (!fs.rename(part, old)) {
        snprintf(o->why, RC_WHY, "%s is back; the version it replaced could not be kept", before);
        res = RCR_WRITE;
    }
    snap_put(cor, false);
    snap_del(part);
    if (res == RCR_OK) {
        snap_put(old, false);
    } else {
        snap_del(old);
        snap_put(part, false);
    }
    env_.touched(cor);
    const bool kept = res == RCR_OK;
    char why[RC_WHY] = "";
    if (core_line_follow(env_, cor, why, sizeof(why)) < 0) {
        copy(o->why, RC_WHY, why);
        res = RCR_MENU;
    }
    snprintf(l, sizeof(l), "registry: %s %s is back, %s %s", cor, before, now[0] ? now : "?", kept ? "is the version before" : "could not be kept");
    env_.log(l);
    RcCor c;
    char text[RC_URL_MAX + 96];
    core_info(dir, id, true, &c, text, sizeof(text));                   // the table's row again, both files and both records
    rows_make(false);
    env_.cor_save();
    return res;
}

RcResult RegClient::install_host(int row, RcOutcome *o)
{
    link_stop();                                                        // T347 D9: a comparison in flight ends with anything that changes rows or files
    memset(o, 0, sizeof(*o));
    if (row < 0 || row >= nrows_ || rows_[row].entry < 0 || ent_[rows_[row].entry].kind != RCK_HOST) {
        return RCR_BAD_ROW;
    }
    const RcEntry &e = ent_[rows_[row].entry];
    char medium[RC_MEDIUM_MAX];
    RcResult hr = home(medium, sizeof(medium));
    if (hr != RCR_OK) {
        home_gone(hr, medium, o);
        return hr;
    }
    HttpsGate g;
    if (!gate(&g)) {
        copy(o->why, RC_WHY, g.why);
        return RCR_GATE;
    }
    FoFs &fs = env_.fs();
    char dir[FO_PATH_MAX], name[RC_ID_MAX + RC_VER_MAX + 8], fin[FO_PATH_MAX], part[FO_PATH_MAX];
    txu_dir(medium, dir, sizeof(dir));
    snprintf(name, sizeof(name), "%s-%s", e.id, e.version);
    for (char *c = name; *c; c++) {
        if (!((*c >= '0' && *c <= '9') || (*c >= 'a' && *c <= 'z') || (*c >= 'A' && *c <= 'Z') || *c == '.' || *c == '-' || *c == '_')) {
            *c = '_';
        }
    }
    snprintf(fin, sizeof(fin), "%s/%s.txu", dir, name);
    snprintf(part, sizeof(part), "%s.part", fin);
    FoStat st;
    if (!fs.stat(dir, &st) && !fs.make_dir(dir)) {
        snprintf(o->why, RC_WHY, "the folder %s could not be made", dir);
        return RCR_WRITE;
    }
    RcResult fr = fetch(e, dir, part, fin, o, false);
    if (fr != RCR_OK) {
        return fr;
    }
    copy(o->path, sizeof(o->path), fin);
    char l[200];
    snprintf(l, sizeof(l), "registry: host update %s %s -> %s", e.id, e.version, fin);
    env_.log(l);
    return RCR_OK;
}
