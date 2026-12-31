// Host test of delete, copy and move (coreapp/src/fileops.cc, T139 D1/D2) over a RAM disk with two volumes.
#include "fileops.h"
#include "fobatch.h"
#include "bootcfg.h"
#include "sha256.h"
#include <algorithm>
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <map>
#include <set>
#include <string>
#include <vector>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

typedef std::vector<uint8_t> Bytes;

struct RamFs : FoFs {
    struct H { std::string path; size_t pos; bool w; };
    std::map<std::string, Bytes> files;
    std::set<std::string> dirs;
    std::map<std::string, uint64_t> cap;                 // volume (first component, lower case) -> capacity
    uint64_t bytes_written;
    int64_t fail_write_after;                            // -1 = never; else the write that would pass this many bytes fails
    bool corrupt_part;                                   // flips a bit in everything written to a ".part" file
    std::string fail_remove;                             // a path remove() refuses
    bool remove_runs;                                    // ... but it has run all the same (a timeout on a network drive: the server did it)
    int renames;
    bool fail_rename = false;
    std::vector<H *> open;

    RamFs() : bytes_written(0), fail_write_after(-1), corrupt_part(false), remove_runs(false), renames(0) { }
    static std::string vol(const std::string &p)
    {
        size_t e = p.find('/', 1);
        std::string v = p.substr(1, e == std::string::npos ? std::string::npos : e - 1);
        for (size_t i = 0; i < v.size(); i++) v[i] = tolower(v[i]);
        return v;
    }
    uint64_t used(const std::string &v)
    {
        uint64_t u = 0;
        for (std::map<std::string, Bytes>::iterator i = files.begin(); i != files.end(); ++i)
            if (vol(i->first) == v) u += i->second.size();
        return u;
    }
    bool stat(const char *path, FoStat *st)
    {
        std::string p = path;
        if (files.count(p)) { st->dir = false; st->size = files[p].size(); return true; }
        if (dirs.count(p)) { st->dir = true; st->size = 0; return true; }
        return false;
    }
    int dir_entries(const char *path)
    {
        std::string p = std::string(path) + "/";
        int n = 0;
        for (std::map<std::string, Bytes>::iterator i = files.begin(); i != files.end(); ++i) if (!i->first.compare(0, p.size(), p)) n++;
        for (std::set<std::string>::iterator i = dirs.begin(); i != dirs.end(); ++i) if (!i->compare(0, p.size(), p)) n++;
        return n;
    }
    bool free_bytes(const char *path, uint64_t *b)
    {
        std::string v = vol(path);
        if (!cap.count(v)) return false;
        *b = cap[v] - used(v);
        return true;
    }
    bool same_volume(const char *a, const char *b) { return vol(a) == vol(b); }
    void *open_read(const char *path)
    {
        if (!files.count(path)) return 0;
        H *h = new H; h->path = path; h->pos = 0; h->w = false; return h;
    }
    void *open_write(const char *path)
    {
        files[path] = Bytes();
        H *h = new H; h->path = path; h->pos = 0; h->w = true; return h;
    }
    int read(void *hh, void *buf, uint32_t n)
    {
        H *h = (H *)hh;
        Bytes &b = files[h->path];
        size_t k = b.size() - h->pos < n ? b.size() - h->pos : n;
        memcpy(buf, &b[0] + h->pos, k);
        h->pos += k;
        return (int)k;
    }
    bool write(void *hh, const void *buf, uint32_t n)
    {
        H *h = (H *)hh;
        std::string v = vol(h->path);
        if (fail_write_after >= 0 && (int64_t)(bytes_written + n) > fail_write_after) return false;
        if (used(v) + n > cap[v]) return false;
        Bytes &b = files[h->path];
        size_t at = b.size();
        b.insert(b.end(), (const uint8_t *)buf, (const uint8_t *)buf + n);
        if (corrupt_part && h->path.size() > 5 && !h->path.compare(h->path.size() - 5, 5, ".part")) b[at] ^= 0x10;
        bytes_written += n;
        return true;
    }
    bool close(void *hh) { delete (H *)hh; return true; }
    bool remove(const char *path)
    {
        if (fail_remove == path) { if (remove_runs) files.erase(path); return false; }
        std::string p = path;
        if (files.erase(p)) return true;
        return dirs.erase(p) > 0;
    }
    bool rename(const char *from, const char *to)
    {
        if (fail_rename || vol(from) != vol(to)) return false;
        if (dirs.count(from) && !dirs.count(to) && !files.count(to)) {       // a folder moves with everything below it
            const std::string a = from, b = to, pre = a + "/";
            std::map<std::string, Bytes> nf;
            std::set<std::string> nd;
            for (std::map<std::string, Bytes>::iterator i = files.begin(); i != files.end(); ++i)
                nf[i->first.compare(0, pre.size(), pre) ? i->first : b + i->first.substr(a.size())] = i->second;
            for (std::set<std::string>::iterator i = dirs.begin(); i != dirs.end(); ++i)
                nd.insert(*i == a ? b : i->compare(0, pre.size(), pre) ? *i : b + i->substr(a.size()));
            files.swap(nf);
            dirs.swap(nd);
            renames++;
            return true;
        }
        if (!files.count(from) || files.count(to)) return false;
        files[to] = files[from];
        files.erase(from);
        renames++;
        return true;
    }
    bool make_dir(const char *path)
    {
        if (files.count(path)) return false;
        dirs.insert(path);
        return true;
    }
    int parts()
    {
        int n = 0;
        for (std::map<std::string, Bytes>::iterator i = files.begin(); i != files.end(); ++i)
            if (i->first.size() > 5 && !i->first.compare(i->first.size() - 5, 5, ".part")) n++;
        return n;
    }
};

static Bytes pattern(size_t n, int seed)
{
    Bytes b(n);
    for (size_t i = 0; i < n; i++) b[i] = (uint8_t)((i * 7 + seed + (i >> 8)) & 0xFF);
    return b;
}

static std::string sha(const Bytes &b)
{
    sha256_t c; uint8_t d[32]; char hex[65];
    sha256_init(&c); sha256_update(&c, b.empty() ? (const uint8_t *)"" : &b[0], (uint32_t)b.size()); sha256_final(&c, d); sha256_hex(d, hex);
    return hex;
}

// ---- T393: the list of the File Browser (fobatch.cc) over the same RAM disk -------------------------------------------------------------
static RamFs *g_disk;
// hostfs_page's shape: the entries of a folder, folders first, then by name, after the given one
static int ram_page(const char *path, const char *after, bool after_dir, HostPageEntry *out, int n, int *total)
{
    const std::string pre = std::string(path) + "/";
    if (!g_disk->dirs.count(path)) return -1;
    std::vector<std::pair<std::pair<int, std::string>, uint64_t> > v;
    for (std::set<std::string>::iterator i = g_disk->dirs.begin(); i != g_disk->dirs.end(); ++i)
        if (!i->compare(0, pre.size(), pre) && i->find('/', pre.size()) == std::string::npos) v.push_back(std::make_pair(std::make_pair(0, i->substr(pre.size())), (uint64_t)0));
    for (std::map<std::string, Bytes>::iterator i = g_disk->files.begin(); i != g_disk->files.end(); ++i)
        if (!i->first.compare(0, pre.size(), pre) && i->first.find('/', pre.size()) == std::string::npos) v.push_back(std::make_pair(std::make_pair(1, i->first.substr(pre.size())), (uint64_t)i->second.size()));
    std::sort(v.begin(), v.end());
    if (total) *total = (int)v.size();
    int k = 0;
    const std::pair<int, std::string> at(after_dir ? 0 : 1, after);
    for (size_t i = 0; i < v.size() && k < n; i++) {
        if (after[0] && !(at < v[i].first)) continue;
        snprintf(out[k].name, sizeof(out[k].name), "%s", v[i].first.second.c_str());
        out[k].dir = v[i].first.first == 0;
        out[k].size = v[i].second;
        k++;
    }
    return k;
}

struct Run {                                       // what a job does: the answers to its questions, a stop during one file
    std::string answers, log;
    int stop_at;                                   // the file during which the person stops (0: none)
    int now;
    Run() : stop_at(0), now(0) { }
    static void file(void *c, int k, int n, const char *name)
    {
        Run &r = *(Run *)c;
        r.now = k;
        char t[200];
        snprintf(t, sizeof(t), "[%d/%d %s]", k, n, name);
        r.log += t;
    }
    static int progress(void *c, int, uint64_t done, uint64_t) { Run &r = *(Run *)c; return r.stop_at == r.now && done > 0; }
    static void on_did(void *, const char *, const char *, bool, bool) { }
    void go(FoBatch &b, RamFs &f)
    {
        static uint8_t buf[1024];
        const FbHooks h = { this, file, progress, on_did };
        size_t a = 0;
        for (int i = 0; i < 10000; i++) {
            const FbStep st = b.step(f, buf, sizeof(buf), h);
            if (st == FB_DONE) return;
            if (st == FB_ASK) {
                const char x = a < answers.size() ? answers[a++] : '?';
                log += "?";
                b.answer(x == 'y' ? FB_YES : x == 'a' ? FB_ALL : FB_NO);
            }
        }
        CHECK(!"the job does not end");
    }
};

static RamFs *disk()
{
    RamFs *f = new RamFs;
    g_disk = f;
    f->cap["sd"] = 1000000;
    f->cap["usb0"] = 1000000;
    f->cap["flash"] = 1000000;
    const char *d[] = { "/SD", "/Usb0", "/Flash", "/SD/in", "/SD/out", "/Usb0/out" };
    for (int i = 0; i < 6; i++) f->dirs.insert(d[i]);
    f->files["/SD/in/a"] = pattern(3000, 1);
    f->files["/SD/in/b"] = pattern(4000, 2);
    f->files["/SD/in/c"] = pattern(5000, 3);
    return f;
}
// a folder "g" with a subfolder, an empty one and three files
static void tree(RamFs *f)
{
    f->dirs.insert("/SD/in/g");
    f->dirs.insert("/SD/in/g/sub");
    f->dirs.insert("/SD/in/g/empty");
    f->files["/SD/in/g/1"] = pattern(2000, 4);
    f->files["/SD/in/g/2"] = pattern(2500, 5);
    f->files["/SD/in/g/sub/3"] = pattern(3000, 6);
}
static bool same(RamFs *f, const std::string &path, size_t n, int seed) { return f->files.count(path) && f->files[path] == pattern(n, seed); }
static void setup(FoBatch &b, int kind, const char *to, const char *n1, const char *n2 = 0, const char *n3 = 0)
{
    b.begin(kind, "/SD/in", to);
    b.add(n1);
    if (n2) b.add(n2);
    if (n3) b.add(n3);
    CHECK(b.scan(*g_disk, ram_page));
}

static void batch_tests()
{
    {   // S2: three marked are copied as one job
        RamFs *f = disk(); FoBatch b; Run r;
        setup(b, FB_COPY, "/SD/out", "a", "b", "c");
        r.go(b, *f);
        CHECK(b.done == 3 && !b.left && !b.failed.count() && same(f, "/SD/out/a", 3000, 1) && same(f, "/SD/out/b", 4000, 2) && same(f, "/SD/out/c", 5000, 3));
        CHECK(same(f, "/SD/in/a", 3000, 1) && f->parts() == 0 && r.log == "[1/3 a][2/3 b][3/3 c]");
        delete f;
    }
    {   // S3: and moved
        RamFs *f = disk(); FoBatch b; Run r;
        setup(b, FB_MOVE, "/Usb0/out", "a", "b", "c");
        r.go(b, *f);
        CHECK(b.done == 3 && same(f, "/Usb0/out/c", 5000, 3) && !f->files.count("/SD/in/a") && !f->files.count("/SD/in/b") && !f->files.count("/SD/in/c"));
        delete f;
    }
    {   // S4: deleted, with one question that names the number and a menu entry
        RamFs *f = disk(); FoBatch b; Run r;
        setup(b, FB_DELETE, "", "a", "b");
        static BootCfg cfg;
        memset(&cfg, 0, sizeof(cfg));
        cfg.n = 1;
        snprintf(cfg.e[0].name, sizeof(cfg.e[0].name), "Game");
        snprintf(cfg.e[0].path, sizeof(cfg.e[0].path), "/SD/in/b");
        char q[200];
        fb_delete_question(b, cfg, true, q, sizeof(q));
        CHECK(!strcmp(q, "DEL again deletes the 2 marked files. Menu entry Game points at one of them. Any other key cancels."));
        r.go(b, *f);
        CHECK(b.done == 2 && !f->files.count("/SD/in/a") && !f->files.count("/SD/in/b") && same(f, "/SD/in/c", 5000, 3));
        delete f;
    }
    {   // S5: No leaves the file out and goes on; All asks no more
        RamFs *f = disk(); FoBatch b; Run r;
        f->files["/SD/out/a"] = Bytes(3, 9); f->files["/SD/out/b"] = Bytes(3, 9); f->files["/SD/out/c"] = Bytes(3, 9);
        setup(b, FB_MOVE, "/SD/out", "a", "b", "c");
        r.answers = "nyy";
        r.go(b, *f);
        CHECK(b.done == 2 && b.left == 1 && b.failed.has("a") && f->files["/SD/out/a"] == Bytes(3, 9) && same(f, "/SD/in/a", 3000, 1) && same(f, "/SD/out/b", 4000, 2) && !f->files.count("/SD/in/b"));
        delete f;
        f = disk(); Run r2;
        f->files["/SD/out/a"] = Bytes(3, 9); f->files["/SD/out/b"] = Bytes(3, 9); f->files["/SD/out/c"] = Bytes(3, 9);
        setup(b, FB_COPY, "/SD/out", "a", "b", "c");
        r2.answers = "a";
        r2.go(b, *f);
        CHECK(b.done == 3 && r2.log == "[1/3 a]?[1/3 a][2/3 b][3/3 c]");
        CHECK(same(f, "/SD/out/a", 3000, 1) && same(f, "/SD/out/c", 5000, 3));
        delete f;
    }
    {   // S6: a protected file is left out and named; a full medium stops the rest
        RamFs *f = disk(); FoBatch b; Run r;
        f->files["/Flash/boot.cfg"] = Bytes(10, 1); f->files["/Flash/z"] = Bytes(10, 2);
        b.begin(FB_DELETE, "/Flash", ""); b.add("boot.cfg"); b.add("z");
        CHECK(b.scan(*f, ram_page));
        r.go(b, *f);
        CHECK(b.done == 1 && b.left == 1 && f->files.count("/Flash/boot.cfg") && !f->files.count("/Flash/z") && b.failed.has("boot.cfg") && !strcmp(b.first_name, "boot.cfg") && b.first_text);
        delete f;
        f = disk(); Run r2;
        f->cap["usb0"] = 3500;
        setup(b, FB_MOVE, "/Usb0/out", "a", "b", "c");
        r2.go(b, *f);
        CHECK(b.done == 1 && b.left == 2 && b.first == FO_ERR_NOROOM && same(f, "/Usb0/out/a", 3000, 1) && same(f, "/SD/in/b", 4000, 2) && same(f, "/SD/in/c", 5000, 3) && f->parts() == 0);
        CHECK(r2.log == "[1/3 a][2/3 b]");                     // c was not tried
        delete f;
    }
    {   // S7: Stop during file 2 of 3: file 1 is there, no half file, file 3 untouched
        RamFs *f = disk(); FoBatch b; Run r;
        setup(b, FB_MOVE, "/Usb0/out", "a", "b", "c");
        r.stop_at = 2;
        r.go(b, *f);
        CHECK(b.cancelled && b.done == 1 && b.left == 2 && same(f, "/Usb0/out/a", 3000, 1) && !f->files.count("/Usb0/out/b") && !f->files.count("/Usb0/out/c"));
        CHECK(same(f, "/SD/in/b", 4000, 2) && same(f, "/SD/in/c", 5000, 3) && f->parts() == 0);
        delete f;
    }
    {   // F1: a folder with a subfolder (and an empty one) is copied
        RamFs *f = disk(); tree(f); FoBatch b; Run r;
        setup(b, FB_COPY, "/Usb0/out", "g");
        r.go(b, *f);
        CHECK(b.done == 3 && !b.left && same(f, "/Usb0/out/g/1", 2000, 4) && same(f, "/Usb0/out/g/2", 2500, 5) && same(f, "/Usb0/out/g/sub/3", 3000, 6));
        CHECK(f->dirs.count("/Usb0/out/g/empty") && same(f, "/SD/in/g/sub/3", 3000, 6));
        delete f;
    }
    {   // F2: the same medium: one rename; another medium: copy, read back, delete; a file that fails stays at the source, and so does its folder
        RamFs *f = disk(); tree(f); FoBatch b; Run r;
        setup(b, FB_MOVE, "/SD/out", "g");
        r.go(b, *f);
        CHECK(f->renames == 1 && f->bytes_written == 0 && same(f, "/SD/out/g/sub/3", 3000, 6) && !f->dirs.count("/SD/in/g") && b.done == 3);
        delete f;
        f = disk(); tree(f); Run r2;
        setup(b, FB_MOVE, "/Usb0/out", "g");
        r2.go(b, *f);
        CHECK(!b.left && same(f, "/Usb0/out/g/sub/3", 3000, 6) && !f->dirs.count("/SD/in/g") && !f->dirs.count("/SD/in/g/sub") && !f->files.count("/SD/in/g/1"));
        delete f;
        f = disk(); tree(f); Run r3;
        f->fail_remove = "/SD/in/g/sub/3";                    // the copy is there, the old file cannot be removed
        setup(b, FB_MOVE, "/Usb0/out", "g");
        r3.go(b, *f);
        CHECK(b.left == 1 && b.done == 2 && same(f, "/SD/in/g/sub/3", 3000, 6) && f->dirs.count("/SD/in/g/sub") && f->dirs.count("/SD/in/g") && !f->files.count("/SD/in/g/1") && b.failed.has("g"));
        delete f;
        f = disk(); tree(f); Run r4;
        f->corrupt_part = true;                               // every copy reads back wrong: nothing leaves the source
        setup(b, FB_MOVE, "/Usb0/out", "g");
        r4.go(b, *f);
        CHECK(!b.done && b.left == 3 && same(f, "/SD/in/g/1", 2000, 4) && same(f, "/SD/in/g/2", 2500, 5) && same(f, "/SD/in/g/sub/3", 3000, 6) && f->parts() == 0);
        delete f;
    }
    {   // F3: a folder is deleted with its content; the question names folder, files and the menu entries below
        RamFs *f = disk(); tree(f); FoBatch b; Run r;
        setup(b, FB_DELETE, "", "g");
        static BootCfg cfg;
        memset(&cfg, 0, sizeof(cfg));
        cfg.n = 2;
        snprintf(cfg.e[0].name, sizeof(cfg.e[0].name), "One");
        snprintf(cfg.e[0].path, sizeof(cfg.e[0].path), "/SD/in/g/sub/3");
        snprintf(cfg.e[1].name, sizeof(cfg.e[1].name), "Beside");
        snprintf(cfg.e[1].path, sizeof(cfg.e[1].path), "/SD/in/gg/x");
        char q[220];
        fb_delete_question(b, cfg, false, q, sizeof(q));
        CHECK(!strcmp(q, "Delete g and the 3 files in it? Menu entry One points at one of them."));
        r.go(b, *f);
        CHECK(!f->dirs.count("/SD/in/g") && !f->dirs.count("/SD/in/g/sub") && !f->files.count("/SD/in/g/sub/3") && b.done == 3 && same(f, "/SD/in/a", 3000, 1));
        delete f;
    }
    {   // F4: a folder into itself or below it is refused
        RamFs *f = disk(); tree(f); FoBatch b;
        const char *to[] = { "/SD/in/g", "/SD/in/g/sub", "/sd/IN/G/sub" };
        for (int i = 0; i < 3; i++) {
            setup(b, i ? FB_MOVE : FB_COPY, to[i], "g");
            char why[160];
            b.refusal(why, sizeof(why));
            CHECK(!b.doable() && (i == 0 || !strcmp(why, "A folder is not copied or moved into itself.")));
        }
        delete f;
    }
    {   // F5: a folder of that name at the target is filled up; a file that is there is asked about
        RamFs *f = disk(); tree(f); FoBatch b; Run r;
        f->dirs.insert("/SD/out/g");
        f->files["/SD/out/g/1"] = Bytes(3, 9);
        f->files["/SD/out/g/old"] = Bytes(4, 8);
        setup(b, FB_MOVE, "/SD/out", "g");                    // the same medium, the folder is there: no rename over it
        r.answers = "n";
        r.go(b, *f);
        CHECK(f->files["/SD/out/g/1"] == Bytes(3, 9) && f->files["/SD/out/g/old"] == Bytes(4, 8) && same(f, "/SD/out/g/2", 2500, 5) && same(f, "/SD/out/g/sub/3", 3000, 6));
        CHECK(same(f, "/SD/in/g/1", 2000, 4) && f->dirs.count("/SD/in/g") && !f->files.count("/SD/in/g/2") && b.left == 1 && b.done == 2);
        delete f;
    }
    {   // F6: a host file inside (a secret of the host in a folder trx, at any depth): move and delete of the folder are refused before anything changed
        RamFs *f = disk(); tree(f); FoBatch b; Run r;
        f->dirs.insert("/SD/in/g/sub/trx");
        f->files["/SD/in/g/sub/trx/netdrives.pw"] = Bytes(9, 1);
        setup(b, FB_MOVE, "/Usb0/out", "g");
        CHECK(!b.doable());
        r.go(b, *f);
        CHECK(!b.done && same(f, "/SD/in/g/1", 2000, 4) && !f->dirs.count("/Usb0/out/g"));
        Run r1;
        setup(b, FB_DELETE, "", "g");
        CHECK(!b.doable());
        r1.go(b, *f);
        CHECK(!b.done && same(f, "/SD/in/g/1", 2000, 4) && f->files.count("/SD/in/g/sub/trx/netdrives.pw"));
        delete f;
        // ... and a copy of a folder that holds the boot menu's list leaves that out
        f = disk(); f->dirs.insert("/Flash/trx"); f->files[MENUCFG_PATH] = Bytes(3, 1); f->files["/Flash/trx/other"] = Bytes(4, 2);
        Run r2;
        b.begin(FB_COPY, "/Flash", "/Usb0/out"); b.add("trx"); CHECK(b.scan(*f, ram_page));
        r2.go(b, *f);
        CHECK(b.done == 1 && b.left == 1 && f->files.count("/Usb0/out/trx/other") && !f->files.count("/Usb0/out/trx/menu.cfg"));
        Run r3;
        b.begin(FB_DELETE, "/Flash", ""); b.add("trx"); CHECK(b.scan(*f, ram_page) && !b.doable());
        delete f;
    }
    {   // F7: not enough room for the whole folder: refused before the first byte
        RamFs *f = disk(); tree(f); FoBatch b; Run r;
        f->cap["usb0"] = 7000;                                 // each file alone would fit, the folder does not
        setup(b, FB_MOVE, "/Usb0/out", "g");
        r.go(b, *f);
        CHECK(b.first == FO_ERR_NOROOM && !b.done && b.left == 3 && f->bytes_written == 0 && !f->dirs.count("/Usb0/out/g") && same(f, "/SD/in/g/1", 2000, 4));
        delete f;
    }
    {   // F8: a stop in the middle of a folder: whole files only, the source untouched for what was not done
        RamFs *f = disk(); tree(f); FoBatch b; Run r;
        setup(b, FB_MOVE, "/Usb0/out", "a", "g");
        r.stop_at = 2;
        r.go(b, *f);
        CHECK(b.cancelled && b.done == 1 && b.left == 3 && f->parts() == 0);
        const char *rel[] = { "a", "g/1", "g/2", "g/sub/3" };
        const size_t n[] = { 3000, 2000, 2500, 3000 };
        const int seed[] = { 1, 4, 5, 6 };
        int moved = 0;
        for (int i = 0; i < 4; i++) {
            const std::string src = std::string("/SD/in/") + rel[i], dst = std::string("/Usb0/out/") + rel[i];
            CHECK(f->files.count(src) != f->files.count(dst));              // each file is in exactly one place ...
            CHECK(same(f, f->files.count(src) ? src : dst, n[i], seed[i])); // ... whole
            moved += (int)f->files.count(dst);
        }
        CHECK(moved == 1);
        delete f;
    }
    {   // a list of one under another name (files.copy to a full path), and an empty folder
        RamFs *f = disk(); tree(f); FoBatch b; Run r;
        b.begin(FB_COPY, "/SD/in", "/SD/out", "h"); b.add("g"); CHECK(b.scan(*f, ram_page));
        r.go(b, *f);
        CHECK(same(f, "/SD/out/h/sub/3", 3000, 6) && !f->dirs.count("/SD/out/g"));
        Run r2;
        b.begin(FB_DELETE, "/SD/in/g", ""); b.add("empty"); CHECK(b.scan(*f, ram_page));
        r2.go(b, *f);
        CHECK(b.done == 1 && !f->dirs.count("/SD/in/g/empty"));
        delete f;
    }
}

// T393 review: hidden files go along (the board's walk, hostfs_page_all, lists everything, as ram_page does), the host's private files never, a refused item stays out, the question fits
static void review_tests()
{
    {   // hidden files are copied, moved and deleted with the folder, and counted
        RamFs *f = disk(); tree(f); FoBatch b; Run r;
        f->files["/SD/in/g/.DS_Store"] = pattern(100, 7);
        f->files["/SD/in/g/._x"] = pattern(120, 8);
        f->dirs.insert("/SD/in/g/.h");
        f->files["/SD/in/g/.h/y"] = pattern(130, 9);
        setup(b, FB_COPY, "/Usb0/out", "g");
        r.go(b, *f);
        CHECK(b.done == 6 && same(f, "/Usb0/out/g/.DS_Store", 100, 7) && same(f, "/Usb0/out/g/._x", 120, 8) && same(f, "/Usb0/out/g/.h/y", 130, 9));
        Run r2;
        b.begin(FB_MOVE, "/Usb0/out", "/SD/out"); b.add("g"); CHECK(b.scan(*f, ram_page));
        r2.go(b, *f);
        CHECK(!b.left && same(f, "/SD/out/g/._x", 120, 8) && !f->dirs.count("/Usb0/out/g") && !f->dirs.count("/Usb0/out/g/.h") && !f->files.count("/Usb0/out/g/.DS_Store"));
        Run r3;
        setup(b, FB_DELETE, "", "g");
        CHECK(b.files() == 6);
        r3.go(b, *f);
        CHECK(!b.left && !f->dirs.count("/SD/in/g"));
        delete f;
    }
    {   // a private file of the host (the flash drive's backup): a move and a delete of the folder are refused, a copy leaves it behind
        RamFs *f = disk(); tree(f); FoBatch b; Run r;
        f->files["/SD/in/g/sub/flashdrive.bak"] = Bytes(9, 1);
        setup(b, FB_MOVE, "/Usb0/out", "g");
        CHECK(!b.doable());
        r.go(b, *f);
        Run r1;
        setup(b, FB_DELETE, "", "g");
        CHECK(!b.doable());
        r1.go(b, *f);
        CHECK(same(f, "/SD/in/g/1", 2000, 4) && f->files.count("/SD/in/g/sub/flashdrive.bak") && !f->dirs.count("/Usb0/out/g"));
        Run r2;
        setup(b, FB_COPY, "/Usb0/out", "g");
        r2.go(b, *f);
        CHECK(b.done == 3 && !b.left && !f->files.count("/Usb0/out/g/sub/flashdrive.bak"));
        delete f;
    }
    {   // an item the caller refuses (an upload below it) is left out whole, the others go
        RamFs *f = disk(); tree(f); FoBatch b; Run r;
        setup(b, FB_DELETE, "", "a", "g");
        b.refuse(1, "An upload goes into that folder now; wait for it.");
        CHECK(b.doable() == 1 && b.files() == 1);
        r.go(b, *f);
        CHECK(b.done == 1 && b.left == 1 && !f->files.count("/SD/in/a") && same(f, "/SD/in/g/sub/3", 3000, 6) && b.first_text && b.failed.has("g"));
        delete f;
    }
    {   // the longest question ends with its last words, in the buffer the screen has
        RamFs *f = disk(); FoBatch b;
        const std::string nm(150, 'n'), in = "/SD/in/" + nm;
        f->dirs.insert(in);
        for (int i = 0; i < 1200; i++) f->files[in + "/f" + std::to_string(i)] = Bytes(1, 1);
        setup(b, FB_DELETE, "", nm.c_str());
        static BootCfg cfg;
        memset(&cfg, 0, sizeof(cfg));
        char q[160];
        const char *end = "Any other key cancels.";
        for (int n = 1; n <= BOOT_MAX; n += BOOT_MAX - 1) {
            cfg.n = n;
            for (int i = 0; i < n; i++) {
                snprintf(cfg.e[i].name, sizeof(cfg.e[i].name), "%s", std::string(BOOT_NAME_MAX, 'E').c_str());
                snprintf(cfg.e[i].path, sizeof(cfg.e[i].path), "%s", "/SD/in/");
                memset(cfg.e[i].path + 7, 'n', 80);
            }
            // the entries lie below the folder: a path of BOOT_PATH_MAX is shorter than the folder's name here, so a short folder of the same kind
            f->dirs.insert("/SD/in/k"); f->files["/SD/in/k/x"] = Bytes(1, 1);
            for (int i = 0; i < n; i++) snprintf(cfg.e[i].path, sizeof(cfg.e[i].path), "/SD/in/k/x");
            const std::string lng = "k";
            FoBatch s; s.begin(FB_DELETE, "/SD/in", ""); s.add(lng.c_str()); CHECK(s.scan(*f, ram_page));
            fb_delete_question(s, cfg, true, q, sizeof(q));
            CHECK(strlen(q) < sizeof(q) - 1 && !strcmp(q + strlen(q) - strlen(end), end) && strstr(q, "EEE..."));
            FoBatch t; t.begin(FB_DELETE, "/SD/in", ""); t.add(nm.c_str()); t.add("a"); CHECK(t.scan(*f, ram_page));
            fb_delete_question(t, cfg, true, q, sizeof(q));
            CHECK(!strcmp(q + strlen(q) - strlen(end), end));
        }
        cfg.n = 0;
        fb_delete_question(b, cfg, true, q, sizeof(q));
        CHECK(!strcmp(q + strlen(q) - strlen(end), end) && strstr(q, "...nnn") && strstr(q, " and the 1200 files in it."));
        delete f;
    }
}

static RamFs *fresh()
{
    RamFs *f = new RamFs;
    f->cap["sd"] = 1000000;
    f->cap["usb0"] = 1000000;
    f->dirs.insert("/SD"); f->dirs.insert("/SD/cores"); f->dirs.insert("/SD/empty"); f->dirs.insert("/Usb0"); f->dirs.insert("/Usb0/in");
    return f;
}

static uint8_t buf[4096];
static uint64_t last_done, prog_calls;
static int prog(void *, int phase, uint64_t done, uint64_t total)
{
    prog_calls++;
    if (phase == FO_PHASE_COPY) { CHECK(done >= last_done && done <= total); last_done = done; }
    return 0;
}
static int cancel_at;
static int prog_cancel(void *, int phase, uint64_t done, uint64_t)
{
    (void)phase; (void)done;
    return --cancel_at <= 0;
}

int main()
{
    // ---- delete (S1, S2)
    {
        RamFs *f = fresh();
        f->files["/SD/cores/old.cor"] = pattern(1000, 1);
        f->dirs.insert("/SD/full"); f->files["/SD/full/x"] = pattern(10, 2);
        CHECK(fo_delete(*f, "/SD/cores/old.cor") == FO_OK && !f->files.count("/SD/cores/old.cor"));
        CHECK(fo_delete(*f, "/SD/cores/old.cor") == FO_ERR_NOSRC);
        CHECK(fo_delete(*f, "/SD/full") == FO_ERR_DIR_NOTEMPTY && f->dirs.count("/SD/full") && f->files.count("/SD/full/x"));
        CHECK(fo_delete(*f, "/SD/empty") == FO_OK && !f->dirs.count("/SD/empty"));
        f->files["/SD/cores/locked.cor"] = pattern(10, 3); f->fail_remove = "/SD/cores/locked.cor";
        CHECK(fo_delete(*f, "/SD/cores/locked.cor") == FO_ERR_FS && f->files.count("/SD/cores/locked.cor"));
        delete f;
        BootCfg c;
        bootcfg_init(&c);
        bootcfg_add(&c, "Amiga", "/SD/cores/Amiga.cor", "aa");
        bootcfg_add(&c, "C64", "/SD/cores/c64.cor", "bb");
        bootcfg_add(&c, "Amiga 2", "/SD/cores/amiga.cor", "cc");
        int idx[4];
        CHECK(fo_boot_refs(c, "/SD/cores/amiga.cor", idx, 4) == 2 && idx[0] == 0 && idx[1] == 2);   // the card does not tell cases apart
        CHECK(fo_boot_refs(c, "/SD/cores/old.cor", idx, 4) == 0);
        CHECK(fo_boot_refs(c, "/SD/cores/amiga.cor", idx, 1) == 2 && idx[0] == 0);                    // the total, filled up to max
    }
    // ---- copy (S3)
    {
        RamFs *f = fresh();
        Bytes src = pattern(100000, 5);
        f->files["/SD/cores/a.bin"] = src;
        FoPlan p;
        CHECK(fo_plan(*f, "/SD/cores/a.bin", "/Usb0/in", false, &p) == FO_OK);
        CHECK(!strcmp(p.dst, "/Usb0/in/a.bin") && p.size == 100000 && !p.exists && !p.rename_only);
        last_done = 0; prog_calls = 0;
        CHECK(fo_copy(*f, p, false, buf, sizeof(buf), prog, 0) == FO_OK);
        CHECK(f->files.count("/Usb0/in/a.bin") && sha(f->files["/Usb0/in/a.bin"]) == sha(src));          // byte-identical
        CHECK(f->files.count("/SD/cores/a.bin") && sha(f->files["/SD/cores/a.bin"]) == sha(src));        // the source stays
        CHECK(f->parts() == 0 && last_done == 100000 && prog_calls > 25);
        CHECK(f->bytes_written == 100000);
        // a source that is an empty file
        f->files["/SD/cores/zero"] = Bytes();
        CHECK(fo_plan(*f, "/SD/cores/zero", "/Usb0/in", false, &p) == FO_OK && fo_copy(*f, p, false, buf, sizeof(buf), 0, 0) == FO_OK);
        CHECK(f->files.count("/Usb0/in/zero") && f->files["/Usb0/in/zero"].empty());
        delete f;
    }
    // ---- no room: refused before one byte is written, with the numbers
    {
        RamFs *f = fresh();
        f->files["/SD/cores/a.bin"] = pattern(100000, 5);
        f->cap["usb0"] = 70000;
        f->files["/Usb0/other"] = pattern(20000, 9);
        FoPlan p;
        CHECK(fo_plan(*f, "/SD/cores/a.bin", "/Usb0/in", false, &p) == FO_ERR_NOROOM);
        CHECK(p.free == 50000 && p.size == 100000);
        CHECK(f->bytes_written == 0 && !f->files.count("/Usb0/in/a.bin") && f->parts() == 0);
        f->files["/SD/cores/fits.bin"] = pattern(50000, 6);                                              // exactly the free room fits
        CHECK(fo_plan(*f, "/SD/cores/fits.bin", "/Usb0/in", false, &p) == FO_OK && fo_copy(*f, p, false, buf, sizeof(buf), 0, 0) == FO_OK);
        // the card fills up under the copy: the half copy is gone
        RamFs *g = fresh();
        g->files["/SD/cores/a.bin"] = pattern(100000, 5);
        CHECK(fo_plan(*g, "/SD/cores/a.bin", "/Usb0/in", false, &p) == FO_OK);
        g->fail_write_after = 30000;
        CHECK(fo_copy(*g, p, false, buf, sizeof(buf), 0, 0) == FO_ERR_WRITE && g->parts() == 0 && !g->files.count("/Usb0/in/a.bin"));
        delete f; delete g;
    }
    // ---- a file of that name exists: asked, replaced only on a yes, never half
    {
        RamFs *f = fresh();
        Bytes a = pattern(30000, 1), b = pattern(40000, 2);
        f->files["/SD/cores/a.bin"] = b;
        f->files["/Usb0/in/a.bin"] = a;
        FoPlan p;
        CHECK(fo_plan(*f, "/SD/cores/a.bin", "/Usb0/in", false, &p) == FO_EXISTS && p.exists);
        CHECK(fo_copy(*f, p, false, buf, sizeof(buf), 0, 0) == FO_EXISTS);
        CHECK(sha(f->files["/Usb0/in/a.bin"]) == sha(a) && f->bytes_written == 0);                       // no answer, no change
        f->fail_write_after = 10000;                                                                     // a replace that dies halfway
        CHECK(fo_copy(*f, p, true, buf, sizeof(buf), 0, 0) == FO_ERR_WRITE);
        CHECK(sha(f->files["/Usb0/in/a.bin"]) == sha(a) && f->parts() == 0);                             // the old file is whole
        f->fail_write_after = -1;
        CHECK(fo_copy(*f, p, true, buf, sizeof(buf), 0, 0) == FO_OK);
        CHECK(sha(f->files["/Usb0/in/a.bin"]) == sha(b) && f->parts() == 0);
        // a folder of that name is never replaced
        f->dirs.insert("/Usb0/in/dir.bin"); f->files["/SD/cores/dir.bin"] = a;
        CHECK(fo_plan(*f, "/SD/cores/dir.bin", "/Usb0/in", false, &p) == FO_ERR_NOTFILE);
        // not enough room for the new data beside the old one
        f->cap["usb0"] = f->used("usb0") + 100;
        CHECK(fo_plan(*f, "/SD/cores/a.bin", "/Usb0/in", false, &p) == FO_ERR_NOROOM && sha(f->files["/Usb0/in/a.bin"]) == sha(b));
        delete f;
    }
    // ---- what was written is read back
    {
        RamFs *f = fresh();
        f->files["/SD/cores/a.bin"] = pattern(20000, 4);
        FoPlan p;
        CHECK(fo_plan(*f, "/SD/cores/a.bin", "/Usb0/in", false, &p) == FO_OK);
        f->corrupt_part = true;
        CHECK(fo_copy(*f, p, false, buf, sizeof(buf), 0, 0) == FO_ERR_VERIFY);
        CHECK(!f->files.count("/Usb0/in/a.bin") && f->parts() == 0 && f->files.count("/SD/cores/a.bin"));
        delete f;
    }
    // ---- move
    {
        RamFs *f = fresh();
        Bytes src = pattern(60000, 8);
        f->files["/SD/cores/m.bin"] = src;
        FoPlan p;
        CHECK(fo_plan(*f, "/SD/cores/m.bin", "/SD/empty", true, &p) == FO_OK && p.rename_only);       // same volume: a rename
        f->cap["sd"] = f->used("sd");                                                                   // ... which needs no room at all
        CHECK(fo_move(*f, p, false, buf, sizeof(buf), 0, 0) == FO_OK);
        CHECK(f->renames == 1 && f->bytes_written == 0 && !f->files.count("/SD/cores/m.bin") && sha(f->files["/SD/empty/m.bin"]) == sha(src));
        // another volume: copy, verify, delete
        f->files["/SD/cores/n.bin"] = src;
        CHECK(fo_plan(*f, "/SD/cores/n.bin", "/Usb0/in", true, &p) == FO_OK && !p.rename_only);
        CHECK(fo_move(*f, p, false, buf, sizeof(buf), 0, 0) == FO_OK);
        CHECK(!f->files.count("/SD/cores/n.bin") && sha(f->files["/Usb0/in/n.bin"]) == sha(src) && f->parts() == 0);
        // the copy does not verify: the original stays
        f->files["/SD/cores/c.bin"] = src;
        CHECK(fo_plan(*f, "/SD/cores/c.bin", "/Usb0/in", true, &p) == FO_OK);
        f->corrupt_part = true;
        CHECK(fo_move(*f, p, false, buf, sizeof(buf), 0, 0) == FO_ERR_VERIFY);
        CHECK(f->files.count("/SD/cores/c.bin") && !f->files.count("/Usb0/in/c.bin") && f->parts() == 0);
        f->corrupt_part = false;
        // the original cannot be removed: both exist, and it says so
        f->fail_remove = "/SD/cores/c.bin";
        CHECK(fo_move(*f, p, false, buf, sizeof(buf), 0, 0) == FO_ERR_DELETE);
        CHECK(f->files.count("/SD/cores/c.bin") && sha(f->files["/Usb0/in/c.bin"]) == sha(src));
        f->fail_remove = "";
        // no room on the other volume: refused, nothing written
        f->files["/SD/cores/big.bin"] = pattern(500000, 3);
        f->cap["usb0"] = f->used("usb0") + 1000;
        uint64_t w0 = f->bytes_written;
        CHECK(fo_plan(*f, "/SD/cores/big.bin", "/Usb0/in", true, &p) == FO_ERR_NOROOM && f->bytes_written == w0 && f->files.count("/SD/cores/big.bin"));
        // a name in the way on the same volume: asked, then the bytes are copied (no rename over a file), and the source goes
        f->cap["sd"] = 5000000;
        f->files["/SD/empty/q.bin"] = pattern(10, 1); f->files["/SD/cores/q.bin"] = src;
        CHECK(fo_plan(*f, "/SD/cores/q.bin", "/SD/empty", true, &p) == FO_EXISTS && !p.rename_only);
        CHECK(fo_move(*f, p, false, buf, sizeof(buf), 0, 0) == FO_EXISTS && f->files.count("/SD/cores/q.bin"));
        CHECK(fo_move(*f, p, true, buf, sizeof(buf), 0, 0) == FO_OK && !f->files.count("/SD/cores/q.bin") && sha(f->files["/SD/empty/q.bin"]) == sha(src));
        delete f;
    }
    // ---- refusals of the plan, and the cancel
    {
        RamFs *f = fresh();
        f->files["/SD/cores/a.bin"] = pattern(100, 1);
        FoPlan p;
        CHECK(fo_plan(*f, "/SD/cores/a.bin", "/SD/cores", false, &p) == FO_ERR_SAME);
        CHECK(fo_plan(*f, "/SD/cores/gone", "/Usb0/in", false, &p) == FO_ERR_NOSRC);
        CHECK(fo_plan(*f, "/SD/cores", "/Usb0/in", false, &p) == FO_ERR_NOTFILE);
        CHECK(fo_plan(*f, "/SD/cores/a.bin", "/Usb0/nodir", false, &p) == FO_ERR_NOTDIR);
        CHECK(fo_plan(*f, "/SD/cores/a.bin", "/SD/cores/a.bin", false, &p) == FO_ERR_NOTDIR);
        f->files["/SD/cores/big"] = pattern(100000, 2);
        CHECK(fo_plan(*f, "/SD/cores/big", "/Usb0/in", false, &p) == FO_OK);
        cancel_at = 5;
        CHECK(fo_copy(*f, p, false, buf, sizeof(buf), prog_cancel, 0) == FO_CANCELLED);
        CHECK(!f->files.count("/Usb0/in/big") && f->parts() == 0);
        CHECK(fo_plan(*f, "/SD/cores/big", "/Usb0/in", true, &p) == FO_OK);
        cancel_at = 5;
        CHECK(fo_move(*f, p, false, buf, sizeof(buf), prog_cancel, 0) == FO_CANCELLED && f->files.count("/SD/cores/big"));
        delete f;
    }
    // ---- T352 review F12, F13, F18
    {
        RamFs *f = fresh();
        Bytes a = pattern(20000, 1), b = pattern(30000, 2);
        f->files["/SD/cores/a.bin"] = b;
        FoPlan p;
        CHECK(fo_plan(*f, "/SD/cores/a.bin", "/Usb0/in", false, &p) == FO_OK && !p.exists);
        f->files["/Usb0/in/a.bin"] = a;                                           // the file came after the plan (a listing of a network drive may be seconds old)
        CHECK(fo_copy(*f, p, false, buf, sizeof(buf), 0, 0) == FO_EXISTS && sha(f->files["/Usb0/in/a.bin"]) == sha(a) && f->bytes_written == 0);   // F12: asked again, nothing written
        // F13: the remove of the old file timed out but ran: the new file takes the name, the verified copy is not deleted
        CHECK(fo_plan(*f, "/SD/cores/a.bin", "/Usb0/in", false, &p) == FO_EXISTS);
        f->fail_remove = "/Usb0/in/a.bin"; f->remove_runs = true;
        CHECK(fo_copy(*f, p, true, buf, sizeof(buf), 0, 0) == FO_OK && sha(f->files["/Usb0/in/a.bin"]) == sha(b) && f->parts() == 0);
        // F13: the remove failed and did not run: the old file is whole, the copy goes
        f->files["/Usb0/in/a.bin"] = a; f->remove_runs = false;
        CHECK(fo_copy(*f, p, true, buf, sizeof(buf), 0, 0) == FO_ERR_FS && sha(f->files["/Usb0/in/a.bin"]) == sha(a) && f->parts() == 0);
        // F13: the remove failed, the old file cannot be seen and the rename fails too (the server is gone): the copy stays; never both gone
        f->fail_remove = "/Usb0/in/a.bin"; f->remove_runs = true; f->files["/Usb0/in/a.bin"] = a;
        f->fail_rename = true;
        FoResult r = fo_copy(*f, p, true, buf, sizeof(buf), 0, 0);
        CHECK(r == FO_ERR_WRITE && f->files.count("/Usb0/in/a.bin.part") == 1 && f->files.count("/Usb0/in/a.bin") == 0);
        f->fail_rename = false; f->fail_remove = ""; f->remove_runs = false;
        CHECK(fo_left_part() != 0 && !strcmp(fo_left_part(), "/Usb0/in/a.bin.part"));                // F18: the screen says it is there
        FoPlan q;
        CHECK(fo_plan(*f, "/SD/cores/a.bin", "/Usb0/in", false, &q) == FO_OK);
        CHECK(fo_copy(*f, q, false, buf, sizeof(buf), 0, 0) == FO_OK && f->parts() == 0 && fo_left_part() == 0 && sha(f->files["/Usb0/in/a.bin"]) == sha(b));   // F18: this copy took its own .part away and made the next
        // F18: a .part file of someone else is never touched: the copy takes another name
        f->files.erase("/Usb0/in/a.bin");
        f->files["/Usb0/in/a.bin.part"] = Bytes(5, 7);
        CHECK(fo_plan(*f, "/SD/cores/a.bin", "/Usb0/in", false, &q) == FO_OK);
        CHECK(fo_copy(*f, q, false, buf, sizeof(buf), 0, 0) == FO_OK && f->files["/Usb0/in/a.bin.part"] == Bytes(5, 7) && sha(f->files["/Usb0/in/a.bin"]) == sha(b));
        // F18: a failed copy whose .part cannot be removed (server gone) leaves it recorded; foreign ones stay out of the record
        f->files.erase("/Usb0/in/a.bin");
        f->fail_write_after = 10000; f->fail_remove = "/Usb0/in/a.bin.part2";
        CHECK(fo_copy(*f, q, false, buf, sizeof(buf), 0, 0) == FO_ERR_WRITE && fo_left_part() && !strcmp(fo_left_part(), "/Usb0/in/a.bin.part2") && f->files.count("/Usb0/in/a.bin.part") == 1);
        delete f;
    }
    batch_tests();
    review_tests();
    printf(fails ? "FAILED %d\n" : "test_fileops: all ok\n", fails);
    return fails != 0;
}
