// T192.2 P1/P4 (T192 D23): the host's key map as ONE table (host_core.cc).
//  - T192.2-S10: the legends the screen shows are GENERATED from the table; they equal the footers the screen showed before the cut (the strings below are the
//    expected values, kept from the old hostui.cc).
//  - the table: no (context, key) twice, HC_KEY_ANY last in its context, every intent has a name and the names round-trip, every intent is bound somewhere.
//  - resolve: the keys of each context take the intent the old on_key took (a sample per context, the corner cases of the old code).
#include "host_core.h"
#include "host_core_nav.h"
#include "host_core_txp.h"
#include "host_core_nd.h"
#include "romstart.h"
#include "setloc.h"
#include "keyboard.h"
#include <stdio.h>
#include <string.h>
#include <string>
#include <set>
#include <utility>
#include <vector>
#include "bootcfg.h"
#include "menulist.h"
#include "cfgswap.h"
#include "web_ramfs.h"
#include <map>

// the stubs of hostcore_stubs.cc
extern int stub_pic_calls, stub_pic_last, stub_keep_calls, stub_protect, stub_ftp, stub_load_default_calls, stub_video_sys, stub_video_hdmi;
extern bool stub_pic_ok, stub_pending, stub_video_moves;
extern std::vector<std::string> stub_calls;
extern bool stub_stage_ok, stub_lock_ok;
extern int stub_stage_cb_abort;
extern bool stub_fast_arm_ok, stub_fast_cycle;
extern int stub_fast_clear_calls, stub_bling_calls, stub_cor_origin;
extern int stub_av_applied, stub_avcol_applied, stub_av_core_calls;
struct StubJump { };

static int g_fail = 0, g_pass = 0;
#define CHECK(c) do { if (c) { g_pass++; } else { g_fail++; printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)
#define CHECK_S(a, b) do { std::string x_ = (a), y_ = (b); if (x_ == y_) { g_pass++; } else { g_fail++; printf("  FAIL %s:%d: \"%s\" != \"%s\"\n", __FILE__, __LINE__, x_.c_str(), y_.c_str()); } } while (0)

static void legends()
{
    CHECK_S(hc_foot(HCF_MENU), "UP/DOWN select    RETURN start    RIGHT configs    R check entry    SHIFT R check not ready    V picture");
    CHECK_S(hc_foot(HCF_BROWSE), "UP/DOWN select    SPACE mark    RETURN open    A add    S start    RIGHT configs    C copy    M move    E rename    N new folder    DEL delete    LEFT up    V picture");
    CHECK_S(hc_foot(HCF_EDIT), "UP/DOWN select    +/- move    A auto    C rename    RIGHT configs    DEL twice removes");
    CHECK_S(hc_foot(HCF_DOWNLOAD), "UP/DOWN select    RETURN or I install or update    D download    DEL remove    U update all    R read again    V picture");   // T328 D15, D16, D21; T239.4.2 D10: R
    CHECK_S(hc_foot(HCF_DL_NOU), "UP/DOWN select    RETURN or I install or update    D download    DEL remove    R read again    V picture");                   // D21: no row marked update
    CHECK_S(hc_foot(HCF_DL_BEFORE), "UP/DOWN select    RETURN or I install or update    D download    DEL remove    B change    U update all    R read again");   // T412 D5
    CHECK_S(hc_foot(HCF_DL_NOU_BEFORE), "UP/DOWN select    RETURN or I install or update    D download    DEL remove    B change    R read again");
    CHECK_S(hc_foot(HCF_SET), "UP/DOWN select    LEFT/RIGHT or RETURN change    1-5 tab    V picture    C colour test");                 // T328 D4: tab 1
    CHECK_S(hc_foot(HCF_SET_TAB), "UP/DOWN select    LEFT/RIGHT or RETURN change    1-5 tab");                                         // tabs 2-3
    CHECK_S(hc_foot(HCF_ET), "UP/DOWN select    LEFT/RIGHT or RETURN change    <- back");                                               // T328 D13: the Ethernet page
    CHECK_S(hc_foot(HCF_BR_MEDIA), "UP/DOWN select    RETURN open    F format as exFAT    O clear home folder    V picture");
    CHECK_S(hc_foot(HCF_BR_PLAIN), "UP/DOWN select    RETURN open folder    N new folder    O set home folder    LEFT up a folder    V picture");
    CHECK_S(hc_foot(HCF_BR_FILE), "UP/DOWN select    SPACE mark    C copy    M move    E rename    N new folder    DEL delete    LEFT up a folder    V picture");
    CHECK_S(hc_foot(HCF_BR_DIR), "UP/DOWN select    SPACE mark    RETURN open    C copy    M move    DEL delete    E rename    N new folder    H MultiCore folder    LEFT up a folder    V picture");
    CHECK_S(hc_foot(HCF_BR_MARKS), "UP/DOWN select    SPACE mark    C= A all    C= N none    C copy    M move    DEL delete    LEFT up a folder    V picture");      // T393
    CHECK_S(hc_foot(HCF_BR_PICK_COPY), "UP/DOWN select    RETURN opens a folder    LEFT up a folder    RETURN on .. or a file copies here    <- cancels");
    CHECK_S(hc_foot(HCF_BR_PICK_MOVE), "UP/DOWN select    RETURN opens a folder    LEFT up a folder    RETURN on .. or a file moves here    <- cancels");
    CHECK_S(hc_foot(HCF_BR_PICK_ROMS), "UP/DOWN select    RETURN opens    LEFT up    RETURN on .. or a file uses this folder    O clear ROM folder    <- cancels");      // T414 D12
    CHECK(hc_resolve(HCX_BROWSE_PICK, 'o') == HCA_BROWSE_HOME);
    CHECK_S(hc_foot(HCF_BR_ASK), "RETURN replaces the file    any other key cancels");
    CHECK_S(hc_foot(HCF_BR_ASK_REG), "RETURN or Y replaces the file    any other key cancels");      // T271 D14: Replace? Y/N
    CHECK_S(hc_foot(HCF_BR_TXP), "UP/DOWN select    SPACE mark    P register patch    C copy    M move    E rename    N new folder    DEL delete    LEFT up a folder    V picture");
    CHECK_S(hc_foot(HCF_BR_PATCH), "UP/DOWN select    SPACE mark    P make patch    C copy    M move    E rename    N new folder    DEL delete    LEFT up a folder    V picture");      // T292 P2: an application only
    CHECK_S(hc_foot(HCF_CFG_PATCH), "UP/DOWN pick    RETURN start    LEFT back    A auto");
    CHECK_S(hc_foot(HCF_BR_BACKUP), "UP/DOWN select    SPACE mark    A add    S start    R restore    C copy    M move    E rename    N new folder    DEL delete    LEFT up    V picture");
    CHECK_S(hc_foot(HCF_BR_TXU), "UP/DOWN select    SPACE mark    U update    C copy    M move    E rename    N new folder    DEL delete    LEFT up a folder    V picture");
    CHECK_S(hc_foot(HCF_BR_INSPECT), "UP/DOWN select    RIGHT open folder    LEFT up a folder    RETURN inspects a .cfw/.ue2    <- back");
    CHECK_S(hc_foot(HCF_BR_CFW), "UP/DOWN select    SPACE mark    A add    S start    P package    R restore    C copy    M move    E rename    N new folder    DEL delete    LEFT up    V picture");
    CHECK_S(hc_foot(HCF_CM_LIST), "UP/DOWN scroll    R ROM folder    I import ROMs    DEL delete the files of no core    <- back");
    CHECK_S(hc_foot(HCF_CM_ASK1), "Y continues    RETURN or any other key cancels (No)");
    CHECK_S(hc_foot(HCF_CM_ASK2), "Y deletes the entries listed    RETURN or any other key cancels (No)");
    CHECK_S(hc_foot(HCF_WM), "UP/DOWN select    LEFT/RIGHT or RETURN change    S AP list    M enter AP    L last AP    D disconnect    F forget    <- back");
    CHECK_S(hc_foot(HCF_PM), "UP/DOWN select    RETURN use this mode    LEFT back");      // T187 D5: the key bar of the Picture page
    CHECK(hc_resolve(HCX_PICMODES, KEY_RETURN) == HCA_PM_APPLY && hc_resolve(HCX_PICMODES, KEY_LEFT) == HCA_BACK && hc_resolve(HCX_PICMODES, KEY_ESCAPE) == HCA_BACK
          && hc_resolve(HCX_PICMODES, KEY_RIGHT) == HCA_NONE && hc_resolve(HCX_PICMODES, 'x') == HCA_NONE);
    CHECK(hc_resolve(HCX_PICMODES, 'v') == HCA_PICTURE_STEP);                                   // V opens the page; on the page it is the global key again
    CHECK(hc_resolve(HCX_SET, KEY_LEFT) == HCA_SET_DEC);       // the closed Picture row is a row of the list: LEFT / RIGHT are consumed in settings_key (Q-D5.1)
    CHECK_S(hc_foot(HCF_CM_EMPTY), "UP/DOWN scroll    R ROM folder    I import ROMs    <- back");
    CHECK_S(hc_nav_key(0), "F1");
    CHECK_S(hc_nav_key(1), "F3");
    CHECK_S(hc_nav_key(2), "F5");
    CHECK_S(hc_nav_key(3), "F7");
    CHECK_S(hc_nav_key(4), "F8");
    CHECK_S(hc_foot_of_view(2), hc_foot(HCF_DOWNLOAD));
    CHECK_S(hc_foot_of_view(3), hc_foot(HCF_EDIT));
    CHECK_S(hc_foot_of_view(4), hc_foot(HCF_SET));
}

static void table()
{
    int n;
    const HcKey *k = hc_keymap(&n);
    std::set<std::pair<int, int> > seen;
    int last_any[HCX_LIST + 1];            // the pseudo contexts HCX_GLOBAL (= HCX_N) and HCX_LIST are indexes too
    for (int i = 0; i <= HCX_LIST; i++) {
        last_any[i] = -1;
    }
    for (int i = 0; i < n; i++) {
        CHECK(seen.insert(std::make_pair((int)k[i].ctx, k[i].key)).second);       // no (context, key) twice
        CHECK(k[i].act > HCA_NONE && k[i].act < HCA_N);
        if (k[i].key == HC_KEY_ANY) {
            last_any[k[i].ctx] = i;
        }
    }
    for (int i = 0; i < n; i++) {
        CHECK(last_any[k[i].ctx] < 0 || i <= last_any[k[i].ctx]);                     // HC_KEY_ANY is the last entry of its context
    }
    for (int a = 1; a < HCA_N; a++) {
        CHECK(hc_act_name(a)[0]);
        CHECK(hc_act_by_name(hc_act_name(a)) == a);
        bool bound = false;
        for (int i = 0; i < n; i++) {
            bound = bound || k[i].act == a;
        }
        CHECK(bound);                                                              // an intent no key reaches would be dead
    }
    CHECK(hc_act_by_name("no.such") == HCA_NONE);
    CHECK(HC_IS_ACT_KEY(HC_ACT_KEY(HCA_ENTRY_START)) && !HC_IS_ACT_KEY(KEY_F8) && HC_ACT_OF_KEY(HC_ACT_KEY(HCA_ENTRY_START)) == HCA_ENTRY_START);
}

static void resolve()
{
    // the global keys beat the context's, except while a picture change waits
    CHECK(hc_resolve(HCX_MENU, KEY_F3) == HCA_NAV_BROWSE);
    CHECK(hc_resolve(HCX_COLORS, KEY_F8) == HCA_NAV_SETTINGS);
    CHECK(hc_resolve(HCX_COLORS, 'v') == HCA_PICTURE_STEP && hc_resolve(HCX_COLORS, 'V') == HCA_PICTURE_STEP);       // V is the picture even in the colour test
    CHECK(hc_resolve(HCX_PICTURE, KEY_F3) == HCA_PICTURE_KEEP && hc_resolve(HCX_PICTURE, KEY_RETURN) == HCA_PICTURE_KEEP && hc_resolve(HCX_PICTURE, 'v') == HCA_PICTURE_KEEP
          && hc_resolve(HCX_PICTURE, KEY_LEFT) == HCA_PICTURE_REVERT && hc_resolve(HCX_PICTURE, KEY_ESCAPE) == HCA_PICTURE_REVERT);   // T187 D5: LEFT / ESC goes back, V keeps like any key
    // the menu
    CHECK(hc_resolve(HCX_MENU, KEY_RETURN) == HCA_ENTRY_START && hc_resolve(HCX_MENU, 'r') == HCA_ENTRY_RECHECK && hc_resolve(HCX_MENU, 'R') == HCA_ENTRY_CHECK_ALL && hc_resolve(HCX_MENU, 'x') == HCA_NONE);
    // the browser: the normal mode, the pick, the inspect, the question
    CHECK(hc_resolve(HCX_BROWSE, KEY_DELETE) == HCA_BROWSE_DELETE && hc_resolve(HCX_BROWSE, KEY_BACK) == HCA_BROWSE_DELETE);
    CHECK(hc_resolve(HCX_BROWSE, KEY_RIGHT) == HCA_CONFIG_LIST);                                                // T198: RIGHT lists the configs of a core (the browser's hc_ui_input turns it into BROWSE_OPEN on a folder row; a pick enters through HCA_BROWSE_ENTER)
    CHECK(hc_resolve(HCX_BROWSE_PICK, KEY_RIGHT) == HCA_BROWSE_ENTER && hc_resolve(HCX_BROWSE_INSPECT, KEY_RIGHT) == HCA_BROWSE_ENTER);
    CHECK(hc_resolve(HCX_BROWSE_PICK, 'c') == HCA_NONE && hc_resolve(HCX_BROWSE_INSPECT, 'a') == HCA_NONE);           // the copy / add keys do nothing in a pick
    for (int c = 'a'; c <= 'z'; c++) {                                          // no letter of the browser and no DEL acts in a pick: no format, delete, move, unzip, add, start (V is the picture, on every page)
        CHECK(c == 'v' || ((c == 'o' || hc_resolve(HCX_BROWSE_PICK, c) == HCA_NONE) && hc_resolve(HCX_BROWSE_INSPECT, c) == HCA_NONE));
    }
    CHECK(hc_resolve(HCX_BROWSE_PICK, KEY_DELETE) == HCA_NONE && hc_resolve(HCX_BROWSE_PICK, KEY_BACK) == HCA_NONE && hc_resolve(HCX_BROWSE_INSPECT, KEY_DELETE) == HCA_NONE);
    CHECK(hc_resolve(HCX_BROWSE_PICK, KEY_BREAK) == HCA_BROWSE_PICK_CANCEL && hc_resolve(HCX_BROWSE_INSPECT, KEY_ESCAPE) == HCA_BROWSE_PICK_CANCEL);
    CHECK(hc_resolve(HCX_BROWSE_ASK, KEY_RETURN) == HCA_BROWSE_REPLACE && hc_resolve(HCX_BROWSE_ASK, 'y') == HCA_BROWSE_REPLACE_CANCEL && hc_resolve(HCX_BROWSE_ASK_REG, 'y') == HCA_BROWSE_REPLACE && hc_resolve(HCX_BROWSE_ASK_REG, 'N') == HCA_BROWSE_REPLACE_CANCEL && hc_resolve(HCX_BROWSE_ASK, KEY_ESCAPE) == HCA_BROWSE_REPLACE_CANCEL);
    // the editor
    CHECK(hc_resolve(HCX_EDIT, '+') == HCA_ENTRY_MOVE_UP && hc_resolve(HCX_EDIT, '=') == HCA_ENTRY_MOVE_UP && hc_resolve(HCX_EDIT, '-') == HCA_ENTRY_MOVE_DOWN);
    CHECK(hc_resolve(HCX_EDIT, KEY_BACK) == HCA_ENTRY_REMOVE && hc_resolve(HCX_EDIT, 'A') == HCA_ENTRY_DEFAULT && hc_resolve(HCX_EDIT, 'C') == HCA_ENTRY_RENAME);
    // the settings: LEFT is -1, RIGHT / SPACE +1, RETURN +1 (its own intent for the legend)
    CHECK(hc_resolve(HCX_SET, KEY_LEFT) == HCA_SET_DEC && hc_resolve(HCX_SET, KEY_RIGHT) == HCA_SET_INC && hc_resolve(HCX_SET, KEY_SPACE) == HCA_SET_INC && hc_resolve(HCX_SET, KEY_RETURN) == HCA_SET_ACTIVATE);
    // the WiFi page and Cores and ROMs
    CHECK(hc_resolve(HCX_WIFI, KEY_BREAK) == HCA_BACK && hc_resolve(HCX_WIFI, 'F') == HCA_WIFI_FORGET && hc_resolve(HCX_WIFI, 'f') == HCA_WIFI_FORGET);
    CHECK(hc_resolve(HCX_CORES, KEY_LEFT) == HCA_BACK && hc_resolve(HCX_CORES, KEY_BACK) == HCA_CORES_DELETE);
    CHECK(hc_resolve(HCX_CORES_ASK1, 'Y') == HCA_CORES_YES && hc_resolve(HCX_CORES_ASK1, KEY_RETURN) == HCA_CORES_NO && hc_resolve(HCX_CORES_ASK1, 'q') == HCA_CORES_NO);
    CHECK(hc_resolve(HCX_CORES_ASK2, KEY_UP) == HCA_CURSOR_UP);                                                  // the list still scrolls while the question is up
    // the colour test: X and x differ, only the lower case patterns
    CHECK(hc_resolve(HCX_COLORS, 'x') == HCA_COLORS_SINGLE && hc_resolve(HCX_COLORS, 'X') == HCA_COLORS_MULTI && hc_resolve(HCX_COLORS, 'r') == HCA_COLORS_PATTERN);
    CHECK(hc_resolve(HCX_COLORS, 'R') == HCA_NONE && hc_resolve(HCX_COLORS, KEY_RETURN) == HCA_COLORS_CLOSE);
    CHECK(hc_resolve(HCX_SET, 'C') == HCA_NET_COLORS && hc_resolve(HCX_SET, 'c') == HCA_NET_COLORS);                  // T328: the colour test is a key of F8 tab 1
    // T328 D1: the rail keys F1, F3, F5, F7, F8 name Boot menu, File Browser, Download, Edit menu, System; F7 no longer shows the network page, F5 no longer edits
    CHECK(hc_resolve(HCX_SET, KEY_F1) == HCA_NAV_MENU && hc_resolve(HCX_SET, KEY_F3) == HCA_NAV_BROWSE && hc_resolve(HCX_SET, KEY_F5) == HCA_NAV_DOWNLOAD
          && hc_resolve(HCX_SET, KEY_F7) == HCA_NAV_EDIT && hc_resolve(HCX_SET, KEY_F8) == HCA_NAV_SETTINGS);
    CHECK(hc_act_in_ctx(HCX_MENU, HCA_NAV_NET) && hc_resolve(HCX_MENU, KEY_F7) != HCA_NAV_NET);                        // "nav.net" is a name only (F8 tab 2), no key
    // T328 D4: the digits pick the tab; D5: the letters B, P, O are the action rows' keys; in no other context
    CHECK(hc_resolve(HCX_SET, '1') == HCA_SET_TAB1 && hc_resolve(HCX_SET, '2') == HCA_SET_TAB2 && hc_resolve(HCX_SET, '3') == HCA_SET_TAB3 && hc_resolve(HCX_SET, '4') == HCA_SET_TAB4 && hc_resolve(HCX_SET, '5') == HCA_SET_TAB5);
    // T352: tab 5 Network drives: T tests the connection, A adds and DEL removes (the registries' keys), the digit 5 picks the tab
    CHECK(hc_resolve(HCX_SET, 't') == HCA_ND_TEST && hc_resolve(HCX_SET, 'T') == HCA_ND_TEST && hc_resolve(HCX_WIFI, 't') == HCA_NONE && hc_resolve(HCX_MENU, 't') == HCA_NONE);
    CHECK_S(hc_foot(HCF_SET_ND), "UP/DOWN select    RETURN change    A add    DEL remove    T test    1-5 tab");
    CHECK(hc_resolve(HCX_SET, 'B') == HCA_SET_KEY_REPORT && hc_resolve(HCX_SET, 'p') == HCA_SET_KEY_CYCLE && hc_resolve(HCX_SET, 'O') == HCA_SET_KEY_OFF);
    CHECK(hc_resolve(HCX_WIFI, 'b') == HCA_NONE && hc_resolve(HCX_ETH, 'p') == HCA_NONE && hc_resolve(HCX_ETH, '2') == HCA_NONE && hc_resolve(HCX_MENU, 'o') == HCA_NONE);
    // T328 D13: the Ethernet page takes the WiFi page's cursor and change keys, ESC goes back
    CHECK(hc_resolve(HCX_ETH, KEY_RETURN) == HCA_WIFI_ACTIVATE && hc_resolve(HCX_ETH, KEY_LEFT) == HCA_WIFI_DEC && hc_resolve(HCX_ETH, KEY_RIGHT) == HCA_WIFI_INC
          && hc_resolve(HCX_ETH, KEY_ESCAPE) == HCA_BACK && hc_resolve(HCX_ETH, KEY_UP) == HCA_CURSOR_UP);
    // an intent that no key reaches in a context does nothing there
    CHECK(hc_act_in_ctx(HCX_WIFI, HCA_WIFI_SCAN) && !hc_act_in_ctx(HCX_SET, HCA_WIFI_SCAN) && hc_act_in_ctx(HCX_SET, HCA_NAV_MENU));
}

// ---- the boot menu commands (T192.2-S2): each one equals the old call path of hostui.cc on the same boot.cfg ----------------------------------------------
static std::string g_disk;                 // what the board's boot.cfg holds
static bool g_disk_ok = true, g_disk_save_ok = true, g_disk_absent;   // g_disk_ok false: boot.cfg is there or may be and cannot be read (-1); g_disk_absent: certainly not there (-2)
static int g_saves, g_changed;
static int p_load(char *buf, int cap)
{
    if (g_disk_absent) return -2;
    if (!g_disk_ok) return -1;
    int n = (int)g_disk.size() < cap ? (int)g_disk.size() : cap;
    memcpy(buf, g_disk.data(), n);
    return n;
}
static bool p_save(const char *text, int n)
{
    g_saves++;
    if (!g_disk_save_ok) return false;
    g_disk.assign(text, n);
    return true;
}
static void p_changed() { g_changed++; }
static std::string g_state_disk;           // what the board's Flash:/trx/boot.state holds
static bool g_state_present, g_state_save_ok = true;
static int g_state_saves;
static bool g_state_bad;                   // T360: it is there and cannot be read
static int p_sload(char *buf, int cap)
{
    if (g_state_bad) return -2;
    if (!g_state_present) return -1;
    int n = (int)g_state_disk.size() < cap ? (int)g_state_disk.size() : cap;
    memcpy(buf, g_state_disk.data(), n);
    return n;
}
static bool p_ssave(const char *text, int n)
{
    g_state_saves++;
    if (!g_state_save_ok) return false;
    g_state_disk.assign(text, n);
    g_state_present = true;
    return true;
}
static void state_reset() { g_state_disk.clear(); g_state_present = false; g_state_save_ok = true; g_state_saves = 0; }

static const char *FIXTURE =
    "countdown=0\ndirect=0\ndefault=1\n"
    "core=/SD/a.cor|Alpha|aa|100|7|1\ncore=/SD/b.cor|Beta|bb|200|8|2\ncore=/SD/c.cor|Gamma|cc|300|9|3\n";

static std::string fmt(const BootCfg &c)
{
    static char b[BOOT_LIST_TEXT_MAX];
    int n = bootcfg_format(&c, b, sizeof(b));
    return n < 0 ? std::string() : std::string(b, n);
}

// T358 D13: the answer to "two media have your serial number" is the key 1 or 2 of the boot menu's table: written through the platform, once, and only while the question is up
static bool g_ptr_ok = true;
static std::string g_ptr_txt;
static bool p_psave(const char *t, int n) { if (g_ptr_ok) { g_ptr_txt.assign(t, n); } return g_ptr_ok; }
static void pick_medium_key()
{
    static const HcPlatform plat = { p_load, p_save, p_changed, 0, 0, 0, 0, p_sload, p_ssave, 0, 0, 0, 0, 0, 0, p_psave };
    hc_init(&plat);
    CHECK(hc_resolve(HCX_MENU, '1') == HCA_SETLOC_PICK1 && hc_resolve(HCX_MENU, '2') == HCA_SETLOC_PICK2 && hc_resolve(HCX_SET, '1') != HCA_SETLOC_PICK1);
    SetLocState &s = setloc_global();
    const SetLocState keep = s;
    CHECK(hc_pick_medium(0) == 0);                                    // no question: nothing happens
    s.mc = SETM_USB; s.settings_in_mc = true; s.serial = 0x77; s.state = SETS_AMBIGUOUS; s.namb = 2;
    snprintf(s.amb_name[0], sizeof(s.amb_name[0]), "USB0"); snprintf(s.amb_name[1], sizeof(s.amb_name[1]), "USB1"); s.amb_mib[0] = 1000; s.amb_mib[1] = 2000;
    g_ptr_ok = false;
    CHECK(hc_pick_medium(1) == -1 && !s.picked);                      // not saved: not answered
    g_ptr_ok = true;
    CHECK(hc_pick_medium(2) == 0 && hc_pick_medium(1) == 1 && s.picked && g_ptr_txt.find("pick=USB1:") != std::string::npos);
    g_ptr_txt.clear();
    CHECK(hc_pick_medium(0) == 0 && g_ptr_txt.empty());               // answered once
    s = keep;
}

static void commands()
{
    pick_medium_key();
    static const HcPlatform plat = { p_load, p_save, p_changed, 0, 0, 0, 0, p_sload, p_ssave };
    hc_init(&plat);
    BootCfg ref;
    auto fresh = [&]() { bootcfg_init(&ref); bootcfg_parse(&ref, FIXTURE); state_reset(); hc_cfg_reset(FIXTURE); g_saves = g_changed = 0; g_disk.clear(); g_disk_ok = g_disk_save_ok = true; g_disk_absent = false; };

    // the start state: empty, not loaded, not edited; a reset loads
    hc_cfg_clear();
    CHECK(!hc_cfg_loaded() && !hc_cfg_edited() && hc_cfg().n == 0);
    fresh();
    CHECK(hc_cfg_loaded() && !hc_cfg_edited() && hc_cfg().n == 3 && fmt(hc_cfg()) == fmt(ref));

    // move: the old path was bootcfg_move then the save
    fresh();
    bootcfg_move(&ref, 1, -1);
    CHECK(hc_entry_move(1, -1) == HCR_OK && fmt(hc_cfg()) == fmt(ref) && g_disk.empty() && g_saves == 0 && g_changed == 1 && hc_cfg_edited() && hc_order_pending());   // T347 D5: in memory, written later
    CHECK(hc_cfg().def == 0);                                                 // the default follows
    CHECK(hc_order_flush() == HCR_OK && g_disk == fmt(ref) && g_saves == 1 && !hc_order_pending() && hc_order_flush() == HCR_REFUSED);
    // default
    fresh();
    ref.def = 2;
    CHECK(hc_entry_default(2) == HCR_OK && fmt(hc_cfg()) == fmt(ref) && g_disk == fmt(ref));
    // remove
    fresh();
    bootcfg_remove(&ref, 0);
    CHECK(hc_entry_remove(0) == HCR_OK && fmt(hc_cfg()) == fmt(ref) && g_disk == fmt(ref) && hc_cfg().n == 2);
    // rename: a good name, then a refused one saves nothing
    fresh();
    bootcfg_rename(&ref, 2, "Gamma 2");
    CHECK(hc_entry_rename(2, "Gamma 2") == HCR_OK && fmt(hc_cfg()) == fmt(ref) && g_disk == fmt(ref));
    int saves = g_saves, changed = g_changed;
    CHECK(hc_entry_rename(2, "a|b") == HCR_REFUSED && fmt(hc_cfg()) == fmt(ref) && g_saves == saves && g_changed == changed);
    CHECK(hc_entry_rename(2, "") == HCR_REFUSED && hc_entry_rename(9, "x") == HCR_REFUSED);
    // add: a good entry; a name with '|' is refused and nothing is saved; a full menu is refused
    fresh();
    bootcfg_add(&ref, "Delta", "/SD/d.cor", "dd", 400, 10, 4);
    CHECK(hc_entry_add("Delta", "/SD/d.cor", "dd", 400, 10, 4) == HCR_OK && fmt(hc_cfg()) == fmt(ref) && g_disk == fmt(ref));
    saves = g_saves;
    CHECK(hc_entry_add("D|elta", "/SD/e.cor", "ee", 1, 1, 1) == HCR_REFUSED && g_saves == saves && hc_cfg().n == 4);
    for (int i = hc_cfg().n; i < BOOT_MAX; i++) {
        char nm[16], pa[32];
        snprintf(nm, sizeof(nm), "E%d", i);
        snprintf(pa, sizeof(pa), "/SD/x%d.cor", i);
        CHECK(hc_entry_add(nm, pa, "", 1, 1, 1) == HCR_OK);
    }
    CHECK(hc_entry_add("one too many", "/SD/y.cor", "", 1, 1, 1) == HCR_REFUSED && hc_cfg().n == BOOT_MAX);
    // T254 D7: A on a firmware whose entry still has the name A gave it before T254 (the .bit header's) renames the entry in the same
    // save; an entry with another name keeps it (T198 D17); the rename goes by the path, never by the name alone
    fresh();
    bootcfg_rename(&ref, 1, "Gideon 3.15");
    bootcfg_add(&ref, "Gideon 3.15", "/SD/b.cor", "", 5, 6, 0);
    CHECK(hc_entry_add("Gideon 3.15", "/SD/b.cor", "", 5, 6, 0, "Beta") == HCR_OK && fmt(hc_cfg()) == fmt(ref) && g_disk == fmt(ref) && g_saves == 1);
    fresh();
    bootcfg_add(&ref, "Gideon 3.15", "/SD/b.cor", "", 5, 6, 0);
    CHECK(hc_entry_add("Gideon 3.15", "/SD/b.cor", "", 5, 6, 0, "u64_mk2_artix 2026/10/25 12:00:00") == HCR_OK && fmt(hc_cfg()) == fmt(ref)
          && !strcmp(hc_cfg().e[1].name, "Beta"));
    fresh();
    bootcfg_add(&ref, "Gideon 3.15", "/SD/n.cor", "", 5, 6, 0);
    CHECK(hc_entry_add("Gideon 3.15", "/SD/n.cor", "", 5, 6, 0, "Alpha") == HCR_OK && fmt(hc_cfg()) == fmt(ref) && !strcmp(hc_cfg().e[0].name, "Alpha"));
    // T290 D8 S18: the boot behaviour is one setting: set by value, cycled forward and back; every change is written at once; a value out of range changes nothing
    fresh();
    CHECK(hc_cfg().boot == BOOT_MENU);
    ref.boot = BOOT_AUTO;
    CHECK(hc_boot_set(BOOT_AUTO) == HCR_OK && fmt(hc_cfg()) == fmt(ref) && g_disk == fmt(ref) && g_saves == 1 && hc_cfg().boot == BOOT_AUTO);
    CHECK(hc_boot_set(7) == HCR_REFUSED && hc_boot_set(-1) == HCR_REFUSED && hc_cfg().boot == BOOT_AUTO && g_saves == 1);
    CHECK(hc_boot_cycle(+1) == HCR_OK && hc_cfg().boot == BOOT_LAST);
    CHECK(hc_boot_cycle(+1) == HCR_OK && hc_cfg().boot == BOOT_MENU);
    CHECK(hc_boot_cycle(+1) == HCR_OK && hc_cfg().boot == BOOT_AUTO);                 // Auto, Last, Menu, round
    CHECK(hc_boot_cycle(-1) == HCR_OK && hc_cfg().boot == BOOT_MENU);
    CHECK(hc_boot_cycle(-1) == HCR_OK && hc_cfg().boot == BOOT_LAST);
    CHECK(g_state_disk == "boot=last\n" && g_disk.find("direct=1\n") != std::string::npos && g_disk.find("boot=") == std::string::npos);
    // boot.state is written only when its text changes (flash wear): a change of the entries or of the picture writes boot.cfg alone
    int ss = g_state_saves;
    CHECK(hc_entry_default(1) == HCR_OK && g_state_saves == ss);
    CHECK(hc_boot_set(BOOT_MENU) == HCR_OK && g_state_saves == ss + 1 && g_state_disk == "boot=menu\n" && g_disk.find("direct=0\n") != std::string::npos);
    // a save of boot.state that fails is a failed save (the change stays in memory)
    g_state_save_ok = false;
    CHECK(hc_boot_set(BOOT_LAST) == HCR_SAVE_FAILED && hc_cfg().boot == BOOT_LAST);
    g_state_save_ok = true;
    // S19 (older core application): a core application built before T290 D8 rewrites boot.cfg through its own BootCfg and drops what it does not know; boot.state is not its file
    fresh();
    CHECK(hc_boot_set(BOOT_LAST) == HCR_OK && hc_cfg().n == 3);
    {
        BootCfg app;                                                          // the core application's round trip
        bootcfg_parse(&app, g_disk.c_str());
        static char t[BOOT_LIST_TEXT_MAX];
        int tn = bootcfg_format(&app, t, sizeof(t));
        CHECK(tn > 0);
        g_disk.assign(t, tn);
    }
    hc_cfg_clear();
    CHECK(hc_cfg_try_load() && hc_cfg().boot == BOOT_LAST && hc_cfg().n == 3);
    // no boot.state (the first start after the update, a downgrade and an upgrade): direct= decides, boot.state is written at the next change
    state_reset();
    hc_cfg_clear();
    CHECK(hc_cfg_try_load() && hc_cfg().boot == BOOT_AUTO && g_state_saves == 0);
    CHECK(hc_boot_set(BOOT_LAST) == HCR_OK && g_state_disk == "boot=last\n");
    // boot.state against direct=: an older host changed the row to Menu in boot.cfg (direct=0): the file wins over the state
    g_state_disk = "boot=last\nlast=/SD/a.cor|\n"; g_state_present = true;
    g_disk = "direct=0\ndefault=1\ncore=/SD/a.cor|Alpha|aa|100|7|1\n";
    hc_cfg_clear();
    CHECK(hc_cfg_try_load() && hc_cfg().boot == BOOT_MENU && !strcmp(hc_cfg().last_path, "/SD/a.cor"));
    // a save that fails: the change stays in memory, the result says so (the screen shows its note)
    fresh();
    g_disk_save_ok = false;
    bootcfg_move(&ref, 2, -1);
    CHECK(hc_entry_move(2, -1) == HCR_OK && hc_order_flush() == HCR_SAVE_FAILED && fmt(hc_cfg()) == fmt(ref) && g_disk.empty() && hc_cfg_edited() && hc_order_pending());   // the move stays in memory and pending
    // #528: the drive was held by another job; free again, one save brings the list and the settings
    g_disk_save_ok = true;
    CHECK(hc_cfg_save_all() == HCR_OK && fmt(hc_cfg()) == g_disk && !hc_order_pending());
    g_disk_save_ok = false;

    // try_load: nothing readable yet = false and nothing changed; then the file is read, a late boot.cfg is not "edited"
    hc_cfg_clear();
    g_disk_save_ok = true;
    g_disk_ok = false;
    stub_load_default_calls = 0;
    CHECK(!hc_cfg_try_load() && !hc_cfg_loaded() && stub_load_default_calls == 0);
    g_disk_ok = true;
    g_disk = FIXTURE;
    g_saves = 0;
    CHECK(hc_cfg_try_load() && hc_cfg_loaded() && !hc_cfg_edited() && hc_cfg().n == 3 && hc_cfg().def == 1 && g_saves == 0 && stub_load_default_calls == 1);
    // ... a boot.cfg with the old video= moves it to host.cfg once and rewrites the file without it
    hc_cfg_clear();
    g_disk = std::string(FIXTURE) + "video=0,2\n";
    stub_video_moves = true;
    g_saves = 0;
    CHECK(hc_cfg_try_load() && stub_video_sys == 0 && stub_video_hdmi == 2 && g_saves == 1 && hc_cfg().vid_sys == -1 && hc_cfg().vid_hdmi == -1 && g_disk.find("video=-1,-1\n") != std::string::npos && stub_av_applied == 1);
    stub_video_moves = false;

    // the module settings go through the core
    hc_protect_set(true);
    CHECK(stub_protect == 1);
    hc_protect_set(false);
    CHECK(stub_protect == 0);
    hc_ftp_set(true);
    CHECK(stub_ftp == 1);
    // T265 P4: the A/V port setting is kept in boot.cfg `video=` and written to the host at once
    g_saves = 0;
    hc_av_set(false);
    CHECK(hc_cfg().vid_av == 0 && stub_av_applied == 0 && g_saves == 1 && g_disk.find(",0\n") != std::string::npos);
    hc_av_set(1);
    CHECK(hc_cfg().vid_av == 1 && stub_av_applied == 1 && g_saves == 2);
    hc_av_set(2);                                     // T259 P5: S-Video, stored as 2 and written as 2
    CHECK(hc_cfg().vid_av == 2 && stub_av_applied == 2 && g_saves == 3 && g_disk.find(",2\n") != std::string::npos);
    // T259 D32: the colour system is the fourth field (Auto is not written), goes out with the mode, a mode change keeps it
    hc_avcol_set(1);
    CHECK(hc_cfg().vid_avcol == 1 && stub_avcol_applied == 1 && stub_av_applied == 2 && g_disk.find(",2,1\n") != std::string::npos);
    hc_avcol_set(2);
    CHECK(hc_cfg().vid_avcol == 2 && stub_avcol_applied == 2 && g_disk.find(",2,2\n") != std::string::npos);
    hc_av_set(1);
    CHECK(hc_cfg().vid_av == 1 && hc_cfg().vid_avcol == 2 && stub_av_applied == 1 && stub_avcol_applied == 2 && g_disk.find(",1,2\n") != std::string::npos);
    hc_avcol_set(0);
    CHECK(hc_cfg().vid_avcol == 0 && stub_avcol_applied == 0 && g_disk.find(",1,") == std::string::npos);
    hc_av_set(1);
    char why[64] = "";
    stub_pic_ok = true;
    CHECK(hc_picture_set(2, why, sizeof(why)) && stub_pic_last == 2);
    stub_pic_ok = false;
    CHECK(!hc_picture_set(4, why, sizeof(why)) && !strcmp(why, "the screen does not name it"));
    stub_pending = true;
    CHECK(hc_picture_keep());
    stub_pending = false;
    CHECK(!hc_picture_keep());
}

// ---- the start sequence (T192.2-S6, S7, S8, S13): the order of the calls, the last checks, the lock rule, one start at a time ------------------------
// The fakes of hostcore_stubs.cc and the hooks below write ONE list, in the order things happened.
static int g_abort_at, g_pn;                        // progress() answers "abort" at this call (1-based); 0 never
static bool g_key_abort, g_nested;                  // the last key check says abort; the first progress call tries a second start
static std::string g_nested_why;
static HcStartHooks g_h;
static int g_cfg_failed;

static void ev(const std::string &s) { stub_calls.push_back(s); }
static int h_progress(int step, int pct, const char *, void *)
{
    g_pn++;
    ev("progress " + std::to_string(step) + " " + std::to_string(pct));
    if (g_nested && g_pn == 1) {
        HcStartEntry e2 = { "/SD/b.cor", false, 0, false };
        const char *w = hc_start_sequence(e2, HC_START_MENU, g_h, 0);
        g_nested_why = w ? w : "(null)";
    }
    return g_abort_at && g_pn == g_abort_at;
}
static bool h_abort_key(void *) { ev("abort_key"); return g_key_abort; }
static void h_pause(void *, int ms) { ev("pause " + std::to_string(ms)); }
static void h_settle(void *) { ev("settle"); }
static void h_lap(void *, const char *w) { ev(w ? std::string("lap ") + w : std::string("lap start")); }
static void h_before(void *, bool full) { ev(full ? "before_jump full" : "before_jump core"); }
static void h_cfg_failed(void *) { g_cfg_failed++; ev("cfg_failed"); }

struct SeqRun {
    std::string calls, why;
    bool jumped, staged;
};
static std::string join(const std::vector<std::string> &v)
{
    std::string o;
    for (size_t i = 0; i < v.size(); i++) {
        o += (i ? "|" : "") + v[i];
    }
    return o;
}
static SeqRun run_seq(bool full, bool trusted, bool verify, int mode, int abort_at = 0, bool key_abort = false, const char *path = "/SD/a.cor")
{
    static BootEntry be;
    g_h = { h_progress, h_abort_key, h_pause, h_settle, h_lap, h_before, 0, h_cfg_failed };
    stub_calls.clear();
    g_pn = 0;
    g_abort_at = abort_at;
    g_key_abort = key_abort;
    HcStartEntry e = { path, full, trusted ? &be : 0, verify };
    HcStartOutcome oc;
    SeqRun r;
    r.jumped = false;
    const char *w = 0;
    try {
        w = hc_start_sequence(e, mode, g_h, &oc);
    } catch (StubJump &) {
        r.jumped = true;
    }
    r.why = w ? w : "";
    r.staged = oc.staged;
    r.calls = join(stub_calls);
    return r;
}
static bool has(const std::string &hay, const char *needle) { return hay.find(needle) != std::string::npos; }

static void start_sequence()
{
    stub_lock_ok = true;
    g_nested = false;
    // T284 S3: a .cor that is no large core (a partial core of 0.3.x) starts nothing, menu and direct start alike: the sequence refuses it with the partial message, calls no stage, no lock, no jump
    SeqRun r = run_seq(false, true, false, HC_START_MENU);
    CHECK_S(r.why, cor_result_str(COR_ERR_PARTIAL));
    CHECK(!r.jumped && !r.staged && !has(r.calls, "legacy_stage") && !has(r.calls, "lock_flash") && !hc_start_running());
    r = run_seq(false, true, false, HC_START_DIRECT);
    CHECK_S(r.why, cor_result_str(COR_ERR_PARTIAL));
    CHECK(!r.jumped && !r.staged && r.calls == "lap start");
    // a firmware (a .cfw, a large .cor): the menu: stage, the last steps, the key check, the lock, jump; the direct start: stage, the check, the lock, jump
    r = run_seq(true, false, false, HC_START_MENU);
    CHECK_S(r.calls, "lap start|legacy_stage|progress 0 50|lap firmware ready|progress 2 100|progress 3 -1|progress 4 -1|settle|pause 200|abort_key|fast_oneshot|lock_flash|av_core|before_jump full|legacy_jump");   // T297 D8: every large core is armed
    r = run_seq(true, false, true, HC_START_MENU);
    CHECK(has(r.calls, "legacy_stage verify|"));      // a firmware started once is checked
    r = run_seq(true, false, false, HC_START_DIRECT);
    CHECK_S(r.calls, "lap start|legacy_stage|progress 0 50|progress 0 0|lap firmware ready|fast_oneshot|lock_flash|av_core|before_jump full|legacy_jump");

    // #541 (T148 D15): the host makes the core folder before it starts a core of ours, not for a stock firmware; a folder that cannot be made is logged and stops nothing
    {
        static std::vector<std::string> made, lines;
        static bool ok;
        HcPlatform plat = { p_load, p_save, p_changed, 0, [](const char *l) { lines.push_back(l); } };
        plat.core_folder = [](const char *p, char *failed, int cap) { made.push_back(p); snprintf(failed, cap, "%s", ok ? "" : "/SD/a/roms"); return ok; };
        hc_init(&plat);
        ok = true;
        r = run_seq(true, false, false, HC_START_MENU);
        CHECK(made.size() == 1 && made[0] == "/SD/a.cor");
        r = run_seq(true, false, false, HC_START_MENU, 0, false, "/SD/a.cfw");
        CHECK(made.size() == 1);
        ok = false;
        lines.clear();
        r = run_seq(true, false, false, HC_START_DIRECT);
        CHECK(made.size() == 2 && r.jumped);
        bool told = false;
        for (size_t i = 0; i < lines.size(); i++) told = told || lines[i] == "[host] core folder: cannot make /SD/a/roms";
        CHECK(told);
        // T360: the power went between the two renames of a change of the core's settings (cfgswap.h): the direct start puts the file right before the core reads it, the menu's start as well;
        // with nothing to repair it costs one look-up; a stock firmware has no such file
        struct CountFs : RamFs { int stats = 0; bool stat(const char *p, FoStat *st) { stats++; return RamFs::stat(p, st); } };
        static CountFs disk;
        plat.settle_cfg = [](const char *p) { stub_calls.push_back(std::string("settle_cfg ") + p); cfgswap_settle(&disk, "/SD/a/a.cfg"); };
        hc_init(&plat);
        for (int mode : { HC_START_DIRECT, HC_START_MENU }) {
            disk.files.clear();
            disk.files["/SD/a/a.bak"] = Bytes(3, 'o');
            disk.files["/SD/a/a.tmp"] = Bytes(4, 'n');
            r = run_seq(true, false, false, mode);
            CHECK(r.jumped && r.calls.find("settle_cfg /SD/a.cor") < r.calls.find("fast_oneshot"));
            CHECK(disk.files.count("/SD/a/a.cfg") && disk.files["/SD/a/a.cfg"] == Bytes(4, 'n') && disk.files.size() == 1);
            disk.stats = 0;
            r = run_seq(true, false, false, mode);
            CHECK(r.jumped && disk.stats == 1);
        }
        r = run_seq(true, false, false, HC_START_DIRECT, 0, false, "/SD/a.cfw");
        CHECK(!has(r.calls, "settle_cfg"));
        static const HcPlatform none = { p_load, p_save, p_changed };
        hc_init(&none);
    }
    // T414 S2: the search for the ROMs comes after the staging, before the last point to stop; not for a stock firmware; RI_STOPPED stops the start, RI_FAILED says why
    {
        static int rc;
        HcPlatform plat = { p_load, p_save, p_changed };
        plat.roms = [](const char *p, const HcStartHooks &, bool direct, const char **why) { stub_calls.push_back(std::string(direct ? "roms direct " : "roms ") + p); *why = "x.bin not copied: full"; return rc; };
        hc_init(&plat);
        rc = RI_GO;
        r = run_seq(true, false, false, HC_START_MENU);
        CHECK(r.jumped && r.calls.find("legacy_stage") < r.calls.find("roms /SD/a.cor") && r.calls.find("roms /SD/a.cor") < r.calls.find("progress 2 100"));
        rc = RI_STOPPED;
        r = run_seq(true, false, false, HC_START_DIRECT);
        CHECK(!r.jumped && r.why == CORE_ABORTED && has(r.calls, "roms direct /SD/a.cor"));
        rc = RI_FAILED;
        r = run_seq(true, false, false, HC_START_MENU);
        CHECK(!r.jumped && r.why == "x.bin not copied: full" && !has(r.calls, "lock_flash"));
        r = run_seq(true, false, false, HC_START_MENU, 0, false, "/SD/a.cfw");
        CHECK(!has(r.calls, "roms"));
        static const HcPlatform none = { p_load, p_save, p_changed };
        hc_init(&none);
    }
    // T290 D9: a stock firmware (.cfw): menu start and direct start alike write a one-shot record and ask for the power cycle (nothing after it when it goes out), and start from
    // here when it cannot; the host writes no persistent record; a large .cor leaves no record
    stub_fast_arm_ok = true;
    stub_fast_cycle = true;
    stub_fast_clear_calls = 0;
    r = run_seq(true, false, false, HC_START_DIRECT, 0, false, "/SD/stock.cfw");
    CHECK_S(r.calls, "lap start|legacy_stage|progress 0 50|progress 0 0|lap firmware ready|fast_oneshot");
    CHECK(r.jumped && !has(r.calls, "lock_flash") && !has(r.calls, "legacy_jump") && !has(r.calls, "persistent"));
    stub_fast_cycle = false;                                          // the power cycle cannot go out: the old start
    r = run_seq(true, false, false, HC_START_DIRECT, 0, false, "/SD/stock.cfw");
    CHECK_S(r.calls, "lap start|legacy_stage|progress 0 50|progress 0 0|lap firmware ready|fast_oneshot|lock_flash|av_core|before_jump full|legacy_jump");
    stub_fast_cycle = true;
    r = run_seq(true, false, false, HC_START_MENU, 0, false, "/SD/stock.cfw");
    CHECK_S(r.calls, "lap start|legacy_stage|progress 0 50|lap firmware ready|progress 2 100|progress 3 -1|progress 4 -1|settle|pause 200|abort_key|fast_oneshot");
    CHECK(r.jumped && !has(r.calls, "lock_flash") && !has(r.calls, "legacy_jump"));
    stub_fast_cycle = false;
    r = run_seq(true, false, false, HC_START_MENU, 0, false, "/SD/stock.cfw");
    CHECK_S(r.calls, "lap start|legacy_stage|progress 0 50|lap firmware ready|progress 2 100|progress 3 -1|progress 4 -1|settle|pause 200|abort_key|fast_oneshot|lock_flash|av_core|before_jump full|legacy_jump");
    stub_fast_clear_calls = 0;
    // T297 S3 (D8): a large .cor of ours arms the one-shot like a stock firmware, and the power cycle (nothing after it when it goes out)
    stub_fast_cycle = true;
    r = run_seq(true, false, false, HC_START_DIRECT);
    CHECK_S(r.calls, "lap start|legacy_stage|progress 0 50|progress 0 0|lap firmware ready|fast_oneshot");
    CHECK(r.jumped && !has(r.calls, "lock_flash") && !has(r.calls, "legacy_jump") && !has(r.calls, "restage"));
    stub_fast_cycle = false;
    r = run_seq(true, false, false, HC_START_MENU);
    CHECK(has(r.calls, "|abort_key|fast_oneshot|lock_flash|") && has(r.calls, "legacy_jump") && stub_fast_clear_calls == 0);
    // a .cor converted from or backed up as a stock firmware (commodore-121.cor) arms like a .cfw (T290 review of 65cb23d6c)
    stub_cor_origin = 2;                                              // COR_ORIGIN_BACKUP
    stub_fast_cycle = true;
    r = run_seq(true, false, false, HC_START_DIRECT, 0, false, "/SD/commodore-121.cor");
    CHECK_S(r.calls, "lap start|legacy_stage|progress 0 50|progress 0 0|lap firmware ready|fast_oneshot");
    CHECK(r.jumped && !has(r.calls, "persistent"));
    stub_fast_cycle = false;
    stub_cor_origin = 0;

    // the lock for a firmware (menu and direct)
    for (int mode = 0; mode < 2; mode++) {
        r = run_seq(true, false, false, mode);
        CHECK(has(r.calls, "lock_flash") && r.jumped);
    }
    // a lock that did not take refuses the start: no jump, the reason is the lock's
    stub_lock_ok = false;
    for (int mode = 0; mode < 2; mode++) {
        r = run_seq(true, false, false, mode);
        CHECK(!r.jumped && has(r.calls, "lock_flash") && !has(r.calls, "legacy_jump"));
        CHECK_S(r.why, "the flash could not be protected (the status register did not take it); nothing was started");
    }
    stub_lock_ok = true;

    // the last checks: the firmware stops before the lock
    r = run_seq(true, false, false, HC_START_MENU, 2);
    CHECK_S(r.why, CORE_ABORTED);
    CHECK(!r.jumped && !has(r.calls, "lock_flash") && !has(r.calls, "legacy_jump"));
    r = run_seq(true, false, false, HC_START_MENU, 0, true);
    CHECK_S(r.why, CORE_ABORTED);
    CHECK(!r.jumped && !has(r.calls, "lock_flash"));
    r = run_seq(true, false, false, HC_START_DIRECT, 2);
    CHECK_S(r.why, CORE_ABORTED);
    CHECK(!r.jumped && !has(r.calls, "lock_flash"));
    // T297: the staging outcome (S2 in the flash, S1 copied) and the start log line (S7, also for the direct boot); the in-flash start stages no application, so a start that
    // cannot cycle the power reads it for the hand-over from here (D5)
    {
        static std::vector<std::string> lines;
        static std::vector<std::string> rec;                               // T297 M2: what reaches startlog.txt (through the platform's record hook)
        static const HcPlatform plat = { p_load, p_save, p_changed, 0, [](const char *l) { lines.push_back(l); }, 0, 0, 0, 0,
                                         [](const char *l) { rec.push_back(l); }, []() { stub_calls.push_back("record_flush"); }, 0 };
        hc_init(&plat);
        extern bool stub_in_flash, stub_restage_ok;
        auto line_with = [&](const char *needle) {
            for (size_t i = 0; i < lines.size(); i++) {
                if (lines[i].find(needle) != std::string::npos) {
                    return lines[i];
                }
            }
            return std::string("(none)");
        };
        stub_in_flash = true;
        stub_fast_cycle = true;
        lines.clear();
        r = run_seq(true, false, false, HC_START_DIRECT);                  // S2 + S3: in the flash, an own large core: arm, power cycle, nothing else
        CHECK_S(r.calls, "lap start|legacy_stage|progress 0 50|progress 0 0|lap firmware ready|record_flush|fast_oneshot");
        CHECK(r.jumped && !has(r.calls, "restage") && !has(r.calls, "lock_flash"));
        CHECK_S(line_with("staging:"), "[host] staging: core in flash (checked 4000 ms), 4100 ms in all, largest free flash run 2000 KiB");
        CHECK(rec.size() == 2 && rec[0] == "staging: core in flash (checked 4000 ms), 4100 ms in all, largest free flash run 2000 KiB" && !rec[1].compare(0, 43, "start by a power cycle of the ESP32 module:"));   // M2: the same line, no prefix, in the start log
        r = run_seq(true, false, false, HC_START_MENU);                    // T356 D3: a core that was in the flash copied nothing: its steps after the check have no bar
        CHECK(has(r.calls, "|progress 2 -1|progress 3 -1|progress 4 -1|"));
        rec.clear();
        stub_fast_cycle = false;                                           // the power cycle does not go out: the application is staged, then the start from here
        r = run_seq(true, false, false, HC_START_DIRECT);
        CHECK_S(r.calls, "lap start|legacy_stage|progress 0 50|progress 0 0|lap firmware ready|record_flush|fast_oneshot|record_flush|restage|lock_flash|av_core|before_jump full|legacy_jump");
        stub_restage_ok = false;                                           // ... and cannot read it: the start stops with the reason, nothing is handed over
        r = run_seq(true, false, false, HC_START_DIRECT);
        CHECK(!r.jumped && r.why == "stub: cannot read the application" && !has(r.calls, "lock_flash") && !has(r.calls, "legacy_jump"));
        stub_restage_ok = true;
        stub_in_flash = false;                                             // S1: copied; the application is in RAM already, no second read
        stub_fast_cycle = false;
        lines.clear();
        rec.clear();
        r = run_seq(true, false, false, HC_START_MENU);
        CHECK(!has(r.calls, "restage") && has(r.calls, "fast_oneshot"));
        CHECK_S(line_with("staging:"), "[host] staging: core copied to flash (medium read 9000 ms, bitstream 2500 ms, application 1800 ms), 14000 ms in all, largest free flash run 2000 KiB");
        CHECK(!rec.empty() && rec[0].compare(0, 8, "staging:") == 0 && has(r.calls, "record_flush"));
        // T297 D16 (S10): [Start] Core program = Core medium: an own large core is staged with app_sd, arms no record, cycles no power and hands over from here; in the flash
        // already, its application is read from the SD card for that; a stock firmware takes the flash way whatever the setting says
        {
            extern bool stub_app_flash;
            stub_app_flash = false;
            stub_fast_cycle = true;                                        // a power cycle would go out: none is asked for
            stub_in_flash = false;
            stub_cor_origin = COR_ORIGIN_TRX;
            lines.clear();
            rec.clear();
            r = run_seq(true, false, false, HC_START_MENU);
            CHECK(has(r.calls, "legacy_stage sd|") && !has(r.calls, "fast_oneshot") && !has(r.calls, "restage") && has(r.calls, "record_flush|lock_flash|av_core|before_jump full|legacy_jump"));
            CHECK_S(line_with("staging:"), "[host] staging: bitstream copied to flash, program from the core's medium (medium read 9000 ms, bitstream 2500 ms), 14000 ms in all, largest free flash run 2000 KiB");
            stub_in_flash = true;
            lines.clear();
            r = run_seq(true, false, false, HC_START_DIRECT);
            CHECK_S(r.calls, "lap start|legacy_stage sd|progress 0 50|progress 0 0|lap firmware ready|record_flush|restage|lock_flash|av_core|before_jump full|legacy_jump");
            CHECK_S(line_with("staging:"), "[host] staging: bitstream in flash (checked 4000 ms), 4100 ms in all, largest free flash run 2000 KiB");
            r = run_seq(true, false, false, HC_START_DIRECT, 0, false, "/SD/stock.cfw");     // a stock firmware: armed as before
            CHECK(has(r.calls, "fast_oneshot") && r.jumped && !has(r.calls, "legacy_jump"));
            stub_cor_origin = 2;                                           // COR_ORIGIN_BACKUP: a converted stock firmware is no own core either
            r = run_seq(true, false, false, HC_START_DIRECT, 0, false, "/SD/commodore-121.cor");
            CHECK(has(r.calls, "fast_oneshot"));
            // T297 D17: the setting reaches the staging, and its finding is a line of the start log
            extern bool stub_core_check;
            stub_cor_origin = COR_ORIGIN_TRX;
            stub_core_check = true;
            lines.clear();
            r = run_seq(true, false, false, HC_START_MENU);
            CHECK(has(r.calls, "legacy_stage sd check|"));
            CHECK_S(line_with("core check:"), "[host] core check: copy right, 0 wrong reads from the medium");
            stub_core_check = false;
            lines.clear();
            r = run_seq(true, false, false, HC_START_MENU);
            CHECK(!has(r.calls, " check") && line_with("core check:") == "(none)");
            stub_cor_origin = 0;
            stub_in_flash = false;
            stub_app_flash = true;
        }
    }

    // S13: one start at a time. A second one from inside the first is refused and changes nothing; the slot is free again afterwards, also after an abort
    g_nested = true;
    g_nested_why.clear();
    r = run_seq(true, false, false, HC_START_MENU);
    CHECK_S(g_nested_why, HC_START_BUSY);
    CHECK(r.jumped && !hc_start_running());
    CHECK(!has(r.calls, "lap start|legacy_stage|progress 0 50|lap start"));                           // the refused start called no module
    g_nested = false;
    r = run_seq(true, false, false, HC_START_MENU, 2);
    CHECK(!r.jumped && !hc_start_running());
    r = run_seq(true, false, false, HC_START_MENU);
    CHECK(r.jumped);
}

// ---- the entries' state and the lazy reader (T101 S10): in the order the loop meant it. The files are not there (a fake file system); the render bench
// reads real bundles through the same code. -----------------------------------------------------------------------------------------------------
class NoFs : public StartFs {
public:
    int stats = 0, opens = 0;
    bool stat(const char *, FileStat *) override { stats++; return false; }
    CorSource *open(const char *) override { opens++; return 0; }
    int list(const char *) override { return 0; }
};

// The card comes up while the host looks at the auto core at power-on: from the `at`-th call on the file is there. Whatever the moment, the entry is missing (the start looks again) or a
// good large core, never refused.
static std::vector<uint8_t> g_large;
class LateFs : public StartFs {
    struct Src : public CorSource {
        bool bad;
        explicit Src(bool b) : bad(b) { }
        uint32_t size() override { return (uint32_t)g_large.size(); }
        bool read(uint32_t off, void *buf, uint32_t len) override
        {
            if (bad || off > g_large.size() || len > g_large.size() - off) return false;
            memcpy(buf, g_large.data() + off, len);
            return true;
        }
    };
public:
    int calls = 0, at = 0;
    bool bad = false;
    int bad_after = 0, opens = 0;
    bool stat(const char *, FileStat *st) override
    {
        if (calls++ < at) return false;
        st->size = (uint32_t)g_large.size(); st->mtime = 0x58C12346u;
        return true;
    }
    CorSource *open(const char *) override { opens++; return calls++ < at ? 0 : new Src(bad || (bad_after && opens > bad_after)); }
    int list(const char *) override { return 0; }
};
static void late_card()
{
    static LateFs fs;
    static const HcPlatform plat = { p_load, p_save, p_changed, &fs, 0, 0 };
    hc_init(&plat);
    char menu[160];                                             // the entry as A wrote it: nothing changed since
    snprintf(menu, sizeof(menu), "countdown=0\ndirect=1\ndefault=0\ncore=/SD/a.cor|Alpha|aa|%u|%u|1\n", (unsigned)g_large.size(), 0x58C12346u);
    hc_cfg_reset(menu);
    hc_lazy_reset();
    int good = 0, wait = 0;
    for (fs.at = 0; fs.at < 9; fs.at++) {
        fs.calls = 0;
        hc_probe_state(0);
        const EState a = hc_est(0);
        CHECK(a == ES_MISSING || (hc_efull(0) && a == ES_OK));
        (a == ES_MISSING ? wait : good)++;
        fs.calls = 99;                                          // the next look: the card is up
        hc_probe_state(0);
        CHECK(hc_efull(0) && hc_est(0) == ES_OK && !hc_probe_unread());
    }
    CHECK(good > 0 && wait > 0);
    fs.at = 0; fs.bad = true;                                   // there, but the read fails
    hc_probe_state(0);
    CHECK(hc_est(0) == ES_BAD && hc_probe_unread());
    fs.bad = false;
    hc_probe_state(0);
    CHECK(hc_est(0) == ES_OK && !hc_probe_unread());
    // an entry without a stored check, as an installer writes it, is read as a whole: a failing read there is looked at again, too
    snprintf(menu, sizeof(menu), "countdown=0\ndirect=1\ndefault=0\ncore=/SD/a.cor|Alpha|aa|0|0|0\n");
    hc_cfg_reset(menu);
    hc_lazy_reset();
    fs.bad_after = 1;                                           // the first open reads well, the next one fails
    fs.opens = 0;
    hc_probe_state(0);
    CHECK(hc_efull(0) && hc_est(0) == ES_FWBAD && hc_probe_unread());
    fs.bad_after = 0;
    printf("late card: %d moments start at once, %d wait, none refused\n", good, wait);
}

static void entries()
{
    static NoFs fs;
    static std::vector<std::string> lines;
    static const HcPlatform plat = { p_load, p_save, p_changed, &fs, [](const char *l) { lines.push_back(l); }, 0 };
    hc_init(&plat);
    hc_cfg_reset(FIXTURE);                                                    // default 1, three entries
    hc_lazy_reset();
    CHECK(hc_est(0) == ES_UNKNOWN && hc_est(1) == ES_UNKNOWN && !hc_efull(0));
    CHECK(hc_startable(0) && hc_startable(2) && !hc_startable(3) && !hc_startable(-1));           // an entry not read yet starts too
    CHECK(hc_lazy_next(2) == 1);                                              // the default first
    HcLazy z;
    CHECK(hc_lazy_step(false, 2, &z) && z.index == 1 && z.unit == HCL_STATE && !z.icon_next && hc_est(1) == ES_MISSING);        // not there: no icon follows
    CHECK(!hc_startable(1) && hc_efull(1) == false);
    CHECK(hc_lazy_next(2) == 2);                                              // then the cursor's entry
    CHECK(hc_lazy_step(false, 2, &z) && z.index == 2);
    CHECK(hc_lazy_next(2) == 0 && hc_lazy_step(false, 2, &z) && z.index == 0);
    CHECK(hc_lazy_next(2) == -1 && !hc_lazy_step(false, 2, &z));
    CHECK(fs.opens == 0 && fs.stats > 0);                                     // a file that is not there is not opened
    // a quiet pass migrates an old entry (no mtime) only when it exists: these do not
    CHECK(!hc_lazy_step(true, 0, &z) || z.unit != HCL_ICON);
    // mark: one entry is read again; reset: all of them
    hc_lazy_mark(0);
    CHECK(hc_lazy_next(1) == 0 && hc_est(0) == ES_MISSING);                   // the old state stays until the new one is in
    hc_lazy_reset();
    CHECK(hc_est(0) == ES_UNKNOWN && hc_lazy_next(0) == 1);
    CHECK(hc_in_menu("/SD/b.cor") == 1 && hc_in_menu("/SD/zzz.cor") == -1);
    hc_entry_origin(0, 3);
    CHECK(hc_einfo(0).origin == 3);
    CHECK(!hc_is_full("/SD/a.cor") && hc_is_full("/SD/x.cfw"));              // a .cfw is full by its name; a .cor that cannot be opened is not
}

// ---- T290 D8: what a power-on starts (S8-S12) and the record of the core started last (S10, S12) ---------------------------------------------------------------
static void boot_behaviour()
{
    static NoFs fs;
    static const HcPlatform plat = { p_load, p_save, p_changed, &fs, 0, 0, 0, p_sload, p_ssave };
    hc_init(&plat);
    char cfgn[CONFIG_NAME_MAX + 1];
    static const char *TXT = "direct=1\ndefault=1\ncore=/SD/a.cor|Alpha|aa|100|7|1\ncore=/SD/b.cor|Beta|bb|200|8|2|nice\ncore=/SD/c.cor|Gamma|cc|300|9|3\n";
    auto fresh = [&](const char *t) { state_reset(); hc_cfg_reset(t); g_saves = g_changed = 0; g_disk.clear(); g_disk_ok = g_disk_save_ok = true; g_disk_absent = false; };
    // S8, S9: Auto starts the default entry with its auto config; an entry with none starts plain; no default, no core
    fresh(TXT);
    CHECK(hc_boot_target(cfgn, sizeof(cfgn)) == 1 && !strcmp(cfgn, "nice"));
    CHECK(!strcmp(hc_boot_wanted_config(), "nice"));
    CHECK(hc_entry_default(0) == HCR_OK && hc_boot_target(cfgn, sizeof(cfgn)) == 0 && !cfgn[0]);
    // S13: Menu starts nothing
    CHECK(hc_boot_set(BOOT_MENU) == HCR_OK && hc_boot_target(cfgn, sizeof(cfgn)) == -1 && !cfgn[0]);
    {                                                                          // T360: boot.state could not be read at the start: nothing is written over it, and once it can be read it counts again
        state_reset();
        g_state_disk = "boot=last\nlast=/SD/b.cor|nice\n";
        g_state_present = g_state_bad = true;
        hc_cfg_reset(TXT);
        CHECK(hc_cfg().boot == BOOT_AUTO && hc_entry_default(2) == HCR_SAVE_FAILED && g_state_disk == "boot=last\nlast=/SD/b.cor|nice\n");
        g_state_bad = false;
        CHECK(hc_entry_default(1) == HCR_OK && hc_cfg().boot == BOOT_LAST && !strcmp(hc_cfg().last_path, "/SD/b.cor") && g_state_disk == "boot=last\nlast=/SD/b.cor|nice\n");
        fresh(TXT);
        CHECK(hc_boot_set(BOOT_MENU) == HCR_OK);
    }
    // S12: Last with nothing recorded has no core; Auto's default does not stand in for it
    CHECK(hc_boot_set(BOOT_LAST) == HCR_OK && hc_boot_target(cfgn, sizeof(cfgn)) == -1);
    // S10: the start records the entry and the config it started with (also "no config": it beats the entry's auto config), written once
    fresh(TXT);
    CHECK(hc_boot_set(BOOT_LAST) == HCR_OK);
    g_saves = 0; g_state_saves = 0;
    HcStartEntry e = { "/SD/c.cor", true, 0, false, "Games" };
    stub_lock_ok = true;
    g_h = { h_progress, h_abort_key, h_pause, h_settle, h_lap, h_before, 0, h_cfg_failed };
    HcStartOutcome oc;
    g_abort_at = 0; g_pn = 0; g_key_abort = false; g_nested = false;
    try { hc_start_sequence(e, HC_START_MENU, g_h, &oc); } catch (StubJump &) { }
    CHECK(!strcmp(hc_cfg().last_path, "/SD/c.cor") && !strcmp(hc_cfg().last_cfg, "Games") && g_saves == 0 && g_state_saves == 1);
    CHECK(g_state_disk == "boot=last\nlast=/SD/c.cor|Games\n" && g_disk.find("last=") == std::string::npos);
    CHECK(hc_boot_target(cfgn, sizeof(cfgn)) == 2 && !strcmp(cfgn, "Games"));
    hc_nav_geometry(2, 13, 1, 5);                                            // T372 S1, S2: the cursor of a start stands on that core and the window shows it; an entry that is gone: the first
    hc_nav_sel_default();
    CHECK(hc_nav().sel == 2 && hc_nav().mfirst == 1 && hc_nav_at_home());
    hc_nav_focus(0, 0);
    CHECK(!hc_nav_at_home());
    try { hc_start_sequence(e, HC_START_MENU, g_h, &oc); } catch (StubJump &) { }
    CHECK(g_state_saves == 1);                                                // the same core with the same config again: nothing written
    e.path = "/SD/b.cor"; e.config = "";
    try { hc_start_sequence(e, HC_START_MENU, g_h, &oc); } catch (StubJump &) { }
    CHECK(g_state_saves == 2 && hc_boot_target(cfgn, sizeof(cfgn)) == 1 && !cfgn[0]);   // Beta has the auto config "nice": a plain start was chosen, Last starts plain
    e.path = "/SD/zzz.cor";
    try { hc_start_sequence(e, HC_START_MENU, g_h, &oc); } catch (StubJump &) { }
    CHECK(g_state_saves == 2 && g_saves == 0 && !strcmp(hc_cfg().last_path, "/SD/b.cor"));         // a core that is no entry of the menu is not recorded
    // a start that stops before the jump (key held, S10) records nothing: the staging is the first thing that can fail
    e.path = "/SD/a.cor";
    stub_stage_ok = false;
    try { hc_start_sequence(e, HC_START_MENU, g_h, &oc); } catch (StubJump &) { }
    stub_stage_ok = true;
    CHECK(g_state_saves == 2 && g_saves == 0 && !strcmp(hc_cfg().last_path, "/SD/b.cor"));
    // "Boot safe graphics mode" is a one-off: Last records the core with its auto config, not "no config"; a rename or a delete of that config is followed
    e.path = "/SD/b.cor"; e.config = "";
    hc_start_safe_set(true);
    try { hc_start_sequence(e, HC_START_MENU, g_h, &oc); } catch (StubJump &) { }
    CHECK(g_state_saves == 3 && !strcmp(hc_cfg().last_path, "/SD/b.cor") && !strcmp(hc_cfg().last_cfg, "nice") && g_saves == 0);
    hc_last_follow("other", "x");
    CHECK(g_state_saves == 3 && !strcmp(hc_cfg().last_cfg, "nice"));
    hc_last_follow("nice", "nicer");
    CHECK(g_state_saves == 4 && !strcmp(hc_cfg().last_cfg, "nicer") && g_state_disk == "boot=last\nlast=/SD/b.cor|nicer\n");
    hc_last_follow("nicer", "");
    CHECK(g_state_saves == 5 && !hc_cfg().last_cfg[0]);
    // S12: the recorded core leaves the menu: Last has no core and the record stays harmless
    CHECK(hc_entry_remove(1) == HCR_OK && hc_boot_target(cfgn, sizeof(cfgn)) == -1);
    CHECK(hc_nav_sel_home() == 0);
    // S14: the config an entry starts with when RETURN is pressed on its row is its auto config
    fresh(TXT);
    hc_entry_start_config(1, cfgn, sizeof(cfgn));
    CHECK(!strcmp(cfgn, "nice"));
    hc_entry_start_config(0, cfgn, sizeof(cfgn));
    CHECK(!cfgn[0]);
}

// T192.4: the search overlay's keys. C= SPACE opens it in the list pages and the network page only (no letter does), and while it is open every key of the board is its own: the global keys are not consulted.
static void find_keys()
{
    static const int open_in[] = { HCX_MENU, HCX_BROWSE, HCX_EDIT, HCX_SET, HCX_WIFI, HCX_CORES, HCX_ETH };
    for (unsigned i = 0; i < sizeof(open_in) / sizeof(open_in[0]); i++) {
        CHECK(hc_resolve(open_in[i], KEY_CBM_SPACE) == HCA_FIND_OPEN);
    }
    for (int c = 0; c < HCX_N; c++) {
        bool ok = false;
        for (unsigned i = 0; i < sizeof(open_in) / sizeof(open_in[0]); i++) {
            ok = ok || open_in[i] == c;
        }
        CHECK(ok || hc_resolve(c, KEY_CBM_SPACE) != HCA_FIND_OPEN);      // the picture question, the config overlay, the replace and delete questions, the pick modes, the colour test: not taken
        CHECK(c == HCX_FIND || hc_resolve(c, KEY_SPACE) != HCA_FIND_OPEN);   // SPACE alone is no chord
        for (int ch = 'a'; ch <= 'z' && c != HCX_FIND; ch++) {
            CHECK(hc_resolve(c, ch) != HCA_FIND_OPEN && hc_resolve(c, ch) != HCA_FIND_KEY);   // no letter opens it
        }
    }
    static const int keys[] = { KEY_F1, KEY_F3, KEY_F5, KEY_F7, KEY_F8, 'v', 'V', KEY_RETURN, KEY_ESCAPE, KEY_BREAK, KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_BACK, KEY_DELETE, ' ', 'a', '+', '-', KEY_PAGEUP, KEY_PAGEDOWN, KEY_CBM_SPACE };
    for (unsigned i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
        CHECK(hc_resolve(HCX_FIND, keys[i]) == HCA_FIND_KEY);
    }
    CHECK(strcmp(hc_act_name(HCA_FIND_OPEN), "find.open") == 0 && hc_act_by_name("find.key") == HCA_FIND_KEY);
}

// ---- T304: the settings seesaw is called once per start, after the last point to stop and before anything is handed over (the record, the power cycle, the jump) -------
static bool g_seesaw_ok = true;
static bool p_seesaw(const char *, bool gideon, bool defaults, int (*say)(int, int, const char *, void *), void *, const char **why)
{
    stub_calls.push_back(std::string("seesaw") + (gideon ? " stock" : "") + (defaults ? " defaults" : "") + (say ? "" : " no-progress"));
    *why = g_seesaw_ok ? "" : "stub: the settings could not be written";
    return g_seesaw_ok;
}
static void seesaw_wiring()
{
    static NoFs fs;
    static const HcPlatform plat = { p_load, p_save, p_changed, &fs, 0, 0, 0, p_sload, p_ssave, 0, 0, p_seesaw };
    hc_init(&plat);
    stub_lock_ok = true;
    stub_fast_cycle = false;
    // a stock firmware (a .cor of origin backup): before the one-shot record; D3's flag goes with this start only
    stub_cor_origin = 2;
    hc_start_defaults_set(true);
    SeqRun r = run_seq(true, false, false, HC_START_MENU, 0, false, "/SD/commodore-121.cor");
    CHECK_S(r.calls, "lap start|legacy_stage|progress 0 50|lap firmware ready|progress 2 100|progress 3 -1|progress 4 -1|settle|pause 200|abort_key|seesaw stock defaults|fast_oneshot|lock_flash|av_core|before_jump full|legacy_jump");
    r = run_seq(true, false, false, HC_START_DIRECT, 0, false, "/SD/commodore-121.cor");
    CHECK_S(r.calls, "lap start|legacy_stage|progress 0 50|progress 0 0|lap firmware ready|seesaw stock|fast_oneshot|lock_flash|av_core|before_jump full|legacy_jump");
    // a large core of ours is no stock firmware (origin trx); a .cfw is one (D4: every start that writes the store takes part); a partial core is refused before it
    stub_cor_origin = 0;
    r = run_seq(true, false, false, HC_START_MENU);
    CHECK(has(r.calls, "|abort_key|seesaw|fast_oneshot|"));
    r = run_seq(true, false, false, HC_START_MENU, 0, false, "/SD/stock.cfw");
    CHECK(has(r.calls, "|abort_key|seesaw stock|fast_oneshot|"));
    hc_start_defaults_set(true);
    r = run_seq(true, false, false, HC_START_MENU, 0, false, "/SD/stock.ue2");
    CHECK(has(r.calls, "|abort_key|seesaw stock defaults|fast_oneshot|"));
    r = run_seq(false, true, false, HC_START_MENU);                    // a partial core of 0.3.x: no seesaw, nothing
    CHECK(has(r.why.c_str(), "Partial core") && !has(r.calls, "seesaw") && !r.jumped);
    // a stop before the jump calls no seesaw; a seesaw that refuses starts nothing and says why
    r = run_seq(true, false, false, HC_START_MENU, 0, true);
    CHECK(!has(r.calls, "seesaw") && r.why == CORE_ABORTED);
    g_seesaw_ok = false;
    stub_cor_origin = 2;
    r = run_seq(true, false, false, HC_START_MENU, 0, false, "/SD/commodore-121.cor");
    CHECK(has(r.calls, "|seesaw stock") && !has(r.calls, "fast_oneshot") && !has(r.calls, "legacy_jump") && !r.jumped && r.why == "stub: the settings could not be written");
    g_seesaw_ok = true;
    stub_cor_origin = 0;
}


// ---- T347: the list in Flash:/trx/menu.cfg (S1 - S7) -----------------------------------------------------------------------------------------------------
// The board's two files and the writes in the order they happen. A cut: after g_budget writes (boot.cfg or menu.cfg) every write fails and changes nothing.
// The flash drive as a RAM disk with power cuts (menulist.cc runs on it, as on the board over the FoFs): `budget` mutating operations (open for writing, each chunk written, remove,
// rename, make folder) succeed, every later one fails and the chunk being written when the power goes is stored half. `cap`: the bytes the drive holds (a full drive).
// `lie`: a write the drive says it kept and did not (the last byte of every chunk is dropped). `unreadable`: the files are there and cannot be read.
struct MemFs : FoFs {
    struct H { std::string path; size_t pos; bool w; };
    std::map<std::string, std::string> files;
    std::map<std::string, bool> dirs;
    int budget = -1, ops = 0;
    size_t cap = (size_t)-1;
    bool lie = false, unreadable = false;
    std::string deny;                                       // a file of this name cannot be opened for writing
    bool tick() { ops++; return budget < 0 || ops <= budget; }
    size_t used() const { size_t k = 0; for (auto &f : files) k += f.second.size(); return k; }
    bool stat(const char *path, FoStat *st)
    {
        auto f = files.find(path);
        if (f != files.end()) { st->dir = false; st->size = f->second.size(); return true; }
        if (dirs.count(path)) { st->dir = true; st->size = 0; return true; }
        return false;
    }
    int dir_entries(const char *) { return 0; }
    bool free_bytes(const char *, uint64_t *b) { *b = 1u << 30; return true; }
    bool same_volume(const char *, const char *) { return true; }
    void *open_read(const char *path)
    {
        if (!files.count(path) || unreadable) return 0;
        return new H{ path, 0, false };
    }
    void *open_write(const char *path)
    {
        if (!tick() || deny == path) return 0;
        files[path] = "";
        return new H{ path, 0, true };
    }
    int read(void *hh, void *buf, uint32_t n)
    {
        H *h = (H *)hh;
        std::string &b = files[h->path];
        size_t k = b.size() - h->pos < n ? b.size() - h->pos : n;
        memcpy(buf, b.data() + h->pos, k);
        h->pos += k;
        return (int)k;
    }
    bool write(void *hh, const void *buf, uint32_t n)
    {
        std::string &b = files[((H *)hh)->path];
        size_t keep = n;
        bool ok = tick();
        if (!ok) keep = n / 2;                               // the power goes in the middle of the chunk
        if (lie && ok && keep > 0) keep--;
        if (used() + keep > cap) { keep = cap > used() ? cap - used() : 0; ok = false; }
        b.append((const char *)buf, keep);
        return ok;
    }
    bool close(void *hh) { delete (H *)hh; return true; }
    bool remove(const char *path) { if (!tick()) return false; return files.erase(path) > 0; }
    bool rename(const char *from, const char *to)
    {
        if (!tick() || !files.count(from) || files.count(to)) return false;
        files[to] = files[from];
        files.erase(from);
        return true;
    }
    bool make_dir(const char *p) { if (!tick()) return false; dirs[p] = true; return true; }
    std::string get(const char *path) { return files.count(path) ? files[path] : std::string(); }
    bool has(const char *path) { return files.count(path) != 0; }
};
static MemFs g_fs;
static int g_budget = -1, g_writes, g_keeps;           // g_budget: after this many writes of the host (boot.cfg or the list, whole) every write fails and changes nothing
static std::string g_wlog;                           // 'L' menu.cfg, 'B' boot.cfg, in order
static uint32_t g_clock;
static uint32_t q_now() { return g_clock; }
static bool q_cut(char kind) { g_wlog += kind; g_writes++; return g_budget >= 0 && g_writes > g_budget; }
static bool q_bsave(const char *t, int n) { if (q_cut('B')) return false; g_disk.assign(t, n); return true; }
static bool q_lsave(const char *t, int n) { if (q_cut('L')) return false; return menulist_save(&g_fs, t, n); }
static int q_lload(char *buf, int cap) { return menulist_load(&g_fs, buf, cap); }
static bool q_lkeep() { g_keeps++; return menulist_keep(&g_fs); }
static std::string lfile() { return g_fs.get(MENUCFG_PATH); }
static int count_of(const std::string &s, const char *w) { int k = 0; for (size_t p = s.find(w); p != std::string::npos; p = s.find(w, p + 1)) k++; return k; }

// The boot.cfg of 0.3.6: n entries, default d, a default config on entry 3, behaviour Menu, S-Video.
static BootCfg g_old;
static std::string old_boot(int n, int d)
{
    bootcfg_init(&g_old);
    for (int i = 0; i < n; i++) {
        char nm[48], pa[96], hs[65];
        snprintf(nm, sizeof(nm), "Entry %d", i);
        snprintf(pa, sizeof(pa), "/SD/cores/e%d.cor", i);
        snprintf(hs, sizeof(hs), "%064x", i + 1);
        bootcfg_add(&g_old, nm, pa, hs, 1000 + i, 77 + i, 5 + i);
    }
    g_old.def = d;
    if (n > 3) bootcfg_set_defcfg(&g_old, 3, "Games");
    g_old.boot = BOOT_MENU;
    g_old.vid_av = 2;
    static char t[BOOT_LIST_TEXT_MAX];
    int tn = bootcfg_format(&g_old, t, sizeof(t));
    return tn < 0 ? std::string() : std::string(t, tn);
}
static std::string list_text(const BootCfg &c)
{
    static char t[BOOT_LIST_TEXT_MAX];
    int n = bootcfg_format_list(&c, t, sizeof(t));
    return n < 0 ? std::string() : std::string(t, n);
}
static void world(const std::string &boot, const char *list)
{
    g_disk = boot;
    g_disk_ok = true;
    g_disk_save_ok = true;
    g_fs = MemFs();
    g_fs.dirs["/Flash/trx"] = true;
    if (list) g_fs.files[MENUCFG_PATH] = list;
    g_budget = -1;
    g_keeps = 0;
    g_disk_absent = false;
    g_writes = 0;
    g_wlog.clear();
    g_clock = 0;
    state_reset();
    hc_cfg_clear();
}

static void menu256()
{
    static const HcPlatform plat = { p_load, q_bsave, p_changed, 0, 0, q_now, 0, p_sload, p_ssave, 0, 0, 0, q_lload, q_lsave, q_lkeep };
    hc_init(&plat);

    // S3: a boot.cfg of 0.3.6 (32 entries, a default, a default config): the same menu; menu.cfg holds the list, boot.cfg none; the list is written before boot.cfg loses its lines
    std::string b32 = old_boot(32, 5);
    std::string ref32 = list_text(g_old);
    static BootCfg ref;
    world(b32, 0);
    CHECK(hc_cfg_try_load() && hc_cfg().n == 32 && hc_cfg().def == 5 && hc_cfg().boot == BOOT_MENU && hc_cfg().vid_av == 2 && !strcmp(hc_cfg().e[3].defcfg, "Games"));
    CHECK(list_text(hc_cfg()) == ref32 && lfile() == ref32 && count_of(lfile(), "core=") == 32);
    CHECK(g_disk.find("core=") == std::string::npos && g_disk.find("default=-1\n") != std::string::npos && g_disk.find("direct=0\n") != std::string::npos && g_wlog == "LB" && !hc_cfg_edited());
    hc_cfg_clear();
    CHECK(hc_cfg_try_load() && list_text(hc_cfg()) == ref32 && hc_cfg().boot == BOOT_MENU && g_wlog == "LB");     // the next start reads menu.cfg and writes nothing

    // S4: a cut after each single write of the move: the next start has the whole list
    for (int k = 0; k <= 3; k++) {
        world(b32, 0);
        g_budget = k;
        hc_cfg_clear();
        hc_cfg_try_load();
        g_budget = -1;
        if (k == 1) CHECK(lfile() == ref32 && g_disk.find("core=") != std::string::npos);                          // menu.cfg written, boot.cfg still has the lines: the lines win, the same list
        if (k == 0) CHECK(!g_fs.has(MENUCFG_PATH) && g_disk == b32);                                                         // nothing written: the lines are the list
        hc_cfg_clear();
        CHECK(hc_cfg_try_load() && hc_cfg().n == 32 && list_text(hc_cfg()) == ref32);
    }

    // S5: an installer writes a boot.cfg with core= lines beside an old menu.cfg: the installer's list is the menu
    std::string b3 = old_boot(3, 0);
    std::string ref3 = list_text(g_old);
    world(b3, "# TRX64 boot menu list\ndefault=1\ncore=/SD/old1.cor|Old one|||0\ncore=/SD/old2.cor|Old two|||0\n");
    CHECK(hc_cfg_try_load() && hc_cfg().n == 3 && !strcmp(hc_cfg().e[0].name, "Entry 0") && list_text(hc_cfg()) == ref3 && lfile() == ref3 && g_disk.find("core=") == std::string::npos);

    // S6: menu.cfg cannot be read (the flash disk is late): no empty menu, nothing written, nothing taken as edited; a certainly absent menu.cfg is an empty list
    world(b32, 0);
    g_disk = "# TRX64 boot menu\ncountdown=0\ndirect=1\ndefault=-1\nvideo=-1,-1\n";
    g_fs.files[MENUCFG_PATH] = ref32;
    g_fs.unreadable = true;
    CHECK(!hc_cfg_try_load() && !hc_cfg_loaded() && hc_cfg().n == 0 && g_writes == 0);
    CHECK(hc_entry_add("x", "/SD/x.cor", "", 1, 1, 1) == HCR_SAVE_FAILED && g_writes == 0 && !hc_cfg_edited() && lfile() == ref32);     // an add before the list was read overwrites nothing
    g_fs.unreadable = false;
    CHECK(hc_cfg_try_load() && hc_cfg().n == 32 && list_text(hc_cfg()) == ref32 && g_writes == 0);
    world(g_disk, 0);
    CHECK(hc_cfg_try_load() && hc_cfg_loaded() && hc_cfg().n == 0 && g_writes == 0);                                  // absent for sure: empty, and nothing written to say so
    world(g_disk, ref32.c_str());
    g_disk_absent = true;                                                                                              // boot.cfg gone, the list on the drive: the list is kept
    CHECK(hc_cfg_try_load() && hc_cfg().n == 32 && g_writes == 0);
    world(g_disk, 0);
    g_disk_absent = true;
    CHECK(!hc_cfg_try_load() && !hc_cfg_loaded() && g_writes == 0);                                                    // nothing there at all (a first start): not loaded, as before

    world(g_disk, 0);
    g_disk_absent = true;                                                                                              // a first start: nothing there, the person adds two cores: both are written
    CHECK(!hc_cfg_try_load() && hc_entry_add("a", "/SD/a.cor", "", 1, 1, 1) == HCR_OK && hc_entry_add("b", "/SD/b.cor", "", 1, 1, 1) == HCR_OK && count_of(lfile(), "core=") == 2);
    // S1, S2: 256 entries are added, stored and read back; the 257th is refused; boot.cfg holds no core= line, is under 200 bytes and tells the core application S-Video
    world("", 0);
    hc_cfg_reset("direct=1\n");
    hc_av_set(2);
    for (int i = 0; i < BOOT_MAX; i++) {
        char nm[48], pa[96];
        snprintf(nm, sizeof(nm), "Core %d", i);
        snprintf(pa, sizeof(pa), "/SD/cores/c%d.cor", i);
        CHECK(hc_entry_add(nm, pa, "", 10 + i, 1, 1) == HCR_OK);
    }
    CHECK(hc_cfg().n == 256 && BOOT_MAX == 256 && hc_entry_add("one too many", "/SD/y.cor", "", 1, 1, 1) == HCR_REFUSED && hc_cfg().n == 256);
    CHECK(g_disk.size() < 200 && g_disk.find("core=") == std::string::npos && bootcfg_text_av(g_disk.c_str()) == 2 && count_of(lfile(), "core=") == 256 && count_of(g_wlog, "B") == 1);
    CHECK(hc_cfg_readback_ok(255) && hc_cfg_readback_ok(0));
    hc_cfg_clear();
    CHECK(hc_cfg_try_load() && hc_cfg().n == 256 && hc_cfg().def == 0 && !strcmp(hc_cfg().e[255].name, "Core 255") && hc_cfg().vid_av == 2);
    {
        BootCfg *c32 = (BootCfg *)calloc(1, offsetof(BootCfg, e) + BOOT_CORE_MAX * sizeof(BootEntry));      // the core application's reader: 32 entries of a BootCfg, a boot.cfg of this host has none
        bootcfg_parse(c32, g_disk.c_str(), BOOT_CORE_MAX);
        CHECK(c32->n == 0 && c32->cap == BOOT_CORE_MAX && c32->vid_av == 2 && c32->def == -1);
        free(c32);
    }

    // S7: a move over 100 rows writes the file once: when the keys rest for a second; an F7 left or a start in between writes at once and takes the order
    world(old_boot(120, 7), 0);
    hc_cfg_try_load();
    g_wlog.clear();
    for (int i = 0; i < 100; i++) {
        g_clock += 10;
        CHECK(hc_entry_move(i, +1) == HCR_OK);
    }
    CHECK(g_wlog.empty() && hc_order_pending() && !strcmp(hc_cfg().e[100].name, "Entry 0") && hc_cfg().def == 6);                       // the default (Entry 7) follows its entry up by one
    g_clock += 999;
    CHECK(hc_order_tick() == HCR_REFUSED && g_wlog.empty());                                                           // not yet a second
    g_clock += 1;
    CHECK(hc_order_tick() == HCR_OK && g_wlog == "L" && !hc_order_pending() && hc_order_tick() == HCR_REFUSED);        // one write, the list only
    bootcfg_init(&ref);
    { std::string lf_ = lfile(); bootcfg_parse_list(&ref, lf_.c_str()); }
    CHECK(ref.n == 120 && !strcmp(ref.e[100].name, "Entry 0") && !strcmp(ref.e[0].name, "Entry 1") && ref.def == hc_cfg().def);
    // a failed write is tried again every second, and noted once
    g_wlog.clear();
    hc_entry_move(5, -1);
    g_clock += 1000;
    g_budget = 0;
    g_writes = 0;
    CHECK(hc_order_tick() == HCR_SAVE_FAILED && hc_order_pending());
    g_clock += 1000;
    CHECK(hc_order_tick() == HCR_REFUSED && hc_order_pending());
    g_budget = -1;
    g_clock += 1000;
    CHECK(hc_order_tick() == HCR_OK && !hc_order_pending());
    // a start right after a move: the order is written before anything is staged
    g_wlog.clear();
    hc_entry_move(0, +1);
    SeqRun r = run_seq(true, false, false, HC_START_MENU);
    CHECK(g_wlog == "L" && !hc_order_pending() && r.jumped);
    { std::string lf_ = lfile(); bootcfg_parse_list(&ref, lf_.c_str()); }
    CHECK(!strcmp(ref.e[1].name, "Entry 1") && !strcmp(ref.e[0].name, hc_cfg().e[0].name));
    // an add or a remove takes a pending order with it (one write)
    g_wlog.clear();
    hc_entry_move(2, +1);
    CHECK(hc_entry_remove(10) == HCR_OK && g_wlog == "L" && !hc_order_pending());
}

// ---- T347 review: the list survives a power cut at every single file operation, a full drive, a broken core= line, a boot.cfg that cannot be read --------------------------
static const HcPlatform &safe_plat()
{
    static const HcPlatform plat = { p_load, q_bsave, p_changed, 0, 0, q_now, 0, p_sload, p_ssave, 0, 0, 0, q_lload, q_lsave, q_lkeep };
    return plat;
}
static void menu_safe()
{
    hc_init(&safe_plat());
    char one[BOOT_LIST_TEXT_MAX + 1];

    // 3: the file operations of one list write, in order (the log of MemFs's mutating calls is its ops counter); a cut after every single one: the restart has a whole list, the old or the new
    world(old_boot(100, 7), 0);
    CHECK(hc_cfg_try_load() && hc_cfg().n == 100);
    const std::string A = list_text(hc_cfg());
    CHECK(lfile() == A && bootcfg_list_complete(A.c_str()) && !g_fs.has(MENUNEW_PATH) && !g_fs.has(MENUBAK_PATH));
    const MemFs S0 = g_fs;                                   // menu.cfg = A
    const std::string disk0 = g_disk;
    g_fs = S0;
    hc_cfg_clear();
    CHECK(hc_cfg_try_load());
    g_fs.ops = 0;
    CHECK(hc_entry_rename(50, "Renamed fifty") == HCR_OK);
    const int K = g_fs.ops;
    const std::string B = list_text(hc_cfg());
    CHECK(B != A && lfile() == B && !g_fs.has(MENUNEW_PATH) && K >= 6);       // open, chunks, remove, rename: 100 lines are more than one chunk
    int saw_old = 0, saw_new = 0;
    for (int k = 0; k <= K; k++) {
        g_fs = S0;
        g_disk = disk0;
        hc_cfg_clear();
        g_fs.ops = 0;
        CHECK(hc_cfg_try_load());
        g_fs.ops = 0;
        g_fs.budget = k;
        int r = hc_entry_rename(50, "Renamed fifty");
        g_fs.budget = -1;                                     // the power is back
        hc_cfg_clear();
        const bool ok = hc_cfg_try_load();
        const std::string now = list_text(hc_cfg());
        CHECK(ok && hc_cfg().n == 100 && (now == A || now == B));
        CHECK(r != HCR_OK || now == B);                       // a save that answered "done" is on the drive
        saw_old += now == A;
        saw_new += now == B;
        // the next change after the restart settles what the cut left and writes on: a whole menu.cfg, no menu.new
        CHECK(hc_entry_rename(3, "After the cut") == HCR_OK && !g_fs.has(MENUNEW_PATH) && bootcfg_list_complete(lfile().c_str()));
        hc_cfg_clear();
        CHECK(hc_cfg_try_load() && !strcmp(hc_cfg().e[3].name, "After the cut") && hc_cfg().n == 100);
    }
    CHECK(saw_old >= 3 && saw_new >= 2);                      // cuts before the removal give the old list, after the removal the new one (from menu.new or menu.cfg)

    // what a restart finds with the files in each state (menu.cfg missing, empty or cut short beside a whole menu.new)
    std::string cut = B.substr(0, B.size() / 2);
    old_boot(5, 0);
    const std::string W5 = list_text(g_old);                 // a whole list of 5 beside a menu.cfg with all its 100 lines and no end= line (the last line is what a cut takes)
    const std::string noend = A.substr(0, A.rfind("end="));
    struct { const char *what; bool cfg; std::string cfgtext; bool nw; std::string newtext; const std::string *want; } st[] = {
        { "menu.cfg missing, menu.new whole", false, "", true, B, &B },
        { "menu.cfg empty, menu.new whole", true, "", true, B, &B },
        { "menu.cfg cut short, menu.new whole", true, cut, true, B, &B },
        { "menu.cfg without end= (more lines), menu.new whole", true, noend, true, W5, &W5 },
        { "both whole: menu.cfg counts", true, A, true, B, &A },
        { "menu.cfg whole, menu.new cut short", true, A, true, cut, &A },
    };
    for (auto &c : st) {
        world(old_boot(100, 7), 0);
        g_disk = "# TRX64 boot menu\ncountdown=0\ndirect=0\ndefault=-1\nvideo=-1,-1\n";
        g_fs.files.clear();
        if (c.cfg) g_fs.files[MENUCFG_PATH] = c.cfgtext;
        if (c.nw) g_fs.files[MENUNEW_PATH] = c.newtext;
        CHECK(hc_cfg_try_load() && list_text(hc_cfg()) == *c.want && g_writes == 0);
        if (list_text(hc_cfg()) != *c.want) printf("  (state: %s)\n", c.what);
    }
    // no whole file: the entries that can be read are taken, nothing is written on load, and the first write keeps the cut file as menu.bak
    world(old_boot(100, 7), 0);
    g_disk = "# TRX64 boot menu\ncountdown=0\ndirect=0\ndefault=-1\nvideo=-1,-1\n";
    g_fs.files[MENUCFG_PATH] = cut;
    g_fs.ops = 0;
    CHECK(hc_cfg_try_load() && hc_cfg().n > 10 && hc_cfg().n < 100 && g_writes == 0 && g_fs.ops == 0 && g_fs.get(MENUCFG_PATH) == cut && g_keeps == 0);
    const int nread = hc_cfg().n;
    CHECK(hc_entry_rename(0, "First write") == HCR_OK && g_keeps == 1 && g_fs.get(MENUBAK_PATH) == cut && bootcfg_list_complete(lfile().c_str()) && !g_fs.has(MENUNEW_PATH));
    hc_cfg_clear();
    CHECK(hc_cfg_try_load() && hc_cfg().n == nread);
    // an empty menu.cfg and a missing menu.new: no entry, nothing written
    world(old_boot(100, 7), 0);
    g_disk = "direct=1\ndefault=-1\nvideo=-1,-1\n";
    g_fs.files[MENUCFG_PATH] = "";
    CHECK(hc_cfg_try_load() && hc_cfg().n == 0 && g_writes == 0 && g_fs.get(MENUCFG_PATH).empty());

    // a full drive and a drive that keeps less than it says: the write fails, menu.cfg is untouched, no menu.new stays
    world(old_boot(100, 7), 0);
    hc_cfg_try_load();
    g_fs.cap = g_fs.used() + 500;                             // room for a part of the new list only
    CHECK(hc_entry_rename(50, "Renamed fifty") == HCR_SAVE_FAILED && lfile() == A && !g_fs.has(MENUNEW_PATH) && hc_cfg_edited());
    g_fs.cap = (size_t)-1;
    g_fs.lie = true;
    CHECK(hc_entry_rename(51, "Renamed fifty-one") == HCR_SAVE_FAILED && lfile() == A && !g_fs.has(MENUNEW_PATH));
    g_fs.lie = false;
    CHECK(hc_entry_rename(52, "Renamed fifty-two") == HCR_OK && bootcfg_list_complete(lfile().c_str()) && list_text(hc_cfg()) == lfile());   // the memory holds all three changes; the retry writes them
    // the old menu.cfg that cannot be removed stays whole
    world(old_boot(100, 7), 0);
    hc_cfg_try_load();
    g_fs.ops = 0;
    g_fs.budget = 0;
    CHECK(menulist_save(&g_fs, "x", 1) == false && lfile() == A && !g_fs.has(MENUNEW_PATH));
    g_fs.budget = -1;

    // 1: a core= line of boot.cfg that gives no entry (cut, broken) beside a 100-entry menu.cfg: the menu is menu.cfg's, nothing is written
    world(old_boot(100, 7), 0);
    hc_cfg_try_load();
    const std::string L100 = lfile();
    const char *bad[] = { "core=/SD/a.cor|Alp", "core=/SD/broken", "core=" };
    for (const char *b : bad) {
        world(std::string("direct=1\ndefault=-1\nvideo=-1,-1\n") + b + "\n", L100.c_str());
        CHECK(hc_cfg_try_load() && hc_cfg().n == 100 && lfile() == L100 && g_writes == 0 && list_text(hc_cfg()) == L100);
        CHECK(hc_entry_rename(1, "Next") == HCR_OK && hc_cfg().n == 100);
    }
    world(std::string("direct=1\ndefault=-1\nvideo=-1,-1\ncore=/SD/broken\n"), L100.c_str());
    g_fs.unreadable = true;                                   // ... and when menu.cfg cannot be read: wait, write nothing
    CHECK(!hc_cfg_try_load() && !hc_cfg_loaded() && g_writes == 0 && hc_cfg().n == 0);
    CHECK(hc_entry_add("x", "/SD/x.cor", "", 1, 1, 1) == HCR_SAVE_FAILED && g_fs.files[MENUCFG_PATH] == L100);
    g_fs.unreadable = false;
    CHECK(hc_cfg_try_load() && hc_cfg().n == 100);

    // 2: the installer's lines replace a menu.cfg that differs: the old one is kept once as menu.bak; the same list keeps nothing; a copy that cannot be made does not stop the move
    std::string b3 = old_boot(3, 0);
    std::string ref3 = list_text(g_old);
    world(b3, L100.c_str());
    CHECK(hc_cfg_try_load() && hc_cfg().n == 3 && lfile() == ref3 && g_fs.get(MENUBAK_PATH) == L100 && g_keeps == 1 && g_disk.find("core=") == std::string::npos);
    hc_cfg_clear();
    CHECK(hc_cfg_try_load() && hc_cfg().n == 3 && g_fs.get(MENUBAK_PATH) == L100);      // the next start: no lines, no second copy
    world(b3, ref3.c_str());
    CHECK(hc_cfg_try_load() && g_keeps == 0 && !g_fs.has(MENUBAK_PATH));                // a menu.cfg equal to the installer's list: nothing to keep
    world(b3, L100.c_str());
    g_fs.files[MENUBAK_PATH] = "an earlier copy";
    g_fs.deny = MENUBAK_PATH;
    CHECK(hc_cfg_try_load() && hc_cfg().n == 3 && lfile() == ref3 && g_fs.get(MENUBAK_PATH) == "an earlier copy" && g_disk.find("core=") == std::string::npos);
    world(b3, 0);
    CHECK(hc_cfg_try_load() && g_keeps == 0 && !g_fs.has(MENUBAK_PATH));                 // no menu.cfg: nothing to keep

    // 4: a boot.cfg that exists and cannot be read is no absent one: the host waits, takes no defaults and writes nothing; only "certainly absent" goes on without it
    world(old_boot(40, 3), 0);
    hc_cfg_try_load();
    const std::string L40 = lfile();
    const std::string D40 = g_disk;
    world(D40, L40.c_str());
    g_disk_ok = false;
    stub_load_default_calls = 0;
    CHECK(!hc_cfg_try_load() && !hc_cfg_loaded() && hc_cfg().n == 0 && g_writes == 0 && stub_load_default_calls == 0);
    CHECK(hc_entry_add("x", "/SD/x.cor", "", 1, 1, 1) == HCR_SAVE_FAILED && g_writes == 0 && g_disk == D40 && lfile() == L40);
    g_disk_ok = true;
    CHECK(hc_cfg_try_load() && hc_cfg().n == 40 && hc_cfg().boot == BOOT_MENU && g_writes == 0);   // the drive answers: its boot.cfg is read, not replaced by defaults
    world(D40, L40.c_str());
    g_disk_absent = true;
    CHECK(hc_cfg_try_load() && hc_cfg().n == 40);             // certainly absent, the list is there: the list is the menu

    // 9: the longest core= line the fields can make fits: 256 of them are written, read back and proven whole; the core application's buffer keeps its size
    CHECK(BOOT_LINE_MAX == 278 && BOOT_TEXT_MAX == 32 * 260 + 128 && BOOT_LIST_TEXT_MAX == 256 * 278 + 128);
    world("direct=1\n", 0);
    hc_cfg_reset("direct=1\n");
    const std::string nm47(47, 'N'), pa95(95, 'P'), hs64(64, 'a'), cf32(32, 'C');
    for (int i = 0; i < BOOT_MAX; i++) {
        std::string p = pa95;
        snprintf(&p[0], 8, "/SD/%03d", i);
        p[7] = 'P';
        CHECK(hc_entry_add(nm47.c_str(), p.c_str(), hs64.c_str(), 4294967295u, 4294967295u, 0xffffffffu, 0) == HCR_OK && hc_entry_defcfg(i, cf32.c_str()) == HCR_OK);
    }
    {
        static char t[BOOT_LIST_TEXT_MAX];
        int n = bootcfg_format_list(&hc_cfg(), t, sizeof(t));
        const char *line = strstr(t, "core=");
        CHECK(n > 0 && line && (int)(strchr(line, '\n') - line) + 1 == BOOT_LINE_MAX && n <= BOOT_LIST_TEXT_MAX - 1);
    }
    CHECK(hc_cfg().n == 256 && bootcfg_list_complete(lfile().c_str()));
    hc_cfg_clear();
    CHECK(hc_cfg_try_load() && hc_cfg().n == 256 && strlen(hc_cfg().e[255].path) == 95 && !strcmp(hc_cfg().e[255].defcfg, cf32.c_str()) && hc_cfg().e[255].size == 4294967295u && hc_cfg().e[255].hdr == 0xffffffffu);
    (void)one;

    // 8: the moved order cannot be written before a start: the screen is told, the core starts all the same
    world(old_boot(120, 7), 0);
    hc_cfg_try_load();
    hc_entry_move(0, +1);
    g_budget = 0;
    g_writes = 0;
    g_cfg_failed = 0;
    SeqRun r = run_seq(true, false, false, HC_START_MENU);
    CHECK(g_cfg_failed == 1 && has(r.calls, "cfg_failed") && r.jumped && hc_order_pending());
    g_budget = -1;
    hc_entry_move(1, +1);
    g_cfg_failed = 0;
    r = run_seq(true, false, false, HC_START_MENU);
    CHECK(g_cfg_failed == 0 && r.jumped && !hc_order_pending());
}

// ---- T347 review 7: without the entry table every entry is unknown and nothing is kept --------------------------------------------------------------------------------
static void *no_memory(size_t, size_t) { return 0; }
static void ent_alloc()
{
    static NoFs fs;
    static const HcPlatform plat = { p_load, p_save, p_changed, &fs, 0, 0 };
    hc_init(&plat);
    hc_ent_alloc_set(no_memory);
    hc_cfg_reset("direct=1\ndefault=0\ncore=/SD/cores/a.cor|A||0|0|00000000\ncore=/SD/cores/b.cor|B||0|0|00000000\n");
    hc_entry_origin(0, 7);
    CHECK(hc_einfo(0).origin == 0 && hc_est(0) == ES_UNKNOWN && hc_est(1) == ES_UNKNOWN && !hc_efull(0));
    hc_entry_origin(1, 9);
    CHECK(hc_einfo(0).origin == 0 && hc_einfo(1).origin == 0 && hc_einfo(200).origin == 0);       // the shared object is never kept: one entry's write is not another's state
    hc_lazy_reset();
    hc_lazy_window(0, 1);
    HcLazy z;
    int guard = 0;
    while (hc_lazy_step(false, 0, &z) && guard++ < 20) {
    }
    CHECK(guard < 20 && hc_est(0) == ES_UNKNOWN && hc_est(1) == ES_UNKNOWN);
    hc_ent_alloc_set(0);                                       // memory again: the table is made at the next use
    hc_entry_origin(0, 7);
    CHECK(hc_einfo(0).origin == 7 && hc_einfo(1).origin == 0);
    hc_ent_alloc_set(0);
}

// ---- T347 S8: a start with 256 entries reads the same rows as one with 32: the default, the cursor and the rows on the screen --------------------------------------------
static void lazy256()
{
    static NoFs fs;
    static const HcPlatform plat = { p_load, p_save, p_changed, &fs, 0, 0 };
    hc_init(&plat);
    auto run = [&](int n, int *units) {
        std::string t = "direct=1\ndefault=0\n";
        for (int i = 0; i < n; i++) {
            char l[96];
            snprintf(l, sizeof(l), "core=/SD/cores/e%d.cor|E%d||0|0|00000000\n", i, i);
            t += l;
        }
        hc_cfg_reset(t.c_str());
        hc_lazy_reset();
        hc_lazy_window(0, 9);
        fs.opens = fs.stats = 0;
        HcLazy z;
        *units = 0;
        while (hc_lazy_step(false, 0, &z)) {
            (*units)++;
        }
    };
    int u32, u256;
    run(32, &u32);
    const int o32 = fs.opens, s32 = fs.stats;
    run(256, &u256);
    CHECK(hc_cfg().n == 256 && s32 > 0 && fs.opens == o32 && fs.stats == s32 && u256 == u32);
    CHECK(hc_est(9) == ES_UNKNOWN && hc_est(255) == ES_UNKNOWN && hc_est(8) == ES_MISSING);       // the rows beyond the window are not read
    // T360 D20: a move takes what was read of both rows along and reads nothing again; with the web page connected every row is read
    fs.opens = fs.stats = 0;
    HcLazy z;
    CHECK(hc_entry_move(8, +1) == HCR_OK && hc_est(9) == ES_MISSING && hc_est(8) == ES_UNKNOWN);
    CHECK(hc_entry_move(9, -1) == HCR_OK && hc_est(8) == ES_MISSING && hc_est(9) == ES_UNKNOWN);
    CHECK(!hc_lazy_step(false, 0, &z) && fs.stats == 0);
    hc_lazy_window(0, 9, true);
    while (hc_lazy_step(false, 0, &z)) {
    }
    CHECK(hc_est(9) == ES_MISSING && hc_est(255) == ES_MISSING);
    hc_lazy_window(0, 9);
}

// T352: F8 tab 5, the list of network drives, the keys' effects and the test's answer, over a fake board table
static std::vector<HcNdForm> g_nd_store;
static int g_nd_test_state, g_nd_test_polls;
static int nd_f_list(HcNdRow *out, int max)
{
    int n = 0;
    for (size_t i = 0; i < g_nd_store.size() && n < max; i++) {
        out[n++] = g_nd_store[i].row;
    }
    return n;
}
static bool nd_f_save(const HcNdForm *f, int at, char *why, int n)
{
    for (size_t i = 0; i < g_nd_store.size(); i++) {
        if (!strcasecmp(g_nd_store[i].row.name, f->row.name) && (int)i != at) {
            snprintf(why, (size_t)n, "This name is taken by another drive");
            return false;
        }
    }
    HcNdForm g = *f;
    g.row.has_password = f->pw_mode == HCND_PW_NEW ? f->password[0] != 0 : f->pw_mode == HCND_PW_KEEP && at >= 0 ? g_nd_store[at].row.has_password : false;
    if (at < 0) {
        g_nd_store.push_back(g);
    } else {
        g_nd_store[at] = g;
    }
    return true;
}
static bool nd_f_remove(int at, char *, int) { g_nd_store.erase(g_nd_store.begin() + at); return true; }
static bool nd_f_test_start(const HcNdForm *, int) { g_nd_test_state = 1; g_nd_test_polls = 0; return true; }
static int nd_f_test_poll(char *text, int n)
{
    if (g_nd_test_state == 1 && ++g_nd_test_polls < 3) {
        return 0;
    }
    snprintf(text, (size_t)n, "Login refused: check the user and the password");
    return 2;
}
static const HcNdAccess nd_fake = { nd_f_list, nd_f_save, nd_f_remove, nd_f_test_start, nd_f_test_poll };

static void netdrives_tab()
{
    char m[200];
    hc_nd_install(0);
    hc_nd_refresh();
    CHECK(!hc_nd_available() && hc_nd_count() == 0);
    HcNdForm f;
    hc_nd_form_of(-1, &f);
    CHECK(!hc_nd_save(f, -1, m, sizeof(m)) && strstr(m, "not available"));                // a screen without a board says so
    hc_nd_install(&nd_fake);
    CHECK(hc_nd_available());
    snprintf(f.row.name, sizeof(f.row.name), "NAS");
    f.row.type = HCND_SMB;
    snprintf(f.row.server, sizeof(f.row.server), "nas.local");
    snprintf(f.row.path, sizeof(f.row.path), "Games");
    snprintf(f.row.user, sizeof(f.row.user), "alex");
    snprintf(f.password, sizeof(f.password), "secret");
    CHECK(f.row.read_only && f.pw_mode == HCND_PW_NEW);                                  // a new drive starts read only, and asks for its password
    CHECK(hc_nd_save(f, -1, m, sizeof(m)) && hc_nd_count() == 1 && strstr(m, "NAS added"));
    CHECK(!hc_nd_save(f, -1, m, sizeof(m)) && strstr(m, "taken") && hc_nd_count() == 1);   // the second drive of that name is refused with the store's words
    char v[100], h[300];
    hc_nd_value(*hc_nd_row(0), v, sizeof(v));
    hc_nd_help(*hc_nd_row(0), h, sizeof(h));
    CHECK_S(v, "SMB\tnas.local\tread only\tIdle");
    CHECK_S(h, "SMB nas.local/Games");                                 // the line under the list never names a password
    hc_nd_form_of(0, &f);
    CHECK(f.pw_mode == HCND_PW_KEEP && f.row.has_password && !f.password[0]);             // a change starts from the row, the password is kept unless the person says otherwise
    f.row.read_only = false;
    CHECK(hc_nd_save(f, 0, m, sizeof(m)) && hc_nd_row(0)->has_password && !hc_nd_row(0)->read_only && strstr(m, "saved"));
    f.pw_mode = HCND_PW_NONE;
    CHECK(hc_nd_save(f, 0, m, sizeof(m)) && !hc_nd_row(0)->has_password);
    // the test: a task answers some time later, once
    CHECK(hc_nd_test(0, m, sizeof(m)) && strstr(m, "Testing NAS") && hc_nd_testing());
    CHECK(!hc_nd_test(0, m, sizeof(m)) && strstr(m, "running"));                           // one at a time
    bool ok = true;
    CHECK(!hc_nd_poll(m, sizeof(m), &ok) && !hc_nd_poll(m, sizeof(m), &ok));
    CHECK(hc_nd_poll(m, sizeof(m), &ok) && !ok && strstr(m, "NAS: Login refused") && !hc_nd_testing());
    CHECK(!hc_nd_poll(m, sizeof(m), &ok));
    // remove: the question names the drive only
    CHECK(hc_nd_remove_ask(0, m, sizeof(m)) && strstr(m, "NAS") && strstr(m, "RETURN = yes"));
    CHECK(!hc_nd_remove_ask(3, m, sizeof(m)));
    CHECK(hc_nd_remove(0, m, sizeof(m)) && hc_nd_count() == 0 && strstr(m, "NAS removed"));
    hc_nd_install(0);
}

int main(int argc, char **argv)
{
    if (argc > 1) {                                             // a large core of cor_pack.py (run.sh)
        FILE *f = fopen(argv[1], "rb");
        uint8_t t[65536];
        size_t n;
        while (f && (n = fread(t, 1, sizeof(t), f)) > 0) g_large.insert(g_large.end(), t, t + n);
        if (f) fclose(f);
        late_card();
    }
    netdrives_tab();
    find_keys();
    legends();
    table();
    resolve();
    commands();
    start_sequence();
    entries();
    boot_behaviour();
    seesaw_wiring();
    menu256();
    menu_safe();
    lazy256();
    ent_alloc();
    printf("test_hostcore: %d passed, %d failed\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}
