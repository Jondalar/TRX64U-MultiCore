// T192.2-S3 / S4: the MultiCore update as a job (host_core_flow.cc: hc_update_job / hc_update_run). The flow is run by two drivers against a rig with no screen:
//   - blocking: hc_update_run, the old call, with the keys pushed by the flow's own hook points;
//   - stepped: hc_update_job, `step(input)` by hand, the keys given as the step's input when the page on top asks for them.
// Both record the page data (every distinct page: title, frame, each line with its tone, the message, the bar, the hint), the notes and the flash's erase and program
// counts; the record of every case equals the golden file (tests/hostapp/golden/hostjobs_update.txt, captured from the flow before it was cut into steps), field by field.
// S4: a job that asks does nothing until it is answered: stepped 1000 times with no input it has written nothing.
//   test_hostjobs <dir of mktxutest.py> <golden file> [--write-golden]
#include "host_core_flow.h"
#include "host_core_job.h"
#include "txu.h"
#include "guard.h"
#include "flash.h"
#include "flashfw.h"
#include "cor.h"
#include "keyboard.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include <map>
#include <functional>
#include <signal.h>
#include <unistd.h>
#include "fw_part.h"
bool hostapi_key_local() { return true; }                     // the bench's keys are the board's own

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
typedef std::vector<uint8_t> Bytes;

static std::string dir;
static Bytes load(const std::string &name)
{
    Bytes b;
    FILE *f = fopen((dir + "/" + name).c_str(), "rb");
    if (!f) { printf("FAIL cannot read %s\n", name.c_str()); fails++; return b; }
    fseek(f, 0, SEEK_END);
    b.resize(ftell(f));
    fseek(f, 0, SEEK_SET);
    if (fread(b.data(), 1, b.size(), f) != b.size()) fails++;
    fclose(f);
    return b;
}

struct MemSrc : CorSource {
    Bytes b;
    explicit MemSrc(const Bytes &x) : b(x) { }
    uint32_t size() { return (uint32_t)b.size(); }
    bool read(uint32_t off, void *buf, uint32_t len)
    {
        if ((uint64_t)off + len > b.size()) return false;
        memcpy(buf, &b[off], len);
        return true;
    }
};

// a flash with the real semantics (erase to 0xFF, program only clears bits) that counts every erase and program per region; it can fail a program once
class FakeFlash : public Flash {
public:
    Bytes mem;
    int er_bit, er_app, er_rest, pr_bit, pr_app, pr_rest;
    std::string type;
    int fail_program_at, fail_count;              // from the n-th program on, fail_count programs fail (a page has three tries), then the flash heals
    int programs;
    FakeFlash() : mem(16 << 20, 0xFF), type("Winbond W25Q128"), fail_program_at(0), fail_count(3), programs(0) { clear_counts(); }
    void clear_counts() { er_bit = er_app = er_rest = pr_bit = pr_app = pr_rest = 0; programs = 0; }
    const char *get_type_string(void) { return type.c_str(); }
    int get_page_size(void) { return 256; }
    int get_sector_size(int) { return 4096; }
    int page_to_sector(int page) { return page / 16; }
    bool need_erase(void) { return true; }
    bool erase_sector(int s)
    {
        uint32_t a = (uint32_t)s * 4096;
        if (a < FW_BIT_SLOT) er_bit++; else if (a < FW_APP_ADDR + FW_APP_SLOT) er_app++; else er_rest++;
        memset(&mem[a], 0xFF, 4096);
        return true;
    }
    bool read_page(int p, void *b) { memcpy(b, &mem[(size_t)p * 256], 256); return true; }
    bool write_page(int p, const void *b)
    {
        programs++;
        if (fail_program_at && programs >= fail_program_at && programs < fail_program_at + fail_count) {
            return false;
        }
        uint32_t a = (uint32_t)p * 256;
        if (a < FW_BIT_SLOT) pr_bit++; else if (a < FW_APP_ADDR + FW_APP_SLOT) pr_app++; else pr_rest++;
        const uint8_t *s = (const uint8_t *)b;
        for (int i = 0; i < 256; i++) mem[(size_t)p * 256 + i] &= s[i];
        return true;
    }
    void fill(uint32_t addr, const Bytes &v) { memcpy(&mem[addr], v.data(), v.size()); }
    int writes() const { return er_bit + er_app + er_rest + pr_bit + pr_app + pr_rest; }
};

static uint8_t bit_stage[FWR_BIT_SLOT_FULL_MAX + 8192], app_stage[FWR_APP_SLOT_MAX + 8192];
static uint32_t KEY;
static Bytes want_bit, want_app;

// ---- the rig: an environment with no screen -------------------------------------------------------------------------------------------------------------
typedef std::function<int(const HcPage &page, int &state)> Responder;     // the key the person presses when this page appears, -1 none (`state`: the person's memory in this run)
struct Rig {
    FakeFlash *flash;
    std::string file;
    std::vector<std::string> log;
    std::vector<int> keys;
    uint32_t now;
    HcPage top;
    bool have_top;
    Responder respond;
    bool blocking;                                 // the blocking driver: the key goes into the environment's key queue; else it is the next step's input
    int pending;                                   // the stepped driver: the key for the next step
    int rstate;                                    // the responder's memory
    int idles;
};

static const char *tone_name(int t)
{
    static const char *const n[] = { "-", "ink", "muted", "ok", "warn", "bad", "host" };
    return t >= 0 && t < 7 ? n[t] : "?";
}

static std::string page_text(const HcPage &p)
{
    char b[4096];
    int n = snprintf(b, sizeof(b), "page|%s|%s|", p.title, tone_name(p.border));
    for (int i = 0; i < HC_PAGE_LINES; i++) {
        if (p.line[i][0] || p.lcol[i]) {
            n += snprintf(b + n, sizeof(b) - n, "l%d=%s:%s|", i, tone_name(p.lcol[i]), p.line[i]);
        }
    }
    snprintf(b + n, sizeof(b) - n, "msg=%s:%s|bar=%d|pct=%s|hint=%s", tone_name(p.mcol), p.msg, p.bar, p.pct, p.hint);
    return b;
}

static int g_wide_pages;      // UX review 0.3.5: pages of the update result whose every line was measured against a 480p screen (56 characters)
static void r_draw(void *c, const HcPage &p, bool)
{
    Rig *r = (Rig *)c;
    if (!strcmp(p.title, "Update written")) {
        g_wide_pages++;
        for (int i = 0; i < HC_PAGE_LINES; i++) {
            CHECK(strlen(p.line[i]) <= 56);
        }
        CHECK(!p.hint[0] || p.hint_foot);                  // the hint is in the footer only
    }
    r->top = p;
    r->have_top = true;
    std::string t = page_text(p);
    if (r->log.empty() || r->log.back() != t) {
        r->log.push_back(t);
    }
    if (strstr(p.hint, "Y starts the write")) r->now += 1200;                 // the person reads the last question: the host takes no key in its first second
    int k = r->respond ? r->respond(p, r->rstate) : -1;                       // the person looks at the page and presses the key it asks for
    if (k >= 0) {
        if (r->blocking) r->keys.push_back(k);
        else r->pending = k;
    }
}
static int r_getch_nowait(void *c)
{
    Rig *r = (Rig *)c;
    if (r->keys.empty()) return -1;
    int k = r->keys.front();
    r->keys.erase(r->keys.begin());
    return k;
}
static int r_getch(void *c) { return r_getch_nowait(c); }
static void r_idle(void *c) { ((Rig *)c)->idles++; }
static void r_sleep(void *c, int ms) { ((Rig *)c)->now += ms; }
static void r_hook(void *, int, uint64_t, uint64_t) { }
static void r_note(void *c, const char *text, int tone)
{
    char b[300];
    snprintf(b, sizeof(b), "note|%s|%s", tone_name(tone), text);
    ((Rig *)c)->log.push_back(b);
}
static void r_refused(void *c, const char *l0)
{
    char b[300];
    snprintf(b, sizeof(b), "refused|%s", l0);
    ((Rig *)c)->log.push_back(b);
}
static void r_write_failed(void *c, const char *why)
{
    char b[300];
    snprintf(b, sizeof(b), "write_failed|%s", why);
    ((Rig *)c)->log.push_back(b);
}
static void r_log(void *c, const char *line)
{
    // the console lines carry the times of the run: only what a person can read in them is kept (the first word)
    char b[300];
    snprintf(b, sizeof(b), "log|%.40s", line);
    ((Rig *)c)->log.push_back(b);
}
static uint32_t r_now(void *c) { return ((Rig *)c)->now; }
static Flash *r_flash(void *c) { return ((Rig *)c)->flash; }
static uint8_t *r_bit(void *) { return bit_stage; }
static uint8_t *r_app(void *) { return app_stage; }
static CorSource *r_open(void *c, const char *path)
{
    Rig *r = (Rig *)c;
    (void)path;
    if (r->file == "no_such_file.txu") return 0;                    // the file cannot be opened
    Bytes b = load(r->file);
    if (b.empty()) return 0;
    return new MemSrc(b);
}
static int r_list(void *, const char *, HostDirEntry *, int, bool) { return 0; }
static bool r_power_cycle(void *, const char **why)
{
    *why = "no control module";
    return false;
}
static int g_updated;                                              // T299 D15: env.updated calls (not in the record: the golden file stays as it was captured)
static bool r_updated(void *) { g_updated++; return true; }

static HcFlowEnv make_env(Rig *r)
{
    HcFlowEnv e;
    memset(&e, 0, sizeof(e));
    e.draw = r_draw;
    e.getch_nowait = r_getch_nowait;
    e.getch = r_getch;
    e.idle = r_idle;
    e.sleep_ms = r_sleep;
    e.hook = r_hook;
    e.note = r_note;
    e.refused = r_refused;
    e.write_failed = r_write_failed;
    e.log = r_log;
    e.now = r_now;
    e.flash = r_flash;
    e.bit_buf = r_bit;
    e.app_buf = r_app;
    e.open = r_open;
    e.list = r_list;
    e.power_cycle = r_power_cycle;
    e.ctx = r;
    e.updated = r_updated;
    return e;
}

// ---- the cases ---------------------------------------------------------------------------------------------------------------------------------------------
struct Case {
    const char *name;
    const char *file;
    std::function<void(FakeFlash &)> setup;
    Responder respond;
};

// "the page on top asks": the key the person would press for it
static int answer(const HcPage &p, bool retry_once, int &retries)
{
    std::string h = p.hint;
    if (h.find("Y continues") != std::string::npos) return 'y';
    if (h.find("Y starts the write") != std::string::npos) return 'y';                       // the last question takes no key in its first second
    if (h.find("any key restarts now") != std::string::npos) return 'x';
    if (h.find("RETURN writes again") != std::string::npos) {
        if (retry_once && retries++ == 0) return KEY_RETURN;
        return KEY_ESCAPE;
    }
    if (h.find("any key returns") != std::string::npos) return 'x';
    return -1;
}

static std::vector<Case> cases()
{
    std::vector<Case> v;
    auto both_flash = [](FakeFlash &f) { f.fill(FW_BIT_ADDR, want_bit); f.fill(FW_APP_ADDR, want_app); };
    auto resp = [](const HcPage &top, int &st) { return answer(top, false, st); };
    auto resp_retry = [](const HcPage &top, int &st) { return answer(top, true, st); };
    auto resp_no = [](const HcPage &top, int &) {                           // 'n' to the first question
        std::string h = top.hint;
        return h.find("Y continues") != std::string::npos ? (int)'n' : -1;
    };
    auto resp_no2 = [](const HcPage &top, int &) {                          // 'y' to the first, 'n' to the last question
        std::string h = top.hint;
        if (h.find("Y continues") != std::string::npos) return (int)'y';
        if (h.find("Y starts the write") != std::string::npos) return (int)'n';
        return -1;
    };
    v.push_back({ "good_both", "both.txu", [](FakeFlash &) { }, resp });
    v.push_back({ "app_only_host_equal", "both.txu", [](FakeFlash &f) { f.fill(FW_BIT_ADDR, want_bit); }, resp });
    v.push_back({ "nothing_to_write", "both.txu", both_flash, resp });
    v.push_back({ "new_host_key", "newkey.txu", [](FakeFlash &) { }, resp });
    v.push_back({ "cancel_first_question", "both.txu", [](FakeFlash &) { }, resp_no });
    v.push_back({ "cancel_last_question", "both.txu", [](FakeFlash &) { }, resp_no2 });
    v.push_back({ "corrupt_crc", "crc.txu", [](FakeFlash &) { }, resp });
    v.push_back({ "not_a_txu", "not_txu.cfw", [](FakeFlash &) { }, resp });
    v.push_back({ "wrong_chip_in_package", "idcode100t.txu", [](FakeFlash &) { }, resp });
    v.push_back({ "wrong_flash_chip", "both.txu", [](FakeFlash &f) { f.type = "Winbond W25Q80"; }, resp });
    v.push_back({ "payload_corrupt_app", "payload_app.txu", [](FakeFlash &) { }, resp });
    v.push_back({ "iface_mismatch", "iface_bad.txu", [](FakeFlash &) { }, resp });
    v.push_back({ "unreadable_file", "no_such_file.txu", [](FakeFlash &) { }, resp });
    v.push_back({ "write_fails_then_retry", "both.txu", [](FakeFlash &f) { f.fail_program_at = 40; }, resp_retry });
    v.push_back({ "write_fails_and_leave", "both.txu", [](FakeFlash &f) { f.fail_program_at = 40; }, resp });
    return v;
}

static std::string record(Rig &r, bool ok)
{
    std::string s;
    for (auto &l : r.log) s += l + "\n";
    char b[200];
    snprintf(b, sizeof(b), "flash|erase bit=%d app=%d rest=%d|program bit=%d app=%d rest=%d\nresult|%s\n", r.flash->er_bit, r.flash->er_app, r.flash->er_rest,
             r.flash->pr_bit, r.flash->pr_app, r.flash->pr_rest, ok ? "ok" : "not ok");
    return s + b;
}

static void start_rig(Rig &r, FakeFlash &f, const Case &c)
{
    r.flash = &f;
    r.file = c.file;
    r.log.clear();
    r.keys.clear();
    r.now = 1000;
    r.have_top = false;
    r.respond = c.respond;
    r.blocking = true;
    r.pending = -1;
    r.rstate = 0;
    r.idles = 0;
    c.setup(f);
    f.clear_counts();
}

static std::string run_blocking(const Case &c)
{
    FakeFlash f;
    Rig r;
    start_rig(r, f, c);
    r.blocking = true;
    HcFlowEnv e = make_env(&r);
    bool ok = hc_update_run(e, "/USB0/update.txu");
    return std::string("case ") + c.name + "\n" + record(r, ok);
}

// stepped: the flow is stepped by hand; each time it waits, the key the page on top asks for is the next step's input
#ifndef OLD_FLOW
static bool g_entered_running;                      // the last stepped run: did the job ever enter `running`
static std::string run_stepped(const Case &c, int *steps_out = 0, bool allow_untill_end = true)
{
    FakeFlash f;
    Rig r;
    start_rig(r, f, c);
    r.blocking = false;
    HcFlowEnv e = make_env(&r);
    HcJob *j = hc_update_job(e, "/USB0/update.txu");
    int steps = 0;
    HcJobIn in;
    in.key = -1;
    g_entered_running = false;
    for (;;) {
        bool done = j->step(in);
        steps++;
        g_entered_running = g_entered_running || j->state == HCJ_RUNNING || (j->state == HCJ_RESULT && j->pages > 0 && !j->can_cancel);
        if (done || steps > 200000) break;
        in.key = allow_untill_end ? r.pending : -1;                 // the key the page asked for is the next step's input
        r.pending = -1;
    }
    bool ok = j->ok;
    CHECK(j->done());
    delete j;
    if (steps_out) *steps_out = steps;
    return std::string("case ") + c.name + "\n" + record(r, ok);
}

#endif

// T239.4.2 D9: the flash drive the update writes registry.u2a to (guard_install_fs, as the board's guard_board_install does). flip: a medium that does not keep
// what it is given (one bit of what goes to `flip_path`).
struct JobFs : FoFs {
    struct H { std::string path; size_t pos; };
    std::map<std::string, Bytes> files;
    std::string flip_path;
    bool stat(const char *path, FoStat *st) { if (!files.count(path)) return false; st->dir = false; st->size = files[path].size(); return true; }
    int dir_entries(const char *) { return 0; }
    bool free_bytes(const char *, uint64_t *b) { *b = 8u << 20; return true; }
    bool same_volume(const char *, const char *) { return true; }
    void *open_read(const char *path) { if (!files.count(path)) return 0; return new H{ path, 0 }; }
    void *open_write(const char *path) { files[path] = Bytes(); return new H{ path, 0 }; }
    int read(void *hh, void *buf, uint32_t n)
    {
        H *h = (H *)hh;
        Bytes &b = files[h->path];
        size_t k = b.size() - h->pos < n ? b.size() - h->pos : n;
        memcpy(buf, b.data() + h->pos, k);
        h->pos += k;
        return (int)k;
    }
    bool write(void *hh, const void *buf, uint32_t n)
    {
        H *h = (H *)hh;
        Bytes &b = files[h->path];
        b.insert(b.end(), (const uint8_t *)buf, (const uint8_t *)buf + n);
        if (h->path == flip_path && b.size() > 3000 && b.size() - n <= 3000) b[3000] ^= 0x10;
        return true;
    }
    bool close(void *hh) { delete (H *)hh; return true; }
    bool remove(const char *path) { return files.erase(path) > 0; }
    bool rename(const char *from, const char *to)
    {
        if (!files.count(from) || files.count(to)) return false;
        files[to] = files[from];
        files.erase(from);
        return true;
    }
    bool make_dir(const char *) { return true; }
};

// One update of `file` over a flash `setup` made and the drive `fs`, answered as a person would; the record and whether it wrote.
static std::string run_member(const char *name, const char *file, std::function<void(FakeFlash &)> setup, JobFs &fs, bool *ok)
{
    guard_install_fs(&fs);
    Case c = { name, file, setup, [](const HcPage &top, int &st) { return answer(top, false, st); } };
    FakeFlash f;
    Rig r;
    start_rig(r, f, c);
    HcFlowEnv e = make_env(&r);
    *ok = hc_update_run(e, "/SD/txu/update.txu");
    guard_install_fs(0);
    return record(r, *ok);
}

static void on_alarm(int)
{
    printf("FAIL the flow did not end within 30 s\n");
    fflush(stdout);
    _exit(1);
}

// #499: a locked chip (Protect Flash) is asked about before a host update reads anything: one question, RETURN restarts the board, <- leaves, nothing is opened or written
static int g_u_opens, g_u_cycles;
static bool g_u_cycle_ok, g_u_locked, g_u_setting;       // g_u_setting: Protect Flash is on while the chip is open (a core started by a power cycle)
static CorSource *u_open(void *c, const char *path) { g_u_opens++; return r_open(c, path); }
static bool u_cycle(void *, const char **why) { g_u_cycles++; *why = "no control module"; return g_u_cycle_ok; }
static bool u_locked(void *) { return g_u_locked; }
static bool u_ask_once(void *) { return g_u_setting; }
// steps the update job; `keys`: the keys the person presses, one per wait of the question; returns the last page's text
static std::string unlock_run(bool locked, bool cycle_ok, const std::vector<int> &keys, bool *ok, int *writes)
{
    std::vector<Case> cs = cases();
    FakeFlash f;
    Rig r;
    start_rig(r, f, cs[0]);
    r.blocking = true;
    r.respond = 0;
    HcFlowEnv e = make_env(&r);
    e.open = u_open;
    e.power_cycle = u_cycle;
    e.flash_locked = u_locked;
    e.flash_ask_once = u_ask_once;
    g_u_opens = g_u_cycles = 0;
    g_u_locked = locked;
    g_u_cycle_ok = cycle_ok;
    const int w0 = hc_update_writes();
    HcJob *j = hc_update_job(e, "/USB0/update.txu");
    HcJobIn in;
    in.key = -1;
    size_t ki = 0;
    int steps = 0;
    uint32_t pushed_at = 0;
    while (!j->step(in) && steps++ < 100000) {
        if (ki < keys.size() && j->pages != pushed_at && r.keys.empty()) {          // the person presses a key on each new page
            r.keys.push_back(keys[ki++]);
            pushed_at = j->pages;
        }
        r.now += 50;
    }
    CHECK(j->done());
    *ok = j->ok;
    *writes = hc_update_writes() - w0;
    std::string t = page_text(j->page);
    delete j;
    return t;
}
static void unlock_tests()
{
    bool ok;
    int w;
    std::string t = unlock_run(true, true, { KEY_ESCAPE }, &ok, &w);                       // locked, <-: back, nothing read
    CHECK(!ok && g_u_opens == 0 && g_u_cycles == 0 && w == 0);
    CHECK(t.find("Sorry, the flash is protected. Deactivate and reboot?") != std::string::npos && t.find("RETURN yes    <- no") != std::string::npos);
    t = unlock_run(true, true, { KEY_RETURN, 'x' }, &ok, &w);                              // locked, RETURN: the power cycle is sent, nothing read
    CHECK(!ok && g_u_opens == 0 && g_u_cycles == 1 && w == 0);
    t = unlock_run(true, false, { KEY_RETURN, 'x' }, &ok, &w);                             // locked, RETURN, the control module does not answer: say what to do
    CHECK(!ok && g_u_opens == 0 && g_u_cycles == 1 && t.find("Switch the power off and on.") != std::string::npos);
    t = unlock_run(false, true, { }, &ok, &w);                                             // not locked: the update goes on as before (the file is opened)
    CHECK(g_u_opens == 1 && g_u_cycles == 0);
    // #499, the setting on and the chip open: no update without asking; the question names what yes does, nothing is restarted, the setting stays on
    g_u_setting = true;
    t = unlock_run(false, true, { KEY_ESCAPE }, &ok, &w);                                  // <-: back, nothing read or written
    CHECK(!ok && g_u_opens == 0 && g_u_cycles == 0 && w == 0);
    CHECK(t.find("Sorry, the flash is protected.") != std::string::npos && t.find("Deactivate once and update?") != std::string::npos && t.find("RETURN yes    <- no") != std::string::npos);
    CHECK(t.find("reboot") == std::string::npos && t.find("Restarting") == std::string::npos);
    t = unlock_run(false, true, { KEY_RETURN }, &ok, &w);                                  // RETURN: this update goes on (the file is opened), no restart
    CHECK(g_u_opens == 1 && g_u_cycles == 0 && g_u_setting);
    CHECK(t.find("Restarting the board") == std::string::npos);
    t = unlock_run(true, true, { KEY_ESCAPE }, &ok, &w);                                   // the chip locked as well: the question of the lock (a power cycle), not the one-time one
    CHECK(!ok && g_u_opens == 0 && t.find("Deactivate and reboot?") != std::string::npos && t.find("once") == std::string::npos);
    g_u_setting = false;
    t = unlock_run(false, true, { }, &ok, &w);                                             // the setting off and the chip open: no question
    CHECK(g_u_opens == 1 && t.find("Deactivate") == std::string::npos);
}

int main(int argc, char **argv)
{
    test_use_part_50t();                  // T53 F4: no part until a test names it
    signal(SIGALRM, on_alarm);
    alarm(30);
    if (argc < 3) { printf("usage: test_hostjobs <dir> <golden> [--write-golden]\n"); return 2; }
    dir = argv[1];
    std::string golden_path = argv[2];
    bool write = argc > 3 && !strcmp(argv[3], "--write-golden");
    {
        std::map<std::string, std::string> facts;
        FILE *f = fopen((dir + "/facts.txt").c_str(), "r");
        char k[64], v[128];
        while (f && fscanf(f, "%63s %127s", k, v) == 2) facts[k] = v;
        if (f) fclose(f);
        KEY = (uint32_t)strtoul(facts["key"].c_str(), 0, 16);
    }
    unlock_tests();
    want_bit = load("bit.bin");
    want_app = load("app.bin");
    std::string golden_all;
    std::vector<Case> cs = cases();
    for (auto &c : cs) {
        const int u0 = g_updated;
        std::string a = run_blocking(c);
        const bool written_ok = a.find("\nresult|ok\n") != std::string::npos;
        CHECK(g_updated - u0 == (written_ok ? 1 : 0));                // T299 D15: the update occasion is marked once after a verified write, never otherwise
        if (written_ok) printf("T299 D15 .txu %s: written and verified, the update occasion marked once\n", c.name);
#ifdef OLD_FLOW                                    // the capture of the flow before it was cut into steps (the golden file): it has no job to step
        std::string b = a;
#else
        std::string b = run_stepped(c);
#endif
        golden_all += a;
        if (a != b) {
            printf("the stepped job's record differs from the blocking call's in case %s\n--- blocking\n%s--- stepped\n%s", c.name, a.c_str(), b.c_str());
        }
        CHECK(a == b);
#ifndef OLD_FLOW
        // S3: a refusal reaches `result` from `probing` without ever entering `running` (and writes nothing); a write goes through `running`
        bool refused = a.find("\nrefused|") != std::string::npos;
        bool wrote = a.find("flash|erase bit=0 app=0 rest=0|program bit=0 app=0 rest=0") == std::string::npos;
        CHECK(!(refused && g_entered_running));
        CHECK(!wrote || g_entered_running);
        CHECK(!(!wrote && g_entered_running));
#endif
    }
    if (write) {
        if (FILE *f = fopen(golden_path.c_str(), "w")) {
            fwrite(golden_all.data(), 1, golden_all.size(), f);
            fclose(f);
        }
        printf("golden written: %s (%zu bytes)\n", golden_path.c_str(), golden_all.size());
    } else {
        std::string want;
        if (FILE *f = fopen(golden_path.c_str(), "rb")) {
            char buf[4096];
            size_t n;
            while ((n = fread(buf, 1, sizeof(buf), f)) > 0) want.append(buf, n);
            fclose(f);
        }
        if (want != golden_all) {
            printf("the record differs from the golden file %s\n", golden_path.c_str());
            std::string mine = golden_path + ".new";
            if (FILE *f = fopen(mine.c_str(), "w")) { fwrite(golden_all.data(), 1, golden_all.size(), f); fclose(f); }
        }
        CHECK(want == golden_all);
    }
#ifndef OLD_FLOW
    // S4: a job that asks does nothing until it is answered. Stepped 1000 times with no input at the first question, the flash saw no write; a key answers it.
    {
        FakeFlash f;
        Rig r;
        Case c = cs[0];
        start_rig(r, f, c);
        r.blocking = false;
        HcFlowEnv e = make_env(&r);
        HcJob *j = hc_update_job(e, "/USB0/update.txu");
        HcJobIn in;
        in.key = -1;
        int steps = 0;
        while (j->state != HCJ_ASKING && !j->step(in) && steps++ < 1000) {
        }
        CHECK(j->state == HCJ_ASKING);
        uint32_t pages = j->pages;
        for (int i = 0; i < 1000; i++) {
            CHECK(!j->step(in));
            if (!(j->state == HCJ_ASKING)) break;
        }
        CHECK(j->state == HCJ_ASKING && f.writes() == 0);                // waiting, and nothing was written
        CHECK(j->pages >= pages);
        in.key = 'n';                                                    // the answer: no
        for (int i = 0; i < 10 && !j->done(); i++) j->step(in), in.key = -1;
        CHECK(j->done() && !j->ok && f.writes() == 0);
        delete j;
        // the first question has its own idle time-out (60 s, fwconfirm.h): a job nobody answers ends with nothing written
        {
            FakeFlash f3;
            Rig r3;
            start_rig(r3, f3, c);
            r3.blocking = false;
            HcFlowEnv e3 = make_env(&r3);
            HcJob *j3 = hc_update_job(e3, "/USB0/update.txu");
            HcJobIn in3;
            in3.key = -1;
            int n3 = 0;
            while (!j3->step(in3) && n3++ < 20000) {
            }
            CHECK(j3->done() && !j3->ok && f3.writes() == 0 && n3 > 1000);
            delete j3;
        }
        // a key (the confirm) given to a job that is not asking is not taken as an answer: the job in the middle of its check has no question to answer
        FakeFlash f2;
        Rig r2;
        start_rig(r2, f2, c);
        r2.blocking = false;
        HcFlowEnv e2 = make_env(&r2);
        HcJob *j2 = hc_update_job(e2, "/USB0/update.txu");
        HcJobIn in2;
        in2.key = KEY_RETURN;                                            // RETURN before any question: the check page reads no key as an answer
        j2->step(in2);
        CHECK(j2->state == HCJ_ASKING && f2.writes() == 0);
        delete j2;
    }
#endif
#ifndef OLD_FLOW
    // T239.4.2 D9: the update job writes the package's registry app to /Flash/trx after the parts, also when the parts need no write; a member whose bytes do not
    // match its SHA-256 refuses the package before the first erase (nothing written anywhere), and a drive that does not keep the bytes leaves no file and says so
    {
        Bytes reg = load("registry.bin");
        int f0 = fails;
        bool ok = false;
        JobFs fs;
        std::string a = run_member("member_both", "member.txu", [](FakeFlash &) { }, fs, &ok);
        CHECK(ok && fs.files.count("/Flash/trx/registry.u2a") && fs.files["/Flash/trx/registry.u2a"] == reg && !fs.files.count("/Flash/trx/registry.new"));
        CHECK(a.find("log|[host] update: /Flash/trx/registry.u2a w") != std::string::npos);      // the log keeps 40 characters of a line
        if (fails == f0) printf("update result PASS: %d pages of 'Update written', every line within 56 characters, the hint in the footer only\n", g_wide_pages);
        if (fails == f0) printf("update job PASS: both parts written, then /Flash/trx/registry.u2a (%u bytes) written and read back\n", (unsigned)reg.size());
        f0 = fails;
        JobFs fs2;
        a = run_member("member_nothing_to_write", "member.txu", [](FakeFlash &fl) { fl.fill(FW_BIT_ADDR, want_bit); fl.fill(FW_APP_ADDR, want_app); }, fs2, &ok);
        CHECK(fs2.files.count("/Flash/trx/registry.u2a") && fs2.files["/Flash/trx/registry.u2a"] == reg);
        CHECK(a.find("page|Nothing to write|") != std::string::npos && a.find("l1=ok:The registry app is written and checked.") != std::string::npos);
        CHECK(a.find("flash|erase bit=0 app=0 rest=0|program bit=0 app=0 rest=0") != std::string::npos);
        if (fails == f0) printf("update job nothing to write PASS: the flash holds both parts, only /Flash/trx/registry.u2a is written\n");
        f0 = fails;
        JobFs fs3;
        a = run_member("member_bad_sha", "member_bad_sha.txu", [](FakeFlash &) { }, fs3, &ok);
        CHECK(!ok && fs3.files.empty() && a.find("flash|erase bit=0 app=0 rest=0|program bit=0 app=0 rest=0") != std::string::npos);
        CHECK(a.find("page|Update check failed|") != std::string::npos);
        if (fails == f0) printf("update job bad sha256 PASS: refused before the first erase, nothing written to the flash or the drive\n");
        f0 = fails;
        JobFs fs4;
        fs4.flip_path = "/Flash/trx/registry.new";
        a = run_member("member_drive_flips", "member.txu", [](FakeFlash &) { }, fs4, &ok);
        CHECK(ok && !fs4.files.count("/Flash/trx/registry.u2a") && !fs4.files.count("/Flash/trx/registry.new"));
        CHECK(a.find("warn:The registry app could not be written: it does not read") != std::string::npos);
        if (fails == f0) printf("update job control PASS: a drive that does not keep the bytes - no registry.u2a, the result page says so\n");
    }
#endif
    printf("%s (%d failed)\n", fails ? "test_hostjobs FAILED" : "test_hostjobs ok", fails);
    return fails ? 1 : 0;
}
