// T407, T404 D10: the board's RcEnv (regclient_board.cc, the real one) and the real core table over a disk in RAM: where the table is kept, what a load gives a
// row that is there already, a .cor of the boot menu without a row, and the medium of the MultiCore folder.
#include "regclient.h"
#include "coretable.h"
#include "coretouch.h"
#include "hostfs.h"
#include "host_core.h"
#include "txp.h"
#include "cfw.h"
#include "setloc.h"
#include "sha256.h"
#include <stdio.h>
#include <string.h>
#include <map>
#include <set>
#include <string>
#include <vector>

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

struct Ram : FoFs {                                     // just enough of a disk
    std::map<std::string, std::string> files;
    std::set<std::string> dirs;
    struct H { std::string path; size_t pos; };
    bool stat(const char *p, FoStat *st)
    {
        st->dir = !files.count(p);
        st->size = files.count(p) ? files[p].size() : 0;
        return files.count(p) || dirs.count(p);
    }
    int dir_entries(const char *) { return 0; }
    bool free_bytes(const char *, uint64_t *) { return false; }
    bool same_volume(const char *, const char *) { return true; }
    void *open_read(const char *p) { if (!files.count(p)) return 0; H *h = new H; h->path = p; h->pos = 0; return h; }
    void *open_write(const char *p) { files[p] = ""; H *h = new H; h->path = p; h->pos = 0; return h; }
    int read(void *hh, void *buf, uint32_t n)
    {
        H *h = (H *)hh;
        const std::string &s = files[h->path];
        const size_t k = s.size() - h->pos < n ? s.size() - h->pos : n;
        memcpy(buf, s.data() + h->pos, k);
        h->pos += k;
        return (int)k;
    }
    bool write(void *hh, const void *buf, uint32_t n) { files[((H *)hh)->path].append((const char *)buf, n); return true; }
    bool close(void *hh) { delete (H *)hh; return true; }
    bool remove(const char *p) { return files.erase(p) > 0; }
    bool rename(const char *, const char *) { return false; }
    bool make_dir(const char *p) { dirs.insert(p); return true; }
} ram;

static std::map<std::string, int> cor_reads;
struct Cm : CmFs {                                      // hostfs.cc's HostCm::core_read
    int list(const char *, CmEntry *, int) { return -1; }
    bool core_name(const char *, char *, int) { return false; }
    bool core_read(const char *path, CmCoreRead *out)
    {
        cor_reads[path]++;
        memset((void *)out, 0, sizeof(*out));
        if (!ram.files.count(path)) return false;
        out->size = (uint32_t)ram.files[path].size();
        out->mtime = 7;
        out->named = out->large = out->shared = true;
        snprintf(out->name, sizeof(out->name), "Core");
        snprintf(out->version, sizeof(out->version), "1.0.0");
        snprintf(out->bits, sizeof(out->bits), "%064d", 5);
        return true;
    }
} cm;

// ---- what regclient_board.cc takes from the board ------------------------------------------------------------------------------------------------
static BootCfg cfg;
static bool full_entry;
FoFs *hostfs_fo(void) { return &ram; }
CmFs *hostfs_cm(void) { return &cm; }
void hostfs_set_clock(uint32_t (*)(void)) { }
int hostfs_media(HostDirEntry *, int) { return 0; }
int hostfs_visit(const char *, void (*)(void *, const RcFile &), void *) { return -1; }
int hostfs_load_sure(const char *, char *, int) { return -1; }
bool hostfs_save(const char *, const char *, const void *, int) { return false; }
bool hostfs_stat(const char *, uint32_t *, uint32_t *) { return false; }
int hostfs_list(const char *, HostDirEntry *, int, bool) { return -1; }
int hostfs_list_files(const char *, HostDirEntry *, int, const char *) { return -1; }
FileSource::FileSource(const char *) : file(0), sz(0) { }
FileSource::~FileSource() { }
bool FileSource::read(uint32_t, void *, uint32_t) { return false; }
const BootCfg &hc_cfg(void) { return cfg; }
const char *hc_ebitsha(int) { return ""; }
bool hc_efull(int) { return full_entry; }
bool hc_bitsha_now(const char *, char *) { return false; }
int hc_entry_add(const char *, const char *, const char *, unsigned, unsigned, unsigned, const char *) { return 1; }
bool cfw_is_name(const char *) { return false; }
int hc_entry_remove(int) { return 1; }
int hc_convert_quiet(const char *, const char *, int (*)(void *, uint32_t, uint32_t), void *, char *, int) { return 5; }
void hc_cfgov_forget(void) { }
bool hc_txp_place(void) { return false; }
void hc_txp_gone(const char *) { }
const char *txu_running_version = "0.4.1";
bool rs_show_test(void) { return false; }
bool rs_show_test_set(bool) { return false; }
uint32_t getFpgaCapabilities(void) { return 0; }
unsigned int xTaskGetTickCount(void) { return 0; }
const char *cfw_title(const CfwInfo &) { return ""; }
cor_result_t cor_probe(CorSource &, CorInfo &) { return COR_ERR_IO; }
const char *cor_result_str(cor_result_t) { return ""; }
cfw_result_t cfw_probe(CorSource &, uint32_t, CfwInfo &) { return CFW_OK; }
const char *cfw_result_str(cfw_result_t) { return ""; }
uint32_t cfw_host_idcode(void) { return 0; }
txp_result_t txp_probe(CorSource &, TxpInfo &) { return TXP_OK; }
int cm_cores_dirs_fn(bool (*)(void *, const char *), void *, const char *, char [2][CM_PATH]) { return 0; }
void cm_cores_path(const char *medium, const char *pre, char *out, int cap) { snprintf(out, (size_t)cap, "/%s%s/cores", medium, pre); }

static void pointer(SetMedium mc, SetState st)
{
    setloc_set_pointer(mc, true, 0, mc == SETM_FLASH ? "" : "/MultiCore");
    setloc_set_state(st);
    snprintf(setloc_global().root, sizeof(setloc_global().root), "%s", mc != SETM_FLASH && st == SETS_THERE ? "/SD" : "");
}

int main()
{
    RcEnv &env = rc_board_env();
    const char *COR = "/SD/MultiCore/cores/a.cor", *TBL = "/SD/MultiCore/caches/cores.tbl";
    ram.files[COR] = "cor";
    char m[RC_MEDIUM_MAX];
    RcCor c;

    // F1: settings in the flash, no MultiCore folder: the table is not written anywhere
    pointer(SETM_FLASH, SETS_UNKNOWN);
    CHECK(env.cor_row(COR, 3, 7, true, &c) && c.ok);
    env.cor_save();
    CHECK(ram.files.size() == 1);
    CHECK(env.folder_medium(m, sizeof(m)) == 0);                                       // T404 D10: none named: today's rule

    // a folder: the table lies in its caches; T404 D10: its medium, there and away
    pointer(SETM_SD, SETS_THERE);
    CHECK(env.folder_medium(m, sizeof(m)) == 1 && !strcmp(m, "SD"));
    env.cor_save();
    CHECK(ram.files.count(TBL) == 1);
    pointer(SETM_SD, SETS_MISSING);
    CHECK(env.folder_medium(m, sizeof(m)) == 2 && !strcmp(m, "SD"));
    pointer(SETM_USB, SETS_MISSING);
    CHECK(env.folder_medium(m, sizeof(m)) == 2 && !strcmp(m, "USB"));
    pointer(SETM_SD, SETS_THERE);

    // F3: F8 read the .cor before the file was loaded: the row takes the file's SHA-256 and record, and they are not lost at the next write
    const std::string sha(64, 'a');
    {
        CoreTable a(cm);
        RcCor r;
        CHECK(a.rc_row(COR, 3, 7, true, &r));
        a.rc_note(COR, "url=u\n", sha.c_str());
        CHECK(a.save(ram, TBL));
        CoreTable b(cm);
        CmCoreRead *rd = new CmCoreRead;
        CHECK(b.core_read(COR, rd));
        delete rd;
        CHECK(b.load(ram, TBL) && b.rc_row(COR, 3, 7, false, &r) && r.sha == sha && r.have_source && !strcmp(r.source, "url=u\n"));
        CHECK(!b.dirty() || b.save(ram, TBL));
        CoreTable d(cm);
        CHECK(d.load(ram, TBL) && d.rc_row(COR, 3, 7, false, &r) && r.sha == sha && r.have_source && !d.dirty());
    }

    // T419 D5: F8, the setup and the start search get the table of the card through host_cores(); saved by host_table_save, never to the flash
    CHECK(host_cores() == &host_table() && host_table().entries() >= 1);
    {
        const std::string was = ram.files[TBL];
        ram.files.erase(TBL);
        pointer(SETM_FLASH, SETS_UNKNOWN);
        const size_t n = ram.files.size();
        host_table_save();
        CHECK(ram.files.size() == n);
        pointer(SETM_SD, SETS_THERE);
        ram.files[TBL] = was;
    }

    // F6: a .cor of the boot menu without a row is read once through the table
    const char *OTHER = "/SD/MultiCore/cores/b.cor";
    ram.files[OTHER] = "cor2";
    cfg.n = 1;
    snprintf(cfg.e[0].path, sizeof(cfg.e[0].path), "%s", OTHER);
    full_entry = true;
    char bits[65];
    snprintf(bits, sizeof(bits), "%064d", 5);
    CHECK(env.bits_in_menu(bits) && env.bits_in_menu(bits) && cor_reads[OTHER] == 1);

    printf("test_boardenv: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
