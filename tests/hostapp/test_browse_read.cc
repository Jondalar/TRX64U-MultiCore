// T348 D2 (S6, S7): the File Browser reads nothing for a move of the selection; the panel, the foot's backup state and the config count are read when the keys have rested, one step per
// call, and kept per file (path, size, date). The reads are counted fakes; the file's data is made from its name, so a result that belongs to another file shows. No negative control: not a
// flash or persistence operation (T174 D5.4).
#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include "host_core_brread.h"

static int g_fail, g_pass;
#define CHECK(c, ...) do { if (!(c)) { g_fail++; printf("FAIL line %d: %s  ", __LINE__, #c); printf(__VA_ARGS__); printf("\n"); } else g_pass++; } while (0)

static int n_stat, n_probe, n_backup, n_cfgs;
static uint32_t g_mtime = 100;               // the date every file has; a test changes it to stand for a file written anew
static char g_cfg_path[200][80];             // the counts the platform keeps (hc_cfgov's cache)
static int g_ncfg;

static bool f_stat(const char *, uint32_t *size, uint32_t *mtime)
{
    n_stat++;
    *size = 5000;
    *mtime = g_mtime;
    return true;
}
static bool g_fail_io;                       // the next reads of a file whose name holds "bad" fail
static bool f_probe(const char *path, HcBrManifest *m)
{
    n_probe++;
    if (g_fail_io && strstr(path, "bad")) {
        return false;
    }
    m->full = strstr(path, "full") != 0;
    snprintf(m->ci.name, sizeof(m->ci.name), "%s", path);          // the file's data is its own name
    snprintf(m->text, sizeof(m->text), "text of %s", path);
    return true;
}
static int f_backup(const char *path)
{
    n_backup++;
    if (g_fail_io && strstr(path, "bad")) {
        return -1;
    }
    return strstr(path, "backup") != 0;
}
static int f_configs(const char *path)
{
    n_cfgs++;
    snprintf(g_cfg_path[g_ncfg++], sizeof(g_cfg_path[0]), "%s", path);
    return 3;
}
static bool f_peek(const char *path, int *n)
{
    for (int i = 0; i < g_ncfg; i++) {
        if (!strcmp(g_cfg_path[i], path)) {
            *n = 3;
            return true;
        }
    }
    return false;
}

static const HcBrReadOps OPS = { f_stat, f_probe, f_backup, f_configs, f_peek };
static const int ALL = HCBR_MANIFEST | HCBR_BACKUP | HCBR_CONFIGS;

static int reads(void) { return n_stat + n_probe + n_backup + n_cfgs; }

// steps until nothing is left to read; returns how many steps read something
static int settle(const char *path, uint32_t gen, int want)
{
    int steps = 0;
    while (hc_brread_step(path, gen, want) && steps < 20) {
        steps++;
    }
    return steps;
}

int main()
{
    hc_brread_init(&OPS);
    char path[80], a[80], b[80];

    // S6: 80 files; the getters the panel and the foot ask, for every row a key moves over, read nothing
    for (int i = 0; i < 80; i++) {
        snprintf(path, sizeof(path), "/Usb0/cores/core%02d.cor", i);
        int nc;
        CHECK(!hc_brread_manifest(path, 1) && hc_brread_backup(path, 1) == -1 && !hc_brread_configs(path, &nc), "row %d: nothing read yet", i);
    }
    CHECK(reads() == 0, "80 rows moved over: %d reads", reads());

    // the keys rest on one row: one step each, in order: the entry, the head, the backup state, the configs; then nothing
    snprintf(path, sizeof(path), "/Usb0/cores/core07.cor");
    CHECK(hc_brread_step(path, 1, ALL) && n_stat == 1 && n_probe == 0 && !hc_brread_manifest(path, 1), "step 1: the entry only (stats %d, heads %d)", n_stat, n_probe);
    CHECK(hc_brread_step(path, 1, ALL) && n_probe == 1 && n_backup == 0 && hc_brread_manifest(path, 1), "step 2: the head (the panel)");
    CHECK(hc_brread_step(path, 1, ALL) && n_backup == 1 && hc_brread_backup(path, 1) == 0 && n_cfgs == 0, "step 3: the backup state (the foot)");
    int nc = -1;
    CHECK(hc_brread_step(path, 1, ALL) && n_cfgs == 1 && hc_brread_configs(path, &nc) && nc == 3, "step 4: the config count");
    CHECK(!hc_brread_step(path, 1, ALL) && reads() == 4, "step 5: nothing is read twice (%d reads)", reads());

    // a firmware file wants the head only
    const int r1 = reads();
    snprintf(path, sizeof(path), "/Usb0/cores/some.cfw");
    CHECK(settle(path, 1, HCBR_MANIFEST) == 2 && reads() == r1 + 2 && n_backup == 1 && n_cfgs == 1, "a .cfw: the entry and the head, no backup state, no configs");

    // the backup state is the file's own
    snprintf(path, sizeof(path), "/Usb0/cores/backup01.cor");
    settle(path, 1, ALL);
    CHECK(hc_brread_backup(path, 1) == 1, "a backup is said to be one");

    // S7: fast through the folder and back: what the panel shows belongs to the selected file; the way back reads nothing again (kept per file)
    snprintf(a, sizeof(a), "/Usb0/cores/core07.cor");
    snprintf(b, sizeof(b), "/Usb0/cores/backup01.cor");
    CHECK(!hc_brread_manifest(a, 1) && hc_brread_manifest(b, 1), "the selection is on %s: %s shows no data (it is not the selection)", b, a);
    int before = reads();
    CHECK(hc_brread_step(a, 1, ALL), "back on %s: its entry is looked at", a);
    const HcBrManifest *ma = hc_brread_manifest(a, 1);
    CHECK(ma && !strcmp(ma->ci.name, a) && !hc_brread_manifest(b, 1), "%s shows its own data: %s", a, ma ? ma->ci.name : "(none)");
    CHECK(settle(a, 1, ALL) == 0 && reads() == before + 1, "kept: one stat and no head, no backup state, no configs read again (%d reads)", reads() - before);
    before = reads();
    settle(b, 1, ALL);
    settle(a, 1, ALL);
    CHECK(reads() == before + 2, "back and forth between two files: two stats, nothing else (%d reads)", reads() - before);

    // a file written anew (another date) is read again and shows nothing of the old one
    g_mtime = 200;
    snprintf(path, sizeof(path), "/Usb0/cores/core07.cor");
    const int heads = n_probe;
    CHECK(hc_brread_step(path, 2, ALL) && !hc_brread_manifest(path, 2), "a new date: the list was read anew, the old head is not shown for it");
    settle(path, 2, ALL);
    CHECK(n_probe == heads + 1 && hc_brread_manifest(path, 2), "a new date: the head is read again (%d)", n_probe - heads);
    g_mtime = 100;

    // an action's own read (A, S, R ...): the head now, once, for the file and no other
    snprintf(path, sizeof(path), "/Usb0/cores/full03.cor");
    const int heads3 = n_probe;
    const HcBrManifest *m = hc_brread_need(path, 2);
    CHECK(m && m->full && !strcmp(m->ci.name, path) && n_probe == heads3 + 1, "need: the head of the selected file, read now (%d)", n_probe - heads3);
    hc_brread_need(path, 2);
    CHECK(n_probe == heads3 + 1, "need again: kept");
    CHECK(hc_brread_manifest(path, 2) == m && hc_brread_backup(path, 2) == -1, "the panel has the head the action read; the backup state is not read by it");

    // a .txu: the panel text is the head
    snprintf(path, sizeof(path), "/Usb0/up/update.txu");
    settle(path, 2, HCBR_MANIFEST);
    CHECK(hc_brread_manifest(path, 2) && !strcmp(hc_brread_manifest(path, 2)->text, "text of /Usb0/up/update.txu"), "a .txu: its text");

    // more files than the cache holds: every one shows its own data
    for (int i = 0; i < 20; i++) {
        snprintf(path, sizeof(path), "/Usb0/many/f%02d.cor", i);
        settle(path, 2, HCBR_MANIFEST);
        CHECK(hc_brread_manifest(path, 2) && !strcmp(hc_brread_manifest(path, 2)->ci.name, path), "file %d: its own data", i);
    }

    // a file replaced at the same path (the list was loaded again, generation 3): the getters say not read until the file was looked at again; an unchanged file is not read a second time
    snprintf(path, sizeof(path), "/Usb0/cores/core07.cor");
    settle(path, 2, ALL);                              // (the 20 files above took its slot)
    const int stats0 = n_stat, probes0 = n_probe;
    CHECK(hc_brread_manifest(path, 3) == 0 && hc_brread_backup(path, 3) == -1, "gen 3: the panel and the foot count as not read although the path is the selection's");
    CHECK(hc_brread_step(path, 3, ALL) && n_stat == stats0 + 1 && hc_brread_manifest(path, 3) && n_probe == probes0, "gen 3: looked at, unchanged (path, size, date): its kept head again, no second read");
    g_mtime = 300;                                     // replaced at the same path: another date
    CHECK(hc_brread_manifest(path, 4) == 0, "gen 4: not read");
    hc_brread_step(path, 4, ALL);
    CHECK(!hc_brread_manifest(path, 4) && n_probe == probes0, "gen 4: replaced file looked at: the old head is not shown");
    settle(path, 4, ALL);
    CHECK(n_probe == probes0 + 1 && hc_brread_manifest(path, 4), "gen 4: the replaced file's head is read once");
    g_mtime = 100;

    // a read that fails is no result: not kept, not tried on every step, tried again at the next look
    snprintf(path, sizeof(path), "/Usb0/cores/bad01.cor");
    g_fail_io = true;
    const int p1 = n_probe, b1 = n_backup;
    int steps = settle(path, 5, ALL);
    CHECK(n_probe == p1 + 1 && n_backup == b1 + 1 && !hc_brread_manifest(path, 5) && hc_brread_backup(path, 5) == -1, "a failed read: the head and the backup state are not kept (%d steps)", steps);
    CHECK(settle(path, 5, ALL) == 0 && n_probe == p1 + 1 && n_backup == b1 + 1, "the row stands: no retry on the passes");
    g_fail_io = false;
    CHECK(settle(path, 5, ALL) == 0 && n_probe == p1 + 1, "still no retry while the row stands, although the file is fine now");
    snprintf(a, sizeof(a), "/Usb0/cores/core07.cor");
    settle(a, 5, ALL);
    const int p1b = n_probe;
    settle(path, 5, ALL);
    CHECK(n_probe == p1b + 1 && hc_brread_manifest(path, 5) && hc_brread_backup(path, 5) == 0, "the row selected again: read again, now kept");
    g_fail_io = true;
    snprintf(path, sizeof(path), "/Usb0/cores/bad02.cor");
    settle(path, 5, ALL);
    const int p2 = n_probe;
    g_fail_io = false;
    settle(path, 6, ALL);
    CHECK(n_probe == p2 + 1 && hc_brread_manifest(path, 6), "the list loaded again: a failed read is tried again");
    g_fail_io = true;
    snprintf(path, sizeof(path), "/Usb0/cores/bad03.cor");
    const HcBrManifest *nm = hc_brread_need(path, 6);
    CHECK(nm && !hc_brread_manifest(path, 6), "an action's own read of an unreadable file: handed out, not kept");
    g_fail_io = false;

    printf("test_browse_read: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
