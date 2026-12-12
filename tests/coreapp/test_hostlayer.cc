// T294 D7, D8: the core application's host layer over /Flash/trx/host.cfg (HostCfgLayer, hostshare.h) and the fallback start (settings_start SS_FALLBACK),
// over the fake medium, with the function run.cc calls. Happy path only (coordinator brief, 2026-12-12).
#include <string>
#include "check.h"
#include "fakes.h"
#include "settings.h"
#include "hostshare.h"

static const char *const SYS[] = { "PAL", "NTSC", "PAL-60", "NTSC-50" };
static const char *const ONOFF[] = { "Off", "On" };
static Setting items[2];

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
    {   // S12 / S13 (D8): a saved PAL and a persisted mount; the fallback start runs the host's PAL-60 with no medium and leaves the .cfg as it was;
        // the next normal start has PAL and the mount again
        FakeFs fs;
        fs.put_text(HOSTSHARE_CFG_PATH, HOSTCFG);
        const std::string saved = "[C128]\nSystem Mode=PAL\nPersist medium mounts=On\nMount Drive A=/SD/games/disk.d64\n";
        fs.put_text(CFG, saved);
        HostCfgLayer hl(&fs);
        {
            Settings s(items, 2, "C128", &fs, CFG, &hl);
            settings_start(&s, SS_FALLBACK);
            CHECK_STR(SYS[sysval(s)], "PAL-60");
            char m[200] = "";
            CHECK(!s.mount_get("Mount Drive A", m, sizeof(m)));
            CHECK(s.set(s.find("System Mode"), 1));                // a change in this run runs, the .cfg keeps what it holds
            CHECK_EQ(sysval(s), 1);
            CHECK(s.safe());
            printf("fallback start: System Mode %s, mount \"%s\"\n", SYS[sysval(s)], m);
        }
        CHECK_EQ(fs.writes, 0);
        char back[256];
        int n = fs.load(CFG, back, sizeof(back));
        CHECK(n == (int)saved.size() && !memcmp(back, saved.data(), saved.size()));
        {
            Settings s(items, 2, "C128", &fs, CFG, &hl);
            settings_start(&s, SS_NORMAL);
            CHECK_STR(SYS[sysval(s)], "PAL");
            char m[200] = "";
            CHECK(s.mount_get("Mount Drive A", m, sizeof(m)));
            CHECK_STR(m, "/SD/games/disk.d64");
            printf("next start: System Mode %s, mount \"%s\"\n", SYS[sysval(s)], m);
        }
    }
    {   // review B1: in the fallback start the person sets System Mode = PAL-60 and saves on purpose ("Save to flash"): the .cfg gets the new value, and every
        // item, pad map and mount the run did not change is still there; in the run itself value() never read them. A later change after the save merges too.
        FakeFs fs;
        fs.put_text(HOSTSHARE_CFG_PATH, "[Video]\nSystem=NTSC 60 Hz\n");
        fs.put_text(CFG, "[C128]\nSystem Mode=PAL\nPersist medium mounts=Off\nPad 1 map=abc\nMount Drive A=/SD/games/disk.d64\n");
        HostCfgLayer hl(&fs);
        {
            Settings s(items, 2, "C128", &fs, CFG, &hl);
            settings_start(&s, SS_FALLBACK);
            CHECK_STR(SYS[sysval(s)], "NTSC");                                  // the host's
            CHECK_STR(ONOFF[s.value(s.find("Persist medium mounts"))], "On");    // the record's default, not the saved Off
            CHECK(s.set(s.find("System Mode"), 2));
            CHECK_EQ(fs.writes, 0);                                             // safe mode: the change runs, nothing written
            CHECK(s.save());
            CHECK_STR(ONOFF[s.value(s.find("Persist medium mounts"))], "On");    // the save did not bring the shadow into the run
            char m[200] = "";
            CHECK(!s.mount_get("Mount Drive A", m, sizeof(m)));
            CHECK(s.extra_set("Pad 2 map", "xyz"));                              // after the save a change is written at once, merged as well
        }
        printf("fallback, PAL-60, save:\n%s", fs.text(CFG).c_str());
        {
            Settings s(items, 2, "C128", &fs, CFG, &hl);
            settings_start(&s, SS_NORMAL);
            CHECK_STR(SYS[sysval(s)], "PAL-60");
            CHECK_STR(ONOFF[s.value(s.find("Persist medium mounts"))], "Off");
            CHECK_EQ(s.layer(s.find("Persist medium mounts")), Settings::L_CORE);
            char v[200] = "";
            CHECK(s.extra_get("Pad 1 map", v, sizeof(v)));
            CHECK_STR(v, "abc");
            CHECK(s.extra_get("Pad 2 map", v, sizeof(v)));
            CHECK_STR(v, "xyz");
            CHECK(s.mount_get("Mount Drive A", v, sizeof(v)));
            CHECK_STR(v, "/SD/games/disk.d64");
        }
    }
    {   // review B1: a mount the fallback run sets and removes again is gone from the file; one it never touched stays
        FakeFs fs;
        fs.put_text(CFG, "[C128]\nMount Drive A=/SD/a.d64\nMount Drive B=/SD/b.d64\n");
        Settings s(items, 2, "C128", &fs, CFG, 0);
        settings_start(&s, SS_FALLBACK);
        CHECK(s.save());
        CHECK(s.mount_put("Mount Drive A", "/SD/new.d64"));
        CHECK(s.mount_put("Mount Drive A", 0));
        std::string t = fs.text(CFG);
        CHECK(t.find("Drive A") == std::string::npos);
        CHECK(t.find("Mount Drive B=/SD/b.d64") != std::string::npos);
    }
    DONE("test_hostlayer");
}
