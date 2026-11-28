// T239.5 D4: the menu of the Neo Geo against its descriptor - the Library lists the stick and shows a .neo file, the file's sheet offers the one action of the descriptor ("Run"), and the
// Cartridge slot with its two tasks is in the menu. T143 D10: a ROM set loaded from a folder through the menu is a stepped job with a progress page that says what is read, and the
// menu closes when the game runs. Built as the Neo Geo's app (run.sh neogeoapp, TEST_APP_NEOGEO).
#include <string>
#include "check.h"
#include "fakes.h"
#include "boot.h"
#include "menuctl.h"
#include "cores.h"
#include "keyboard.h"
#include "lib_skel.h"
#include "ops_glue.h"
#include "neogeo_regs.h"
extern const CoreDesc neogeo_desc;              // cores.h lists the shared app's cores; the Neo Geo is its own app (cores/neogeo/app/lib)

struct Host : MenuHost {
    void info(int w, char *out, int n) { snprintf(out, n, "value %d", w); }
    bool return_to_host(char *msg, int n) { snprintf(msg, n, "no ICAP loader"); return false; }
};

struct MoverIo : FakeIo {                       // the core's mover: every move it is given finishes (MV_DONE counts it); the C pairs below 64 MB need no copy (D11)
    void on_wr(uint32_t reg, uint8_t) override { if (reg == NEO_MV_GO) regs[NEO_MV_DONE]++; }
};

struct Rig {
    MoverIo io; FakeFs fs; PxRec px; Host host; CoreCtx c; Settings *st; Video *vid; MenuCtl *m;
    Rig(const CoreDesc *d, const char *cfg)
    {
        memset(&c, 0, sizeof(c));
        c.desc = d; c.io = &io; c.fs = &fs;
        st = new Settings(d->settings, d->nsettings, d->store, &fs, cfg, 0);
        c.settings = st;
        vid = new Video(d->video, &px, &io);
        c.video = vid;
        m = new MenuCtl(&c, &host);
    }
    int find_row(const char *s) { char l[100], r[100]; bool a; for (int i = 0; i < m->rows(); i++) { m->row(i, l, 100, r, 100, &a); if (!strcmp(l, s)) return i; } return -1; }
    void go_to(const char *s) { int r = find_row(s); if (r < 0) { printf("FAIL no row %s\n", s); g_fails++; return; } while (m->selected() > r) m->key(KEY_UP); while (m->selected() < r) m->key(KEY_DOWN); }
};

int main()
{
    Rig n(&neogeo_desc, "/sd/cores/neogeo.cfg");
    n.st->load();
    n.fs.put("/usb0/g/game.neo", std::vector<uint8_t>(1024, 0x5A));
    n.fs.put("/usb0/g/notes.txt", std::vector<uint8_t>(16, 0x20));
    n.m->open();
    n.m->key(KEY_F3);                                             // the Library lists what the stick holds
    CHECK_STR(n.m->title(), "/");                                 // the media level
    n.go_to("usb0/"); n.m->key(KEY_RETURN);
    n.go_to("g/"); n.m->key(KEY_RETURN);
    CHECK(n.find_row("game.neo") >= 0);                           // the file of the descriptor's type is shown
    n.go_to("game.neo");
    CHECK_EQ(n.m->key(KEY_RETURN), MenuCtl::R_REDRAW);            // the sheet of the file: the action of the descriptor
    CHECK(n.m->chooser());
    CHECK_EQ(n.m->chooser_count() >= 1, 1);
    CHECK_STR(n.m->chooser_label(0), "Run");
    // T143 D10: Home, the Cartridge slot, "Load a ROM set from a folder", the folder, "Use this folder", the set's name (the folder's own, offered): a job of about 1 MB a pass
    {
        Rig g(&neogeo_desc, "/sd/cores/neogeo2.cfg");
        g.st->load();
        static const char *XML = "<romsets><romset name=\"tiny\"><file name=\"p1.p1\" index=\"4\"/><file name=\"s1.s1\" index=\"8\"/><file name=\"c1.c1\" index=\"64\"/>"
                                 "<file name=\"c2.c2\" index=\"65\"/><file name=\"m1.m1\" index=\"9\"/><file name=\"v1.v1\" index=\"16\"/></romset></romsets>";
        g.fs.put("/usb0/roms/neogeo/romsets.xml", std::vector<uint8_t>(XML, XML + strlen(XML)));
        g.fs.put("/usb0/games/tiny/p1.p1", std::vector<uint8_t>(0x10000, 0x11));
        g.fs.put("/usb0/games/tiny/s1.s1", std::vector<uint8_t>(0x4000, 0x22));
        g.fs.put("/usb0/games/tiny/c1.c1", std::vector<uint8_t>(0x100000, 0x33));
        g.fs.put("/usb0/games/tiny/c2.c2", std::vector<uint8_t>(0x100000, 0x44));
        g.fs.put("/usb0/games/tiny/m1.m1", std::vector<uint8_t>(0x8000, 0x55));
        g.fs.put("/usb0/games/tiny/v1.v1", std::vector<uint8_t>(0x10000, 0x66));
        std::vector<uint8_t> bios(0x20000, 0x77);
        OpIn ib = in_blob("data", bios.data(), (uint32_t)bios.size());
        OpResult r;
        char msg[200];
        CHECK_EQ(neogeo_desc.init(&g.c, msg, sizeof(msg)), 0);
        CHECK_EQ(ops_call(&g.c, "neogeo.put_bios_uni", &ib, 1, &r), OPE_OK);
        g.m->open();
        g.m->key(KEY_F1);
        g.go_to("Cartridge"); g.m->key(KEY_RETURN);
        g.go_to("Load a ROM set from a folder"); g.m->key(KEY_RETURN);
        CHECK(g.m->picking());
        for (int i = 0; i < 8 && strcmp(g.m->title(), "/") != 0; i++) g.m->key(KEY_LEFT);
        g.go_to("usb0/"); g.m->key(KEY_RETURN);
        g.go_to("games/"); g.m->key(KEY_RETURN);
        g.go_to("tiny/"); g.m->key(KEY_RETURN);
        CHECK_STR(g.m->title(), "/usb0/games/tiny");
        g.m->key(KEY_RETURN);                                     // "Use this folder"; the name prompt offers the folder's name
        g.m->key(KEY_RETURN);
        CHECK(g.m->busy());
        std::vector<int> seen;
        bool note = false, held = true;
        for (int i = 0; g.m->busy() && i < 100; i++) {
            g.m->tick();
            if (g.m->busy()) {
                seen.push_back(g.m->progress());
                char l[100], rt[100], sb[120];
                bool a;
                g.m->row(0, l, sizeof(l), rt, sizeof(rt), &a, sb, sizeof(sb));
                note |= strstr(l, "tiny: ") == l && strstr(l, " MB, ") != 0;
                held &= g.io.in_reset && !g.c.program_loaded;
            }
        }
        CHECK(!g.m->busy());
        CHECK(seen.size() >= 1);
        bool rising = true;
        for (size_t i = 1; i < seen.size(); i++) rising &= seen[i] > seen[i - 1];
        CHECK(rising && !seen.empty() && seen.back() < 100);
        CHECK(note && held);
        CHECK(g.c.program_loaded && g.c.started && !g.io.in_reset);
        CHECK(g.m->take_pump_close());                            // the task closes the menu: the run loop takes the close
        CHECK(!g.m->status_bad());
    }
    DONE("test_neogeo_menuctl");
}
