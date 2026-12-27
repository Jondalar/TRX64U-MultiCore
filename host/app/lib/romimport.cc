// The import of ROM files (romimport.h).
#include "romimport.h"
#include "hostfs.h"
#include "sha256.h"
#include <ctype.h>
#include <new>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

RiPlan::~RiPlan()
{
    for (int i = 0; i < ncores; i++) {
        if (core[i].rows) {
            core[i].rows->~CmRows();
            free(core[i].rows);
        }
    }
}

static const char *base_name(const char *p)
{
    const char *s = strrchr(p, '/');
    return s ? s + 1 : p;
}

bool ri_cores(CmFs &list, RiPlan *p, RiTick tick, void *ctx)
{
    static CmRomList rl;
    if (!cm_rom_list(list, &rl)) {
        return false;
    }
    for (int i = 0; i < rl.n && p->ncores < CM_CORES; i++) {
        const CmRomCore &c = rl.core[i];
        RiCore &o = p->core[p->ncores];
        char cores[CM_PATH], cor[CM_PATH], base[56];
        memset(&o, 0, sizeof(o));
        void *m = malloc(sizeof(CmRows));                         // malloc: the board's operator new stops the machine when the heap is empty
        if (!m) {
            return false;
        }
        o.rows = new (m) CmRows;
        p->ncores++;
        snprintf(base, sizeof(base), "%s", c.file);
        base[strlen(base) - 4] = 0;                               // ".cor" (cm_rom_list lists nothing else)
        cm_cores_path(c.medium, c.pre, cores, sizeof(cores));
        snprintf(cor, sizeof(cor), "%s/%s", cores, c.file);
        snprintf(o.dir, sizeof(o.dir), "%s/%s", cores, base);
        snprintf(o.label, sizeof(o.label), "%s %s", c.medium, base);
        o.known = cm_rows_of_core(list, cor, o.rows);
        if (tick && tick(ctx, "Reading cores", p->nfiles)) {
            return false;
        }
    }
    return true;
}

// The version a Kickstart image names in its first 16 bytes (app/loaders/kickstart.h: 1111 or 1114, the version at 12, the revision at 14; 30..60 are versions)
static bool kick_version(FoFs &fs, const char *path, uint16_t *ver, uint16_t *rev)
{
    uint8_t h[16];
    void *f = fs.open_read(path);
    if (!f) {
        return false;
    }
    const int n = fs.read(f, h, sizeof(h));
    fs.close(f);
    if (n != 16 || h[0] != 0x11 || (h[1] != 0x11 && h[1] != 0x14)) {
        return false;
    }
    *ver = (uint16_t)(h[12] << 8 | h[13]);
    *rev = (uint16_t)(h[14] << 8 | h[15]);
    return *ver >= 30 && *ver <= 60;
}

static bool sha_of(FoFs &fs, const char *path, uint8_t out[32])
{
    uint8_t b[512];
    sha256_t h;
    int n;
    void *f = fs.open_read(path);
    if (!f) {
        return false;
    }
    sha256_init(&h);
    while ((n = fs.read(f, b, sizeof(b))) > 0) {
        sha256_update(&h, b, (uint32_t)n);
    }
    fs.close(f);
    sha256_final(&h, out);
    return n == 0;
}

static bool sha_file(FoFs &fs, RiFile &f)
{
    f.hashed = f.hashed || sha_of(fs, f.path, f.sha);
    return f.hashed;
}

static void take_file(FoFs &fs, RiPlan *p, const char *dir, const HostPageEntry &e)
{
    bool plain = false, set = false, versioned = false;
    for (int c = 0; c < p->ncores; c++) {
        const CmRows &r = *p->core[c].rows;
        for (int i = 0; i < r.n; i++) {
            if (cm_row_takes(r.req[i], e.name, e.size) >= 0) {
                plain = plain || !(r.req[i].flags & 4);
                set = set || ((r.req[i].flags & 4) && !(r.req[i].flags >> 4));
                versioned = versioned || ((r.req[i].flags & 4) && (r.req[i].flags >> 4));
            }
        }
    }
    if (!plain && !set && !versioned) {
        return;
    }
    RiFile f;
    memset(&f, 0, sizeof(f));
    const size_t dl = strlen(dir);
    if (dl + 1 + strlen(e.name) >= sizeof(f.path)) {
        p->unread = true;
        return;
    }
    snprintf(f.path, sizeof(f.path), "%s/%s", dir, e.name);
    f.name_at = (uint8_t)(dl + 1);
    f.size = (uint32_t)e.size;
    f.head = versioned && kick_version(fs, f.path, &f.ver, &f.rev);
    if (!plain && !set && !f.head) {
        return;                                                   // the size of a Kickstart, and no Kickstart
    }
    if (p->nfiles >= RI_FILES) {
        p->full = true;
        return;
    }
    p->file[p->nfiles++] = f;
}

static bool walk(RiPage page, FoFs &fs, const char *dir, int depth, RiPlan *p, RiTick tick, void *ctx)
{
    const int N = 32;
    HostPageEntry *e = (HostPageEntry *)malloc(N * sizeof(HostPageEntry));
    char after[256] = "";
    bool after_dir = false, go = true;
    if (!e) {
        p->unread = true;
        return true;
    }
    for (int seen = 0, total = 1; go && seen < total;) {
        bool cut = false;
        const int n = hostpage_part(page(dir, after, after_dir, e, N, &total), &cut);
        if (cut) {                                          // what was read of it is looked at, and the list says that it was not all
            p->unread = true;
        }
        if (n <= 0) {
            break;
        }
        seen += n;
        if (tick && tick(ctx, dir, p->nfiles)) {
            go = false;
        }
        for (int i = 0; go && i < n; i++) {
            if (!e[i].dir) {
                p->seen++;
                take_file(fs, p, dir, e[i]);
            } else if (e[i].name[0] != '.' && strcasecmp(e[i].name, "System Volume Information")) {
                char sub[CM_PATH];
                if (depth >= RI_DEPTH || strlen(dir) + 1 + strlen(e[i].name) >= sizeof(sub)) {
                    p->unread = true;
                    continue;
                }
                snprintf(sub, sizeof(sub), "%s/%s", dir, e[i].name);
                go = walk(page, fs, sub, depth + 1, p, tick, ctx);
            }
        }
        snprintf(after, sizeof(after), "%s", e[n - 1].name);
        after_dir = e[n - 1].dir;
    }
    free(e);
    return go;
}

bool ri_walk(RiPage page, FoFs &fs, const char *root, RiPlan *p, RiTick tick, void *ctx)
{
    snprintf(p->root, sizeof(p->root), "%s", root);
    size_t l = strlen(p->root);
    while (l > 1 && p->root[l - 1] == '/') {
        p->root[--l] = 0;
    }
    return walk(page, fs, p->root, 0, p, tick, ctx);
}

// "VIC-20" and "vic20" are one word: letters and digits only, case ignored
static bool same_word(const char *a, int an, const char *b)
{
    int i = 0;
    for (;;) {
        while (i < an && !isalnum((unsigned char)a[i])) {
            i++;
        }
        while (*b && !isalnum((unsigned char)*b)) {
            b++;
        }
        if (i >= an || !*b) {
            return i >= an && !*b;
        }
        if (tolower((unsigned char)a[i++]) != tolower((unsigned char)*b++)) {
            return false;
        }
    }
}

// The file lies in a folder named as the core (VIC20/kernal, C128/kernal: two machines use one file name)
static bool own_folder(const RiFile &f, const char *core)
{
    for (const char *s = f.path; *s == '/'; ) {
        const char *e = strchr(s + 1, '/');
        if (!e) {
            break;
        }
        if (same_word(s + 1, (int)(e - s - 1), core)) {
            return true;
        }
        s = e;
    }
    return false;
}

static bool in_list(const CmEntry *e, int n, const char *name)
{
    for (int i = 0; i < n; i++) {
        if (!strcasecmp(e[i].name, name)) {
            return true;
        }
    }
    return false;
}

struct Sort {
    CmEntry e[CM_SUB + 48];
    int n;
};

static void plan_copy(RiPlan *p, int core, int file, const char *as, Sort &s)
{
    if (p->ncopies >= RI_COPIES || s.n >= (int)(sizeof(s.e) / sizeof(s.e[0]))) {
        p->full = true;
        return;
    }
    RiCopy &c = p->copy[p->ncopies++];
    memset(&c, 0, sizeof(c));
    c.file = (short)file;
    c.core = (short)core;
    snprintf(c.as, sizeof(c.as), "%s", as);
    memset(&s.e[s.n], 0, sizeof(s.e[0]));
    snprintf(s.e[s.n].name, sizeof(s.e[0].name), "%s", as);
    s.e[s.n++].size = p->file[file].size;
    p->core[core].ncopy++;
}

// A row with names: the first accepted name the folder holds. Several files of that name with different bytes: the one in a folder named as the core; else none is taken and it is said.
static void sort_named(FoFs &fs, RiPlan *p, int core, const CmReq &r, Sort &s)
{
    int best = -1, rank = 1 << 20;
    const char *cn = base_name(p->core[core].dir);
    for (int i = 0; i < p->nfiles; i++) {
        const int k = cm_row_takes(r, p->file[i].name(), p->file[i].size);
        const int rk = k < 0 ? 1 << 20 : k + (own_folder(p->file[i], cn) ? 0 : 1000);
        if (rk < rank) {
            rank = rk;
            best = i;
        }
    }
    if (best < 0) {
        return;
    }
    for (int i = best + 1; i < p->nfiles; i++) {
        RiFile &a = p->file[best], &b = p->file[i];
        const int k = cm_row_takes(r, b.name(), b.size);
        if (k >= 0 && k + (own_folder(b, cn) ? 0 : 1000) == rank && (!sha_file(fs, a) || !sha_file(fs, b) || memcmp(a.sha, b.sha, 32))) {
            snprintf(p->core[core].unsure, sizeof(p->core[core].unsure), "%s", a.name());
            return;
        }
    }
    if (in_list(s.e, s.n, p->file[best].name())) {
        return;                                                   // a file of that name with a wrong size is there: it is never overwritten, the row stays missing
    }
    plan_copy(p, core, best, p->file[best].name(), s);
}

// A set (the Kickstarts): every file the core can take, the version its Auto wants first, at most as many as it reads; the same bytes once.
static void sort_set(FoFs &fs, RiPlan *p, int core, const CmReq &r, Sort &s)
{
    const int want = r.flags >> 4;
    int have = 0;
    const int there = s.n;
    for (int i = 0; i < there; i++) {
        have += cm_row_takes(r, s.e[i].name, s.e[i].size) >= 0;
    }
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < p->nfiles && have < RI_SET_MAX; i++) {
            RiFile &f = p->file[i];
            if (cm_row_takes(r, f.name(), f.size) < 0 || (want && !f.head) || (want ? (f.ver == want) != (pass == 0) : pass > 0)) {
                continue;
            }
            bool dup = !sha_file(fs, f);
            for (int k = 0; k < p->ncopies && !dup; k++) {
                dup = p->copy[k].core == core && p->file[p->copy[k].file].hashed && !memcmp(p->file[p->copy[k].file].sha, f.sha, 32);
            }
            for (int k = 0; k < there && !dup; k++) {
                char q[CM_PATH + 70];
                uint8_t sh[32];
                snprintf(q, sizeof(q), "%s/roms/%s", p->core[core].dir, s.e[k].name);
                dup = s.e[k].size == f.size && !strcmp(q, f.path);
                dup = dup || (s.e[k].size == f.size && sha_of(fs, q, sh) && !memcmp(sh, f.sha, 32));
            }
            if (dup) {
                continue;
            }
            char as[48];
            if (strlen(f.name()) < 40 && !in_list(s.e, s.n, f.name())) {
                snprintf(as, sizeof(as), "%s", f.name());
            } else {                                              // a long name, or one that is taken: named by its version
                int k = 0;
                do {
                    if (k) {
                        snprintf(as, sizeof(as), "kick%u-%u-%d%s", f.ver, f.rev, k + 1, r.names);
                    } else {
                        snprintf(as, sizeof(as), "kick%u-%u%s", f.ver, f.rev, r.names);
                    }
                } while (in_list(s.e, s.n, as) && ++k < 20);
            }
            plan_copy(p, core, i, as, s);
            have++;
        }
    }
}

bool ri_sort(CmFs &list, FoFs &fs, RiPlan *p, RiTick tick, void *ctx)
{
    static Sort s;
    for (int c = 0; c < p->ncores; c++) {
        RiCore &o = p->core[c];
        char dir[CM_PATH + 8];
        if (tick && tick(ctx, o.label, p->nfiles)) {
            return false;
        }
        if (!o.known) {
            continue;
        }
        snprintf(dir, sizeof(dir), "%s/roms", o.dir);
        s.n = list.dir_exists(dir) ? list.list(dir, s.e, CM_SUB) : 0;
        s.n = s.n < 0 ? 0 : s.n;
        cm_rom_status_rows(*o.rows, s.e, s.n, &o.need, &o.have, o.missing, sizeof(o.missing));
        for (int i = 0; i < o.rows->n; i++) {
            const CmReq &r = o.rows->req[i];
            if (r.flags & 4) {
                sort_set(fs, p, c, r, s);
            } else if (!cm_row_present(r, s.e, s.n) && !((r.flags & 8) && (r.flags >> 4) <= o.rows->n && cm_row_present(o.rows->req[(r.flags >> 4) - 1], s.e, s.n)) &&
                       !cm_row_parts_present(*o.rows, i + 1, s.e, s.n)) {
                sort_named(fs, p, c, r, s);
            }
        }
        int need;
        cm_rom_missing_rows(*o.rows, s.e, s.n, &need, &o.after, o.missing, sizeof(o.missing));
    }
    return true;
}

bool ri_copy(FoFs &fs, RiPlan *p, int i, uint8_t *buf, uint32_t cap, FoProgress cb, void *ctx)
{
    RiCopy &c = p->copy[i];
    const RiFile &f = p->file[c.file];
    char dir[CM_PATH + 8];
    FoStat st;
    FoPlan pl;
    c.done = true;
    snprintf(dir, sizeof(dir), "%s", p->core[c.core].dir);
    if (!fs.stat(dir, &st) && !fs.make_dir(dir)) {
        c.why = "the folder of the core could not be made";
        return true;
    }
    snprintf(dir, sizeof(dir), "%s/roms", p->core[c.core].dir);
    if (!fs.stat(dir, &st) && !fs.make_dir(dir)) {
        c.why = "the roms folder could not be made";
        return true;
    }
    FoResult r = fo_plan(fs, f.path, dir, false, &pl);
    if (r == FO_EXISTS || r == FO_OK) {                           // FO_EXISTS: a file of the source's name; the copy may have another one
        if (strlen(dir) + 1 + strlen(c.as) >= sizeof(pl.dst)) {
            c.why = "the path is too long";
            return true;
        }
        snprintf(pl.dst, sizeof(pl.dst), "%s/%s", dir, c.as);
        pl.exists = false;
        r = fs.stat(pl.dst, &st) ? FO_EXISTS : fo_copy(fs, pl, false, buf, cap, cb, ctx);
    }
    c.why = r == FO_OK ? 0 : r == FO_EXISTS ? "a file of that name is there and stays" : fo_text(r);
    return r != FO_CANCELLED;
}
