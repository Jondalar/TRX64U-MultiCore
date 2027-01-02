// Host test of the registry client (apps/registry/src/regclient.cc, T239.4.2; the app registry.u2a since D9): the list, the filters and marks, install, update, bind, remove, the
// sources, host updates. It runs on a RAM disk, with a fake https_get / https_gate (the transfer is the TLS agent's, host/app/lib/https.h) and the real
// bootcfg.cc, fileops.cc, cor.cc and sha256.c. The fixtures are made by run_regclient.sh with tools/cor_pack.py (real .cor files); the index is the
// registry's own output (tests/hostapp/regindex-t50.json, tools/indexgen.py).
//   test_regclient FIXDIR     (FIXDIR holds a1.cor a2.cor a4.cor hooks.cor host.bin and regindex-t50.json)
#include "regclient.h"
#include "corerepair.h"
#include "regrow.h"
#include "regapp.h"
#include "libapi.h"
#include "coretable.h"
#include "cor.h"
#include "sha256.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>
#include <map>
#include <set>
#include <string>
#include <vector>
#include "fw_part.h"

static int fails, checks;
static int g_mark;
#define RC_KEEP_FILE     "/Flash/trx/registry.idx"      // the places TEnv answers with (RcEnv's defaults); the app takes them from the host, it names none itself (T358 review F1)
#define RC_SESSIONS_FILE "/Flash/trx/tls.sessions"
#define PASS(msg) do { if (fails == g_mark) printf("%s", msg); } while (0)
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

typedef std::vector<uint8_t> Bytes;

static Bytes slurp(const std::string &p)
{
    Bytes b;
    FILE *f = fopen(p.c_str(), "rb");
    if (!f) { printf("cannot read %s\n", p.c_str()); fails++; return b; }
    uint8_t buf[4096];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) b.insert(b.end(), buf, buf + n);
    fclose(f);
    return b;
}

static std::string sha_of(const Bytes &b)
{
    sha256_t c; uint8_t d[32]; char hex[65];
    sha256_init(&c); sha256_update(&c, b.empty() ? (const uint8_t *)"" : &b[0], (uint32_t)b.size()); sha256_final(&c, d); sha256_hex(d, hex);
    return hex;
}

// ---- a RAM disk -----------------------------------------------------------------------------------------------------------------------------

struct PowerCut { };                                      // T412 S6: thrown where the power goes; the files stay as they are

struct RamFs : FoFs {
    struct H { std::string path; size_t pos; };
    std::map<std::string, Bytes> files;
    std::set<std::string> dirs;
    int64_t room;                                         // bytes left on every volume, -1 = plenty
    int renames;
    std::set<std::string> rename_refused;                 // a rename to one of these fails (review A4)
    bool write_fails;                                     // every write fails
    bool write_fails_once;                                // the next one does
    const char *busy;                                     // the flash drive's lock is held by another job: every open for writing is refused and busy_why says who (fix check B2-a)
    std::set<std::string> remove_refused;                 // a remove of one of these fails
    std::map<std::string, int> reads;                     // T347 S12: read() calls per file
    std::map<std::string, uint32_t> mt;                   // a date a test sets; else one that follows the bytes
    int stats = 0, opens = 0;                             // T407 S1, S2: directory entries asked, files opened
    uint32_t mtime_of(const std::string &p)
    {
        if (mt.count(p)) return mt[p];
        const std::string h = sha_of(files[p]);
        return (uint32_t)strtoul(h.substr(0, 7).c_str(), 0, 16) + 1;
    }
    int cut_rename = 0;                                   // T412 S6: the power goes after that many more renames (0: never)
    RamFs() : room(-1), renames(0), write_fails(false), write_fails_once(false), busy(0) { dirs.insert("/SD"); dirs.insert("/Usb0"); dirs.insert("/Flash"); }
    static std::string parent(const std::string &p) { return p.substr(0, p.rfind('/')); }
    bool stat(const char *path, FoStat *st)
    {
        std::string p = path;
        stats++;
        if (files.count(p)) { st->dir = false; st->size = files[p].size(); st->mtime = mtime_of(p); return true; }
        if (dirs.count(p)) { st->dir = true; st->size = 0; return true; }
        return false;
    }
    int dir_entries(const char *) { return 0; }
    bool free_bytes(const char *, uint64_t *b) { if (room < 0) return false; *b = (uint64_t)room; return true; }
    bool same_volume(const char *, const char *) { return true; }
    void *open_read(const char *path) { if (!files.count(path)) return 0; opens++; H *h = new H; h->path = path; h->pos = 0; return h; }
    const char *busy_why() { return busy; }
    void *open_write(const char *path)
    {
        if (busy) return 0;
        if (!dirs.count(parent(path))) return 0;            // the folder has to be there, as on FAT
        files[path] = Bytes();
        H *h = new H; h->path = path; h->pos = 0; return h;
    }
    int read(void *hh, void *buf, uint32_t n)
    {
        H *h = (H *)hh; Bytes &b = files[h->path];
        reads[h->path]++;
        size_t k = b.size() - h->pos < n ? b.size() - h->pos : n;
        if (k) memcpy(buf, &b[0] + h->pos, k);
        h->pos += k; return (int)k;
    }
    bool write(void *hh, const void *buf, uint32_t n)
    {
        if (write_fails) return false;
        if (write_fails_once) { write_fails_once = false; return false; }
        H *h = (H *)hh; Bytes &b = files[h->path];
        b.insert(b.end(), (const uint8_t *)buf, (const uint8_t *)buf + n);
        return true;
    }
    bool close(void *hh) { delete (H *)hh; return true; }
    bool remove(const char *path) { std::string p = path; if (remove_refused.count(p)) return false; if (files.erase(p)) return true; return dirs.erase(p) > 0; }
    bool rename(const char *from, const char *to)
    {
        if (!files.count(from) || files.count(to) || rename_refused.count(to)) return false;     // FatFs f_rename: the target must not exist
        files[to] = files[from]; files.erase(from); renames++;
        mt.erase(to);
        if (mt.count(from)) { mt[to] = mt[from]; mt.erase(from); }        // a rename keeps the date, as on FAT
        if (cut_rename && !--cut_rename) throw PowerCut();
        return true;
    }
    bool make_dir(const char *path) { if (files.count(path)) return false; if (!dirs.count(parent(path))) return false; dirs.insert(path); return true; }
    void put(const std::string &p, const Bytes &b) { files[p] = b; }
    void put(const std::string &p, const char *t) { files[p] = Bytes((const uint8_t *)t, (const uint8_t *)t + strlen(t)); }
    bool has(const std::string &p) { return files.count(p) > 0; }
    int count_suffix(const char *suf)
    {
        int n = 0; size_t l = strlen(suf);
        for (std::map<std::string, Bytes>::iterator i = files.begin(); i != files.end(); ++i)
            if (i->first.size() > l && !i->first.compare(i->first.size() - l, l, suf)) n++;
        return n;
    }
};

// ---- the web: https.h's two functions, faked ------------------------------------------------------------------------------------------------

static std::map<std::string, Bytes> web;
static std::map<std::string, int> web_status;
static std::vector<std::string> web_log;
static HttpsGate gate_state;
static bool gate_ok = true;
static std::string corrupt_only;               // when set, only the URL that contains it is corrupted
static int corrupt_url = 0;                    // 1: flip one byte of every body served
static int64_t cut_after = -1;                 // >= 0: the connection is lost after that many bytes of the file
static int cancel_after = -1;
// D13: what the asset host does with a range, and where the bodies of a file break off
enum { RANGE_TAKEN = 0, RANGE_IGNORED, RANGE_WRONG };   // 206 from the byte asked; 200 with the whole file; 206 from half that byte
static int range_mode = RANGE_TAKEN;
static std::vector<int64_t> cuts;              // the body of the k-th request of a file (not an index) breaks off at this byte of the file; one taken per request
static std::vector<int64_t> web_from;          // the byte each request asked from (0: no range)
static int64_t flip_first = -1;                // >= 0: the first request of a file brings this byte of it changed (the later ones bring it right)

// D10, D11: the watch and the kept TLS sessions of https.h, faked (the sessions are an opaque image here: run_https.sh tests the real ones)
static https_watch_fn g_watch;
static void *g_watch_ctx;
static RcWatch *press_back;                   // D10: the screen's <- comes when the body has reached press_at bytes (the screen sets the watch's cancel)
static int64_t press_at;
static int watch_calls;
void https_watch(https_watch_fn fn, void *ctx) { g_watch = fn; g_watch_ctx = ctx; }
static Bytes g_sess;                          // the image the fake https.cc holds ("TRXTLSS1" + 1 count byte at 8 + anything)
static bool g_sess_changed;
static int g_sess_takes;
static uint32_t g_utc = 1797600000;           // 2026-12-18
int https_sessions_take(const uint8_t *img, size_t n)
{
    g_sess_takes++;
    if (n == 0) { g_sess.clear(); g_sess_changed = false; return 0; }
    if (n < 12 || memcmp(img, "TRXTLSS1", 8)) { g_sess.clear(); g_sess_changed = true; return -1; }
    g_sess.assign(img, img + n); g_sess_changed = false; return img[8];
}
int https_sessions_image(uint8_t *out, size_t cap)
{
    Bytes b = g_sess;
    if (b.empty()) { const char e[12] = { 'T', 'R', 'X', 'T', 'L', 'S', 'S', '1', 0, 0, 0, 0 }; b.assign(e, e + 12); }
    if (b.size() > cap) return -1;
    memcpy(out, &b[0], b.size()); g_sess_changed = false; return (int)b.size();
}
bool https_sessions_changed(void) { return g_sess_changed; }
bool https_last_resumed(void) { return false; }
uint32_t https_utc(void) { return g_utc; }
// a transfer's handshake keeps a session for its host (the fake: one byte per host, the count at 8)
static void fake_ticket(const char *url)
{
    if (g_sess.empty()) { const char e[12] = { 'T', 'R', 'X', 'T', 'L', 'S', 'S', '1', 0, 0, 0, 0 }; g_sess.assign(e, e + 12); }
    g_sess[8] = 1; g_sess.push_back((uint8_t)strlen(url)); g_sess_changed = true;
}


bool https_gate(HttpsGate *g)
{
    *g = gate_state;
    return gate_ok;
}

static int watch(int what, const char *url, int64_t n)
{
    watch_calls++;
    return g_watch ? g_watch(g_watch_ctx, what, "github.com", n) : 0;
}

int https_get_from(const char *url, int64_t from, int64_t *start, https_sink sink, void *ctx, char *why, int whylen)
{
    if (start) *start = -1;
    web_log.push_back(url);
    web_from.push_back(from);
    if (watch(HTTPS_W_CONNECT, url, 0)) { snprintf(why, whylen, "Cancelled"); return -1; }
    fake_ticket(url);
    if (!web.count(url)) { snprintf(why, whylen, "no such file"); return web_status.count(url) ? web_status[url] : 404; }
    Bytes b = web[url];
    if (corrupt_url && !b.empty() && (corrupt_only.empty() || std::string(url).find(corrupt_only) != std::string::npos)) b[b.size() / 2] ^= 0x01;
    if (flip_first >= 0 && flip_first < (int64_t)b.size() && !strstr(url, "/releases/download/index/")) { b[(size_t)flip_first] ^= 0x01; flip_first = -1; }
    int st = 200;                                                  // D13: the answer to a range
    size_t at = 0;
    if (from > 0 && range_mode != RANGE_IGNORED) {
        st = 206;
        at = (size_t)(range_mode == RANGE_WRONG ? from / 2 : from);
    }
    if (start) *start = (int64_t)at;
    int64_t cut = cut_after;
    if (!cuts.empty() && !strstr(url, "/releases/download/index/")) { cut = cuts.front(); cuts.erase(cuts.begin()); }
    if (watch(HTTPS_W_BODY, url, (int64_t)(b.size() - at))) { snprintf(why, whylen, "Cancelled"); return -1; }
    while (at < b.size()) {
        size_t n = b.size() - at < 1000 ? b.size() - at : 1000;
        if (cut >= 0 && (int64_t)(at + n) > cut) {                 // the bytes before the break still come
            if (cut > (int64_t)at && sink(ctx, &b[at], (size_t)(cut - (int64_t)at))) { snprintf(why, whylen, "stopped"); return -1; }
            snprintf(why, whylen, "connection lost");
            return -1;
        }
        if (press_back && (int64_t)at >= press_at) {
            press_back->cancel = true;
        }
        if (watch(HTTPS_W_POLL, url, 0)) { snprintf(why, whylen, "Cancelled"); return -1; }
        if (sink(ctx, &b[at], n)) { snprintf(why, whylen, "stopped"); return -1; }
        at += n;
    }
    return st;
}
int https_get(const char *url, https_sink sink, void *ctx, char *why, int whylen) { return https_get_from(url, 0, 0, sink, ctx, why, whylen); }
// T407 E9: a server with marks: an URL in web_etag answers 304 to its own mark and names it with a 200
static std::map<std::string, std::string> web_etag;
static std::vector<std::string> web_marks;          // the mark each request carried
static int bodies_sent;
int https_get_marked(const char *url, const char *mark, char *etag, int ecap, https_sink sink, void *ctx, char *why, int whylen)
{
    web_marks.push_back(mark ? mark : "");
    if (etag && ecap > 0) etag[0] = 0;
    if (mark && mark[0] && web_etag.count(url) && web_etag[url] == mark) {
        web_log.push_back(url);
        web_from.push_back(0);
        snprintf(why, whylen, "github.com answered HTTP 304");
        return 304;
    }
    const int st = https_get_from(url, 0, 0, sink, ctx, why, whylen);
    if (st == 200) {
        bodies_sent++;
        if (etag && web_etag.count(url)) snprintf(etag, ecap, "%s", web_etag[url].c_str());
    }
    return st;
}
static int g_close_all = 0;
void https_close_all(void) { g_close_all++; }                          // T331 P1: the client's destructor ends the kept connections

// ---- T407: the host's core table (coretable.cc, the board's) over the RAM disk ----------------------------------------------------------------
CmFs *hostfs_cm(void) { return 0; }                                    // only host_table() asks for it; the test makes its own table
void cm_cores_path(const char *medium, const char *pre, char *out, int cap) { snprintf(out, (size_t)cap, "/%s%s/cores", medium, pre); }

// ---- the board, faked -----------------------------------------------------------------------------------------------------------------------

struct MemSrc : CorSource {
    const Bytes &b;
    explicit MemSrc(const Bytes &x) : b(x) { }
    uint32_t size() { return (uint32_t)b.size(); }
    bool read(uint32_t off, void *buf, uint32_t len) { if ((uint64_t)off + len > b.size()) return false; memcpy(buf, &b[off], len); return true; }
};

struct RamCm : CmFs {                                                   // what hostfs.cc's HostCm::core_read gives the table, counted per .cor
    RamFs &ram;
    std::map<std::string, std::string> &bits_of;
    std::map<std::string, int> cors;
    RamCm(RamFs &r, std::map<std::string, std::string> &b) : ram(r), bits_of(b) { }
    int list(const char *, CmEntry *, int) { return -1; }
    bool core_name(const char *, char *, int) { return false; }
    bool core_read(const char *path, CmCoreRead *out)
    {
        cors[path]++;
        out->size = out->mtime = 0;
        out->named = out->roms = out->large = false;
        out->shared = true;
        out->name[0] = out->version[0] = out->bits[0] = 0;
        if (!ram.files.count(path)) return false;
        MemSrc s(ram.files[path]);
        CorInfo ci;
        const cor_result_t r = cor_probe(s, ci);
        out->size = (uint32_t)ram.files[path].size();
        out->mtime = ram.mtime_of(path);
        if (r == COR_ERR_LARGE) {
            out->large = true;
            out->named = ci.name[0] != 0;
            snprintf(out->name, sizeof(out->name), "%s", ci.name);
            snprintf(out->version, sizeof(out->version), "%s", ci.version);
            snprintf(out->bits, sizeof(out->bits), "%s", bits_of.count(path) ? bits_of[path].c_str() : ci.sha[COR_PART_FULL]);
        }
        return true;
    }
};

struct TEnv : RcEnv {
    RamFs ram, cache;                                                   // cache: the caches folder (the table's file)
    std::map<std::string, std::string> bits_of;
    RamCm cm{ram, bits_of};
    CoreTable *tab = new CoreTable(cm);
    int scans = 0;
    std::set<std::string> scan_broken, scan_dead;                       // E6: a listing that breaks off, a folder that cannot be read
    ~TEnv() { delete tab; }
    void power_cycle() { delete tab; tab = new CoreTable(cm); cache.dirs.insert("/SD/MultiCore"); tab->load(cache, "/SD/MultiCore/caches/cores.tbl"); }
    int cor_opens() { int n = 0; for (std::map<std::string, int>::iterator i = cm.cors.begin(); i != cm.cors.end(); ++i) n += i->second; return n; }
    int scan(const char *dir, void (*put)(void *ctx, const RcFile &f), void *ctx)
    {
        scans++;
        if (scan_dead.count(dir)) return -1;
        std::string p = std::string(dir) + "/";
        std::map<std::string, bool> names;                              // name -> folder
        for (std::set<std::string>::iterator i = ram.dirs.begin(); i != ram.dirs.end(); ++i)
            if (!i->compare(0, p.size(), p) && i->find('/', p.size()) == std::string::npos) names[i->substr(p.size())] = true;
        for (std::map<std::string, Bytes>::iterator i = ram.files.begin(); i != ram.files.end(); ++i) {
            if (i->first.compare(0, p.size(), p)) continue;
            size_t sl = i->first.find('/', p.size());
            if (sl == std::string::npos) names[i->first.substr(p.size())] = false;
            else names[i->first.substr(p.size(), sl - p.size())] = true;
        }
        size_t k = 0;
        const bool broken = scan_broken.count(dir) > 0;
        for (std::map<std::string, bool>::iterator i = names.begin(); i != names.end(); ++i, ++k) {
            if (broken && k >= names.size() / 2) break;
            RcFile f;
            memset(&f, 0, sizeof(f));
            if (i->first.size() >= sizeof(f.name)) continue;
            snprintf(f.name, sizeof(f.name), "%s", i->first.c_str());
            f.dir = i->second;
            if (!f.dir) { f.size = (uint32_t)ram.files[p + i->first].size(); f.mtime = ram.mtime_of(p + i->first); }
            put(ctx, f);
        }
        return broken ? -2 : 0;
    }
    bool cor_row(const char *path, uint32_t size, uint32_t mtime, bool read, RcCor *out) { return tab->rc_row(path, size, mtime, read, out); }
    void cor_note(const char *path, const char *source, const char *sha) { tab->rc_note(path, source, sha); }
    void cor_before(const char *path, const RcCor &c) { tab->rc_before(path, c); }
    void cor_seen(const char *dir, const RcFile *f, int n, bool whole) { tab->rc_seen(dir, f, n, whole); }
    void cor_known(const char *dir, void (*put)(void *ctx, const RcFile &f), void *ctx) { tab->rc_known(dir, put, ctx); }
    int fm = 0, saves = 0, txp_opens = 0;                                            // T404 D10; T407 F11, F12
    std::string fmed;
    int folder_medium(char *out, int cap) { snprintf(out, cap, "%s", fmed.c_str()); return fm; }
    void cor_save() { saves++; cache.dirs.insert("/SD/MultiCore"); tab->save(cache, "/SD/MultiCore/caches/cores.tbl"); }
    int patch_folders(char out[2][RC_CDIR_MAX]) { if (no_sd) return 0; snprintf(out[0], RC_CDIR_MAX, "/SD/patches"); return 1; }
    BootCfg cfg;
    std::vector<std::string> mediav;
    int type;
    std::string hostv;
    bool test_on, test_store_ok;
    std::string srctext;
    bool src_store_ok;
    std::vector<std::string> logs;
    std::vector<std::string> touched_paths;
    int menu_add_fails;
    bool menu_cut = false;             // T412 S6: the power goes before the line is saved
    std::string keep_at, sess_at;      // T358 review F1: where the host's settings block says the two files lie; both empty: the flash drive's own places (RcEnv's defaults)
    bool settings_gone;                // the settings medium is not there: null
    const char *keep_file() { return settings_gone ? 0 : keep_at.empty() ? RcEnv::keep_file() : keep_at.c_str(); }
    const char *sessions_file() { return settings_gone ? 0 : sess_at.empty() ? RcEnv::sessions_file() : sess_at.c_str(); }
    TEnv() : type(2), hostv("0.3.4"), test_on(false), test_store_ok(true), src_store_ok(true), menu_add_fails(0), settings_gone(false)
    {
        bootcfg_init(&cfg);
        mediav.push_back("SD");
        mediav.push_back("Usb0");
    }
    FoFs &fs() { return ram; }
    int fpga_type() { return type; }
    int media(char out[][RC_MEDIUM_MAX], int max)
    {
        int n = 0;
        for (size_t i = 0; i < mediav.size() && n < max; i++) snprintf(out[n++], RC_MEDIUM_MAX, "%s", mediav[i].c_str());
        return n;
    }
    const BootCfg &boot() { return cfg; }
    int boot_add(const char *path, char *why, int whylen)
    {
        if (menu_cut) throw PowerCut();
        if (menu_add_fails == 1) { snprintf(why, whylen, "the check refused it"); return 1; }
        const char *b = strrchr(path, '/');
        FoStat st;
        std::string real = path;                                     // FAT: the case of a name does not count
        for (std::map<std::string, Bytes>::iterator i = ram.files.begin(); i != ram.files.end(); ++i) if (!strcasecmp(i->first.c_str(), path)) real = i->first;
        ram.stat(real.c_str(), &st);
        char hash[65];
        snprintf(hash, sizeof(hash), "%s", sha_of(ram.files[real]).c_str());
        const bool added = bootcfg_add(&cfg, b ? b + 1 : path, path, hash, (unsigned)st.size, st.mtime ? st.mtime : 1, 9);
        if (menu_add_fails == 2) { snprintf(why, whylen, "the boot menu could not be written"); return 1; }     // as hc_entry_add: the line in memory has changed
        return added ? 0 : 1;
    }
    int boot_remove(int i) { bootcfg_remove(&cfg, i); return 0; }
    // T374: the host's converter, faked: it takes only the right file, reports three passes and writes `fw_cor` as the .cor
    Bytes fw_want, fw_cor;
    int fw_result = RCR_OK, fw_calls = 0;
    int fw_make(const char *fw, const char *cor, int (*prog)(void *, uint32_t, uint32_t), void *ctx, char *why, int whylen)
    {
        fw_calls++;
        if (ram.files[fw] != fw_want) { snprintf(why, whylen, "not the file"); return RCR_NOT_COR; }
        for (uint32_t k = 0; k <= 30; k++) if (prog(ctx, k, 30)) { snprintf(why, whylen, "cancelled"); return RCR_DOWNLOAD; }
        if (fw_result != RCR_OK) { snprintf(why, whylen, "refused"); return fw_result; }
        ram.files[cor] = fw_cor;
        return RCR_OK;
    }
    bool cor_info(const char *path, char *version, int vcap, int *hooks)
    {
        if (!ram.has(path)) return false;
        MemSrc s(ram.files[path]);
        CorInfo ci;
        cor_result_t r = cor_probe(s, ci);
        if (r != COR_ERR_LARGE) return false;
        snprintf(version, vcap, "%s", ci.version);
        *hooks = (ci.size[COR_PART_PRE] ? 1 : 0) + (ci.size[COR_PART_POST] ? 1 : 0);
        return true;
    }
    const char *host_version() { return hostv.c_str(); }
    bool show_test() { return test_on; }
    bool set_show_test(bool on) { if (!test_store_ok) return false; test_on = on; return true; }
    bool src_bad = false;
    int sources_load(char *buf, int cap) { if (src_bad) return -2; if (srctext.empty()) return -1; snprintf(buf, cap, "%s", srctext.c_str()); return (int)srctext.size(); }
    bool sources_save(const char *text, int n) { if (!src_store_ok) return false; srctext.assign(text, n); return true; }
    void touched(const char *p) { touched_paths.push_back(p); tab->touched(p); }
    void log(const char *l) { logs.push_back(l); }
    bool logged(const char *needle)
    {
        for (size_t i = 0; i < logs.size(); i++) if (logs[i].find(needle) != std::string::npos) return true;
        return false;
    }
    void menu_line(const char *path) { char h[65] = "00"; bootcfg_add(&cfg, "x", path, h, 1, 1, 1); }
    int dirs(const char *path, char out[][RC_ID_MAX], int max)          // T328 D19: the folders under path (made, or holding a file)
    {
        std::string p = std::string(path) + "/";
        if (!ram.dirs.count(path)) return -1;
        std::set<std::string> names;
        for (std::set<std::string>::iterator i = ram.dirs.begin(); i != ram.dirs.end(); ++i)
            if (!i->compare(0, p.size(), p) && i->find('/', p.size()) == std::string::npos) names.insert(i->substr(p.size()));
        for (std::map<std::string, Bytes>::iterator i = ram.files.begin(); i != ram.files.end(); ++i) {
            size_t sl = i->first.compare(0, p.size(), p) ? std::string::npos : i->first.find('/', p.size());
            if (sl != std::string::npos) names.insert(i->first.substr(p.size(), sl - p.size()));
        }
        int n = 0;
        for (std::set<std::string>::iterator i = names.begin(); i != names.end() && n < max; ++i)
            if (i->size() < RC_ID_MAX) snprintf(out[n++], RC_ID_MAX, "%s", i->c_str());
        return n;
    }
    int files(const char *dir, const char *suffix, char out[][RC_FILE_MAX], int max)   // review A5: the files of a folder by the end of their name
    {
        std::string p = std::string(dir) + "/";
        if (!ram.dirs.count(dir)) return -1;
        int n = 0;
        for (std::map<std::string, Bytes>::iterator i = ram.files.begin(); i != ram.files.end() && n < max; ++i) {
            if (i->first.compare(0, p.size(), p) || i->first.find('/', p.size()) != std::string::npos) continue;
            std::string nm = i->first.substr(p.size());
            if (nm.size() >= strlen(suffix) && !strcasecmp(nm.c_str() + nm.size() - strlen(suffix), suffix) && nm.size() < RC_FILE_MAX) snprintf(out[n++], RC_FILE_MAX, "%s", nm.c_str());
        }
        return n;
    }
    // T347 D9: the size and date of a file, and what the host keeps of a comparison that said "not the entry's"
    std::map<std::string, uint32_t> &mt = ram.mt;
    std::set<std::string> seen;
    static std::string seen_key(const char *p, uint64_t sz, uint32_t m) { char b[40]; snprintf(b, sizeof(b), "|%u|%u", (unsigned)sz, (unsigned)m); return std::string(p) + b; }
    bool file_date(const char *p, uint64_t *sz, uint32_t *m)
    {
        FoStat st;
        if (!ram.stat(p, &st) || st.dir) return false;
        *sz = st.size; *m = ram.mtime_of(p);
        return true;
    }
    bool link_seen(const char *p, uint64_t sz, uint32_t m) { return seen.count(seen_key(p, sz, m)) > 0; }
    void link_remember(const char *p, uint64_t sz, uint32_t m) { seen.insert(seen_key(p, sz, m)); }
    // T379: a .txp of this test is the text "TXP <version> <bitstream> ..."; the boot menu's bitstreams and those of the .cor files are given
    bool no_sd = false;
    std::set<std::string> menu_bits;
    std::vector<std::string> patch_log;
    bool patches_dir(char *out, int cap, const char *) { if (no_sd) return false; snprintf(out, cap, "/SD/patches"); return true; }
    bool txp_info(const char *path, char *version, int vcap, char bits[65])
    {
        if (!ram.has(path)) return false;
        txp_opens++;
        std::string t(ram.files[path].begin(), ram.files[path].end());
        char v[RC_VER_MAX], b[65];
        if (sscanf(t.c_str(), "TXP %23s %64s", v, b) != 2) return false;
        snprintf(version, vcap, "%s", v); snprintf(bits, 65, "%s", b);
        return true;
    }
    bool bits_in_menu(const char *bits) { return menu_bits.count(bits) > 0; }
    bool cor_bits(const char *path, char bits[65]) { snprintf(bits, 65, "%s", bits_of[path].c_str()); return bits[0] != 0; }
    void patch_changed(const char *file, bool gone) { patch_log.push_back(std::string(gone ? "-" : "+") + file); }
    bool cor_name(const char *path, char *name, int ncap)
    {
        if (!ram.has(path)) return false;
        MemSrc s(ram.files[path]);
        CorInfo ci;
        cor_result_t r = cor_probe(s, ci);
        if (r != COR_ERR_LARGE) return false;
        snprintf(name, ncap, "%s", ci.name);
        return true;
    }
};

// ---- fixtures -------------------------------------------------------------------------------------------------------------------------------

static std::string fix;
static Bytes A1, A2, A4, HK, HOSTBIN;             // a core 0.1.0, the same core 0.2.0 and 0.4.0, a core with hook records (0.3.0), the bytes of a host update
static const char *OFFICIAL = "https://github.com/trx64-mc/registry";
static const char *OTHER = "https://github.com/someone/registry";
static const char *OFFICIAL_INDEX = "https://github.com/trx64-mc/registry/releases/download/index/index-t50.json";
static const char *OTHER_INDEX = "https://github.com/someone/registry/releases/download/index/index-t50.json";

struct Ent {
    std::string id, name, kind, listed, version, url, sha;
    size_t size;
    std::vector<std::pair<std::string, Bytes>> older;      // T512: the earlier files the index lists (version, bytes)
    Ent(const char *i, const char *n, const char *k, const char *l, const char *v, const Bytes &b)
        : id(i), name(n), kind(k), listed(l), version(v), url(std::string("https://github.com/o/r/releases/download/") + i + "/" + i + ".bin"), sha(sha256s(b)), size(b.size()) { }
    static std::string sha256s(const Bytes &b) { return sha_of(b); }
};

// An index file as tools/indexgen.py writes it (format 1, sorted keys); `listed` empty = the field is left out
static std::string index_json(const std::vector<Ent> &es, const char *part = "t50", int format = 1)
{
    std::string s = "{\n \"entries\": [\n";
    for (size_t i = 0; i < es.size(); i++) {
        const Ent &e = es[i];
        char t[1200];
        snprintf(t, sizeof(t), "  {\n   \"id\": \"%s\",\n   \"idcode\": \"0362c093\",\n   \"kind\": \"%s\",\n%s%s%s   \"maintainer\": \"x\",\n   \"name\": \"%s\",\n"
                 "   \"repository\": \"o/r\",\n   \"sha256\": \"%s\",\n   \"size\": %u,\n   \"state\": \"maintained\",\n   \"url\": \"%s\",\n   \"version\": \"%s\"\n  }%s\n",
                 e.id.c_str(), e.kind.c_str(), e.listed.empty() ? "" : "   \"listed\": \"", e.listed.c_str(), e.listed.empty() ? "" : "\",\n", e.name.c_str(), e.sha.c_str(),
                 (unsigned)e.size, e.url.c_str(), e.version.c_str(), i + 1 < es.size() ? "," : "");
        std::string row = t;
        if (!e.older.empty()) {                                                  // T512: "older" as tools/indexgen.py writes it, one row to a line, between "name" and "repository"
            std::string o = "   \"older\": [\n";
            for (size_t k = 0; k < e.older.size(); k++) {
                char r[300];
                snprintf(r, sizeof(r), "    {\"sha256\":\"%s\",\"size\":%u,\"version\":\"%s\"}%s\n", sha_of(e.older[k].second).c_str(), (unsigned)e.older[k].second.size(), e.older[k].first.c_str(), k + 1 < e.older.size() ? "," : "");
                o += r;
            }
            o += "   ],\n";
            size_t at = row.find("   \"repository\"");
            row.insert(at, o);
        }
        s += row;
    }
    char tail[80];
    snprintf(tail, sizeof(tail), " ],\n \"format\": %d,\n \"part\": \"%s\"\n}\n", format, part);
    return s + tail;
}

static void serve(const char *url, const std::string &text) { web[url] = Bytes(text.begin(), text.end()); }
static void serve_ent(const Ent &e, const Bytes &b) { web[e.url] = b; }

static void reset_web() { web.clear(); web_status.clear(); web_log.clear(); gate_ok = true; memset(&gate_state, 0, sizeof(gate_state)); corrupt_url = 0; cut_after = -1; cancel_after = -1;
                         range_mode = RANGE_TAKEN; cuts.clear(); web_from.clear(); flip_first = -1; }

static int row_of(RegClient &rc, const char *id, int src = -1)
{
    for (int i = 0; i < rc.count(); i++)
        if (rc.has_entry(i) && !strcmp(rc.entry_of(i).id, id) && (src < 0 || rc.entry_of(i).src == src)) return i;
    return -1;
}
static int loose_row(RegClient &rc, const char *id)          // T328 D19: the row of an installed core no index lists
{
    for (int i = 0; i < rc.count(); i++)
        if (!rc.has_entry(i) && !strcmp(rc.loose_of(i).id, id)) return i;
    return -1;
}
static std::string cor_path(const char *m, const char *id) { return std::string("/") + m + "/cores/" + id + ".cor"; }
static std::string rec_path(const char *m, const char *id) { return std::string("/") + m + "/cores/" + id + "/" + id + ".source"; }

// A core app's own folder: <id>.cfg, roms/, saves/, configs/ (T148 D1): what an update and a remove must not touch
static void core_folder(TEnv &e, const char *m, const char *id)
{
    std::string d = std::string("/") + m + "/cores/" + id;
    e.ram.dirs.insert(std::string("/") + m + "/cores");
    e.ram.dirs.insert(d);
    e.ram.dirs.insert(d + "/roms"); e.ram.dirs.insert(d + "/saves"); e.ram.dirs.insert(d + "/configs");
    e.ram.put(d + "/" + id + ".cfg", "Mode=1\n");
    e.ram.put(d + "/roms/kick.rom", "ROMDATA");
    e.ram.put(d + "/saves/slot1.sav", "SAVEDATA");
    e.ram.put(d + "/configs/fast.cfg", "CONFIG");
}
static bool folder_intact(TEnv &e, const char *m, const char *id)
{
    std::string d = std::string("/") + m + "/cores/" + id;
    return e.ram.has(d + "/" + id + ".cfg") && e.ram.has(d + "/roms/kick.rom") && e.ram.has(d + "/saves/slot1.sav") && e.ram.has(d + "/configs/fast.cfg")
           && e.ram.files[d + "/roms/kick.rom"] == Bytes((const uint8_t *)"ROMDATA", (const uint8_t *)"ROMDATA" + 7);
}

// ---- the app's entry (apps/registry/src/regapp.cc, linked as it is): its host and its loader, faked ---------------------------------------

static int libc_calls;
extern "C" void regapp_libc(const LibApi *, const RegHost *) { libc_calls++; }   // regapp_libc.cc is the board's libc: the test runs on the Mac's
extern "C" int app_main(const LibApi *api, AppCtx *ctx);

static const RegApp *g_attached;
static const HttpsPort *no_port(void) { return 0; }
static bool no_trng(void) { return false; }
static int no_trng_read(uint8_t *, size_t) { return -1; }
static void take_table(const RegApp *t) { g_attached = t; }
static RegHost g_fake_host = { sizeof(RegHost), REGAPP_ABI, no_port, no_trng, no_trng_read, no_trng, vsnprintf, take_table };
static uint32_t g_fake_host_size = sizeof(RegHost);
static const void *fake_need(uint32_t n, uint32_t *size) { *size = g_fake_host_size; return n == REGHOST_NEED ? &g_fake_host : 0; }

static int run_app_main(char *reply, int cap)
{
    static SvcLib lib = { sizeof(SvcLib), fake_need };
    LibApi api; memset(&api, 0, sizeof(api)); api.struct_size = sizeof(api); api.lib = &lib;
    AppCtx ctx; memset(&ctx, 0, sizeof(ctx)); ctx.struct_size = sizeof(ctx); ctx.action = ""; ctx.file = ""; ctx.reply = reply; ctx.reply_len = cap;
    reply[0] = 0;
    g_attached = 0;
    return app_main(&api, &ctx);
}

// T358 D15 (#504): a card of several partitions: the medium is the volume "SD/Part2"; the install lands in its cores folder, the installed list names the volume, a remove finds the file there
// (its own function: main's frame is large enough already)
__attribute__((noinline)) static void part2_volume_case()
{
    struct PEnv : TEnv {
        int cores_dirs(const char *medium, char out[2][RC_CDIR_MAX]) { snprintf(out[0], RC_CDIR_MAX, "/%s/TRX64/MultiCore/cores", medium); return 1; }
    };
    std::vector<Ent> v; v.push_back(Ent("one", "One", "core", "stable", "0.2.0", A2));
    static PEnv e;                                               // static: main's frame leaves no room on the stack for a client
    e.mediav.clear(); e.mediav.push_back("SD/Part2");
    reset_web(); serve(OFFICIAL_INDEX, index_json(v)); serve_ent(v[0], A2);
    e.ram.dirs.insert("/SD/Part2"); e.ram.dirs.insert("/SD/Part2/TRX64"); e.ram.dirs.insert("/SD/Part2/TRX64/MultiCore");
    static RegClient rc(e);
    RcOutcome o;
    rc.set_home("SD/Part2");
    RcResult lr = rc.load(), ir = lr == RCR_OK ? rc.install(row_of(rc, "one"), &o) : lr;
    CHECK(lr == RCR_OK && ir == RCR_OK && e.ram.files["/SD/Part2/TRX64/MultiCore/cores/one.cor"] == A2);
    CHECK((rc.row(row_of(rc, "one")).flags & RCF_INSTALLED) && !strcmp(rc.row(row_of(rc, "one")).medium, "SD/Part2"));
    CHECK(rc.load() == RCR_OK && (rc.row(row_of(rc, "one")).flags & RCF_INSTALLED) && !strcmp(rc.row(row_of(rc, "one")).medium, "SD/Part2"));    // the installed list read anew
    CHECK(rc.remove(row_of(rc, "one"), &o) == RCR_OK && !e.ram.files.count("/SD/Part2/TRX64/MultiCore/cores/one.cor"));
}

// ======== T358 review F1: the app writes the kept index and the TLS sessions where the HOST says (its settings block), not where an image of its own would put them ========
static __attribute__((noinline)) void test_f1_settings_place()
{
        g_mark = fails;
        reset_web();
        g_sess.clear(); g_sess_changed = false; g_sess_takes = 0;
        std::vector<Ent> v;
        v.push_back(Ent("one", "One", "core", "stable", "0.1.0", A1));
        serve(OFFICIAL_INDEX, index_json(v)); serve_ent(v[0], A1);
        {   // settings in the MultiCore folder of the card: both files there, nothing in the flash
            static TEnv e;
            e.ram.make_dir("/SD/TRX64"); e.ram.make_dir("/SD/TRX64/trx");
            e.keep_at = "/SD/TRX64/trx/registry.idx"; e.sess_at = "/SD/TRX64/trx/tls.sessions";
            RegClient a(e);
            CHECK(a.load() == RCR_OK);
            CHECK(e.ram.has("/SD/TRX64/trx/registry.idx") && e.ram.has("/SD/TRX64/trx/tls.sessions"));
            CHECK(!e.ram.has(RC_KEEP_FILE) && !e.ram.has(RC_SESSIONS_FILE));
            RegClient b(e);
            CHECK(b.index_kept());                                  // and read back from there
        }
        reset_web(); g_sess.clear(); g_sess_changed = false;
        serve(OFFICIAL_INDEX, index_json(v)); serve_ent(v[0], A1);
        {   // the medium is not there: both kept in memory only, nothing written anywhere
            static TEnv e2;
            TEnv &e = e2;
            e.settings_gone = true;
            RegClient a(e);
            CHECK(a.load() == RCR_OK && a.count() == 1);
            bool any = false;
            for (std::map<std::string, Bytes>::iterator i = e.ram.files.begin(); i != e.ram.files.end(); ++i)
                if (i->first.find("tls.sessions") != std::string::npos || i->first.find("registry.idx") != std::string::npos) any = true;
            CHECK(!any);
            RegClient b(e);
            CHECK(!b.index_kept());
        }
        PASS("F1 PASS: the kept index and the TLS sessions lie where the host's settings block says (the card's MultiCore folder), none in the flash; with no medium for the settings neither is written and neither is read\n");
    }

static void t512()   // a function of its own: the frame of main holds a dozen clients already
{
    // ======== T512 S1 - S4 (D2, D3): the index lists the earlier files of a core; F5 links a core without a record that is one of them ========
    {
        g_mark = fails;
        reset_web();
        Bytes A1X = A1; A1X[A1X.size() / 2] ^= 0x55;                                  // the size of 0.1.0, other bytes: no file any registry ever gave
        Bytes BIG = slurp(fix + "/big.cor");
        CHECK(A1X.size() == A1.size() && A1X != A1 && HK.size() != A2.size() && HK.size() != BIG.size());
        std::vector<Ent> v;
        v.push_back(Ent("old", "Old", "core", "stable", "0.2.0", A2));
        v.back().older.push_back(std::make_pair(std::string("0.1.0"), A1));            // the card has 0.1.0, the index names 0.2.0 and lists 0.1.0 as an earlier file
        v.push_back(Ent("big", "Big", "core", "stable", "0.1.0", BIG));
        auto steps = [](RegClient &c, int *linked) { int n = 0; *linked = 0; for (int r = c.link_step(); r != RCLK_IDLE && n < 100000; r = c.link_step()) { n++; if (r == RCLK_LINKED) (*linked)++; } return n; };
        char want[300];
        snprintf(want, sizeof(want), "url=%s\nname=trx64-mc/registry\n", OFFICIAL);
        // S1: an earlier file (size, then SHA-256): the record is written, the row shows the installed version and an update
        {
            serve(OFFICIAL_INDEX, index_json(v));
            TEnv e;
            e.ram.dirs.insert("/SD/cores");
            e.ram.put(cor_path("SD", "old"), A1);
            RegClient rc(e);
            CHECK(rc.load() == RCR_OK && rc.entry_of(row_of(rc, "old")).nolder == 1 && rc.row(row_of(rc, "old")).mark == RCM_NOSOURCE && !e.ram.has(rec_path("SD", "old")));
            int linked, n = steps(rc, &linked);
            CHECK(n >= 1 && linked == 1 && e.ram.has(rec_path("SD", "old")));
            CHECK(std::string(e.ram.files[rec_path("SD", "old")].begin(), e.ram.files[rec_path("SD", "old")].end()) == want);
            const RcRow &r = rc.row(row_of(rc, "old"));
            CHECK(r.mark == RCM_UPDATE && !strcmp(r.installed, "0.1.0") && !strcmp(r.origin, "trx64-mc/registry") && e.ram.files[cor_path("SD", "old")] == A1);
            RegClient rk(e);                                                                   // the next F5 reads the record: no comparison again
            CHECK(rk.load() == RCR_OK && rk.row(row_of(rk, "old")).mark == RCM_UPDATE && rk.link_step() == RCLK_IDLE);
            PASS("T512 S1 PASS: a core without a record that is an earlier file of its entry (size and SHA-256 listed in older) gets the record as install writes it; the row shows 0.1.0 and an update\n");
        }
        // S2: the size of an earlier file, other bytes: read once, no record, nothing written over it; a size no file has is not read at all; the current file's size is compared as before
        {
            g_mark = fails;
            TEnv e;
            e.ram.dirs.insert("/SD/cores");
            e.ram.put(cor_path("SD", "old"), A1X);
            e.ram.put(cor_path("SD", "big"), HK);                                              // a size that is neither of "big" nor an earlier file of it
            int linked;
            {
                RegClient rc(e);
                CHECK(rc.load() == RCR_OK);
                steps(rc, &linked);
                CHECK(linked == 0 && !e.ram.has(rec_path("SD", "old")) && !e.ram.has(rec_path("SD", "big")));
                CHECK(rc.row(row_of(rc, "old")).mark == RCM_NOSOURCE && rc.row(row_of(rc, "big")).mark == RCM_NOSOURCE);
            }
            const int first = e.ram.reads[cor_path("SD", "old")];
            CHECK(first > 0 && e.ram.reads[cor_path("SD", "big")] == 0 && e.ram.files[cor_path("SD", "old")] == A1X);
            {
                RegClient rc(e);
                CHECK(rc.load() == RCR_OK);
                steps(rc, &linked);
                CHECK(linked == 0 && e.ram.reads[cor_path("SD", "old")] == first);              // hashed once
            }
            PASS("T512 S2 PASS: an unknown file of an earlier file's size is hashed once, gets no record and stays as it is; a file of no known size is never read\n");
        }
        // S3: the list is read whole by the client and harmless when it is odd: a long list keeps the first RC_OLDER, rows without size or SHA-256 and other keys are passed, and
        // a list of another shape is skipped; the entries still come
        {
            g_mark = fails;
            std::string t = index_json(v);
            size_t at = t.find("   \"repository\"");
            std::string junk = "   \"older\": [ {\"version\":\"0.0.9\",\"extra\":{\"a\":[1,2]},\"size\":0,\"sha256\":\"" + std::string(64, 'a') + "\"}, {\"version\":\"x\"}, 7, "
                               "{\"size\":3,\"sha256\":\"short\"}, {\"sha256\":\"" + std::string(65, 'c') + "\",\"size\":4}, {\"size\":" + std::to_string(A1.size()) + ",\"sha256\":\"" + sha_of(A1) + "\",\"version\":\"0.1.0\"} ],\n";
            std::string many = "   \"older\": [";
            for (int k = 0; k < 12; k++) many += std::string(k ? "," : "") + "{\"sha256\":\"" + std::string(64, 'b') + "\",\"size\":" + std::to_string(1000 + k) + ",\"version\":\"0.0." + std::to_string(k) + "\"}";
            many += "],\n";
            TEnv e;
            std::string odd = t;
            odd.insert(at, junk);
            serve(OFFICIAL_INDEX, odd);
            RegClient rc(e);
            CHECK(rc.load() == RCR_OK && rc.entry_total() == 2 && rc.entry_of(row_of(rc, "old")).nolder == 1 && rc.older(rc.row(row_of(rc, "old")).entry, 0).size == A1.size());
            std::string lng = t;
            lng.insert(at, many);
            serve(OFFICIAL_INDEX, lng);
            RegClient rl(e);
            CHECK(rl.load() == RCR_OK && rl.entry_total() == 2 && rl.entry_of(row_of(rl, "old")).nolder == RC_OLDER && rl.older(rl.row(row_of(rl, "old")).entry, RC_OLDER - 1).size == 1000 + RC_OLDER - 1);
            std::string shape = t;
            shape.insert(at, "   \"older\": \"none\",\n");
            serve(OFFICIAL_INDEX, shape);
            RegClient rs(e);
            CHECK(rs.load() == RCR_OK && rs.entry_total() == 2 && rs.entry_of(row_of(rs, "old")).nolder == 0);
            PASS("T512 S3 PASS: a long older list keeps the first 8; rows without a size or a 64-digit SHA-256, other keys, a number in the list and a list that is a string do not stop the entries from being read\n");
        }
        // S4: the same files as a record from a bundle: a record that is there is not touched, an install of the update writes the same record
        {
            g_mark = fails;
            serve(OFFICIAL_INDEX, index_json(v));
            serve_ent(v[0], A2);
            TEnv e;
            e.ram.dirs.insert("/SD/cores"); e.ram.dirs.insert("/SD/cores/old");
            e.ram.put(cor_path("SD", "old"), A1);
            e.ram.put(rec_path("SD", "old"), want);                                             // what the release bundle carries
            RegClient rc(e);
            CHECK(rc.load() == RCR_OK && rc.row(row_of(rc, "old")).mark == RCM_UPDATE && rc.link_step() == RCLK_IDLE && e.ram.reads[cor_path("SD", "old")] == 0);
            RcOutcome o;
            CHECK(rc.install(row_of(rc, "old"), &o) == RCR_OK && e.ram.files[cor_path("SD", "old")] == A2 && rc.row(row_of(rc, "old")).mark == RCM_INSTALLED);
            CHECK(std::string(e.ram.files[rec_path("SD", "old")].begin(), e.ram.files[rec_path("SD", "old")].end()) == want);
            PASS("T512 S4 PASS: a core with the record of a bundle shows installed 0.1.0 and an update without any file being read; U installs 0.2.0 and the record stays the same\n");
        }
    }
}

// ======== T374 (#508): a maker's firmware: zip -> the file for this machine -> the .cor, in the boot menu like a core ========
static RcWatch fww;
static int fw_seen[8], fw_stop_at;                 // the steps the bar named; the step the person cancels in
static uint32_t fw_bar, fw_all; static bool fw_back;
static int fw_prog(void *, uint32_t done, uint32_t)
{
    fw_seen[fww.step]++;
    const uint32_t at = fww.base + done;
    if (at < fw_bar) fw_back = true;
    fw_bar = at; fw_all = fww.all;
    return fww.step == fw_stop_at && done > 0;
}
static std::string fw_index(const Bytes &zip, const char *ver, const char *url, unsigned off, unsigned packed, unsigned unpacked)
{
    std::vector<Ent> v;
    v.push_back(Ent("one", "One", "core", "stable", "0.1.0", A1));
    std::string s = index_json(v);
    char t[900];
    snprintf(t, sizeof(t), " \"firmware\": [\n  {\n   \"id\": \"fw-maker\",\n   \"idcode\": \"0362c093\",\n   \"name\": \"Maker firmware\",\n   \"offset\": %u,\n   \"packed\": %u,\n   \"sha256\": \"%s\",\n"
             "   \"site\": \"commodore.net\",\n   \"size\": %u,\n   \"unpacked\": %u,\n   \"url\": \"%s\",\n   \"version\": \"%s\"\n  }\n ],\n", off, packed, sha_of(zip).c_str(), (unsigned)zip.size(), unpacked, url, ver);
    return s.insert(s.find(" \"format\""), t);
}
static void t374()
{
    const Bytes Z = slurp(fix + "/fw.zip"), F = slurp(fix + "/fw.bin"), T = slurp(fix + "/fw.txt");
    unsigned off = 0, pk = 0, un = 0;
    CHECK(sscanf(std::string(T.begin(), T.end()).c_str(), "%u %u %u", &off, &pk, &un) == 3 && un == F.size());
    const char *U = "https://downloads.commodore.net/firmware/x.zip";
    const std::string C = cor_path("SD", "fw-maker"), R = rec_path("SD", "fw-maker");
    auto rest = [](TEnv &e) { return e.ram.count_suffix(".part") + e.ram.count_suffix(".fwz") + e.ram.count_suffix(".fwb"); };
    auto fresh = [&](TEnv &e) { e.fw_want = F; e.fw_cor = A1; e.ram.dirs.insert("/SD/cores"); e.menu_line("/SD/cores/x.cor"); memset(&fww, 0, sizeof(fww)); memset(fw_seen, 0, sizeof(fw_seen)); fw_stop_at = -1; fw_bar = 0; fw_back = false; };
    RcOutcome o;
    {   // S1, S2: the row, RETURN, the three steps under one bar, the record, the menu line; S3: another version is an update, DEL removes it
        g_mark = fails; reset_web(); TEnv e; fresh(e);
        web[U] = Z;
        serve(OFFICIAL_INDEX, fw_index(Z, "3.15a", U, off, pk, un));
        RegClient rc(e); rc.set_watch(&fww); rc.set_progress(fw_prog, 0);
        CHECK(rc.load() == RCR_OK && rc.entry_total() == 2 && rc.count() == 2);
        int k = row_of(rc, "fw-maker");
        CHECK(k >= 0 && rc.entry_of(k).fw && rc.row(k).mark == RCM_NONE && !strcmp(rc.entry_of(k).site, "commodore.net") && !rc.entry_of(row_of(rc, "one")).fw);
        CHECK(rc.install(k, &o) == RCR_OK && o.added && e.ram.files[C] == A1 && e.cfg.n == 2 && rest(e) == 0);
        CHECK(fw_seen[RCS_FILE] > 0 && fw_seen[RCS_UNPACK] > 0 && fw_seen[RCS_MAKE] > 0 && !fw_back && fw_bar == Z.size() + 4 * F.size() && fw_all == fw_bar && fww.all == 0);
        k = row_of(rc, "fw-maker");
        CHECK(rc.row(k).mark == RCM_INSTALLED && !strcmp(rc.row(k).installed, "3.15a") && !strcmp(rc.row(k).origin, "commodore.net") && rc.update_count() == 0);
        serve(OFFICIAL_INDEX, fw_index(Z, "3.16", U, off, pk, un));
        CHECK(rc.load() == RCR_OK && rc.row(row_of(rc, "fw-maker")).mark == RCM_UPDATE && rc.update_count() == 1);
        e.fw_cor = A2;
        CHECK(rc.install(row_of(rc, "fw-maker"), &o) == RCR_OK && o.replaced && e.ram.files[C] == A2 && e.cfg.n == 2 && rc.update_count() == 0);
        CHECK(rc.remove(row_of(rc, "fw-maker"), &o) == RCR_OK && !e.ram.has(C) && !e.ram.has(R) && e.cfg.n == 1);
        PASS("T374 S1-S3 PASS: a maker's firmware: the row, zip, unpacked file and .cor under one bar that never goes back, the menu line, an update by another version, DEL\n");
    }
    {   // S4: whatever goes wrong, the installed .cor and the menu stay and nothing half is left
        g_mark = fails; reset_web(); TEnv e; fresh(e);
        web[U] = Z;
        serve(OFFICIAL_INDEX, fw_index(Z, "1.0", U, off, pk, un));
        RegClient rc(e); rc.set_watch(&fww); rc.set_progress(fw_prog, 0);
        CHECK(rc.load() == RCR_OK && rc.install(row_of(rc, "fw-maker"), &o) == RCR_OK);
        serve(OFFICIAL_INDEX, fw_index(Z, "2.0", U, off, pk, un));
        CHECK(rc.load() == RCR_OK);
        e.fw_cor = A2;
        auto same = [&](RcResult want, RcResult got) { CHECK(want == got && e.ram.files[C] == A1 && rest(e) == 0 && e.cfg.n == 2 && rc.row(row_of(rc, "fw-maker")).mark == RCM_UPDATE); };
        const int steps[3] = { RCS_FILE, RCS_UNPACK, RCS_MAKE };
        for (int i = 0; i < 3; i++) { fw_stop_at = steps[i]; same(RCR_DOWNLOAD, rc.install(row_of(rc, "fw-maker"), &o)); CHECK(!strcmp(o.why, "cancelled")); }
        fw_stop_at = -1;
        corrupt_url = 1; corrupt_only = "x.zip"; same(RCR_HASH, rc.install(row_of(rc, "fw-maker"), &o)); CHECK(strstr(o.why, "commodore.net has another file")); corrupt_url = 0; corrupt_only = "";
        e.fw_result = RCR_NOT_COR; same(RCR_NOT_COR, rc.install(row_of(rc, "fw-maker"), &o)); e.fw_result = RCR_OK;
        e.ram.room = F.size() + 200000; same(RCR_NO_ROOM, rc.install(row_of(rc, "fw-maker"), &o)); CHECK(strstr(o.why, "free for the moment")); e.ram.room = -1;
        const unsigned bad[3][3] = { { off + 1, pk, un }, { off, pk / 2, un }, { off, pk, un - 1 } };       // not where the list says: nothing is made of it
        for (int i = 0; i < 3; i++) {
            serve(OFFICIAL_INDEX, fw_index(Z, "2.0", U, bad[i][0], bad[i][1], bad[i][2]));
            const int calls = e.fw_calls;
            CHECK(rc.load() == RCR_OK);
            same(RCR_NOT_COR, rc.install(row_of(rc, "fw-maker"), &o));
            CHECK(e.fw_calls == calls);
        }
        e.ram.put("/SD/cores/fw-maker.fwz.part", "x"); e.ram.put("/SD/cores/fw-maker.fwz", "x"); e.ram.put("/SD/cores/fw-maker.fwb", "x"); e.ram.put(C + ".part", "x");   // a power cut
        CHECK(rc.load() == RCR_OK && rest(e) == 0 && e.ram.files[C] == A1);
        PASS("T374 S4 PASS: a cancel in each step, another file at the maker's, no room, a wrong place in the zip, a refused conversion and a power cut leave the installed .cor and no rest\n");
    }
    {   // only the official registry's list, and only its hosts
        g_mark = fails; reset_web(); TEnv e; fresh(e);
        e.srctext = std::string(OTHER) + "\n";
        serve(OFFICIAL_INDEX, fw_index(Z, "1.0", "https://example.com/x.zip", off, pk, un));
        serve(OTHER_INDEX, fw_index(Z, "1.0", U, off, pk, un));
        RegClient rc(e);
        CHECK(rc.load() == RCR_OK && row_of(rc, "fw-maker") < 0 && rc.entry_total() == 2 && rc.skip_count() == 1);
        PASS("T374 PASS: a firmware row from another registry or another host is not taken\n");
    }
}

// ---- T379 (#531): a patch (.txp) on a maker's firmware, from the index's list "patches" -------------------------------------------------------------------
static const std::string BA(64, 'a'), BB(64, 'b');                         // the bitstreams of the firmware 1.2.1 and 1.3.0
static Bytes txp(const char *ver, const std::string &bits)
{
    std::string t = std::string("TXP ") + ver + " " + bits + " ";
    while (t.size() < 9000) t += (char)('0' + t.size() % 10);
    return Bytes(t.begin(), t.end());
}
static std::string patch_index(const char *ver, const std::string &bits, const char *fwver, const Bytes &file, const char *extra = "", const char *part = "t50")
{
    std::vector<Ent> v;
    v.push_back(Ent("one", "One", "core", "stable", "0.2.0", A2));
    std::string s = index_json(v, part);
    char t[1400];
    snprintf(t, sizeof(t), " \"patches\": [\n  {\n   \"bits\": \"%s\",\n   \"fw\": \"fw-maker\",\n   \"fwname\": \"Maker firmware\",\n   \"fwver\": \"%s\",\n   \"id\": \"mod\",\n   \"idcode\": \"0362c093\",\n"
             "   \"kind\": \"patch\",\n   \"listed\": \"stable\",\n   \"name\": \"Mod\",\n   \"sha256\": \"%s\",\n   \"size\": %u,\n   \"url\": \"https://github.com/o/r/releases/download/x/Mod.txp\",\n   \"version\": \"%s\"\n  }%s\n ],\n",
             bits.c_str(), fwver, sha_of(file).c_str(), (unsigned)file.size(), ver, extra);
    web["https://github.com/o/r/releases/download/x/Mod.txp"] = file;
    return s.insert(s.find(" \"part\""), t);
}
// F5's refresh and then its steps, as the screen runs them: every file that changed is read
static void reread(RegClient &c)
{
    c.refresh();
    while (c.pending()) c.link_step();
}

static void t379()
{
    const std::string T = "/SD/patches/mod.txp", R = "/SD/patches/mod.source", FW = cor_path("SD", "fw-maker");
    const Bytes P9 = txp("1.2.1s2p9", BA), P24 = txp("1.2.1s2p24", BA), Q1 = txp("1.3.0s2p1", BB);
    RcOutcome o;
    auto offer = [&](RegClient &rc, const char *ver, const std::string &bits, const char *fwver, const Bytes &f) { serve(OFFICIAL_INDEX, patch_index(ver, bits, fwver, f)); return rc.load() == RCR_OK; };
    auto row = [&](RegClient &rc) -> const RcRow & { return rc.row(row_of(rc, "mod")); };
    auto shows = [&](RegClient &rc, const char *ver, const char *act) {                       // what F5 and the page say about the row (regrow.h)
        return !strcmp(rc_row_version(row(rc), rc.entry_of(row_of(rc, "mod")).version), ver) && !strcmp(rc_row_act(row(rc), RCK_PATCH), act);
    };
    auto rest = [](TEnv &e) { return e.ram.count_suffix(".part") + e.ram.count_suffix(".old"); };
    {   // S1, S2
        g_mark = fails; reset_web(); TEnv e; e.ram.dirs.insert("/SD"); e.menu_bits.insert(BA);
        RegClient rc(e);
        CHECK(offer(rc, "1.2.1s2p9", BA, "1.2.1", P9) && rc.entry_total() == 2 && rc.skip_count() == 0);
        CHECK(row_of(rc, "mod") >= 0 && rc.entry_of(row_of(rc, "mod")).kind == RCK_PATCH && row(rc).mark == RCM_NONE && row(rc).fit == RCP_FITS && shows(rc, "1.2.1s2p9", "install"));
        const int menu = e.cfg.n;
        CHECK(rc.install(row_of(rc, "mod"), &o) == RCR_OK && T == o.path && e.ram.files[T] == P9 && e.ram.has(R) && e.cfg.n == menu && rest(e) == 0);
        CHECK(e.patch_log.size() == 1 && e.patch_log[0] == "+mod.txp" && row(rc).mark == RCM_INSTALLED && !strcmp(row(rc).installed, "1.2.1s2p9") && rc.update_count() == 0);
        CHECK(shows(rc, "1.2.1s2p9", "") && rc.install(row_of(rc, "mod"), &o) == RCR_CURRENT);
        CHECK(offer(rc, "1.2.1s2p24", BA, "1.2.1", P24) && row(rc).mark == RCM_UPDATE && rc.update_count() == 1 && (row(rc).flags & RCF_HOLDS) && shows(rc, "1.2.1s2p24", "update"));       // 24 after 9: the number, not the text
        RcAllOutcome all;
        CHECK(rc.update_all(&all) == RCR_OK && all.updated == 1 && all.failed == 0 && e.ram.files[T] == P24 && row(rc).mark == RCM_INSTALLED && rest(e) == 0);
        CHECK(offer(rc, "1.2.1s2p9", BA, "1.2.1", P9) && row(rc).mark == RCM_INSTALLED && rc.update_count() == 0 && shows(rc, "1.2.1s2p24", ""));         // an older one in the list is no update; the row shows what is installed
        CHECK(rc.remove(row_of(rc, "mod"), &o) == RCR_OK && !e.ram.has(T) && !e.ram.has(R) && e.patch_log.back() == "-mod.txp" && row(rc).mark == RCM_NONE);
        CHECK(rc.remove(row_of(rc, "mod"), &o) == RCR_NOT_INSTALLED);
        e.ram.files[T] = P9;                                                                                                  // put there by hand: no record
        reread(rc);
        CHECK(row(rc).mark == RCM_NOSOURCE && shows(rc, "1.2.1s2p9", "bind") && rc.install(row_of(rc, "mod"), &o) == RCR_OK && o.bound && row(rc).mark == RCM_INSTALLED);
        const char *order[] = { "1.2.1", "1.2.1s9p1", "1.2.1s2p9", "1.2.1s1p10", "1.2.1s2p23n3", "1.2.1s2p24", "1.2.1s2p24n1", "1.2.1s2p24n10", "1.3.0s1p1" };
        for (int a = 0; a < 9; a++) for (int b = 0; b < 9; b++) {
            e.ram.files[T] = txp(order[a], BA);
            CHECK(offer(rc, order[b], BA, "1.2.1", P9) && ((row(rc).flags & RCF_NEWER) != 0) == (b > a));
        }
        CHECK(offer(rc, "1.2.1s2p24n", BA, "1.2.1", P9) && row_of(rc, "mod") < 0 && rc.skip_count() == 1);                 // no version of a patch: no entry
        PASS("T379 S1, S2, S5 PASS: a patch: install, current, update (also U) by the number after p, an older one is none, DEL, a file without a record\n");
    }
    {   // T391 S8, S9: a test patch with Show test entries off: a row only when it is installed; its medium by name
        g_mark = fails; reset_web(); TEnv e; e.ram.dirs.insert("/SD"); e.menu_bits.insert(BA);
        std::string idx = patch_index("1.2.1s2p24", BA, "1.2.1", P24);
        const size_t at = idx.find("\"listed\": \"stable\"", idx.find("\"id\": \"mod\""));
        CHECK(at != std::string::npos);
        idx.replace(at, strlen("\"listed\": \"stable\""), "\"listed\": \"test\"");
        serve(OFFICIAL_INDEX, idx);
        RegClient rc(e);
        CHECK(rc.load() == RCR_OK && row_of(rc, "mod") < 0);
        e.ram.files[T] = P9;
        reread(rc);
        CHECK(row_of(rc, "mod") >= 0 && row(rc).mark == RCM_NOSOURCE && !strcmp(row(rc).medium, "SD") && shows(rc, "1.2.1s2p24", "bind"));
        const int txps = e.txp_opens;
        reread(rc);
        CHECK(e.txp_opens == txps);                                   // T407 F12: an unchanged patch is not opened again
        CHECK(rc.install(row_of(rc, "mod"), &o) == RCR_OK && row_of(rc, "mod") >= 0 && row(rc).mark == RCM_INSTALLED && !strcmp(row(rc).medium, "SD"));
        CHECK(rc.remove(row_of(rc, "mod"), &o) == RCR_OK && !e.ram.has(T) && row_of(rc, "mod") < 0);
        PASS("T391 S8, S9 PASS: an installed test patch has its row with update and removal; the medium of a patch row is SD\n");
    }
    {   // S3: its firmware is not there, not in the menu, another version; the maker moves on
        g_mark = fails; reset_web(); TEnv e; e.ram.dirs.insert("/SD"); e.ram.dirs.insert("/SD/cores");
        RegClient rc(e);
        CHECK(offer(rc, "1.2.1s2p24", BA, "1.2.1", P24) && row(rc).fit == RCP_NOFW && row(rc).mark == RCM_NEEDFW && !row(rc).fwhave[0]);
        e.ram.files[FW] = A1; e.bits_of[FW] = BA;
        reread(rc);
        CHECK(row(rc).fit == RCP_NOMENU && row(rc).mark == RCM_NEEDFW);
        e.bits_of[FW] = BB; e.mt[FW] = 200; e.menu_bits.insert(BB); e.ram.put(rec_path("SD", "fw-maker"), "url=x\nversion=1.3.0\n");
        reread(rc);
        CHECK(row(rc).fit == RCP_OTHER && row(rc).mark == RCM_NOFIT && !strcmp(row(rc).fwhave, "1.3.0") && shows(rc, "1.2.1s2p24", "install"));                    // not installed: the board takes it, fitting or not
        CHECK(rc.install(row_of(rc, "mod"), &o) == RCR_OK && row(rc).mark == RCM_NOFIT && rc.update_count() == 0 && shows(rc, "1.2.1s2p24", "") && rc.install(row_of(rc, "mod"), &o) == RCR_CURRENT);
        CHECK(offer(rc, "1.3.0s2p1", BB, "1.3.0", Q1) && row(rc).fit == RCP_FITS && row(rc).mark == RCM_UPDATE);            // the author follows
        CHECK(rc.install(row_of(rc, "mod"), &o) == RCR_OK && e.ram.files[T] == Q1 && row(rc).mark == RCM_INSTALLED);
        TEnv f; f.ram.dirs.insert("/SD"); f.menu_bits.insert(BA); f.ram.files[T] = P24; f.ram.put(R, (std::string("url=") + OFFICIAL + "\nname=x\n").c_str());
        RegClient r2(f);                                                                                                       // this board keeps the old firmware: its patch is never replaced by one that does not fit
        CHECK(offer(r2, "1.3.0s2p1", BB, "1.3.0", Q1) && row(r2).mark == RCM_INSTALLED && (row(r2).flags & RCF_HOLDS) && r2.update_count() == 0 && shows(r2, "1.2.1s2p24", ""));    // installed 1.2.1s2p24, listed 1.3.0s2p1
        CHECK(r2.install(row_of(r2, "mod"), &o) == RCR_NO_FIT && strstr(o.why, "1.3.0") && f.ram.files[T] == P24);
        PASS("T379 S3 PASS: a patch without its firmware, with it off the menu, with another version; a newer one that does not fit never replaces one that does\n");
    }
    {   // S6: whatever goes wrong, the installed patch stays
        g_mark = fails; reset_web(); TEnv e; e.ram.dirs.insert("/SD"); e.menu_bits.insert(BA);
        RegClient rc(e);
        CHECK(offer(rc, "1.2.1s2p9", BA, "1.2.1", P9) && rc.install(row_of(rc, "mod"), &o) == RCR_OK && offer(rc, "1.2.1s2p24", BA, "1.2.1", P24));
        auto same = [&](RcResult want, RcResult got) { CHECK(want == got && e.ram.files[T] == P9 && e.ram.has(R) && rest(e) == 0 && row(rc).mark == RCM_UPDATE); };
        corrupt_url = 1; corrupt_only = "Mod.txp"; same(RCR_HASH, rc.install(row_of(rc, "mod"), &o)); corrupt_url = 0; corrupt_only = "";
        e.ram.room = 20000; same(RCR_NO_ROOM, rc.install(row_of(rc, "mod"), &o)); e.ram.room = -1;
        rc.set_progress([](void *, uint32_t done, uint32_t) -> int { return done > 3000; }, 0); same(RCR_DOWNLOAD, rc.install(row_of(rc, "mod"), &o)); CHECK(!strcmp(o.why, "cancelled")); rc.set_progress(0, 0);
        gate_ok = false; same(RCR_GATE, rc.install(row_of(rc, "mod"), &o)); gate_ok = true;
        const Bytes wrong = txp("1.2.1s2p24", BB);                                                                             // the file is for another bitstream than the entry says
        CHECK(offer(rc, "1.2.1s2p24", BA, "1.2.1", wrong)); same(RCR_NOT_COR, rc.install(row_of(rc, "mod"), &o));
        CHECK(offer(rc, "1.2.1s2p24", BA, "1.2.1", P24));
        e.no_sd = true; reread(rc); CHECK(rc.install(row_of(rc, "mod"), &o) == RCR_WRITE && strstr(o.why, "needs a MultiCore folder")); e.no_sd = false;
        e.ram.files[T + ".old"] = P9; e.ram.files.erase(T); e.ram.put(T + ".part", "half"); CHECK(rc.load() == RCR_OK); same(RCR_BAD_ROW, rc.install(-1, &o));    // a power cut between the two names
        e.ram.files.erase(T); e.ram.files[T + ".old"] = P9; e.ram.files[T + ".part"] = P24; CHECK(rc.load() == RCR_OK && e.ram.files[T] == P24 && rest(e) == 0);
        PASS("T379 S6 PASS: a wrong checksum, no room, a cancel, no network, a file for another bitstream, no card and a power cut leave the installed patch and no rest\n");
    }
}

// ---- T407: F5 opens from the card. 50 entries, 41 installed cores; the counts are the proof: directory entries asked, .cor files opened, folders listed ------
static void t407()
{
    const int N = 41, ALL = 50;
    g_mark = fails;
    reset_web();
    web_etag.clear();
    TEnv e;
    e.ram.dirs.insert("/SD/cores");
    std::vector<Ent> v;
    char id[8], name[16];
    for (int i = 0; i < ALL; i++) {
        snprintf(id, sizeof(id), "c%02d", i);
        snprintf(name, sizeof(name), "Core %02d", i);
        v.push_back(Ent(id, name, "core", "stable", "0.1.0", A1));
        serve_ent(v.back(), A1);
        if (i < N) {
            e.ram.put(cor_path("SD", id), A1);
            e.ram.dirs.insert(std::string("/SD/cores/") + id);
            e.ram.put(rec_path("SD", id), "url=https://github.com/trx64-mc/registry\nname=trx64-mc/registry\n");
        }
    }
    serve(OFFICIAL_INDEX, index_json(v));
    web_etag[OFFICIAL_INDEX] = "\"v1\"";
    auto reads = [&]() { int n = 0; for (std::map<std::string, int>::iterator i = e.ram.reads.begin(); i != e.ram.reads.end(); ++i) n += i->first.find(".source") != std::string::npos ? i->second : 0; return n; };
    auto installed = [&](RegClient &c) { int n = 0; for (int i = 0; i < c.count(); i++) n += (c.row(i).flags & RCF_INSTALLED) && c.row(i).mark == RCM_INSTALLED; return n; };
    auto steps = [](RegClient &c) { int n = 0; while (c.pending() && n < 500) { c.link_step(); n++; } return n; };
    {
        RegClient rc(e);
        CHECK(rc.load() == RCR_OK && rc.count() == ALL && installed(rc) == N && e.cor_opens() == N && rc.pending() == 0);
    }
    {   // S1: the second F5: nothing is opened, no directory entry per row
        const int opens = e.cor_opens(), stats = e.ram.stats, src = reads(), scans = e.scans;
        RegClient rc(e);
        CHECK(rc.index_kept() && rc.count() == ALL && installed(rc) == N && rc.pending() == 0);
        CHECK(e.cor_opens() == opens && reads() == src && e.ram.stats - stats <= 6 && e.scans - scans <= 6);
    }
    {   // S2, S7: after power-on, also with another host version: the table and the index from the card
        e.power_cycle();
        e.hostv = "0.3.5";
        const int opens = e.cor_opens(), src = reads(), log = (int)web_log.size();
        RegClient rc(e);
        CHECK(rc.index_kept() && installed(rc) == N && rc.pending() == 0 && e.cor_opens() == opens && reads() == src && (int)web_log.size() == log);
        // S5: the registry is as it was: 304, nothing taken in, nothing written; the time is the check's; no search per entry for cut downloads (S10)
        const Bytes kept = e.ram.files[RC_KEEP_FILE];
        const int bodies = bodies_sent, stats = e.ram.stats;
        g_utc += 100;
        HttpsGate g;
        CHECK(rc.index_read(&g) == RCR_OK && rc.index_take() == RCR_OK);
        CHECK(web_marks.back() == "\"v1\"" && bodies_sent == bodies && e.ram.files[RC_KEEP_FILE] == kept && rc.read_time() == g_utc && e.logged("no registry has changed"));
        CHECK(e.ram.stats - stats <= 8 && e.cor_opens() == opens && installed(rc) == N);
        web_etag.clear();                                                // a server without marks: the same bytes are the same registry
        e.logs.clear();
        CHECK(rc.index_read(&g) == RCR_OK && rc.index_take() == RCR_OK && e.logged("no registry has changed") && e.ram.files[RC_KEEP_FILE] == kept);
        // S6: the registry changed: taken in, kept with its new mark
        v[0] = Ent("c00", "Core 00", "core", "stable", "0.2.0", A2);
        serve(OFFICIAL_INDEX, index_json(v));
        web_etag[OFFICIAL_INDEX] = "\"v2\"";
        CHECK(rc.index_read(&g) == RCR_OK && rc.index_take() == RCR_OK && rc.row(row_of(rc, "c00")).mark == RCM_UPDATE && rc.update_count() == 1 && e.ram.files[RC_KEEP_FILE] != kept);
        CHECK(e.cor_opens() == opens);
    }
    {   // S3: outside F5 one .cor is replaced, one added, one deleted, one renamed: only those are read
        e.ram.put(cor_path("SD", "c01"), A2);
        e.ram.put(cor_path("SD", "c45"), A1);
        e.ram.files.erase(cor_path("SD", "c02"));
        e.ram.files[cor_path("SD", "c44")] = e.ram.files[cor_path("SD", "c03")];
        e.ram.files.erase(cor_path("SD", "c03"));
        const int opens = e.cor_opens(), stats = e.ram.stats;
        RegClient rc(e);
        CHECK(rc.index_kept() && rc.pending() == 3 && e.cor_opens() == opens);
        CHECK(!(rc.row(row_of(rc, "c02")).flags & RCF_INSTALLED) && !(rc.row(row_of(rc, "c03")).flags & RCF_INSTALLED));
        const RcRow &p = rc.row(row_of(rc, "c01"));
        CHECK((p.flags & RCF_PENDING) && p.mark == RCM_NONE && !p.installed[0] && !rc_row_act(p, RCK_CORE)[0]);                  // E5
        RcOutcome o;
        CHECK(rc.install(row_of(rc, "c01"), &o) == RCR_READING && rc.remove(row_of(rc, "c45"), &o) == RCR_READING && e.ram.has(cor_path("SD", "c45")));
        CHECK(steps(rc) == 3 && e.cor_opens() == opens + 3 && e.ram.stats - stats < 20);
        CHECK(!strcmp(rc.row(row_of(rc, "c01")).installed, "0.2.0") && rc.row(row_of(rc, "c45")).mark == RCM_NOSOURCE && rc.row(row_of(rc, "c44")).mark == RCM_NOSOURCE);
    }
    {   // S4: install, update and remove are in the rows and the table at once, no folder is listed again; the next F5 reads nothing
        RegClient rc(e);
        CHECK(rc.index_kept() && rc.pending() == 0);
        RcOutcome o;
        const int scans = e.scans;
        rc.set_home("SD");
        CHECK(rc.install(row_of(rc, "c49"), &o) == RCR_OK && rc.row(row_of(rc, "c49")).mark == RCM_INSTALLED && e.scans == scans);
        serve_ent(v[0], A2);
        CHECK(rc.install(row_of(rc, "c00"), &o) == RCR_OK && rc.row(row_of(rc, "c00")).mark == RCM_INSTALLED && !strcmp(rc.row(row_of(rc, "c00")).installed, "0.2.0") && e.scans == scans);
        CHECK(rc.remove(row_of(rc, "c10"), &o) == RCR_OK && !(rc.row(row_of(rc, "c10")).flags & RCF_INSTALLED) && e.scans == scans);
        e.power_cycle();
        const int opens = e.cor_opens();
        RegClient next(e);
        CHECK(next.index_kept() && next.pending() == 0 && e.cor_opens() == opens && next.row(row_of(next, "c00")).mark == RCM_INSTALLED && next.row(row_of(next, "c49")).mark == RCM_INSTALLED);
    }
    {   // E6: a listing that breaks off or fails never means "not installed"
        RegClient whole(e);
        CHECK(whole.index_kept());
        const int n = installed(whole);
        e.scan_broken.insert("/SD/cores");
        RegClient rc(e);
        CHECK(rc.index_kept() && installed(rc) == n && rc.pending() == 0);
        e.scan_broken.clear();
        e.scan_dead.insert("/SD/cores");
        RegClient rd(e);
        CHECK(rd.index_kept() && installed(rd) == n);
        e.scan_dead.clear();
        // S9: the medium is away: no row says installed; it is back: nothing is read anew
        e.mediav.erase(e.mediav.begin());
        const int opens = e.cor_opens();
        RegClient away(e);
        CHECK(away.index_kept() && installed(away) == 0 && away.pending() == 0);
        e.mediav.insert(e.mediav.begin(), "SD");
        RegClient back(e);
        CHECK(back.index_kept() && installed(back) == n && back.pending() == 0 && e.cor_opens() == opens);
        // S9: the table's file is damaged, of another format, missing, or cannot be written: it is made again or done without
        const std::string T = "/SD/MultiCore/caches/cores.tbl";
        CHECK(e.cache.has(T));
        const Bytes good = e.cache.files[T];
        for (int k = 0; k < 4; k++) {
            e.cache.files[T] = good;
            if (k == 0) e.cache.files[T][good.size() / 2] ^= 1;
            if (k == 1) e.cache.files[T][8] ^= 1;                        // the format number
            if (k == 2) e.cache.files.erase(T);
            if (k == 3) { e.cache.files.erase(T); e.cache.write_fails = true; }
            e.power_cycle();
            RegClient rc2(e);
            CHECK(rc2.index_kept() && rc2.pending() > 0 && installed(rc2) == 0);
            steps(rc2);
            CHECK(rc2.pending() == 0 && installed(rc2) == n);
        }
        e.cache.write_fails = false;
    }
    {   // S10: a cut replace is put right from the listing
        e.ram.files[cor_path("SD", "c05") + ".old"] = e.ram.files[cor_path("SD", "c05")];
        e.ram.files.erase(cor_path("SD", "c05"));
        e.ram.put(cor_path("SD", "c05") + ".part", "half");           // T412 D4: without it the .cor was deleted by hand
        e.ram.put(cor_path("SD", "c06") + ".part", "half");
        RegClient rc(e);
        HttpsGate g;
        CHECK(rc.index_kept() && rc.index_read(&g) == RCR_OK && rc.index_take() == RCR_OK);
        CHECK(e.ram.has(cor_path("SD", "c05")) && !e.ram.has(cor_path("SD", "c05") + ".old") && !e.ram.has(cor_path("SD", "c06") + ".part") && (rc.row(row_of(rc, "c05")).flags & RCF_INSTALLED));
    }
    web_etag.clear();
    PASS("T407 S1-S7, S9, S10 PASS: a second F5 and the first after power-on open no .cor; changes outside are read in steps; actions show at once; 304 writes nothing; a broken listing, a medium away and a bad table file\n");
}

// T407 review findings and T404 D10
static void t407_review()
{
    g_mark = fails;
    reset_web();
    std::vector<Ent> v;
    v.push_back(Ent("one", "One", "core", "stable", "0.1.0", A1));
    v.push_back(Ent("two", "Two", "core", "stable", "0.1.0", A1));
    v.push_back(Ent("new", "New", "core", "stable", "0.1.0", A1));
    serve(OFFICIAL_INDEX, index_json(v));
    serve_ent(v[2], A1);
    web_etag[OFFICIAL_INDEX] = "\"v1\"";
    TEnv e;
    e.ram.dirs.insert("/SD/cores");
    e.ram.put(cor_path("SD", "one"), A1);
    e.ram.put(cor_path("SD", "two"), A1);
    e.ram.dirs.insert("/SD/cores/one");
    e.ram.put(rec_path("SD", "one"), "url=https://github.com/trx64-mc/registry\nname=trx64-mc/registry\n");
    RcOutcome o;
    auto steps = [](RegClient &c) { for (int n = 0; c.pending() && n < 500; n++) c.link_step(); };
    {
        RegClient rc(e);
        CHECK(rc.load() == RCR_OK);
        steps(rc);
    }
    {   // F2: the core goes, its record stays on the card: the row is not installed, nothing waits to be read
        RegClient rc(e);
        CHECK(rc.index_kept() && (rc.row(row_of(rc, "one")).flags & RCF_INSTALLED));
        e.ram.remove_refused.insert(rec_path("SD", "one"));
        CHECK(rc.remove(row_of(rc, "one"), &o) == RCR_WRITE && !e.ram.has(cor_path("SD", "one")) && !(rc.row(row_of(rc, "one")).flags & RCF_INSTALLED) && rc.pending() == 0);
        e.ram.remove_refused.clear();
        e.ram.put(cor_path("SD", "one"), A1);
    }
    {   // F4: an action while rows wait reads no other core; F15 and T2 below
        e.ram.put(cor_path("SD", "two"), A2);
        RegClient rc(e);
        CHECK(rc.index_kept() && rc.pending() == 2);
        const int opens = e.cor_opens();
        rc.set_home("SD");
        CHECK(rc.install(row_of(rc, "new"), &o) == RCR_OK && rc.pending() == 2 && e.cor_opens() <= opens + 1);
        CHECK(rc.row(row_of(rc, "two")).flags & RCF_PENDING);
        const int before = e.cor_opens();                 // removing a core reads no waiting one either
        CHECK(rc.remove(row_of(rc, "new"), &o) == RCR_OK && rc.pending() == 2 && e.cor_opens() <= before + 1);
        // F9: left with steps open: what was read is on the card
        rc.link_step();
        const int saves = e.saves;
        rc.park();
        CHECK(e.saves == saves + 1);
        e.power_cycle();
        RegClient next(e);
        CHECK(next.index_kept() && next.pending() == 1);
        steps(next);
    }
    {   // the kept client: F5 again is the folders and the rows; F8's time stays with it; another list of registries or another kept file: a new client
        RegClient rc(e);
        CHECK(rc.index_kept() && rc.pending() == 0);
        g_utc += 100;
        HttpsGate g;
        CHECK(rc.index_read(&g) == RCR_OK && rc.index_take() == RCR_OK && rc.read_time() == g_utc);
        const uint32_t at = rc.read_time();
        rc.park();
        const int kept_reads = e.ram.reads[RC_KEEP_FILE], opens = e.cor_opens();
        e.ram.put(cor_path("SD", "two"), A1);
        CHECK(rc.resume() && rc.read_time() == at && rc.pending() == 1 && e.ram.reads[RC_KEEP_FILE] == kept_reads && e.cor_opens() == opens);
        steps(rc);
        CHECK(!strcmp(rc.row(row_of(rc, "two")).installed, "0.1.0"));
        e.mt[RC_KEEP_FILE] = 99;                          // someone else wrote it, or another card
        CHECK(!rc.resume());
        RegClient other(e);
        CHECK(other.index_kept() && other.resume());
        e.srctext = "https://github.com/someone/registry\n";
        CHECK(!other.resume());
        e.srctext.clear();
        RegClient added(e);                               // a registry added while the client is in use: F5 reads anew
        CHECK(added.index_kept());
        CHECK(added.source_add("https://github.com/someone/registry") == RCR_OK);
        added.park();
        CHECK(!added.resume());
        e.srctext.clear();
    }
    {   // F7: a registry is added and removed again; every remaining one answers 304: the kept file is written for the new list
        RegClient rc(e);
        CHECK(rc.load() == RCR_OK);
        CHECK(rc.source_add("https://github.com/someone/registry") == RCR_OK);
        serve(OTHER_INDEX, index_json(std::vector<Ent>()));
        web_etag[OTHER_INDEX] = "\"o1\"";
        CHECK(rc.load() == RCR_OK && rc.source_remove(1) == RCR_OK);
        const Bytes before = e.ram.files[RC_KEEP_FILE];
        HttpsGate g;
        CHECK(rc.index_read(&g) == RCR_OK && rc.index_take() == RCR_OK && e.ram.files[RC_KEEP_FILE] != before);
        RegClient next(e);
        CHECK(next.index_kept() && next.source_count() == 1);
    }
    {   // F15: a table without a free row: a core read in a step keeps its version while F5 is open
        e.mt.erase(RC_KEEP_FILE);
        RegClient first(e);
        CHECK(first.load() == RCR_OK);
        steps(first);
        for (int k = 0; k < 140; k++) {
            char p[64];
            snprintf(p, sizeof(p), "/Usb9/cores/x%03d.cor", k);
            e.ram.put(p, A1);
            RcCor c;
            e.tab->rc_row(p, (uint32_t)A1.size(), e.ram.mtime_of(p), true, &c);
        }
        e.ram.put(cor_path("SD", "new"), A2);
        RegClient rc(e);
        CHECK(rc.index_kept() && rc.pending() == 1);
        rc.link_step();
        CHECK(rc.pending() == 0 && !strcmp(rc.row(row_of(rc, "new")).installed, "0.2.0"));
        rc.refresh();
        CHECK(rc.pending() == 0);
    }
    {   // T404 D10: the auto core on a stick, the MultiCore folder on the card: a new core goes to the card, with the stick in and out
        TEnv t;
        t.ram.dirs.insert("/SD/cores");
        t.ram.dirs.insert("/Usb1");
        t.mediav.push_back("Usb1");
        t.menu_line("/Usb1/cores/q.cor");
        t.cfg.def = 0;
        t.fm = 1;
        t.fmed = "SD";
        char med[RC_MEDIUM_MAX];
        RegClient rc(t);
        CHECK(rc.load() == RCR_OK && rc.home(med, sizeof(med)) == RCR_OK && !strcmp(med, "SD"));
        serve_ent(v[2], A1);
        CHECK(rc.install(row_of(rc, "new"), &o) == RCR_OK && t.ram.has(cor_path("SD", "new")));
        t.mediav.pop_back();
        CHECK(rc.remove(row_of(rc, "new"), &o) == RCR_OK && rc.install(row_of(rc, "new"), &o) == RCR_OK && t.ram.has(cor_path("SD", "new")));
        // the folder's medium does not answer: refused with its name, nothing fetched, no other medium asked for
        t.fm = 2;
        t.fmed = "USB";
        const size_t web = web_log.size();
        CHECK(rc.home(med, sizeof(med)) == RCR_HOME_GONE && !strcmp(med, "USB"));
        rc.set_home("SD");
        CHECK(rc.install(row_of(rc, "one"), &o) == RCR_HOME_GONE && strstr(o.why, "USB does not answer") && web_log.size() == web);
    }
    {   // the stick with the MultiCore folder comes back while F5 is open: what lies on it is read first, nothing is fetched over it
        TEnv t;
        t.ram.dirs.insert("/SD/cores");
        t.fm = 2;
        t.fmed = "Usb1";
        RegClient rc(t);
        CHECK(rc.load() == RCR_OK && !(rc.row(row_of(rc, "new")).flags & RCF_INSTALLED));
        t.ram.dirs.insert("/Usb1");
        t.ram.dirs.insert("/Usb1/cores");
        t.ram.put(cor_path("Usb1", "new"), A1);
        t.mediav.push_back("Usb1");
        t.fm = 1;
        const size_t web = web_log.size();
        CHECK(rc.install(row_of(rc, "new"), &o) == RCR_READING && web_log.size() == web && (rc.row(row_of(rc, "new")).flags & RCF_INSTALLED));
    }
    PASS("T407 review and T404 D10 PASS: a record that stays leaves no installed row; actions read no waiting core; F5 left writes the table; the kept client resumes "
         "without the index, not after other registries or another kept file; a changed list of registries is written on 304; a full table keeps the step's version; "
         "new files go into the MultiCore folder\n");
}

// ======== T412: the version before, the way back, the skip, the one repair rule ========

static std::string upd_path(const char *m, const char *id) { return std::string("/") + m + "/cores/" + id + "/" + id + ".update"; }
static std::string text_of(TEnv &e, const std::string &p) { return e.ram.has(p) ? std::string(e.ram.files[p].begin(), e.ram.files[p].end()) : std::string("(none)"); }

static const std::string TC = "/SD/cores/one.cor";

static void t412_list(const char *version, const Bytes &file)       // the registry lists this version of the core
{
    std::vector<Ent> v;
    v.push_back(Ent("one", "One", "core", "stable", version, file));
    reset_web();
    web_etag.clear();                                               // another index: no 304 for it
    serve(OFFICIAL_INDEX, index_json(v));
    serve_ent(v[0], file);
}

static void t412_install(TEnv &e)                                   // 0.1.0 from the registry, its boot menu line with a name and a default config of the person's
{
    core_folder(e, "SD", "one");
    bootcfg_add(&e.cfg, "before", "/SD/cores/other.cor", "00", 1, 1, 1);
    t412_list("0.1.0", A1);
    RegClient rc(e);
    RcOutcome o;
    rc.set_home("SD");
    CHECK(rc.load() == RCR_OK && rc.install(row_of(rc, "one"), &o) == RCR_OK && e.ram.files[TC] == A1);
    bootcfg_add(&e.cfg, "after", "/SD/cores/third.cor", "00", 1, 1, 1);
    snprintf(e.cfg.e[1].name, sizeof(e.cfg.e[1].name), "My core");
    CHECK(bootcfg_set_defcfg(&e.cfg, 1, "fast"));
}

static bool t412_line_kept(TEnv &e) { return e.cfg.n == 3 && !strcmp(e.cfg.e[1].name, "My core") && TC == e.cfg.e[1].path && !strcmp(e.cfg.e[1].defcfg, "fast"); }

// What the host's look at the core that starts asks (hostui.cc direct_default_state): the file is there and has the size and date of its line
static bool t412_starts(TEnv &e)
{
    FoStat st;
    return e.ram.stat(TC.c_str(), &st) && e.cfg.e[1].size == st.size && e.cfg.e[1].mtime == (st.mtime ? st.mtime : 1) && e.cfg.e[1].hash == sha_of(e.ram.files[TC]);
}

static bool t412_power_on(TEnv &e)                                  // hostui.cc direct_phase: the repair only when the core would not start
{
    if (!t412_starts(e)) {
        CoreFiles f;
        core_repair(e, TC.c_str(), &f);
    }
    return t412_starts(e) && t412_line_kept(e);
}

static void t412_s1()
{
    g_mark = fails;
    TEnv e;
    t412_install(e);
    RcOutcome o;
    RcAllOutcome all;
    const char *ver[] = { "0.2.0", "0.3.0", "0.4.0" };
    const Bytes *file[] = { &A2, &HK, &A4 }, *was[] = { &A1, &A2, &HK };
    for (int i = 0; i < 3; i++) {
        t412_list(ver[i], *file[i]);
        RegClient rc(e);
        CHECK(rc.load() == RCR_OK && rc.update_count() == 1);
        if (i == 1) {
            CHECK(rc.update_all(&all) == RCR_OK && all.updated == 1);
        } else {
            CHECK(rc.install(row_of(rc, "one"), &o) == RCR_OK && o.replaced);
        }
        CHECK(e.ram.files[TC] == *file[i] && e.ram.files[TC + ".old"] == *was[i]);
        CHECK(e.ram.count_suffix(".cor") == 1 && e.ram.count_suffix(".cor.old") == 1 && e.ram.count_suffix(".part") == 0);
        CHECK(rc.load() == RCR_OK && e.ram.files[TC + ".old"] == *was[i]);                    // F5 opened again: the version before stays
        CHECK(folder_intact(e, "SD", "one") && t412_starts(e) && t412_line_kept(e) && !e.ram.has(upd_path("SD", "one")));
    }
    // an update that fails leaves both versions
    t412_list("0.5.0", A1);
    corrupt_url = 1; corrupt_only = "one.bin";
    RegClient rc(e);
    CHECK(rc.load() == RCR_OK && rc.install(row_of(rc, "one"), &o) == RCR_HASH && e.ram.files[TC] == A4 && e.ram.files[TC + ".old"] == HK && e.ram.count_suffix(".part") == 0);
    PASS("T412 S1 PASS: three updates by RETURN and U leave one .cor, the version before as .cor.old and no .part; folder and menu line stay; a failed update leaves both\n");
}

static void t412_s2_s3()
{
    g_mark = fails;
    TEnv e;
    t412_install(e);
    RcOutcome o;
    RcAllOutcome all;
    const std::string U = upd_path("SD", "one");
    t412_list("0.2.0", A2);
    RegClient rc(e);
    CHECK(rc.load() == RCR_OK && rc.install(row_of(rc, "one"), &o) == RCR_OK);
    CHECK(rc.previous(row_of(rc, "one"), &o) == RCR_OK && TC == o.path);
    CHECK(e.ram.files[TC] == A1 && e.ram.files[TC + ".old"] == A2 && e.ram.count_suffix(".part") == 0 && text_of(e, U) == "skip=0.2.0\n");
    CHECK(t412_starts(e) && t412_line_kept(e) && folder_intact(e, "SD", "one"));
    const RcRow &r = rc.row(row_of(rc, "one"));
    CHECK(r.mark == RCM_SKIPPED && !strcmp(r.installed, "0.1.0") && !strcmp(rc_row_act(r, RCK_CORE), "update"));
    CHECK(rc.update_count() == 0 && rc.update_all(&all) == RCR_OK && all.updated == 0 && e.ram.files[TC] == A1);      // U leaves it out
    CHECK(rc.previous(row_of(rc, "one"), &o) == RCR_OK && e.ram.files[TC] == A2 && e.ram.files[TC + ".old"] == A1);      // S3: a second time: the newer one again, the skip ends
    CHECK(!e.ram.has(U) && rc.row(row_of(rc, "one")).mark == RCM_INSTALLED && t412_starts(e));
    CHECK(rc.previous(row_of(rc, "one"), &o) == RCR_OK && rc.row(row_of(rc, "one")).mark == RCM_SKIPPED);
    CHECK(rc.install(row_of(rc, "one"), &o) == RCR_OK && e.ram.files[TC] == A2 && e.ram.files[TC + ".old"] == A1 && !e.ram.has(U));       // S3: RETURN takes it and ends the skip
    CHECK(rc.row(row_of(rc, "one")).mark == RCM_INSTALLED && t412_starts(e) && t412_line_kept(e));
    // S2: the next newer version comes with U
    CHECK(rc.previous(row_of(rc, "one"), &o) == RCR_OK && text_of(e, U) == "skip=0.2.0\n");
    t412_list("0.4.0", A4);
    CHECK(rc.load() == RCR_OK && rc.row(row_of(rc, "one")).mark == RCM_UPDATE && rc.update_all(&all) == RCR_OK && all.updated == 1);
    CHECK(e.ram.files[TC] == A4 && e.ram.files[TC + ".old"] == A1 && !e.ram.has(U) && t412_starts(e) && t412_line_kept(e));
    // newer than the installed, older than the skipped: not an update either
    CHECK(rc.previous(row_of(rc, "one"), &o) == RCR_OK && text_of(e, U) == "skip=0.4.0\n");
    t412_list("0.2.0", A2);
    CHECK(rc.load() == RCR_OK && rc.row(row_of(rc, "one")).mark == RCM_SKIPPED && rc.update_count() == 0);
    PASS("T412 S2, S3 PASS: back to the version before, U leaves the skipped one out and takes the next newer; RETURN or a second way back ends the skip\n");
}

static void t412_record()                                           // D2
{
    g_mark = fails;
    TEnv e;
    t412_install(e);
    RcOutcome o;
    const std::string U = upd_path("SD", "one");
    t412_list("0.2.0", A2);
    RegClient rc(e);
    e.ram.put(U, "auto=on\nnote=mine");                            // keys of others, the last line without its end
    CHECK(rc.load() == RCR_OK && rc.install(row_of(rc, "one"), &o) == RCR_OK && text_of(e, U) == "auto=on\nnote=mine");
    CHECK(rc.previous(row_of(rc, "one"), &o) == RCR_OK && text_of(e, U) == "auto=on\nnote=mine\nskip=0.2.0\n");
    CHECK(rc.previous(row_of(rc, "one"), &o) == RCR_OK && text_of(e, U) == "auto=on\nnote=mine\n");
    CHECK(rc.previous(row_of(rc, "one"), &o) == RCR_OK && rc.row(row_of(rc, "one")).mark == RCM_SKIPPED);
    const char *cut[] = { "", "sk", "skip=", "skip=\n" };
    for (int i = 0; i < 4; i++) {
        e.ram.put(U, cut[i]);
        e.cache.files.clear();                                      // the table's row holds what the record said: read anew
        e.power_cycle();
        rc.refresh();
        while (rc.pending()) rc.link_step();
        CHECK(rc.row(row_of(rc, "one")).mark == RCM_UPDATE);        // nothing is skipped
    }
    PASS("T412 D2 PASS: keys of others stay in <id>.update; an empty or cut file skips nothing\n");
}

static void t412_s4()
{
    g_mark = fails;
    TEnv e;
    t412_install(e);
    RcOutcome o;
    const std::string U = upd_path("SD", "one");
    t412_list("0.2.0", A2);
    RegClient rc(e);
    CHECK(rc.load() == RCR_OK);
    auto same = [&](RcResult want, const Bytes &cor) {
        const std::map<std::string, Bytes> was = e.ram.files;
        const RcResult got = rc.previous(row_of(rc, "one"), &o);
        CHECK(got == want && e.ram.files == was && e.ram.files[TC] == cor && t412_starts(e));
    };
    same(RCR_NO_BEFORE, A1);
    CHECK(rc_result_str(RCR_NO_BEFORE)[0] != '?' && rc.previous(-1, &o) == RCR_BAD_ROW);
    CHECK(rc.install(row_of(rc, "one"), &o) == RCR_OK);
    e.ram.busy = "the drive is in use"; same(RCR_RECORD, A2); e.ram.busy = 0;                     // the skip cannot be written
    CHECK(o.why[0] != 0);
    e.ram.put(U, "note=mine\n"); e.ram.write_fails_once = true; same(RCR_RECORD, A2); e.ram.files.erase(U);   // the record opens and the write fails: its other lines are there again
    e.ram.write_fails_once = true; same(RCR_RECORD, A2);                                          // ... and no empty record stays where none was
    e.ram.put(U, std::string(600, 'x').c_str()); same(RCR_RECORD, A2); e.ram.files.erase(U);       // a record this host cannot read whole is not written over
    e.ram.put(U, ("note=" + std::string(500, 'x') + "\n").c_str()); same(RCR_RECORD, A2); e.ram.files.erase(U);   // ... nor one that the skip would make too long to read
    e.ram.put(TC + ".old", "no core"); same(RCR_NOT_COR, A2);
    e.ram.put(TC + ".old", A1);
    e.ram.rename_refused.insert(TC + ".part"); same(RCR_WRITE, A2); e.ram.rename_refused.clear();
    CHECK(!e.ram.has(U));                                                                        // the skip is taken back with the files
    for (int first = 0; first < 2; first++) {   // both renames of an update (0) or of B (1) fail: RETURN, B, U and DEL change nothing until F5 is opened again, which repairs
        TEnv d;
        t412_install(d);
        t412_list("0.2.0", A2);
        {
            RegClient r2(d);
            CHECK(r2.load() == RCR_OK && (!first || r2.install(row_of(r2, "one"), &o) == RCR_OK));
            if (first) {                                             // another version to install after the way back
                t412_list("0.4.0", A4);
                CHECK(r2.load() == RCR_OK);
            }
            d.ram.rename_refused.insert(TC);
            CHECK((first ? r2.previous(row_of(r2, "one"), &o) : r2.install(row_of(r2, "one"), &o)) == RCR_WRITE && !d.ram.has(TC));
            d.ram.rename_refused.clear();
            const std::map<std::string, Bytes> was = d.ram.files;
            CHECK(was.count(TC + ".part") == 1 && was.count(TC + ".old") == 1);
            if (!was.count(TC + ".part") || !was.count(TC + ".old")) continue;
            RcAllOutcome all;
            CHECK(r2.install(row_of(r2, "one"), &o) == RCR_WRITE && strstr(o.why, "when it opens"));
            CHECK(r2.previous(row_of(r2, "one"), &o) == RCR_WRITE && strstr(o.why, "when it opens"));
            CHECK(r2.remove(row_of(r2, "one"), &o) == RCR_WRITE && strstr(o.why, "when it opens"));
            r2.update_all(&all);
            CHECK(d.ram.files[TC + ".part"] == was.at(TC + ".part") && d.ram.files[TC + ".old"] == was.at(TC + ".old") && !d.ram.has(TC) && d.cfg.n == 3);
        }
        RegClient r3(d);
        CHECK(r3.load() == RCR_OK && d.ram.files[TC] == A1 && t412_starts(d) && !strcmp(r3.row(row_of(r3, "one")).installed, "0.1.0"));
    }
    e.ram.put(TC + ".part", "the rest of a cut download");
    CHECK(rc.previous(row_of(rc, "one"), &o) == RCR_OK && e.ram.files[TC] == A1 && e.ram.files[TC + ".old"] == A2 && e.ram.count_suffix(".part") == 0);
    CHECK(rc.previous(row_of(rc, "one"), &o) == RCR_OK);
    snprintf(e.cfg.e[1].path, sizeof(e.cfg.e[1].path), "/SD/cores/ONE.COR");                      // the line in another spelling follows, no second one is made
    CHECK(rc.previous(row_of(rc, "one"), &o) == RCR_OK && e.cfg.n == 3 && !strcmp(e.cfg.e[1].name, "My core") && t412_starts(e) && !strcmp(e.cfg.e[1].path, "/SD/cores/ONE.COR"));
    PASS("T412 S4 PASS: no version before, no place for the skip, a file that is no core, a refused rename: the reason, and no file changed\n");
}

// S6. `way`: the cut is in a way back, else in an update. `at`: after that many renames, 0: before the menu line is saved
static void t412_cut(TEnv &e, bool way, int at)
{
    t412_install(e);
    t412_list("0.2.0", A2);
    bool cut = false;
    try {
        RegClient rc(e);
        RcOutcome o;
        CHECK(rc.load() == RCR_OK);
        if (way) {
            CHECK(rc.install(row_of(rc, "one"), &o) == RCR_OK);
        }
        e.ram.cut_rename = at;
        e.menu_cut = at == 0;
        if (way) {
            rc.previous(row_of(rc, "one"), &o);
        } else {
            rc.install(row_of(rc, "one"), &o);
        }
    } catch (PowerCut &) {
        cut = true;
    }
    CHECK(cut);
    e.ram.cut_rename = 0;
    e.menu_cut = false;
}

static void t412_s6()
{
    g_mark = fails;
    for (int way = 0; way < 2; way++) {
        for (int at = 0; at <= (way ? 3 : 2); at++) {
            for (int by = 0; by < 3; by++) {                         // the next power-on is a direct start; F5 is opened first; the repair itself is cut once
                TEnv e;
                t412_cut(e, way, at);
                CHECK(!t412_starts(e));  // every cut leaves something to repair
                if (by == 1) {
                    RegClient rc(e);
                    CHECK(rc.load() == RCR_OK);
                    CHECK(t412_starts(e) && t412_line_kept(e));
                }
                if (by == 2) {
                    e.ram.cut_rename = 1;
                    e.menu_cut = true;
                    try { t412_power_on(e); } catch (PowerCut &) { }
                    e.ram.cut_rename = 0;
                    e.menu_cut = false;
                }
                CHECK(t412_power_on(e));
                CHECK(e.ram.files[TC] == A1 || e.ram.files[TC] == A2);
                RegClient rc(e);                                     // F5 afterwards: no rest, and the same core
                const Bytes runs = e.ram.files[TC];
                CHECK(rc.load() == RCR_OK && e.ram.files[TC] == runs && e.ram.count_suffix(".part") == 0 && t412_starts(e) && folder_intact(e, "SD", "one"));
            }
        }
    }
    {   // the line cannot be saved after a cut update: the .cor.old beside it tells whose line it is, and the next look repairs it
        TEnv e;
        t412_cut(e, false, 2);
        e.menu_add_fails = 1;
        RegClient rc(e);
        CHECK(rc.load() == RCR_OK && !t412_starts(e));
        e.menu_add_fails = 0;
        CHECK(t412_power_on(e) && t412_line_kept(e));
    }
    {   // a file the person put there is not ours: the line stays as it is
        TEnv e;
        t412_install(e);
        e.ram.put(TC, A4);
        e.ram.put(TC + ".old", A2);
        CoreFiles f;
        core_repair(e, TC.c_str(), &f);
        CHECK(!f.changed && f.cor && f.old && !t412_starts(e));
    }
    {   // a date of 0 is stored as 1
        TEnv e;
        t412_install(e);
        e.ram.mt[TC] = 0; e.cfg.e[1].mtime = 1;
        CHECK(e.ram.rename(TC.c_str(), (TC + ".old").c_str()));
        e.ram.put(TC, A2);
        CHECK(t412_power_on(e) && e.ram.files[TC] == A2);
    }
    {   // the line changed in memory and only its save failed: the core starts
        TEnv e;
        t412_cut(e, true, 2);
        e.menu_add_fails = 2;
        CoreFiles f;
        core_repair(e, TC.c_str(), &f);
        CHECK(!f.changed && t412_starts(e));
    }
    {   // the medium refuses the repair once: the two files wait for the next look
        TEnv e;
        t412_cut(e, false, 1);
        e.ram.rename_refused.insert(TC);
        RegClient rc(e);
        CHECK(rc.load() == RCR_OK && !e.ram.has(TC) && e.ram.has(TC + ".old") && e.ram.has(TC + ".part"));
        e.ram.rename_refused.clear();
        CHECK(t412_power_on(e) && e.ram.files[TC] == A1);
    }
    {   // no network: F5 repairs from what lies on the medium, also a core no index lists
        TEnv e;
        t412_cut(e, true, 1);
        gate_ok = false;
        RegClient rc(e);
        CHECK(rc.index_kept() && t412_starts(e));
        gate_ok = true;
        TEnv u;
        t412_cut(u, true, 1);
        reset_web();
        serve(OFFICIAL_INDEX, index_json(std::vector<Ent>()));
        RegClient r2(u);
        CHECK(r2.load() == RCR_OK && t412_starts(u) && loose_row(r2, "one") >= 0);
    }
    {   // a medium with two cores folders: the cut core lies in the second
        struct TwoEnv : TEnv {
            int cores_dirs(const char *medium, char out[2][RC_CDIR_MAX]) { snprintf(out[0], RC_CDIR_MAX, "/%s/TRX64/cores", medium); snprintf(out[1], RC_CDIR_MAX, "/%s/cores", medium); return 2; }
        };
        TEnv c;
        t412_cut(c, true, 1);
        TwoEnv e;
        e.ram = c.ram;
        e.cfg = c.cfg;
        e.ram.dirs.insert("/SD/TRX64"); e.ram.dirs.insert("/SD/TRX64/cores");
        RegClient rc(e);
        CHECK(rc.load() == RCR_OK && t412_starts(e) && e.ram.count_suffix(".part") == 0);
    }
    {   // no source record: the files are the person's own, the line waits for their check
        TEnv e;
        t412_install(e);
        CHECK(e.ram.rename(TC.c_str(), (TC + ".old").c_str()));
        e.ram.put(TC, A4);
        e.ram.files.erase(rec_path("SD", "one"));
        CHECK(!t412_power_on(e) && e.ram.files[TC] == A4);
    }
    PASS("T412 S6 PASS: the power goes after each rename of an update and of a way back, or before the line is saved: the next start runs one of the two versions, its line fits\n");
}

static void t412_s7()
{
    g_mark = fails;
    RcOutcome o;
    {   // deleted by hand beside its version before: it stays deleted, for the host and for F5
        TEnv e;
        t412_install(e);
        t412_list("0.2.0", A2);
        RegClient rc(e);
        CHECK(rc.load() == RCR_OK && rc.install(row_of(rc, "one"), &o) == RCR_OK);
        e.ram.remove(TC.c_str());
        CHECK(!t412_power_on(e) && !e.ram.has(TC) && rc.load() == RCR_OK && !e.ram.has(TC) && !(rc.row(row_of(rc, "one")).flags & RCF_INSTALLED));
    }
    {   // DEL in F5
        TEnv e;
        t412_install(e);
        t412_list("0.2.0", A2);
        RegClient rc(e);
        CHECK(rc.load() == RCR_OK && rc.install(row_of(rc, "one"), &o) == RCR_OK && rc.previous(row_of(rc, "one"), &o) == RCR_OK);
        CHECK(e.ram.has(TC + ".old") && e.ram.has(upd_path("SD", "one")));
        e.ram.remove_refused.insert(TC);                              // the .cor stays: so does all that belongs to it
        CHECK(rc.remove(row_of(rc, "one"), &o) == RCR_WRITE && e.ram.has(TC) && e.ram.has(TC + ".old") && e.ram.has(upd_path("SD", "one")));
        e.ram.remove_refused.clear();
        rc.refresh();
        while (rc.pending()) rc.link_step();
        CHECK(rc.remove(row_of(rc, "one"), &o) == RCR_OK && !e.ram.has(TC) && !e.ram.has(TC + ".old") && !e.ram.has(upd_path("SD", "one")) && folder_intact(e, "SD", "one"));
    }
    for (int way = 0; way < 2; way++) {                               // the whole newer version is left as .part: a deleted core does not come back from it
        TEnv e;
        t412_cut(e, true, 2);
        CHECK(t412_power_on(e) && e.ram.files[TC + ".part"] == A2);
        RegClient rc(e);
        if (way) {
            CHECK(rc.index_kept());
            while (rc.pending()) rc.link_step();
            e.ram.put(TC + ".part", A2);
            CHECK(rc.remove(row_of(rc, "one"), &o) == RCR_OK);
        } else {
            CHECK(e.ram.remove(TC.c_str()) && core_rests_remove(e.ram, TC.c_str()));
        }
        CHECK(rc.load() == RCR_OK && !e.ram.has(TC) && e.ram.count_suffix(".part") == 0 && e.ram.count_suffix(".old") == 0);
    }
    {   // the helper of both ways in F3: only a .cor has rests
        TEnv e;
        t412_install(e);
        e.ram.put("/SD/cores/notes.txt.old", "mine");
        CHECK(core_rests_remove(e.ram, "/SD/cores/notes.txt") && e.ram.has("/SD/cores/notes.txt.old"));
        const std::string deep = "/SD/" + std::string(110, 'f') + "/" + std::string(39, 'i') + ".cor";   // the .cor fits, its record's path does not
        char rec[FO_PATH_MAX];
        e.ram.put(deep + ".old", A1); e.ram.put(deep + ".part", A1);
        CHECK(!core_update_path(deep.c_str(), rec, sizeof(rec)) && core_has_before(e.ram, deep.c_str()));
        CHECK(core_rests_remove(e.ram, deep.c_str()) && !e.ram.has(deep + ".old") && !e.ram.has(deep + ".part"));
    }
    PASS("T412 S7 PASS: a .cor deleted by hand stays deleted; DEL takes the version before and the record along, the core's folder stays\n");
}

static void t412_row()                                              // D5: the row's two versions come from the table; an opening reads neither file again
{
    g_mark = fails;
    TEnv e;
    t412_install(e);
    RcOutcome o;
    t412_list("0.2.0", A2);
    {
        RegClient rc(e);
        CHECK(rc.load() == RCR_OK && !rc.row(row_of(rc, "one")).before[0] && rc.install(row_of(rc, "one"), &o) == RCR_OK);
        CHECK(rc.pending() == 0 && !strcmp(rc.row(row_of(rc, "one")).before, "0.1.0") && !rc.row(row_of(rc, "one")).skipped[0]);
        CHECK(rc.previous(row_of(rc, "one"), &o) == RCR_OK && !strcmp(rc.row(row_of(rc, "one")).installed, "0.1.0"));
        CHECK(rc.pending() == 0 && !strcmp(rc.row(row_of(rc, "one")).before, "0.2.0") && !strcmp(rc.row(row_of(rc, "one")).skipped, "0.2.0"));
    }
    e.power_cycle();                                                // the next start: from the table on the card
    {
        e.ram.stats = e.ram.opens = 0;
        e.ram.reads.clear();
        e.cm.cors.clear();
        RegClient rc(e);
        CHECK(rc.index_kept() && rc.pending() == 0);
        const RcRow &r = rc.row(row_of(rc, "one"));
        CHECK(r.mark == RCM_SKIPPED && !strcmp(r.before, "0.2.0") && !strcmp(r.skipped, "0.2.0"));
        CHECK(!e.ram.reads.count(TC) && !e.ram.reads.count(TC + ".old") && !e.ram.reads.count(upd_path("SD", "one")) && e.cm.cors.empty());
        CHECK(e.ram.stats <= 3);                                    // the kept list and the list of registries; none for the core
    }
    e.ram.put(TC + ".old", A4);                                     // another .old, put there on a computer: read anew in a step
    {
        RegClient rc(e);
        CHECK(rc.index_kept() && rc.pending() == 1 && rc.previous(row_of(rc, "one"), &o) == RCR_READING);
        while (rc.pending()) rc.link_step();
        CHECK(!strcmp(rc.row(row_of(rc, "one")).before, "0.4.0"));
    }
    e.ram.put(TC, "damaged by the medium");                         // the way back is there for this too
    {
        RegClient rc(e);
        CHECK(rc.index_kept());
        while (rc.pending()) rc.link_step();
        CHECK(!strcmp(rc.row(row_of(rc, "one")).before, "0.4.0"));
        CHECK(rc.previous(row_of(rc, "one"), &o) == RCR_OK && e.ram.files[TC] == A4 && t412_starts(e));
    }
    e.ram.files.erase(TC + ".old");
    {
        RegClient rc(e);
        CHECK(rc.index_kept());
        while (rc.pending()) rc.link_step();
        CHECK(!rc.row(row_of(rc, "one")).before[0] && rc.previous(row_of(rc, "one"), &o) == RCR_NO_BEFORE);
    }
    PASS("T412 D5 PASS: the row names the version before and the skipped one from the table; no file is opened and no directory entry asked for them\n");
}

static void t412()
{
    t412_row();
    t412_s1();
    t412_s2_s3();
    t412_record();
    t412_s4();
    t412_s6();
    t412_s7();
}

int main(int argc, char **argv)
{
    test_use_part_50t();                  // T53 F4: no part until a test names it
    if (argc < 2) { printf("usage: test_regclient FIXDIR\n"); return 2; }
    fix = argv[1];
    A1 = slurp(fix + "/a1.cor"); A2 = slurp(fix + "/a2.cor"); A4 = slurp(fix + "/a4.cor"); HK = slurp(fix + "/hooks.cor"); HOSTBIN = slurp(fix + "/host.bin");
    Bytes B1 = A1; B1[B1.size() / 3] ^= 0x55;                                       // a second core of its own bytes (the client does not read the id from the file)
    CHECK(A1.size() > 1000 && A2.size() > 1000 && A1 != A2 && HK.size() > 1000 && !HOSTBIN.empty());

    // ======== S9: the registry's own index, every entry parsed; an entry that cannot be parsed is skipped with its reason ========
    {
        g_mark = fails;
        reset_web();
        TEnv e;
        Bytes real = slurp(fix + "/regindex-t50.json");
        web[OFFICIAL_INDEX] = real;
        RegClient rc(e);
        CHECK(rc.source_count() == 1 && rc.source(0).official && !strcmp(rc.source(0).url, OFFICIAL));
        CHECK(rc.load() == RCR_OK);
        CHECK(web_log.size() == 1 && web_log[0] == OFFICIAL_INDEX);                    // a 50T board reads index-t50.json
        CHECK(rc.entry_total() == 26 && rc.skip_count() == 0);
        CHECK(rc.count() == 25);                                                       // the one hidden entry is not a row (S27)
        CHECK(row_of(rc, "example") < 0 && row_of(rc, "amiga") >= 0 && row_of(rc, "zx") >= 0);
        CHECK(rc.entry_of(0).kind == RCK_HOST && rc.row(0).mark == RCM_HOST);           // the host update is the first row (T328 D16)
        CHECK(!strcmp(rc.entry_of(row_of(rc, "amiga")).version, "0.4.0") && rc.entry_of(row_of(rc, "amiga")).size == 3302677);
        for (int i = 1; i < rc.count(); i++) CHECK(rc.entry_of(i - 1).kind == RCK_HOST || strcasecmp(rc.entry_of(i - 1).name, rc.entry_of(i).name) <= 0);
        // a 100T board reads index-t100.json
        TEnv e2; e2.type = 3; web_log.clear();
        serve("https://github.com/trx64-mc/registry/releases/download/index/index-t100.json", index_json(std::vector<Ent>(), "t100"));
        RegClient r2(e2);
        CHECK(r2.load() == RCR_OK && web_log.size() == 1 && web_log[0].find("index-t100.json") != std::string::npos && r2.count() == 0);
        // entries the host cannot parse: skipped, named; the others stay
        std::vector<Ent> v;
        v.push_back(Ent("good", "Good", "core", "stable", "1.0.0", A1));
        v.push_back(Ent("Bad Id", "Bad id", "core", "stable", "1.0.0", A1));
        v.push_back(Ent("nover", "No version", "core", "stable", "", A1));
        v.push_back(Ent("badkind", "Bad kind", "firmware", "stable", "1.0.0", A1));
        v.push_back(Ent("badlisted", "Bad listed", "core", "maybe", "1.0.0", A1));
        v.push_back(Ent("good", "Good again", "core", "stable", "1.1.0", A1));
        Ent shortsha("shortsha", "Short sha", "core", "stable", "1.0.0", A1); shortsha.sha = "abc";
        v.push_back(shortsha);
        Ent http("plain", "Plain http", "core", "stable", "1.0.0", A1); http.url = "http://x/y";
        v.push_back(http);
        Ent away("away", "Not on GitHub", "core", "stable", "1.0.0", A1); away.url = "https://example.com/r/releases/download/away/away.cor";   // T239.4 D3 (review D2)
        v.push_back(away);
        v.push_back(Ent("fine", "Fine", "core", "stable", "1.0.0", A1));
        TEnv e3; reset_web(); serve(OFFICIAL_INDEX, index_json(v));
        RegClient r3(e3);
        CHECK(r3.load() == RCR_OK);
        CHECK(r3.entry_total() == 2 && r3.count() == 2 && row_of(r3, "good") >= 0 && row_of(r3, "fine") >= 0);
        CHECK(r3.skip_count() == 8);
        bool named = true;
        for (int i = 0; i < r3.skip_count(); i++) named = named && r3.skip(i).why[0];
        CHECK(named && !strcmp(r3.skip(0).id, "Bad Id") && strstr(r3.skip(2).why, "kind") && strstr(r3.skip(3).why, "listed"));
        CHECK(!strcmp(r3.skip(7).id, "away") && !strcmp(r3.skip(7).why, "its file is not on github.com"));
        CHECK(e3.logged("skipped") && !strcmp(r3.entry(row_of(r3, "good")).version, "1.0.0"));   // the first of two equal ids stays
        // an index that is not this host's: another format, another part, no JSON: no source ok
        TEnv e4; reset_web(); serve(OFFICIAL_INDEX, index_json(v, "t50", 2));
        RegClient r4(e4);
        CHECK(r4.load() == RCR_NO_INDEX && !r4.source(0).ok && strstr(r4.source(0).why, "format 2") && r4.count() == 0);
        reset_web(); serve(OFFICIAL_INDEX, index_json(v, "t100"));
        CHECK(r4.load() == RCR_NO_INDEX && strstr(r4.source(0).why, "t100"));
        reset_web(); serve(OFFICIAL_INDEX, "this is not json");
        CHECK(r4.load() == RCR_NO_INDEX && !r4.source(0).ok);
        reset_web(); web_status[OFFICIAL_INDEX] = 404;
        CHECK(r4.load() == RCR_NO_INDEX && strstr(r4.source(0).why, "404"));
        PASS("S9 PASS: the registry's index of 26 entries parses, 25 rows, host first; 8 bad entries skipped with reasons (one whose file is not on github.com); index-t50 / index-t100 by part\n");
    }

    // ======== S27, S28, S29, S30: hidden / test / stable, the option ========
    {
        g_mark = fails;
        reset_web();
        std::vector<Ent> v;
        v.push_back(Ent("alpha", "Alpha", "core", "stable", "1.0.0", A1));
        v.push_back(Ent("beta", "Beta", "core", "test", "1.0.0", A1));
        v.push_back(Ent("gamma", "Gamma", "core", "hidden", "1.0.0", A1));
        v.push_back(Ent("delta", "Delta", "core", "", "1.0.0", A1));              // no field (S29)
        v.push_back(Ent("host-t", "Host test", "host", "test", "9.0.0", HOSTBIN));
        serve(OFFICIAL_INDEX, index_json(v));
        TEnv e;
        RegClient rc(e);
        CHECK(!rc.show_test());                                                    // S30: off in a new installation
        CHECK(rc.load() == RCR_OK && rc.entry_total() == 5);
        CHECK(rc.entry(0).listed == RCL_STABLE && rc.entry(3).listed == RCL_STABLE);   // a missing field is stable
        CHECK(rc.count() == 2 && row_of(rc, "alpha") >= 0 && row_of(rc, "delta") >= 0 && row_of(rc, "beta") < 0 && row_of(rc, "gamma") < 0 && row_of(rc, "host-t") < 0);   // S28 off
        CHECK(rc.set_show_test(true) == RCR_OK && rc.show_test());
        CHECK(rc.count() == 4 && row_of(rc, "beta") >= 0 && rc.row(row_of(rc, "beta")).mark == RCM_TEST && row_of(rc, "gamma") < 0);   // S28 on; S27 hidden in both
        CHECK(rc.row(row_of(rc, "host-t")).mark == RCM_HOST && (rc.row(row_of(rc, "host-t")).flags & RCF_TEST) && rc.entry_of(0).kind == RCK_HOST);
        CHECK(rc.set_show_test(false) == RCR_OK && rc.count() == 2);
        e.test_store_ok = false;
        CHECK(rc.set_show_test(true) == RCR_SAVE && !rc.show_test() && rc.count() == 2);   // not stored: not applied either
        PASS("S27 S28 S29 S30 PASS: hidden never listed; test only with the option; a missing field is stable; the option is off by default and a failed store keeps it\n");
    }

    // ======== T391 S8: Show test entries off, an installed test core keeps its row ========
    {
        g_mark = fails;
        reset_web();
        std::vector<Ent> v, w;
        v.push_back(Ent("rec", "With a record", "core", "test", "0.2.0", A2));
        v.push_back(Ent("bare", "Without a record", "core", "test", "0.2.0", A2));
        v.push_back(Ent("absent", "Not installed", "core", "test", "0.2.0", A2));
        v.push_back(Ent("both", "Test here", "core", "test", "0.2.0", A2));
        v.push_back(Ent("theirs", "Test here too", "core", "test", "0.2.0", A2));
        w.push_back(Ent("both", "Listed there", "core", "stable", "0.2.0", A2));
        w.push_back(Ent("theirs", "Test there", "core", "test", "0.2.0", A2));
        serve(OFFICIAL_INDEX, index_json(v));
        serve(OTHER_INDEX, index_json(w));
        for (const Ent &x : v) web[x.url] = A2;
        TEnv e;
        e.srctext = std::string(OTHER) + "\n";
        char rec[300], other[300];
        snprintf(rec, sizeof(rec), "url=%s\nname=trx64-mc/registry\n", OFFICIAL);
        snprintf(other, sizeof(other), "url=%s\nname=someone/registry\n", OTHER);
        const char *const ids[] = { "rec", "bare", "both", "theirs" };
        for (const char *id : ids) { core_folder(e, "SD", id); e.ram.put(cor_path("SD", id), A1); }
        e.ram.put(rec_path("SD", "rec"), rec);
        e.ram.put(rec_path("SD", "theirs"), other);                                  // installed from the other registry, a test entry in both
        RegClient rc(e);
        CHECK(!rc.show_test() && rc.load() == RCR_OK && rc.count() == 4);
        CHECK(row_of(rc, "rec") >= 0 && rc.row(row_of(rc, "rec")).mark == RCM_UPDATE && !strcmp(rc_row_act(rc.row(row_of(rc, "rec")), RCK_CORE), "update"));
        CHECK(row_of(rc, "bare") >= 0 && rc.row(row_of(rc, "bare")).mark == RCM_NOSOURCE);
        CHECK(row_of(rc, "absent") < 0 && loose_row(rc, "absent") < 0);
        CHECK(row_of(rc, "both", 0) < 0 && row_of(rc, "both", 1) >= 0);              // no record, listed normally elsewhere: one row
        CHECK(row_of(rc, "theirs", 0) < 0 && row_of(rc, "theirs", 1) >= 0 && loose_row(rc, "theirs") < 0);   // the record names the other registry: its row only
        CHECK(rc.update_count() == 2);
        RcOutcome o;
        CHECK(rc.remove(row_of(rc, "bare"), &o) == RCR_OK && !e.ram.has(cor_path("SD", "bare")) && row_of(rc, "bare") < 0);
        CHECK(rc.install(row_of(rc, "rec"), &o) == RCR_OK && e.ram.files[cor_path("SD", "rec")] == A2 && row_of(rc, "rec") >= 0);
        PASS("T391 S8 PASS: Show test entries off: an installed test core with and without a record has its row, one not installed none, an id shown elsewhere no second row\n");
    }

    // ======== S10: the marks ========
    {
        g_mark = fails;
        reset_web();
        std::vector<Ent> v;
        v.push_back(Ent("cur", "Current", "core", "stable", "0.1.0", A1));
        v.push_back(Ent("upd", "Update", "core", "stable", "0.2.0", A2));
        v.push_back(Ent("nos", "No source", "core", "stable", "0.2.0", A2));
        v.push_back(Ent("new", "New", "core", "stable", "0.1.0", A1));
        v.push_back(Ent("hst", "Host", "host", "stable", "0.3.5", HOSTBIN));
        serve(OFFICIAL_INDEX, index_json(v));
        TEnv e;
        char rec[300];
        snprintf(rec, sizeof(rec), "url=%s\nname=trx64-mc/registry\n", OFFICIAL);
        core_folder(e, "SD", "cur"); e.ram.put(cor_path("SD", "cur"), A1); e.ram.put(rec_path("SD", "cur"), rec);
        core_folder(e, "SD", "upd"); e.ram.put(cor_path("SD", "upd"), A1); e.ram.put(rec_path("SD", "upd"), rec);
        core_folder(e, "Usb0", "nos"); e.ram.put(cor_path("Usb0", "nos"), A1);
        e.menu_line(cor_path("SD", "cur").c_str());
        RegClient rc(e);
        CHECK(rc.load() == RCR_OK && rc.count() == 5);
        const RcRow &c = rc.row(row_of(rc, "cur")), &u = rc.row(row_of(rc, "upd")), &n = rc.row(row_of(rc, "nos")), &nw = rc.row(row_of(rc, "new")), &h = rc.row(row_of(rc, "hst"));
        CHECK(c.mark == RCM_INSTALLED && !strcmp(c.installed, "0.1.0") && (c.flags & RCF_IN_MENU) && !strcmp(c.medium, "SD"));
        CHECK(u.mark == RCM_UPDATE && !strcmp(u.installed, "0.1.0") && !(u.flags & RCF_IN_MENU));
        CHECK(n.mark == RCM_NOSOURCE && !strcmp(n.medium, "Usb0"));
        CHECK(!n.origin[0] && !strcmp(c.origin, "trx64-mc/registry") && !nw.origin[0]);       // Alex 2026-12-18: the Registry cell shows the origin ("-" for none), only an installed core has one
        CHECK(nw.mark == RCM_NONE && !(nw.flags & RCF_INSTALLED));
        CHECK(h.mark == RCM_HOST && (h.flags & RCF_HOST_NEWER));
        CHECK(!strcmp(rc_row_act(rc.row(row_of(rc, "hst")), RCK_HOST), "update"));
        e.hostv = "0.3.5"; reread(rc);
        CHECK(!(rc.row(row_of(rc, "hst")).flags & RCF_HOST_NEWER));
        CHECK(!rc_row_act(rc.row(row_of(rc, "hst")), RCK_HOST)[0]);                                   // T391 S7: not newer: no install, on the board and the page
        PASS("S10 PASS: marks installed, update, no source, host (and none); the row holds no maintainer and no maintenance state; an installed core with a record names its origin, one without none\n");
    }

    // ======== S16: the home medium ========
    {
        g_mark = fails;
        BootCfg c; bootcfg_init(&c);
        char m[16];
        CHECK(!rc_home_medium(c, m, sizeof(m)));                                   // an empty boot.cfg: ask
        char h[65] = "00";
        bootcfg_add(&c, "a", "/SD/cores/a.cor", h); bootcfg_add(&c, "b", "/Usb0/cores/b.cor", h); bootcfg_add(&c, "c", "/Usb0/cores/c.cor", h);
        c.def = 0;
        CHECK(rc_home_medium(c, m, sizeof(m)) && !strcmp(m, "SD"));                // the default entry's medium wins over the majority
        c.def = 2;
        CHECK(rc_home_medium(c, m, sizeof(m)) && !strcmp(m, "Usb0"));
        c.def = -1;
        CHECK(rc_home_medium(c, m, sizeof(m)) && !strcmp(m, "Usb0"));              // no default: the medium most entries are on
        BootCfg f; bootcfg_init(&f);
        bootcfg_add(&f, "fw", "/Flash/x.cfw", h); bootcfg_add(&f, "a", "/SD/cores/a.cor", h);
        f.def = 0;
        CHECK(rc_home_medium(f, m, sizeof(m)) && !strcmp(m, "SD"));                // /Flash is no home
        BootCfg g; bootcfg_init(&g); bootcfg_add(&g, "fw", "/Flash/x.cfw", h);
        CHECK(!rc_home_medium(g, m, sizeof(m)));
        // the client asks once and remembers the answer for the session
        reset_web();
        std::vector<Ent> v; v.push_back(Ent("one", "One", "core", "stable", "0.1.0", A1));
        serve(OFFICIAL_INDEX, index_json(v)); serve_ent(v[0], A1);
        TEnv e; RegClient rc(e);
        CHECK(rc.load() == RCR_OK);
        char med[16];
        CHECK(rc.home(med, sizeof(med)) == RCR_HOME_ASK);
        RcOutcome o;
        CHECK(rc.download(0, &o) == RCR_HOME_ASK && e.ram.count_suffix(".cor") == 0 && web_log.size() == 1);   // nothing fetched, nothing written
        rc.set_home("Usb0");
        CHECK(rc.home(med, sizeof(med)) == RCR_OK && !strcmp(med, "Usb0"));
        CHECK(rc.download(0, &o) == RCR_OK && e.ram.has(cor_path("Usb0", "one")));
        e.menu_line("/SD/cores/q.cor"); e.cfg.def = 0;
        CHECK(rc.home(med, sizeof(med)) == RCR_OK && !strcmp(med, "SD"));          // the rule wins over the answer once it gives one
        // T404 S6, S7: the medium of the default entry does not answer: refused with its name, also after an answer of this session; an empty menu asks (above)
        e.mediav.clear(); e.mediav.push_back("Usb0");
        CHECK(rc.home(med, sizeof(med)) == RCR_HOME_GONE && !strcmp(med, "SD"));
        TEnv k; RegClient rk(k); RcOutcome ok;
        CHECK(rk.load() == RCR_OK);
        const size_t web = web_log.size();
        k.menu_line("/Usb1/cores/q.cor"); k.cfg.def = 0;
        k.mediav.clear(); k.mediav.push_back("SD");
        CHECK(rk.install(0, &ok) == RCR_HOME_GONE && !strcmp(ok.why, "USB1 does not answer. Nothing was changed. Check the stick or restart."));
        CHECK(rk.download(0, &ok) == RCR_HOME_GONE && k.ram.count_suffix(".cor") == 0 && web_log.size() == web && k.cfg.n == 1);
        rk.set_home("SD");
        CHECK(rk.download(0, &ok) == RCR_HOME_GONE);
        k.ram.dirs.insert("/Usb1"); k.mediav.push_back("Usb1");                                                // it answers again: the same key goes on
        CHECK(rk.download(0, &ok) == RCR_OK && k.ram.has(cor_path("Usb1", "one")));
        PASS("S16 PASS: default entry's medium, else the majority, /Flash never, empty = ask once; the answer holds for the session\n");
    }

    // ======== S11, S12 (unit part), S13: D and I ========
    {
        g_mark = fails;
        reset_web();
        std::vector<Ent> v; v.push_back(Ent("one", "One", "core", "stable", "0.1.0", A1)); v.push_back(Ent("two", "Two", "core", "stable", "0.1.0", B1));
        serve(OFFICIAL_INDEX, index_json(v)); serve_ent(v[0], A1); serve_ent(v[1], B1);
        TEnv e; e.menu_line("/SD/cores/other.cor"); e.cfg.def = 0;
        RegClient rc(e);
        CHECK(rc.load() == RCR_OK);
        std::string before = std::string((char *)&e.cfg, sizeof(e.cfg));
        RcOutcome o;
        int r1 = row_of(rc, "one");
        CHECK(rc.download(r1, &o) == RCR_OK);                                      // S11: D writes the .cor and leaves boot.cfg alone
        CHECK(e.ram.files[cor_path("SD", "one")] == A1 && std::string((char *)&e.cfg, sizeof(e.cfg)) == before);
        CHECK(e.ram.has(rec_path("SD", "one")) && e.ram.count_suffix(".part") == 0);
        std::string recs(e.ram.files[rec_path("SD", "one")].begin(), e.ram.files[rec_path("SD", "one")].end());
        CHECK(recs == std::string("url=") + OFFICIAL + "\nname=trx64-mc/registry\n");   // the source record, as proposed
        CHECK(rc.row(row_of(rc, "one")).mark == RCM_INSTALLED && !strcmp(o.path, cor_path("SD", "one").c_str()) && !o.added);
        int r2 = row_of(rc, "two");                                                // S12 unit part: I writes the .cor and adds a line
        CHECK(rc.install(r2, &o) == RCR_OK && o.added && e.cfg.n == 2 && !strcmp(e.cfg.e[1].path, cor_path("SD", "two").c_str()));
        CHECK((rc.row(row_of(rc, "two")).flags & RCF_IN_MENU) && e.ram.files[cor_path("SD", "two")] == B1);
        CHECK(rc.install(row_of(rc, "two"), &o) == RCR_CURRENT && e.cfg.n == 2);   // nothing to do twice
        // S13: a full menu
        reset_web(); serve(OFFICIAL_INDEX, index_json(v)); serve_ent(v[0], A1); serve_ent(v[1], B1);
        TEnv f; char hh[65] = "00";
        for (int i = 0; i < BOOT_MAX; i++) { char p[40]; snprintf(p, sizeof(p), "/SD/cores/e%d.cor", i); bootcfg_add(&f.cfg, "e", p, hh, 1, 1, 1); }
        f.cfg.def = 0;
        RegClient rf(f);
        CHECK(rf.load() == RCR_OK && f.cfg.n == BOOT_MAX);
        size_t webn = web_log.size();
        std::string fb((char *)&f.cfg, sizeof(f.cfg));
        CHECK(rf.install(row_of(rf, "one"), &o) == RCR_MENU_FULL && !strcmp(o.why, "Menu full (256/256): remove one in F7 first."));
        CHECK(web_log.size() == webn && f.ram.count_suffix(".cor") == 0 && f.ram.count_suffix(".part") == 0 && std::string((char *)&f.cfg, sizeof(f.cfg)) == fb);
        CHECK(rf.download(row_of(rf, "one"), &o) == RCR_OK && f.ram.has(cor_path("SD", "one")));   // D has no menu line to refuse
        // the menu refuses the line after the download: the file stays, the result says the line failed
        TEnv g; g.menu_add_fails = 1; reset_web(); serve(OFFICIAL_INDEX, index_json(v)); serve_ent(v[0], A1); serve_ent(v[1], B1);
        g.menu_line("/SD/cores/z.cor"); g.cfg.def = 0;
        RegClient rg(g);
        CHECK(rg.load() == RCR_OK && rg.install(row_of(rg, "one"), &o) == RCR_MENU && g.ram.has(cor_path("SD", "one")) && strstr(o.why, "refused"));
        PASS("S11 S12 S13 PASS: D writes the .cor and the source record, boot.cfg byte for byte; I adds the line; 256 lines = menu full, nothing fetched, nothing written\n");
    }

    // ======== S17: size and SHA-256 before the name; the negative control is a download with one byte changed ========
    {
        g_mark = fails;
        reset_web();
        std::vector<Ent> v; v.push_back(Ent("one", "One", "core", "stable", "0.2.0", A2));
        serve(OFFICIAL_INDEX, index_json(v)); serve_ent(v[0], A2);
        TEnv e; char rec[300]; snprintf(rec, sizeof(rec), "url=%s\nname=trx64-mc/registry\n", OFFICIAL);
        core_folder(e, "SD", "one"); e.ram.put(cor_path("SD", "one"), A1); e.ram.put(rec_path("SD", "one"), rec);
        e.menu_line(cor_path("SD", "one").c_str());
        RegClient rc(e);
        CHECK(rc.load() == RCR_OK);
        RcOutcome o;
        int r = row_of(rc, "one");
        CHECK(rc.row(r).mark == RCM_UPDATE);
        corrupt_url = 1;                                                           // one byte of the download changed
        CHECK(rc.install(r, &o) == RCR_HASH);
        CHECK(e.ram.files[cor_path("SD", "one")] == A1 && e.ram.count_suffix(".part") == 0 && e.ram.count_suffix(".old") == 0 && folder_intact(e, "SD", "one"));
        CHECK(rc.row(row_of(rc, "one")).mark == RCM_UPDATE && !strcmp(rc.row(row_of(rc, "one")).installed, "0.1.0"));
        corrupt_url = 0;
        // a new core with the wrong download leaves nothing at all
        TEnv f; reset_web(); serve(OFFICIAL_INDEX, index_json(v)); serve_ent(v[0], A2);
        RegClient rf(f); rf.set_home("SD");
        CHECK(rf.load() == RCR_OK);
        corrupt_url = 1;
        CHECK(rf.install(0, &o) == RCR_HASH && f.ram.count_suffix(".cor") == 0 && f.ram.count_suffix(".part") == 0 && f.cfg.n == 0 && !f.ram.has(rec_path("SD", "one")));
        corrupt_url = 0;
        // the right bytes take the name
        CHECK(rf.install(0, &o) == RCR_OK && f.ram.files[cor_path("SD", "one")] == A2 && f.ram.count_suffix(".part") == 0 && f.cfg.n == 1);
        // a file of another size, a body that is too long, another status, no room, a download cut in the middle, a cancel
        Ent big = v[0]; big.size += 10;
        std::vector<Ent> vb; vb.push_back(big);
        TEnv g; reset_web(); serve(OFFICIAL_INDEX, index_json(vb)); serve_ent(big, A2);
        RegClient rg(g); rg.set_home("SD");
        CHECK(rg.load() == RCR_OK && rg.install(0, &o) == RCR_SIZE && g.ram.count_suffix(".part") == 0 && g.ram.count_suffix(".cor") == 0);
        Ent small = v[0]; small.size -= 10; std::vector<Ent> vs; vs.push_back(small);
        reset_web(); serve(OFFICIAL_INDEX, index_json(vs)); serve_ent(small, A2);
        CHECK(rg.load() == RCR_OK && rg.install(0, &o) == RCR_SIZE && g.ram.count_suffix(".part") == 0);
        reset_web(); serve(OFFICIAL_INDEX, index_json(v));
        CHECK(rg.load() == RCR_OK && rg.install(0, &o) == RCR_DOWNLOAD && strstr(o.why, "404") && g.ram.count_suffix(".part") == 0);
        serve_ent(v[0], A2); g.ram.room = 100;
        CHECK(rg.install(0, &o) == RCR_NO_ROOM && g.ram.count_suffix(".part") == 0); g.ram.room = -1;
        cut_after = 5000;                                                          // the cable is pulled (S18, unit part): the old .cor stays startable
        g.ram.put(cor_path("SD", "one"), A1);
        CHECK(rg.load() == RCR_OK);
        CHECK(rg.install(0, &o) == RCR_DOWNLOAD && strstr(o.why, "connection lost") && g.ram.files[cor_path("SD", "one")] == A1 && g.ram.count_suffix(".part") == 0);
        cut_after = -1;
        static int pcalls; pcalls = 0;
        rg.set_progress([](void *, uint32_t, uint32_t) -> int { return ++pcalls > 2; }, 0);
        CHECK(rg.install(0, &o) == RCR_DOWNLOAD && !strcmp(o.why, "cancelled") && g.ram.count_suffix(".part") == 0 && g.ram.files[cor_path("SD", "one")] == A1);
        rg.set_progress(0, 0);
        // a file that is not a .cor: right size, right SHA-256, nothing this host reads
        Bytes junk(3000, 0x41);
        Ent je("junk", "Junk", "core", "stable", "1.0.0", junk); std::vector<Ent> vj; vj.push_back(je);
        TEnv h; reset_web(); serve(OFFICIAL_INDEX, index_json(vj)); serve_ent(je, junk);
        RegClient rh(h); rh.set_home("SD");
        CHECK(rh.load() == RCR_OK && rh.install(0, &o) == RCR_NOT_COR && h.ram.count_suffix(".part") == 0 && h.ram.count_suffix(".cor") == 0);
        // what an interrupted run left behind is cleaned at the next load: a .part goes, an .old comes back when the .cor is not there
        TEnv k; reset_web(); serve(OFFICIAL_INDEX, index_json(v));
        core_folder(k, "SD", "one");
        k.ram.put(cor_path("SD", "one") + ".part", "half"); k.ram.put(cor_path("SD", "one") + ".old", A1);
        RegClient rk(k);
        CHECK(rk.load() == RCR_OK && !k.ram.has(cor_path("SD", "one") + ".part") && !k.ram.has(cor_path("SD", "one") + ".old") && k.ram.files[cor_path("SD", "one")] == A1);
        k.ram.put(cor_path("SD", "one") + ".old", A2);
        CHECK(rk.load() == RCR_OK && k.ram.files[cor_path("SD", "one") + ".old"] == A2 && k.ram.files[cor_path("SD", "one")] == A1);   // the .cor that is there wins; T412 D1: the version before stays
        PASS("S17 PASS: a wrong SHA-256 leaves the old .cor and no .part; size, status, room, cut and cancel the same; a file that is no .cor is refused; a stale .part is cleaned\n");
    }

    // ======== S19: an update keeps the core's folder and runs no hook ========
    {
        g_mark = fails;
        reset_web();
        std::vector<Ent> v; v.push_back(Ent("one", "One", "core", "stable", "0.2.0", A2));
        serve(OFFICIAL_INDEX, index_json(v)); serve_ent(v[0], A2);
        TEnv e; char rec[300]; snprintf(rec, sizeof(rec), "url=%s\nname=trx64-mc/registry\n", OFFICIAL);
        core_folder(e, "Usb0", "one"); e.ram.put(cor_path("Usb0", "one"), A1); e.ram.put(rec_path("Usb0", "one"), rec);
        e.menu_line(cor_path("Usb0", "one").c_str());
        RegClient rc(e);
        CHECK(rc.load() == RCR_OK);
        std::string oldhash = e.cfg.e[0].hash;
        RcOutcome o;
        CHECK(rc.install(row_of(rc, "one"), &o) == RCR_OK && o.replaced && !o.added);
        CHECK(e.ram.files[cor_path("Usb0", "one")] == A2 && folder_intact(e, "Usb0", "one") && !e.ram.has(cor_path("SD", "one")));   // replaced where it lives, not on the home medium
        CHECK(e.ram.count_suffix(".part") == 0 && e.ram.files[cor_path("Usb0", "one") + ".old"] == A1 && e.cfg.n == 1 && std::string(e.cfg.e[0].hash) == sha_of(A2) && oldhash != e.cfg.e[0].hash);   // the menu line follows the new file
        CHECK(rc.row(row_of(rc, "one")).mark == RCM_INSTALLED && !strcmp(rc.row(row_of(rc, "one")).installed, "0.2.0"));
        CHECK(!e.touched_paths.empty() && e.touched_paths.back() == cor_path("Usb0", "one"));
        PASS("S19 PASS: the update replaces <id>.cor in place, <id>.cfg roms/ saves/ configs/ are as they were, the menu line follows, no .part, the version before as .cor.old (T412 D1)\n");
    }

    // ======== S22, S23, T328 D18: sources that publish the same id; a core without a source; a removed registry ========
    {
        g_mark = fails;
        reset_web();
        std::vector<Ent> va, vb;
        va.push_back(Ent("one", "One", "core", "stable", "0.2.0", A2));
        vb.push_back(Ent("one", "One (other)", "core", "stable", "0.9.0", B1));
        serve(OFFICIAL_INDEX, index_json(va)); serve(OTHER_INDEX, index_json(vb));
        serve_ent(va[0], A2); web["https://github.com/o/r/releases/download/one/other.bin"] = B1;
        vb[0].url = "https://github.com/o/r/releases/download/one/other.bin";
        serve(OTHER_INDEX, index_json(vb));
        TEnv e; char rec[300]; snprintf(rec, sizeof(rec), "url=%s\nname=trx64-mc/registry\n", OFFICIAL);
        core_folder(e, "SD", "one"); e.ram.put(cor_path("SD", "one"), A1); e.ram.put(rec_path("SD", "one"), rec);
        RegClient rc(e);
        CHECK(rc.source_add("https://github.com/someone/registry/") == RCR_OK && rc.source_count() == 2);
        CHECK(rc.load() == RCR_OK && rc.count() == 2);
        int ra = row_of(rc, "one", 0), rb = row_of(rc, "one", 1);
        CHECK(ra >= 0 && rb >= 0 && rc.row(ra).mark == RCM_UPDATE && rc.row(rb).mark == RCM_NONE && (rc.row(rb).flags & RCF_OTHER_SOURCE));
        RcOutcome o;
        Bytes before = e.ram.files[cor_path("SD", "one")];
        CHECK(!strcmp(rc_row_act(rc.row(ra), RCK_CORE), "update") && !rc_row_act(rc.row(rb), RCK_CORE)[0] && !strcmp(rc_row_version(rc.row(rb), "0.9.0"), "0.9.0"));
        CHECK(rc.install(rb, &o) == RCR_OTHER_SOURCE && e.ram.files[cor_path("SD", "one")] == before && rc.remove(rb, &o) == RCR_OTHER_SOURCE && e.ram.has(cor_path("SD", "one")));   // S22
        CHECK(rc.install(ra, &o) == RCR_OK && e.ram.files[cor_path("SD", "one")] == A2);                       // the own source updates it
        // S23: a core copied by hand, no record
        TEnv f; core_folder(f, "SD", "one"); f.ram.put(cor_path("SD", "one"), A1);
        RegClient rf(f);
        CHECK(rf.source_add(OTHER) == RCR_OK);
        CHECK(rf.load() == RCR_OK);
        int fa = row_of(rf, "one", 0), fb = row_of(rf, "one", 1);
        CHECK(rf.row(fa).mark == RCM_NOSOURCE && rf.row(fb).mark == RCM_NOSOURCE && !strcmp(rf.entry_of(fa).version, "0.2.0") && !strcmp(rc_row_act(rf.row(fa), RCK_CORE), "bind"));
        CHECK(f.ram.files[cor_path("SD", "one")] == A1);                                                       // it keeps starting: nothing changed by listing
        CHECK(rf.install(fa, &o) == RCR_OK && o.bound && o.replaced && f.ram.files[cor_path("SD", "one")] == A2);   // I binds it (D4)
        CHECK(folder_intact(f, "SD", "one") && f.ram.has(rec_path("SD", "one")) && f.ram.count_suffix(".part") == 0 && f.ram.files[cor_path("SD", "one") + ".old"] == A1);
        std::string rt(f.ram.files[rec_path("SD", "one")].begin(), f.ram.files[rec_path("SD", "one")].end());
        CHECK(rt == std::string("url=") + OFFICIAL + "\nname=trx64-mc/registry\n");
        CHECK(rf.row(row_of(rf, "one", 0)).mark == RCM_INSTALLED && !rc_row_act(rf.row(row_of(rf, "one", 0)), RCK_CORE)[0] && !strcmp(rc_row_version(rf.row(row_of(rf, "one", 0)), "0.1.0"), "0.2.0"));   // a list that is behind
        CHECK((rf.row(row_of(rf, "one", 1)).flags & RCF_OTHER_SOURCE));   // from then on S22 holds
        // removing the registry keeps its cores; they show as no source (T328 D18)
        CHECK(rf.source_remove(0) == RCR_FIXED);
        CHECK(rf.source_remove(1) == RCR_OK && rf.source_count() == 1 && f.ram.has(cor_path("SD", "one")) && rf.count() == 1);
        PASS("S22 S23 PASS: the id of another source is neither offered nor replaced; a core without a record is listed as no source and I binds it, .cor replaced, record written, folder unchanged\n");
    }

    // ======== T328 D19: a core whose registry was removed, or whose id no index lists any more, stays a row without an entry ========
    {
        g_mark = fails;
        reset_web();
        std::vector<Ent> va, vb;
        va.push_back(Ent("one", "One", "core", "stable", "0.1.0", A1));
        vb.push_back(Ent("theirs", "Theirs", "core", "stable", "0.2.0", A2));
        serve(OFFICIAL_INDEX, index_json(va)); serve(OTHER_INDEX, index_json(vb));
        TEnv e; char rec_o[300], rec_b[300];
        snprintf(rec_o, sizeof(rec_o), "url=%s\nname=trx64-mc/registry\n", OFFICIAL);
        snprintf(rec_b, sizeof(rec_b), "url=%s\nname=someone/registry\n", OTHER);
        core_folder(e, "SD", "theirs"); e.ram.put(cor_path("SD", "theirs"), A2); e.ram.put(rec_path("SD", "theirs"), rec_b); e.menu_line(cor_path("SD", "theirs").c_str());
        core_folder(e, "Usb0", "dropped"); e.ram.put(cor_path("Usb0", "dropped"), A1); e.ram.put(rec_path("Usb0", "dropped"), rec_o);   // the official lists it no more
        core_folder(e, "SD", "byhand"); e.ram.put(cor_path("SD", "byhand"), A1);                                                     // no record: not the client's
        RegClient rc(e);
        CHECK(rc.source_add(OTHER) == RCR_OK && rc.load() == RCR_OK);
        CHECK(rc.count() == 3 && rc.row(row_of(rc, "theirs", 1)).mark == RCM_INSTALLED && loose_row(rc, "theirs") < 0 && loose_row(rc, "dropped") >= 0);
        CHECK(rc.source_remove(1) == RCR_OK && rc.source_count() == 1);                                // the registry goes, its core stays
        const int lt = loose_row(rc, "theirs"), ld = loose_row(rc, "dropped");
        CHECK(rc.count() == 3 && lt >= 0 && ld >= 0 && row_of(rc, "one") >= 0 && row_of(rc, "theirs") < 0);
        CHECK(!rc.has_entry(lt) && rc.row(lt).entry == -1 && rc.row(lt).mark == RCM_NOSOURCE && (rc.row(lt).flags & RCF_INSTALLED) && (rc.row(lt).flags & RCF_IN_MENU)
              && !strcmp(rc.row(lt).medium, "SD"));
        CHECK(!strcmp(rc.loose_of(lt).name, "Registry test core") && !strcmp(rc.row(lt).installed, "0.2.0") && !strcmp(rc.loose_of(lt).source, "someone/registry"));   // the .cor's name and version, the record's registry
        CHECK(!strcmp(rc.loose_of(ld).source, "trx64-mc/registry") && !strcmp(rc.row(ld).installed, "0.1.0") && !strcmp(rc.row(ld).medium, "Usb0") && !(rc.row(ld).flags & RCF_IN_MENU));
        CHECK(loose_row(rc, "byhand") < 0 && row_of(rc, "byhand") < 0);                                 // a core without a record that no index lists is not a row
        CHECK(rc.row(0).entry >= 0 && !strcmp(rc.entry_of(0).id, "one"));                               // by name: One, then the two named "Registry test core"
        // install, download and update do nothing on it
        const size_t nweb = web_log.size();
        const Bytes before = e.ram.files[cor_path("SD", "theirs")];
        RcOutcome o;
        RcAllOutcome ao;
        CHECK(rc.install(lt, &o) == RCR_BAD_ROW && rc.download(lt, &o) == RCR_BAD_ROW && rc.install_host(lt, &o) == RCR_BAD_ROW);
        CHECK(rc.update_count() == 0 && rc.update_all(&ao) == RCR_OK && ao.total == 0);
        CHECK(web_log.size() == nweb && e.ram.files[cor_path("SD", "theirs")] == before && e.ram.has(rec_path("SD", "theirs")) && e.cfg.n == 1);
        // DEL removes it as a listed core: the .cor, its record and its menu line; <id>.cfg, roms/, saves/ and configs/ stay
        CHECK(rc.remove(loose_row(rc, "theirs"), &o) == RCR_OK && !strcmp(o.path, cor_path("SD", "theirs").c_str()));
        CHECK(!e.ram.has(cor_path("SD", "theirs")) && !e.ram.has(rec_path("SD", "theirs")) && folder_intact(e, "SD", "theirs") && e.cfg.n == 0);
        CHECK(rc.count() == 2 && loose_row(rc, "theirs") < 0 && e.ram.has(cor_path("Usb0", "dropped")) && e.ram.has(cor_path("SD", "byhand")));
        CHECK(!e.touched_paths.empty() && e.touched_paths.back() == cor_path("SD", "theirs"));
        // a source in the list that was not read cannot say whether it still lists a core: no row for it; a record of a source not in the list still gives one
        reset_web();
        TEnv f;
        core_folder(f, "SD", "dropped"); f.ram.put(cor_path("SD", "dropped"), A1); f.ram.put(rec_path("SD", "dropped"), rec_o);
        core_folder(f, "SD", "theirs"); f.ram.put(cor_path("SD", "theirs"), A2); f.ram.put(rec_path("SD", "theirs"), rec_b);
        RegClient rf(f);
        CHECK(rf.load() == RCR_NO_INDEX && rf.count() == 1 && loose_row(rf, "theirs") == 0 && loose_row(rf, "dropped") < 0);
        PASS("T328 D19 PASS: a removed registry's core and a core its index dropped are rows without an entry, marked no source, with the .cor's name and version and the record's registry; I, D and U do nothing; DEL removes the .cor, its record and its menu line, the folder stays; a core without a record is no row\n");
    }

    // ======== S15: remove keeps the core's own files; negative control = the mutant run_regclient.sh builds ========
    {
        g_mark = fails;
        reset_web();
        std::vector<Ent> v; v.push_back(Ent("one", "One", "core", "stable", "0.1.0", A1)); v.push_back(Ent("two", "Two", "core", "stable", "0.1.0", B1));
        serve(OFFICIAL_INDEX, index_json(v));
        TEnv e; char rec[300]; snprintf(rec, sizeof(rec), "url=%s\nname=trx64-mc/registry\n", OFFICIAL);
        core_folder(e, "SD", "one"); e.ram.put(cor_path("SD", "one"), A1); e.ram.put(rec_path("SD", "one"), rec);
        core_folder(e, "SD", "two"); e.ram.put(cor_path("SD", "two"), B1); e.ram.put(rec_path("SD", "two"), rec);
        e.menu_line(cor_path("SD", "one").c_str()); e.menu_line(cor_path("SD", "two").c_str()); e.cfg.def = 1;
        RegClient rc(e);
        CHECK(rc.load() == RCR_OK);
        RcOutcome o;
        int r = row_of(rc, "one");
        CHECK(rc.remove(r, &o) == RCR_OK);
        CHECK(!e.ram.has(cor_path("SD", "one")) && !e.ram.has(rec_path("SD", "one")));
        CHECK(folder_intact(e, "SD", "one"));                                                      // <id>.cfg, roms/, saves/, configs/ stay
        CHECK(e.cfg.n == 1 && !strcmp(e.cfg.e[0].path, cor_path("SD", "two").c_str()) && e.cfg.def == 0);
        CHECK(e.ram.has(cor_path("SD", "two")) && folder_intact(e, "SD", "two") && e.ram.has(rec_path("SD", "two")));   // the other core is untouched
        CHECK(rc.row(row_of(rc, "one")).mark == RCM_NONE && !(rc.row(row_of(rc, "one")).flags & RCF_INSTALLED));
        CHECK(rc.remove(row_of(rc, "one"), &o) == RCR_NOT_INSTALLED);
        // a download that is installed again finds the folder as it was (saves and ROMs of the earlier install)
        serve_ent(v[0], A1);
        CHECK(rc.install(row_of(rc, "one"), &o) == RCR_OK && folder_intact(e, "SD", "one"));
        // a boot.cfg that cannot be saved stops the remove before any file is deleted
        struct FailEnv : TEnv { int boot_remove(int) { return 1; } } fe;
        core_folder(fe, "SD", "one"); fe.ram.put(cor_path("SD", "one"), A1); fe.ram.put(rec_path("SD", "one"), rec); fe.menu_line(cor_path("SD", "one").c_str());
        RegClient rfe(fe);
        CHECK(rfe.load() == RCR_OK && rfe.remove(row_of(rfe, "one"), &o) == RCR_MENU && fe.ram.has(cor_path("SD", "one")) && fe.ram.has(rec_path("SD", "one")));
        PASS("S15 PASS: remove drops the .cor, its source record and its menu line; <id>.cfg roms/ saves/ configs/ stay\n");
    }

    // ======== S24: a host entry goes to the .txu path ========
    {
        g_mark = fails;
        reset_web();
        std::vector<Ent> v; v.push_back(Ent("host-x", "Host x", "host", "stable", "0.3.5+abc", HOSTBIN));
        serve(OFFICIAL_INDEX, index_json(v)); serve_ent(v[0], HOSTBIN);
        TEnv e; e.menu_line("/SD/cores/a.cor"); e.cfg.def = 0;
        RegClient rc(e);
        CHECK(rc.load() == RCR_OK && rc.count() == 1 && rc.row(0).mark == RCM_HOST);
        RcOutcome o;
        CHECK(rc.install(0, &o) == RCR_BAD_ROW && rc.download(0, &o) == RCR_BAD_ROW && rc.remove(0, &o) == RCR_BAD_ROW);   // a host entry is not a core
        CHECK(rc.install_host(0, &o) == RCR_OK && !strcmp(o.path, "/SD/txu/host-x-0.3.5_abc.txu") && e.ram.files[o.path] == HOSTBIN && e.ram.count_suffix(".part") == 0);
        corrupt_url = 1; e.ram.files.erase(o.path);
        CHECK(rc.install_host(0, &o) == RCR_HASH && e.ram.count_suffix(".txu") == 0 && e.ram.count_suffix(".part") == 0);
        corrupt_url = 0;
        // a core row is not a host update
        std::vector<Ent> v2; v2.push_back(Ent("one", "One", "core", "stable", "0.1.0", A1));
        reset_web(); serve(OFFICIAL_INDEX, index_json(v2));
        CHECK(rc.load() == RCR_OK && rc.install_host(0, &o) == RCR_BAD_ROW);
        PASS("S24 PASS: a host entry is downloaded to <home>/txu/<id>-<version>.txu, SHA-256 checked, its path handed on; a wrong SHA-256 leaves no file\n");
    }

    // ======== S31 (D7): a .cor with hook records installs and updates like any other, no hook runs ========
    {
        g_mark = fails;
        reset_web();
        std::vector<Ent> v; v.push_back(Ent("hk", "Hooked", "core", "stable", "0.3.0", HK)); v.push_back(Ent("plain", "Plain", "core", "stable", "0.1.0", A1));
        serve(OFFICIAL_INDEX, index_json(v)); serve_ent(v[0], HK); serve_ent(v[1], A1);
        TEnv e; e.menu_line("/SD/cores/q.cor"); e.cfg.def = 0;
        RegClient rc(e);
        CHECK(rc.load() == RCR_OK);
        RcOutcome o, o2;
        CHECK(rc.install(row_of(rc, "hk"), &o) == RCR_OK && o.hooks == 2 && o.added);
        CHECK(e.ram.files[cor_path("SD", "hk")] == HK && e.ram.has(rec_path("SD", "hk")) && e.cfg.n == 2 && e.logged("hook") && e.logged("none run"));
        CHECK(rc.install(row_of(rc, "plain"), &o2) == RCR_OK && o2.hooks == 0 && o2.added && e.cfg.n == 3);          // the same writes as for a core without hooks
        CHECK(e.ram.has(rec_path("SD", "plain")) && !e.logged("plain carries"));
        CHECK(rc.row(row_of(rc, "hk")).mark == RCM_INSTALLED && !strcmp(rc.row(row_of(rc, "hk")).installed, "0.3.0"));
        PASS("S31 PASS: a .cor with two hook records installs, its source record and menu line are written as for any core; the log says the hooks were not run\n");
    }

    // ======== S21: the source list ========
    {
        g_mark = fails;
        TEnv e;
        RegClient rc(e);
        CHECK(rc.source_count() == 1 && rc.source(0).official && !strcmp(rc.source(0).name, "trx64-mc/registry"));   // exactly one shipped source, first, the default
        CHECK(rc.source_remove(0) == RCR_FIXED && rc.source_count() == 1);                                         // not removable
        {                                                                   // T360: the file of the added registries is there and cannot be read: it is not written over; readable again, all of it is there
            const std::string had = e.srctext;
            e.srctext = "https://github.com/kept/one\nhttps://github.com/kept/two\n";
            e.src_bad = true;
            RegClient *bp = new RegClient(e), &bad = *bp;                  // from the heap: the frame of main() is large
            CHECK(bad.source_count() == 1 && bad.source_add("https://github.com/new/one") == RCR_SAVE && e.srctext.find("kept/two") != std::string::npos);
            e.src_bad = false;
            CHECK(bad.source_add("https://github.com/new/one") == RCR_OK && bad.source_count() == 4 && e.srctext.find("kept/two") != std::string::npos && e.srctext.find("new/one") != std::string::npos);
            delete bp;
            e.srctext = had;
        }
        CHECK(rc.source_add("github.com/alice/regs") == RCR_OK && !strcmp(rc.source(1).url, "https://github.com/alice/regs") && !strcmp(rc.source(1).name, "alice/regs"));
        CHECK(rc.source_add("https://github.com/bob/regs.git") == RCR_OK && rc.source_add("https://github.com/bob/regs") == RCR_DUPLICATE);
        CHECK(rc.source_add("https://github.com/trx64-mc/registry/") == RCR_DUPLICATE && rc.source_add("HTTPS://GITHUB.COM/ALICE/REGS") == RCR_DUPLICATE);
        CHECK(rc.source_add("http://gitlab.com/a/b") == RCR_BAD_URL && rc.source_add("https://github.com/a") == RCR_BAD_URL && rc.source_add("https://github.com/a/b/releases") == RCR_BAD_URL
              && rc.source_add("") == RCR_BAD_URL && rc.source_add("https://github.com/a b/c") == RCR_BAD_URL && rc.source_add("https://example.com/a/b") == RCR_BAD_URL);
        CHECK(rc.source_count() == 3);
        RegClient again(e);                                                                                          // stored: the next start sees them, the official one still first
        CHECK(again.source_count() == 3 && again.source(0).official && !strcmp(again.source(2).name, "bob/regs") && !again.source(1).official);
        e.src_store_ok = false;
        CHECK(rc.source_add("https://github.com/c/d") == RCR_SAVE && rc.source_count() == 3);                         // not stored: not added
        CHECK(rc.source_remove(1) == RCR_SAVE && rc.source_count() == 3);
        e.src_store_ok = true;
        CHECK(rc.source_remove(1) == RCR_OK && rc.source_count() == 2 && !strcmp(rc.source(1).name, "bob/regs") && rc.source_remove(5) == RCR_BAD_ROW);
        RegClient third(e);
        CHECK(third.source_count() == 2);
        for (int i = 0; i < RC_SOURCES; i++) { char u[64]; snprintf(u, sizeof(u), "https://github.com/n%d/r", i); rc.source_add(u); }
        CHECK(rc.source_count() == RC_SOURCES && rc.source_add("https://github.com/z/z") == RCR_FULL);
        // a source that does not answer does not take the others down
        reset_web();
        TEnv f; RegClient rf(f);
        rf.source_add("https://github.com/gone/regs");
        std::vector<Ent> v; v.push_back(Ent("one", "One", "core", "stable", "0.1.0", A1));
        serve(OFFICIAL_INDEX, index_json(v));
        CHECK(rf.load() == RCR_OK && rf.source(0).ok && !rf.source(1).ok && rf.source(1).why[0] && rf.count() == 1 && rf.entry_of(0).src == 0);
        // review 2 L3: a source whose index does not parse keeps its reason in the kept file (after a restart it is "not read" with the reason, not with an empty one)
        {
            reset_web();
            serve(OFFICIAL_INDEX, index_json(v));
            serve("https://github.com/gone/regs/releases/download/index/index-t50.json", index_json(v, "t50", 2));   // parses as JSON, is of format 2
            CHECK(rf.load() == RCR_OK && !rf.source(1).ok && strstr(rf.source(1).why, "format 2"));
            RegClient rk(f);
            CHECK(rk.index_kept() && !rk.source(1).ok && strstr(rk.source(1).why, "format 2"));
        }
        PASS("S21 PASS: one shipped source, first, not removable; add by URL (variants, duplicates, bad addresses); remove one added; stored across starts; a dead source leaves the others\n");
    }

    // ======== S25: the gate; nothing is written ========
    {
        g_mark = fails;
        reset_web();
        std::vector<Ent> v; v.push_back(Ent("one", "One", "core", "stable", "0.1.0", A1));
        serve(OFFICIAL_INDEX, index_json(v)); serve_ent(v[0], A1);
        TEnv e; RegClient rc(e); rc.set_home("SD");
        CHECK(rc.load() == RCR_OK);
        gate_ok = false; memset(&gate_state, 0, sizeof(gate_state)); gate_state.network = true; gate_state.tls = true; gate_state.random = true;
        snprintf(gate_state.why, sizeof(gate_state.why), "No valid time: check the network and try again.");
        HttpsGate g;
        CHECK(!rc.gate(&g) && g.network && !g.clock && g.tls && g.random);
        size_t n = web_log.size();
        std::string fsnap; size_t nf = e.ram.files.size();
        RcOutcome o;
        CHECK(rc.install(0, &o) == RCR_GATE && !strcmp(o.why, gate_state.why) && web_log.size() == n && e.ram.files.size() == nf && e.cfg.n == 0);
        CHECK(rc.load() == RCR_GATE && web_log.size() == n && rc.count() == 1);                                      // the list stays as it was
        PASS("S25 PASS: a failed gate names itself, nothing is fetched or written\n");
    }

    // ======== S32, S33: update all, and the progress of a download (D8) ========
    {
        g_mark = fails;
        reset_web();
        std::vector<Ent> v;
        v.push_back(Ent("good", "Good", "core", "stable", "0.2.0", A2));
        v.push_back(Ent("bad", "Bad", "core", "stable", "0.2.0", A2));
        v.push_back(Ent("same", "Same", "core", "stable", "0.1.0", A1));
        v.push_back(Ent("hst", "Host", "host", "stable", "9.9.9", HOSTBIN));
        serve(OFFICIAL_INDEX, index_json(v));
        for (size_t i = 0; i < v.size(); i++) serve_ent(v[i], v[i].kind == "host" ? HOSTBIN : v[i].id == "same" ? A1 : A2);
        TEnv e; char rec[300]; snprintf(rec, sizeof(rec), "url=%s\nname=trx64-mc/registry\n", OFFICIAL);
        const char *ids[3] = { "good", "bad", "same" };
        for (int i = 0; i < 3; i++) { core_folder(e, "SD", ids[i]); e.ram.put(cor_path("SD", ids[i]), A1); e.ram.put(rec_path("SD", ids[i]), rec); }
        RegClient rc(e);
        CHECK(rc.load() == RCR_OK && rc.update_count() == 2);                      // the host row is not counted
        corrupt_url = 1; corrupt_only = "/bad/";
        static int ks[4], ns[4], nk; nk = 0;
        rc.set_all_progress([](void *, int k, int n, int) -> int { if (nk < 4) { ks[nk] = k; ns[nk] = n; nk++; } return 0; }, 0);
        RcAllOutcome o;
        CHECK(rc.update_all(&o) == RCR_OK);
        corrupt_url = 0; corrupt_only.clear();
        CHECK(o.total == 2 && o.updated == 1 && o.failed == 1 && !o.cancelled && o.nfail == 1);
        CHECK(!strcmp(o.fail[0].id, "bad") && o.fail[0].result == RCR_HASH);
        CHECK(nk == 2 && ks[0] == 1 && ks[1] == 2 && ns[0] == 2 && ns[1] == 2);    // "core k of n"
        CHECK(e.ram.files[cor_path("SD", "good")] == A2 && e.ram.files[cor_path("SD", "bad")] == A1 && e.ram.files[cor_path("SD", "same")] == A1);
        CHECK(e.ram.count_suffix(".part") == 0 && e.ram.count_suffix(".old") == 1 && e.ram.files[cor_path("SD", "good") + ".old"] == A1);
        CHECK(rc.row(row_of(rc, "good")).mark == RCM_INSTALLED && rc.row(row_of(rc, "bad")).mark == RCM_UPDATE && rc.update_count() == 1);   // refreshed at the end
        bool hostfetched = false;
        for (size_t i = 0; i < web_log.size(); i++) if (web_log[i] == v[3].url) hostfetched = true;
        CHECK(!hostfetched && !e.ram.has("/SD/txu/hst-9.9.9.txu"));
        // a cancel stops the run: the second core is never started
        corrupt_url = 0;
        e.ram.put(cor_path("SD", "good"), A1); reread(rc);
        static int cancel_k; cancel_k = 0;
        rc.set_all_progress([](void *, int k, int, int) -> int { cancel_k = k; return k == 2; }, 0);
        CHECK(rc.update_count() == 2 && rc.update_all(&o) == RCR_OK && o.cancelled && o.updated == 1 && o.failed == 0 && cancel_k == 2);
        rc.set_all_progress(0, 0);
        PASS("S32 PASS: of three installed cores, two with a newer version, the good one is updated, the one with a changed byte is named with RCR_HASH and keeps its old .cor, the third and the host row are untouched; core k of n is reported; a cancel stops the run\n");

        // S33: the bytes rise to the entry's size; a cancel at the half leaves no .part and the old .cor
        g_mark = fails;
        TEnv f; core_folder(f, "SD", "good"); f.ram.put(cor_path("SD", "good"), A1); f.ram.put(rec_path("SD", "good"), rec);
        reset_web(); std::vector<Ent> w; w.push_back(Ent("good", "Good", "core", "stable", "0.2.0", A2));
        serve(OFFICIAL_INDEX, index_json(w)); serve_ent(w[0], A2);
        RegClient rg(f);
        CHECK(rg.load() == RCR_OK);
        static std::vector<uint32_t> seen; static uint32_t tot; seen.clear(); tot = 0;
        rg.set_progress([](void *, uint32_t d, uint32_t t) -> int { seen.push_back(d); tot = t; return 0; }, 0);
        RcOutcome oc;
        CHECK(rg.install(row_of(rg, "good"), &oc) == RCR_OK);
        bool rising = seen.size() > 2 && tot == (uint32_t)A2.size() && seen.back() == tot;
        for (size_t i = 1; i < seen.size(); i++) if (seen[i] <= seen[i - 1]) rising = false;
        CHECK(rising);
        f.ram.put(cor_path("SD", "good"), A1); reread(rg);
        static uint32_t half; half = (uint32_t)A2.size() / 2; static uint32_t last; last = 0;
        rg.set_progress([](void *, uint32_t d, uint32_t) -> int { last = d; return d >= half; }, 0);
        CHECK(rg.install(row_of(rg, "good"), &oc) == RCR_DOWNLOAD && !strcmp(oc.why, "cancelled"));
        CHECK(last >= half && last < A2.size() && f.ram.count_suffix(".part") == 0 && f.ram.files[cor_path("SD", "good") + ".old"] == A1 && f.ram.files[cor_path("SD", "good")] == A1);
        rg.set_progress(0, 0);
        PASS("S33 PASS: the callback sees the bytes rise to the entry's size; a cancel at the half leaves no .part and the old .cor\n");
    }

    // ======== T358 D12, D14: the cores folder of either layout; a new core goes into the first folder the env names, an installed one is found and replaced where it lies ========
    {
        struct LEnv : TEnv {
            std::vector<std::string> dirs_v;                         // what the settings block answers for the medium: the first is where a new .cor goes
            int cores_dirs(const char *medium, char out[2][RC_CDIR_MAX])
            {
                int n = 0;
                for (size_t i = 0; i < dirs_v.size() && n < 2; i++) snprintf(out[n++], RC_CDIR_MAX, "/%s%s", medium, dirs_v[i].c_str());
                return n;
            }
        };
        g_mark = fails;
        char rec[300]; snprintf(rec, sizeof(rec), "url=%s\nname=trx64-mc/registry\n", OFFICIAL);
        std::vector<Ent> v; v.push_back(Ent("one", "One", "core", "stable", "0.2.0", A2));
        {   // a fresh install on a medium that holds the new layout only
            LEnv e; e.mediav.clear(); e.mediav.push_back("SD"); e.dirs_v.push_back("/MultiCore/cores");
            reset_web(); serve(OFFICIAL_INDEX, index_json(v)); serve_ent(v[0], A2);
            e.ram.dirs.insert("/SD"); e.ram.dirs.insert("/SD/MultiCore");
            RegClient rc(e);
            RcOutcome o;
            rc.set_home("SD");
            RcResult lr = rc.load(), ir = lr == RCR_OK ? rc.install(row_of(rc, "one"), &o) : lr;
            CHECK(lr == RCR_OK && ir == RCR_OK);
            CHECK(e.ram.files["/SD/MultiCore/cores/one.cor"] == A2 && !e.ram.files.count("/SD/cores/one.cor") && e.ram.files.count("/SD/MultiCore/cores/one/one.source"));
            CHECK(rc.row(row_of(rc, "one")).flags & RCF_INSTALLED);
        }
        part2_volume_case();
        {   // the .cor lies in the second folder (both layouts on the medium): an update replaces it there, and no copy appears in the first
            LEnv e; e.mediav.clear(); e.mediav.push_back("SD"); e.dirs_v.push_back("/cores"); e.dirs_v.push_back("/MultiCore/cores");
            reset_web(); serve(OFFICIAL_INDEX, index_json(v)); serve_ent(v[0], A2);
            e.ram.dirs.insert("/SD/cores"); e.ram.dirs.insert("/SD/MultiCore/cores"); e.ram.dirs.insert("/SD/MultiCore/cores/one");
            e.ram.put("/SD/MultiCore/cores/one.cor", A1); e.ram.put("/SD/MultiCore/cores/one/one.source", rec);
            RegClient rc(e);
            RcOutcome o;
            CHECK(rc.load() == RCR_OK && (rc.row(row_of(rc, "one")).flags & RCF_INSTALLED) && rc.row(row_of(rc, "one")).mark == RCM_UPDATE);
            CHECK(rc.install(row_of(rc, "one"), &o) == RCR_OK && e.ram.files["/SD/MultiCore/cores/one.cor"] == A2 && !e.ram.files.count("/SD/cores/one.cor"));
            CHECK(rc.remove(row_of(rc, "one"), &o) == RCR_OK && !e.ram.files.count("/SD/MultiCore/cores/one.cor"));
        }
        printf("T358 D12 %s: a new core goes into the first folder of the block, an installed one is found, updated and removed in either layout\n", fails == g_mark ? "PASS" : "FAIL");
    }

    // ======== review fixes A4 to A8: what lands on the medium, a failed restore, cut host downloads, hidden installed cores, the row U names ========
    {
        g_mark = fails;
        char rec[300]; snprintf(rec, sizeof(rec), "url=%s\nname=trx64-mc/registry\n", OFFICIAL);
        std::vector<Ent> v; v.push_back(Ent("one", "One", "core", "stable", "0.2.0", A2));
        TEnv e; reset_web(); serve(OFFICIAL_INDEX, index_json(v)); serve_ent(v[0], A2);
        core_folder(e, "SD", "one"); e.ram.put(cor_path("SD", "one"), A1); e.ram.put(rec_path("SD", "one"), rec);
        RegClient rc(e);
        CHECK(rc.load() == RCR_OK && rc.row(row_of(rc, "one")).mark == RCM_UPDATE);
        RcOutcome o;
        // RCR_WRITE names the file: a medium that takes no bytes; a .cor that cannot be deleted
        e.ram.write_fails = true;
        CHECK(rc.install(row_of(rc, "one"), &o) == RCR_WRITE && !strcmp(o.why, "/SD/cores/one.cor.part could not be written") && e.ram.files[cor_path("SD", "one")] == A1);
        e.ram.write_fails = false;
        // fix check B2-a: the boot check holds the flash drive: the download says why it was not saved, not that the .part could not be created
        e.ram.busy = "the flash drive is busy (the boot check of the flash drive)";
        CHECK(rc.install(row_of(rc, "one"), &o) == RCR_WRITE && !strcmp(o.why, "Not saved: the flash drive is busy (the boot check of the flash drive)") && e.ram.files[cor_path("SD", "one")] == A1);
        e.ram.busy = 0;
        // A4: neither the new file nor the old one can take the name: the checked download stays as the .part, the old file as the .old (control rc_part_dropped)
        e.ram.rename_refused.insert(cor_path("SD", "one"));
        CHECK(rc.install(row_of(rc, "one"), &o) == RCR_WRITE && !strcmp(o.why, "/SD/cores/one.cor could not be written; F5 sorts it out when it opens"));
        CHECK(!e.ram.has(cor_path("SD", "one")) && e.ram.files[cor_path("SD", "one") + ".part"] == A2 && e.ram.files[cor_path("SD", "one") + ".old"] == A1);
        e.ram.rename_refused.clear();
        CHECK(rc.load() == RCR_OK && e.ram.files[cor_path("SD", "one")] == A1 && e.ram.count_suffix(".part") == 0 && e.ram.count_suffix(".old") == 0);   // the old file first
        e.ram.files.erase(cor_path("SD", "one")); e.ram.put(cor_path("SD", "one") + ".part", A2);                                     // the old file lost as well
        CHECK(rc.load() == RCR_OK && e.ram.files[cor_path("SD", "one")] == A2 && e.ram.count_suffix(".part") == 0 && e.logged("the checked download takes the name"));
        e.ram.files.erase(cor_path("SD", "one")); e.ram.put(cor_path("SD", "one") + ".part", A1);                                     // a .part that is not the entry's file
        CHECK(rc.load() == RCR_OK && !e.ram.has(cor_path("SD", "one")) && e.ram.count_suffix(".part") == 0);
        e.ram.put(cor_path("SD", "one"), A1); reread(rc);
        e.ram.remove_refused.insert(cor_path("SD", "one"));
        CHECK(rc.remove(row_of(rc, "one"), &o) == RCR_WRITE && !strcmp(o.why, "/SD/cores/one.cor could not be deleted"));
        e.ram.remove_refused.clear();
        // A5: a cut host download in <medium>/txu goes at the next load; a whole .txu stays
        e.ram.dirs.insert("/SD/txu"); e.ram.dirs.insert("/Usb0/txu");
        e.ram.put("/SD/txu/host-x-0.3.5.txu.part", "half"); e.ram.put("/Usb0/txu/host-y-0.3.4.TXU.PART", "half"); e.ram.put("/SD/txu/host-x-0.3.4.txu", HOSTBIN);
        CHECK(rc.load() == RCR_OK && e.ram.count_suffix(".txu.part") == 0 && e.ram.count_suffix(".TXU.PART") == 0 && e.ram.has("/SD/txu/host-x-0.3.4.txu") && e.logged("a cut host download"));
        // A6: an installed core whose entry is hidden is a row without an entry (DEL reaches it); a test entry's installed core is its entry's row, with the option and without
        std::vector<Ent> w; w.push_back(Ent("hid", "Hid", "core", "hidden", "0.2.0", A2)); w.push_back(Ent("tst", "Tst", "core", "test", "0.2.0", A2));
        TEnv f; reset_web(); serve(OFFICIAL_INDEX, index_json(w));
        core_folder(f, "SD", "hid"); f.ram.put(cor_path("SD", "hid"), A1); f.ram.put(rec_path("SD", "hid"), rec);
        core_folder(f, "SD", "tst"); f.ram.put(cor_path("SD", "tst"), A1); f.ram.put(rec_path("SD", "tst"), rec);
        RegClient rf(f);
        CHECK(rf.load() == RCR_OK && rf.count() == 2 && loose_row(rf, "hid") >= 0 && loose_row(rf, "tst") < 0 && row_of(rf, "tst") >= 0);   // T391 D6: an installed test core keeps its row
        CHECK(rf.remove(loose_row(rf, "hid"), &o) == RCR_OK && !f.ram.has(cor_path("SD", "hid")) && folder_intact(f, "SD", "hid"));
        CHECK(rf.set_show_test(true) == RCR_OK && row_of(rf, "tst") >= 0 && loose_row(rf, "tst") < 0 && rf.row(row_of(rf, "tst")).mark == RCM_UPDATE);
        // A7: U names the row it updates: two sources list "one"; the core is from the second, whose entry sorts after the first's
        std::vector<Ent> va, vb;
        va.push_back(Ent("one", "Aaa first", "core", "stable", "0.3.0", A2));
        vb.push_back(Ent("one", "Zzz mine", "core", "stable", "0.2.0", A2));
        vb[0].url = "https://github.com/o/r/releases/download/one/mine.bin";
        TEnv g; reset_web(); serve(OFFICIAL_INDEX, index_json(va)); serve(OTHER_INDEX, index_json(vb)); web[vb[0].url] = A2;
        char recb[300]; snprintf(recb, sizeof(recb), "url=%s\nname=someone/registry\n", OTHER);
        core_folder(g, "SD", "one"); g.ram.put(cor_path("SD", "one"), A1); g.ram.put(rec_path("SD", "one"), recb);
        RegClient rg(g);
        CHECK(rg.source_add(OTHER) == RCR_OK && rg.load() == RCR_OK && rg.update_count() == 1);
        static int seen_row; seen_row = -1;
        rg.set_all_progress([](void *, int, int, int row) -> int { seen_row = row; return 0; }, 0);
        const int mine = row_of(rg, "one", 1);
        RcAllOutcome ao;
        CHECK(mine > row_of(rg, "one", 0) && rg.update_all(&ao) == RCR_OK && ao.updated == 1 && seen_row == mine && g.ram.files[cor_path("SD", "one")] == A2);
        rg.set_all_progress(0, 0);
        PASS("review A4-A7 PASS: RCR_WRITE names the file; a failed restore keeps the .part "
             "and the .old, the next load brings the old file back, or names the .part when it is the entry's file; cut .txu.part files go; hidden and test entries "
             "leave an installed core a row; U names the row of its own source\n");
    }

    // ======== D9 (review, test gap): app_main and the table of the real apps/registry/src/regapp.cc, every entry called once ========
    {
        g_mark = fails;
        char reply[160];
        g_fake_host.abi = REGAPP_ABI ^ 1;                                          // a host built with other boundary headers
        CHECK(run_app_main(reply, sizeof(reply)) == 1 && !g_attached && libc_calls == 0 && strstr(reply, "stamp"));
        g_fake_host.abi = REGAPP_ABI; g_fake_host_size = 4;                         // a table too small to hold the stamp
        CHECK(run_app_main(reply, sizeof(reply)) == 1 && !g_attached && libc_calls == 0 && strstr(reply, "missing"));
        g_fake_host_size = sizeof(RegHost);
        CHECK(run_app_main(reply, sizeof(reply)) == 0 && g_attached && libc_calls == 1 && !reply[0]);
        const RegApp *t = g_attached;
        CHECK(t && t->size == sizeof(RegApp) && t->major == REGAPP_MAJOR && t->client_size == sizeof(RegClient) && t->abi == REGAPP_ABI);
        reset_web();
        std::vector<Ent> v;
        v.push_back(Ent("hst", "Host", "host", "stable", "9.9.9", HOSTBIN));
        v.push_back(Ent("one", "One", "core", "stable", "0.1.0", A1));
        v.push_back(Ent("two", "Two", "core", "stable", "0.2.0", A2));
        serve(OFFICIAL_INDEX, index_json(v)); serve_ent(v[0], HOSTBIN); serve_ent(v[1], A1); serve_ent(v[2], A2);
        TEnv e;
        RegClient *c = t ? t->open(&e) : 0;
        CHECK(c && c->source_count() == 1 && c->count() == 0);
        if (c) {
            RcOutcome o;
            RcAllOutcome ao;
            HttpsGate g;
            char med[RC_MEDIUM_MAX], url[RC_URL_MAX], name[RC_URL_MAX];
            CHECK(t->source_add(c, "github.com/alice/regs") == RCR_OK && c->source_count() == 2 && !strcmp(c->source(1).name, "alice/regs"));
            CHECK(t->source_remove(c, 1) == RCR_OK && c->source_count() == 1);
            CHECK(t->set_show_test(c, true) == RCR_OK && e.test_on);
            gate_ok = false; gate_state.network = true;
            CHECK(!t->gate(c, &g) && g.network && !g.clock);
            gate_ok = true; memset(&gate_state, 0, sizeof(gate_state));
            CHECK(t->load(c) == RCR_OK && c->count() == 3 && web_log.size() == 1);
            CHECK(t->home(c, med, sizeof(med)) == RCR_HOME_ASK);
            t->set_home(c, "Usb0");
            CHECK(t->home(c, med, sizeof(med)) == RCR_OK && !strcmp(med, "Usb0"));
            CHECK(t->download(c, row_of(*c, "one"), &o) == RCR_OK && e.ram.files[cor_path("Usb0", "one")] == A1 && e.cfg.n == 0 && !o.added);   // D: no menu line
            CHECK(t->install(c, row_of(*c, "two"), &o) == RCR_OK && o.added && e.cfg.n == 1);                                                     // I: a menu line
            e.ram.put(cor_path("Usb0", "two"), A1);                                   // an older .cor under two's name: refresh() sees an update
            CHECK(c->row(row_of(*c, "two")).mark == RCM_INSTALLED);
            t->refresh(c);
            while (c->pending()) t->link_step(c);
            CHECK(c->row(row_of(*c, "two")).mark == RCM_UPDATE && t->update_count(c) == 1);
            CHECK(t->update_all(c, &ao) == RCR_OK && ao.total == 1 && ao.updated == 1 && e.ram.files[cor_path("Usb0", "two")] == A2);
            CHECK(t->remove(c, row_of(*c, "one"), &o) == RCR_OK && !e.ram.has(cor_path("Usb0", "one")) && e.ram.has(cor_path("Usb0", "two")));
            CHECK(t->install_host(c, row_of(*c, "hst"), &o) == RCR_OK && !strcmp(o.path, "/Usb0/txu/hst-9.9.9.txu") && e.ram.files[o.path] == HOSTBIN);
            CHECK(!strcmp(t->result_str(RCR_HASH), rc_result_str(RCR_HASH)) && strcmp(t->result_str(RCR_HASH), rc_result_str(RCR_WRITE)));
            CHECK(t->home_medium(&e.cfg, med, sizeof(med)) && !strcmp(med, "Usb0"));
            CHECK(t->source_url("github.com/bob/regs.git", url, sizeof(url), name, sizeof(name)) && !strcmp(url, "https://github.com/bob/regs") && !strcmp(name, "bob/regs"));
            CHECK(t->index_kept(c) && t->index_read(c, &g) == RCR_OK && t->index_take(c) == RCR_OK && c->count() == 3);   // D10
            t->close(c);
        }
        PASS("regapp PASS: app_main refuses a host of another stamp or a short table and hands this build's table over (size, major 1, client size, stamp); open, every "
             "entry once (source add and remove, show test, gate, load, home and set_home, D, I, refresh, update count, update all, DEL, host update, result text, "
             "home medium, source URL, D10's kept index, read and take), close\n");
    }

    // ======== T239.4.2 D13: a download that breaks off is resumed from the .part with a range, at most 3 tries after the first ========
    {
        g_mark = fails;
        std::vector<Ent> v; v.push_back(Ent("one", "One", "core", "stable", "0.2.0", A2));
        const std::string part = cor_path("SD", "one") + ".part";
        static TEnv *pe; static std::string ppath; static const Bytes *pwant; static bool prefix_ok, rising; static uint32_t plast;
        static RcWatch *pw; static int cancel_in_try; static uint32_t cancel_after_bytes; static bool connect_ok; static int connect_seen;
        ppath = part; pwant = &A2;
        // every progress call: the .part holds the file's first `done` bytes (the bytes are appended where they belong); the count only rises within a try
        int (*prog)(void *, uint32_t, uint32_t) = [](void *, uint32_t done, uint32_t total) -> int {
            if (pw && pw->step == RCS_CONNECT) {                                      // a try connects: the bar stands at the byte it asks from
                if (pw->attempt < 2) return done || total;                            // the first try: no bytes yet, as before D13
                connect_seen++;
                if (!(pw->attempts == RC_TRIES && done == pw->from && total == pwant->size() && done == plast)) connect_ok = false;
                if (cancel_in_try && pw->attempt == cancel_in_try && !cancel_after_bytes) return 1;   // <- while the resume connects
                return 0;
            }
            const Bytes &b = pe->ram.files[ppath];
            if (b.size() != done || total != pwant->size() || memcmp(&b[0], &(*pwant)[0], done)) prefix_ok = false;
            if (done < plast) rising = false;
            plast = done;
            if (pw && cancel_in_try && pw->attempt == cancel_in_try && cancel_after_bytes && done >= cancel_after_bytes) return 1;   // <- in the bytes of the resume
            return 0;
        };
        struct Run {
            TEnv e; RegClient rc; RcOutcome o; RcWatch w;
            Run() : rc(e) { memset(&o, 0, sizeof(o)); memset(&w, 0, sizeof(w)); }
        };
        auto begin = [&](Run &r, int (*cb)(void *, uint32_t, uint32_t)) {
            reset_web(); serve(OFFICIAL_INDEX, index_json(v)); serve_ent(v[0], A2);
            r.rc.set_home("SD");
            CHECK(r.rc.load() == RCR_OK);
            web_log.clear(); web_from.clear();
            pe = &r.e; prefix_ok = true; rising = true; plast = 0; pw = 0; cancel_in_try = 0; cancel_after_bytes = 0; connect_ok = true; connect_seen = 0;
            r.rc.set_progress(cb, 0);
        };
        auto all_github = [&]() { for (size_t i = 0; i < web_log.size(); i++) if (web_log[i] != v[0].url) return false; return !web_log.empty(); };
        // 1. a break at a byte count, the resume answered 206: appended, the whole file right; three breaks and the fourth try whole: the limit
        {
            Run r; begin(r, prog);
            cuts.push_back(3001);
            CHECK(r.rc.install(0, &r.o) == RCR_OK && r.e.ram.files[cor_path("SD", "one")] == A2 && !r.e.ram.has(part) && r.e.cfg.n == 1);
            CHECK(web_from.size() == 2 && web_from[0] == 0 && web_from[1] == 3001 && all_github() && prefix_ok && rising);
            CHECK(r.e.logged("registry: one: try 1 of 4 ended with 3001 of ") && r.e.logged("registry: one: try 2 of 4 asks from byte 3001 of "));
        }
        {
            Run r; begin(r, prog);
            r.rc.set_watch(&r.w); pw = &r.w;
            cuts.push_back(3001); cuts.push_back(5500); cuts.push_back(9000);
            CHECK(r.rc.install(0, &r.o) == RCR_OK && r.e.ram.files[cor_path("SD", "one")] == A2 && !r.e.ram.has(part));
            CHECK(web_from.size() == 4 && web_from[1] == 3001 && web_from[2] == 5500 && web_from[3] == 9000 && all_github() && prefix_ok && rising);
            CHECK(connect_ok && connect_seen == 3 && r.w.attempt == 4 && r.w.attempts == RC_TRIES && r.w.from == 9000);   // each resume: try k of 4, the bar at its byte
        }
        const bool c1 = fails == g_mark;
        PASS("D13 PASS (break, 206): a body cut after 3001 bytes is resumed with bytes=3001- from github.com again, the 206 appended to the .part (every progress step: "
             "the .part is the file's first bytes, the count only rises), the file whole and named; three breaks (3001, 5500, 9000) and the fourth try whole: installed, "
             "each resume shows try k of 4 with the bar at its byte while it connects\n");
        // 2. the server ignores the range (200): the .part starts anew with the whole file
        g_mark = fails;
        {
            Run r; begin(r, 0);
            range_mode = RANGE_IGNORED; cuts.push_back(3001);
            CHECK(r.rc.install(0, &r.o) == RCR_OK && r.e.ram.files[cor_path("SD", "one")] == A2 && !r.e.ram.has(part));
            CHECK(web_from.size() == 2 && web_from[1] == 3001 && r.e.logged("registry: one: the answer to byte 3001 began at byte 0: the .part starts anew"));
        }
        PASS("D13 PASS (200): the asset host answers the range with the whole file (200): the .part is emptied and takes it from byte 0, the file whole and named\n");
        // 3. a 206 that begins at another byte: nothing of it is taken, the .part is emptied, the next try asks for the whole file; on the last try it is the error
        g_mark = fails;
        {
            Run r; begin(r, 0);
            range_mode = RANGE_WRONG; cuts.push_back(3001);
            CHECK(r.rc.install(0, &r.o) == RCR_OK && r.e.ram.files[cor_path("SD", "one")] == A2 && !r.e.ram.has(part));
            CHECK(web_from.size() == 3 && web_from[1] == 3001 && web_from[2] == 0 && r.e.logged("registry: one: the answer to byte 3001 began at byte 1500: the .part starts anew"));
        }
        {
            Run r; begin(r, 0);
            range_mode = RANGE_WRONG; cuts.push_back(3001); cuts.push_back(-1); cuts.push_back(2000);
            CHECK(r.rc.install(0, &r.o) == RCR_DOWNLOAD && !strcmp(r.o.why, "the answer to the resume did not begin at byte 2000") && !r.e.ram.has(part)
                  && !r.e.ram.has(cor_path("SD", "one")) && r.e.cfg.n == 0);
            CHECK(web_from.size() == 4 && web_from[1] == 3001 && web_from[2] == 0 && web_from[3] == 2000);
        }
        PASS("D13 PASS (wrong Content-Range start): a 206 from byte 1500 to bytes=3001- is not appended; the .part is emptied and the next try (bytes from 0) gets the "
             "whole file; the same on the fourth try: \"the answer to the resume did not begin at byte 2000\", no .part, nothing installed\n");
        // 4. four breaks: the error, no .part, the old .cor as it was; no fifth request
        g_mark = fails;
        {
            Run r; begin(r, 0);
            r.e.ram.dirs.insert("/SD/cores"); r.e.ram.put(cor_path("SD", "one"), A1);
            reread(r.rc);
            cuts.push_back(1000); cuts.push_back(2000); cuts.push_back(3000); cuts.push_back(4000);
            CHECK(r.rc.install(row_of(r.rc, "one"), &r.o) == RCR_DOWNLOAD && !strcmp(r.o.why, "connection lost") && !r.e.ram.has(part)
                  && r.e.ram.files[cor_path("SD", "one")] == A1 && r.e.ram.count_suffix(".old") == 0);
            CHECK(web_from.size() == 4 && web_from[0] == 0 && web_from[1] == 1000 && web_from[2] == 2000 && web_from[3] == 3000 && all_github());
            CHECK(r.e.logged("registry: one: try 3 of 4 ended with 3000 of ") && !r.e.logged("try 4 of 4 ended"));
        }
        // a first try that fails before its body (no answer) is not resumed, as before
        {
            Run r; begin(r, 0);
            web.erase(v[0].url); web_status[v[0].url] = 503;
            CHECK(r.rc.install(0, &r.o) == RCR_DOWNLOAD && !strcmp(r.o.why, "HTTP 503") && web_from.size() == 1 && !r.e.ram.has(part));
        }
        PASS("D13 PASS (4 breaks): bytes=0, 1000-, 2000-, 3000- each broke off: \"connection lost\", no .part, the old .cor as it was, no fifth request; a first try "
             "that gets no body (HTTP 503) is not resumed\n");
        // 5. <- during a resume: in its bytes, and while it connects; nothing goes on after it
        g_mark = fails;
        {
            Run r; begin(r, prog);
            r.rc.set_watch(&r.w); pw = &r.w;
            cuts.push_back(3001); cancel_in_try = 2; cancel_after_bytes = 5000;
            CHECK(r.rc.install(0, &r.o) == RCR_DOWNLOAD && !strcmp(r.o.why, "cancelled") && !r.e.ram.has(part) && !r.e.ram.has(cor_path("SD", "one")));
            CHECK(web_from.size() == 2 && plast >= 5000 && plast < 7000);
        }
        {
            Run r; begin(r, prog);
            r.rc.set_watch(&r.w); pw = &r.w;
            cuts.push_back(3001); cancel_in_try = 2;
            CHECK(r.rc.install(0, &r.o) == RCR_DOWNLOAD && !strcmp(r.o.why, "cancelled") && !r.e.ram.has(part) && r.e.cfg.n == 0);
            CHECK(web_from.size() == 2 && connect_seen == 1 && connect_ok && plast == 3001);
        }
        PASS("D13 PASS (<-): <- in the bytes of try 2 and <- while try 2 connects (the bar at byte 3001) each stop it: \"cancelled\", no .part, nothing installed, "
             "no further request\n");
        // 6. the SHA-256 is of the whole file: a byte changed before the break (in the first piece) fails the check after the resume; no try is left after that
        g_mark = fails;
        {
            Run r; begin(r, 0);
            flip_first = 100; cuts.push_back(3001);
            CHECK(r.rc.install(0, &r.o) == RCR_HASH && !r.e.ram.has(part) && !r.e.ram.has(cor_path("SD", "one")) && web_from.size() == 2);
        }
        PASS("D13 PASS (the hash): a byte changed at 100, before the break at 3001, and the resume right: RCR_HASH over the whole file, the .part deleted, no third request\n");
        (void)c1;
    }

    // ======== T239.4.2 D10: the kept index (RC_KEEP_FILE) - kept, shown after a restart, refused and read anew, read behind the list, <- ========
    {
        g_mark = fails;
        reset_web();
        std::vector<Ent> v;
        v.push_back(Ent("one", "One", "core", "stable", "0.1.0", A1));
        v.push_back(Ent("two", "Two", "core", "stable", "0.2.0", A2));
        serve(OFFICIAL_INDEX, index_json(v));
        TEnv e;
        g_utc = 1797600000;
        {
            RegClient a(e);
            CHECK(!a.index_kept() && a.count() == 0 && a.read_time() == 0);               // the first start: nothing kept
            CHECK(a.load() == RCR_OK && a.count() == 2 && a.read_time() == g_utc && e.ram.has(RC_KEEP_FILE));
        }
        const Bytes kept = e.ram.files[RC_KEEP_FILE];
        // a restart: a new client on the same flash drive, no network at all; the list is there at once, with the second it was read
        reset_web(); gate_ok = false;
        RegClient b(e);
        CHECK(b.index_kept() && b.count() == 2 && web_log.empty() && b.read_time() == 1797600000u);
        CHECK(row_of(b, "one") >= 0 && !strcmp(b.entry_of(row_of(b, "two")).version, "0.2.0") && b.source(0).ok);
        const bool shown = fails == g_mark;
        // read behind the list: the index has a newer two; until index_take the rows are the kept ones and no file is written
        gate_ok = true;
        v[1] = Ent("two", "Two", "core", "stable", "0.3.0", A2);
        serve(OFFICIAL_INDEX, index_json(v));
        g_utc = 1797600000 + 3600;
        RcWatch w; memset(&w, 0, sizeof(w));
        b.set_watch(&w);
        std::map<std::string, Bytes> before = e.ram.files;
        HttpsGate g;
        CHECK(b.index_read(&g) == RCR_OK && web_log.size() == 1);
        CHECK(e.ram.files == before && !strcmp(b.entry_of(row_of(b, "two")).version, "0.2.0") && b.read_time() == 1797600000u);   // nothing shown or written yet
        CHECK(w.step == RCS_INDEX && w.nsrc == 1 && w.src == 0 && !strcmp(w.name, "trx64-mc/registry") && w.done == (uint32_t)index_json(v).size()
              && w.total == w.done && !strcmp(w.host, "github.com") && (w.seq & 1) == 0 && w.seq > 0);
        CHECK(b.index_take() == RCR_OK && !strcmp(b.entry_of(row_of(b, "two")).version, "0.3.0") && b.read_time() == 1797600000u + 3600);
        CHECK(e.ram.files[RC_KEEP_FILE] != kept);                                       // the new list is kept
        const bool behind = fails == g_mark && shown;
        // R: the next read on the same client reads anew (the host's R and the first F5 of a start call index_read)
        web_log.clear();
        CHECK(b.index_read(&g) == RCR_OK && b.index_take() == RCR_OK && web_log.size() == 1);
        // <- while the index comes: the read stops, the list and the kept file stay as they were
        const Bytes kept2 = e.ram.files[RC_KEEP_FILE];
        v[1] = Ent("two", "Two", "core", "stable", "0.4.0", A2);
        serve(OFFICIAL_INDEX, index_json(v));
        press_back = &w; press_at = 0; w.cancel = false;                              // as the body begins
        CHECK(b.index_read(&g) == RCR_DOWNLOAD && w.cancel);
        press_back = 0; w.cancel = false;
        CHECK(b.index_take() == RCR_DOWNLOAD && !strcmp(b.index_why(), "cancelled") && !strcmp(b.entry_of(row_of(b, "two")).version, "0.3.0") && b.count() == 2);
        CHECK(e.ram.files[RC_KEEP_FILE] == kept2);
        // no network, or no index: the list stays, the read says why
        gate_ok = false; gate_state.network = false;
        CHECK(b.index_read(&g) == RCR_GATE && b.index_take() == RCR_GATE && b.count() == 2 && e.ram.files[RC_KEEP_FILE] == kept2);
        gate_ok = true; memset(&gate_state, 0, sizeof(gate_state));
        reset_web();
        CHECK(b.index_read(&g) == RCR_NO_INDEX && b.index_take() == RCR_NO_INDEX && b.count() == 2 && strstr(b.index_why(), "trx64-mc/registry: HTTP 404"));
        CHECK(e.ram.files[RC_KEEP_FILE] == kept2 && b.source(0).ok);
        b.set_watch(0);
        const bool back = fails == g_mark && behind;
        // refused, each read anew: one byte changed (a version in the index: it would still parse), the format before T407, another FPGA part, another list of
        // registries; another host version takes it (T407 D5, S7)
        Bytes flip = kept2;
        std::string fs(flip.begin(), flip.end());
        size_t at = fs.find("\"0.3.0\"");
        CHECK(at != std::string::npos);
        flip[at + 5] = '9';                                                            // "0.3.9"
        e.ram.files[RC_KEEP_FILE] = flip;
        { RegClient c(e); CHECK(!c.index_kept() && c.count() == 0 && c.read_time() == 0); }
        CHECK(e.logged((std::string(RC_KEEP_FILE) + " is not taken (it does not decode)").c_str()));
        Bytes other = kept2;
        other[7] = '1';                                                               // TRXRIDX1
        { sha256_t c; sha256_init(&c); sha256_update(&c, &other[0], (uint32_t)other.size() - 32); sha256_final(&c, &other[other.size() - 32]); }
        e.ram.files[RC_KEEP_FILE] = other;
        { RegClient c(e); CHECK(!c.index_kept() && c.count() == 0); }
        e.ram.files[RC_KEEP_FILE] = kept2;
        e.hostv = "0.3.5";
        { RegClient c(e); CHECK(c.index_kept() && c.count() == 2); }
        e.hostv = "0.3.4"; e.type = 3;
        { RegClient c(e); CHECK(!c.index_kept()); }
        CHECK(e.logged("(it is of another FPGA part)"));
        e.type = 2;
        e.srctext = std::string(OTHER) + "\n";
        { RegClient c(e); CHECK(c.source_count() == 2 && !c.index_kept()); }
        CHECK(e.logged("(the list of registries changed)"));
        e.srctext.clear();
        { RegClient c(e); CHECK(c.index_kept() && c.count() == 2); }                // the file itself was good
        // a refused file is written over by the next read
        e.ram.files[RC_KEEP_FILE] = flip;
        serve(OFFICIAL_INDEX, index_json(v));
        { RegClient c(e); CHECK(!c.index_kept() && c.load() == RCR_OK); }
        { RegClient c(e); CHECK(c.index_kept() && !strcmp(c.entry_of(row_of(c, "two")).version, "0.4.0")); }
        PASS((std::string("D10 PASS: the list is kept in ") + RC_KEEP_FILE + " with the second it was read; after a restart a new client shows it at once with that time, without the network; "
             "a read behind it changes no row and writes no file until index_take, the watch names the step, the source and the bytes; R reads again; <- in the index, "
             "no network and no index keep the list and the kept file; a changed byte, another app build, host, FPGA part or list of registries is refused (logged) and "
             "the next read writes the file over\n").c_str());
        (void)back;
    }

    // ======== T239.4.2 D11: the kept TLS sessions (RC_SESSIONS_FILE) - written after a read and a download, taken by the next client, refused, flash only ========
    {
        g_mark = fails;
        reset_web();
        g_sess.clear(); g_sess_changed = false; g_sess_takes = 0;
        std::vector<Ent> v;
        v.push_back(Ent("hst", "Host", "host", "stable", "9.9.9", HOSTBIN));
        v.push_back(Ent("one", "One", "core", "stable", "0.1.0", A1));
        v.push_back(Ent("two", "Two", "core", "stable", "0.2.0", A2));
        serve(OFFICIAL_INDEX, index_json(v)); serve_ent(v[0], HOSTBIN); serve_ent(v[1], A1); serve_ent(v[2], A2);
        TEnv e;
        {
            RegClient a(e);
            CHECK(!a.index_kept() && g_sess_takes == 1 && !e.ram.has(RC_SESSIONS_FILE));   // nothing kept yet: the client starts with none
            CHECK(a.load() == RCR_OK && e.ram.has(RC_SESSIONS_FILE) && e.ram.files[RC_SESSIONS_FILE] == g_sess && !g_sess_changed);
            CHECK(g_sess_takes == 1);                                                   // once per client
        }
        const Bytes after_read = e.ram.files[RC_SESSIONS_FILE];
        g_sess.clear();                                                                  // a restart: the app's memory is new
        {
            RegClient b(e);
            CHECK(b.index_kept() && g_sess_takes == 2 && g_sess == after_read);       // the next client takes the file
            RcOutcome o; RcAllOutcome ao;
            b.set_home("Usb0");
            CHECK(b.download(row_of(b, "one"), &o) == RCR_OK && e.ram.files[RC_SESSIONS_FILE] == g_sess && g_sess != after_read);   // a download keeps its session
            CHECK(b.install(row_of(b, "two"), &o) == RCR_OK && b.install_host(row_of(b, "hst"), &o) == RCR_OK);
            e.ram.put(cor_path("Usb0", "two"), A1); reread(b);
            CHECK(b.update_all(&ao) == RCR_OK && ao.updated == 1 && e.ram.files[RC_SESSIONS_FILE] == g_sess);
        }
        // a file that does not decode: ignored (logged), the next read writes it anew
        e.ram.put(RC_SESSIONS_FILE, "garbage that is no image");
        g_sess.clear();
        {
            RegClient c(e);
            CHECK(c.index_kept() && e.logged((std::string(RC_SESSIONS_FILE) + " does not decode").c_str()));
            HttpsGate g;
            CHECK(c.index_read(&g) == RCR_OK && c.index_take() == RCR_OK && e.ram.files[RC_SESSIONS_FILE].size() > 12
                  && !memcmp(&e.ram.files[RC_SESSIONS_FILE][0], "TRXTLSS1", 8));
        }
        // a failed gate fetches nothing and writes no session; no session left: the file goes
        Bytes held = e.ram.files[RC_SESSIONS_FILE];
        {
            RegClient c(e);
            gate_ok = false;
            HttpsGate g;
            CHECK(c.index_read(&g) == RCR_GATE && c.index_take() == RCR_GATE && e.ram.files[RC_SESSIONS_FILE] == held);
            gate_ok = true;
            g_sess.clear(); g_sess_changed = true;                                       // every session ran out of time
            reset_web();
            CHECK(c.index_read(&g) == RCR_NO_INDEX);
            g_sess.clear(); g_sess_changed = true;
            CHECK(c.index_take() == RCR_NO_INDEX && !e.ram.has(RC_SESSIONS_FILE));
        }
        // flash only: neither file is on the SD card or a USB stick, whatever ran
        bool flash_only = !strncmp(RC_SESSIONS_FILE, "/Flash/", 7) && !strncmp(RC_KEEP_FILE, "/Flash/", 7);
        for (std::map<std::string, Bytes>::iterator i = e.ram.files.begin(); i != e.ram.files.end(); ++i)
            if ((i->first.find("tls.sessions") != std::string::npos || i->first.find("registry.idx") != std::string::npos) && i->first.compare(0, 7, "/Flash/"))
                flash_only = false;
        CHECK(flash_only);
        bool quiet = true;                                                              // the log never holds the image's bytes
        for (size_t i = 0; i < e.logs.size(); i++) if (e.logs[i].find("TRXTLSS1") != std::string::npos) quiet = false;
        CHECK(quiet);
        PASS((std::string("D11 PASS: the sessions go to ") + RC_SESSIONS_FILE + " after a read, a download, I, a host update and once after U; the next client takes the file once; a file "
             "that does not decode is ignored (logged) and written over; a failed gate writes nothing; no session left: the file goes; neither file is on SD or USB while no pointer says so; "
             "the log holds no image\n").c_str());
    }


    test_f1_settings_place();

    // ======== T347 S10: F5 with 40 entries adds the 41st line, and a removal takes the right one ========
    {
        g_mark = fails;
        reset_web();
        std::vector<Ent> v; v.push_back(Ent("one", "One", "core", "stable", "0.1.0", A1)); v.push_back(Ent("two", "Two", "core", "stable", "0.1.0", B1));
        serve(OFFICIAL_INDEX, index_json(v)); serve_ent(v[0], A1); serve_ent(v[1], B1);
        static TEnv e;
        char hh[65] = "00";
        for (int i = 0; i < 40; i++) { char p[40]; snprintf(p, sizeof(p), "/SD/cores/e%d.cor", i); bootcfg_add(&e.cfg, "e", p, hh, 1, 1, 1); }
        e.cfg.def = 0;
        RegClient rc(e);
        RcOutcome o;
        CHECK(rc.load() == RCR_OK && e.cfg.n == 40);
        CHECK(rc.install(row_of(rc, "one"), &o) == RCR_OK && o.added && e.cfg.n == 41 && !strcmp(e.cfg.e[40].path, cor_path("SD", "one").c_str()));
        CHECK(rc.install(row_of(rc, "two"), &o) == RCR_OK && e.cfg.n == 42 && !strcmp(e.cfg.e[41].path, cor_path("SD", "two").c_str()));
        CHECK(rc.remove(row_of(rc, "one"), &o) == RCR_OK && e.cfg.n == 41 && !strcmp(e.cfg.e[39].path, "/SD/cores/e39.cor") && !strcmp(e.cfg.e[40].path, cor_path("SD", "two").c_str()));
        bool none = true;
        for (int i = 0; i < e.cfg.n; i++) none = none && strcmp(e.cfg.e[i].path, cor_path("SD", "one").c_str());
        CHECK(none && !e.ram.has(cor_path("SD", "one")) && e.ram.has(cor_path("SD", "two")));
        PASS("T347 S10 PASS: 40 menu lines, I adds the 41st and the 42nd, DEL of the first takes its line and no other\n");
    }

    // ======== T347 S11 - S13 (D9): a core that came by ZIP, package or FTP is compared with the index's entry and linked ========
    {
        g_mark = fails;
        reset_web();
        Bytes BIG = slurp(fix + "/big.cor");
        Bytes BIGX = BIG; BIGX[BIGX.size() / 2] ^= 0x55;                              // the same size, version and name, other bytes
        CHECK(BIG.size() > 4 * RC_LINK_SLICE && BIGX.size() == BIG.size());
        std::vector<Ent> v;
        v.push_back(Ent("big", "Big", "core", "stable", "0.1.0", BIG));
        v.push_back(Ent("other", "Other", "core", "stable", "0.1.0", BIG));
        v.push_back(Ent("older", "Older", "core", "stable", "0.2.0", A2));             // the index names 0.2.0, the card has 0.1.0
        serve(OFFICIAL_INDEX, index_json(v));
        auto steps = [](RegClient &c, int *linked) { int n = 0; *linked = 0; for (int r = c.link_step(); r != RCLK_IDLE && n < 100000; r = c.link_step()) { n++; if (r == RCLK_LINKED) (*linked)++; } return n; };
        char want[300];
        snprintf(want, sizeof(want), "url=%s\nname=trx64-mc/registry\n", OFFICIAL);
        // S11: size, version and SHA-256 are the index's: the record is written and the row says installed
        {
            TEnv e;
            e.ram.dirs.insert("/SD/cores");
            e.ram.put(cor_path("SD", "big"), BIG);
            RegClient rc(e);
            CHECK(rc.load() == RCR_OK && rc.row(row_of(rc, "big")).mark == RCM_NOSOURCE && !e.ram.has(rec_path("SD", "big")));
            int linked, n = steps(rc, &linked);
            CHECK(n >= 5 && linked == 1 && e.ram.has(rec_path("SD", "big")));                                  // several slices, then the record
            CHECK(std::string(e.ram.files[rec_path("SD", "big")].begin(), e.ram.files[rec_path("SD", "big")].end()) == want);
            CHECK(rc.row(row_of(rc, "big")).mark == RCM_INSTALLED && !strcmp(rc.row(row_of(rc, "big")).origin, "trx64-mc/registry") && e.logged("source record written"));
            CHECK(e.ram.files[cor_path("SD", "big")] == BIG && rc.link_step() == RCLK_IDLE);                  // the file is as it was; nothing more to do
            PASS("T347 S11 PASS: a core without a record with the size, version and SHA-256 of the index entry: the record is written as install writes it, the row is installed\n");
        }
        // S12: the same version and size, other bytes: no record, and the file is read once, not at every F5
        {
            g_mark = fails;
            TEnv e;
            e.ram.dirs.insert("/SD/cores");
            e.ram.put(cor_path("SD", "big"), BIGX);
            e.ram.put(cor_path("SD", "older"), HK);                                                            // a size the entry has no file of (T512: size first): not read at all
            int linked;
            {
                RegClient rc(e);
                CHECK(rc.load() == RCR_OK);
                steps(rc, &linked);
                CHECK(linked == 0 && !e.ram.has(rec_path("SD", "big")) && rc.row(row_of(rc, "big")).mark == RCM_NOSOURCE);
            }
            const int first = e.ram.reads[cor_path("SD", "big")];
            CHECK(first >= 4 * RC_LINK_SLICE / 4096 && e.ram.reads[cor_path("SD", "older")] == 0);
            {
                RegClient rc(e);                                                                               // the next F5
                CHECK(rc.load() == RCR_OK);
                steps(rc, &linked);
                CHECK(linked == 0 && e.ram.reads[cor_path("SD", "big")] == first && rc.row(row_of(rc, "big")).mark == RCM_NOSOURCE);
            }
            e.mt[cor_path("SD", "big")] = 555;                                                                 // the person replaced the file (another date): it is compared again
            {
                RegClient rc(e);
                CHECK(rc.load() == RCR_OK);
                steps(rc, &linked);
                CHECK(e.ram.reads[cor_path("SD", "big")] == 2 * first);
            }
            PASS("T347 S12 PASS: same version and size, other bytes: no record; the file is read once (reads counted), not again by the next F5, again when its date changes; a file of another size is not read\n");
        }
        // S13: the person leaves, installs, or the rows are made again while a file is compared; the file changes under it: nothing is lost, no wrong record
        {
            g_mark = fails;
            TEnv e;
            e.ram.dirs.insert("/SD/cores");
            e.ram.put(cor_path("SD", "big"), BIG);
            serve_ent(v[1], BIG);
            int linked;
            {                                                                                                  // leaves: the client goes in the middle
                RegClient rc(e);
                CHECK(rc.load() == RCR_OK && rc.link_step() == RCLK_WORK && rc.link_step() == RCLK_WORK);
            }
            CHECK(!e.ram.has(rec_path("SD", "big")) && e.ram.files[cor_path("SD", "big")] == BIG);
            RegClient rc(e);
            CHECK(rc.load() == RCR_OK);
            CHECK(rc.link_step() == RCLK_WORK && rc.link_step() == RCLK_WORK);
            RcOutcome o;                                                                                       // installs another core in the middle
            serve_ent(v[0], BIG);
            rc.set_home("SD");
            CHECK(rc.install(row_of(rc, "other"), &o) == RCR_OK && e.ram.files[cor_path("SD", "other")] == BIG && !e.ram.has(rec_path("SD", "big")));
            CHECK(rc.link_step() != RCLK_IDLE && !e.ram.has(rec_path("SD", "big")));                           // it begins again from the first byte
            rc.refresh();                                                                                      // the media changed in the middle
            CHECK(!e.ram.has(rec_path("SD", "big")));
            steps(rc, &linked);
            CHECK(linked == 1 && e.ram.has(rec_path("SD", "big")) && std::string(e.ram.files[rec_path("SD", "big")].begin(), e.ram.files[rec_path("SD", "big")].end()) == want);
            CHECK(!e.ram.has(rec_path("SD", "older")) && e.ram.has(rec_path("SD", "other")) && rc.row(row_of(rc, "big")).mark == RCM_INSTALLED);
            // the file changes (a new date) after its bytes were read: no record for it; the next pass compares it again
            TEnv f;
            f.ram.dirs.insert("/SD/cores");
            f.ram.put(cor_path("SD", "big"), BIG);
            RegClient rf(f);
            CHECK(rf.load() == RCR_OK && rf.link_step() == RCLK_WORK);
            f.mt[cor_path("SD", "big")] = 777;
            for (int k = 0; k < 100 && f.seen.empty(); k++) rf.link_step();                                    // the comparison in flight ends: the file is not the one that was read
            CHECK(f.seen.size() == 1 && !f.ram.has(rec_path("SD", "big")));
            steps(rf, &linked);
            CHECK(linked == 1 && f.ram.has(rec_path("SD", "big")));
            // a record that is there is never overwritten: a core of another registry (a source this list does not hold) stays as it is
            TEnv g;
            g.ram.dirs.insert("/SD/cores"); g.ram.dirs.insert("/SD/cores/big");
            g.ram.put(cor_path("SD", "big"), BIG);
            g.ram.put(rec_path("SD", "big"), "url=https://github.com/gone/registry\nname=gone/registry\n");
            RegClient rg(g);
            CHECK(rg.load() == RCR_OK);
            steps(rg, &linked);
            CHECK(linked == 0 && g.ram.reads[cor_path("SD", "big")] == 0 && std::string(g.ram.files[rec_path("SD", "big")].begin(), g.ram.files[rec_path("SD", "big")].end()).find("gone/registry") != std::string::npos);
            PASS("T347 S13 PASS: leaving, an install and a refresh in the middle end the comparison and write nothing; a file whose date changed under it gets no record and is compared again; a record that is there stays\n");
        }
    }

    t512();
    t374();
    t379();
    t407();
    t407_review();
    t412();

    printf("test_regclient: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
