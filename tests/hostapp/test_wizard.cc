// T294: the setup wizard's pure parts (host/app/lib/wizard.cc) - the flow file (S5), the edit of one .cfg item (D7's host half), the core folders (S8),
// the cores of every medium - and the wizard's ROM list (coremaint.cc cm_rom_list, S9) over a RAM disk. Happy path only (coordinator brief, 2026-12-12).
//   argv[1] = the record of cores/c128/app/desc.toml (run.sh makes it)
#include "wizard.h"
#include <stdio.h>
#include <string.h>
#include <map>
#include <set>
#include <string>
#include <vector>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
#define CHECK_STR(a, b) do { std::string _a = (a), _b = (b); if (_a != _b) { printf("FAIL %s:%d \"%s\" vs \"%s\"\n", __FILE__, __LINE__, _a.c_str(), _b.c_str()); fails++; } } while (0)

typedef std::vector<uint8_t> Bytes;

struct Ram : FoFs, CmFs {
    std::map<std::string, Bytes> files;
    std::set<std::string> dirs;
    std::map<std::string, Bytes> records;
    struct H { std::string path; size_t pos; bool w; };
    void put(const std::string &p, const std::string &data)
    {
        files[p] = Bytes(data.begin(), data.end());
        for (size_t s = p.find('/', 1); s != std::string::npos; s = p.find('/', s + 1)) dirs.insert(p.substr(0, s));
    }
    void putn(const std::string &p, size_t n) { put(p, std::string(n, 'x')); }
    bool stat(const char *path, FoStat *st)
    {
        if (files.count(path)) { st->dir = false; st->size = files[path].size(); return true; }
        if (dirs.count(path)) { st->dir = true; st->size = 0; return true; }
        return false;
    }
    int dir_entries(const char *) { return 0; }
    bool free_bytes(const char *, uint64_t *) { return false; }
    bool same_volume(const char *, const char *) { return true; }
    void *open_read(const char *path) { if (!files.count(path)) return 0; return new H{ path, 0, false }; }
    void *open_write(const char *path) { files[path].clear(); return new H{ path, 0, true }; }
    int read(void *hh, void *buf, uint32_t n)
    {
        H *h = (H *)hh;
        Bytes &b = files[h->path];
        size_t k = b.size() - h->pos < n ? b.size() - h->pos : n;
        memcpy(buf, b.data() + h->pos, k);
        h->pos += k;
        return (int)k;
    }
    bool write(void *hh, const void *buf, uint32_t n) { H *h = (H *)hh; files[h->path].insert(files[h->path].end(), (const uint8_t *)buf, (const uint8_t *)buf + n); return true; }
    bool close(void *hh) { delete (H *)hh; return true; }
    bool remove(const char *) { return false; }
    bool rename(const char *, const char *) { return false; }
    bool make_dir(const char *path) { std::string p = path; dirs.insert(p); return true; }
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
    bool core_name(const char *, char *name, int n) { snprintf(name, n, "Core"); return true; }
    bool core_roms(const char *p, CmRows *out) { return records.count(p) && cm_rows_from_record(records[p].data(), (uint32_t)records[p].size(), out); }
    bool core_setting(const char *p, const char *k, const char *v, char *s, int sc, char *d, int dc)
    {
        return records.count(p) && cm_setting_from_record(records[p].data(), (uint32_t)records[p].size(), k, v, s, sc, d, dc);
    }
};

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

int main(int argc, char **argv)
{
    static WzFlow fl;
    char why[120];
    {   // S5: the built-in flow is D4's six steps
        wz_flow_default(&fl);
        CHECK(fl.n == 6);
        const int types[6] = { WZT_INFO, WZT_PICTURE, WZT_FOLDERS, WZT_ROMS, WZT_INFO, WZT_INFO };
        for (int i = 0; i < 6 && i < fl.n; i++) CHECK(fl.step[i].type == types[i]);
        CHECK_STR(fl.step[0].title, "Welcome");
        CHECK(fl.n == 6 && !strcmp(fl.step[1].setting, "System Mode") && !strcmp(fl.step[1].value, "PAL-60") && fl.step[1].yes[0] && fl.step[1].no[0]);
        CHECK(fl.n == 6 && strstr(fl.step[5].text, "F8 > Setup starts it again"));
        CHECK(fl.n == 6 && strchr(fl.step[0].text, '\n'));                     // an array of lines, joined by newlines
    }
    {   // S5: a file of its own replaces it; keys the host does not know are skipped
        const char *t = "version = 1  # a note\n[[step]]\ntype = \"roms\"\ntitle = \"Only ROMs\"\nicon = \"x\"\ntext = [\n  \"a\", # first\n  \"b \\\"q\\\"\",\n]\n";
        CHECK(wz_flow_parse(t, (int)strlen(t), &fl, why, sizeof(why)));
        CHECK(fl.n == 1 && fl.step[0].type == WZT_ROMS);
        CHECK(fl.n == 1 && !strcmp(fl.step[0].title, "Only ROMs") && !strcmp(fl.step[0].text, "a\nb \"q\""));
    }
    {   // S5: a file that does not parse says the line and why; the caller runs the built-in flow
        const char *t = "[[step]]\ntype = \"info\"\ntitle = \"A\"\n[[step]]\ntype = \"movie\"\ntitle = \"B\"\n";
        CHECK(!wz_flow_parse(t, (int)strlen(t), &fl, why, sizeof(why)) && fl.n == 0);
        CHECK(strstr(why, "line 5") && strstr(why, "movie"));
    }
    {   // D7's host half: one item into a section, the rest of the file as it was
        const char *in = "[Video]\nMode=From the screen\n\n[Core Defaults]\nScale=Fit\n\n[Host Settings]\nProtect Flash from updates=Off\n";
        char out[512];
        int n = wz_cfg_set(in, (int)strlen(in), out, sizeof(out), "Core Defaults", "System Mode", "PAL-60");
        CHECK_STR(n > 0 ? out : "", "[Video]\nMode=From the screen\n\n[Core Defaults]\nScale=Fit\nSystem Mode=PAL-60\n\n[Host Settings]\nProtect Flash from updates=Off\n");
        char again[512];
        n = wz_cfg_set(out, n, again, sizeof(again), "core defaults", "System Mode", "PAL");               // the item replaced; the section found as the core's reader finds it (case-blind)
        CHECK_STR(n > 0 ? again : "", "[Video]\nMode=From the screen\n\n[Core Defaults]\nScale=Fit\nSystem Mode=PAL\n\n[Host Settings]\nProtect Flash from updates=Off\n");
        char v[24];
        CHECK(wz_cfg_get(again, n, "Core Defaults", "System Mode", v, sizeof(v)) && !strcmp(v, "PAL"));
        n = wz_cfg_set("", 0, out, sizeof(out), "Core Defaults", "System Mode", "PAL-60");                  // no file: the section alone
        CHECK_STR(n > 0 ? out : "", "[Core Defaults]\nSystem Mode=PAL-60\n\n");
        CHECK(wz_cfg_set(in, (int)strlen(in), out, 40, "Core Defaults", "System Mode", "PAL-60") < 0);     // does not fit: refused, never cut
    }
    Ram *r = new Ram;
    r->putn("/SD/cores/c128.cor", 100);
    r->putn("/SD/cores/c128/roms/1541.rom", 16384);
    r->putn("/SD/cores/new.cor", 100);
    r->putn("/Flash/cores/tiny.cor", 100);                                    // the flash is not a medium of the cores (as cm_scan)
    r->putn("/Usb0/cores/vc20.cor", 100);
    r->dirs.insert("/SD/cores/c128/saves");
    r->dirs.insert("/SD/cores/c128/configs");
    {   // the cores of every medium but the flash
        WzCore c[8];
        int found = 0, n = wz_cores(*r, c, 8, &found);
        CHECK(n == 3 && found == 3);
        char p[CM_PATH];
        wz_core_path(c[0], p, sizeof(p));
        CHECK_STR(p, "/SD/cores/c128.cor");
    }
    {   // S8: a core without its folders gets them, what exists stays
        CHECK(!wz_folder_missing(*r, "/SD/cores/c128.cor"));
        CHECK(wz_folder_missing(*r, "/SD/cores/new.cor"));
        char failed[CM_PATH + 16];
        CHECK(wz_folder_make(*r, "/SD/cores/new.cor", failed, sizeof(failed)) && !failed[0]);
        CHECK(r->dirs.count("/SD/cores/new") && r->dirs.count("/SD/cores/new/roms") && r->dirs.count("/SD/cores/new/saves") && r->dirs.count("/SD/cores/new/configs"));
        CHECK(!wz_folder_missing(*r, "/SD/cores/new.cor"));
        CHECK(r->files.count("/SD/cores/c128/roms/1541.rom"));
    }
    if (argc >= 2) {   // S9 and the picture step's list: the C128's record
        Bytes rec;
        CHECK(slurp(argv[1], &rec));
        r->records["/SD/cores/c128.cor"] = rec;
        char store[48], def[24];
        CHECK(r->core_setting("/SD/cores/c128.cor", "System Mode", "PAL-60", store, sizeof(store), def, sizeof(def)));
        CHECK_STR(store, "C128 Settings");
        CHECK_STR(def, "PAL");
        CHECK(!r->core_setting("/SD/cores/c128.cor", "System Mode", "SECAM", store, sizeof(store), def, sizeof(def)));
        static CmRomList rl;
        CHECK(cm_rom_list(*r, &rl));
        CHECK(rl.n == 3 && rl.found == 3);
        const CmRomCore *c = 0;
        for (int i = 0; i < rl.n; i++) if (!strcmp(rl.core[i].file, "c128.cor")) c = &rl.core[i];
        CHECK(c && c->folder && c->have < c->need);
        // every accepted name of the system image, VICE's included (T289), with its role; printed so the run log shows the text the foot gets
        CHECK(c && strstr(c->missing, "C128 system ROM image: boot0.rom, c128.rom") != 0);
        if (c) printf("c128 missing: %s\n", c->missing);
    } else {
        printf("SKIP the record part: no record file given\n");
    }
    delete r;
    printf("test_wizard: %s (%d failed)\n", fails ? "FAIL" : "PASS", fails);
    return fails ? 1 : 0;
}
