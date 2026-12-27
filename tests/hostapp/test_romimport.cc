// T373 (#516): the ROM files of a folder go to the cores that need them (host/app/lib/romimport.cc), over a RAM disk with made-up bytes: which core gets what, what is still
// missing, a Kickstart by size and version, a name two machines use, nothing overwritten, the originals stay.
#include "romimport.h"
#include "hostfs.h"
#include "setloc.h"
#include <algorithm>
#include <map>
#include <set>
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
typedef std::vector<uint8_t> Bytes;

struct Ram : FoFs, CmFs {
    std::map<std::string, Bytes> files;
    std::set<std::string> dirs;
    std::map<std::string, std::vector<CmReq> > needs;
    struct H { std::string path; size_t pos; };
    void folder(const std::string &p) { for (size_t s = p.find('/', 1); ; s = p.find('/', s + 1)) { dirs.insert(p.substr(0, s)); if (s == std::string::npos) break; } }
    void put(const std::string &p, size_t n, int seed, int ver = 0, int rev = 0)
    {
        Bytes b(n, (uint8_t)seed);
        if (ver) { b[0] = 0x11; b[1] = n == 262144 ? 0x11 : 0x14; b[12] = 0; b[13] = (uint8_t)ver; b[14] = 0; b[15] = (uint8_t)rev; }
        files[p] = b;
        folder(p.substr(0, p.rfind('/')));
    }
    std::string silent;                    // a stat of this path fails (a read error), and the listing of the folder above it breaks
    bool stat(const char *path, FoStat *st)
    {
        if (silent.size() && silent == path) return false;
        st->dir = dirs.count(path) != 0;
        st->size = files.count(path) ? files[path].size() : 0;
        return st->dir || files.count(path);
    }
    int dir_entries(const char *path) { if (silent.size() && silent.substr(0, silent.rfind('/')) == path) return -1; CmEntry e[200]; return list(path, e, 200); }
    bool free_bytes(const char *, uint64_t *b) { *b = 1ull << 30; return true; }
    bool same_volume(const char *, const char *) { return true; }
    void *open_read(const char *p) { return files.count(p) ? new H{ p, 0 } : 0; }
    void *open_write(const char *p) { files[p].clear(); return new H{ p, 0 }; }
    int read(void *hh, void *buf, uint32_t n)
    {
        H *h = (H *)hh;
        Bytes &b = files[h->path];
        const size_t k = std::min((size_t)n, b.size() - h->pos);
        memcpy(buf, b.data() + h->pos, k);
        h->pos += k;
        return (int)k;
    }
    bool write(void *hh, const void *buf, uint32_t n) { Bytes &b = files[((H *)hh)->path]; b.insert(b.end(), (const uint8_t *)buf, (const uint8_t *)buf + n); return true; }
    bool close(void *hh) { delete (H *)hh; return true; }
    bool remove(const char *p) { return files.erase(p) || dirs.erase(p); }
    bool rename(const char *a, const char *b) { if (!files.count(a) || files.count(b)) return false; files[b] = files[a]; files.erase(a); return true; }
    bool make_dir(const char *p) { dirs.insert(p); return true; }
    std::map<std::string, bool> entries(const char *dir)                              // name -> it is a folder
    {
        std::map<std::string, bool> m;
        const std::string pre = strcmp(dir, "/") ? std::string(dir) + "/" : "/";
        for (auto &d : dirs) if (!d.compare(0, pre.size(), pre) && d.size() > pre.size() && d.find('/', pre.size()) == std::string::npos) m[d.substr(pre.size())] = true;
        for (auto &f : files) if (!f.first.compare(0, pre.size(), pre) && f.first.find('/', pre.size()) == std::string::npos) m[f.first.substr(pre.size())] = false;
        return m;
    }
    int list(const char *dir, CmEntry *out, int max)
    {
        int n = 0;
        if (strcmp(dir, "/") && !dirs.count(dir)) return -1;
        for (auto &e : entries(dir)) {
            if (n >= max) break;
            memset(&out[n], 0, sizeof(out[n]));
            snprintf(out[n].name, sizeof(out[n].name), "%s", e.first.c_str());
            out[n].dir = e.second;
            out[n].size = e.second ? 0 : files[std::string(dir) + "/" + e.first].size();
            n++;
        }
        return n;
    }
    bool core_name(const char *p, char *name, int n) { snprintf(name, n, "%s", p); return true; }
    bool core_roms(const char *p, CmRows *o)
    {
        if (!needs.count(p)) return false;
        o->n = 0;
        for (auto &r : needs[p]) o->req[o->n++] = r;
        return true;
    }
};
static Ram *g_ram;
static int page(const char *path, const char *after, bool after_dir, HostPageEntry *out, int n, int *total)      // hostfs_page: folders first, then by name
{
    std::vector<std::pair<bool, std::string> > v;
    if (!g_ram->dirs.count(path)) return -1;
    for (auto &e : g_ram->entries(path)) v.push_back({ !e.second, e.first });
    std::sort(v.begin(), v.end());
    *total = (int)v.size();
    int k = 0;
    for (auto &e : v) {
        if ((after[0] && !(std::make_pair(!after_dir, std::string(after)) < e)) || k >= n) continue;
        snprintf(out[k].name, sizeof(out[k].name), "%s", e.second.c_str());
        out[k].dir = !e.first;
        out[k++].size = e.first ? g_ram->files[std::string(path) + "/" + e.second].size() : 0;
    }
    return k;
}
static uint8_t buf[4096];
static RiPlan *plan_of(Ram &r, const char *root)
{
    g_ram = &r;
    RiPlan *p = new RiPlan;
    CHECK(ri_cores(r, p, 0, 0) && ri_walk(page, r, root, p, 0, 0) && ri_sort(r, r, p, 0, 0));
    return p;
}
static bool gets(const RiPlan *p, const char *label, const char *as, const char *from)
{
    for (int i = 0; i < p->ncopies; i++) {
        const RiCopy &c = p->copy[i];
        if (!strcmp(p->core[c.core].label, label) && !strcmp(c.as, as) && !strcmp(p->file[c.file].path, from)) return true;
    }
    return false;
}
static const RiCore *core(const RiPlan *p, const char *label)
{
    for (int i = 0; i < p->ncores; i++) if (!strcmp(p->core[i].label, label)) return &p->core[i];
    return 0;
}

int main()
{
    const CmReq basic = { "", "", "BASIC", "basic|basic-a.bin", { 8192 }, 1, 0 }, kernal = { "", "", "KERNAL", "kernal|kernal-a.bin", { 8192 }, 1, 0 },
                chr = { "", "", "Character ROM", "chargen", { 4096 }, 1, 0 }, drive = { "", "", "1541 ROM", "dos1541", { 16384 }, 3, 0 },
                kick13 = { "", "", "Kickstart", ".rom", { 262144, 524288 }, 1 | 4 | 34 << 4, 0 };
    Ram r;
    r.folder("/SD/cores");
    r.put("/SD/cores/vic20.cor", 10, 1);
    r.put("/SD/cores/c128.cor", 10, 1);
    r.put("/SD/cores/amiga.cor", 10, 1);
    r.put("/SD/cores/odd.cor", 10, 1);
    r.needs["/SD/cores/vic20.cor"] = { basic, kernal, drive };
    r.needs["/SD/cores/c128.cor"] = { kernal, chr, drive };
    r.needs["/SD/cores/amiga.cor"] = { kick13 };
    r.put("/SD/cores/vic20/roms/basic-a.bin", 8192, 77);                              // there already
    r.put("/USB1/roms/VIC-20/kernal", 8192, 2);
    r.put("/USB1/roms/c128/kernal", 8192, 3);
    r.put("/USB1/roms/basic", 8192, 4);
    r.put("/USB1/roms/drives/deep/dos1541", 16384, 5);
    r.put("/USB1/roms/chargen", 4095, 6);                                             // the size is wrong
    r.put("/USB1/roms/kick31.rom", 524288, 7, 40, 68);
    r.put("/USB1/roms/kick13.rom", 262144, 8, 34, 5);
    r.put("/USB1/roms/zz-copy-of-13.rom", 262144, 8, 34, 5);                          // the same bytes twice
    r.put("/USB1/roms/not-a-kick.rom", 262144, 9);                                    // the size only
    r.put("/USB1/roms/A very long name of a file with everything in it (1993)(A1200)[!].rom", 524288, 10, 40, 70);
    const std::map<std::string, Bytes> before = r.files;
    RiPlan *p = plan_of(r, "/USB1/roms/");
    CHECK(p->ncores == 4 && !p->full && !p->unread);
    CHECK(gets(p, "SD vic20", "kernal", "/USB1/roms/VIC-20/kernal") && gets(p, "SD c128", "kernal", "/USB1/roms/c128/kernal"));       // one name, two machines
    CHECK(gets(p, "SD vic20", "dos1541", "/USB1/roms/drives/deep/dos1541") && gets(p, "SD c128", "dos1541", "/USB1/roms/drives/deep/dos1541"));   // a ROM both need
    CHECK(core(p, "SD vic20")->ncopy == 2 && core(p, "SD vic20")->after == 3);                                                   // BASIC is there under its other name: it stays
    CHECK(core(p, "SD c128")->after == 2 && strstr(core(p, "SD c128")->missing, "Character ROM\t1\tchargen"));
    const RiCore *am = core(p, "SD amiga");
    CHECK(am->ncopy == 3 && am->after == 1 && gets(p, "SD amiga", "kick13.rom", "/USB1/roms/kick13.rom") && gets(p, "SD amiga", "kick31.rom", "/USB1/roms/kick31.rom"));
    CHECK(gets(p, "SD amiga", "kick40-70.rom", "/USB1/roms/A very long name of a file with everything in it (1993)(A1200)[!].rom"));
    CHECK(!gets(p, "SD amiga", "not-a-kick.rom", "/USB1/roms/not-a-kick.rom"));
    CHECK(!core(p, "SD odd")->known);
    for (int i = 0; i < p->ncopies; i++) CHECK(ri_copy(r, p, i, buf, sizeof(buf), 0, 0) && !p->copy[i].why);
    CHECK(r.files["/SD/cores/amiga/roms/kick13.rom"] == before.at("/USB1/roms/kick13.rom") && r.files["/SD/cores/c128/roms/kernal"][0] == 3);
    for (auto &f : before) CHECK(r.files.count(f.first) && r.files[f.first] == f.second);                                      // originals and what was there: untouched
    delete p;
    p = plan_of(r, "/USB1/roms");                                                    // once more: nothing left to do
    CHECK(p->ncopies == 0);
    delete p;

    Ram q;                                                                            // one name with different contents and no folder that says whose it is: not taken, and said
    q.put("/SD/cores/pet.cor", 10, 1);
    q.needs["/SD/cores/pet.cor"] = { kernal };
    q.put("/SD/in/a/kernal", 8192, 1);
    q.put("/SD/in/b/kernal", 8192, 2);
    p = plan_of(q, "/SD/in");
    CHECK(p->ncopies == 0 && !strcmp(core(p, "SD pet")->unsure, "kernal"));
    delete p;
    q.put("/SD/cores/pet/roms/kernal", 100, 9);                                       // a file of the wrong size under that name is not overwritten
    p = plan_of(q, "/SD/in/a");
    CHECK(p->ncopies == 0 && core(p, "SD pet")->after == 0);
    delete p;
    for (int i = 0; i < 70; i++) q.put("/SD/many/f" + std::to_string(i), 5, i);        // more files than one page of the walk
    q.put("/SD/many/zz/kernal-a.bin", 8192, 3);
    p = plan_of(q, "/SD/many");
    CHECK(p->seen == 71 && p->ncopies == 1);
    delete p;
    // the folder of the page's dropped files: only one this host made is used or emptied (T373 D4)
    setloc_volumes_fn() = [](SetVolume *v, int max) { memset(v, 0, sizeof(*v)); snprintf(v->name, sizeof(v->name), "%s", "SD/Part2"); return max > 0 ? 1 : 0; };
    const std::string dd = "/SD/Part2/trx64-rom-drop", mark = dd + "/trx64-rom-drop.id";
    Ram w;
    char dir[CM_PATH];
    const char *why = "";
    w.folder("/SD/Part2");
    CHECK(hc_roms_drop_root("/SD/Part2") && hc_roms_drop_root("/sd/part2") && !hc_roms_drop_root("/SD") && !hc_roms_drop_root("/SD/Part2/x") && !hc_roms_drop_root("/Flash") && !hc_roms_drop_root("") && !hc_roms_drop_root("SD/Part2"));
    CHECK(!hc_roms_drop_open(w, w, "/SD/Part2/x", dir, sizeof(dir), &why) && !w.files.size());
    w.folder(dd);                                                                     // a cut before the mark: an empty folder is taken
    CHECK(hc_roms_drop_open(w, w, "/SD/Part2", dir, sizeof(dir), &why) && dd == dir && w.files.count(mark) && w.files.size() == 1);
    for (int i = 0; i < 200; i++) w.put(dd + "/f" + std::to_string(i), 5, i);
    CHECK(hc_roms_drop_open(w, w, "/SD/Part2", dir, sizeof(dir), &why) && w.files.size() == 1 && w.files.count(mark));                                  // ours: emptied
    w.put(dd + "/kernal", 5, 1);
    hc_roms_drop_clear(w, w, dir, true);
    CHECK(!w.files.size() && !w.dirs.count(dd) && w.dirs.count("/SD/Part2"));                                                                           // and gone at the end
    w.put(dd + "/my.rom", 5, 1);                                                      // a person's folder of that name: refused, nothing written, nothing deleted
    CHECK(!hc_roms_drop_open(w, w, "/SD/Part2", dir, sizeof(dir), &why) && strstr(why, "did not make") && w.files.size() == 1 && !hc_roms_drop_ours(w, dir));
    hc_roms_drop_clear(w, w, dir, true);
    CHECK(w.files.count(dd + "/my.rom"));
    w.put(mark, 5, 1);                                                                // ... also with a file of the mark's name and another content
    hc_roms_drop_clear(w, w, dir, true);
    CHECK(!hc_roms_drop_open(w, w, "/SD/Part2", dir, sizeof(dir), &why) && w.files.size() == 2);
    w.files.erase(mark);
    w.silent = dd;                                                                    // ... and when the medium does not say that it is there
    CHECK(!hc_roms_drop_open(w, w, "/SD/Part2", dir, sizeof(dir), &why) && w.files.size() == 1);

    printf("test_romimport: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
