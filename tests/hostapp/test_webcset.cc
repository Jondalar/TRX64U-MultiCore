// T360 E: the settings editor's engine (host/app/lib/host_core_webcset.cc) against the description record of a real core (tests/coreapp/golden/vc20/desc.toml compiled by
// tools/descrec.py, read by the SDK's descrec_parse): the rows, the choices, what the page may edit and why not, the written values, and everything else of the file kept.
// usage: test_webcset <record file>
#include "host_core_webcset.h"
#include "host_core_setov.h"
#include "keyboard.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>
#include <string>

static int checks, fails;
DescRecord *g_test_desc;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

int main(int argc, char **argv)
{
    FILE *f = argc > 1 ? fopen(argv[1], "rb") : 0;
    if (!f) {
        printf("usage: test_webcset <record>\n");
        return 2;
    }
    std::vector<unsigned char> rec(1 << 17);
    const size_t n = fread(rec.data(), 1, rec.size(), f);
    fclose(f);
    DescRecord *d = new DescRecord;
    char why[160];
    CHECK(descrec_parse(rec.data(), (uint32_t)n, d, why, sizeof(why)) == 0);
    printf("  record %zu bytes, %d settings\n", n, d->ncsettings);
    CHECK(d->ncsettings == 10);

    // the saved state of a file that has some of the values, a mount line, an unknown key and a comment
    const char *file = "# a comment\n[VIC-20 Settings]\nSystem Mode=NTSC\nJiffyDOS = On\nDrive Bus ID=9\nUnknown Key=kept\nMount D1=/SD/x.d64\n\n[Other]\nSystem Mode=nope\n";
    int len = (int)strlen(file);
    WebCsetVal val[16];
    CHECK(webcset_values(*d, file, len, val) == 10);
    int ksys = -1, kmem = -1, kdrv = -1, nsaved = 0;
    for (int i = 0; i < d->ncsettings; i++) {
        nsaved += val[i].saved;
        ksys = d->csettings[i].key && !strcmp(d->csettings[i].key, "System Mode") ? i : ksys;
        kmem = d->csettings[i].key && !strcmp(d->csettings[i].key, "Memory Expansion (at next reset)") ? i : kmem;
        kdrv = d->csettings[i].key && !strcmp(d->csettings[i].key, "Drive Bus ID") ? i : kdrv;
    }
    CHECK(ksys >= 0 && val[ksys].saved && val[ksys].cur == 1);                                    // NTSC is the second value
    CHECK(kmem >= 0 && !val[kmem].saved && val[kmem].cur == d->csettings[kmem].def);               // not in the file: the record's default
    CHECK(nsaved == 3);                                                                            // System Mode, JiffyDOS, Drive Bus ID: not the [Other] section's, not the unknown key
    char shown[120];
    webcset_show(d->csettings[ksys], val[ksys], shown, sizeof(shown));
    CHECK(!strcmp(shown, d->csettings[ksys].values[1]));
    CHECK(d->csettings[kmem].label && strcmp(d->csettings[kmem].label, d->csettings[kmem].key));   // the label, the key stays what the file names
    CHECK(strstr(webcset_note(d->csettings[kmem], 0), "next reset"));                              // when it takes effect
    CHECK(strstr(webcset_note(d->csettings[ksys], 0), "System"));                                  // System Mode is the host's System too (hostshare)
    CHECK(!strcmp(webcset_note(d->csettings[ksys], "No settings in this one."), "No settings in this one."));   // the whole list read only (a config of the old media kind)
    // a value the record does not list stays as it stands (cur -1), the file's text is shown
    const char *odd = "[VIC-20 Settings]\nDrive Bus ID=77\n";
    CHECK(webcset_values(*d, odd, (int)strlen(odd), val) == 10 && val[kdrv].cur == -1 && val[kdrv].saved);
    webcset_show(d->csettings[kdrv], val[kdrv], shown, sizeof(shown));
    CHECK(!strcmp(shown, "77"));
    // no file yet: every row shows its default
    CHECK(webcset_values(*d, 0, 0, val) == 10);
    nsaved = 0;
    for (int i = 0; i < 10; i++) nsaved += val[i].saved;
    CHECK(nsaved == 0 && val[kdrv].cur == d->csettings[kdrv].def);

    // webcset_set: a choice is written as the record spells it, the rest of the file stays
    char *text = (char *)malloc(len + 400);
    memcpy(text, file, len + 1);
    int l = len;
    const char *w = "";
    CHECK(webcset_set(*d, text, &l, len + 400, "Drive Bus ID", "11", &w) == 0);
    CHECK(strstr(text, "Drive Bus ID=11") && !strstr(text, "Drive Bus ID=9"));
    CHECK(strstr(text, "# a comment") && strstr(text, "Unknown Key=kept") && strstr(text, "Mount D1=/SD/x.d64") && strstr(text, "[Other]\nSystem Mode=nope"));
    CHECK(webcset_set(*d, text, &l, len + 400, "JiffyDOS", "off", &w) == 0 && strstr(text, "JiffyDOS=Off"));      // the label is found without case and written as the record has it
    CHECK(webcset_set(*d, text, &l, len + 400, "Disk swap delay", "300 ms", &w) == 0 && strstr(text, "[VIC-20 Settings]") && strstr(text, "Disk swap delay=300 ms"));   // a key the file lacks is added to the store
    CHECK(webcset_set(*d, text, &l, len + 400, "Drive Bus ID", "12", &w) == 400 && w[0]);                         // not one of the choices
    CHECK(strstr(text, "Drive Bus ID=11"));                                                                       // and nothing changed
    CHECK(webcset_set(*d, text, &l, len + 400, "No Such Key", "x", &w) == 404);
    CHECK(webcset_set(*d, text, &l, len + 400, "drive bus id", "9", &w) == 404);                                  // the key is the record's own spelling
    char tiny[64] = "[VIC-20 Settings]\n";
    int tl = (int)strlen(tiny);
    CHECK(webcset_set(*d, tiny, &tl, 20, "Disk swap delay", "300 ms", &w) == 413 && !strcmp(tiny, "[VIC-20 Settings]\n"));
    // the value read back
    char v[64];
    CHECK(webcset_value(*d, text, l, "Drive Bus ID", v, sizeof(v)) && !strcmp(v, "11"));
    CHECK(!webcset_value(*d, text, l, "Extra RAM", v, sizeof(v)) && !v[0]);

    // the rules of a setting the page may not edit (descriptor flags): a made-up row of each kind
    Setting s;
    memset(&s, 0, sizeof(s));
    CHECK(!webcset_why_ro(s)[0]);
    s.pick = "hotkeys.keys";
    CHECK(strstr(webcset_why_ro(s), "running core"));
    s.pick = 0; s.show_state = "x";
    CHECK(strstr(webcset_why_ro(s), "state"));
    s.show_state = 0; s.lock_state = "x";
    CHECK(strstr(webcset_why_ro(s), "override"));
    s.lock_state = 0; s.kind = 3;
    CHECK(strstr(webcset_why_ro(s), "file"));
    s.kind = 4;
    CHECK(strstr(webcset_why_ro(s), "folder"));
    s.kind = 2;
    CHECK(strstr(webcset_why_ro(s), "secret"));
    free(text);
    // the settings overlay (host_core_setov.cc): one state with its keys; every change is written through the file's own rules at once, and the rows say what the file holds
    {
        static std::string fileText;
        static int writes;
        static bool refuse;
        struct W {
            static int write(const char *cor, int entry, const char *key, const char *value, const char *config, const char **why) {
                writes++;
                if (refuse) { *why = "The file could not be written."; return 500; }
                char buf[4096];
                snprintf(buf, sizeof(buf), "%s", fileText.c_str());
                int l = (int)fileText.size();
                const char *w = "";
                (void)cor; (void)entry; (void)config;
                const int st = webcset_set(*g_test_desc, buf, &l, sizeof(buf), key, value, &w);
                *why = w;
                if (!st) fileText.assign(buf, (size_t)l);
                return st;
            }
        };
        fileText = file;
        writes = 0;
        refuse = false;
        uint8_t *rcopy = (uint8_t *)malloc(n);
        memcpy(rcopy, rec.data(), n);
        DescRecord *d2 = new DescRecord;
        CHECK(descrec_parse(rcopy, (uint32_t)n, d2, why, sizeof(why)) == 0);
        g_test_desc = d2;
        const char *ow = "";
        CHECK(!hc_setov_is_open() && hc_setov_key(KEY_DOWN) == HC_SETOV_NO);                       // closed: no key is its
        CHECK(hc_setov_start(rcopy, d2, file, len, 0, "/SD/vc20.cor", "VIC-20", 0, "", W::write, &ow) && hc_setov_is_open());
        HcSetView v;
        hc_setov_view(&v);
        CHECK(v.n == HC_SETOV_ROWS && v.total >= 11 && v.sel == 1 && v.row[0].kind == HC_SETROW_HEAD && v.row[1].kind != HC_SETROW_HEAD && v.row[v.sel].name[0]);   // a heading first, the cursor on the first setting
        CHECK(strstr(v.title, "VIC-20") && strstr(v.legend, "RETURN"));
        CHECK(v.row[0].act == 0 && v.row[v.sel].act == 1);                                         // a heading takes nothing; a choice takes LEFT/RIGHT (the page's arrows)
        int saved = 0, def = 0, head = 0;
        for (int i = 0; i < v.n; i++) { saved += v.row[i].kind == HC_SETROW_SAVED; def += v.row[i].kind == HC_SETROW_DEFAULT; head += v.row[i].kind == HC_SETROW_HEAD; }
        CHECK(head >= 1 && saved + def + head == v.n && def >= 1);
        const uint32_t rev0 = hc_setov_rev();
        CHECK(hc_setov_key(KEY_DOWN) == HC_SETOV_TAKEN && hc_setov_rev() != rev0);
        hc_setov_view(&v);
        CHECK(v.sel == 2 || v.row[v.sel].kind != HC_SETROW_HEAD);                                  // the cursor never stands on a heading
        // a choice: RIGHT writes the next value, LEFT the one before (wrapping), and the row is saved
        hc_setov_view(&v);
        const int at = v.first + v.sel;
        char before[104];
        snprintf(before, sizeof(before), "%s", v.row[v.sel].value);
        CHECK(hc_setov_key(KEY_RIGHT) == HC_SETOV_TAKEN && writes == 1);
        hc_setov_view(&v);
        CHECK(v.row[v.sel].kind == HC_SETROW_SAVED && strcmp(v.row[v.sel].value, before) && at == v.first + v.sel);
        char after[104];
        snprintf(after, sizeof(after), "%s", v.row[v.sel].value);
        CHECK(hc_setov_key(KEY_LEFT) == HC_SETOV_TAKEN && writes == 2);
        hc_setov_view(&v);
        CHECK(!strcmp(v.row[v.sel].value, before) && strcmp(v.row[v.sel].value, after));
        CHECK(hc_setov_key(KEY_RETURN) == HC_SETOV_TAKEN && writes == 3);                          // RETURN steps forward too
        // a refusal keeps the value and says why
        refuse = true;
        hc_setov_view(&v);
        snprintf(before, sizeof(before), "%s", v.row[v.sel].value);
        CHECK(hc_setov_key(KEY_RIGHT) == HC_SETOV_TAKEN && writes == 4);
        hc_setov_view(&v);
        CHECK(!strcmp(v.row[v.sel].value, before) && strstr(v.msg, "could not be written") && v.tone == 5);
        refuse = false;
        CHECK(hc_setov_key('x') == HC_SETOV_TAKEN && writes == 4);                                  // the overlay owns every key
        // the window follows the cursor to the last row and back
        for (int i = 0; i < 40; i++) hc_setov_key(KEY_DOWN);
        hc_setov_view(&v);
        CHECK(v.first + v.n == v.total && v.row[v.sel].kind != HC_SETROW_HEAD && v.sel >= 0 && v.sel < v.n);
        for (int i = 0; i < 40; i++) hc_setov_key(KEY_UP);
        hc_setov_view(&v);
        CHECK(v.first == 0 && v.sel == 1);
        // ESC closes it, and so does RUN/STOP
        CHECK(hc_setov_key(KEY_ESCAPE) == HC_SETOV_CLOSED && !hc_setov_is_open());
        // a list that is read only as a whole: no key writes, the reason is in the message line
        d2 = new DescRecord;
        rcopy = (uint8_t *)malloc(n);
        memcpy(rcopy, rec.data(), n);
        CHECK(descrec_parse(rcopy, (uint32_t)n, d2, why, sizeof(why)) == 0);
        g_test_desc = d2;
        writes = 0;
        CHECK(hc_setov_start(rcopy, d2, 0, 0, "This config is a set of media only: it holds no settings.", "/SD/vc20.cor", "VIC-20", 0, "Old", W::write, &ow));
        CHECK(hc_setov_key(KEY_RIGHT) == HC_SETOV_TAKEN && writes == 0);
        hc_setov_view(&v);
        CHECK(strstr(v.msg, "media only") && v.row[v.sel].kind == HC_SETROW_LOCKED);
        CHECK(hc_setov_key(KEY_BREAK) == HC_SETOV_CLOSED);
        // no settings: it does not open
        d2 = new DescRecord;
        memset((void *)d2, 0, sizeof(*d2));
        rcopy = (uint8_t *)malloc(4);
        CHECK(!hc_setov_start(rcopy, d2, 0, 0, 0, "/SD/x.cor", "X", 0, "", W::write, &ow) && ow[0] && !hc_setov_is_open());
        g_test_desc = 0;
    }
    delete d;
    printf("test_webcset: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
