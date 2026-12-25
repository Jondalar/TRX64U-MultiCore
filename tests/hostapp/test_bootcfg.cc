// Host test of the boot app's menu file (coreapp/src/bootcfg.cc).
#include "bootcfg.h"
#include <stdio.h>
#include <string.h>
#include <string>
#include <stdlib.h>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

int main()
{
    BootCfg c;
    bootcfg_init(&c);
    CHECK(c.boot == BOOT_AUTO && c.def == -1 && c.n == 0 && !c.last_path[0] && !c.last_cfg[0]);   // T290 D8: a new install is Auto
    CHECK(bootcfg_add(&c, "TRX64 (C64)", "/SD/cores/trx64.cor", "aa", 1234));
    CHECK(c.def == 0);                                              // the first entry becomes the default
    CHECK(bootcfg_add(&c, "VIC-20", "/Usb1/vc20.cor", "bb"));
    CHECK(!bootcfg_add(&c, "bad|name", "/x.cor", "cc"));
    CHECK(bootcfg_add(&c, "VIC-20 PAL", "/Usb1/vc20.cor", "dd") && c.n == 2 && !strcmp(c.e[1].name, "VIC-20") && !strcmp(c.e[1].hash, "dd"));   // T198 D17: the name stays
    bootcfg_move(&c, 0, +1);
    CHECK(!strcmp(c.e[1].name, "TRX64 (C64)") && c.def == 1);       // the default follows its entry
    char buf[2048];
    int n = bootcfg_format(&c, buf, sizeof(buf));
    CHECK(n > 0);
    BootCfg d;
    bootcfg_parse(&d, buf);
    CHECK(d.n == 2 && d.def == 1 && d.boot == BOOT_AUTO && !strcmp(d.e[0].path, "/Usb1/vc20.cor") && !strcmp(d.e[1].hash, "aa") && d.e[1].size == 1234 && d.e[0].size == 0);
    bootcfg_remove(&d, 1);
    CHECK(d.n == 1 && d.def == 0);
    // T101 S10: mtime and header digest survive a round trip; an older line (3 or 4 fields) reads as "never checked"
    CHECK(bootcfg_add(&c, "Checked", "/Usb1/chk.cor", "ee", 777, 0x58C12345u, 0xDEADBEEFu));
    n = bootcfg_format(&c, buf, sizeof(buf));
    bootcfg_parse(&d, buf);
    CHECK(d.n == 3 && d.e[2].size == 777 && d.e[2].mtime == 0x58C12345u && d.e[2].hdr == 0xDEADBEEFu && d.e[1].mtime == 0 && d.e[1].hdr == 0);
    bootcfg_parse(&d, "core=/a.cor|A|aa|10\ncore=/b.cor|B|bb\ncore=/c.cor|C|cc|20|99|0000abcd\n");
    CHECK(d.n == 3 && d.e[0].size == 10 && d.e[0].mtime == 0 && d.e[1].size == 0 && d.e[1].mtime == 0 && d.e[2].mtime == 99 && d.e[2].hdr == 0xabcd);
    CHECK(bootcfg_add(&d, "A again", "/a.cor", "a2", 11, 5, 6) && d.n == 3 && d.e[0].mtime == 5 && d.e[0].hdr == 6 && strcmp(d.e[0].name, "A again"));
    bootcfg_parse(&d, "# x\r\ncountdown=99\r\ndefault=7\r\ncore=/a|b|c\r\ngarbage\r\ncore=nodelims\r\n");
    CHECK(d.boot == BOOT_AUTO && d.def == -1 && d.n == 1 && !strcmp(d.e[0].name, "b"));
    bootcfg_parse(&d, "");
    CHECK(d.n == 0 && d.boot == BOOT_AUTO);          // no direct= line either: the old default, Auto
    // T105: the picture survives a round trip, and nonsense in the file is not a mode
    {
        BootCfg v;
        bootcfg_init(&v);
        v.vid_sys = 1; v.vid_hdmi = 4;
        char txt[4096];
        CHECK(bootcfg_format(&v, txt, sizeof(txt)) > 0);
        CHECK(strstr(txt, "video=1,4\n") != 0 && v.vid_av == 1);   // T265 D9: the A/V port is on (RGB) unless the file says 0 or 2; RGB is not written
        BootCfg w;
        bootcfg_init(&w);
        bootcfg_parse(&w, txt);
        CHECK(w.vid_sys == 1 && w.vid_hdmi == 4 && w.vid_av == 1);
        v.vid_av = 0;
        CHECK(bootcfg_format(&v, txt, sizeof(txt)) > 0 && strstr(txt, "video=1,4,0") != 0);
        bootcfg_init(&w);
        bootcfg_parse(&w, txt);
        CHECK(w.vid_sys == 1 && w.vid_hdmi == 4 && w.vid_av == 0);
        v.vid_av = 2;                                              // T259 P5: S-Video round trip; the text reader finds it too, and an absent line reads RGB
        CHECK(bootcfg_format(&v, txt, sizeof(txt)) > 0 && strstr(txt, "video=1,4,2") != 0);
        bootcfg_init(&w);
        bootcfg_parse(&w, txt);
        CHECK(w.vid_sys == 1 && w.vid_hdmi == 4 && w.vid_av == 2 && bootcfg_text_av(txt) == 2);
        CHECK(bootcfg_text_av("countdown=5\nvideo=-1,-1,0\ncore=a|b|c\n") == 0 && bootcfg_text_av("countdown=5\n") == 1 && bootcfg_text_av("video=1,4\n") == 1);
        // T259 D32: the colour system is a fourth field, written only when it is not Auto (then the A/V field is written too); an older file and an unknown value read Auto
        v.vid_av = 1; v.vid_avcol = 1;
        CHECK(bootcfg_format(&v, txt, sizeof(txt)) > 0 && strstr(txt, "video=1,4,1,1\n") != 0);
        bootcfg_init(&w);
        bootcfg_parse(&w, txt);
        CHECK(w.vid_sys == 1 && w.vid_hdmi == 4 && w.vid_av == 1 && w.vid_avcol == 1 && bootcfg_text_av(txt) == 1);
        v.vid_av = 0; v.vid_avcol = 2;
        CHECK(bootcfg_format(&v, txt, sizeof(txt)) > 0 && strstr(txt, "video=1,4,0,2\n") != 0);
        bootcfg_init(&w);
        bootcfg_parse(&w, txt);
        CHECK(w.vid_av == 0 && w.vid_avcol == 2);
        v.vid_av = 2; v.vid_avcol = 0;
        CHECK(bootcfg_format(&v, txt, sizeof(txt)) > 0 && strstr(txt, "video=1,4,2\n") != 0);
        bootcfg_init(&w);
        bootcfg_parse(&w, "video=1,4,2,9\n");
        CHECK(w.vid_av == 2 && w.vid_avcol == 0);
        bootcfg_parse(&w, "video=1,4,2\n");
        CHECK(w.vid_av == 2 && w.vid_avcol == 0);
        bootcfg_init(&w);
        bootcfg_parse(&w, "video=1,4\n");                         // a file of an older host: no third field, RGB on
        CHECK(w.vid_hdmi == 4 && w.vid_av == 1);
        bootcfg_parse(&w, "video=-1,-1,7\n");                      // not 0: on
        CHECK(w.vid_sys == -1 && w.vid_av == 1);
        bootcfg_init(&w);
        bootcfg_parse(&w, "video=9,99\n");
        CHECK(w.vid_sys == -1 && w.vid_hdmi == -1);
        bootcfg_init(&w);
        bootcfg_parse(&w, "video=0\n");                            // a system without a resolution
        CHECK(w.vid_sys == 0 && w.vid_hdmi == -1);
    }

    // T358 D10: the crash guard's mark is the file lib_attempt in the core's folder; a lib_attempt line an older core application left in boot.cfg is read and dropped,
    // and the host's own text never has it
    {
        BootCfg w;
        bootcfg_parse(&w, "direct=0\nlib_attempt=1\nvideo=1,4\n");
        CHECK(w.boot == BOOT_MENU && w.vid_sys == 1 && w.vid_hdmi == 4);
        char txt[4096];
        CHECK(bootcfg_format(&w, txt, sizeof(txt)) > 0);
        CHECK(strstr(txt, "lib_attempt") == 0 && strstr(txt, "video=1,4") != 0);
    }

    // T290 D8 S16: boot.cfg tells the behaviour by direct= alone; countdown= and autostart_s= are ignored, and boot= / last= lines in it are not read (they live in boot.state)
    {
        BootCfg o;
        bootcfg_parse(&o, "# TRX64 boot menu\ncountdown=7\nautostart_s=9\ndirect=1\ndefault=1\nvideo=1,2\n"
                          "core=/SD/cores/a.cor|Alpha|aa|10|99|0000abcd\ncore=/SD/cores/b.cor|Beta|bb|20|98|00001234\n");
        CHECK(o.boot == BOOT_AUTO && o.def == 1 && o.vid_sys == 1 && o.vid_hdmi == 2 && o.n == 2 && !o.last_path[0]);
        bootcfg_parse(&o, "countdown=5\ndirect=0\ndefault=0\n");
        CHECK(o.boot == BOOT_MENU);
        bootcfg_parse(&o, "countdown=0\ndirect=1\n");
        CHECK(o.boot == BOOT_AUTO);
        bootcfg_parse(&o, "direct=0\nboot=last\nlast=/SD/b.cor|x\n");                  // boot.cfg is not where boot= and last= live
        CHECK(o.boot == BOOT_MENU && !o.last_path[0]);
    }
    // T290 D8 S17: boot.cfg holds direct=1 for Auto and Last, direct=0 for Menu, countdown=0, no autostart_s, and neither boot= nor last=; boot.state holds those
    {
        BootCfg o, r;
        bootcfg_init(&o);
        char t1[4096], t2[4096];
        for (int b = 0; b < BOOT_BEHAVIOURS; b++) {
            CHECK(bootcfg_set_boot(&o, b) && bootcfg_format(&o, t1, sizeof(t1)) > 0);
            CHECK(strstr(t1, "countdown=0\n") && !strstr(t1, "autostart_s") && !strstr(t1, "boot=") && !strstr(t1, "last=") && strstr(t1, b == BOOT_MENU ? "direct=0\n" : "direct=1\n"));
            CHECK(bootstate_format(&o, t2, sizeof(t2), true) > 0 && !strcmp(t2, b == BOOT_AUTO ? "boot=auto\n" : b == BOOT_LAST ? "boot=last\n" : "boot=menu\n"));
            bootcfg_parse(&r, t1);
            CHECK(r.boot == (b == BOOT_MENU ? BOOT_MENU : BOOT_AUTO));              // without boot.state: Last reads as Auto (direct= knows no more)
            bootstate_apply(&r, t2);
            CHECK(r.boot == b);                                                         // with it: the behaviour as written
        }
        CHECK(!bootcfg_set_boot(&o, 3) && !bootcfg_set_boot(&o, -1) && o.boot == BOOT_MENU);
        CHECK(!strcmp(bootcfg_boot_name(BOOT_AUTO), "Auto") && !strcmp(bootcfg_boot_name(BOOT_LAST), "Last") && !strcmp(bootcfg_boot_name(BOOT_MENU), "Menu"));
        // boot.cfg -> boot.state -> back: Last and its record survive, and a rewrite of boot.cfg alone (a core application's) leaves them
        bootcfg_parse(&o, "direct=1\ndefault=1\nvideo=1,2\ncore=/SD/a.cor|Alpha|aa|10|99|0000abcd\ncore=/SD/b.cor|Beta|bb|20|98|00001234\n");
        bootstate_apply(&o, "boot=last\nlast=/SD/b.cor|nice\n");
        CHECK(o.boot == BOOT_LAST && !strcmp(o.last_path, "/SD/b.cor") && !strcmp(o.last_cfg, "nice") && bootcfg_last_index(&o) == 1);
        char st[BOOTSTATE_MAX];
        CHECK(bootstate_format(&o, st, sizeof(st), true) > 0 && !strcmp(st, "boot=last\nlast=/SD/b.cor|nice\n"));
        CHECK(bootstate_format(&o, t2, sizeof(t2), false) > 0 && !strstr(t2, "last="));
        CHECK(bootcfg_format(&o, t1, sizeof(t1)) > 0);
        bootcfg_parse(&r, t1);                                                          // the core application's round trip
        CHECK(bootcfg_format(&r, t2, sizeof(t2)) > 0 && !strcmp(t1, t2));
        bootstate_apply(&r, st);
        CHECK(r.boot == BOOT_LAST && bootcfg_last_index(&r) == 1 && !strcmp(r.last_cfg, "nice"));
        // boot.state against direct=: a state that contradicts it (a host from before changed the row) loses; the record is kept
        bootcfg_parse(&r, "direct=0\ncore=/SD/b.cor|Beta|bb\n");
        bootstate_apply(&r, "boot=last\nlast=/SD/b.cor|\n");
        CHECK(r.boot == BOOT_MENU && bootcfg_last_index(&r) == 0);
        bootcfg_parse(&r, "direct=1\n");
        bootstate_apply(&r, "boot=menu\n");
        CHECK(r.boot == BOOT_AUTO);
        bootstate_apply(&r, "boot=bogus\nlast=nobar\nlast=/a|a/b\n");        // nonsense changes nothing but a refused config name
        CHECK(r.boot == BOOT_AUTO && !r.last_cfg[0]);
        bootstate_apply(&r, "");
        CHECK(r.boot == BOOT_AUTO);
    }
    // T290 D8 S10, S12: the record of the core started last: only an entry's path, written only when it differs, a name that is not an entry is gone
    {
        BootCfg o;
        bootcfg_init(&o);
        CHECK(bootcfg_last_index(&o) == -1);                                             // nothing recorded: no core
        CHECK(bootcfg_add(&o, "A", "/SD/a.cor", "aa") && bootcfg_add(&o, "B", "/SD/b.cor", "bb"));
        char t1[1024];
        CHECK(bootstate_format(&o, t1, sizeof(t1), true) > 0 && !strstr(t1, "last="));  // no record: no line
        CHECK(bootcfg_set_last(&o, "/SD/b.cor", "x") && bootcfg_last_index(&o) == 1 && !strcmp(o.last_cfg, "x"));
        CHECK(!bootcfg_set_last(&o, "/SD/b.cor", "x"));                                  // the same record: nothing to write
        CHECK(bootcfg_set_last(&o, "/SD/b.cor", ""));                                    // the same core with no config is another record
        CHECK(bootstate_format(&o, t1, sizeof(t1), true) > 0 && strstr(t1, "last=/SD/b.cor|\n"));
        BootCfg r;
        bootcfg_parse(&r, "core=/SD/a.cor|A|aa\ncore=/SD/b.cor|B|bb\n");
        bootstate_apply(&r, t1);
        CHECK(bootcfg_last_index(&r) == 1 && !r.last_cfg[0]);                            // "no config" survives the file
        CHECK(!bootcfg_set_last(&o, "/SD/zzz.cor", "") && !bootcfg_set_last(&o, "", "") && !bootcfg_set_last(&o, "/a|b", "") && bootcfg_last_index(&o) == 1);   // not an entry, empty, '|'
        CHECK(bootcfg_set_last(&o, "/SD/a.cor", "@p.txp") && !strcmp(o.last_cfg, "@p.txp"));   // a patch is recorded as its name
        bootcfg_remove(&o, 0);                                                           // the recorded core leaves the menu: Last has no core
        CHECK(bootcfg_last_index(&o) == -1);
        bootcfg_parse(&r, "");
        bootstate_apply(&r, "last=/SD/c.cor|x\n");                                       // a record with no entries: no core
        CHECK(bootcfg_last_index(&r) == -1);
    }
    // T139: rename keeps order, default and every other field of the entry; refusals change nothing
    {
        BootCfg c;
        bootcfg_init(&c);
        CHECK(bootcfg_add(&c, "One", "/a.cor", "h1", 11, 22, 33) && bootcfg_add(&c, "Two", "/b.cor", "h2", 44, 55, 66) && bootcfg_add(&c, "Three", "/c.cor", "h3"));
        c.def = 1;
        CHECK(bootcfg_rename(&c, 1, "Two renamed"));
        CHECK(!strcmp(c.e[1].name, "Two renamed") && !strcmp(c.e[0].name, "One") && !strcmp(c.e[2].name, "Three") && c.def == 1 && c.n == 3);
        CHECK(!strcmp(c.e[1].path, "/b.cor") && !strcmp(c.e[1].hash, "h2") && c.e[1].size == 44 && c.e[1].mtime == 55 && c.e[1].hdr == 66);
        CHECK(!bootcfg_rename(&c, 1, "") && !bootcfg_rename(&c, 1, "   ") && !strcmp(c.e[1].name, "Two renamed"));
        CHECK(!bootcfg_rename(&c, 1, "a|b") && !bootcfg_rename(&c, 1, "a\nb") && !strcmp(c.e[1].name, "Two renamed"));
        CHECK(!bootcfg_rename(&c, 3, "x") && !bootcfg_rename(&c, -1, "x"));
        char n47[48], n48[49];
        memset(n47, 'x', 47); n47[47] = 0;
        memset(n48, 'y', 48); n48[48] = 0;
        CHECK(bootcfg_rename(&c, 0, n47) && !strcmp(c.e[0].name, n47));              // 47 characters fit
        CHECK(!bootcfg_rename(&c, 0, n48) && !strcmp(c.e[0].name, n47));             // 48 do not, and the entry keeps its name
        char txt[4096];
        CHECK(bootcfg_format(&c, txt, sizeof(txt)) > 0);
        BootCfg d;
        bootcfg_parse(&d, txt);                                                      // "read back": the file holds the new name
        CHECK(d.n == 3 && !strcmp(d.e[1].name, "Two renamed") && d.def == 1 && !strcmp(d.e[0].name, n47) && d.e[1].mtime == 55);
    }

    // T347 D1, D2: settings and list in two texts; a reader of 32 entries (the core application's) takes no more than 32 and has the settings
    {
        static BootCfg e, f, g;
        bootcfg_init(&e);
        for (int i = 0; i < 40; i++) { char nm[16], pa[32]; snprintf(nm, sizeof(nm), "N%d", i); snprintf(pa, sizeof(pa), "/SD/c%d.cor", i); bootcfg_add(&e, nm, pa, "", 1, 2, 3); }
        e.def = 7; e.vid_av = 2; e.boot = BOOT_MENU;
        static char st[512], li[BOOT_LIST_TEXT_MAX];
        int sn = bootcfg_format_settings(&e, st, sizeof(st)), ln = bootcfg_format_list(&e, li, sizeof(li));
        CHECK(sn > 0 && sn < 200 && !strstr(st, "core=") && strstr(st, "default=-1\n") && strstr(st, "direct=0\n") && !strstr(st, "lib_attempt"));
        CHECK(ln > 0 && !strstr(li, "direct=") && !strstr(li, "video=") && strstr(li, "default=7\n"));
        bootcfg_parse(&f, st);
        CHECK(f.n == 0 && f.def == -1 && f.vid_av == 2 && f.boot == BOOT_MENU && bootcfg_text_av(st) == 2);
        {   // review: the list's last line proves it whole; a text cut anywhere is not whole
            int proven = -1;
            CHECK(bootcfg_list_complete(li, &proven) && proven == 40 && strstr(li, "end=40\n") == li + ln - 7 && !bootcfg_list_complete(st));
            bool any_whole = false;
            for (int cutat = 0; cutat < ln - 1; cutat++) {
                std::string part(li, cutat);
                any_whole = any_whole || bootcfg_list_complete(part.c_str());
            }
            CHECK(!any_whole);
        }
        bootcfg_parse_list(&f, li);
        CHECK(f.n == 40 && f.def == 7 && f.vid_av == 2 && f.boot == BOOT_MENU && !strcmp(f.e[39].name, "N39") && f.e[39].mtime == 2 && f.e[39].hdr == 3);
        char all[BOOT_LIST_TEXT_MAX];
        CHECK(bootcfg_format(&e, all, sizeof(all)) > 0 && strstr(all, "core=/SD/c39.cor") && strstr(all, "default=7\n"));
        BootCfg *s32 = (BootCfg *)calloc(1, offsetof(BootCfg, e) + BOOT_CORE_MAX * sizeof(BootEntry));      // a BootCfg of 32 entries is that long (libguard.cc)
        bootcfg_parse(s32, all, BOOT_CORE_MAX);
        CHECK(s32->n == BOOT_CORE_MAX && s32->cap == BOOT_CORE_MAX && s32->def == 7 && s32->vid_av == 2 && !strcmp(s32->e[31].name, "N31"));
        CHECK(!bootcfg_add(s32, "x", "/SD/x.cor", "") && s32->n == BOOT_CORE_MAX);                           // the 33rd of a small object is refused
        bootcfg_parse(s32, st, BOOT_CORE_MAX);
        CHECK(s32->n == 0 && s32->vid_av == 2);
        free(s32);
        for (int i = 40; i < BOOT_MAX; i++) { char nm[16], pa[32]; snprintf(nm, sizeof(nm), "N%d", i); snprintf(pa, sizeof(pa), "/SD/c%d.cor", i); CHECK(bootcfg_add(&e, nm, pa, "", 1, 2, 3)); }
        CHECK(!bootcfg_add(&e, "more", "/SD/more.cor", "") && e.n == BOOT_MAX && BOOT_MAX == 256);
        CHECK(bootcfg_format_list(&e, li, sizeof(li)) > 0);
        bootcfg_init(&g);
        bootcfg_parse_list(&g, li);
        CHECK(g.n == 256 && !strcmp(g.e[255].name, "N255"));
    }

    // T358 review F4 (D16): a path of 95 characters fits, one of 96 is refused whole (it used to be cut to 95: another file), a line that carries one is dropped, last= too
    {
        BootCfg d;
        bootcfg_init(&d);
        std::string p95 = "/SD/Part2/" + std::string(95 - 10 - 4, 'p') + ".cor", p96 = p95.substr(0, p95.size() - 4) + "x.cor";
        CHECK(p95.size() == 95 && p96.size() == 96 && bootcfg_path_fits(p95.c_str()) && !bootcfg_path_fits(p96.c_str()) && BOOT_PATH_MAX == 95);
        CHECK(bootcfg_add(&d, "Deep", p95.c_str(), "aa", 1) && d.n == 1 && !strcmp(d.e[0].path, p95.c_str()));
        CHECK(!bootcfg_add(&d, "Deeper", p96.c_str(), "bb", 1) && d.n == 1);
        BootCfg g;
        bootcfg_init(&g);
        std::string text = "boot=menu\nlast=" + p96 + "|\ncore=" + p96 + "|Deeper|bb|1|0|0\ncore=" + p95 + "|Deep|aa|1|0|0\n";
        bootcfg_parse(&g, text.c_str());
        CHECK(g.n == 1 && !strcmp(g.e[0].path, p95.c_str()) && !g.last_path[0]);
        text = "last=" + p96 + "|\n";
        bootstate_apply(&g, text.c_str());
        CHECK(!g.last_path[0]);                                  // boot.state's last= with a path that does not fit is not taken (it was cut)
        text = "last=" + p95 + "|\n";
        bootstate_apply(&g, text.c_str());
        CHECK(!strcmp(g.last_path, p95.c_str()));
    }

    printf(fails ? "FAILED %d\n" : "test_bootcfg: all ok\n", fails);
    return fails != 0;
}
