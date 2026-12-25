// T360 E: the settings editor's engine (host/app/lib/host_core_webcset.cc) against the description record of a real core (tests/coreapp/golden/vc20/desc.toml compiled by
// tools/descrec.py, read by the SDK's descrec_parse): the rows, the choices, what the page may edit and why not, the written values, and everything else of the file kept.
// usage: test_webcset <record file>
#include "host_core_webcset.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

static int checks, fails;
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

    static char out[16384];
    // the JSON of a file that has some of the values, a mount line, an unknown key and a comment
    const char *file = "# a comment\n[VIC-20 Settings]\nSystem Mode=NTSC\nJiffyDOS = On\nDrive Bus ID=9\nUnknown Key=kept\nMount D1=/SD/x.d64\n\n[Other]\nSystem Mode=nope\n";
    int len = (int)strlen(file);
    int jn = webcset_json(*d, file, len, 0, 0, out, sizeof(out));
    CHECK(jn > 0);
    CHECK(strstr(out, "\"next\":0") != 0);
    CHECK(strstr(out, "\"key\":\"System Mode\"") && strstr(out, "\"cur\":1"));                // NTSC is the second value
    CHECK(strstr(out, "\"label\":\"Memory Expansion\""));                                        // the label, the key stays what the file names
    CHECK(strstr(out, "\"key\":\"Memory Expansion (at next reset)\""));
    CHECK(strstr(out, "\"when\":\"reset\"") && strstr(out, "\"when\":\"live\""));
    CHECK(strstr(out, "\"host\":\"System\""));                                                   // System Mode is the host's System too (hostshare)
    CHECK(strstr(out, "\"saved\":true") && strstr(out, "\"saved\":false"));
    // pages: a small buffer cuts the list, `next` says where to go on, and the pages together are the whole list
    int seen = 0, from = 0, guard = 0;
    do {
        char *buf = (char *)malloc(1500);
        int q = webcset_json(*d, file, len, 0, from, buf, 1500);
        CHECK(q > 0);
        if (q <= 0) { free(buf); break; }
        for (const char *p = buf; (p = strstr(p, "\"i\":")); p += 4) seen++;
        const char *nx = strstr(buf, "\"next\":");
        from = nx ? atoi(nx + 7) : 0;
        free(buf);
    } while (from && ++guard < 20);
    CHECK(seen == 10);
    CHECK(webcset_json(*d, file, len, 0, 0, out, 40) == -1);                                     // not even one row fits: the caller says so
    // the whole list read only (a config of the old media kind)
    CHECK(webcset_json(*d, file, len, "No settings in this one.", 0, out, sizeof(out)) > 0 && strstr(out, "\"edit\":true") == 0 && strstr(out, "No settings in this one."));
    // no file yet: every row shows its default
    CHECK(webcset_json(*d, 0, 0, 0, 0, out, sizeof(out)) > 0 && strstr(out, "\"saved\":true") == 0 && strstr(out, "\"cur\":1"));          // Drive defaults to Enabled (1)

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
    delete d;
    printf("test_webcset: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
