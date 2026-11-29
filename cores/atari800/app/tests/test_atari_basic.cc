// T108 D7, S3 on the application's side: the setting "BASIC" (Off by default). With Off the application holds OPTION (F5, matrix index 6 = m[0] bit 6) in its
// own key matrix from before the release of every cold start - the start, the menu's Cold start, "Mount D1: and cold start" - until the machine has run 25
// frames (the core's frame counter, read by the service); with On it writes no F5. The descriptor is the real one (cores/atari800/app/lib/atari800.cc), the
// starts are the board's (boot.cc), the key goes up in the core's service as the poll task calls it.
#include <string>
#include "check.h"
#include "fakes.h"
#include "boot.h"
#include "ops_glue.h"
#include "atari800_regs.h"
#include "atari_media.h"
extern const CoreDesc atari800_desc;          // the Atari 800 XL is its own app (cores/atari800/app/lib)

// The model of the core: the register file of FakeIo; the application's key matrix is logged with the resets in one order (events)
struct AtariIo : FakeIo {
    AtariIo()
    {
        rom_sel_reg = A8_ROM_SEL;
        regs[A8_SIO_RDATA + 1] = 0x01;            // every SIO register reads "empty": the service's SIO part has nothing to do
    }
    void matrix_keys(const uint8_t m[8])
    {
        FakeIo::matrix_keys(m);
        events.push_back((m[0] & 0x40) ? "F5 down" : "F5 up");
    }
};

struct Ui : BootUi {
    void message(const char *, const char *, bool) { }
    void clear() { }
    void tick() { }
};

static void setup(CoreCtx &c, AtariIo &io, FakeFs &fs, PxRec &px, Settings *&st, Video *&v)
{
    memset(&c, 0, sizeof(c));
    fs.put_size("/usb0/roms/atari800/atarixl.rom", 16384);
    fs.put_size("/usb0/roms/atari800/basic.rom", 8192);
    c.desc = &atari800_desc;
    c.io = &io;
    c.fs = &fs;
    st = new Settings(atari800_desc.settings, atari800_desc.nsettings, atari800_desc.store, &fs, "/sd/cores/atari800.cfg", 0);
    st->load();
    v = new Video(atari800_desc.video, &px, &io);
    c.settings = st;
    c.video = v;
}

static void service(CoreCtx &c)
{
    OpResult r;
    CHECK_EQ(ops_call(&c, "atari800.service", 0, 0, &r), 0);
}

static int index_of(const std::vector<std::string> &ev, const char *what, int from = 0)
{
    for (size_t i = from; i < ev.size(); i++) if (ev[i] == what) return (int)i;
    return -1;
}

static int last_of(const std::vector<std::string> &ev, const char *what)
{
    for (int i = (int)ev.size() - 1; i >= 0; i--) if (ev[i] == what) return i;
    return -1;
}

static bool only_f5(const FakeIo::MxWr &w, bool down)
{
    if (w.m[0] != (down ? 0x40 : 0)) return false;
    for (int i = 1; i < 8; i++) if (w.m[i]) return false;
    return true;
}

int main()
{
    // --- the default is Off: F5 goes down before the release and up after 25 machine frames, counted across the counter's wrap
    {
        AtariIo io; FakeFs fs; PxRec px; CoreCtx c; Settings *st; Video *v;
        setup(c, io, fs, px, st, v);
        CHECK_EQ(st->value(st->find("BASIC")), 0);
        CHECK_STR(atari800_desc.settings[st->find("BASIC")].values[0], "Off");
        io.regs[A8_FRAMES] = 250;
        Ui ui;
        CHECK_EQ(boot_start(&c, &ui), BOOT_RUNNING);
        CHECK_EQ(io.mx_log.size(), 1);
        CHECK(io.mx_log.size() && only_f5(io.mx_log[0], true));
        int down = index_of(io.events, "F5 down"), rel = last_of(io.events, "mode_unreset");
        CHECK(down >= 0 && rel > down);                                 // the key is in the matrix before the machine runs
        service(c);
        io.regs[A8_FRAMES] = 4;                                         // 10 frames, the low byte wrapped
        service(c);
        io.regs[A8_FRAMES] = 18;                                        // 24
        service(c);
        CHECK_EQ(io.mx_log.size(), 1);                                  // still down
        io.regs[A8_FRAMES] = 19;                                        // 25
        service(c);
        CHECK_EQ(io.mx_log.size(), 2);
        CHECK(io.mx_log.size() == 2 && only_f5(io.mx_log[1], false));
        io.regs[A8_FRAMES] = 200;
        service(c);
        CHECK_EQ(io.mx_log.size(), 2);                                  // up once, nothing more
        // a warm reset needs nothing (the OS keeps what the cold start chose)
        char msg[300];
        CHECK_EQ(boot_warm_reset(&c, msg, sizeof(msg)), 0);
        service(c);
        CHECK_EQ(io.mx_log.size(), 2);
        // the menu's Cold start: down again before the release; frames that do not come (the machine held under the menu) keep it down
        io.events.clear();
        CHECK_EQ(boot_cold_reset(&c, msg, sizeof(msg)), 0);
        CHECK_EQ(io.mx_log.size(), 3);
        CHECK(io.mx_log.size() == 3 && only_f5(io.mx_log[2], true));
        CHECK(index_of(io.events, "F5 down") >= 0 && last_of(io.events, "mode_unreset") > index_of(io.events, "F5 down"));
        for (int i = 0; i < 10; i++) service(c);
        CHECK_EQ(io.mx_log.size(), 3);
        io.regs[A8_FRAMES] = 225;
        service(c);
        CHECK_EQ(io.mx_log.size(), 4);
        CHECK(io.mx_log.size() == 4 && only_f5(io.mx_log[3], false));
        // "Mount D1: and cold start", the browser's first action on a .atr, as the menu runs it
        std::vector<uint8_t> atr(16, 0);
        atr[0] = 0x96; atr[1] = 2; atr[2] = 0x80; atr[3] = 0x02; atr[4] = 128;
        for (int n = 1; n <= 80; n++) atr.insert(atr.end(), 128, (uint8_t)n);
        fs.put("/usb0/d.atr", atr);
        const FileAction &fa = atari800_desc.filetypes[0].actions[0];
        CHECK_STR(fa.label, "Mount D1: and cold start");
        io.events.clear();
        OpResult r;
        CHECK_EQ(ops_run_bound(&c, fa.op, fa.bind, fa.nbind, "/usb0/d.atr", &r), 0);
        CHECK(a8_state(&c)->disk[0] != 0);
        CHECK_EQ(io.mx_log.size(), 5);
        CHECK(io.mx_log.size() == 5 && only_f5(io.mx_log[4], true));
        CHECK(index_of(io.events, "F5 down") >= 0 && last_of(io.events, "mode_unreset") > index_of(io.events, "F5 down"));
        // switched to On while the key is down: the next cold start lets it go and holds nothing
        st->set(st->find("BASIC"), 1);
        CHECK_EQ(boot_cold_reset(&c, msg, sizeof(msg)), 0);
        CHECK_EQ(io.mx_log.size(), 6);
        CHECK(io.mx_log.size() == 6 && only_f5(io.mx_log[5], false));
        CHECK(!a8_state(&c)->opt_held);
    }
    // --- On from the settings file: the start and every cold start write F5 up (never down), the service writes nothing
    {
        AtariIo io; FakeFs fs; PxRec px; CoreCtx c; Settings *st; Video *v;
        fs.put_text("/sd/cores/atari800.cfg", "[Atari 800 XL Settings]\nBASIC=On\n\n");
        setup(c, io, fs, px, st, v);
        CHECK_EQ(st->value(st->find("BASIC")), 1);
        Ui ui;
        CHECK_EQ(boot_start(&c, &ui), BOOT_RUNNING);
        CHECK_EQ(io.mx_log.size(), 1);
        CHECK(io.mx_log.size() == 1 && only_f5(io.mx_log[0], false));     // an F5 left by an earlier instance of the app does not stay down
        char msg[300];
        CHECK_EQ(boot_cold_reset(&c, msg, sizeof(msg)), 0);
        CHECK_EQ(io.mx_log.size(), 2);
        CHECK(io.mx_log.size() == 2 && only_f5(io.mx_log[1], false));
        io.regs[A8_FRAMES] = 100;
        service(c);
        CHECK_EQ(io.mx_log.size(), 2);
        CHECK_EQ(io.reset_releases, 2);
    }
    // --- "at next reset": Reset (F7) after BASIC changed is a cold start with F5 as the setting says; Reset without a change stays warm
    {
        auto warm_writes = [](const AtariIo &io, size_t from) {          // CTRL writes with the KEEP bit (a warm reset) since log entry `from`
            int n = 0;
            for (size_t i = from; i < io.log.size(); i++) if (io.log[i].reg == A8_CTRL && (io.log[i].v & A8_CTRL_KEEP)) n++;
            return n;
        };
        AtariIo io; FakeFs fs; PxRec px; CoreCtx c; Settings *st; Video *v;
        setup(c, io, fs, px, st, v);
        Ui ui;
        io.regs[A8_FRAMES] = 10;
        CHECK_EQ(boot_start(&c, &ui), BOOT_RUNNING);
        io.regs[A8_FRAMES] = 40;
        service(c);                                                      // 30 frames: F5 is up
        CHECK_EQ(io.mx_log.size(), 2);
        char msg[300];
        size_t l0 = io.log.size();
        int rel0 = io.reset_releases;
        CHECK_EQ(boot_warm_reset(&c, msg, sizeof(msg)), 0);              // no change: warm, no key
        CHECK_EQ(warm_writes(io, l0), 1);
        CHECK_EQ(io.mx_log.size(), 2);
        CHECK_EQ(io.reset_releases, rel0 + 1);
        st->set(st->find("BASIC"), 1);                                   // Off -> On: Reset is a cold start with F5 up
        l0 = io.log.size();
        CHECK_EQ(boot_warm_reset(&c, msg, sizeof(msg)), 0);
        CHECK_EQ(warm_writes(io, l0), 0);
        CHECK_EQ(io.mx_log.size(), 3);
        CHECK(io.mx_log.size() == 3 && only_f5(io.mx_log[2], false));
        CHECK(a8_state(&c)->basic);
        l0 = io.log.size();
        CHECK_EQ(boot_warm_reset(&c, msg, sizeof(msg)), 0);              // the change is taken: the next Reset is warm again
        CHECK_EQ(warm_writes(io, l0), 1);
        CHECK_EQ(io.mx_log.size(), 3);
        st->set(st->find("BASIC"), 0);                                   // On -> Off: cold start, F5 down before the release, up after 25 frames
        io.events.clear();
        l0 = io.log.size();
        CHECK_EQ(boot_warm_reset(&c, msg, sizeof(msg)), 0);
        CHECK_EQ(warm_writes(io, l0), 0);
        CHECK_EQ(io.mx_log.size(), 4);
        CHECK(io.mx_log.size() == 4 && only_f5(io.mx_log[3], true));
        CHECK(index_of(io.events, "F5 down") >= 0 && last_of(io.events, "mode_unreset") > index_of(io.events, "F5 down"));
        CHECK(!a8_state(&c)->basic);
    }
    DONE("test_atari_basic");
}
