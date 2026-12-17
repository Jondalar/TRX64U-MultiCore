// T319 S1-S6: the host's core table (host/app/lib/coretable.cc) over a card in RAM that counts the reads of every .cor. The parts of the host read through the
// table with their own functions: the setup's cores (wizard.cc wz_cores), its System Mode step (the calls host_core_wiz.cc read_picture makes), its ROM step
// (coremaint.cc cm_rom_list), F8 > Cores and ROMs with the ROM check (cm_scan). Happy path and the edges of the spec's scenarios; no mutation tests.
//   argv[1] = the record of cores/c128/app/desc.toml, argv[2] = the PET's, argv[3] = tests/hostapp/golden/roms_record.toml's (run.sh makes them)
#include "coretable.h"
#include "coretouch.h"
#include "wizard.h"
#include "hostshare.h"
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
    void *open_write(const char *) { return 0; }
    int read(void *hh, void *buf, uint32_t n)
    {
        H *h = (H *)hh;
        Bytes &b = files[h->path];
        size_t k = b.size() - h->pos < n ? b.size() - h->pos : n;
        memcpy(buf, b.data() + h->pos, k);
        h->pos += k;
        return (int)k;
    }
    bool write(void *, const void *, uint32_t) { return false; }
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
    bool core_read(const char *p, CmCoreRead *out)
    {
        reads[p]++;
        if (!files.count(p)) return false;
        out->size = (uint32_t)files[p].size();
        out->mtime = mtime[p];
        out->named = names.count(p) && !names[p].empty();
        snprintf(out->name, sizeof(out->name), "%s", out->named ? names[p].c_str() : "");
        out->roms = false;
        out->shared = true;
        out->store[0] = 0;
        out->rows.n = 0;
        memset(out->share, 0, sizeof(out->share));
        if (records.count(p)) cm_read_record(records[p].data(), (uint32_t)records[p].size(), out);
        return true;
    }
};

// F8 > Cores and ROMs and the setup hand the scan a CmFs that shows its steps (host_core_cm.cc ProgressFs, host_core_wiz.cc ProgressCm): the same forwarding
struct Steps : CmFs {
    CmFs &in;
    std::vector<std::string> seen;                      // "Reading cores:done/total:file"
    explicit Steps(CmFs &i) : in(i) { }
    int list(const char *d, CmEntry *o, int m) { return in.list(d, o, m); }
    bool core_name(const char *p, char *n, int c) { return in.core_name(p, n, c); }
    bool core_roms(const char *p, CmRows *o) { return in.core_roms(p, o); }
    bool core_setting(const char *p, const char *k, const char *v, char *s, int sc, char *d, int dc) { return in.core_setting(p, k, v, s, sc, d, dc); }
    bool core_read(const char *p, CmCoreRead *o) { return in.core_read(p, o); }
    bool core_known(const char *p) { return in.core_known(p); }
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
CmFs *hostfs_cm(void) { return g_card; }               // host_cores()'s real CmFs (coretable.cc); this test makes its own tables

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

// The System Mode step's questions for every core of the setup, as host_core_wiz.cc read_picture asks them (the setting, then the name, then the host's value)
static int picture_pass(CmFs &cm, const WzCore *cores, int n, int *steps)
{
    int with = 0;
    *steps = 0;
    for (int i = 0; i < n; i++) {
        char path[CM_PATH], store[48], def[24], name[48], s2[48], d2[24];
        wz_core_path(cores[i], path, sizeof(path));
        *steps += !cm.core_known(path);
        if (!cm.core_setting(path, "System Mode", "PAL-60", store, sizeof(store), def, sizeof(def))) continue;
        with++;
        cm.core_name(path, name, sizeof(name));
        cm.core_setting(path, "System Mode", "PAL", s2, sizeof(s2), d2, sizeof(d2));
    }
    return with;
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

    {   // S2: one whole setup run (its start, System Mode, folders, the ROM tour, F8 > Cores and ROMs with the ROM check) and the F8 page opened again
        Card c;
        card_setup(c, c128, pet, roms4);
        g_card = &c;
        CoreTable t(c);
        Steps st(t);
        int found = 0, steps = 0;
        int n = wz_cores(st, wz, WZ_CORES, &found);                      // hc_wiz_open: the cores of every medium
        CHECK(n == 5 && found == 5 && c.total_reads() == 0);
        int with = picture_pass(st, wz, n, &steps);                      // System Mode: the first part that needs the cores reads them
        CHECK(with >= 1 && steps == 5);
        for (int i = 0; i < n; i++) {
            char p[CM_PATH];
            wz_core_path(wz[i], p, sizeof(p));
            wz_folder_missing(c, p);                                      // the folders step looks at the card, not at the .cor
        }
        CHECK(cm_rom_list(st, &rl, false));                               // the ROM tour's $rom texts
        int rom_steps = st.reading();
        CHECK(cm_scan(st, c, &rep));                                      // the tour goes to F8 > Cores and ROMs: the scan and the ROM check
        int scan_steps = st.reading();
        CHECK(rep.ncores == 5 && rep.ndups >= 1);
        CHECK(cm_scan(st, c, &rep));                                      // the page opened again
        int again_steps = st.reading();
        for (int i = 0; i < 5; i++) CHECK(c.reads[cors[i]] == 1);
        CHECK(c.direct == 0 && rom_steps == 0 && scan_steps == 0 && again_steps == 0);
        printf("T319 S2: setup run + F8 page twice: reads per .cor %d %d %d %d %d (direct %d); Reading cores steps: System Mode %d, ROM tour %d, F8 %d, F8 again %d\n",
               c.reads[cors[0]], c.reads[cors[1]], c.reads[cors[2]], c.reads[cors[3]], c.reads[cors[4]], c.direct, steps, rom_steps, scan_steps, again_steps);
        Card c2;                                                         // the same over a table with nothing read: the scan's steps are the cores read
        card_setup(c2, c128, pet, roms4);
        CoreTable t2(c2);
        Steps s2(t2);
        CHECK(cm_scan(s2, c2, &rep) && s2.reading() == 5 && cm_scan(s2, c2, &rep) && s2.reading() == 0 && c2.total_reads() == 5);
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
        c.dirs.erase("/USB0"); c.dirs.erase("/USB0/cores"); c.gone(cors[4]);   // the stick is taken out: its entries go at the next listing of the media
        CHECK(cm_scan(st, c, &rep) && t.entries() == 4 && !t.core_known(cors[4]) && c.total_reads() == 8);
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
        int found = 0, steps = 0;
        int n = wz_cores(st, wz, WZ_CORES, &found);                      // the setup starts
        CHECK(n == 6 && !t.core_known(cors[2]) && t.core_known(cors[0]) && t.core_known(cors[1]) && t.core_known(cors[3]) && t.core_known(cors[4]));
        picture_pass(st, wz, n, &steps);
        CHECK(steps == 2 && c.reads[cors[2]] == 2 && c.reads["/USB0/cores/vc20.cor"] == 1 && c.total_reads() == 7);
        CHECK(cm_rom_list(st, &rl) && st.reading() == 0 && c.total_reads() == 7);
        printf("T319 S5: setup start after a date change and a new .cor: %d steps, reads %d in all (5 + 2)\n", steps, c.total_reads());
    }

    {   // the host's table (host_cores) is one, over hostfs_cm(); the newest table is the one the hook reaches
        Card c;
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

    printf("%s: %d failed\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
