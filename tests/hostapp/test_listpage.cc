// T296: + and - page every list of the host by default; a view may give the keys another meaning (the boot menu editor moves an entry with them). No negative control: not a
// flash or persistence operation (T174 D5.4). The key map's own resolution (hc_resolve), the one page function behind the lists of the boot menu (hc_nav_act) and the legends' words.
#include <stdio.h>
#include <string.h>
#include "host_core_nav.h"
#include "host_core.h"
#include "keyboard.h"
#include "listwin.h"

static int g_fail, g_pass;
#define CHECK(c, ...) do { if (!(c)) { g_fail++; printf("FAIL line %d: %s  ", __LINE__, #c); printf(__VA_ARGS__); printf("\n"); } else g_pass++; } while (0)

static const char *name(int ctx, int act)
{
    static char b[4][16];
    static int i;
    i = (i + 1) & 3;
    hc_key_name(ctx, act, b[i], sizeof(b[i]));
    return b[i];
}

static int g_saves;
static bool lp_save(const char *, int) { g_saves++; return true; }

// T348: a folder of 300 files for the browser's jump
static int fake_list(const char *, HostDirEntry *out, int max, int *total)
{
    int n = 0;
    for (int i = 0; i < 300 && n < max; i++, n++) {
        memset(&out[n], 0, sizeof(out[n]));
        snprintf(out[n].name, sizeof(out[n].name), "core%03d.cor", i);
        out[n].size64 = out[n].size = 1000 + i;
    }
    if (total) *total = 300;
    return n;
}
static bool fake_exists(const char *) { return true; }
static void fake_arm_end(uint32_t, int) {}
static bool fake_key_local(void) { return true; }
static void fake_gone(void) {}
static uint32_t fake_heap(void) { return 0xFFFFFFFFu; }

static int g_shift_asked;
static bool shift_on(void) { g_shift_asked++; return true; }

static int g_fit_calls;
static bool g_fit_answer;
static char g_fit_with[320];
static bool fit_fn(const char *base, const char *with)
{
    (void)base;
    g_fit_calls++;
    snprintf(g_fit_with, sizeof(g_fit_with), "%s", with);
    return g_fit_answer;
}

int main()
{
    // ---- the default: every list context takes + - Page Down Page Up as a page
    static const int lists[] = { HCX_MENU, HCX_BROWSE, HCX_BROWSE_PICK, HCX_BROWSE_INSPECT, HCX_SET, HCX_WIFI, HCX_PICMODES, HCX_CORES, HCX_CFG, HCX_DOWNLOAD };   // F5 Download since T328 D15
    for (unsigned i = 0; i < sizeof(lists) / sizeof(lists[0]); i++) {
        const int c = lists[i];
        CHECK(hc_ctx_is_list(c), "ctx %d is a list", c);
        CHECK(hc_resolve(c, '+') == HCA_LIST_PAGE_DOWN, "ctx %d: + pages down (got %d)", c, hc_resolve(c, '+'));
        CHECK(hc_resolve(c, '-') == HCA_LIST_PAGE_UP, "ctx %d: - pages up", c);
        CHECK(hc_resolve(c, KEY_PAGEDOWN) == HCA_LIST_PAGE_DOWN, "ctx %d: Page Down pages down", c);
        CHECK(hc_resolve(c, KEY_PAGEUP) == HCA_LIST_PAGE_UP, "ctx %d: Page Up pages up", c);
        CHECK(hc_act_in_ctx(c, HCA_LIST_PAGE_DOWN) && hc_act_in_ctx(c, HCA_LIST_PAGE_UP), "ctx %d: the intent is reachable", c);
        CHECK(!strcmp(name(c, HCA_LIST_PAGE_DOWN), "+") && !strcmp(name(c, HCA_LIST_PAGE_UP), "-"), "ctx %d legend names + and -", c);
    }
    CHECK(listwin_key('+') == 1 && listwin_key('-') == -1 && listwin_key('x') == 0, "listwin_key: the SDK's default keys");
    // ---- the published names stay: the four old per-view actions are aliases of the list actions
    CHECK(hc_act_by_name("menu.page_down") == HCA_LIST_PAGE_DOWN && hc_act_by_name("browse.page_down") == HCA_LIST_PAGE_DOWN, "page_down aliases");
    CHECK(hc_act_by_name("menu.page_up") == HCA_LIST_PAGE_UP && hc_act_by_name("browse.page_up") == HCA_LIST_PAGE_UP, "page_up aliases");
    CHECK(hc_act_by_name("list.page_down") == HCA_LIST_PAGE_DOWN && hc_act_by_name("list.page_up") == HCA_LIST_PAGE_UP, "list.* names");
    // ---- not lists: the questions and the colour test keep their keys
    static const int others[] = { HCX_CORES_ASK1, HCX_CORES_ASK2, HCX_BROWSE_ASK, HCX_COLORS };
    for (unsigned i = 0; i < sizeof(others) / sizeof(others[0]); i++) {
        CHECK(!hc_ctx_is_list(others[i]) && hc_resolve(others[i], '+') != HCA_LIST_PAGE_DOWN, "ctx %d is no list", others[i]);
    }
    // ---- the override: the editor's + and - move an entry, Page Down / Page Up page; its legend names PGDN/PGUP (the editor's foot does not, T296 D3: hc_edit_foot returns the base foot)
    CHECK(hc_resolve(HCX_EDIT, '+') == HCA_ENTRY_MOVE_UP, "editor: + moves up");
    CHECK(hc_resolve(HCX_EDIT, '-') == HCA_ENTRY_MOVE_DOWN, "editor: - moves down");
    CHECK(hc_resolve(HCX_EDIT, KEY_PAGEDOWN) == HCA_LIST_PAGE_DOWN && hc_resolve(HCX_EDIT, KEY_PAGEUP) == HCA_LIST_PAGE_UP, "editor: Page Down / Page Up page");
    CHECK(!strcmp(name(HCX_EDIT, HCA_LIST_PAGE_DOWN), "PGDN") && !strcmp(name(HCX_EDIT, HCA_LIST_PAGE_UP), "PGUP"), "editor legend: %s/%s", name(HCX_EDIT, HCA_LIST_PAGE_DOWN), name(HCX_EDIT, HCA_LIST_PAGE_UP));
    char buf[200];
    CHECK(strstr(hc_foot_page(buf, sizeof(buf), "x", HCX_MENU), "+/- page") != 0, "menu foot: %s", buf);
    CHECK(strstr(hc_foot_page(buf, sizeof(buf), "x", HCX_CORES), "+/- page") != 0, "cores foot: %s", buf);

    // ---- one page function: the boot menu and the editor page as listwin_page does, and the two lists have their own window
    char text[2000] = "default=0\n";
    for (int i = 0; i < 20; i++) {
        char l[80];
        snprintf(l, sizeof(l), "core=/SD/cores/c%02d.cor|Core %02d||0|0|00000000\n", i, i);
        strcat(text, l);
    }
    hc_cfg_reset(text);
    hc_nav_geometry(5, 13, 1, 7);
    hc_nav_test_init();
    hc_nav_test_view(HCV_MENU, 0, 0);
    CHECK(hc_cfg().n == 20, "20 entries (%d)", hc_cfg().n);
    int sel = 0, first = 0;
    listwin_page(&sel, &first, 20, 5, 1);
    int r = hc_nav_act(HCX_MENU, HCA_LIST_PAGE_DOWN);
    CHECK(r != HCN_NONE && hc_nav().sel == sel && hc_nav().mfirst == first, "menu: + moved to %d window %d, listwin_page says %d / %d", hc_nav().sel, hc_nav().mfirst, sel, first);
    CHECK(hc_nav().sel > 0, "menu: the selection left row 0");
    for (int i = 0; i < 10; i++) {
        hc_nav_act(HCX_MENU, HCA_LIST_PAGE_DOWN);
    }
    CHECK(hc_nav().sel == 19, "menu: + reaches the last entry (%d)", hc_nav().sel);
    for (int i = 0; i < 10; i++) {
        hc_nav_act(HCX_MENU, HCA_LIST_PAGE_UP);
    }
    CHECK(hc_nav().sel == 0, "menu: - reaches the first entry (%d)", hc_nav().sel);
    hc_nav_test_view(HCV_EDIT, 0, 0);
    sel = 0; first = 0;
    listwin_page(&sel, &first, 20, 7, 1);
    r = hc_nav_act(HCX_EDIT, HCA_LIST_PAGE_DOWN);
    CHECK(r != HCN_NONE && hc_nav().sel == sel && hc_nav().efirst == first, "editor: Page Down moved to %d window %d, listwin_page(7 rows) says %d / %d", hc_nav().sel, hc_nav().efirst, sel, first);
    listwin_page(&sel, &first, 20, 7, -1);
    hc_nav_act(HCX_EDIT, HCA_LIST_PAGE_UP);
    CHECK(hc_nav().sel == sel && hc_nav().efirst == first && first == 0, "editor: Page Up back to window %d, selection %d (listwin_page says %d)", hc_nav().efirst, hc_nav().sel, sel);
    // the refill decision of hc_ui_input: a page that moves the editor's window is a refill (hc_nav_windows_moved), a cursor step inside the window is a restyle
    hc_nav_test_view(HCV_EDIT, 0, 0);
    {
        const HcWindows w0 = hc_nav_windows();
        hc_nav_act(HCX_EDIT, HCA_CURSOR_DOWN);
        CHECK(!hc_nav_windows_moved(w0), "editor: a cursor step inside the window moves no window");
        hc_nav_act(HCX_EDIT, HCA_LIST_PAGE_DOWN);
        CHECK(hc_nav().efirst > 0 && hc_nav_windows_moved(w0) && !hc_nav_window_follow(), "editor: Page Down moves efirst to %d: moved, and the follow has nothing left to do", hc_nav().efirst);
        const HcWindows w1 = hc_nav_windows();
        hc_nav_act(HCX_EDIT, HCA_LIST_PAGE_UP);
        CHECK(hc_nav_windows_moved(w1), "editor: Page Up moves the window back");
    }
    hc_nav_test_view(HCV_MENU, 0, 0);
    {
        const HcWindows w0 = hc_nav_windows();
        hc_nav_act(HCX_MENU, HCA_LIST_PAGE_DOWN);
        CHECK(hc_nav_windows_moved(w0), "menu: Page Down moves mfirst");
    }
    // the settings page shows all its rows: a page goes to the last / first
    hc_nav_set_ssel(0);
    CHECK(hc_nav_settings_act(HCA_LIST_PAGE_DOWN, 8) && hc_nav().ssel == 7, "settings: a page goes to the last row (%d)", hc_nav().ssel);
    CHECK(hc_nav_settings_act(HCA_LIST_PAGE_UP, 8) && hc_nav().ssel == 0, "settings: a page back goes to the first row (%d)", hc_nav().ssel);
    hc_nav_set_nsel(0);
    CHECK(hc_nav_wifi_act(HCA_LIST_PAGE_DOWN, 6) && hc_nav().nsel == 5, "wifi page: a page goes to the last row (%d)", hc_nav().nsel);
    // T347 D5: a move in the editor is in memory; F7 left writes it, another view change does not
    {
        static const HcPlatform plat = { 0, lp_save };
        hc_init(&plat);
        g_saves = 0;
        hc_nav_test_view(HCV_EDIT, 0, 0);
        hc_entry_move(0, +1);
        CHECK(hc_order_pending() && g_saves == 0, "the move is not written yet (%d writes)", g_saves);
        hc_nav_go(HCV_EDIT);
        CHECK(hc_order_pending() && g_saves == 0, "F7 again leaves nothing");
        hc_nav_go(HCV_MENU);
        CHECK(!hc_order_pending() && g_saves == 1, "F7 left: written once (%d writes)", g_saves);
        hc_entry_move(0, +1);
        hc_nav_go(HCV_BROWSE);
        CHECK(hc_order_pending() && g_saves == 1, "a move made outside F7 waits for the rest or a start");
    }
    // ---- T348 S1-S5: SHIFT with + / - jumps HC_JUMP_PAGES pages
    // S4: the logical key of a key and the SHIFT. C64 keyboard: SHIFT + and SHIFT - arrive as '{' and '}', no USB SHIFT. USB keyboard: the main row's SHIFT+= is '+', SHIFT+- is '_', the keypad's
    // keys are '+' and '-' with or without SHIFT: the report's modifier tells. The bare keys page as before.
    CHECK(hc_jump_key('{', false) == HC_KEY_JUMP_DOWN && hc_jump_key('}', false) == HC_KEY_JUMP_UP, "C64 keyboard: SHIFT + / SHIFT - are '{' '}'");
    CHECK(hc_jump_key('+', true) == HC_KEY_JUMP_DOWN && hc_jump_key('-', true) == HC_KEY_JUMP_UP && hc_jump_key('_', true) == HC_KEY_JUMP_UP, "USB keyboard: SHIFT with the key of + / - jumps (main row and keypad)");
    CHECK(hc_jump_key('+', false) == '+' && hc_jump_key('-', false) == '-', "the bare + and - stay the page keys");
    CHECK(hc_jump_key('{', true) == '{' && hc_jump_key('}', true) == '}' && hc_jump_key('_', false) == '_', "the other keyboard's SHIFT characters are no jump keys ([ ] with the USB SHIFT, the C64's SHIFT+POUND)");
    CHECK(hc_jump_key('a', true) == 'a' && hc_jump_key(KEY_PAGEDOWN, true) == KEY_PAGEDOWN, "any other key is itself");
    g_shift_asked = 0;
    CHECK(hc_logical_key('a', shift_on) == 'a' && hc_logical_key(KEY_UP, shift_on) == KEY_UP && g_shift_asked == 0, "an ordinary key does not ask for the SHIFT");
    CHECK(hc_logical_key('+', shift_on) == HC_KEY_JUMP_DOWN && g_shift_asked == 1 && hc_logical_key('-', 0) == '-', "the five characters ask once");
    // the USB SHIFT through the functions the board uses (hc_usb_report = the sink, hc_input_key = on_key's key); the times are the report's and the key's own
    {
        const uint8_t cap_A[8] = { 0x02, 0, 0x04, 0, 0, 0, 0, 0 }, rel[8] = { 0 }, plus[8] = { 0, 0, 0x2e, 0, 0, 0, 0, 0 }, splus[8] = { 0x02, 0, 0x2e, 0, 0, 0, 0, 0 };
        hc_usb_reset();
        hc_usb_report(cap_A, 1000);                      // a capital letter, SHIFT held
        hc_usb_report(rel, 1050);
        CHECK(hc_input_key('A', true, 1100) == 'A', "USB: the capital letter itself is no jump");
        CHECK(hc_input_key('+', false, 400000) == '+' && hc_input_key('-', false, 400001) == '-', "minutes later: + / - of the C64 keyboard, the web page or REST page as before (no USB key)");
        hc_usb_report(cap_A, 500000);                    // a press the UI task reads late: the window starts at the press, not at the ask
        hc_usb_report(rel, 500020);
        CHECK(hc_input_key('+', true, 500900) == '+', "a latched SHIFT of a press 900 ms ago is gone (the window is the press's)");
        hc_usb_report(splus, 600000);
        hc_usb_report(rel, 600010);
        CHECK(hc_input_key('+', true, 600300) == HC_KEY_JUMP_DOWN, "USB: the SHIFT of the press 300 ms ago, the key tapped: a jump");
        hc_usb_report(cap_A, 700000);                    // SHIFT+A, then a + that was not sent through the USB queue
        hc_usb_report(rel, 700010);
        CHECK(hc_input_key('+', false, 700100) == '+' && hc_input_key('}', false, 700101) == HC_KEY_JUMP_UP, "a key of another source sees no USB SHIFT; the C64's own SHIFT ('}') still jumps while a USB SHIFT is latched");
        CHECK(hc_input_key('A', true, 700102) == 'A' && hc_input_key('+', true, 700103) == '+', "the latch is served to the press's own USB key only (the capital letter's): a USB key with no press of its own sees no SHIFT");
        hc_usb_report(plus, 800000);                     // a bare + press after a SHIFT press: the latest press is this key
        hc_usb_report(rel, 800010);
        CHECK(hc_input_key('+', true, 800100) == '+', "USB: the bare + after a SHIFT press pages");
        hc_usb_report(splus, 900000);                    // SHIFT held, the keyboard goes away (a report with nothing held)
        hc_usb_report(rel, 900005);
        hc_usb_reset();
        hc_usb_report(rel, 900006);
        CHECK(hc_input_key('+', true, 900100) == '+', "the keyboard gone: no SHIFT is kept");
        hc_usb_report(splus, 1000000);                   // SHIFT still held when the key is read: the modifier counts
        CHECK(hc_input_key('+', true, 1005000) == HC_KEY_JUMP_DOWN, "SHIFT held: a jump");
        hc_usb_report(rel, 1005010);
        CHECK(hc_input_key('+', true, 1005100) == '+', "SHIFT released: bare");
        hc_usb_reset();
    }
    for (unsigned i = 0; i < sizeof(lists) / sizeof(lists[0]); i++) {
        const int c = lists[i];
        CHECK(hc_resolve(c, HC_KEY_JUMP_DOWN) == HCA_LIST_JUMP_DOWN && hc_resolve(c, HC_KEY_JUMP_UP) == HCA_LIST_JUMP_UP, "ctx %d: the jump keys are the jump intents", c);
        CHECK(hc_act_in_ctx(c, HCA_LIST_JUMP_DOWN) && hc_act_in_ctx(c, HCA_LIST_JUMP_UP), "ctx %d: the jump is reachable", c);
        CHECK(hc_resolve(c, '+') == HCA_LIST_PAGE_DOWN || c == HCX_EDIT, "ctx %d: the bare + still pages", c);
    }
    CHECK(hc_resolve(HCX_WIZARD, HC_KEY_JUMP_DOWN) == HCA_LIST_JUMP_DOWN, "the wizard's ROM list jumps too");
    CHECK(hc_resolve(HCX_PICTURE, HC_KEY_JUMP_DOWN) == HCA_PICTURE_KEEP && hc_resolve(HCX_COLORS, HC_KEY_JUMP_DOWN) == HCA_NONE && hc_resolve(HCX_FIND, HC_KEY_JUMP_DOWN) == HCA_FIND_KEY, "no list, no jump (the picture question keeps, the colour test ignores, the search field types)");
    CHECK(hc_act_by_name("list.jump_down") == HCA_LIST_JUMP_DOWN && hc_act_by_name("list.jump_up") == HCA_LIST_JUMP_UP, "list.jump_* names");
    CHECK(hc_page_dir(HCA_LIST_JUMP_UP) == -1 && hc_page_n(HCA_LIST_JUMP_UP) == HC_JUMP_PAGES && hc_page_n(HCA_LIST_PAGE_DOWN) == 1 && hc_page_n(HCA_CURSOR_UP) == 0, "page counts");
    // S1: 256 entries in F1
    {
        char big[256 * 64] = "default=0\n";
        for (int i = 0; i < 256; i++) {
            char l[80];
            snprintf(l, sizeof(l), "core=/SD/cores/c%03d.cor|Core %03d||0|0|00000000\n", i, i);
            strcat(big, l);
        }
        hc_cfg_reset(big);
        CHECK(hc_cfg().n == 256, "256 entries (%d)", hc_cfg().n);
        hc_nav_geometry(9, 13, 1, 5);
        hc_nav_test_init();
        hc_nav_test_view(HCV_MENU, 0, 0);
        int s1 = 0, f1 = 0;
        for (int i = 0; i < 4; i++) {
            listwin_page(&s1, &f1, 256, 9, 1);
        }
        const int r1 = hc_nav_act(HCX_MENU, HCA_LIST_JUMP_DOWN);
        CHECK((r1 & HCN_DONE) && hc_nav().sel == s1 && hc_nav().mfirst == f1 && s1 > 30, "F1: SHIFT + is four pages (%d, window %d; four pages say %d / %d)", hc_nav().sel, hc_nav().mfirst, s1, f1);
        int jumps = 1;
        while (hc_nav().sel < 255 && jumps < 40) {
            hc_nav_act(HCX_MENU, HCA_LIST_JUMP_DOWN);
            jumps++;
        }
        CHECK(hc_nav().sel == 255 && jumps <= 8, "F1: the end of 256 entries after %d jumps (selection %d), not 28 pages", jumps, hc_nav().sel);
        CHECK(hc_nav_act(HCX_MENU, HCA_LIST_JUMP_DOWN) != HCN_NONE && hc_nav().sel == 255, "F1: at the last row it stays there");
        CHECK(hc_resolve(HCX_MENU, KEY_HOME) == HCA_LIST_FIRST && hc_resolve(HCX_MENU, KEY_CLEAR) == HCA_LIST_FIRST && hc_resolve(HCX_BROWSE, KEY_HOME) == HCA_NONE, "T372: CLR/HOME is a key of the boot menu");
        CHECK(hc_nav_act(HCX_MENU, HCA_LIST_FIRST) != HCN_NONE && hc_nav().sel == 0 && hc_nav().mfirst == 0, "T372: CLR/HOME goes to the first entry");
        hc_nav_test_view(HCV_MENU, 255, 0);
        int ups = 0;
        while (hc_nav().sel > 0 && ups < 40) {
            hc_nav_act(HCX_MENU, HCA_LIST_JUMP_UP);
            ups++;
        }
        CHECK(hc_nav().sel == 0 && ups <= 8, "F1: SHIFT - back to the first row after %d jumps", ups);
        hc_nav_act(HCX_MENU, HCA_LIST_JUMP_UP);
        CHECK(hc_nav().sel == 0, "F1: at the first row it stays there");
        // S3: F7 moves the selection, never the entry
        char first_path[200], second_path[200];
        snprintf(first_path, sizeof(first_path), "%s", hc_cfg().e[0].path);
        snprintf(second_path, sizeof(second_path), "%s", hc_cfg().e[1].path);
        hc_nav_test_view(HCV_EDIT, 0, 0);
        hc_nav_act(HCX_EDIT, HCA_LIST_JUMP_DOWN);
        const int es = hc_nav().sel;
        CHECK(es > 0 && hc_nav().efirst > 0, "F7: SHIFT + moved the selection to %d", es);
        CHECK(!hc_order_pending() && !strcmp(hc_cfg().e[0].path, first_path) && !strcmp(hc_cfg().e[1].path, second_path), "F7: no entry moved, the order is as it was");
        for (int i = 0; i < 20 && hc_nav().sel > 0; i++) {
            hc_nav_act(HCX_EDIT, HCA_LIST_JUMP_UP);
        }
        CHECK(hc_nav().sel == 0 && !hc_order_pending() && !strcmp(hc_cfg().e[0].path, first_path), "F7: SHIFT - back to the top, nothing to write");
        CHECK(hc_resolve(HCX_EDIT, '+') == HCA_ENTRY_MOVE_UP && hc_resolve(HCX_EDIT, '-') == HCA_ENTRY_MOVE_DOWN, "F7: the bare + and - still move an entry");
    }
    // S2: a list shorter than 4 pages goes to its end; the settings and the WiFi page show all their rows
    {
        char text[2000] = "default=0\n";
        for (int i = 0; i < 20; i++) {
            char l[80];
            snprintf(l, sizeof(l), "core=/SD/cores/c%02d.cor|Core %02d||0|0|00000000\n", i, i);
            strcat(text, l);
        }
        hc_cfg_reset(text);
        hc_nav_geometry(9, 13, 1, 5);
        hc_nav_test_init();
        hc_nav_test_view(HCV_MENU, 0, 0);
        hc_nav_act(HCX_MENU, HCA_LIST_JUMP_DOWN);
        CHECK(hc_nav().sel == 19, "F1: 20 entries are less than 4 pages: the last row (%d)", hc_nav().sel);
        hc_nav_act(HCX_MENU, HCA_LIST_JUMP_UP);
        CHECK(hc_nav().sel == 0, "F1: and back to the first (%d)", hc_nav().sel);
        hc_nav_set_ssel(0);
        CHECK(hc_nav_settings_act(HCA_LIST_JUMP_DOWN, 8) && hc_nav().ssel == 7, "F8: a jump goes to the last row (%d)", hc_nav().ssel);
        CHECK(hc_nav_settings_act(HCA_LIST_JUMP_UP, 8) && hc_nav().ssel == 0, "F8: and back (%d)", hc_nav().ssel);
        hc_nav_set_nsel(0);
        CHECK(hc_nav_wifi_act(HCA_LIST_JUMP_DOWN, 6) && hc_nav().nsel == 5, "F8 WiFi: a jump goes to the last row (%d)", hc_nav().nsel);
        // F3: 300 files
        HcNavPlatform np = { fake_list, fake_exists, fake_arm_end, fake_key_local, 0, fake_gone, fake_heap };
        hc_nav_init(&np);
        hc_nav_geometry(9, 13, 1, 5);
        char why[200] = { 0 };
        hc_browse_goto("/Usb0/cores", why, sizeof(why));
        int bs = 0, bf = 0;
        const int nrows = hc_browse_nrows();
        for (int i = 0; i < 4; i++) {
            listwin_page(&bs, &bf, nrows, 13, 1);
        }
        hc_nav_set_bsel(0);
        const int br = hc_nav_act(HCX_BROWSE, HCA_LIST_JUMP_DOWN);
        CHECK((br & HCN_DONE) && hc_nav().bsel == bs && hc_nav().bfirst == bf && bs > 40, "F3: SHIFT + is four pages (%d, window %d; four pages say %d / %d)", hc_nav().bsel, hc_nav().bfirst, bs, bf);
        for (int i = 0; i < 12; i++) {
            hc_nav_act(HCX_BROWSE, HCA_LIST_JUMP_DOWN);
        }
        CHECK(hc_nav().bsel == hc_browse_nsel() - 1, "F3: the last row (%d of %d)", hc_nav().bsel, hc_browse_nsel());
        for (int i = 0; i < 12; i++) {
            hc_nav_act(HCX_BROWSE_PICK, HCA_LIST_JUMP_UP);
        }
        CHECK(hc_nav().bsel == 0, "F3 pick: SHIFT - back to the first row (%d)", hc_nav().bsel);
    }
    // the legend names the jump only where the screen says it fits (the screen measures: hc_foot_set_fit); no line is added for it
    {
        char buf[320];
        hc_foot_page(buf, sizeof(buf), "x", HCX_MENU);
        CHECK(!strstr(buf, "SHIFT"), "no measure set: no jump in the legend: %s", buf);
        hc_foot_set_fit(fit_fn);
        g_fit_answer = false;
        g_fit_calls = 0;
        hc_foot_page(buf, sizeof(buf), "x", HCX_BROWSE);
        CHECK(g_fit_calls == 1 && !strstr(buf, "SHIFT") && strstr(buf, "+/- page"), "does not fit: the page keys only: %s", buf);
        g_fit_answer = true;
        hc_foot_page(buf, sizeof(buf), "x", HCX_BROWSE);
        CHECK(strstr(buf, "+/- page    SHIFT +/- 4 pages") != 0 && !strcmp(buf, g_fit_with), "fits: the jump is named after the page keys: %s", buf);
        hc_foot_set_fit(0);
    }
    printf("test_listpage: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
