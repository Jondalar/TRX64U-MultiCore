// T198 (S2, S3, S6, S9, S12, S15): the config overlay of the host over a fake file system. The listing is configlist.cc (the core app's own), the state is
// host_core_cfgov.cc; the default config lives in the boot.cfg entry (bootcfg.cc, host_core.cc). No negative control: not a flash operation of ours (T174 D5.4);
// the delete and the rename act on the person's own config files only.
#include "host_core.h"
#include "host_core_cfgov.h"
#include "keyboard.h"
#include "host_core_flow_wifi.h"
#include <stdio.h>
#include <string.h>
#include <string>
#include <map>
#include <set>
#include <vector>
#include "bootcfg.h"

static int g_fail = 0, g_pass = 0;
#define CHECK(c) do { if (c) { g_pass++; } else { g_fail++; printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

struct Fake : CmFs, FoFs {
    std::set<std::string> files;
    int lists = 0;
    int list(const char *dir, CmEntry *out, int max) override
    {
        lists++;
        std::string d = std::string(dir) + "/";
        int n = 0;
        for (const auto &f : files) {
            if (f.compare(0, d.size(), d) == 0 && f.find('/', d.size()) == std::string::npos && n < max) {
                snprintf(out[n].name, sizeof(out[n].name), "%s", f.c_str() + d.size());
                out[n].dir = false;
                out[n].size = 10;
                n++;
            }
        }
        return n;
    }
    bool core_name(const char *, char *, int) override { return false; }
    bool stat(const char *p, FoStat *st) override { if (!files.count(p)) return false; st->dir = false; st->size = 10; return true; }
    int dir_entries(const char *) override { return 0; }
    bool free_bytes(const char *, uint64_t *b) override { *b = 1 << 30; return true; }
    bool same_volume(const char *, const char *) override { return true; }
    void *open_read(const char *) override { return 0; }
    void *open_write(const char *) override { return 0; }
    int read(void *, void *, uint32_t) override { return -1; }
    bool write(void *, const void *, uint32_t) override { return false; }
    bool close(void *) override { return false; }
    bool remove(const char *p) override { return files.erase(p) == 1; }
    bool rename(const char *a, const char *b) override { if (!files.count(a) || files.count(b)) return false; files.erase(a); files.insert(b); return true; }
};

// T304 D3: the .cor files of the run's scratch folder (run.sh's large.cor, large_backup.cor, large_foreign.cor) as /SD/cores/<file>
static const char *g_dir = ".";
struct DiskCor : CorSource {
    FILE *f;
    uint32_t n = 0;
    explicit DiskCor(FILE *ff) : f(ff) { fseek(f, 0, SEEK_END); n = (uint32_t)ftell(f); }
    ~DiskCor() { fclose(f); }
    uint32_t size() override { return n; }
    bool read(uint32_t off, void *buf, uint32_t len) override { return fseek(f, (long)off, SEEK_SET) == 0 && fread(buf, 1, len, f) == len; }
};
struct DiskFs : StartFs {
    bool stat(const char *, FileStat *) override { return false; }
    CorSource *open(const char *path) override
    {
        const char *slash = strrchr(path, '/');
        char p[600];
        snprintf(p, sizeof(p), "%s/%s", g_dir, slash ? slash + 1 : path);
        FILE *f = fopen(p, "rb");
        return f ? new DiskCor(f) : 0;
    }
    int list(const char *) override { return -1; }
};

static std::string g_saved;
static int g_saves;
static int p_load(char *, int) { return -1; }
static bool p_save(const char *t, int n) { g_saved.assign(t, n); g_saves++; return true; }
static void p_changed(void) { }
static std::string g_state = "boot=last\nlast=/SD/cores/amiga.cor|old\n";       // boot.state: the core started last, with the config "old"
static int p_sload(char *b, int cap) { int n = (int)g_state.size() < cap ? (int)g_state.size() : cap; memcpy(b, g_state.data(), n); return n; }
static bool p_ssave(const char *t, int n) { g_state.assign(t, n); return true; }

// T304 D3 (S4): RIGHT on a stock firmware (a large .cor of origin backup or foreign; a .cfw/.ue2, D4) lists "Start with default settings" as its last row; a large core
// of ours and a partial core do not; the row starts plain and is no config
static void defaults_row(Fake &fk)
{
    static DiskFs dfs;
    static const HcPlatform plat = { p_load, p_save, p_changed, &dfs, 0, 0, 0, p_sload, p_ssave };
    hc_init(&plat);
    hc_cfgov_io(&fk, &fk);
    for (const char *stock : { "/SD/cores/large_backup.cor", "/SD/cores/large_foreign.cor" }) {
        CHECK(hc_cfgov_open(stock, "Commodore 1.1.0", -1) && hc_cfgov().gideon);
        HcWifiPick p;
        hc_cfgov_pick(&p);
        CHECK(p.n == 4 && !strcmp(p.item[0].a, "No config") && !strcmp(p.item[1].a, "Boot safe graphics mode") && !strcmp(p.item[2].a, "Take over settings from ...") && !strcmp(p.item[3].a, "Start with default settings"));
        hc_cfgov_move(+1);
        CHECK(hc_cfgov_on_safe() && !hc_cfgov_on_defaults() && !hc_cfgov_on_take());
        hc_cfgov_move(+1);
        CHECK(hc_cfgov_on_take() && !hc_cfgov_on_safe() && !hc_cfgov_on_defaults() && !hc_cfgov_rename("x"));   // T382
        hc_cfgov_move(+1);
        CHECK(hc_cfgov_on_defaults() && !hc_cfgov_on_safe() && !hc_cfgov_cur_name()[0]);
        CHECK(!strcmp(hc_cfgov().msg, "The firmware starts with its own defaults; they become its settings."));
        CHECK(hc_cfgov_delete() == 0 && !strcmp(hc_cfgov().msg, "\"Start with default settings\" is not a config."));
        CHECK(!hc_cfgov_rename("x"));
        hc_cfgov_move(+1);
        CHECK(hc_cfgov_on_defaults());                                   // the last row
        hc_cfgov_close();
    }
    // D4: a firmware file (.cfw, .ue2) is a stock firmware too: no configs and no safe row (T271), the defaults row after its patches
    for (const char *fw : { "/SD/fw/stock.cfw", "/Usb0/fw/c64u-1.2.1.ue2" }) {
        CHECK(hc_cfgov_open(fw, "C64 Ultimate 1.2.1", -1) && hc_cfgov().gideon && hc_cfgov().fw);
        HcWifiPick p;
        hc_cfgov_pick(&p);
        // R6 (coordinator): the first row of a firmware file starts it with the settings the seesaw keeps for it; it opens there with its note
        CHECK(p.n == 3 && !strcmp(p.item[0].a, "Start with its settings") && !strcmp(p.item[1].a, "Take over settings from ...") && !strcmp(p.item[2].a, "Start with default settings") && !strcmp(p.sub, "Firmware file"));
        CHECK(hc_cfgov().cur == 0 && !strcmp(hc_cfgov().msg, "The settings it had when it last ran (the first time: those in the flash)."));
        CHECK(hc_cfgov_delete() == 0 && !strcmp(hc_cfgov().msg, "\"Start with its settings\" is not a config."));
        hc_cfgov_move(+1);
        CHECK(hc_cfgov_on_take());
        hc_cfgov_move(+1);
        CHECK(hc_cfgov_on_defaults() && !hc_cfgov_on_safe() && !hc_cfgov_cur_name()[0]);
        CHECK(!strcmp(hc_cfgov().msg, "The firmware starts with its own defaults; they become its settings."));
        hc_cfgov_move(+1);
        CHECK(hc_cfgov_on_defaults() && hc_cfgov().cur == 2);           // the last row
        hc_cfgov_close();
    }
    for (const char *other : { "/SD/cores/large.cor", "/SD/cores/vic.cor" }) {
        CHECK(hc_cfgov_open(other, "Other", -1) && !hc_cfgov().gideon);
        HcWifiPick p;
        hc_cfgov_pick(&p);
        CHECK(p.n == 2 && !strcmp(p.item[1].a, "Boot safe graphics mode"));
        hc_cfgov_move(+1);
        hc_cfgov_move(+1);
        CHECK(hc_cfgov_on_safe() && !hc_cfgov_on_defaults());
        hc_cfgov_close();
    }
}

// T382 S4, S5: the firmwares the row "Take over settings from ..." lists, their labels, and the question
static std::set<std::string> g_has;
static std::string g_took;
static std::string g_last;
static int g_asked;
static void t_last(char *o, int cap) { snprintf(o, (size_t)cap, "%s", g_last.c_str()); }
static bool t_has(const char *, const char *p) { g_asked++; return g_has.count(p) > 0; }
static bool t_take(const char *s, const char *d, const char **why) { *why = "The settings could not be written. The old ones stay."; g_took = std::string(s) + " > " + d; return g_took.find("bad") == std::string::npos; }
static CfwInfo said(const char *maker, const char *ver)
{
    CfwInfo c;
    memset(&c, 0, sizeof(c));
    if (ver[0]) {
        snprintf(c.self_ver, sizeof(c.self_ver), "%s", ver);
        snprintf(c.self_name, sizeof(c.self_name), "%s %s", maker, ver);
    }
    return c;
}
static void take_over()
{
    static const HcTakeIo io = { t_last, t_has, t_take };
    hc_cfgov_take_io(&io);
    hc_cfg_reset("default=0\ncore=/SD/cores/vic.cor|VIC||0\ncore=/Usb0/fw/c64u-1.2.1.ue2|Commodore 1.2.1||0\ncore=/SD/cores/large_backup.cor|My old one||0\ncore=/SD/fw/gone.cfw|Gone 3.15||0\n"
                 "core=/SD/cores/LARGE_backup.cor|Twice||0\ncore=/SD/cores/large.cor|Ours||0\n");
    const auto on_row = [] {
        CHECK(hc_cfgov_open("/Usb0/fw/c64u-1.2.1.ue2", "Commodore 1.2.1", 1));
        hc_cfgov_move(+1);
        CHECK(hc_cfgov_on_take());
    };
    // none has settings but the firmware itself: the row says so, RETURN does nothing
    g_has = { "/Usb0/fw/c64u-1.2.1.ue2" };
    on_row();
    CHECK(!strcmp(hc_cfgov().msg, "No other stock firmware in the boot menu has settings yet.") && !hc_cfgov_take_ready());
    CHECK(hc_cfgov_delete() == 0 && !strcmp(hc_cfgov().msg, "\"Take over settings from ...\" is not a config."));
    hc_cfgov_close();
    // every other one that has: not itself, not twice; one whose file cannot be read (its medium is out) stays, without a version; a core that is no stock firmware goes
    g_has = { "/Usb0/fw/c64u-1.2.1.ue2", "/SD/cores/large_backup.cor", "/SD/cores/LARGE_backup.cor", "/SD/fw/gone.cfw", "/SD/cores/large.cor" };
    g_asked = 0;
    on_row();
    CHECK(g_asked == 2);                                  // the note asks to the first that has settings (vic.cor, large_backup.cor), not for all
    CHECK(!strcmp(hc_cfgov().msg, "Copies the settings of another stock firmware into this one, once.") && hc_cfgov_take_ready());
    static HcTakeFw f[8], d;
    CHECK(hc_cfgov_take_paths(f, 8) == 3 && !strcmp(f[0].name, "My old one") && !strcmp(f[1].name, "Gone 3.15") && !strcmp(f[2].name, "Ours"));
    CHECK(hc_cfgov_take_read(&f[0]) && hc_cfgov_take_read(&f[1]) && !hc_cfgov_take_read(&f[2]) && !strcmp(f[0].ver, "0.3.0") && !f[1].ver[0]);
    hc_cfgov_take_labels(f, 2);
    CHECK(!strcmp(f[0].label, "My old one 0.3.0") && !strcmp(f[1].label, "Gone 3.15"));
    // a long name keeps its version; two that read the same show their files
    snprintf(f[0].name, sizeof(f[0].name), "%s", "A name of forty-seven characters is the longest");
    snprintf(f[0].ver, sizeof(f[0].ver), "1.1.0");
    snprintf(f[1].name, sizeof(f[1].name), "Firmware");
    f[2] = f[1];
    snprintf(f[1].ver, sizeof(f[1].ver), "1.1.0");
    snprintf(f[2].ver, sizeof(f[2].ver), "1.1.0");
    snprintf(f[2].path, sizeof(f[2].path), "/Usb0/a folder with a long name/gone.cfw");
    hc_cfgov_take_labels(f, 3);
    CHECK(strlen(f[0].label) == 39 && strstr(f[0].label, "... 1.1.0") && !strcmp(f[1].label, "1.1.0  /SD/fw/gone.cfw") && !strcmp(f[2].label, "1.1.0  /Usb0/...th a long name/gone.cfw"));
    CHECK(!f[0].twice && f[1].twice && f[2].twice && !f[1].no && !f[2].no);
    // the same file name in the same folders on two media: the medium stays; on one medium, different only where the row cuts: a number
    snprintf(f[0].path, sizeof(f[0].path), "/Usb0/firmware/commodore/c64u-1.1.0.ue2");
    snprintf(f[1].path, sizeof(f[1].path), "/SD/Part2/firmware/commodore/c64u-1.1.0.ue2");
    snprintf(f[2].path, sizeof(f[2].path), "/Usb1/a/firmware/commodore/c64u-1.1.0.ue2");
    f[3] = f[2];
    snprintf(f[3].path, sizeof(f[3].path), "/Usb1/b/firmware/commodore/c64u-1.1.0.ue2");
    for (int i = 0; i < 4; i++) {
        snprintf(f[i].name, sizeof(f[i].name), "Commodore 1.1.0");
        snprintf(f[i].ver, sizeof(f[i].ver), "1.1.0");
    }
    hc_cfgov_take_labels(f, 4);
    CHECK(!strcmp(f[0].label, "1.1.0  /Usb0/...ommodore/c64u-1.1.0.ue2") && !strcmp(f[1].label, "1.1.0  /SD/Part2/...dore/c64u-1.1.0.ue2"));
    CHECK(!strcmp(f[2].label, "1.1.0  /Usb1/...dore/c64u-1.1.0.ue2 (1)") && !strcmp(f[3].label, "1.1.0  /Usb1/...dore/c64u-1.1.0.ue2 (2)"));
    // ... and the question says the path of the one chosen, within two lines of the page (48 characters each, the first broken after 25 at the earliest)
    HcTakeAsk q;
    memset(&d, 0, sizeof(d));
    snprintf(d.name, sizeof(d.name), "Commodore 1.2.1");
    snprintf(d.ver, sizeof(d.ver), "1.2.1");
    snprintf(d.path, sizeof(d.path), "/Usb0/fw/c64u-1.2.1.ue2");
    hc_cfgov_take_ask(f[3], d, &q);
    CHECK(!strcmp(q.line[0], "From: 1.1.0  /Usb1/b/firmware/commodore/c64u-1.1.0.ue2 (2)") && !strcmp(q.line[1], "To: Commodore 1.2.1"));
    // From and To read the same: both paths; also when only their front differs
    f[0].twice = false;
    d = f[0];
    snprintf(d.path, sizeof(d.path), "/SD/fw/c64u.ue2");
    hc_cfgov_take_ask(f[0], d, &q);
    CHECK(!strcmp(q.line[0], "From: 1.1.0  /Usb0/firmware/commodore/c64u-1.1.0.ue2") && !strcmp(q.line[1], "To: 1.1.0  /SD/fw/c64u.ue2"));
    snprintf(f[0].path, sizeof(f[0].path), "/Usb0/a/%s", "a long folder name of forty characters..../another long one of thirty..../c64u.ue2");
    snprintf(d.path, sizeof(d.path), "/Usb0/b/%s", "a long folder name of forty characters..../another long one of thirty..../c64u.ue2");
    hc_cfgov_take_ask(f[0], d, &q);
    CHECK(strcmp(q.line[0] + 6, q.line[1] + 4) && !strncmp(q.line[0], "From: /Usb0/a/", 14) && !strncmp(q.line[1], "To: /Usb0/b/", 12) && strlen(q.line[0]) <= 73 && strlen(q.line[1]) <= 73);
    // a name that says its version but does not fit whole: the version stays
    snprintf(f[0].name, sizeof(f[0].name), "A long name that says it at its end 1.1.0");
    hc_cfgov_take_labels(f, 1);
    CHECK(!strcmp(f[0].label, "A long name that says it at it... 1.1.0"));
    // S5: the question names both; it warns for an older version of the same maker and for the other board, and says nothing it cannot tell
    HcTakeAsk a;
    const auto ask = [&](const char *sm, const char *sv, const char *dm, const char *dv) {
        memset(&f[0], 0, sizeof(f[0]));
        memset(&d, 0, sizeof(d));
        snprintf(f[0].name, sizeof(f[0].name), "Source");
        snprintf(d.name, sizeof(d.name), "Target %s", dv);
        f[0].ci = said(sm, sv);
        d.ci = said(dm, dv);
        snprintf(f[0].ver, sizeof(f[0].ver), "%s", sv);
        snprintf(d.ver, sizeof(d.ver), "%s", dv);
        hc_cfgov_take_ask(f[0], d, &a);
        return std::string(a.n > 3 ? a.line[3] : "");
    };
    CHECK(ask("Commodore", "1.1.0", "Commodore", "1.2.1").empty());
    CHECK(a.n == 3 && !strcmp(a.line[0], "From: Source 1.1.0") && !strcmp(a.line[1], "To: Target 1.2.1") && !strcmp(a.line[2], "Its own settings are replaced."));
    CHECK(ask("Commodore", "1.2.1", "Commodore", "1.1.0") == "To an older version: some settings may not fit." && a.tone[3] == HCT_WARN);
    CHECK(ask("Gideon", "3.14d", "Gideon", "3.14") == "To an older version: some settings may not fit." && ask("Gideon", "3.9", "Gideon", "3.15").empty());
    CHECK(ask("Gideon", "3.15", "Commodore", "1.2.1") == "U64 to C64U firmware: some settings may not fit." && ask("Commodore", "1.2.1", "Gideon", "3.15") == "C64U to U64 firmware: some settings may not fit.");
    CHECK(ask("", "", "Commodore", "1.2.1").empty() && ask("Firmware", "4.0", "Commodore", "1.2.1").empty() && ask("TRX64 Ultimate", "0.3.1", "Gideon", "3.15").empty());
    CHECK(ask("Commodore", "1.2.0-rc1", "Commodore", "1.2").empty() && ask("Commodore", "1.2", "Commodore", "1.2.0-rc1").empty() && ask("Commodore", "1.2.0", "Commodore", "1.2").empty() && !ask("Commodore", "1.2.1", "Commodore", "1.2").empty());
    CHECK(ask("Gideon", "3.15-rc1", "Gideon", "3.15").empty() && ask("Gideon", "3.15", "Gideon", "3.15").empty());
    // the copy: the message line says what happened
    snprintf(f[0].path, sizeof(f[0].path), "/SD/fw/gone.cfw");
    CHECK(hc_cfgov_take(f[0]) && g_took == "/SD/fw/gone.cfw > /Usb0/fw/c64u-1.2.1.ue2" && !strcmp(hc_cfgov().msg, "Settings of Source 3.15 taken over. In use from the next start."));
    {   // a version that fills the note's 20 characters alone (a build named by git): the name is left out, nothing is copied with a negative length
        const std::string v = f[0].ver;
        snprintf(f[0].ver, sizeof(f[0].ver), "3.16-6-ga7c16e895ab");
        CHECK(hc_cfgov_take(f[0]) && strstr(hc_cfgov().msg, "3.16-6-ga7c1") && strlen(hc_cfgov().msg) < 90);
        snprintf(f[0].ver, sizeof(f[0].ver), "%s", v.c_str());
    }
    snprintf(f[0].path, sizeof(f[0].path), "/SD/fw/bad.cfw");
    CHECK(!hc_cfgov_take(f[0]) && !strcmp(hc_cfgov().msg, "The settings could not be written. The old ones stay.") && hc_cfgov().msgtone == HCT_BAD);
    // the one that ran last stands first; a list that holds fewer says that there are more
    bool more = true;
    g_last = "/SD/fw/GONE.cfw";
    CHECK(hc_cfgov_take_paths(f, 8, &more) == 3 && !more && !strcmp(f[0].name, "Gone 3.15") && !strcmp(f[1].name, "My old one") && !strcmp(f[2].name, "Ours"));
    CHECK(hc_cfgov_take_paths(f, 2, &more) == 2 && more && !strcmp(f[0].name, "Gone 3.15"));
    g_last.clear();
    hc_cfgov_close();
    hc_cfgov_take_io(0);
}

int main(int argc, char **argv)
{
    if (argc > 1) {
        g_dir = argv[1];
    }
    static const HcPlatform plat = { p_load, p_save, p_changed, 0, 0, 0, 0, p_sload, p_ssave };
    hc_init(&plat);
    Fake fk;
    hc_cfgov_io(&fk, &fk);
    hc_cfg_reset("default=0\ncore=/SD/cores/amiga.cor|Amiga||0|0|00000000|Games\ncore=/SD/cores/vic.cor|VIC||0|0|00000000\n");
    CHECK(!strcmp(hc_cfg().e[0].defcfg, "Games") && !hc_cfg().e[1].defcfg[0]);       // D8: the seventh field of boot.cfg

    // S2: both folders, sorted, configs/ wins over media/; the badge text
    for (const char *n : { "Zed", "alpha", "Games", "Beta" }) fk.files.insert(std::string("/SD/cores/amiga/configs/") + n + ".cfg");
    fk.files.insert("/SD/cores/amiga/media/Beta.mnt");                               // the same name: hidden by configs/ (D3)
    fk.files.insert("/SD/cores/amiga/media/old.mnt");
    fk.files.insert("/SD/cores/amiga/configs/readme.txt");                           // not a config
    CHECK(hc_cfgov_count("/SD/cores/amiga.cor") == 5 && hc_cfgov_count("/SD/cores/vic.cor") == 0);
    char b[16];
    hc_cfgov_badge(5, b, sizeof(b)); CHECK(!strcmp(b, "5 configs"));
    hc_cfgov_badge(1, b, sizeof(b)); CHECK(!strcmp(b, "1 config"));
    hc_cfgov_badge(0, b, sizeof(b)); CHECK(b[0] == 0);

    // S15: 50 polls and many key presses read the folders once per generation
    hc_cfgov_forget();
    fk.lists = 0;
    for (int i = 0; i < 50; i++) { hc_cfgov_count("/SD/cores/amiga.cor"); hc_cfgov_count("/SD/cores/vic.cor"); }
    CHECK(fk.lists == 4);                                                            // 2 cores x 2 folders, once
    hc_cfgov_forget();
    hc_cfgov_count("/SD/cores/amiga.cor");
    CHECK(fk.lists == 6);

    // review 2026-11-11: a save of the core application interrupted between its two renames (X.bak + X.tmp, no X.cfg) is put right by the listing; leftovers go
    fk.files.insert("/SD/cores/amiga/configs/Lost.bak");
    fk.files.insert("/SD/cores/amiga/configs/Lost.tmp");
    fk.files.insert("/SD/cores/amiga/configs/Beta.bak");                             // stale, Beta.cfg exists
    hc_cfgov_forget();
    CHECK(hc_cfgov_count("/SD/cores/amiga.cor") == 6);
    CHECK(fk.files.count("/SD/cores/amiga/configs/Lost.cfg") && !fk.files.count("/SD/cores/amiga/configs/Lost.bak") && !fk.files.count("/SD/cores/amiga/configs/Lost.tmp"));
    CHECK(!fk.files.count("/SD/cores/amiga/configs/Beta.bak") && fk.files.count("/SD/cores/amiga/configs/Beta.cfg"));
    fk.files.erase("/SD/cores/amiga/configs/Lost.cfg");
    hc_cfgov_forget();

    // S3/S4/S5/S12: the keys of the menu and of the overlay, and the intents' stable ids (the intent resolves to the same action as the key)
    CHECK(hc_resolve(HCX_MENU, KEY_RIGHT) == HCA_CONFIG_LIST && hc_resolve(HCX_MENU, KEY_RETURN) == HCA_ENTRY_START);       // RETURN stays the plain start
    CHECK(hc_resolve(HCX_CFG, KEY_RETURN) == HCA_CONFIG_START && hc_resolve(HCX_CFG, KEY_LEFT) == HCA_BACK && hc_resolve(HCX_CFG, KEY_ESCAPE) == HCA_BACK);
    CHECK(hc_resolve(HCX_CFG, KEY_UP) == HCA_CURSOR_UP && hc_resolve(HCX_CFG, KEY_DOWN) == HCA_CURSOR_DOWN);
    CHECK(hc_resolve(HCX_CFG, 'a') == HCA_CONFIG_DEFAULT && hc_resolve(HCX_CFG, 'A') == HCA_CONFIG_DEFAULT && hc_resolve(HCX_CFG, 'd') == HCA_NONE && hc_resolve(HCX_CFG, 'r') == HCA_CONFIG_RENAME);
    CHECK(hc_resolve(HCX_CFG, KEY_DELETE) == HCA_CONFIG_DELETE && hc_resolve(HCX_CFG, KEY_BACK) == HCA_CONFIG_DELETE);
    CHECK(hc_act_by_name("config.list") == HCA_CONFIG_LIST && hc_act_by_name("config.start") == HCA_CONFIG_START && hc_act_by_name("config.rename") == HCA_CONFIG_RENAME);
    CHECK(hc_act_by_name("config.delete") == HCA_CONFIG_DELETE && hc_act_by_name("config.default") == HCA_CONFIG_DEFAULT);

    // T224 D1 (replaces D9's "nothing opens"): a core without configs opens with "No config" and the rescue row "Boot safe graphics mode" only
    CHECK(hc_cfgov_open("/SD/cores/vic.cor", "VIC", 1) && hc_cfgov_is_open() && hc_cfgov().l.n == 0 && !hc_cfgov_on_safe());
    hc_cfgov_move(+1);
    CHECK(hc_cfgov_on_safe() && !strcmp(hc_cfgov_cur_name(), "") && hc_cfgov().cur == 1);
    hc_cfgov_move(+1);
    CHECK(hc_cfgov().cur == 1);                                                       // the safe row is the last one
    CHECK(hc_cfgov_delete() == 0 && !hc_cfgov_rename("x"));                           // it is not a config
    { HcWifiPick p; hc_cfgov_pick(&p); CHECK(p.n == 2 && !strcmp(p.item[1].a, "Boot safe graphics mode") && p.sel == 1); }
    hc_cfgov_close();

    // D14/D11: opens on the default config; "No config" is row 0; the order is case-insensitive
    CHECK(hc_cfgov_open("/SD/cores/amiga.cor", "Amiga", 0));
    const HcCfgOv &o = hc_cfgov();
    CHECK(o.l.n == 5 && !strcmp(o.l.name[0], "alpha") && !strcmp(o.l.name[1], "Beta") && !strcmp(o.l.name[2], "Games") && !strcmp(o.l.name[3], "old") && !strcmp(o.l.name[4], "Zed"));
    CHECK(o.cur == 3 && !strcmp(hc_cfgov_cur_name(), "Games"));
    HcWifiPick pk;
    hc_cfgov_pick(&pk);
    CHECK(pk.n == 7 && !strcmp(pk.item[0].a, "No config") && !strcmp(pk.item[6].a, "Boot safe graphics mode") && !strcmp(pk.item[3].a, "Games") && !strcmp(pk.item[3].c, "auto") && pk.sel == 3);
    CHECK(pk.cfgov && !pk.item[0].b[0] && !pk.item[3].b[0] && !strcmp(pk.sub, "5 configs"));
    hc_cfgov_close();
    CHECK(hc_cfgov_open("/SD/cores/amiga.cor", "Amiga", -1, true));
    hc_cfgov_pick(&pk);
    CHECK(!strcmp(pk.sub, "amiga.cor - 5 configs"));                              // from the File Browser the sub text names the file
    hc_cfgov_close();
    CHECK(hc_cfgov_open("/SD/cores/amiga.cor", "Amiga", 0));
    hc_cfgov_pick(&pk);
    CHECK(!strcmp(pk.title, "Amiga - start with") && !strcmp(pk.sub, "5 configs"));
    // board 11-11: a long entry name stays whole in the title (it read "Amiga 12 - start with")
    CHECK(hc_cfgov_open("/SD/cores/amiga.cor", "Amiga 1200 (AGA, 68020)", 0));
    hc_cfgov_pick(&pk);
    printf("long title: [%s]\n", pk.title);
    CHECK(!strcmp(pk.title, "Amiga 1200 (AGA, 68020) - start with"));

    // cursor limits
    for (int i = 0; i < 10; i++) hc_cfgov_move(-1);
    CHECK(o.cur == 0 && !strcmp(hc_cfgov_cur_name(), ""));
    for (int i = 0; i < 10; i++) hc_cfgov_move(+1);
    CHECK(o.cur == 6 && hc_cfgov_on_safe());                                         // the last row is the safe one (T224 D1), after the 5 configs

    // S9: A sets, A again clears; on No config it clears; the boot.cfg line carries it
    hc_cfgov_move(-1); hc_cfgov_move(-1);                                            // old (Zed, then old)
    g_saves = 0;
    CHECK(hc_cfgov_default() && g_saves == 1 && !strcmp(hc_cfg().e[0].defcfg, "old") && g_saved.find("|old\n") != std::string::npos);
    CHECK(hc_cfgov_default() && !hc_cfg().e[0].defcfg[0] && g_saved.find("|old") == std::string::npos);
    hc_cfgov_default();
    for (int i = 0; i < 9; i++) hc_cfgov_move(-1);                                   // No config
    CHECK(hc_cfgov_default() && !hc_cfg().e[0].defcfg[0]);

    // S9: rename carries the default along, refuses a clash and a bad name
    hc_cfgov_move(+1); hc_cfgov_move(+1); hc_cfgov_move(+1); hc_cfgov_move(+1);      // old
    CHECK(!strcmp(hc_cfgov_cur_name(), "old"));
    hc_cfgov_default();
    CHECK(!hc_cfgov_rename("Zed") && fk.files.count("/SD/cores/amiga/media/old.mnt"));
    CHECK(!hc_cfgov_rename("a/b") && !hc_cfgov_rename(""));
    CHECK(hc_cfgov_rename("Retro mix") && fk.files.count("/SD/cores/amiga/media/Retro mix.mnt") && !fk.files.count("/SD/cores/amiga/media/old.mnt"));
    CHECK(!strcmp(hc_cfg().e[0].defcfg, "Retro mix") && !strcmp(hc_cfgov_cur_name(), "Retro mix"));
    CHECK(!strcmp(hc_cfg().last_cfg, "Retro mix") && g_state == "boot=last\nlast=/SD/cores/amiga.cor|Retro mix\n");   // T290 D8: the config Last starts with follows the rename too

    // S9: delete asks twice; another key between disarms; the default clears with the file
    CHECK(hc_cfgov_delete() == 1 && hc_cfgov().ask == 1 && fk.files.count("/SD/cores/amiga/media/Retro mix.mnt"));
    hc_cfgov_move(-1);
    CHECK(hc_cfgov().ask == 0);
    hc_cfgov_move(+1);
    CHECK(hc_cfgov_delete() == 1 && hc_cfgov_delete() == 2);
    CHECK(!fk.files.count("/SD/cores/amiga/media/Retro mix.mnt") && hc_cfgov().l.n == 4 && !hc_cfg().e[0].defcfg[0]);
    CHECK(!hc_cfg().last_cfg[0] && g_state == "boot=last\nlast=/SD/cores/amiga.cor|\n");                      // ... and a delete clears it
    for (int i = 0; i < 9; i++) hc_cfgov_move(-1);
    CHECK(hc_cfgov_delete() == 0 && hc_cfgov().l.n == 4);                            // No config is not a config

    CHECK(hc_entry_defcfg(1, "x/y") == HCR_REFUSED && hc_entry_defcfg(1, "Zed") == HCR_OK && !strcmp(hc_cfg().e[1].defcfg, "Zed"));

    // the entry survives a move and the next parse (an older host would read the line without the field)
    hc_entry_move(1, -1);
    CHECK(!strcmp(hc_cfg().e[0].defcfg, "Zed"));

    // the core's hand-over: a config named in the start travels once
    // (the hand-over of the name itself: test_hostcore start_sequence; the page: test_handover)
    hc_start_config_set("Games");

    // the cap: CONFIGS_MAX + 24 files list CONFIGS_MAX (D11, T307 D5: 64)
    for (int i = 0; i < CONFIGS_MAX + 24; i++) { char f[80]; snprintf(f, sizeof(f), "/SD/cores/big/configs/c%02d.cfg", i); fk.files.insert(f); }
    hc_cfgov_forget();
    CHECK(hc_cfgov_count("/SD/cores/big.cor") == CONFIGS_MAX);
    if (argc > 1) {
        defaults_row(fk);
        take_over();
    } else {                                                             // the S4 rows read the .cor files run.sh makes: run bare, they fail and say so (never skipped)
        g_fail++;
        printf("  FAIL test_cfgov: the S4 rows (T304) need the scratch folder of tests/hostapp/run.sh (large_backup.cor, large_foreign.cor, large.cor) as the first argument\n");
    }
    printf("test_cfgov: %d checks, %d failed\n", g_pass + g_fail, g_fail);
    return g_fail != 0;
}
