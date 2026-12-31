// T94-independent bench of GitHub #93: the host's File Browser lists a folder of any number of entries and pages to its end ("+" / "-" and the cursor keys),
// the parent row stays, and what does not fit the memory budget is said on a last row instead of a list that just stops. Fake folder, the browser's own
// hc_browse_load / hc_nav_act. No negative control: not a flash or persistence operation (T174 D5.4).
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "host_core_nav.h"
#include "host_core.h"
#include "host_core_flow.h"
#include "keyboard.h"
#include "hostsetup.h"

static int g_fail, g_nfake, g_lists;
static uint32_t g_heap = 0xFFFFFFFFu;

static int fake_list(const char *path, HostDirEntry *out, int max, int *total)
{
    (void)path;
    g_lists++;
    // folders first (3), then the files, as hostfs_list does
    int n = 0;
    for (int i = 0; i < g_nfake; i++) {
        bool dir = i < 3;
        if (n < max) {
            memset(&out[n], 0, sizeof(out[n]));
            if (dir) snprintf(out[n].name, sizeof(out[n].name), "dir%d", i);
            else snprintf(out[n].name, sizeof(out[n].name), "Game %04d (USA).sfc.zip", i);
            out[n].dir = dir;
            out[n].size64 = out[n].size = dir ? 0 : 1000 + i;
            n++;
        }
    }
    if (total) *total = g_nfake;
    return n;
}
static bool fake_exists(const char *) { return true; }
static void fake_arm_end(uint32_t, int) {}
static bool fake_key_local(void) { return true; }
static void fake_gone(void) {}
static uint32_t fake_heap(void) { return g_heap; }

#define CHECK(c, ...) do { if (!(c)) { g_fail++; printf("FAIL line %d: %s  ", __LINE__, #c); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void run(int nfake, uint32_t heap, bool cursor_keys)
{
    g_nfake = nfake;
    g_heap = heap;
    g_lists = 0;
    char why[200] = {0};
    hc_browse_goto("/Usb0/snes", why, 200);     // a folder below the media: the parent row ".." is row 0
    const HcNav &v = hc_nav();
    int expect_rows = 1 + nfake;
    CHECK(v.bup, "parent row");
    CHECK(!strcmp(v.bl[0].name, ".."), "row 0 is ..");
    int shown = v.bn - 1, more = v.bmore;
    CHECK(shown + more == nfake, "shown %d + more %d == %d", shown, more, nfake);
    printf("n=%d heap=%u: rows %d, more %d, list reads %d\n", nfake, (unsigned)heap, v.bn, more, g_lists);
    if (heap == 0xFFFFFFFFu) {
        CHECK(more == 0 && v.bn == expect_rows, "whole list");
    } else {
        CHECK(more > 0, "the budget cut the list and says so");
    }
    // folders first, then files in the order the lister gave (sorting over the whole folder is the lister's: the buffer takes it whole)
    CHECK(v.bn > 4 && v.bl[1].dir && v.bl[3].dir && !v.bl[4].dir, "folders first");
    CHECK(more == 0 || v.bl[v.bn - 1].name[0] != 0, "last entry is a real row");
    int total_rows = hc_browse_nrows();
    int nsel = hc_browse_nsel();                 // the cursor stands on entries only: the "more" line is information (ux-review R10)
    CHECK(nsel == v.bn && total_rows == nsel + (more > 0), "rows %d, selectable %d", total_rows, nsel);
    int steps = 0, last = -1;
    hc_nav_geometry(5, 13, 1);
    if (cursor_keys) {
        for (int i = 0; i < total_rows + 5; i++) {
            if (hc_nav_act(HCX_BROWSE, HCA_CURSOR_DOWN) == HCN_NONE) break;
            steps++;
        }
        CHECK(steps == nsel - 1, "cursor DOWN walked %d of %d", steps, nsel - 1);
    } else {
        for (int i = 0; i < total_rows + 2; i++) {
            int r = hc_nav_act(HCX_BROWSE, HCA_LIST_PAGE_DOWN);
            int sel = hc_nav().bsel;
            if (sel == last) break;
            last = sel;
            steps++;
            (void)r;
        }
        CHECK(hc_nav().bsel == nsel - 1, "+ reached the last entry: %d of %d after %d pages", hc_nav().bsel, nsel - 1, steps);
    }
    struct { char name[160]; } r;
    const HcNav &w = hc_nav();
    int sel = w.bsel;
    CHECK(sel == nsel - 1, "cursor on the last entry");
    snprintf(r.name, sizeof(r.name), "%s", w.bl[sel].name);
    char pos[40];
    hc_browse_pos_text(pos, sizeof(pos), w.bfirst, 13);
    char wantpos[40];
    int total_e = v.bn - 1;
    snprintf(wantpos, sizeof(wantpos), "of %d", total_e);
    CHECK(total_e <= 13 ? !pos[0] : strstr(pos, wantpos) != 0, "position '%s' says %s", pos, wantpos);
    if (more > 0) {
        char mt[120];
        hc_browse_more_text(mt, sizeof(mt));
        CHECK(strstr(mt, "more not shown") != 0, "the line behind the last entry says: %s", mt);
        char want[16];
        snprintf(want, sizeof(want), "%d more", more);
        CHECK(strstr(mt, want) != 0, "count %d in: %s", more, mt);
        CHECK(sel < w.bn, "the cursor never stands on the information line");
        hc_nav_act(HCX_BROWSE, HCA_CURSOR_DOWN);
        CHECK(hc_nav().bsel == nsel - 1, "DOWN on the last entry stays");
    } else {
        char want[40];
        snprintf(want, sizeof(want), "Game %04d", nfake - 1);
        CHECK(strstr(r.name, want) != 0, "last entry is %s, row is %s", want, r.name);
    }
    printf("  at the end: row %d '%s' position '%s'\n", hc_nav().bsel, r.name, pos);
    // back up with - and with UP to row 0 (the parent row)
    if (cursor_keys) {
        for (int i = 0; i < total_rows + 5; i++) if (hc_nav_act(HCX_BROWSE, HCA_CURSOR_UP) == HCN_NONE) break;
    } else {
        for (int i = 0; i < total_rows + 2; i++) if (hc_nav_act(HCX_BROWSE, HCA_LIST_PAGE_UP) == HCN_NONE && hc_nav().bsel == 0) break;
    }
    CHECK(hc_nav().bsel == 0 && !strcmp(hc_nav().bl[0].name, ".."), "back at the parent row");
}

// T352: a folder that cannot be read is no empty folder: the note says what is wrong; the next folder that reads takes it away
static int bad_list(const char *path, HostDirEntry *out, int max, int *total)
{
    if (strstr(path, "/Nas")) {
        return -1;
    }
    return fake_list(path, out, max, total);
}
static void why_text(const char *path, char *out, int n) { snprintf(out, n, "Login refused at %s", path); }
static void unreadable(void)
{
    g_nfake = 5;
    HcNavPlatform pw = { bad_list, fake_exists, fake_arm_end, fake_key_local, 0, fake_gone, fake_heap, why_text };
    hc_nav_init(&pw);
    char why[200] = {0};
    hc_note_set("Copied", HCT_OK);
    hc_browse_goto("/Nas/share", why, 200);
    CHECK(hc_nav().bwhy && !strncmp(hc_nav().note, "Login refused", 13) && hc_nav().note_tone == HCT_BAD, "the failed folder says why: '%s'", hc_nav().note);
    CHECK(hc_nav().bn == 1, "only the parent row stands");
    hc_browse_goto("/Usb0/snes", why, 200);
    CHECK(!hc_nav().bwhy && !hc_nav().note[0], "a folder that reads takes the sentence away: '%s'", hc_nav().note);
    hc_note_set("Copied", HCT_OK);
    hc_browse_goto("/Usb0/snes", why, 200);
    CHECK(!strcmp(hc_nav().note, "Copied"), "a note that is not the browser's stays");
    HcNavPlatform pn = { bad_list, fake_exists, fake_arm_end, fake_key_local, 0, fake_gone, fake_heap };
    hc_nav_init(&pn);
    hc_note_clear();
    hc_browse_goto("/Nas/share", why, 200);
    CHECK(!hc_nav().bwhy && !hc_nav().note[0], "a platform without words says nothing new");
    printf("  unreadable folder: the sentence is shown, then taken away\n");
}

// T358 review: a damaged entry in the middle of a folder: what was read before it is shown and can be used, and the note says that it is not all
static int part_list(const char *path, HostDirEntry *out, int max, int *total)
{
    const int n = fake_list(path, out, max, total);
    return strstr(path, "/Bad") ? -1 - n : n;
}
static void read_in_part(void)
{
    HcNavPlatform pw = { part_list, fake_exists, fake_arm_end, fake_key_local, 0, fake_gone, fake_heap, why_text };
    hc_nav_init(&pw);
    char why[200] = {0};
    g_nfake = 2000;                                  // longer than the first buffer: read again into the larger one
    hc_browse_goto("/Bad/games", why, 200);
    CHECK(hc_nav().bn == 2001 && hc_nav().bwhy && strstr(hc_nav().note, "to its end") && hc_nav().note_tone == HCT_BAD, "%d rows, '%s'", hc_nav().bn, hc_nav().note);
    g_nfake = 5;
    hc_browse_goto("/Usb0/snes", why, 200);
    CHECK(!hc_nav().note[0] && hc_nav().bn == 6, "a whole folder takes the sentence away: '%s'", hc_nav().note);
}

// T393 S1: SPACE marks and goes on (again unmarks), C= A all, C= N none; ".." and a medium cannot be marked; another folder drops the marks.
static void marks(void)
{
    HcNavPlatform p = { fake_list, fake_exists, fake_arm_end, fake_key_local, 0, fake_gone, fake_heap };
    hc_nav_init(&p);
    g_nfake = 6;                                          // 3 folders, 3 files
    g_heap = 0xFFFFFFFFu;
    char why[200] = {0};
    CHECK(hc_resolve(HCX_BROWSE, KEY_SPACE) == HCA_BROWSE_MARK && hc_resolve(HCX_BROWSE, KEY_CTRL_A) == HCA_BROWSE_MARK_ALL && hc_resolve(HCX_BROWSE, KEY_CTRL_N) == HCA_BROWSE_MARK_NONE, "the keys");
    CHECK(hc_resolve(HCX_BROWSE_PICK, KEY_SPACE) != HCA_BROWSE_MARK, "no marking while a target is picked");
    hc_browse_goto("/Usb0/snes", why, 200);
    hc_nav_act(HCX_BROWSE, HCA_BROWSE_MARK);                          // on ".."
    CHECK(!hc_marks().count() && hc_nav().bsel == 0, "'..' cannot be marked");
    hc_nav_act(HCX_BROWSE, HCA_CURSOR_DOWN);
    hc_nav_act(HCX_BROWSE, HCA_BROWSE_MARK);                          // dir0, a folder
    CHECK(hc_marked("dir0") && hc_marks().count() == 1 && hc_nav().bsel == 2, "marked and on to the next row: %d", hc_nav().bsel);
    hc_nav_act(HCX_BROWSE, HCA_CURSOR_UP);
    hc_nav_act(HCX_BROWSE, HCA_BROWSE_MARK);
    CHECK(!hc_marks().count() && hc_nav().bsel == 2, "again unmarks");
    hc_nav_act(HCX_BROWSE, HCA_BROWSE_MARK_ALL);
    CHECK(hc_marks().count() == 6 && !hc_marked(".."), "all: %d", hc_marks().count());
    char pos[40];
    hc_browse_pos_text(pos, sizeof(pos), 0, 13);
    CHECK(!strcmp(pos, "6 marked"), "'%s'", pos);
    hc_browse_pos_text(pos, sizeof(pos), 0, 4);
    CHECK(!strcmp(pos, "1-3 of 6, 6 marked"), "'%s'", pos);
    hc_browse_load();
    CHECK(hc_marks().count() == 6, "reading the folder again keeps them");
    hc_nav_act(HCX_BROWSE, HCA_BROWSE_MARK_NONE);
    CHECK(!hc_marks().count(), "none");
    hc_nav_act(HCX_BROWSE, HCA_BROWSE_MARK_ALL);
    hc_browse_goto("/Usb0", why, 200);
    CHECK(!hc_marks().count(), "another folder drops the marks");
    // S3a: what a cancelled pick does: the folder again, then its marks
    FoNames keep;
    keep.add("dir1");
    keep.add("Game 0004 (USA).sfc.zip");
    hc_browse_goto("/Usb0/snes", why, 200);
    hc_mark_set("/Usb0/other", &keep);
    CHECK(!hc_marks().count(), "marks of another folder are not set here");
    hc_mark_set("/Usb0/snes", &keep);
    CHECK(hc_marks().count() == 2 && hc_marked("dir1"), "the pick's marks come back");
    hc_browse_goto("/", why, 200);
    hc_nav_act(HCX_BROWSE, HCA_BROWSE_MARK_ALL);
    CHECK(!hc_marks().count(), "a medium cannot be marked");
}

// T403 S2, S3, S7, S8, S10: a made-up tree. "/" lists the media SD and Usb0, /SD the folder games, every other folder 40 folders d00 .. d39.
static int tree_list(const char *path, HostDirEntry *out, int max, int *total)
{
    const bool big = !strcmp(path, "/SD/big");                   // longer than the memory budget allows
    int n = !strcmp(path, "/") ? 2 : !strcmp(path, "/SD") ? 1 : big ? 3000 : 40;
    for (int i = 0; i < n && i < max; i++) {
        memset(&out[i], 0, sizeof(out[i]));
        out[i].dir = true;
        if (n == 2) strcpy(out[i].name, i ? "Usb0" : "SD");
        else if (n == 1) strcpy(out[i].name, "games");
        else snprintf(out[i].name, sizeof(out[i].name), big ? "d%04d" : "d%02d", i);
    }
    if (total) *total = n;
    return n < max ? n : max;
}
static bool g_home_there = true;
static bool tree_home_ok(const char *) { return g_home_there; }
static const char *cursor(void) { return hc_nav().bl[hc_nav().bsel].name; }
static void key(int act) { hc_nav_act(HCX_BROWSE, act); }
static void up_and_home(void)
{
    HcNavPlatform p = { tree_list, fake_exists, fake_arm_end, fake_key_local, 0, fake_gone, 0, 0, tree_home_ok };
    hc_nav_init(&p);
    hc_nav_reset();
    hc_nav_geometry(5, 13, 1);
    char why[200] = {0};
    // S8: into the 30th folder and LEFT, the same with RETURN on "..", over several levels and from a medium's top to the media
    hc_browse_goto("/SD/games", why, 200);
    for (int i = 0; i < 30; i++) key(HCA_CURSOR_DOWN);
    CHECK(!strcmp(cursor(), "d29"), "%s", cursor());
    key(HCA_BROWSE_OPEN);
    CHECK(!strcmp(hc_nav().bpath, "/SD/games/d29") && hc_nav().bsel == 0, "%s %d", hc_nav().bpath, hc_nav().bsel);
    key(HCA_BROWSE_UP);
    const int first = hc_nav_browse_first(13);
    CHECK(!strcmp(cursor(), "d29") && hc_nav().bsel >= first && hc_nav().bsel < first + 13, "%s, row %d of window %d", cursor(), hc_nav().bsel, first);
    key(HCA_BROWSE_OPEN);
    key(HCA_BROWSE_OPEN);                                          // RETURN on ".."
    CHECK(!strcmp(cursor(), "d29"), "%s", cursor());
    key(HCA_BROWSE_UP);
    CHECK(!strcmp(hc_nav().bpath, "/SD") && !strcmp(cursor(), "games"), "%s", cursor());
    key(HCA_BROWSE_UP);
    CHECK(!strcmp(hc_nav().bpath, "/") && !strcmp(cursor(), "SD"), "%s", cursor());
    // S10: the folder is gone: the first row
    hc_browse_goto("/SD/games/gone", why, 200);
    key(HCA_BROWSE_UP);
    CHECK(hc_nav().bsel == 0, "row %d", hc_nav().bsel);
    HcNavPlatform pc = p;                                          // ... and behind the end of a cut list
    pc.free_heap = fake_heap;
    hc_nav_init(&pc);
    g_heap = (uint32_t)sizeof(HostDirEntry) * 4 * 1000;
    hc_browse_goto("/SD/big/d2000", why, 200);
    key(HCA_BROWSE_UP);
    CHECK(hc_nav().bmore > 0 && hc_nav().bsel == 0, "row %d, more %d", hc_nav().bsel, hc_nav().bmore);
    g_heap = 0xFFFFFFFFu;
    hc_nav_init(&p);

    // S2: F3 from another view, nothing open: the home folder; ".." leads up to the media, where the home folder is the last row
    hs_home_set("/SD/games/d07");
    hc_nav_reset();
    hc_browse_home_enter();
    hc_nav_go(HCV_BROWSE);
    CHECK(!strcmp(hc_nav().bpath, "/SD/games/d07") && !strcmp(cursor(), ".."), "%s", hc_nav().bpath);
    key(HCA_BROWSE_OPEN);
    CHECK(!strcmp(hc_nav().bpath, "/SD/games") && !strcmp(cursor(), "d07"), "%s", cursor());
    key(HCA_BROWSE_UP);
    key(HCA_BROWSE_UP);
    CHECK(hc_nav().bn == 3 && !strcmp(hc_nav().bl[2].name, "[Home]") && hc_browse_is_home_row(2) && !hc_browse_is_home_row(0), "rows %d", hc_nav().bn);
    hc_nav_set_bsel(2);
    key(HCA_BROWSE_OPEN);
    CHECK(!strcmp(hc_nav().bpath, "/SD/games/d07"), "%s", hc_nav().bpath);
    hc_browse_goto("/", why, 200);
    hc_browse_goto("/[Home]", why, 200);                           // the row as the web page names it
    CHECK(!strcmp(hc_nav().bpath, "/SD/games/d07"), "%s", hc_nav().bpath);
    // a folder that is open already wins
    hc_browse_goto("/Usb0", why, 200);
    hc_nav_go(HCV_MENU);
    hc_browse_home_enter();
    CHECK(!strcmp(hc_nav().bpath, "/Usb0"), "%s", hc_nav().bpath);
    // S3: the folder or its medium is not there: the media, no error, the setting stays
    hc_nav_reset();
    g_home_there = false;
    hc_browse_home_enter();
    hc_nav_go(HCV_BROWSE);
    CHECK(!strcmp(hc_nav().bpath, "/") && !hc_nav().note[0] && !strcmp(hs_home(), "/SD/games/d07"), "%s '%s'", hc_nav().bpath, hc_nav().note);
    g_home_there = true;
    // S7: a chooser goes to the view itself (hc_ui_go, no F3 intent): the media
    hc_nav_reset();
    hc_nav_go(HCV_BROWSE);
    CHECK(!strcmp(hc_nav().bpath, "/"), "%s", hc_nav().bpath);
    hs_home_set("");
    hc_browse_load();
    CHECK(hc_nav().bn == 2, "no [Home] row: %d", hc_nav().bn);
    printf("  T403: up keeps the place, F3 opens the home folder\n");
}

int main()
{
    marks();
    up_and_home();
    unreadable();
    read_in_part();
    HcNavPlatform p = { fake_list, fake_exists, fake_arm_end, fake_key_local, 0, fake_gone, fake_heap };
    hc_nav_init(&p);
    run(784, 0xFFFFFFFFu, false);
    run(784, 0xFFFFFFFFu, true);
    run(3000, 0xFFFFFFFFu, false);
    run(3000, 0xFFFFFFFFu, true);
    run(10, 0xFFFFFFFFu, false);
    // a heap budget of 1000 rows (a quarter of free): the rest is said, not cut
    run(3000, (uint32_t)sizeof(HostDirEntry) * 4 * 1000, false);
    run(3000, (uint32_t)sizeof(HostDirEntry) * 4 * 1000, true);
    printf(g_fail ? "browser_n: %d FAILED\n" : "browser_n: all passed\n", g_fail);
    return g_fail != 0;
}
