// T312 (docs/specs/T312-load-progress-sdk.md): a file action with `job = true` runs as the menu's job, on the made-up core TEST with a type ".gba" whose action "Play" is a job.
// S1 RETURN on Play in the Library starts the job: nothing is called yet; each tick calls the operation once with its file while it answers `more` (CoreCtx::job_step set); the
//    row says "Loading <file>" with the percentage at its right and the bar under it (D5), the status line "<- cancels"; the last chunk closes the menu (closes_menu).
// S2 the media slot whose `mount` names Play: "Mount from Library..." and RETURN on the file run the same job.
// S4 <- between two chunks: the next call carries CoreCtx::job_cancel, the job ends with "Cancelled: Play" and the menu stays open; <- before the first chunk calls nothing.
// S5 the action without `job` on the same file runs at once, in one call, as before.
#include <string>
#include "check.h"
#include "fakes.h"
#include "test_core.h"
#include "menuctl.h"
#include "settings.h"
#include "keyboard.h"
#include "ops_glue.h"

static int g_calls, g_step_calls, g_plain, g_chunk;
static const int CHUNKS = 3;
static bool g_cancel_seen;
static std::string g_file, g_loaded;

// the core's stepped load (newdisk.cc is the pattern of a stepped operation of the app's own code: it reads CoreCtx::job_step and job_cancel)
static int op_load(CoreCtx *c, const OpArgs &a, OpOut &o)
{
    g_calls++;
    g_file = a.s(0);
    if (c->job_step) {
        g_step_calls++;
        if (c->job_cancel) {                                         // <-: the partial load goes, the slot is empty
            c->job_cancel = false;
            g_cancel_seen = true;
            g_chunk = 0;
            g_loaded.clear();
            return OPE_OK;
        }
        g_chunk++;
        c->job_pct = g_chunk * 100 / CHUNKS;
        if (g_chunk < CHUNKS) {
            o.more = true;
            return OPE_OK;
        }
        g_chunk = 0;
    }
    g_loaded = a.s(0);
    return OPE_OK;
}
static int op_plain(CoreCtx *, const OpArgs &a, OpOut &) { g_plain++; g_file = a.s(0); return OPE_OK; }
static const char *slot_state(CoreCtx *) { return g_loaded.empty() ? 0 : g_loaded.c_str(); }
static const ArgSpec path_arg[] = { ARG_PATH("path") };
static const OpBind path_bind[] = { B_FILE("path") };
static FileAction acts[2];
static FileType fts[1];
static MediaSlot media[1];
static void contribute(OpRegistry &r)
{
    testcore::contribute(r);
    r.add_op("lj.load", path_arg, 1, op_load);
    r.add_op("lj.plain", path_arg, 1, op_plain);
    r.add_state("lj.slot", slot_state);
}

struct MHost : MenuHost {
    void info(int, char *o, int) { o[0] = 0; }
    bool return_to_host(char *m, int n) { snprintf(m, n, "no"); return false; }
};

struct Rig {
    FakeIo io; FakeFs fs; CoreCtx c; Settings *st; CoreDesc d; MHost host; MenuCtl *m;
    Rig()
    {
        memset(acts, 0, sizeof(acts));
        acts[0].label = "Play"; acts[0].op = "lj.load"; acts[0].bind = path_bind; acts[0].nbind = 1; acts[0].closes_menu = true;
        acts[0].job = true;                                          // what `job = true` of a [[filetype.action]] reads back as (descrec.cc, flag bit 3)
        acts[1].label = "Plain"; acts[1].op = "lj.plain"; acts[1].bind = path_bind; acts[1].nbind = 1;
        memset(fts, 0, sizeof(fts));
        fts[0].ext = ".gba"; fts[0].actions = acts; fts[0].nactions = 2;
        memset(media, 0, sizeof(media));
        media[0].name = "Cartridge"; media[0].state = "lj.slot"; media[0].exts = ".gba"; media[0].mount = "Play";
        memset(&c, 0, sizeof(c));
        d = testcore::desc;
        d.filetypes = fts; d.nfiletypes = 1;
        d.media = media; d.nmedia = 1;
        d.register_ops = contribute;
        c.desc = &d; c.io = &io; c.fs = &fs; c.started = true;
        st = new Settings(d.settings, d.nsettings, d.store, &fs, "/sd/cores/loadjob.cfg", 0);
        st->load();
        c.settings = st;
        fs.put_size("/usb0/games/big.gba", 4096);
        m = new MenuCtl(&c, &host);
        m->open();
    }
    std::string left(int i) { char l[200], r[100]; bool a; m->row(i, l, 200, r, 100, &a); return l; }
    std::string right(int i) { char l[200], r[100]; bool a; m->row(i, l, 200, r, 100, &a); return r; }
    std::string sub(int i) { char l[200], r[100], s[200]; bool a; m->row(i, l, 200, r, 100, &a, s, 200); return s; }
    int find_row(const char *s) { for (int i = 0; i < m->rows(); i++) if (left(i) == s) return i; return -1; }
    bool go_to(const char *s)
    {
        int r = find_row(s);
        if (r < 0) { printf("FAIL no row %s\n", s); g_fails++; return false; }
        while (m->selected() > r) m->key(KEY_UP);
        while (m->selected() < r) m->key(KEY_DOWN);
        return true;
    }
    // the sheet of big.gba in /usb0/games
    void sheet()
    {
        m->key(KEY_F3);
        for (int i = 0; i < 8 && strcmp(m->title(), "/"); i++) m->key(KEY_LEFT);
        CHECK_STR(m->title(), "/");
        if (go_to("usb0/")) m->key(KEY_RETURN);
        if (go_to("games/")) m->key(KEY_RETURN);
        if (go_to("big.gba")) m->key(KEY_RETURN);
        CHECK(m->chooser());
    }
};

int main()
{
    setvbuf(stdout, 0, _IONBF, 0);
    // ---- S1: Play in the Library
    {
        Rig r;
        r.sheet();
        CHECK(r.go_to("Play"));
        CHECK_EQ(r.m->key(KEY_RETURN), MenuCtl::R_REDRAW);           // not R_CLOSE: the job closes the menu when the load is in
        CHECK(r.m->busy());
        CHECK_EQ(g_calls, 0);                                        // the menu's tick calls the operation, one chunk at a time
        CHECK_STR(r.m->status(), "<- cancels");                      // D5: the cancel key stands in the status line
        CHECK_STR(r.left(0).c_str(), "Loading big.gba");
        CHECK_STR(r.right(0).c_str(), "0%");
        CHECK_STR(r.sub(0).c_str(), "[--------------------]");      // the bar alone, no "<- cancels" in the progress text
        CHECK_EQ(r.m->key('a'), MenuCtl::R_NONE);                    // keys wait while it works
        CHECK(r.m->tick());
        CHECK_EQ(g_calls, 1);
        CHECK_STR(g_file.c_str(), "/usb0/games/big.gba");
        CHECK(r.m->busy());
        CHECK_EQ(r.m->progress(), 33);
        CHECK_STR(r.left(0).c_str(), "Loading big.gba");
        CHECK_STR(r.right(0).c_str(), "33%");
        CHECK_STR(r.sub(0).c_str(), "[######--------------]");
        CHECK_STR(r.m->status(), "<- cancels");
        CHECK(!r.m->take_pump_close());
        r.m->tick();
        CHECK_EQ(r.m->progress(), 66);
        CHECK(r.m->busy());
        r.m->tick();                                                 // the last chunk: no `more`
        CHECK_EQ(g_calls, 3);
        CHECK_EQ(g_step_calls, 3);                                   // every call was a step (CoreCtx::job_step)
        CHECK(!r.m->busy());
        CHECK(!r.c.job_step);
        CHECK_STR(g_loaded.c_str(), "/usb0/games/big.gba");
        CHECK_STR(r.m->status(), "Play: big.gba");                   // as the action without job says it
        CHECK(!r.m->status_bad());
        CHECK(r.m->take_pump_close());                               // closes_menu: the menu closes once the load is in
    }
    // ---- S4: <- between two chunks, and before the first
    {
        Rig r;
        g_calls = g_step_calls = g_chunk = 0;
        g_cancel_seen = false;
        g_loaded.clear();
        r.sheet();
        CHECK(r.go_to("Play"));
        r.m->key(KEY_RETURN);
        r.m->tick();
        CHECK(r.m->busy());
        CHECK_EQ(r.m->key(KEY_ESCAPE), MenuCtl::R_REDRAW);
        CHECK(r.m->busy());                                          // dropped by the next tick, which calls the operation with the cancel
        r.m->tick();
        CHECK(!r.m->busy());
        CHECK_EQ(g_calls, 2);
        CHECK(g_cancel_seen);
        CHECK(g_loaded.empty());                                     // D4: the slot is empty
        CHECK_STR(r.m->status(), "Cancelled: Play");
        CHECK(!r.m->take_pump_close());                              // no close after a cancel
        CHECK(!r.c.job_cancel);
        g_calls = 0;
        r.sheet();
        CHECK(r.go_to("Play"));
        r.m->key(KEY_RETURN);
        CHECK_EQ(r.m->key(KEY_ESCAPE), MenuCtl::R_REDRAW);
        r.m->tick();
        CHECK(!r.m->busy());
        CHECK_EQ(g_calls, 0);                                        // nothing was called
        CHECK_STR(r.m->status(), "Cancelled: Play");
        CHECK(!r.m->take_pump_close());
    }
    // ---- S5: the action without job runs at once, in one call
    {
        Rig r;
        g_calls = g_plain = 0;
        r.sheet();
        CHECK(r.go_to("Plain"));
        r.m->key(KEY_RETURN);
        CHECK(!r.m->busy());
        CHECK_EQ(g_plain, 1);
        CHECK_EQ(g_calls, 0);
        CHECK_STR(r.m->status(), "Plain: big.gba");
    }
    // ---- S2: the slot's "Mount from Library..." runs Play, and so the same job
    {
        Rig r;
        g_calls = g_step_calls = g_chunk = 0;
        g_loaded.clear();
        r.m->key(KEY_F1);
        CHECK(r.go_to("Cartridge"));
        r.m->key(KEY_RETURN);                                        // the page of the slot
        CHECK(r.go_to("Mount from Library..."));
        r.m->key(KEY_RETURN);                                        // the Library, listing .gba
        for (int i = 0; i < 8 && strcmp(r.m->title(), "/"); i++) r.m->key(KEY_LEFT);
        if (r.go_to("usb0/")) r.m->key(KEY_RETURN);
        if (r.go_to("games/")) r.m->key(KEY_RETURN);
        CHECK(r.go_to("big.gba"));
        r.m->key(KEY_RETURN);                                        // RETURN runs the slot's mount action
        CHECK(r.m->busy());
        CHECK_STR(r.left(0).c_str(), "Loading big.gba");
        while (r.m->busy() && g_calls < 10) r.m->tick();
        CHECK_EQ(g_calls, 3);
        CHECK_EQ(g_step_calls, 3);
        CHECK_STR(g_loaded.c_str(), "/usb0/games/big.gba");
        CHECK(r.m->take_pump_close());
    }
    DONE("test_loadjob");
}
