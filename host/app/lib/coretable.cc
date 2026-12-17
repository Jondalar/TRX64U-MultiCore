// The host's core table (coretable.h, T319).
#include "coretable.h"
#include "coretouch.h"
#include "hostfs.h"
#include "hostshare.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

namespace {

CoreTable *g_table;                                  // the newest table: coretouch.h's handler reaches it

void on_touch(const char *path)
{
    if (g_table) {
        g_table->touched(path);
    }
}

bool ends_cor(const char *s)
{
    size_t n = strlen(s);
    return n > 4 && !strcasecmp(s + n - 4, ".cor");
}

// "/<medium>/cores/<file>.cor" -> medium and file; false for any other path (it is not kept: the real CmFs answers it)
bool key_of(const char *path, char *medium, int mcap, char *file, int fcap)
{
    if (!path || path[0] != '/') {
        return false;
    }
    const char *m = path + 1, *s1 = strchr(m, '/');
    if (!s1 || s1 == m || s1 - m >= mcap || strncasecmp(s1, "/cores/", 7)) {
        return false;
    }
    const char *f = s1 + 7;
    if (!f[0] || strchr(f, '/') || (int)strlen(f) >= fcap || !ends_cor(f)) {
        return false;
    }
    memcpy(medium, m, (size_t)(s1 - m));
    medium[s1 - m] = 0;
    snprintf(file, fcap, "%s", f);
    return true;
}

// "/<medium>/cores" -> medium; false for any other folder
bool cores_dir(const char *dir, char *medium, int mcap)
{
    if (!dir || dir[0] != '/') {
        return false;
    }
    const char *m = dir + 1, *s1 = strchr(m, '/');
    if (!s1 || s1 == m || s1 - m >= mcap || strcasecmp(s1, "/cores")) {
        return false;
    }
    memcpy(medium, m, (size_t)(s1 - m));
    medium[s1 - m] = 0;
    return true;
}

// The ROM rows packed: per row the flags, the set and the three sizes (5 x 4 bytes), then the role and the names, each with its 0. A block of the heap as long as
// the rows need (CmRows holds 16 rows of 368 bytes of text each).
uint8_t *pack(const CmRows &r, uint16_t *len)
{
    size_t n = 0;
    for (int i = 0; i < r.n; i++) {
        n += 20 + strlen(r.role[i]) + 1 + strlen(r.names[i]) + 1;
    }
    *len = 0;
    if (!r.n || n > 0xFFFF) {
        return 0;
    }
    uint8_t *b = (uint8_t *)malloc(n), *p = b;
    if (!b) {
        return 0;
    }
    for (int i = 0; i < r.n; i++) {
        const CmReq &q = r.req[i];
        int32_t fl = q.flags, st = q.set;
        memcpy(p, &fl, 4);
        memcpy(p + 4, &st, 4);
        memcpy(p + 8, q.sizes, 12);
        p += 20;
        size_t l = strlen(r.role[i]) + 1;
        memcpy(p, r.role[i], l);
        p += l;
        l = strlen(r.names[i]) + 1;
        memcpy(p, r.names[i], l);
        p += l;
    }
    *len = (uint16_t)n;
    return b;
}

void unpack(const uint8_t *b, uint16_t len, CmRows *out)
{
    out->n = 0;
    const uint8_t *p = b, *end = b + len;
    while (b && p + 20 < end && out->n < CM_ROWS) {
        int i = out->n;
        CmReq &q = out->req[i];
        int32_t fl, st;
        memcpy(&fl, p, 4);
        memcpy(&st, p + 4, 4);
        memcpy(q.sizes, p + 8, 12);
        p += 20;
        snprintf(out->role[i], sizeof(out->role[i]), "%s", (const char *)p);
        p += strlen((const char *)p) + 1;
        snprintf(out->names[i], sizeof(out->names[i]), "%s", (const char *)p);
        p += strlen((const char *)p) + 1;
        q.core = "";
        q.folder = "";
        q.role = out->role[i];
        q.names = out->names[i];
        q.flags = fl;
        q.set = st;
        out->n++;
    }
}

}  // namespace

CoreTable::CoreTable(CmFs &in) : in_(in), reads_(0)
{
    memset(e_, 0, sizeof(e_));
    memset(&spare_, 0, sizeof(spare_));
    g_table = this;
    core_touch_hook() = on_touch;
}

CoreTable::~CoreTable()
{
    for (int i = 0; i < CM_CORES; i++) {
        drop(e_[i]);
    }
    drop(spare_);
    if (g_table == this) {
        g_table = 0;
        core_touch_hook() = 0;
    }
}

int CoreTable::entries(void) const
{
    int n = 0;
    for (int i = 0; i < CM_CORES; i++) {
        n += e_[i].used;
    }
    return n;
}

void CoreTable::drop(CtEntry &e)
{
    free(e.rows);
    memset(&e, 0, sizeof(e));
}

CtEntry *CoreTable::find(const char *medium, const char *file)
{
    for (int i = 0; i < CM_CORES; i++) {
        if (e_[i].used && !strcasecmp(e_[i].medium, medium) && !strcasecmp(e_[i].file, file)) {
            return &e_[i];
        }
    }
    return 0;
}

CtEntry *CoreTable::store(const char *medium, const char *file, const CmCoreRead &r)
{
    CtEntry *e = find(medium, file);
    if (e) {
        drop(*e);
    }
    for (int i = 0; !e && i < CM_CORES; i++) {
        e = e_[i].used ? 0 : &e_[i];
    }
    if (!e) {                                         // full (CM_CORES .cor files are kept, as many as a scan reads): the answer is given from the spare entry, which
        drop(spare_);                                 // no lookup finds, so this .cor is read at every ask
        e = &spare_;
    }
    snprintf(e->medium, sizeof(e->medium), "%s", medium);
    snprintf(e->file, sizeof(e->file), "%s", file);
    e->size = r.size;
    e->mtime = r.mtime;
    e->named = r.named;
    snprintf(e->name, sizeof(e->name), "%s", r.named ? r.name : "");
    e->roms = r.roms;
    e->rows = r.roms ? pack(r.rows, &e->rows_len) : 0;
    if (r.roms && r.rows.n && !e->rows) {
        drop(*e);
        return 0;                                     // no memory for the rows: not kept, and answered as a .cor that cannot be read (the next ask reads it again)
    }
    e->shared = r.shared;
    snprintf(e->store, sizeof(e->store), "%s", r.shared ? r.store : "");
    memcpy(e->share, r.share, sizeof(e->share));
    e->used = e != &spare_;
    return e;
}

// The entry of a .cor, read now when the table does not hold it. *keyed false: the path is not a .cor of a cores/ folder (the caller asks the real CmFs).
// Null with *keyed true: the .cor could not be opened (or there was no memory for its rows): every answer is false, as the real CmFs gives it.
CtEntry *CoreTable::get(const char *cor_path, bool *keyed)
{
    char m[12], f[56];
    *keyed = key_of(cor_path, m, sizeof(m), f, sizeof(f));
    if (!*keyed) {
        return 0;
    }
    CtEntry *e = find(m, f);
    if (e) {
        return e;
    }
    CmCoreRead *r = new CmCoreRead;                   // CmRows is 6 KB: on the heap, only while the .cor is read
    reads_++;
    bool ok = in_.core_read(cor_path, r);
    printf("[host] core table: %s read%s (%d reads)\n", cor_path, ok ? "" : ", cannot be opened", reads_);
    e = ok ? store(m, f, *r) : 0;
    delete r;
    return e;
}

int CoreTable::list(const char *dir, CmEntry *out, int max)
{
    int n = in_.list(dir, out, max);
    char m[12];
    if (dir && !strcmp(dir, "/") && n >= 0 && n < max) {
        for (int i = 0; i < CM_CORES; i++) {          // a medium that is not listed is gone (a stick taken out): its entries go
            bool there = false;
            for (int k = 0; e_[i].used && k < n && !there; k++) {
                there = out[k].dir && !strcasecmp(out[k].name, e_[i].medium);
            }
            if (e_[i].used && !there) {
                drop(e_[i]);
            }
        }
    } else if (cores_dir(dir, m, sizeof(m))) {
        check(m, out, n);
    }
    return n;
}

// A listing of <medium>/cores: an entry whose .cor is not in it, or has another size or date, goes. A listing that failed (n < 0) or filled its buffer drops
// what it does not show as well (it may still be there: it is read again when asked).
void CoreTable::check(const char *medium, const CmEntry *out, int n)
{
    for (int i = 0; i < CM_CORES; i++) {
        CtEntry &e = e_[i];
        if (!e.used || strcasecmp(e.medium, medium)) {
            continue;
        }
        const CmEntry *l = 0;
        for (int k = 0; k < n && !l; k++) {
            l = !out[k].dir && !strcasecmp(out[k].name, e.file) ? &out[k] : 0;
        }
        if (!l) {
            drop(e);
        } else if (!e.size && !e.mtime) {
            e.size = (uint32_t)l->size;               // a reader that gave no size and date: the listing's stand for the .cor that was read
            e.mtime = l->mtime;
        } else if (e.size != (uint32_t)l->size || e.mtime != l->mtime) {
            drop(e);
        }
    }
}

bool CoreTable::core_known(const char *cor_path)
{
    char m[12], f[56];
    return key_of(cor_path, m, sizeof(m), f, sizeof(f)) && find(m, f);
}

bool CoreTable::core_name(const char *cor_path, char *name, int n)
{
    bool keyed;
    CtEntry *e = get(cor_path, &keyed);
    if (!keyed) {
        reads_++;
        return in_.core_name(cor_path, name, n);
    }
    if (!e) {
        return false;
    }
    snprintf(name, n, "%s", e->name);
    return e->named;
}

bool CoreTable::core_roms(const char *cor_path, CmRows *out)
{
    bool keyed;
    CtEntry *e = get(cor_path, &keyed);
    if (!keyed) {
        reads_++;
        return in_.core_roms(cor_path, out);
    }
    out->n = 0;
    if (!e || !e->roms) {
        return false;
    }
    unpack(e->rows, e->rows_len, out);
    return true;
}

bool CoreTable::core_setting(const char *cor_path, const char *key, const char *value, char *store, int scap, char *def, int dcap)
{
    int nrow, row = -1, val = -1;
    const HostShare *t = hostshare_table(&nrow);
    for (int r = 0; r < nrow && r < CM_SHARE && row < 0; r++) {
        row = !strcasecmp(t[r].key, key) ? r : -1;
    }
    for (int v = 0; row >= 0 && v < t[row].nv && v < 8 && val < 0; v++) {
        val = !strcasecmp(t[row].v[v].core, value) ? v : -1;
    }
    bool keyed = false;
    CtEntry *e = row >= 0 && val >= 0 ? get(cor_path, &keyed) : 0;
    if (!keyed || (e && !e->shared)) {               // a setting the host does not share, or a reader that does not give them: the .cor answers
        reads_++;
        return in_.core_setting(cor_path, key, value, store, scap, def, dcap);
    }
    store[0] = def[0] = 0;
    if (!e || !((e->share[row].vals >> val) & 1)) {
        return false;
    }
    snprintf(store, scap, "%s", e->store);
    snprintf(def, dcap, "%s", e->share[row].def);
    return true;
}

bool CoreTable::core_read(const char *cor_path, CmCoreRead *out)
{
    bool keyed;
    CtEntry *e = get(cor_path, &keyed);
    if (!keyed) {
        reads_++;
        return in_.core_read(cor_path, out);
    }
    if (!e) {
        return false;
    }
    out->size = e->size;
    out->mtime = e->mtime;
    out->named = e->named;
    snprintf(out->name, sizeof(out->name), "%s", e->name);
    out->roms = e->roms;
    out->rows.n = 0;
    if (e->roms) {
        unpack(e->rows, e->rows_len, &out->rows);
    }
    out->shared = e->shared;
    snprintf(out->store, sizeof(out->store), "%s", e->store);
    memcpy(out->share, e->share, sizeof(out->share));
    return true;
}

void CoreTable::touched(const char *path)
{
    char m[12], f[56];
    if (key_of(path, m, sizeof(m), f, sizeof(f))) {
        CtEntry *e = find(m, f);
        if (!e) {
            return;                                   // not read yet: the first part that asks for it reads it
        }
        drop(*e);
        bool keyed;
        get(path, &keyed);                            // the entry again, at once; a .cor that is gone stays out
        return;
    }
    char pre[CM_PATH];                                // a folder (or a file that is no .cor of a cores/ folder): every entry below it goes
    snprintf(pre, sizeof(pre), "%s", path);
    size_t pl = strlen(pre);
    while (pl > 1 && pre[pl - 1] == '/') {
        pre[--pl] = 0;
    }
    for (int i = 0; i < CM_CORES; i++) {
        if (!e_[i].used) {
            continue;
        }
        char p[CM_PATH];
        snprintf(p, sizeof(p), "/%s/cores/%s", e_[i].medium, e_[i].file);
        if (!strncasecmp(p, pre, pl) && (p[pl] == '/' || p[pl] == 0 || pl == 1)) {
            drop(e_[i]);
        }
    }
}

CmFs *host_cores(void)
{
    static CoreTable t(*hostfs_cm());
    return &t;
}
