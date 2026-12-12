// T294 D7, D8: the core application's host layer over /Flash/trx/host.cfg (HostCfgLayer, hostshare.h) and the fallback start (settings_start SS_FALLBACK,
// then picture_safe), over the fake medium, with the functions run.cc calls. Happy path only (coordinator brief, 2026-12-12).
#include <string>
#include "check.h"
#include "fakes.h"
#include "settings.h"
#include "hostshare.h"
#include "picture.h"
#include "videomode.h"

static const char *const SYS[] = { "PAL", "NTSC", "PAL-60", "NTSC-50" };
static const char *const ONOFF[] = { "Off", "On" };
static const char *const SCALE[] = { "Integer", "Fit", "Fill" };              // VID_SCALE_*
static Setting items[3];

static void items_init(void)
{
    memset(items, 0, sizeof(items));
    items[0].key = "System Mode";
    items[0].values = SYS;
    items[0].nvalues = 4;
    items[0].def = 0;                                          // PAL, as the C128's record
    items[1].key = "Persist medium mounts";
    items[1].values = ONOFF;
    items[1].nvalues = 2;
    items[1].def = 1;
    items[2].key = SCALE_KEY;
    items[2].apply = SCALE_OP;
    items[2].values = SCALE;
    items[2].nvalues = VID_SCALE_COUNT;
    items[2].def = VID_SCALE_FIT;                              // the VIC path's default; the fallback start overrides it with Integer (picture_safe)
}

// What run.cc does after settings_start(SS_FALLBACK): picture_safe's overrides for this start
static int fallback_start(Settings &s)
{
    static CoreDesc d;
    static CoreCtx c;
    memset(&d, 0, sizeof(d));
    memset(&c, 0, sizeof(c));
    d.settings = items;
    d.nsettings = 3;
    c.desc = &d;
    c.settings = &s;
    return picture_safe(&c);
}

static const char *HOSTCFG = "[Video]\nMode=From the screen\nSystem=PAL 60 Hz\n\n[Setup]\nWizard=Shown\n";
static const char *CFG = "/SD/cores/c128/c128.cfg";

static int sysval(Settings &s) { return s.value(s.find("System Mode")); }

int main()
{
    items_init();
    {   // a core without a .cfg takes the host's PAL-60; its layer is the host's
        FakeFs fs;
        fs.put_text(HOSTSHARE_CFG_PATH, HOSTCFG);
        HostCfgLayer hl(&fs);
        Settings s(items, 2, "C128", &fs, CFG, &hl);
        settings_start(&s, SS_NORMAL);
        CHECK_STR(SYS[sysval(s)], "PAL-60");
        CHECK_EQ(s.layer(s.find("System Mode")), Settings::L_HOST);
        char v[40];
        CHECK(!hl.get("C128", "Persist medium mounts", v, sizeof(v)));     // a key the host does not have gives nothing
        CHECK_EQ(s.layer(s.find("Persist medium mounts")), Settings::L_DEFAULT);
        printf("no .cfg: System Mode %s (host layer)\n", SYS[sysval(s)]);
    }
    {   // a core with its own saved PAL keeps it
        FakeFs fs;
        fs.put_text(HOSTSHARE_CFG_PATH, HOSTCFG);
        fs.put_text(CFG, "[C128]\nSystem Mode=PAL\n");
        HostCfgLayer hl(&fs);
        Settings s(items, 2, "C128", &fs, CFG, &hl);
        settings_start(&s, SS_NORMAL);
        CHECK_STR(SYS[sysval(s)], "PAL");
        CHECK_EQ(s.layer(s.find("System Mode")), Settings::L_CORE);
    }
    {   // a host value the row maps to nothing gives nothing: the record's default
        FakeFs fs;
        fs.put_text(HOSTSHARE_CFG_PATH, "[Video]\nSystem=SECAM\n");
        HostCfgLayer hl(&fs);
        Settings s(items, 2, "C128", &fs, CFG, &hl);
        settings_start(&s, SS_NORMAL);
        CHECK_EQ(s.layer(s.find("System Mode")), Settings::L_DEFAULT);
    }
    {   // S12 / S13 (D8): a saved PAL, a saved Scale and a persisted mount; the fallback start as run.cc makes it (settings_start, then picture_safe) runs the
        // host's PAL-60, Scale Integer and no medium, and writes nothing by itself; the next normal start has PAL, its Scale and the mount again
        FakeFs fs;
        fs.put_text(HOSTSHARE_CFG_PATH, HOSTCFG);
        const std::string saved = "[C128]\nSystem Mode=PAL\nPersist medium mounts=On\nScale=Fill\nMount Drive A=/SD/games/disk.d64\n";
        fs.put_text(CFG, saved);
        HostCfgLayer hl(&fs);
        {
            Settings s(items, 3, "C128", &fs, CFG, &hl);
            settings_start(&s, SS_FALLBACK);
            CHECK_EQ(fallback_start(s), 1);                         // Scale, the one picture item here
            CHECK_STR(SYS[sysval(s)], "PAL-60");
            CHECK_STR(SCALE[s.value(s.find("Scale"))], "Integer");
            char m[200] = "";
            CHECK(!s.mount_get("Mount Drive A", m, sizeof(m)));
            CHECK(!s.safe() && s.fallback());
            CHECK_EQ(fs.writes, 0);                                 // the start wrote nothing
            printf("fallback start: System Mode %s, Scale %s, mount \"%s\", %d writes\n", SYS[sysval(s)], SCALE[s.value(s.find("Scale"))], m, fs.writes);
        }
        CHECK_EQ(fs.writes, 0);
        char back[256];
        int n = fs.load(CFG, back, sizeof(back));
        CHECK(n == (int)saved.size() && !memcmp(back, saved.data(), saved.size()));
        {
            Settings s(items, 3, "C128", &fs, CFG, &hl);
            settings_start(&s, SS_NORMAL);
            CHECK_STR(SYS[sysval(s)], "PAL");
            CHECK_STR(SCALE[s.value(s.find("Scale"))], "Fill");
            char m[200] = "";
            CHECK(s.mount_get("Mount Drive A", m, sizeof(m)));
            CHECK_STR(m, "/SD/games/disk.d64");
            printf("next start: System Mode %s, Scale %s, mount \"%s\"\n", SYS[sysval(s)], SCALE[s.value(s.find("Scale"))], m);
        }
    }
    {   // S16 (D8, review B1): in the fallback start the person sets System Mode = PAL-60: it is written at once, and every item, pad map and mount the run did
        // not change is still in the .cfg; the start's Scale Integer is not written; in the run itself value() never read the .cfg. A second change merges too.
        FakeFs fs;
        fs.put_text(HOSTSHARE_CFG_PATH, "[Video]\nSystem=NTSC 60 Hz\n");
        fs.put_text(CFG, "[C128]\nSystem Mode=PAL\nPersist medium mounts=Off\nScale=Fill\nPad 1 map=abc\nMount Drive A=/SD/games/disk.d64\n");
        HostCfgLayer hl(&fs);
        {
            Settings s(items, 3, "C128", &fs, CFG, &hl);
            settings_start(&s, SS_FALLBACK);
            fallback_start(s);
            CHECK_EQ(fs.writes, 0);
            CHECK_STR(SYS[sysval(s)], "NTSC");                                  // the host's
            CHECK_STR(ONOFF[s.value(s.find("Persist medium mounts"))], "On");    // the record's default, not the saved Off
            CHECK(s.set(s.find("System Mode"), 2));
            CHECK_EQ(fs.writes, 1);                                             // the person's change: written at once
            CHECK_STR(ONOFF[s.value(s.find("Persist medium mounts"))], "On");    // the write did not bring the shadow into the run
            CHECK_STR(SCALE[s.value(s.find("Scale"))], "Integer");               // the start's override holds for the run
            char m[200] = "";
            CHECK(!s.mount_get("Mount Drive A", m, sizeof(m)));
            CHECK(s.extra_set("Pad 2 map", "xyz"));                              // a second change, merged as well
            CHECK_EQ(fs.writes, 2);
        }
        const std::string t = fs.text(CFG);
        printf("fallback, PAL-60 set:\n%s", t.c_str());
        CHECK(t.find("Scale=Integer") == std::string::npos);
        {
            Settings s(items, 3, "C128", &fs, CFG, &hl);
            settings_start(&s, SS_NORMAL);
            CHECK_STR(SYS[sysval(s)], "PAL-60");
            CHECK_STR(ONOFF[s.value(s.find("Persist medium mounts"))], "Off");
            CHECK_EQ(s.layer(s.find("Persist medium mounts")), Settings::L_CORE);
            CHECK_STR(SCALE[s.value(s.find("Scale"))], "Fill");
            char v[200] = "";
            CHECK(s.extra_get("Pad 1 map", v, sizeof(v)));
            CHECK_STR(v, "abc");
            CHECK(s.extra_get("Pad 2 map", v, sizeof(v)));
            CHECK_STR(v, "xyz");
            CHECK(s.mount_get("Mount Drive A", v, sizeof(v)));
            CHECK_STR(v, "/SD/games/disk.d64");
            printf("next start: System Mode %s, Scale %s, mount \"%s\"\n", SYS[sysval(s)], SCALE[s.value(s.find("Scale"))], v);
        }
    }
    {   // review B1: a mount the fallback run sets and removes again is gone from the file; one it never touched stays
        FakeFs fs;
        fs.put_text(CFG, "[C128]\nMount Drive A=/SD/a.d64\nMount Drive B=/SD/b.d64\n");
        Settings s(items, 2, "C128", &fs, CFG, 0);
        settings_start(&s, SS_FALLBACK);
        CHECK_EQ(fs.writes, 0);
        CHECK(s.mount_put("Mount Drive A", "/SD/new.d64"));
        CHECK(s.mount_put("Mount Drive A", 0));
        CHECK_EQ(fs.writes, 2);
        std::string t = fs.text(CFG);
        CHECK(t.find("Drive A") == std::string::npos);
        CHECK(t.find("Mount Drive B=/SD/b.d64") != std::string::npos);
    }
    {   // D8: a .cfg that could not be read at the fallback start is never written: the change runs, the file stays as it was
        FakeFs fs;
        const std::string saved = "[C128]\nSystem Mode=PAL\n";
        fs.put_text(CFG, saved);
        fs.fail_loads = 1;
        Settings s(items, 2, "C128", &fs, CFG, 0);
        settings_start(&s, SS_FALLBACK);
        CHECK(!s.set(s.find("System Mode"), 1));
        CHECK_EQ(sysval(s), 1);
        CHECK_EQ(fs.writes, 0);
        CHECK(fs.text(CFG) == saved);
    }
    {   // D19 (the known limit of D8): the fallback start keeps the .cfg's Seen EDID (T288 D5) in memory; a picture question answered in that run adds this screen
        // and the write keeps the other screens' tokens (and, through the shadow, the saved System Mode)
        FakeFs fs;
        fs.put_text(CFG, "[C128]\nSystem Mode=NTSC\nSeen EDID=11111111/50 22222222/60\n");
        static CoreDesc d;
        memset(&d, 0, sizeof(d));
        d.store = "C128";
        d.settings = items;
        d.nsettings = 2;                                                   // System Mode and Persist; the VIC path adds Picture and Scale
        PictureEnv env;
        memset(&env, 0, sizeof(env));
        env.mask = 0x0FC0;                                                 // a screen with 60 Hz rows only (rows 6-11)
        env.edid_id = 0x33333333u;
        env.gateware = true;
        env.vic_scale = true;
        env.sys = VID_SYS_PAL50;
        static Setting merged[SETTINGS_MAX];
        static CoreDesc ext;
        CHECK(!picture_extend(&d, &ext, merged, &env));
        Settings s(ext.settings, ext.nsettings, "C128", &fs, CFG, 0);
        settings_start(&s, SS_FALLBACK);
        FakeIo io;
        PxRec px;
        Video vid(ext.video, &px, &io);
        CoreCtx c;
        memset(&c, 0, sizeof(c));
        c.desc = &ext;
        c.io = &io;
        c.fs = &fs;
        c.settings = &s;
        c.video = &vid;
        picture_safe(&c);
        char v[80] = "";
        CHECK(s.extra_get("Seen EDID", v, sizeof(v)));
        CHECK_STR(v, "11111111/50 22222222/60");
        CHECK_STR(SYS[sysval(s)], "PAL");                                  // no host layer: the record's default, not the saved NTSC
        CHECK_EQ(fs.writes, 0);
        // the person picks 1280 x 720 in the core's menu: PAL's 50 Hz on a screen with 60 Hz rows only asks, with the hint; a key keeps it and stores this screen
        video_current = video_pack(VID_SYS_NTSC60, VID_HDMI_1080P);
        const int pi = picture_index(&ext);
        CHECK(s.set(pi, 3));
        picture_apply(&c, 3);
        CHECK(picture_confirm_pending());
        CHECK_EQ(picture_confirm_hint_hz(), 50);
        picture_confirm_key();
        const std::string t = fs.text(CFG);
        printf("fallback, a picture question answered:\n%s", t.c_str());
        CHECK(t.find("Seen EDID=11111111/50 22222222/60 33333333/50\n") != std::string::npos);
        CHECK(t.find("System Mode=NTSC\n") != std::string::npos);
    }
    {   // T228 R21 as it was: the RESTORE start reads nothing and writes nothing; a change runs, the .cfg stays
        FakeFs fs;
        const std::string saved = "[C128]\nSystem Mode=PAL-60\nMount Drive A=/SD/a.d64\n";
        fs.put_text(CFG, saved);
        Settings s(items, 2, "C128", &fs, CFG, 0);
        settings_start(&s, SS_RESTORE);
        CHECK(s.safe() && !s.fallback());
        CHECK_STR(SYS[sysval(s)], "PAL");                                       // the default, the .cfg not read
        CHECK(s.set(s.find("System Mode"), 1));
        CHECK(s.mount_put("Mount Drive B", "/SD/b.d64"));
        CHECK_EQ(fs.writes, 0);
        CHECK(fs.text(CFG) == saved);
        printf("restore start: System Mode %s, %d writes\n", SYS[sysval(s)], fs.writes);
    }
    DONE("test_hostlayer");
}
