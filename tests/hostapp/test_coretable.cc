// T319 S1-S6: the host's core table (host/app/lib/coretable.cc) over a card in RAM that counts the reads of every .cor. The parts of the host read through the
// table with their own functions: the setup itself (host_core_wiz.cc hc_wiz_open and RETURN to its end: wz_cores, read_picture, the ROM tour's cm_rom_list, the
// tour's F8 > Cores and ROMs by host_core_cm.cc hc_cm_open), F8 > Cores and ROMs with the ROM check (cm_scan, hc_cm_open). Happy path and the edges of the spec's
// scenarios; no mutation tests.
//   argv[1] = the record of cores/c128/app/desc.toml, argv[2] = the PET's, argv[3] = tests/hostapp/golden/roms_record.toml's (run.sh makes them)
#include "coretable.h"
#include "romsums.h"
#include "coretouch.h"
#include "wizard.h"
#include "hostshare.h"
#include "hostvideo.h"
#include "host_core_wiz.h"
#include "host_core_cm.h"
#include "host_core.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <map>
#include <set>
#include <string>
#include <vector>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
#define CHECK_STR(a, b) do { std::string _a = (a), _b = (b); if (_a != _b) { printf("FAIL %s:%d \"%s\" vs \"%s\"\n", __FILE__, __LINE__, _a.c_str(), _b.c_str()); fails++; } } while (0)

typedef std::vector<uint8_t> Bytes;

// The card: files with a size and a date, the .cor files' names and records; core_read is the board's one read (hostfs.cc HostCm::core_read), counted per .cor.
struct Card : FoFs, CmFs {
    std::map<std::string, Bytes> files;
    std::map<std::string, uint32_t> mtime;
    std::set<std::string> dirs;
    std::map<std::string, std::string> names;
    std::map<std::string, Bytes> records;
    std::map<std::string, int> reads;                   // core_read per .cor
    std::map<std::string, int> fail;                    // a .cor whose read fails (FAIL_*), as the board's HostCm::core_read returns it
    int direct = 0;                                     // core_name, core_roms, core_setting asked of the card itself (the table passed them through)
    uint32_t clock = 1000;
    void put(const std::string &p, size_t n, int seed = 0)
    {
        Bytes b(n);
        for (size_t i = 0; i < n; i++) b[i] = (uint8_t)((i * 7 + seed) & 0xFF);
        files[p] = b;
        mtime[p] = ++clock;
        for (size_t s = p.find('/', 1); s != std::string::npos; s = p.find('/', s + 1)) dirs.insert(p.substr(0, s));
    }
    void cor(const std::string &p, const std::string &name, const Bytes *rec, size_t n = 3000) { put(p, n); names[p] = name; if (rec) records[p] = *rec; else records.erase(p); }
    void gone(const std::string &p) { files.erase(p); mtime.erase(p); names.erase(p); records.erase(p); }
    int total_reads() { int n = 0; for (auto &kv : reads) n += kv.second; return n; }
    // FoFs (the ROM check hashes ROM files of the same size)
    struct H { std::string path; size_t pos; };
    bool stat(const char *path, FoStat *st)
    {
        if (files.count(path)) { st->dir = false; st->size = files[path].size(); return true; }
        if (dirs.count(path)) { st->dir = true; st->size = 0; return true; }
        return false;
    }
    int dir_entries(const char *) { return 0; }
    bool free_bytes(const char *, uint64_t *) { return false; }
    bool same_volume(const char *, const char *) { return true; }
    void *open_read(const char *path) { if (!files.count(path)) return 0; return new H{ path, 0 }; }
    bool locked = false;                                // a medium that takes no file
    bool core_same(const char *p, uint32_t size, uint32_t m) { return files.count(p) && files[p].size() == size && mtime[p] == m; }
    bool large = false;                                 // T407: the .cor files are cores this host reads (only those are kept in the table's file)
    void *open_write(const char *path) { if (locked) return 0; files[path].clear(); return new H{ path, 0 }; }
    int read(void *hh, void *buf, uint32_t n)
    {
        H *h = (H *)hh;
        Bytes &b = files[h->path];
        size_t k = b.size() - h->pos < n ? b.size() - h->pos : n;
        memcpy(buf, b.data() + h->pos, k);
        h->pos += k;
        return (int)k;
    }
    bool write(void *hh, const void *buf, uint32_t n) { Bytes &b = files[((H *)hh)->path]; b.insert(b.end(), (const uint8_t *)buf, (const uint8_t *)buf + n); return true; }
    bool close(void *hh) { delete (H *)hh; return true; }
    bool remove(const char *) { return false; }
    bool rename(const char *, const char *) { return false; }
    // CmFs
    int list(const char *dir, CmEntry *out, int max)
    {
        std::string d = dir;
        std::map<std::string, CmEntry> found;
        if (d == "/") {
            for (auto &p : dirs) if (p.find('/', 1) == std::string::npos) { CmEntry e; memset(&e, 0, sizeof(e)); strncpy(e.name, p.c_str() + 1, 55); e.dir = true; found[e.name] = e; }
        } else {
            if (!dirs.count(d)) return -1;
            std::string pre = d + "/";
            for (auto &kv : files) {
                if (kv.first.compare(0, pre.size(), pre)) continue;
                std::string rest = kv.first.substr(pre.size());
                size_t sl = rest.find('/');
                CmEntry e; memset(&e, 0, sizeof(e));
                strncpy(e.name, (sl == std::string::npos ? rest : rest.substr(0, sl)).c_str(), 55);
                e.dir = sl != std::string::npos;
                e.size = e.dir ? 0 : kv.second.size();
                e.mtime = e.dir ? 0 : mtime[kv.first];
                found[e.name] = e;
            }
            for (auto &p : dirs) {
                if (p.compare(0, pre.size(), pre)) continue;
                std::string rest = p.substr(pre.size());
                CmEntry e; memset(&e, 0, sizeof(e));
                strncpy(e.name, rest.substr(0, rest.find('/')).c_str(), 55);
                e.dir = true;
                found[e.name] = e;
            }
        }
        int n = 0;
        for (auto &kv : found) if (n < max) out[n++] = kv.second;
        return n;
    }
    bool core_name(const char *p, char *name, int n) { direct++; if (!names.count(p)) return false; snprintf(name, n, "%s", names[p].c_str()); return true; }
    bool core_roms(const char *p, CmRows *out) { direct++; return records.count(p) && cm_rows_from_record(records[p].data(), (uint32_t)records[p].size(), out); }
    bool core_setting(const char *p, const char *k, const char *v, char *s, int sc, char *d, int dc)
    {
        direct++;
        return records.count(p) && cm_setting_from_record(records[p].data(), (uint32_t)records[p].size(), k, v, s, sc, d, dc);
    }
    enum { FAIL_IO = 1, FAIL_RECORD, FAIL_DATE };      // the probe's COR_ERR_IO; record 6 not read after the probe named it; the directory entry not read
    bool core_read(const char *p, CmCoreRead *out)
    {
        reads[p]++;
        out->size = out->mtime = 0;
        out->named = out->roms = out->shared = false;
        out->name[0] = out->store[0] = 0;
        out->rows.n = 0;
        memset(out->share, 0, sizeof(out->share));
        const int f = fail.count(p) ? fail[p] : 0;
        if (!files.count(p) || f == FAIL_IO) return false;
        if (f != FAIL_DATE) {
            out->size = (uint32_t)files[p].size();
            out->mtime = mtime[p];
        }
        out->named = names.count(p) && !names[p].empty();
        snprintf(out->name, sizeof(out->name), "%s", out->named ? names[p].c_str() : "");
        if (f == FAIL_RECORD) return false;             // the probe's name for this ask; the shared settings are asked of the .cor
        out->shared = true;
        out->large = large;
        if (records.count(p)) cm_read_record(records[p].data(), (uint32_t)records[p].size(), out);
        return f != FAIL_DATE;
    }
};

// F8 > Cores and ROMs and the setup hand the scan a CmFs that shows its steps (host_core_cm.cc ProgressFs, host_core_wiz.cc ProgressCm): the same forwarding
struct Steps : CmFs {
    CmFs &in;
    std::vector<std::string> seen;                      // "Reading cores:done/total:file"
    explicit Steps(CmFs &i) : in(i) { }
    int list(const char *d, CmEntry *o, int m) { return in.list(d, o, m); }
    bool dir_exists(const char *d) { return in.dir_exists(d); }
    bool core_name(const char *p, char *n, int c) { return in.core_name(p, n, c); }
    bool core_roms(const char *p, CmRows *o) { return in.core_roms(p, o); }
    bool core_setting(const char *p, const char *k, const char *v, char *s, int sc, char *d, int dc) { return in.core_setting(p, k, v, s, sc, d, dc); }
    bool core_read(const char *p, CmCoreRead *o) { return in.core_read(p, o); }
    bool core_known(const char *p, const char *k = 0, const char *v = 0) { return in.core_known(p, k, v); }
    bool progress(const char *what, int done, int total, const char *file)
    {
        if (!strcmp(what, "Reading cores")) {
            char b[160];
            snprintf(b, sizeof(b), "%s:%d/%d:%s", what, done, total, file);
            seen.push_back(b);
        }
        return false;
    }
    int reading() { int n = (int)seen.size(); seen.clear(); return n; }
};

static Card *g_card;
FoFs *hostfs_fo(void) { return g_card; }
CmFs *hostfs_cm(void) { return g_card; }               // host_cores()'s real CmFs (coretable.cc); this test makes its own tables

// What the setup's path and F8 > Cores and ROMs link but never call here: the screen's view context (a coach panel's key names), F8's rows of the settings page
// (a do step's key that ran), F8's cleanup and its byte counts (the page's text)
int hc_ui_view_ctx(void) { return HCX_WIZARD; }
int hc_set_kinds(int *) { return 0; }
void hc_fo_cores_delete(const HcFlowEnv &, const CmReport &, CmDelete *out, char *msg, int cap, int *tone) { memset(out, 0, sizeof(*out)); snprintf(msg, cap, "-"); *tone = 0; }
void ui_size_text(char *out, int cap, uint64_t n) { snprintf(out, (size_t)cap, "%llu B", (unsigned long long)n); }

static bool slurp(const char *path, Bytes *out)
{
    FILE *f = fopen(path, "rb");
    if (!f) return false;
    uint8_t b[4096];
    size_t n;
    while ((n = fread(b, 1, sizeof(b), f)) > 0) out->insert(out->end(), b, b + n);
    fclose(f);
    return true;
}

// ---- the setup as the board runs it ------------------------------------------------------------------------------------------------------------------------
// hostui.cc wiz_env_ref hands the wizard the table (host_cores()) and the card; no flow or tour file is on it, so the built-in ones run (System Mode, folders, the
// tours of the folders, the ROMs and the boot menu). A tour step's `goto` set.cores_open brings up F8 > Cores and ROMs with hc_cm_open, as host_core_ui.cc
// hc_ui_wiz_go does (once: the page stays up for the tour's other steps); the other views read no .cor. The progress callbacks count the "Reading cores" steps:
// the wizard's by the page the key brought up, F8's apart.
extern HvState stub_hv_state_data;                      // hostcore_stubs.cc
struct WizRun {
    CmFs *cm = 0;
    FoFs *fo = 0;
    bool cm_up = false;
    int counted = 0;                                    // the wizard's steps while the key in hand runs
    std::map<std::string, int> by_page;                 // ... by the title of the page the key brought up
    int f8 = 0;                                         // F8 > Cores and ROMs (hc_cm_open)
    int keys = 0;
    bool picture_seen = false;                          // the System Mode page was up with a row of a core
    std::string picture_row;
};
static WizRun g_run;
static bool run_progress(void *, const char *what, int, int, const char *) { g_run.counted += !strcmp(what, "Reading cores"); return false; }
int hostops_board(const char *, char *, int, const char *, const char *, const char *, const char *) { return -1; }      // nothing is deleted here
static bool run_cm_progress(void *, const char *what, int, int, const char *) { g_run.f8 += !strcmp(what, "Reading cores"); return false; }
static bool run_go(void *, const char *name)
{
    if (strcmp(name, "set.cores_open")) return true;
    if (!g_run.cm_up) {
        HcCmEnv e;
        memset(&e, 0, sizeof(e));
        e.cm = g_run.cm;
        e.fo = g_run.fo;
        e.progress = run_cm_progress;
        g_run.cm_up = hc_cm_open(e);
    }
    return g_run.cm_up;
}
static std::string g_flow;                              // a flow file on the card ("": none, the built-in flow runs)
static int run_load(void *, const char *path, char *buf, int cap)
{
    if (g_flow.empty() || strcmp(path, WZ_FLOW_PATH)) return -1;
    const int n = (int)g_flow.size() < cap ? (int)g_flow.size() : cap;
    memcpy(buf, g_flow.data(), (size_t)n);
    return n;
}
static bool run_host_get(const char *section, const char *item, char *out, int cap)
{
    if (strcmp(section, "Video") || strcmp(item, "System")) return false;
    snprintf(out, cap, "PAL 50 Hz");                    // the host's System: the cores' PAL (hostshare.h), the second question of read_picture
    return true;
}
static bool run_host_set(const char *, const char *, const char *) { return true; }

// The whole run, RETURN by RETURN until it ends. The title of a page is "Setup n/N - <step>": the step's title is the key of by_page.
static void run_setup(CmFs &table, FoFs &fo)
{
    g_run = WizRun();
    g_run.cm = &table;
    g_run.fo = &fo;
    HcWizEnv env;
    memset(&env, 0, sizeof(env));
    env.cm = &table;
    env.fo = &fo;
    env.load = run_load;
    env.go = run_go;
    env.progress = run_progress;
    env.host_get = run_host_get;
    env.host_set = run_host_set;
    hc_wiz_env(&env);
    stub_hv_state_data.have_edid = true;                // a screen without 50 Hz: the System Mode step is shown
    stub_hv_state_data.mask = 0x0038;
    static HcWizView v;
    auto page = [&]() {
        hc_wiz_view(&v, HC_WIZ_ROWS, 0);
        const char *t = strstr(v.title, " - ");
        std::string title = t ? t + 3 : v.title;
        g_run.by_page[title] += g_run.counted;
        g_run.counted = 0;
        if (title == "System Mode" && !g_run.picture_seen && v.nrows > 2) {
            g_run.picture_seen = true;
            g_run.picture_row = std::string(v.row[0].a) + " | " + v.row[0].b;
        }
    };
    hc_wiz_open(TO_HAND);
    page();
    for (; hc_wiz_is_open() && g_run.keys < 80; g_run.keys++) {
        hc_wiz_key(HCA_WIZ_NEXT);
        if (hc_wiz_is_open()) page();
    }
    hc_cm_close();
}

// T358 D19: the question whether the settings leave the flash, as the page the person sees
static struct { bool offer, over, several; const char *why; int yes, no; } g_mq;
static bool mq_offer(void *, HcMoveOffer *o)
{
    memset(o, 0, sizeof(*o));
    snprintf(o->where, sizeof(o->where), "%s", g_mq.several ? "" : "SD card");
    o->card = true;
    o->over = g_mq.over;
    o->several = g_mq.several;
    return g_mq.offer;
}
static const char *mq_answer(void *, bool yes)
{
    if (yes && g_mq.why) return g_mq.why;
    (yes ? g_mq.yes : g_mq.no)++;
    return 0;
}
static void test_move_question(CmFs &table, FoFs &fo)
{
    HcWizEnv env;
    memset(&env, 0, sizeof(env));
    env.cm = &table;
    env.fo = &fo;
    env.load = run_load;
    env.go = run_go;
    env.progress = run_progress;
    env.move_offer = mq_offer;
    env.move_answer = mq_answer;
    hc_wiz_env(&env);
    static HcWizView v;
    auto look = [&]() { hc_wiz_view(&v, HC_WIZ_ROWS, 0); };
    auto start = [&](bool offer, bool over, bool several) { g_mq = { offer, over, several, 0, 0, 0 }; hc_wiz_open(TO_UPDATE); look(); };
    start(false, false, false);                              // nothing to ask: the flow as it was
    CHECK(strstr(v.title, "Update 1/3") && !hc_wiz_asks_move());
    hc_wiz_close();
    CHECK(!hc_wiz_open_move() && !hc_wiz_is_open());
    start(true, false, false);                               // the page before the last one; RETURN alone leaves everything as it is
    CHECK(strstr(v.title, "Update 1/4") && hc_wiz_asks_move());
    hc_wiz_key(HCA_WIZ_NEXT);
    hc_wiz_key(HCA_WIZ_NEXT);
    look();
    CHECK(!strcmp(v.title, "Update 3/4 - Your settings") && v.nrows == 2 && !v.row[0].sel && v.row[1].sel && !strcmp(v.row[0].a, "Move them to the SD card") && !v.foot1[0]);
    CHECK(strstr(v.text, "MultiCore folder on the SD card") && strstr(v.text, "passwords") && strstr(v.text, "restarts") && g_mq.no == 0);
    hc_wiz_key(HCA_WIZ_NEXT);
    look();
    CHECK(strstr(v.title, "Update 4/4") && g_mq.no == 1 && g_mq.yes == 0);
    hc_wiz_key(HCA_WIZ_NEXT);
    CHECK(!hc_wiz_is_open());
    start(true, true, false);                                // yes: refused now (the page says why and stays), then it runs and the pages end
    hc_wiz_key(HCA_WIZ_NEXT);
    hc_wiz_key(HCA_WIZ_NEXT);
    hc_wiz_key(HCA_CURSOR_UP);
    g_mq.why = "Busy (boot check): try again later";
    hc_wiz_key(HCA_WIZ_NEXT);
    look();
    CHECK(hc_wiz_is_open() && !strcmp(v.note, g_mq.why) && strstr(v.foot1, "replaces") && g_mq.yes == 0 && strstr(v.keys, "moves and restarts"));
    g_mq.why = 0;
    hc_wiz_key(HCA_WIZ_NEXT);
    CHECK(!hc_wiz_is_open() && g_mq.yes == 1 && g_mq.no == 0);
    start(true, false, false);                               // the pages ended before it: not an answer
    hc_wiz_key(HCA_BACK);
    CHECK(!hc_wiz_is_open() && g_mq.no == 0 && g_mq.yes == 0);
    g_mq.several = true;                                     // by itself, at a later start; <- on it is a no
    CHECK(hc_wiz_open_move() && hc_wiz_asks_move());
    look();
    CHECK(!strcmp(v.title, "Your settings") && !strstr(v.keys, "Setup") && !strcmp(v.row[0].a, "Move them") && strstr(v.text, "you choose"));
    hc_wiz_key(HCA_BACK);
    CHECK(!hc_wiz_is_open() && g_mq.no == 1);
    hc_wiz_open(TO_HAND);                                    // F8 > Setup never asks
    CHECK(!hc_wiz_asks_move());
    hc_wiz_close();
    printf("T358 D19: the question about the settings: page 3 of 4, Leave selected, RETURN alone is a no, yes runs the move, a busy flash is said, ended before it is no answer\n");
}

// F8 > Cores and ROMs opened by itself (hostui.cc cm_env_ref: the table): its "Reading cores" steps
static int open_f8(CmFs &table, FoFs &fo)
{
    HcCmEnv e;
    memset(&e, 0, sizeof(e));
    e.cm = &table;
    e.fo = &fo;
    e.progress = run_cm_progress;
    const int f0 = g_run.f8;
    CHECK(hc_cm_open(e) && hc_cm_lines() > 0);
    hc_cm_close();
    return g_run.f8 - f0;
}

static bool same_rows(const CmRows &a, const CmRows &b)
{
    if (a.n != b.n) return false;
    for (int i = 0; i < a.n; i++) {
        if (strcmp(a.req[i].role, b.req[i].role) || strcmp(a.req[i].names, b.req[i].names) || a.req[i].flags != b.req[i].flags || a.req[i].set != b.req[i].set ||
            memcmp(a.req[i].sizes, b.req[i].sizes, sizeof(a.req[i].sizes)) || strcmp(a.req[i].core, b.req[i].core) || strcmp(a.req[i].folder, b.req[i].folder)) return false;
    }
    return true;
}

static void card_setup(Card &c, const Bytes &c128, const Bytes &pet, const Bytes &roms4)
{
    rom_sums().clear();
    c.cor("/SD/cores/c128.cor", "Commodore 128", &c128);
    c.put("/SD/cores/c128/roms/basic.bin", 16384, 1);
    c.put("/SD/cores/c128/saves/a.sav", 100);
    c.cor("/SD/cores/pet.cor", "Commodore PET", &pet);
    c.put("/SD/cores/pet/roms/basic-4.bin", 8192, 2);
    c.cor("/SD/cores/trx.cor", "TRX test", &roms4);
    c.put("/SD/cores/trx/roms/x.rom", 16384, 1);         // the same bytes as c128's basic.bin: the ROM check compares them
    c.cor("/SD/cores/plain.cor", "Plain", 0);           // no record 6
    c.dirs.insert("/SD/cores/plain");
    c.cor("/USB0/cores/c128.cor", "Commodore 128", &c128);
    c.dirs.insert("/Flash");
}

int main(int argc, char **argv)
{
    if (argc < 4) {
        printf("usage: test_coretable c128.bin pet.bin roms4.bin\n");
        return 2;
    }
    Bytes c128, pet, roms4;
    CHECK(slurp(argv[1], &c128) && slurp(argv[2], &pet) && slurp(argv[3], &roms4));
    static CmRomList rl;
    static CmReport rep;
    static WzCore wz[WZ_CORES];
    const char *const cors[5] = { "/SD/cores/c128.cor", "/SD/cores/pet.cor", "/SD/cores/trx.cor", "/SD/cores/plain.cor", "/USB0/cores/c128.cor" };

    {   // S1: the table is filled by the first part that reads the cores; one read per .cor answers its name, its ROM rows and the shared setting as the card does
        Card c;
        card_setup(c, c128, pet, roms4);
        g_card = &c;
        CoreTable t(c);
        CHECK(t.entries() == 0 && c.total_reads() == 0);                 // made: nothing read (the host's start makes no table read)
        CHECK(cm_rom_list(t, &rl));
        CHECK(rl.n == 5 && rl.found == 5 && t.entries() == 5);
        for (int i = 0; i < 5; i++) CHECK(c.reads[cors[i]] == 1);
        CHECK(c.direct == 0);
        printf("T319 S1: cm_rom_list over 5 .cor: reads per .cor %d %d %d %d %d, asked of the card directly %d, entries %d\n", c.reads[cors[0]], c.reads[cors[1]],
               c.reads[cors[2]], c.reads[cors[3]], c.reads[cors[4]], c.direct, t.entries());
        // the answers are the card's own (each asked of the card directly, then compared)
        static CmRows a, b;
        for (int i = 0; i < 5; i++) {
            char n1[48] = "", n2[48] = "";
            bool k1 = t.core_name(cors[i], n1, sizeof(n1)), k2 = c.core_name(cors[i], n2, sizeof(n2));
            CHECK(k1 == k2 && !strcmp(n1, n2));
            k1 = t.core_roms(cors[i], &a);
            k2 = c.core_roms(cors[i], &b);
            CHECK(k1 == k2 && (!k1 || same_rows(a, b)));
            int nrow;
            const HostShare *hs = hostshare_table(&nrow);
            for (int v = 0; v < hs[0].nv; v++) {
                char s1[48] = "?", d1[24] = "?", s2[48] = "?", d2[24] = "?";
                k1 = t.core_setting(cors[i], "System Mode", hs[0].v[v].core, s1, sizeof(s1), d1, sizeof(d1));
                k2 = c.core_setting(cors[i], "System Mode", hs[0].v[v].core, s2, sizeof(s2), d2, sizeof(d2));
                CHECK(k1 == k2 && (!k1 || (!strcmp(s1, s2) && !strcmp(d1, d2))));
            }
        }
        for (int i = 0; i < 5; i++) CHECK(c.reads[cors[i]] == 1);       // the comparison read nothing more through the table
        char s1[48], d1[24];
        CHECK(t.core_setting(cors[0], "System Mode", "PAL-60", s1, sizeof(s1), d1, sizeof(d1)));
        printf("T319 S1: c128 System Mode PAL-60: store \"%s\", default \"%s\"; rows %d (c128), %d (pet), %d (trx)\n", s1, d1,
               (t.core_roms(cors[0], &a), a.n), (t.core_roms(cors[1], &a), a.n), (t.core_roms(cors[2], &a), a.n));
        int before = c.direct;                                            // a setting the host does not share is asked of the .cor (spec §5)
        CHECK(t.core_setting(cors[0], "ROM set", "JiffyDOS", s1, sizeof(s1), d1, sizeof(d1)) == c.core_setting(cors[0], "ROM set", "JiffyDOS", s1, sizeof(s1), d1, sizeof(d1)));
        CHECK(c.direct == before + 2);
        CHECK(!t.core_known("/SD/c128.cor") && !t.core_known("/SD/cores/sub/x.cor") && t.core_known("/sd/CORES/C128.COR"));
    }

    {   // S2: one whole setup run (its start, System Mode, folders, the ROM tour with F8 > Cores and ROMs and its ROM check) and the F8 page opened again
        Card c;
        card_setup(c, c128, pet, roms4);
        g_card = &c;
        CoreTable t(c);
        run_setup(t, c);
        const int pic = g_run.by_page["System Mode"], rom = g_run.by_page["ROMs"], f8 = g_run.f8;
        int other = 0;
        for (auto &kv : g_run.by_page) other += kv.first == "System Mode" || kv.first == "ROMs" ? 0 : kv.second;
        CHECK(!hc_wiz_is_open() && g_run.keys > 6 && g_run.cm_up);        // the run ended by RETURN, its ROM tour brought up the page
        CHECK(g_run.picture_seen && g_run.picture_row.find("Commodore 128 | System Mode: PAL") == 0);   // read_picture's answers: the host's value, the core takes it
        CHECK(pic == 5 && rom == 0 && f8 == 0 && other == 0);
        const int again = open_f8(t, c);                                   // the page opened again
        for (int i = 0; i < 5; i++) CHECK(c.reads[cors[i]] == 1);
        CHECK(c.direct == 0 && again == 0);
        printf("T319 S2: setup run (hc_wiz_open, %d keys) + F8 page again: reads per .cor %d %d %d %d %d (direct %d); Reading cores steps: System Mode %d, ROM tour %d, "
               "F8 in the tour %d, F8 again %d; System Mode row \"%s\"\n", g_run.keys, c.reads[cors[0]], c.reads[cors[1]], c.reads[cors[2]], c.reads[cors[3]], c.reads[cors[4]],
               c.direct, pic, rom, f8, again, g_run.picture_row.c_str());
        Card c2;                                                         // the same over a table with nothing read: the scan's steps are the cores read
        card_setup(c2, c128, pet, roms4);
        CoreTable t2(c2);
        Steps s2(t2);
        CHECK(cm_scan(s2, c2, &rep) && s2.reading() == 5 && cm_scan(s2, c2, &rep) && s2.reading() == 0 && c2.total_reads() == 5);
    }

    {
        Card c;
        card_setup(c, c128, pet, roms4);
        g_card = &c;
        CoreTable t(c);
        test_move_question(t, c);
    }

    {   // finding 2 (review 2026-12-17): a flow step with a setting the host does not share is read from the .cor at every ask, so each core is a step
        Card c;
        card_setup(c, c128, pet, roms4);
        g_card = &c;
        CoreTable t(c);
        CHECK(cm_rom_list(t, &rl) && t.entries() == 5);
        CHECK(t.core_known(cors[0]) && t.core_known(cors[0], "System Mode", "PAL-60") && t.core_known(cors[0], "system mode", "ntsc"));
        CHECK(!t.core_known(cors[0], "ROM set", "JiffyDOS") && !t.core_known(cors[0], "System Mode", "SECAM") && !t.core_known("/SD/cores/none.cor", "System Mode", "PAL"));
        CHECK(t.core_known(cors[3], "System Mode", "PAL"));                // no record 6: answered from the entry (no shared setting), not read again
        g_flow = "occasion = [\"hand\"]\n\n[[step]]\ntype = \"picture\"\ntitle = \"Other\"\nsetting = \"ROM set\"\nvalue = \"JiffyDOS\"\n"
                 "yes = \"Set it\"\nno = \"Leave it\"\ntext = [\"A setting the host does not share.\"]\n";
        const int r0 = c.total_reads(), d0 = c.direct;
        run_setup(t, c);                                                  // the wizard's picture step with that setting: every core is a step again
        g_flow.clear();
        const int other = g_run.by_page["Other"];
        CHECK(other == 5 && c.total_reads() == r0 && c.direct >= d0 + 5);
        printf("T319 finding 2: core_known with the question: System Mode PAL-60 yes, ROM set no, a value the row does not map no; a flow step with ROM set: "
               "%d Reading cores steps for 5 held cores (asked of the card %d times)\n", other, c.direct - d0);
    }

    {   // S3: a .cor whose size or date changed, a new one, a removed one: the next part re-reads only that entry
        Card c;
        card_setup(c, c128, pet, roms4);
        g_card = &c;
        CoreTable t(c);
        Steps st(t);
        CHECK(cm_scan(st, c, &rep) && st.reading() == 5 && c.total_reads() == 5);
        c.cor("/SD/cores/pet.cor", "Commodore PET 2", &pet, 3100);       // replaced (FTP): another size
        CHECK(cm_scan(st, c, &rep));
        CHECK(st.reading() == 1 && c.reads[cors[1]] == 2 && c.total_reads() == 6);
        bool renamed = false;
        for (int i = 0; i < rep.ncores; i++) renamed = renamed || (!strcmp(rep.core[i].file, "pet.cor") && !strcmp(rep.core[i].medium, "SD") && !strcmp(rep.core[i].name, "Commodore PET 2"));
        CHECK(renamed);
        c.mtime["/SD/cores/plain.cor"] = ++c.clock;                       // the same size, another date
        CHECK(cm_rom_list(st, &rl) && st.reading() == 1 && c.reads[cors[3]] == 2 && c.total_reads() == 7);
        c.cor("/SD/cores/new.cor", "New", 0);                             // a new .cor
        CHECK(cm_scan(st, c, &rep) && st.reading() == 1 && c.reads["/SD/cores/new.cor"] == 1 && c.total_reads() == 8 && t.entries() == 6);
        c.gone("/SD/cores/trx.cor");                                      // a removed .cor: its entry goes, nothing is opened
        CHECK(cm_scan(st, c, &rep) && st.reading() == 0 && c.total_reads() == 8 && t.entries() == 5 && !t.core_known(cors[2]));
        c.dirs.erase("/USB0"); c.dirs.erase("/USB0/cores"); c.gone(cors[4]);   // the stick is taken out: not listed, its entry waits for it (T407 E7)
        CHECK(cm_scan(st, c, &rep) && t.entries() == 5 && c.total_reads() == 8);
        for (int i = 0; i < rep.ncores; i++) CHECK(strcmp(rep.core[i].medium, "USB0"));
        CHECK(c.reads[cors[0]] == 1);                                     // c128 on SD: read once in all of it
        printf("T319 S3: changed size, changed date, new, removed, stick out: reads %d in all (5 + 3), c128 read %d time(s), entries %d\n", c.total_reads(), c.reads[cors[0]],
               t.entries());
    }

    {   // S4: the host's own actions (coretouch.h): the entry is read again at once, or dropped; a folder drops what is below it
        Card c;
        card_setup(c, c128, pet, roms4);
        g_card = &c;
        CoreTable t(c);
        CHECK(cm_rom_list(t, &rl) && c.total_reads() == 5);
        c.cor("/SD/cores/c128.cor", "C128 converted", &c128, 3000);        // the same size, written by the host (a convert or a copy with replace)
        core_touched("/SD/cores/c128.cor");                               // the hook the table put in
        const int at_once = c.reads[cors[0]];
        CHECK(at_once == 2);                                              // read again at once
        char nm[48];
        CHECK(t.core_name(cors[0], nm, sizeof(nm)) && !strcmp(nm, "C128 converted") && c.reads[cors[0]] == 2);
        c.gone("/SD/cores/pet.cor");                                      // a delete
        core_touched("/SD/cores/pet.cor");
        CHECK(!t.core_known(cors[1]) && c.reads[cors[1]] == 2);            // tried once, gone: dropped
        c.cor("/SD/cores/copied.cor", "Copied", 0);                       // a copy of a .cor the table has not read: read when a part asks
        core_touched("/SD/cores/copied.cor");
        CHECK(c.reads["/SD/cores/copied.cor"] == 0 && !t.core_known("/SD/cores/copied.cor"));
        core_touched("/SD/cores");                                        // a folder (a delete of cores/, an unzip next to it)
        CHECK(!t.core_known(cors[0]) && !t.core_known(cors[2]) && !t.core_known(cors[3]) && t.core_known(cors[4]));
        core_touched("/USB0/cores/c128.cor.part");                         // the convert's part file: nothing
        CHECK(t.core_known(cors[4]));
        core_touched("/USB0");                                            // an unzip at the stick's root
        CHECK(t.entries() == 0);
        int before = c.total_reads();
        CHECK(cm_rom_list(t, &rl) && c.total_reads() == before + 5);       // SD: c128, trx, plain, copied; USB0: c128
        printf("T319 S4: touched .cor read again at once (read %d times then), deleted dropped, a folder drops what is below it, the next list read %d\n",
               at_once, c.total_reads() - before);
    }

    {   // S5: a start of F8 > Setup lists the cores (wz_cores) through the table: what changed is dropped there and read again by the next step, the rest is not
        Card c;
        card_setup(c, c128, pet, roms4);
        g_card = &c;
        CoreTable t(c);
        Steps st(t);
        CHECK(cm_scan(st, c, &rep) && st.reading() == 5 && c.total_reads() == 5);
        c.mtime["/SD/cores/trx.cor"] = ++c.clock;
        c.cor("/USB0/cores/vc20.cor", "VIC-20", 0);
        int found = 0;
        int n = wz_cores(st, wz, WZ_CORES, &found);                      // what the setup's start does (hc_wiz_open)
        CHECK(n == 6 && !t.core_known(cors[2]) && t.core_known(cors[0]) && t.core_known(cors[1]) && t.core_known(cors[3]) && t.core_known(cors[4]));
        run_setup(t, c);                                                  // the setup starts and runs to its end
        const int steps = g_run.by_page["System Mode"];
        CHECK(steps == 2 && g_run.by_page["ROMs"] == 0 && g_run.f8 == 0 && c.reads[cors[2]] == 2 && c.reads["/USB0/cores/vc20.cor"] == 1 && c.total_reads() == 7);
        printf("T319 S5: setup start after a date change and a new .cor: %d steps, reads %d in all (5 + 2)\n", steps, c.total_reads());
    }

    {   // findings 3, 4, 5 (review 2026-12-17): a read the reader says not to keep (core_read false) is not kept; it answers this ask, the next ask reads again
        Card c;
        card_setup(c, c128, pet, roms4);
        g_card = &c;
        CoreTable t(c);
        c.fail[cors[0]] = Card::FAIL_RECORD;                              // record 6 not read after the probe named the .cor
        c.fail[cors[1]] = Card::FAIL_IO;                                  // the probe's read failed
        c.fail[cors[2]] = Card::FAIL_DATE;                                // the directory entry not read: a later change could not be told
        static CmRows rows;
        char nm[48] = "", s1[48], d1[24];
        CHECK(t.core_name(cors[0], nm, sizeof(nm)) && !strcmp(nm, "Commodore 128") && !t.core_known(cors[0]));   // the probe's name answers (T318: the
        CHECK(!t.core_roms(cors[0], &rows) && c.reads[cors[0]] == 2);    // compiled table by that name); the ROM rows are asked again: not read
        const int d0 = c.direct;
        t.core_setting(cors[0], "System Mode", "PAL", s1, sizeof(s1), d1, sizeof(d1));
        CHECK(c.reads[cors[0]] == 3 && c.direct == d0 + 1);              // the shared setting of a read that did not give it: the .cor answers
        CHECK(!t.core_name(cors[1], nm, sizeof(nm)) && !t.core_known(cors[1]) && !t.core_name(cors[1], nm, sizeof(nm)) && c.reads[cors[1]] == 2);
        CHECK(t.core_roms(cors[2], &rows) && rows.n > 0 && !t.core_known(cors[2]) && c.reads[cors[2]] == 1);   // the answers are right, nothing is kept
        CHECK(t.entries() == 0);
        c.fail.clear();                                                    // the next ask after the failure has gone: read once and kept
        CHECK(cm_rom_list(t, &rl) && t.entries() == 5 && c.reads[cors[0]] == 4 && c.reads[cors[1]] == 3 && c.reads[cors[2]] == 2);
        CHECK(cm_rom_list(t, &rl) && c.reads[cors[0]] == 4 && c.reads[cors[1]] == 3 && c.reads[cors[2]] == 2);
        printf("T319 findings 3-5: a failed read is not kept (record: the probe's name answers, I/O: nothing, no date: the answers, unkept); after it, read once and kept\n");
    }

    {   // the pool of the ROM rows: a drop moves the rows above it down, the others' answers stay; a read whose rows do not fit is answered, not kept
        Card c;
        card_setup(c, c128, pet, roms4);
        g_card = &c;
        CoreTable t(c);
        CHECK(cm_rom_list(t, &rl) && t.entries() == 5);
        static CmRows a, b;
        c.gone("/SD/cores/c128.cor");                                     // the first one read: its rows are at the bottom of the pool
        core_touched("/SD/cores/c128.cor");
        CHECK(!t.core_known(cors[0]) && t.entries() == 4);
        CHECK(t.core_roms(cors[1], &a) && c.core_roms(cors[1], &b) && same_rows(a, b));   // pet's rows moved down, the same as the card's
        CHECK(t.core_roms(cors[2], &a) && c.core_roms(cors[2], &b) && same_rows(a, b));
        CHECK(t.core_roms(cors[4], &a) && c.core_roms(cors[4], &b) && same_rows(a, b));
        int r0 = c.total_reads();
        for (int i = 0; i < 40; i++) {                                    // more cores with rows than the pool holds
            char p[CM_PATH];
            snprintf(p, sizeof(p), "/SD/cores/m%02d.cor", i);
            c.cor(p, "Many", &pet);
            CHECK(t.core_roms(p, &a) && a.n > 0);
        }
        int kept = 0;                                                     // an entry without room for its ROM rows is kept without them (T407)
        for (int i = 0; i < 40; i++) {
            char m[CM_PATH];
            snprintf(m, sizeof(m), "/SD/cores/m%02d.cor", i);
            kept += t.core_known(m);
        }
        CHECK(kept > 0 && kept < 40 && t.entries() == 44 && c.total_reads() == r0 + 40);
        char p[CM_PATH];
        snprintf(p, sizeof(p), "/SD/cores/m%02d.cor", 39);                // the last one did not fit: answered, read again at the next ask
        const int direct = c.direct;
        CHECK(!t.core_known(p) && t.core_roms(p, &a) && a.n > 0 && c.reads[p] == 1 && c.direct == direct + 1);
        printf("T319 pool: a drop keeps the others' rows; the rows of %d of 40 cores in CT_POOL %d bytes, the rest are read at every ask of their rows\n", kept, CT_POOL);
    }

    {   // T407 S7, S9: the table is a file: written, read again without one read of a .cor; damaged, of another format, missing or not writable: done without
        Card c;
        card_setup(c, c128, pet, roms4);
        g_card = &c;
        c.large = true;
        Card d;
        const std::string T = "/SD/MultiCore/caches/cores.tbl";
        d.dirs.insert("/SD"); d.dirs.insert("/SD/MultiCore"); d.dirs.insert("/SD/MultiCore/caches");
        {
            CoreTable t(c);
            RcCor r;
            for (int i = 0; i < 5; i++) t.rc_row(cors[i], 10 + i, 100 + i, true, &r);
            t.save(d, T.c_str());
        }
        const Bytes good = d.files[T];
        CHECK(!good.empty());
        {
            CoreTable t(c);
            t.load(d, T.c_str());
            CHECK(t.entries() > 0);
        }
        for (int k = 0; k < 3; k++) {
            d.files[T] = good;
            if (k == 0) d.files[T][good.size() / 2] ^= 1;
            if (k == 1) d.files[T][8] ^= 1;                              // the format number
            if (k == 2) d.files.erase(T);
            CoreTable t(c);
            t.load(d, T.c_str());
            CHECK(t.entries() == 0);
        }
        CoreTable t(c);
        RcCor r;
        t.rc_row(cors[0], 10, 100, true, &r);
        d.files.erase(T);
        d.locked = true;
        t.save(d, T.c_str());
        CHECK(!d.files.count(T) && t.entries() == 1);
        printf("T407 S9 PASS: the core table's file: read back; a changed byte, another format or no file gives an empty table; a medium that takes no file is done without\n");
    }

    static Card host_card;                // the one host table is over it for the rest of the program
    {   // the host's table (host_cores) is one, over hostfs_cm(); the newest table is the one the hook reaches
        Card &c = host_card;
        card_setup(c, c128, pet, roms4);
        g_card = &c;
        CmFs *h = host_cores();
        CHECK(h && h == host_cores());
        CHECK(cm_rom_list(*h, &rl) && c.total_reads() == 5 && ((CoreTable *)h)->entries() == 5);
        c.cor("/SD/cores/pet.cor", "PET touched", &pet);
        core_touched("/SD/cores/pet.cor");
        CHECK(c.reads[cors[1]] == 2);
    }

    // S6: the RAM of the table, from the struct sizes
    {
        static CmCoreRead r;
        uint16_t lens[3] = { 0, 0, 0 };
        const Bytes *recs[3] = { &c128, &pet, &roms4 };
        for (int i = 0; i < 3; i++) {
            cm_read_record(recs[i]->data(), (uint32_t)recs[i]->size(), &r);
            size_t n = 0;
            for (int k = 0; k < r.rows.n; k++) n += 20 + strlen(r.rows.role[k]) + 1 + strlen(r.rows.names[k]) + 1;
            lens[i] = (uint16_t)n;
        }
        printf("T319 S6: sizeof(CmEntry) %d, sizeof(CtEntry) %d, CM_CORES %d entries %d bytes, sizeof(CoreTable) %d (pointer %d bytes); per read on the heap: CmCoreRead %d;"
               " packed rows c128 %d, pet %d, golden %d bytes\n", (int)sizeof(CmEntry), (int)sizeof(CtEntry), CM_CORES, (int)(CM_CORES * sizeof(CtEntry)),
               (int)sizeof(CoreTable), (int)sizeof(void *), (int)sizeof(CmCoreRead), lens[0], lens[1], lens[2]);
        int nrow;
        hostshare_table(&nrow);
        CHECK(nrow <= CM_SHARE);                                          // a new shared setting needs CM_SHARE raised, or it is read from the .cor at every ask
    }

    {   // T358 D12, D14: the same file name in both layouts of one medium is two entries; a listing of one folder does not drop the other's; a change in one is read again, the other kept
        Card c;
        c.cor("/SD/cores/same.cor", "Old layout", 0);
        c.cor("/SD/MultiCore/cores/same.cor", "New layout", 0);
        g_card = &c;
        CoreTable t(c);
        char nm[48];
        CHECK(t.core_name("/SD/cores/same.cor", nm, sizeof(nm)) && !strcmp(nm, "Old layout"));
        CHECK(t.core_name("/SD/MultiCore/cores/same.cor", nm, sizeof(nm)) && !strcmp(nm, "New layout"));
        CHECK(t.entries() == 2 && c.reads["/SD/cores/same.cor"] == 1 && c.reads["/SD/MultiCore/cores/same.cor"] == 1);
        CmEntry le[8];
        CHECK(t.list("/SD/cores", le, 8) >= 1 && t.entries() == 2);        // the listing of the root layout's folder drops nothing of the other
        CHECK(t.list("/SD/MultiCore/cores", le, 8) >= 1 && t.entries() == 2);
        CHECK(t.core_known("/SD/cores/same.cor") && t.core_known("/SD/MultiCore/cores/same.cor") && !t.core_known("/SD/Games/cores/same.cor"));
        c.cor("/SD/MultiCore/cores/same.cor", "New layout 2", 0, 3100);   // a change there
        CHECK(t.list("/SD/MultiCore/cores", le, 8) >= 1 && !t.core_known("/SD/MultiCore/cores/same.cor") && t.core_known("/SD/cores/same.cor"));
        core_touched("/SD/MultiCore");                                    // a folder above it (the rename of D14): every entry below it goes, the other layout's stays
        CHECK(t.entries() == 1 && t.core_known("/SD/cores/same.cor"));
        printf("T358 D12: both layouts of one medium keyed apart in the core table\n");
    }

    {   // T358 D15, D16: a medium that is a partition ("SD/Part2") and a folder two levels deep: keyed by medium + folder + file, the cores folder of the volume is the pointer's
        setloc_set_pointer(SETM_SD, true, 0x11u, "/TRX64/My Cores");
        Card c;
        c.cor("/SD/Part2/TRX64/My Cores/cores/deep.cor", "Deep", 0);
        c.cor("/SD/Part2/cores/root.cor", "Root", 0);
        g_card = &c;
        CoreTable t(c);
        char nm[48];
        CHECK(t.core_name("/SD/Part2/TRX64/My Cores/cores/deep.cor", nm, sizeof(nm)) && !strcmp(nm, "Deep"));
        CHECK(t.core_name("/SD/Part2/cores/root.cor", nm, sizeof(nm)) && !strcmp(nm, "Root"));
        CHECK(t.entries() == 2 && t.core_known("/SD/Part2/TRX64/My Cores/cores/deep.cor") && t.core_known("/SD/Part2/cores/root.cor"));
        char d[2][CM_PATH];
        CHECK(cm_cores_dirs(c, "SD/Part2", d) >= 1);
        char pre[SETLOC_FOLDER_MAX];
        cm_cores_pre("SD/Part2", "/SD/Part2/TRX64/My Cores/cores", pre, sizeof(pre));
        CHECK(!strcmp(pre, "/TRX64/My Cores"));
        setloc_set_pointer(SETM_FLASH, false, 0);
        printf("T358 D15/D16: a partition as medium and a folder two levels deep keyed apart in the core table\n");
    }

    {   // T419 D5, D6: host_table() reads cores.tbl at its first use, so no .cor is read again; the page comes back from its report without a scan
        Card &c = host_card;
        card_setup(c, c128, pet, roms4);
        c.large = true;
        g_card = &c;
        host_table().touched("/SD");                      // no card or stick named yet: nothing is read; the rows of the block before go (a folder drops what is below it)
        host_table().touched("/USB0");
        {
            CoreTable before(c);
            CHECK(cm_rom_list(before, &rl) && before.save(c, "/SD/caches/cores.tbl"));
        }
        setloc_set_pointer(SETM_SD, true, 0, "");
        setloc_set_state(SETS_THERE);
        snprintf(setloc_global().root, sizeof(setloc_global().root), "/SD");
        const int r0 = c.total_reads();
        CHECK(host_table().entries() == 5 && cm_rom_list(host_table(), &rl) && c.total_reads() == r0);
        host_table_save();
        CHECK(c.files.count("/SD/caches/cores.tbl") == 1);
        {   // a core starts without a listing of its folder: the same file is not read again, another one (replaced over FTP) is, and its row of before is not used
            CoreTable t(c);
            CmRows *rows = new CmRows;
            CHECK(t.load(c, "/SD/caches/cores.tbl") && t.entries() == 5);
            const std::string cor = c.reads.begin()->first;
            const int r1 = c.total_reads();
            t.core_fresh(cor.c_str());
            t.core_roms(cor.c_str(), rows);
            CHECK(t.entries() == 5 && c.total_reads() == r1);
            const uint32_t was = c.mtime[cor];
            c.mtime[cor] = ++c.clock;
            t.core_fresh(cor.c_str());
            CHECK(t.entries() == 4);
            t.core_roms(cor.c_str(), rows);
            CHECK(t.entries() == 5 && c.total_reads() == r1 + 1);
            c.mtime[cor] = was;
            c.reads[cor]--;
            delete rows;
        }
        static int done;
        HcCmEnv e;
        memset(&e, 0, sizeof(e));
        e.cm = &host_table();
        e.fo = &c;
        e.progress = run_cm_progress;
        e.done = [](void *) { done++; };
        CHECK(hc_cm_open(e) && done == 1);
        const int lines = hc_cm_lines(), f0 = g_run.f8;
        hc_cm_close();
        hc_cm_show(e);
        CHECK(done == 1 && g_run.f8 == f0 && hc_cm_lines() == lines && c.total_reads() == r0);
        hc_cm_close();
        setloc_set_pointer(SETM_FLASH, false, 0, "");
        printf("T419 D5/D6: cores.tbl read by host_table(), %d .cor reads after it; the page back without a scan\n", c.total_reads() - r0);
    }

    printf("%s: %d failed\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
