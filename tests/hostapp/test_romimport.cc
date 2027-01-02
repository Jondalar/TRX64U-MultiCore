// T373 (#516): the ROM files of a folder go to the cores that need them (host/app/lib/romimport.cc), over a RAM disk with made-up bytes: which core gets what, what is still
// missing, a Kickstart by size and version, a name two machines use, nothing overwritten, the originals stay.
#include "romimport.h"
#include "hostfs.h"
#include "romsums.h"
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
    std::map<std::string, std::vector<RomSum> > sums;                                 // T378: record 11 of a .cor
    std::set<std::string> opened;                                                     // what was read
    struct H { std::string path; size_t pos; };
    std::map<std::string, uint32_t> dates;                                            // T419: a file's directory date, 0 without one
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
    void *open_read(const char *p) { opened.insert(p); return files.count(p) ? new H{ p, 0 } : 0; }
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
    bool nowrite = false;                                                             // a write fails (a full card)
    int bad_byte = -1;                                                                // T414: a write of a file that starts with this byte fails
    bool write(void *hh, const void *buf, uint32_t n) { if (nowrite || (n && *(const uint8_t *)buf == bad_byte)) return false; Bytes &b = files[((H *)hh)->path]; b.insert(b.end(), (const uint8_t *)buf, (const uint8_t *)buf + n); return true; }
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
            const std::string p = (strcmp(dir, "/") ? std::string(dir) : "") + "/" + e.first;
            out[n].mtime = dates.count(p) ? dates[p] : 0;
            n++;
        }
        return n;
    }
    std::map<std::string, std::string> names, folders;                                // the core's name (else its path) and the record's folder
    bool core_name(const char *p, char *name, int n) { snprintf(name, n, "%s", names.count(p) ? names[p].c_str() : p); return true; }
    std::map<std::string, bool> own_boards;                     // the record's flag board_caps
    bool core_folder(const char *p, char *out, int n, bool *own) { if (!folders.count(p)) return false; snprintf(out, n, "%s", folders[p].c_str()); *own = own_boards.count(p); return true; }
    bool core_roms(const char *p, CmRows *o)
    {
        if (!needs.count(p)) return false;
        o->n = 0;
        for (auto &r : needs[p]) o->req[o->n++] = r;
        return true;
    }
    int core_sums(const char *p, RomSum *out, int max)
    {
        const std::vector<RomSum> &v = sums[p];
        std::copy(v.begin(), v.end(), out);
        return (int)v.size() <= max ? (int)v.size() : 0;
    }
    void list_dump(const std::string &cor, int rom, const std::string &file, const char *label)      // the file's own SHA-1 goes into the core's list
    {
        RomSum d;
        Sha1 h;
        memset(&d, 0, sizeof(d));
        sha1_begin(&h);
        sha1_add(&h, files[file].data(), (uint32_t)files[file].size());
        sha1_end(&h, d.sha1);
        d.rom = (uint8_t)rom;
        snprintf(d.label, sizeof(d.label), "%s", label);
        sums[cor].push_back(d);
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
        out[k].mtime = g_ram->dates.count(std::string(path) + "/" + e.second) ? g_ram->dates[std::string(path) + "/" + e.second] : 0;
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

// T414: the search before a start
struct Screen {
    std::vector<std::string> lines, log;
    int stop_after = -1;                                                              // the person stops at this look at the keys
    int looks = 0;
};
static bool scr_say(void *c, const char *l) { Screen &s = *(Screen *)c; if (s.lines.empty() || s.lines.back() != l) s.lines.push_back(l); return s.stop_after >= 0 && s.looks++ >= s.stop_after; }
static void scr_wait(void *, int) {}
static void scr_log(void *c, const char *l) { ((Screen *)c)->log.push_back(l); }
static uint32_t scr_now(void *) { return 0; }
static bool there(const char *p) { return g_ram->dirs.count(p) != 0; }
static int start_of(Ram &r, const char *set, Screen &s, const char **why)
{
    g_ram = &r;
    r.opened.clear();
    const RiStartIo io = { &s, scr_say, scr_wait, scr_log, scr_now };
    return ri_start(r, r, page, there, "/SD/cores/c64.cor", set, io, why);
}
static bool said(const Screen &s, const char *what)
{
    for (auto &l : s.lines) if (l.find(what) != std::string::npos) return true;
    return false;
}
static bool read_below(const Ram &r, const char *pre)
{
    for (auto &p : r.opened) if (!p.compare(0, strlen(pre), pre)) return true;
    return false;
}
static void t414(void)
{
    const CmReq kernal = { "", "", "KERNAL", "kernal|kernal.bin", { 8192 }, 1, 0 }, jiffy = { "", "", "JiffyDOS", "jiffy.bin", { 8192 }, 0, 0 },
                kick = { "", "", "Kickstart", ".rom", { 262144, 524288 }, 1 | 4 | 40 << 4, 0 };
    const std::string cor = "/SD/cores/c64.cor", own = "/SD/cores/c64/roms/kernal.bin", lib = "/Usb0/lib";
    const char *why = 0;
    auto make = [&](Ram &r) {
        r.folder("/SD/cores");
        r.put(cor, 10, 1);
        r.needs[cor] = { kernal, jiffy };
        r.put(lib + "/a/kernal.bin", 8192, 2);
        r.put(lib + "/b/kernal.bin", 8192, 3);
        r.list_dump(cor, 0, lib + "/b/kernal.bin", "901227-03");
        r.put(lib + "/jiffy.bin", 8192, 4);
    };
    {                                                                                 // S4: no folder set: nothing is read, nothing said
        Ram r; make(r); Screen s;
        CHECK(start_of(r, "", s, &why) == RI_GO && r.opened.empty() && s.lines.empty() && !r.files.count(own));
    }
    {                                                                                 // S2, S5: the ROM comes from the set folder or below it, the listed dump of two files of one name; the optional one with it
        Ram r; make(r); Screen s;
        CHECK(start_of(r, lib.c_str(), s, &why) == RI_GO && r.files[own] == r.files[lib + "/b/kernal.bin"] && r.files.count("/SD/cores/c64/roms/jiffy.bin"));
        CHECK(said(s, "Looking for ROMs in /Usb0/lib") && !said(s, "Not found"));
        Screen t;                                                                     // S3: the next start: the set folder is not touched, also with its stick away
        CHECK(start_of(r, lib.c_str(), t, &why) == RI_GO && t.lines.empty() && !read_below(r, "/Usb0"));
        CHECK(start_of(r, "/Usb1/gone", t, &why) == RI_GO && t.lines.empty());
    }
    {                                                                                 // S14: only an optional ROM is missing: no search
        Ram r; make(r); Screen s;
        r.put(own, 8192, 9);
        CHECK(start_of(r, lib.c_str(), s, &why) == RI_GO && s.lines.empty() && !read_below(r, "/Usb0"));
    }
    {                                                                                 // S6: the folder is away, or empty: the start goes on, the folder and the ROM are named
        Ram r; make(r); Screen s, t;
        CHECK(start_of(r, "/Usb1x/gone", s, &why) == RI_GO && said(s, "/Usb1x/gone is not there:\nkernal"));
        r.folder("/SD/empty");
        CHECK(start_of(r, "/SD/empty", t, &why) == RI_GO && said(t, "Not found in /SD/empty:\nkernal"));
    }
    {                                                                                 // S7: a write error: the start stops with the reason, no half file stays
        Ram r; make(r); Screen s;
        r.nowrite = true;
        why = 0;
        CHECK(start_of(r, lib.c_str(), s, &why) == RI_FAILED && why && strstr(why, "kernal.bin not copied"));
        for (auto &f : r.files) CHECK(f.first.compare(0, 14, "/SD/cores/c64/"));
    }
    {                                                                                 // S12: stopped at any look: no file stays half, the core starts nothing
        for (int k = 0; k < 40; k++) {
            Ram r; make(r); Screen s;
            s.stop_after = k;
            const int rc = start_of(r, lib.c_str(), s, &why);
            for (auto &f : r.files) {
                if (!f.first.compare(0, 14, "/SD/cores/c64/")) CHECK(f.second.size() == 8192 && f.first.find(".part") == std::string::npos);
            }
            if (rc == RI_GO) { CHECK(r.files.count(own)); break; }
            CHECK(rc == RI_STOPPED);
        }
    }
    {                                                                                 // S10: the Kickstart folder is empty, several versions: Auto gets the one the import chooses
        Ram r; Screen s;
        r.folder("/SD/cores");
        r.put(cor, 10, 1);
        r.needs[cor] = { kick };
        r.put(lib + "/k13.rom", 262144, 5, 34, 5);
        r.put(lib + "/k31.rom", 524288, 6, 40, 68);
        CHECK(start_of(r, lib.c_str(), s, &why) == RI_GO && r.files.count("/SD/cores/c64/roms/k31.rom"));
    }
    {                                                                                 // S8: the stick is in the other port
        setloc_volumes_fn() = [](SetVolume *v, int max) {
            memset(v, 0, sizeof(*v) * 2);
            snprintf(v[0].name, sizeof(v[0].name), "%s", "SD");
            snprintf(v[1].name, sizeof(v[1].name), "%s", "Usb0");
            return max > 1 ? 2 : 0;
        };
        Ram r; make(r); Screen s;
        char at[CM_PATH];
        g_ram = &r;
        CHECK(ri_folder("/Usb1/lib", there, at, sizeof(at)) && !strcmp(at, "/Usb0/lib"));
        CHECK(!ri_folder("/SD/lib", there, at, sizeof(at)) && !strcmp(at, "/SD/lib"));
        CHECK(start_of(r, "/Usb1/lib", s, &why) == RI_GO && r.files.count(own));
        setloc_volumes_fn() = 0;
    }
    setloc_volumes_fn() = [](SetVolume *v, int max) {                                // the board's volume names (without a source the roots are spelt in lower case)
        memset(v, 0, sizeof(*v) * 2);
        snprintf(v[0].name, sizeof(v[0].name), "%s", "SD");
        snprintf(v[1].name, sizeof(v[1].name), "%s", "Usb0");
        return max > 1 ? 2 : 0;
    };
    {                                                                                 // review 1a: what the core copies from its own old places is not looked for
        const char *places[] = { "/SD/roms/vic20/kernal.bin", "/SD/cores/roms/kernal.bin", "/flash/roms/vic20/kernal" };
        for (const char *pl : places) {
            Ram r; make(r); Screen s;
            r.folders[cor] = "vic20";
            r.put(pl, 8192, 7);
            CHECK(start_of(r, lib.c_str(), s, &why) == RI_GO && s.lines.empty() && !read_below(r, "/Usb0") && !r.files.count(own));
        }
    }
    {                                                                                 // review 1a: one lies in an old place, one does not: only the other comes from the set folder
        const CmReq basic = { "", "", "BASIC", "basic.bin", { 8192 }, 1, 0 };
        Ram r; make(r); Screen s;
        r.needs[cor] = { kernal, basic };
        r.folders[cor] = "vic20";
        r.put("/SD/roms/vic20/kernal.bin", 8192, 7);
        r.put(lib + "/basic.bin", 8192, 8);
        CHECK(start_of(r, lib.c_str(), s, &why) == RI_GO && r.files.count("/SD/cores/c64/roms/basic.bin") && !r.files.count(own) && !said(s, "Not found"));
    }
    {                                                                                 // review 1a: a core of another machine does not read /flash/roms itself: the search goes on
        Ram r; make(r); Screen s;
        r.folders[cor] = "vic20";
        r.put("/flash/roms/kernal.bin", 8192, 7);
        CHECK(start_of(r, lib.c_str(), s, &why) == RI_GO && r.files.count(own));
    }
    {                                                                                 // review 1a: trx64u.cor states its ROMs and is the firmware of a board of its own: it copies them from the flash itself, a VIC-20 ROM of the same name and size is not taken
        Ram r; make(r); Screen s;
        r.folders[cor] = "c64";
        r.own_boards[cor] = true;
        r.put("/flash/roms/kernal.bin", 8192, 7);
        r.put(lib + "/kernal.bin", 8192, 2);
        CHECK(start_of(r, lib.c_str(), s, &why) == RI_GO && s.lines.empty() && !read_below(r, "/Usb0") && !r.files.count(own));
    }
    {                                                                                 // review 1a: a core without a record (the compiled table: TRX64U) has them on the flash
        Ram r; Screen s;
        r.folder("/SD/cores");
        r.put(cor, 10, 1);
        r.names[cor] = "TRX64U";
        r.put("/flash/roms/kernal.bin", 8192, 7);
        r.put("/flash/roms/basic.bin", 8192, 7);
        r.put("/flash/roms/chars.bin", 4096, 7);
        r.put(lib + "/kernal.bin", 8192, 2);
        CHECK(start_of(r, lib.c_str(), s, &why) == RI_GO && s.lines.empty() && !read_below(r, "/Usb0") && !r.files.count(own));
    }
    setloc_volumes_fn() = 0;
    {                                                                                 // review 1b: dumps are listed: another file of the name and size is not taken; in a folder named as the core it is
        Ram r; make(r); Screen s, t;
        r.files.erase(lib + "/b/kernal.bin");
        CHECK(start_of(r, lib.c_str(), s, &why) == RI_GO && !r.files.count(own) && said(s, "Not found in /Usb0/lib:\nkernal"));
        r.put(lib + "/c64/kernal.bin", 8192, 6);
        CHECK(start_of(r, lib.c_str(), t, &why) == RI_GO && r.files[own] == r.files[lib + "/c64/kernal.bin"]);
    }
    {                                                                                 // review 2: a misnamed dump in the core's own folder is copied under the right name
        Ram r; make(r); Screen s;
        const std::string odd = "/SD/cores/c64/roms/odd.bin";
        r.put(odd, 8192, 5);
        r.sums[cor].clear();
        r.list_dump(cor, 0, odd, "901227-03");
        CHECK(start_of(r, "/SD/cores/c64", s, &why) == RI_GO && r.files.count("/SD/cores/c64/roms/kernal") && r.files["/SD/cores/c64/roms/kernal"] == r.files[odd]);
    }
    {                                                                                 // review 3: a copy that fails does not end the loop, and stops the start only when the core lacks a ROM
        Ram r; make(r); Screen s, t;
        r.bad_byte = 4;                                                               // the optional one
        why = 0;
        CHECK(start_of(r, lib.c_str(), s, &why) == RI_GO && r.files.count(own) && !why);
        Ram q; make(q);
        q.bad_byte = 3;                                                               // the required one: the next is still copied
        CHECK(start_of(q, lib.c_str(), t, &why) == RI_FAILED && why && strstr(why, "kernal.bin not copied") && q.files.count("/SD/cores/c64/roms/jiffy.bin") && !q.files.count(own));
    }
    {                                                                                 // review 4: a partition stays one; a drive alone has no second place
        setloc_volumes_fn() = [](SetVolume *v, int max) {
            memset(v, 0, sizeof(*v) * 2);
            snprintf(v[0].name, sizeof(v[0].name), "%s", "SD");
            snprintf(v[1].name, sizeof(v[1].name), "%s", "Usb1/Part2");
            return max > 1 ? 2 : 0;
        };
        Ram r; Screen s;
        char at[CM_PATH];
        g_ram = &r;
        r.folder("/Usb1/Part2/lib");
        r.folder("/Usb1/lib");
        CHECK(ri_folder("/Usb0/Part2/lib", there, at, sizeof(at)) && !strcmp(at, "/Usb1/Part2/lib"));
        CHECK(!ri_folder("/Usb0", there, at, sizeof(at)) && !strcmp(at, "/Usb0"));
        CHECK(!ri_folder("/Usb0/Part2", there, at, sizeof(at)));
        setloc_volumes_fn() = 0;
    }
    {                                                                                 // review 7: a cut list ends at a name
        char o[64];
        ri_cut_names("basic.bin, char.bin", o, sizeof(o), 55);
        CHECK(!strcmp(o, "basic.bin, char.bin"));
        ri_cut_names("basic-901226-01.bin, kernal-901227-03.bin, chargen-901225-01.bin", o, sizeof(o), 55);
        CHECK(!strcmp(o, "basic-901226-01.bin, kernal-901227-03.bin, ..."));
    }
    {
        char o[48];
        ri_short("/Usb0/a/very/long/path/to/the/folder/of/all/my/roms", o, sizeof(o), 26);
        CHECK(strlen(o) == 26 && strstr(o, "...") && !strncmp(o, "/Usb0/a/", 8));
    }
}

// T419: a second search opens no file it knows; a file dated 1980-01-01 is read every time
static void t419(void)
{
    const CmReq kernal = { "", "", "KERNAL", "kernal|kernal.bin", { 8192 }, 1, 0 };
    const std::string cor = "/SD/cores/c64.cor", a = "/SD/in/a/some", b = "/SD/in/b/other";
    rom_sums().clear();
    Ram r;
    r.put(cor, 10, 1);
    r.needs[cor] = { kernal };
    r.put(a, 8192, 1);
    r.put(b, 8192, 2);
    r.list_dump(cor, 0, a, "v1");
    r.dates[a] = (uint32_t)((47 << 9 | 1 << 5 | 2) << 16);                            // 2027-01-02
    r.dates[b] = 0x0021u << 16;                                                       // 1980-01-01
    for (int again = 0; again < 2; again++) {
        r.opened.clear();
        RiPlan *p = plan_of(r, "/SD/in");
        CHECK(p->ncopies == 1 && gets(p, "SD c64", "kernal", a.c_str()));
        CHECK((r.opened.count(a) != 0) == !again && r.opened.count(b) == 1);
        delete p;
    }
    // S5: the search before a start uses the same sums
    Screen s;
    const char *why = 0;
    r.folder("/SD/cores/c64/roms");
    r.bad_byte = 1;                                                                   // its copy fails: the core stays without, the sums are what is looked at
    CHECK(start_of(r, "/SD/in", s, &why) == RI_FAILED && r.opened.count(b) == 1);
    bool line = false;
    for (auto &l : s.log) line = line || l.find("[host] roms search: ") == 0;
    CHECK(line);
    rom_sums().clear();
}

int main()
{
    t419();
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

    // T378 (#517): the core lists the SHA-1 of the known dumps
    {
        uint8_t d[20];                                                                // FIPS 180-4: "abc", and 1000 bytes in uneven pieces against one piece
        static const uint8_t abc[20] = { 0xA9, 0x99, 0x3E, 0x36, 0x47, 0x06, 0x81, 0x6A, 0xBA, 0x3E, 0x25, 0x71, 0x78, 0x50, 0xC2, 0x6C, 0x9C, 0xD0, 0xD8, 0x9D };
        Sha1 h;
        sha1_begin(&h);
        sha1_add(&h, (const uint8_t *)"abc", 3);
        sha1_end(&h, d);
        CHECK(!memcmp(d, abc, 20));
        uint8_t t[1000], d2[20];
        for (int i = 0; i < 1000; i++) t[i] = (uint8_t)(i * 7);
        sha1_begin(&h);
        sha1_add(&h, t, 1000);
        sha1_end(&h, d);
        sha1_begin(&h);
        for (int i = 0, k = 1; i < 1000; i += k, k = k % 90 + 1) sha1_add(&h, t + i, (uint32_t)std::min(k, 1000 - i));
        sha1_end(&h, d2);
        CHECK(!memcmp(d, d2, 20));
    }
    const std::string vc = "/SD/cores/vic20.cor", am2 = "/SD/cores/amiga.cor", in = "/USB1/in";
    const CmReq kern2 = { "", "", "KERNAL", "kernal|kernal.901486-07.bin|kernal.901486-06.bin", { 8192 }, 1, 0 };
    Ram t;                                                                            // S1: a listed dump under any name goes to the row it is for, under an accepted name that says its version
    t.put(vc, 10, 1);
    t.put(am2, 10, 1);
    t.needs[vc] = { basic, kern2, chr };
    t.needs[am2] = { kick13 };
    t.put(in + "/chips/ue12", 8192, 21);
    t.put(in + "/chips/ue11.bin", 8192, 22);
    t.put(in + "/chips/other", 8192, 23);
    t.put(in + "/chips/big", 8193, 23);
    t.put(in + "/chips/chargen", 4096, 24);                                           // S2: name and size fit, the core lists another dump of it: taken as before
    t.put(in + "/amiga/315093-02.bin", 262144, 25, 34, 5);                            // no .rom: only the sum finds it
    t.put(in + "/amiga/a.rom", 262144, 26, 34, 6);
    t.list_dump(vc, 1, in + "/chips/ue12", "901486-07 PAL");
    t.list_dump(vc, 0, in + "/chips/ue11.bin", "901486-01");
    t.list_dump(vc, 2, in + "/chips/ue12", "901460-03");                              // a dump of another size than the row takes is never used for it
    t.list_dump(am2, ROMSUM_SET, in + "/amiga/315093-02.bin", "1.3 (34.5) A500");
    t.opened.clear();
    p = plan_of(t, in.c_str());
    CHECK(p->ncopies == 5 && gets(p, "SD vic20", "kernal.901486-07.bin", (in + "/chips/ue12").c_str()) && gets(p, "SD vic20", "basic", (in + "/chips/ue11.bin").c_str()));
    CHECK(gets(p, "SD vic20", "chargen", (in + "/chips/chargen").c_str()) && gets(p, "SD amiga", "kick34-5.rom", (in + "/amiga/315093-02.bin").c_str()) && gets(p, "SD amiga", "kick34-6.rom", (in + "/amiga/a.rom").c_str()));
    CHECK(core(p, "SD vic20")->after == 3 && core(p, "SD amiga")->after == 1);
    CHECK(t.opened.count(in + "/chips/other") && !t.opened.count(in + "/chips/big"));  // read only when the size can be a listed dump's
    for (int i = 0; i < p->ncopies; i++) {
        const RiCopy &c = p->copy[i];
        const bool k = !strcmp(c.as, "kernal.901486-07.bin"), unl = !strcmp(c.as, "chargen") || !strcmp(c.as, "kick34-6.rom");
        CHECK(unl ? !c.role && !c.label : c.role && c.label && (!k || (!strcmp(c.role, "KERNAL") && !strcmp(c.label, "901486-07 PAL"))));
        CHECK(ri_copy(t, p, i, buf, sizeof(buf), 0, 0) && !c.why);
    }
    delete p;
    p = plan_of(t, in.c_str());                                                       // once more: nothing left to do
    CHECK(p->ncopies == 0);
    delete p;
    // a listed dump and a file of the right name: the listed one, unless the other lies in a folder named as the core; both listed: the first of the list
    Ram u;
    u.put(vc, 10, 1);
    u.needs[vc] = { kern2 };
    u.put(in + "/kernal", 8192, 31);
    u.put(in + "/x/dump", 8192, 32);
    u.list_dump(vc, 0, in + "/x/dump", "901486-07");
    p = plan_of(u, in.c_str());
    CHECK(p->ncopies == 1 && gets(p, "SD vic20", "kernal.901486-07.bin", (in + "/x/dump").c_str()));
    delete p;
    u.put(in + "/VIC-20/kernal", 8192, 33);                                           // a patched one in the person's own VIC-20 folder
    p = plan_of(u, in.c_str());
    CHECK(p->ncopies == 1 && gets(p, "SD vic20", "kernal", (in + "/VIC-20/kernal").c_str()) && !p->copy[0].role);
    delete p;
    u.files.erase(in + "/VIC-20/kernal");
    u.put(in + "/a/second", 8192, 34);
    u.list_dump(vc, 0, in + "/a/second", "901486-06");
    p = plan_of(u, in.c_str());
    CHECK(p->ncopies == 1 && !strcmp(p->copy[0].label, "901486-07"));
    delete p;
    u.put("/SD/cores/vic20/roms/kernal.901486-07.bin", 100, 35);                      // the name is there with a wrong size: that file stays, the dump gets the next name
    p = plan_of(u, in.c_str());
    CHECK(p->ncopies == 1 && !strcmp(p->copy[0].as, "kernal"));
    CHECK(ri_copy(u, p, 0, buf, sizeof(buf), 0, 0) && u.files["/SD/cores/vic20/roms/kernal.901486-07.bin"].size() == 100);
    delete p;
    p = plan_of(u, in.c_str());                                                       // the row has its file: nothing is copied, listed or not
    CHECK(p->ncopies == 0);
    delete p;
    // What Auto starts stays (board, 2026-12-28: five more 3.1 files beside AmigaVision.rom, and Auto started the CD32's, the first by name)
    {
        const std::string a12 = "/SD/cores/amiga1200.cor", own = "/SD/cores/amiga1200/roms/", kin = "/USB1/kicks";
        const CmReq kick31 = { "", "", "Kickstart", ".rom", { 262144, 524288 }, 1 | 4 | 40 << 4, 0 };
        auto kicks = [&](Ram &x) {
            x.put(a12, 10, 1);
            x.needs[a12] = { kick31 };
            x.put(kin + "/amiga-ext-310-cd32.rom", 524288, 41, 40, 60);
            x.put(kin + "/amiga-os-310-a3000.rom", 524288, 42, 40, 68);
            x.put(kin + "/amiga-os-310-a4000.rom", 524288, 43, 40, 68);
            x.put(kin + "/amiga-os-130.rom", 262144, 45, 34, 5);
        };
        auto first40 = [&](Ram &x) {                                                  // the core's Auto: by name, the first of version 40
            std::vector<std::string> v;
            for (auto &f : x.files) if (!f.first.compare(0, own.size(), own) && f.second[13] == 40) v.push_back(f.first.substr(own.size()));
            std::sort(v.begin(), v.end(), [](const std::string &l, const std::string &r) { return strcasecmp(l.c_str(), r.c_str()) < 0; });
            return v.empty() ? std::string() : v[0];
        };
        Ram a;                                                                        // the person's file is there: Auto keeps it, the others get names behind it
        kicks(a);
        a.put(own + "AmigaVision.rom", 524288, 44, 40, 68);
        p = plan_of(a, kin.c_str());
        for (int i = 0; i < p->ncopies; i++) CHECK(ri_copy(a, p, i, buf, sizeof(buf), 0, 0) && !p->copy[i].why);
        CHECK(p->ncopies == 4 && first40(a) == "AmigaVision.rom" && gets(p, "SD amiga1200", "kick40-60.rom", (kin + "/amiga-ext-310-cd32.rom").c_str()));
        delete p;
        Ram b;                                                                        // a name in front of every one we can give: left out, and said
        kicks(b);
        b.put(own + "zz.rom", 524288, 44, 40, 68);
        p = plan_of(b, kin.c_str());
        CHECK(p->ncopies == 1 && gets(p, "SD amiga1200", "amiga-os-130.rom", (kin + "/amiga-os-130.rom").c_str()) && core(p, "SD amiga1200")->left == 3);
        delete p;
        Ram v;                                                                        // Auto starts another version of the family (3.2): no 3.1 comes in front of it
        kicks(v);
        v.put(own + "kick32.rom", 524288, 46, 47, 96);
        p = plan_of(v, kin.c_str());
        CHECK(p->ncopies == 1 && core(p, "SD amiga1200")->left == 3);
        delete p;
        Ram e;                                                                        // an empty folder: two different files of the highest revision, none is taken and it is said
        kicks(e);
        p = plan_of(e, kin.c_str());
        CHECK(p->ncopies == 0 && !strcmp(core(p, "SD amiga1200")->unsure, "Kickstart 40.68"));
        delete p;
        e.put(kin + "/x/a1200.bin", 524288, 47, 40, 68);                              // the core lists its dump: that one is what Auto starts
        e.list_dump(a12, ROMSUM_SET, kin + "/x/a1200.bin", "3.1 (40.68) A1200");
        p = plan_of(e, kin.c_str());
        for (int i = 0; i < p->ncopies; i++) CHECK(ri_copy(e, p, i, buf, sizeof(buf), 0, 0) && !p->copy[i].why);
        CHECK(p->ncopies > 1 && first40(e) == "kick40-68.rom" && e.files[own + "kick40-68.rom"] == e.files[kin + "/x/a1200.bin"]);
        delete p;
    }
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

    t414();
    printf("test_romimport: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
