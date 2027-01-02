// T358 part B (S7, S12, S13, S15): mcmove.cc over a file system in memory that can lose its power after every single write, rename and delete. After each cut the host "starts": the pointer is read, mc_resume
// runs, and then every entry of the boot menu, every ROM and every setting must be where the pointer and the menu say; a second try must end the move.
#include "mcmove.h"
#include <map>
#include <set>
#include <string>
#include <vector>
#include <algorithm>
#include <stdlib.h>
using std::string;
static int checks, fails;
static const char *where = "";
#define CHECK(c) do { checks++; if (!(c)) { fails++; if (fails < 20) printf("FAIL %s:%d [%s] %s\n", __FILE__, __LINE__, where, #c); } } while (0)

struct Node { bool dir; string d; uint32_t mtime; };
struct Less { bool operator()(const string &a, const string &b) const { return strcasecmp(a.c_str(), b.c_str()) < 0; } };
typedef std::map<string, Node, Less> Files;
static Files F;
static int left_ops = -1;                       // writes until the power goes, -1 never
static bool dead;
static uint32_t now_t = 1000;
static const char *bad_file = "";             // ... or only for this one file
static bool bad_medium;                         // a stick that keeps something else than what was written
static std::vector<SetVolume> V;
static string bad_stat, bad_dir;                 // a stat of this path fails; this folder's listing breaks after its first entry
static uint64_t most = ~(uint64_t)0;            // the largest file of a medium
static bool op() { if (dead) { return false; } if (left_ops == 0) { dead = true; return false; } if (left_ops > 0) { left_ops--; } return true; }
static string up(const string &p) { return p.substr(0, p.rfind('/')); }
static void mk(const string &p) { if (p.empty() || F.count(p)) { return; } mk(up(p)); Node n = { true, "", 0 }; F[p] = n; }
static void file(const string &p, const string &d) { mk(up(p)); Node n = { false, d, ++now_t }; F[p] = n; }

struct H { string p; size_t at; bool w; };
struct Fs : FoFs {
    bool stat(const char *p, FoStat *st) { if (dead || (bad_stat.size() && !strcasecmp(p, bad_stat.c_str()))) { return false; } Files::iterator i = F.find(p); if (i == F.end()) { return false; } st->dir = i->second.dir; st->size = i->second.d.size(); st->mtime = i->second.mtime; return true; }
    uint64_t max_file(const char *) { return most; }
    int dir_entries(const char *p) { if (dead || !F.count(p) || !F[p].dir || (bad_dir.size() && !strcasecmp(p, bad_dir.c_str())) || (bad_stat.size() && !strcasecmp(p, up(bad_stat).c_str()))) { return -1; } /* a stat reads the same sectors as the listing: one that breaks breaks both */ int n = 0; for (Files::iterator i = F.begin(); i != F.end(); ++i) { n += !strcasecmp(up(i->first).c_str(), p); } return n; }
    bool free_bytes(const char *p, uint64_t *b) { *b = room; return p[0] == '/'; }
    bool same_volume(const char *a, const char *b) { return setloc_volume_len(a + 1) == setloc_volume_len(b + 1) && !strncasecmp(a, b, (size_t)setloc_volume_len(a + 1) + 1); }
    void *open_read(const char *p) { if (dead || !F.count(p) || F[p].dir) { return 0; } H *h = new H; h->p = p; h->at = 0; h->w = false; return h; }
    void *open_write(const char *p) { if (!F.count(up(p)) || !op()) { return 0; } file(p, ""); H *h = new H; h->p = p; h->at = 0; h->w = true; return h; }
    int read(void *hh, void *b, uint32_t n) { H *h = (H *)hh; if (dead) { return -1; } const string &d = F[h->p].d; size_t k = std::min((size_t)n, d.size() - h->at); memcpy(b, d.data() + h->at, k); h->at += k; return (int)k; }
    bool write(void *hh, const void *b, uint32_t n) { H *h = (H *)hh; if (!op()) { F[h->p].d.append((const char *)b, n / 2); return false; } string s((const char *)b, n); if (n && (bad_medium || (bad_file[0] && h->p.find(bad_file) != string::npos))) { s[n / 2] ^= 1; } F[h->p].d += s; return true; }
    bool close(void *hh) { delete (H *)hh; return !dead; }
    bool remove(const char *p) { if (!F.count(p) || (F[p].dir && dir_entries(p) != 0) || !op()) { return false; } F.erase(p); return true; }
    bool rename(const char *a, const char *b)
    {
        if (!F.count(a) || F.count(b) || !same_volume(a, b) || !F.count(up(b)) || !op()) { return false; }
        Files n;
        const size_t l = strlen(a);
        for (Files::iterator i = F.begin(); i != F.end(); ++i) {
            const string &k = i->first;
            const bool in = !strncasecmp(k.c_str(), a, l) && (k.size() == l || k[l] == '/');
            n[in ? string(b) + k.substr(l) : k] = i->second;
        }
        F.swap(n);
        return true;
    }
    bool make_dir(const char *p) { if (F.count(p)) { return true; } if (!F.count(up(p)) || !op()) { return false; } mk(p); return true; }
    uint64_t room;
};
static Fs fs;
struct Io : SetIo {
    int read(const char *p, char *b, int max) { if (!F.count(p)) { return -1; } int n = std::min(max, (int)F[p].d.size()); memcpy(b, F[p].d.data(), (size_t)n); return n; }
    int read_at(const char *, uint32_t, void *, int) { return -1; }
    bool write(const char *dir, const char *name, const void *b, int n)
    {
        void *h = fs.open_write((string(dir) + "/" + name).c_str());
        const bool ok = h && fs.write(h, b, (uint32_t)n);
        return h && fs.close(h) && ok;
    }
    bool exists(const char *p) { return !dead && F.count(p) != 0; }
    bool remove(const char *p) { return fs.remove(p); }
    bool rename(const char *a, const char *b) { return fs.rename(a, b); }
    int volumes(SetVolume *v, int max) { int n = 0; for (; n < (int)V.size() && n < max; n++) { v[n] = V[(size_t)n]; } return n; }
};
static Io io;
static int vols(SetVolume *v, int max) { return io.volumes(v, max); }
static int page_of(bool all, const char *path, const char *after, bool after_dir, HostPageEntry *out, int n)
{
    if (!F.count(path)) { return -1; }
    const bool broken = bad_dir.size() && !strcasecmp(path, bad_dir.c_str());
    int k = 0;
    for (int d = 1; d >= 0; d--) {
        for (Files::iterator i = F.begin(); i != F.end() && k < n; ++i) {
            if (i->second.dir != (d == 1) || strcasecmp(up(i->first).c_str(), path)) { continue; }
            const string nm = i->first.substr(strlen(path) + 1);
            if (!all && nm[0] == '.') { continue; }                  // hostfs_page's lists leave hidden files out, hostfs_page_all does not
            if (after[0] && (after_dir ? d == 1 && strcasecmp(nm.c_str(), after) <= 0 : d == 1 || strcasecmp(nm.c_str(), after) <= 0)) { continue; }
            snprintf(out[k].name, sizeof(out[k].name), "%s", nm.c_str());
            out[k].dir = d == 1;
            out[k++].size = i->second.d.size();
            if (broken) { return -1 - k; }
        }
    }
    return k;
}
static int page(const char *path, const char *after, bool after_dir, HostPageEntry *out, int n, int *) { return page_of(false, path, after, after_dir, out, n); }
static int page_all(const char *path, const char *after, bool after_dir, HostPageEntry *out, int n, int *) { return page_of(true, path, after, after_dir, out, n); }
bool hostfs_stat(const char *p, uint32_t *size, uint32_t *mtime) { if (!F.count(p) || F[p].dir) { return false; } *size = (uint32_t)F[p].d.size(); *mtime = F[p].mtime; return true; }

static uint32_t waited;
static uint8_t buf[512];
static McEnv env() { McEnv e = { &fs, page, page_all, &io, vols, 0, buf, sizeof(buf), 0, 0 }; return e; }
static const char *CORES[] = { "amiga", "c64", "nes" };

static string menu(const string &cores)
{
    static BootCfg c;
    static char t[BOOT_LIST_TEXT_MAX];
    bootcfg_init(&c);
    for (int i = 0; i < 3; i++) {
        const string p = cores + "/" + CORES[i] + ".cor";
        CHECK(bootcfg_add(&c, CORES[i], p.c_str(), string(64, 'a').c_str(), (unsigned)F[p].d.size(), F[p].mtime, 1));
    }
    c.def = 1;
    CHECK(bootcfg_format_list(&c, t, sizeof(t)) > 0);
    return t;
}
static void start()                                         // the start of the host: the pointer, the medium, the rest of a move, and both again
{
    dead = false;
    left_ops = -1;
    for (int i = 0; i < 2; i++) {
        setloc_set_pointer(SETM_FLASH, false, 0);
        setloc_start(io, 0);
        if (i == 0) { mc_resume(env()); }
    }
}
static void world(const string &folder, bool in_mc)
{
    F.clear();
    V.clear();
    SetVolume a = { "SD", 0x11, 8000 }, b = { "USB0", 0x22, 16000 };
    V.push_back(a);
    V.push_back(b);
    mk("/SD"); mk("/USB0"); mk("/Flash/trx");
    dead = false; left_ops = -1; bad_medium = false; fs.room = 1u << 30;
    const string c = "/SD" + folder + "/cores", s = in_mc ? "/SD" + folder + "/trx" : "/Flash/trx", s0 = in_mc ? s : string("/Flash");
    for (int i = 0; i < 3; i++) {
        const string d = c + "/" + CORES[i];
        file(d + ".cor", string(700 + 300 * (size_t)i, (char)('A' + i)));
        file(d + "/roms/kick.rom", string(1100, (char)('r' + i)));
        file(d + "/settings.cfg", "[Media]\nMount DF0=" + c + "/" + CORES[i] + "/disks/a.adf\nHome=/SD/games\n");
        file(d + "/configs/auto.cfg", "Mount DF0=ro " + c + "/" + CORES[i] + "/disks/a.adf\n");
        file(d + "/disks/a.adf", "disk");
    }
    mk(c + "/nes/saves");
    file(s0 + "/boot.cfg", "direct=1\ndefault=-1\n");
    file(s + "/host.cfg", "[Setup]\nWizard=done\n");
    file(s + "/menu.cfg", menu(c));
    file(s + "/boot.state", "boot=1\nlast=" + c + "/nes.cor|\n");
    file(s + "/netdrives.pw", "secret");
    file(s + "/tours/menu.toml", "tour");
    file(s0 + "/menu.rows", "old rows " + c);
    if (in_mc) {
        file("/Flash/trx/host.cfg", "older\n");
        char t[200];
        int n = setloc_format_pointer(SETM_SD, true, 0x11, t, sizeof(t), folder.c_str());
        CHECK(setloc_write_pointer(io, t, n));
    }
    start();
}
// What must hold after every start, whatever happened before
static void whole(const char *say)
{
    where = say;
    const string h = SetPath(SETF_HOST_CFG).path, m = SetPath(SETF_MENU_CFG).path;
    CHECK(F.count(h) && F[h].d.find("Wizard=done") != string::npos);
    CHECK(F.count(m) != 0 && F.count(SetPath(SETF_NETDRIVES_PW).path) && F[SetPath(SETF_NETDRIVES_PW).path].d == "secret");
    CHECK(F.count(SetPath(SETF_BOOT_CFG).path) != 0);
    static BootCfg c;
    bootcfg_init(&c);
    bootcfg_parse_list(&c, F[m].d.c_str());
    CHECK(c.n == 3 && c.def == 1);
    for (int i = 0; i < c.n; i++) {
        const string p = c.e[i].path;
        CHECK(F.count(p) != 0);
        if (!F.count(p)) { continue; }
        CHECK(F[p].d == string(700 + 300 * (size_t)i, (char)('A' + i)) && c.e[i].size == F[p].d.size() && c.e[i].mtime == F[p].mtime);
        const string d = p.substr(0, p.size() - 4);
        CHECK(F[d + "/roms/kick.rom"].d == string(1100, (char)('r' + i)));
        CHECK(F[d + "/settings.cfg"].d == "[Media]\nMount DF0=" + d + "/disks/a.adf\nHome=/SD/games\n" && F.count(d + "/disks/a.adf"));
        CHECK(F[d + "/configs/auto.cfg"].d == "Mount DF0=ro " + d + "/disks/a.adf\n");
    }
}
// T383 D10: what the progress bar is drawn from
struct Steps { int calls[3], last[3], total[3]; bool back; };
static void count_step(void *ctx, int phase, const char *what, int done, int total)
{
    Steps &s = *(Steps *)ctx;
    s.back = s.back || (s.calls[phase] && done < s.last[phase]) || !what[0] || (total && done >= total);
    s.calls[phase]++; s.last[phase] = done; s.total[phase] = total;
}
static McPlace at(const char *p) { McPlace x; CHECK(mc_volume(env(), p, &x)); return x; }
static bool go(int what, const char *to, McPlan *pl)
{
    McPlace f[4];
    const McEnv e = env();
    const int n = mc_places(e, f, 4);
    return n >= 1 && mc_plan(e, what, f[0], to ? at(to) : f[0], pl) && mc_run(e, pl);
}
// One move, cut after every operation it makes
static void cuts(const char *name, const string &folder, bool in_mc, int what, const char *to, const char *cores_at, const char *settings_at)
{
    static McPlan pl;
    int n = 0;
    bool done = false;
    for (; !done && n < 2000; n++) {
        world(folder, in_mc);
        whole("before");
        left_ops = n;
        done = go(what, to, &pl) && !dead;
        start();
        char w[80];
        snprintf(w, sizeof(w), "%s, cut after %d", name, n);
        whole(w);
        const string g = settings_at;
        if (!done && (F.count("/Flash/trx/settings.move") || string(SetPath(SETF_HOST_CFG).dir) != g || !F.count(string(cores_at) + "/nes.cor"))) {
            const bool ok = go(what, to, &pl);              // the second try ends it
            if (!ok) { printf("  %s: %s\n", w, pl.err); }
            CHECK(ok);
            start();
            whole(w);
        }
        CHECK(string(SetPath(SETF_HOST_CFG).dir) == g && F.count(string(cores_at) + "/nes.cor") && !F.count("/Flash/trx/settings.move"));
        CHECK(!F.count(string(SetPath(SETF_MENU_ROWS).path)));
    }
    CHECK(done);
    mc_delete_old(env(), &pl);
    whole("old place deleted");
    if (what == MCW_ALL) { CHECK(!F.count("/SD" + folder + "/cores") && pl.kept == 0); }
    printf("  %s: %d cuts\n", name, n - 1);
}

int main()
{
    static McPlan pl;
    char o[200];
    int hits;
    setloc_volumes_fn() = vols;
    const char *in = "a=/sd/cores/x.cor|/SD/cores2/y /USB/SD/cores/z x/SD/cores/q\n/SD/cores";
    CHECK(mc_text(in, (int)strlen(in), "/SD/cores", "/USB0/MultiCore/cores", o, sizeof(o), &hits) > 0 && hits == 2);
    CHECK(!strcmp(o, "a=/USB0/MultiCore/cores/x.cor|/SD/cores2/y /USB/SD/cores/z x/SD/cores/q\n/USB0/MultiCore/cores"));
    CHECK(mc_text(in, (int)strlen(in), "/SD/cores", "/USB0/MultiCore/cores", o, 40, &hits) == -1);

    cuts("S12 all to a stick, settings in the flash", "", false, MCW_ALL, "/USB0/MultiCore", "/USB0/MultiCore/cores", "/Flash/trx");
    cuts("S12 all to a stick, settings with it", "/MultiCore", true, MCW_ALL, "/USB0/TRX64/mine", "/USB0/TRX64/mine/cores", "/USB0/TRX64/mine/trx");
    cuts("S13 one folder, settings in the flash", "", false, MCW_ALL, "/SD/MultiCore", "/SD/MultiCore/cores", "/Flash/trx");
    cuts("S13 one folder, settings on the card", "", true, MCW_ALL, "/SD/MultiCore", "/SD/MultiCore/cores", "/SD/MultiCore/trx");
    cuts("S13 another folder, settings on the card", "/MultiCore", true, MCW_ALL, "/SD/A/B", "/SD/A/B/cores", "/SD/A/B/trx");
    cuts("S7 settings to the card", "", false, MCW_TO_FOLDER, 0, "/SD/cores", "/SD/trx");
    cuts("S7 settings to the flash", "/MultiCore", true, MCW_TO_FLASH, 0, "/SD/MultiCore/cores", "/Flash/trx");

    where = "T407 caches";
    {
        static McPlan pl;
        const char *to[2] = { "/USB0/MultiCore", "/SD/A/B" };                // copied to another drive; renamed on the same one
        for (int i = 0; i < 2; i++) {
            world("/MultiCore", true);
            file("/SD/MultiCore/caches/cores.tbl", "TABLE");
            file("/SD/MultiCore/caches/registry.idx", "INDEX");
        file("/SD/MultiCore/caches/romsums.tbl", "SUMS");              // T419 D7
            start();
            CHECK(go(MCW_ALL, to[i], &pl));
            mc_delete_old(env(), &pl);
            start();
            whole("caches");
            CHECK(!F.count(string(to[i]) + "/caches/cores.tbl") && !F.count(string(to[i]) + "/caches/registry.idx"));   // not copied: made again
            CHECK(!F.count("/SD/MultiCore/caches/cores.tbl") && !F.count("/SD/MultiCore/caches/romsums.tbl") && !F.count("/SD/MultiCore/caches") && !F.count("/SD/MultiCore"));
        }
    }
    where = "T383 D10 steps";
    {
        static McPlan pl;
        world("", true);
        for (int i = 0; i < 20; i++) { mk("/SD/cores/x" + std::to_string(i)); }      // more folders than one page of a listing
        file("/SD/txu/host.txu", "HOST");
        int dirs = 0;
        for (Files::iterator i = F.begin(); i != F.end(); ++i) { dirs += i->second.dir && !strcasecmp(up(i->first).c_str(), "/SD/cores"); }
        Steps s;
        memset(&s, 0, sizeof(s));
        McEnv e = env();
        e.ctx = &s;
        e.step = count_step;
        McPlace f[4];
        McTidy t;
        const McPlace to = at("/SD/MultiCore");
        CHECK(mc_places(e, f, 4) >= 1 && mc_plan(e, MCW_ALL, f[0], to, &pl) && pl.rename && mc_run(e, &pl));
        CHECK(s.calls[MCP_SETTINGS] == SETF_COUNT && s.calls[MCP_PATHS] == dirs && s.total[MCP_PATHS] == dirs && dirs > 20);
        CHECK(mc_tidy(e, &f[0], to, true, &t) && t.files >= 1 && s.calls[MCP_TIDY] >= 1 && !s.back);
        start();
        whole("steps");
        printf("T383 steps: %d settings, %d folders, %d files\n", s.calls[0], s.calls[1], s.calls[2]);
    }
    where = "T383 tidy";
    for (int stick = 0; stick < 2; stick++) {
        int cut = 0;
        for (;; cut++) {                                         // the power cut after every write, then the same again
            world(stick ? "" : "/MultiCore", false);
            const McPlace home = at(stick ? "/USB0/MultiCore" : "/SD/MultiCore");
            mk(stick ? "/USB0/MultiCore/cores" : "/SD/MultiCore/cores");
            const string h = stick ? "/USB0/MultiCore" : "/SD/MultiCore";
            file("/SD/patches/prkl.txp", "PATCH"); file("/SD/patches/prkl.source", "url"); file("/SD/patches/mine.doc", "MINE");
            file("/SD/report/20261228-214500.txt", "REP"); file("/SD/report/startlog.txt", "OLD"); file("/SD/report/tax.txt", "TAX"); file("/SD/report/deep/20261228-214501.txt", "DEEP");
            file("/SD/txu/host.txu", "HOST"); file("/Flash/trx/registry.u2a", "REG"); file("/Flash/trx/netdrives.u2a", "NDL");
            file(h + "/report/startlog.txt", "NEW");
            McTidy t;
            CHECK(mc_tidy(env(), 0, home, false, &t) && t.files == 6 && t.kept == 0 && t.flash && F.count("/SD/patches/prkl.txp"));
            left_ops = cut;
            const bool ok = mc_tidy(env(), 0, home, true, &t);
            const bool cutoff = dead;
            left_ops = -1; dead = false;
            for (const char *f : { "patches/prkl.txp", "patches/prkl.source", "report/20261228-214500.txt", "txu/host.txu" }) {
                CHECK(F.count(string("/SD/") + f) || F.count(h + "/" + f));          // at one place at least, and whole there
            }
            CHECK(F.count("/Flash/trx/registry.u2a") || F.count(h + "/cores/apps/registry.u2a"));
            if (cutoff) { mc_tidy(env(), 0, home, true, &t); }
            CHECK(F[h + "/patches/prkl.txp"].d == "PATCH" && F[h + "/patches/prkl.source"].d == "url" && F[h + "/report/20261228-214500.txt"].d == "REP" && F[h + "/txu/host.txu"].d == "HOST");
            CHECK(F[h + "/cores/apps/registry.u2a"].d == "REG" && !F.count("/Flash/trx/registry.u2a") && F.count("/Flash/trx/netdrives.u2a"));
            CHECK(F[h + "/report/startlog.txt"].d == "NEW" && !F.count("/SD/report/startlog.txt") && !F.count("/SD/patches/prkl.txp") && !F.count("/SD/txu"));
            CHECK(F.count("/SD/patches/mine.doc") && F.count("/SD/report/tax.txt") && F.count("/SD/report/deep/20261228-214501.txt"));      // not ours
            CHECK(mc_tidy(env(), 0, home, false, &t) && t.files == 0);
            if (!cutoff) { CHECK(ok); break; }
        }
        printf("T383 tidy %s: %d cuts\n", stick ? "to a stick" : "on the card", cut);
    }
    {
        world("/MultiCore", false);
        const McPlace home = at("/SD/MultiCore");
        file("/SD/patches/prkl.txp", "PATCH"); file("/SD/MultiCore/patches/prkl.txp", "OTHER");
        McTidy t;
        CHECK(!mc_tidy(env(), 0, home, true, &t) && t.kept == 1 && strstr(t.err, "prkl.txp") && F["/SD/patches/prkl.txp"].d == "PATCH" && F["/SD/MultiCore/patches/prkl.txp"].d == "OTHER");
    }
    where = "T383 the folders held during the move";
    {
        static char p[MC_FOLDERS_MAX][SETLOC_PATH_MAX];
        world("/MultiCore", false);
        int n = mc_folders(at("/SD/MultiCore"), at("/USB0/MultiCore"), true, p);
        std::set<string> h(p, p + n);
        CHECK(n <= MC_FOLDERS_MAX && (int)h.size() == n);        // none twice
        for (const char *q : { "/SD/MultiCore/cores", "/SD/MultiCore/trx", "/USB0/MultiCore/cores", "/USB0/MultiCore/cores.new", "/USB0/MultiCore/trx", "/Flash/trx", "/SD/patches", "/SD/report", "/SD/txu", "/SD/MultiCore/patches", "/USB0/txu" }) {
            CHECK(h.count(q));
        }
        n = mc_folders(at("/USB0/A"), at("/SD/B"), true, p);     // a stick and the card, both with folders of their own
        CHECK(n <= MC_FOLDERS_MAX && std::set<string>(p, p + n).count("/SD/txu"));
        printf("T383 held: at most %d folders\n", n);
    }
    where = "S15 use a folder";
    world("/A/B", false);
    McPlace none = at("/SD"), f[4];
    CHECK(mc_places(env(), f, 4) == 0);                     // two levels deep: not found without a pointer
    CHECK(mc_plan(env(), MCW_USE, none, at("/SD/A/B"), &pl) && mc_run(env(), &pl));
    start();
    whole("S15 after the start");
    CHECK(mc_places(env(), f, 4) == 1 && !strcmp(f[0].folder, "/A/B"));
    CHECK(!mc_plan(env(), MCW_USE, none, at("/USB0"), &pl) && pl.err[0]);
    world("", true);                                        // the settings lie on the card: they go with the choice when the folder has none, and the folder's own count when it has some
    file("/USB0/X/cores/a.cor", "a");
    CHECK(go(MCW_USE, "/USB0/X", &pl));
    start();
    whole("S15 settings follow");
    CHECK(!strcmp(SetPath(SETF_HOST_CFG).dir, "/USB0/X/trx"));
    file("/SD/Y/cores/a.cor", "a");
    file("/SD/Y/trx/host.cfg", "its own");
    CHECK(go(MCW_USE, "/SD/Y", &pl));
    start();
    CHECK(F[SetPath(SETF_HOST_CFG).path].d == "its own");

    where = "refusals";
    world("", false);
    fs.room = 5000;
    CHECK(!go(MCW_ALL, "/USB0/MultiCore", &pl) && strstr(pl.err, "room"));
    fs.room = 1u << 30;
    CHECK(!go(MCW_ALL, "/SD", &pl) && !go(MCW_ALL, "/SD/cores/x", &pl) && strstr(pl.err, "inside"));
    file("/USB0/MultiCore/cores/other.cor", "x");
    CHECK(!go(MCW_ALL, "/USB0/MultiCore", &pl) && strstr(pl.err, "already") && F["/USB0/MultiCore/cores/other.cor"].d == "x");
    CHECK(!go(MCW_ALL, "/USB0/0123456789012345678901234567890123456789012345678901234567890123456789012345678", &pl) && strstr(pl.err, "too long"));
    whole("nothing moved");
    bad_medium = true;                                      // the stick keeps other bytes: nothing counts there
    CHECK(!go(MCW_ALL, "/USB0/Z", &pl) && pl.err[0]);
    CHECK(!F.count("/USB0/Z/cores"));
    bad_medium = false;
    start();
    whole("bad stick");
    world("", true);
    bad_medium = true;
    CHECK(!go(MCW_TO_FLASH, 0, &pl));
    bad_medium = false;
    start();
    whole("bad flash");
    CHECK(!strcmp(SetPath(SETF_HOST_CFG).dir, "/SD/trx"));

    world("", true);
    file("/Flash/trx/ui.token", "of long ago");
    bad_file = "netdrives.pw";                              // one file of the settings does not read back: the pointer stays
    CHECK(!go(MCW_TO_FLASH, 0, &pl) && strstr(pl.err, "stay"));
    bad_file = "";
    start();
    whole("one bad file");
    CHECK(!strcmp(SetPath(SETF_HOST_CFG).dir, "/SD/trx"));
    CHECK(go(MCW_TO_FLASH, 0, &pl) && !F.count("/Flash/trx/ui.token"));      // a file of an earlier time does not count again

    where = "delete keeps what was not copied";
    world("", false);
    CHECK(go(MCW_ALL, "/USB0/MultiCore", &pl));
    file("/SD/cores/late.cor", "came after the copy");
    start();
    mc_delete_old(env(), &pl);
    CHECK(pl.kept == 1 && F.count("/SD/cores/late.cor") && !F.count("/SD/cores/nes.cor"));

    where = "a file that changed after the copy stays";
    world("", true);
    CHECK(go(MCW_ALL, "/USB0/MultiCore", &pl));
    F["/SD/cores/nes.cor"].mtime = ++now_t;                 // the same length, another date
    file("/SD/trx/host.cfg", "newer");
    mc_delete_old(env(), &pl);
    CHECK(pl.kept == 2 && F.count("/SD/cores/nes.cor") && F.count("/SD/trx/host.cfg") && !F.count("/SD/cores/c64.cor"));

    where = "a folder that breaks in the middle";
    world("", false);
    bad_dir = "/SD/cores/c64";
    CHECK(!go(MCW_ALL, "/USB0/MultiCore", &pl) && strstr(pl.err, "end") && !F.count("/USB0/MultiCore/cores"));
    CHECK(!go(MCW_ALL, "/SD/MultiCore", &pl) && F.count("/SD/cores/c64.cor"));
    bad_dir = "";
    CHECK(go(MCW_ALL, "/USB0/MultiCore", &pl));
    bad_dir = "/SD/cores/c64";
    mc_delete_old(env(), &pl);
    CHECK(F.count("/SD/cores/c64"));
    bad_dir = "";

    where = "a settings file whose stat fails";
    world("", true);
    bad_stat = SetPath(SETF_HOST_CFG).path;
    CHECK(!go(MCW_TO_FLASH, 0, &pl) && !go(MCW_ALL, "/USB0/MultiCore", &pl));
    bad_stat = "";
    start();
    whole("stat failed");
    CHECK(!strcmp(SetPath(SETF_HOST_CFG).dir, "/SD/trx"));

    where = "a path too long after a rename";
    world("", false);
    file("/SD/cores/c64/" + string(90, 'x') + "/" + string(60, 'y') + ".d64", "d");
    CHECK(!go(MCW_ALL, "/SD/0123456789012345678901234567890123456789", &pl) && strstr(pl.err, "yyy") && F.count("/SD/cores/nes.cor") && !F.count("/Flash/trx/settings.move"));

    where = "a file too large for the medium";
    world("", false);
    most = 1000;
    CHECK(!go(MCW_ALL, "/USB0/MultiCore", &pl) && strstr(pl.err, "Too large") && !F.count("/USB0/MultiCore"));
    CHECK(go(MCW_ALL, "/SD/MultiCore", &pl));               // a rename copies nothing
    most = ~(uint64_t)0;

    where = "settings of another board";
    world("", false);
    file("/SD/trx/host.cfg", "another board");
    CHECK(mc_plan(env(), MCW_TO_FOLDER, at("/SD"), at("/SD"), &pl) && pl.over);

    where = "a person's cores.new";
    world("", false);
    file("/USB0/MultiCore/cores.new/mine.txt", "mine");
    CHECK(!go(MCW_ALL, "/USB0/MultiCore", &pl) && F["/USB0/MultiCore/cores.new/mine.txt"].d == "mine");

    where = "the rename worked, the pointer did not";
    world("", false);
    bad_file = "settings.new";
    CHECK(!go(MCW_ALL, "/SD/MultiCore", &pl) && pl.begun && !pl.switched && strstr(pl.err, "next start"));
    bad_file = "menu.cfg";
    CHECK(mc_resume(env()) == 3 && F.count("/Flash/trx/settings.move"));      // the pointer is written, a path is not: the caller reads the pointer again
    bad_file = "";
    start();
    CHECK(!F.count("/Flash/trx/settings.move") && F.count("/SD/MultiCore/cores/nes.cor"));

    where = "an unfinished copy";
    world("", false);
    left_ops = 12;
    CHECK(!go(MCW_ALL, "/USB0/MultiCore", &pl));
    dead = false; left_ops = -1;
    McPlace un;
    const SetVolume stick = V[1];
    V.pop_back();
    waited = 0;
    McEnv we = env();
    we.wait_ms = [](uint32_t ms) { waited += ms; };
    CHECK(mc_resume(we) == 2 && waited == 0 && mc_unfinished(env(), &un) == -1);
    V.push_back(stick);
    CHECK(mc_unfinished(env(), &un) == 1 && !strcmp(un.vol, "USB0") && F.count("/USB0/MultiCore/cores.new"));
    CHECK(mc_drop_copy(env()) && !F.count("/USB0/MultiCore/cores.new") && !mc_unfinished(env(), &un));
    whole("the copy removed");

    for (const char *to : { "/USB0/MultiCore", "/SD/MultiCore" }) {      // T393 review: hidden files of the cores folder go along, the old place is cleared; a private file stays
        where = "hidden files";
        world("", false);
        file("/SD/cores/.DS_Store", "ds");
        file("/SD/cores/amiga/._kick.rom", "meta " + string("/SD/cores/amiga/x"));
        file("/SD/cores/amiga/.hidden/save", "save");
        const bool other = to[1] == 'U';
        if (other) { file("/SD/cores/nes/trx/netdrives.pw", "pw"); }
        CHECK(go(MCW_ALL, to, &pl));
        const string c = string(to) + "/cores";
        CHECK(F.count(c + "/.DS_Store") && F[c + "/amiga/._kick.rom"].d == "meta /SD/cores/amiga/x" && F[c + "/amiga/.hidden/save"].d == "save");
        mc_delete_old(env(), &pl);
        CHECK(!F.count("/SD/cores/.DS_Store") && !F.count("/SD/cores/amiga") && pl.kept == 0);
        CHECK(other ? F.count("/SD/cores/nes/trx/netdrives.pw") && !F.count(c + "/nes/trx/netdrives.pw") : !F.count("/SD/cores"));
    }

    where = "twins";
    world("", false);
    V[1].serial = 0x11;                                     // the stick is a clone of the card: the pointer names which one
    CHECK(go(MCW_ALL, "/USB0/MultiCore", &pl));
    start();
    CHECK(setloc_state() == SETS_THERE && !strcmp(setloc_root(SETM_USB), "/USB0"));
    whole("twins");
    where = "medium gone";
    world("", true);
    V.erase(V.begin());
    start();
    CHECK(setloc_state() == SETS_MISSING && mc_resume(env()) == 0 && mc_places(env(), f, 4) == 0);
    printf("test_mcmove: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
