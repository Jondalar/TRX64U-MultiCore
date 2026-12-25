#include "hostdomain.h"
#include "host_core_webcfg.h"
#include "hostdecl.h"
#include "host_core.h"
#include "webui.h"
#include "webapi.h"
#include "host_core_ui.h"
#include "host_core_cfgov.h"
#include "keyboard.h"
#include "webfsops.h"
#include "webfile.h"
#include "svcjson.h"
#include "coretouch.h"
#include "host_core_txp.h"

FoFs *hostfs_fo(void);          // hostfs.h (not included: it pulls the file layer); tests/hostapp/hostcore_stubs.cc stands in
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

namespace {

#define SNAP_MAX 12000                    // under the host's WebSocket message limit (webui.cc ws_msg_max 12288) with room for the envelope: a snapshot is one message
#define QMAX 320
#define ROWS_WINDOW 24                    // rows of a list in a snapshot: the window around the cursor
#define PICK_MAX 24
#define CMD_BASE 0x10000                  // queue entries from CMD_BASE to CMD_BASE + CMD_N - 1 are commands; HC_ACT_KEY values (host_core.h) are intents; the rest are keys
#define CMD_N 16

enum DlgKind { DK_NONE = 0, DK_PAGE, DK_ENTRY, DK_PICK };

struct Dlg {
    int kind;
    HostPageInfo page;
    int yes_key, no_key;
    bool destructive;
    char entry_title[96], entry_sub[140], entry_typed[96], entry_hint[124];
    char pick_title[96], pick_hint[124];
    char pick_label[PICK_MAX][60];
    int pick_n, pick_sel;
};

// A command in the queue: it runs when it is popped, in order with the keys before it (a view change is a key, so a focus or a field step that belongs to the
// new view has to wait for it).
enum CmdKind { CMD_FOCUS_ROW = 1, CMD_FOCUS_FIELD, CMD_STEP, CMD_SET, CMD_GOTO, CMD_ARM_TEXT };
struct Cmd {
    int kind;
    char a[40], b[96];
    int n;
};

HostModel *g_m;
HostApiPlatform g_plat;
UicService g_svc;
char g_snap[SNAP_MAX];
bool g_up;

int g_q[QMAX];
int g_qh, g_qn;
Cmd g_cmd[CMD_N];
int g_cmd_next;
bool g_cmd_busy[CMD_N];

Dlg g_dlg;
bool g_waiting;
bool g_in_pump;
char g_ask_text[120];
bool g_grant_open;                          // T360 A: the service waits for the board to answer a grant question
char g_grant_code[5];
int g_ask_yes, g_ask_no;
bool g_ask_remote;
char g_arm_text[96];
bool g_arm_text_set;

char g_flow_id[8];
bool g_flow_on;
bool g_flow_cancel_sent;
bool g_flow_bad;
char g_flow_last_note[100];

// The destructive row action that waits for its answer. The screen owns the arm (hostmodel.h, HostModel::arm): the question is open exactly as long as the screen is
// armed with `token`. `used` with token 0: the question is being raised (claimed, the arm not made yet).
struct Pend {
    bool used;
    uint32_t token;
    char ask[120];                         // what UicQuestion::text holds
};
Pend g_pend;
char g_version[24];
// T360: a question of the web page's remove (the page's ops are not screen rows, so there is no arm to hold it): the entry as the page named it, asked once
struct WebPend {
    bool used, shown;                      // shown: the board's screen has been told (hostapi_webq_pending)
    int kind;                              // 0 remove an entry of the menu (id), 1 delete a file or folder (path)
    char id[16];
    char path[220];
    char ask[120];
};
WebPend g_webq;
// T360 B/2: a copy or a move the page asked for: planned (and answered) in the intent, run by the UI loop after the reply (hostapi_pass), as a job of the service
struct WebJob {
    bool pending, move, replace;
    int reg;                               // 1 install, 2 download, 3 remove, 4 update all (the page's F5), 5 host update of a .txu (addpath)
    char regid[56], regmedium[16];
    bool add;                              // not a copy: the entry at `addpath` goes into the boot menu (the SHA-256 of a large core takes seconds, so it is a job, not part of the intent)
    char addpath[220];
    FoPlan plan;
};
WebJob g_wjob;
const HostWebModel *g_wm;                  // T360: the page's reads and actions on the host's models (hostdomain.h), set by the app
bool g_revoke_pending;                     // the page's "remove all web access" was answered yes: done in hostapi_pass, outside the service's answer
uint32_t g_reg_last;                       // when the page last asked for the registry (hostapi_pass lets the client go after a quiet time)
bool (*g_job_tick)(const char *);          // the screen's line between the chunks of a job (hostapi_set_job_tick)
bool g_key_local = true;                   // the key the screen handles now came from the board

const HostDecl &D() { return host_decl(); }

// ---- the queue -------------------------------------------------------------------------------------------------------------------------
// A remote key waits at the tail and may not take the last QLOCAL_RESERVE places; the board's own key goes in front of whatever waits and may use them (T192 L5: the person at
// the device is never behind a remote client, and a key of theirs is not dropped without a word).
#define QLOCAL_RESERVE 16
#define QLOCAL 0x40000000                  // set on a key of the board's own: the screen tells a key at the board from one of the queue's
bool q_push(int v, bool local = false)
{
    if (g_qn >= (local ? QMAX : QMAX - QLOCAL_RESERVE)) {
        return false;
    }
    if (local) {
        g_qh = (g_qh + QMAX - 1) % QMAX;
        g_q[g_qh] = v | QLOCAL;
    } else {
        g_q[(g_qh + g_qn) % QMAX] = v;
    }
    g_qn++;
    return true;
}

// An intent of host_core in the queue, in order with the keys and commands around it; the screen takes it as it takes a key (on_key).
bool q_act(int act, bool local)
{
    return q_push(HC_ACT_KEY(act), local);
}

bool q_cmd(int kind, const char *a, const char *b, int n)
{
    for (int t = 0; t < CMD_N; t++) {
        int i = (g_cmd_next + t) % CMD_N;
        if (!g_cmd_busy[i]) {
            g_cmd_busy[i] = true;
            g_cmd[i].kind = kind;
            snprintf(g_cmd[i].a, sizeof(g_cmd[i].a), "%s", a ? a : "");
            snprintf(g_cmd[i].b, sizeof(g_cmd[i].b), "%s", b ? b : "");
            g_cmd[i].n = n;
            g_cmd_next = (i + 1) % CMD_N;
            if (!q_push(CMD_BASE + i)) {
                g_cmd_busy[i] = false;
                return false;
            }
            return true;
        }
    }
    return false;
}

void run_cmd(const Cmd &c)
{
    char why[120];
    why[0] = 0;
    switch (c.kind) {
    case CMD_FOCUS_ROW: g_m->focus(c.a, c.n); break;
    case CMD_FOCUS_FIELD: g_m->field_focus(c.a); break;
    case CMD_STEP: g_m->field_step(c.a, c.n, why, sizeof(why)); break;
    case CMD_SET: g_m->field_set(c.a, c.b, why, sizeof(why)); break;
    case CMD_GOTO: g_m->browse_goto(c.a, why, sizeof(why)); break;
    case CMD_ARM_TEXT:
        snprintf(g_arm_text, sizeof(g_arm_text), "%s", c.b);
        g_arm_text_set = true;
        break;
    }
    if (why[0]) {
        hostapi_note(why, true);
    }
}

// ---- key names ---------------------------------------------------------------------------------------------------------------------------
int key_code(const char *name)
{
    static const struct { const char *n; int k; } K[] = {
        { "up", KEY_UP }, { "down", KEY_DOWN }, { "left", KEY_LEFT }, { "right", KEY_RIGHT }, { "ret", KEY_RETURN }, { "return", KEY_RETURN },
        { "enter", KEY_RETURN }, { "back", KEY_ESCAPE }, { "esc", KEY_ESCAPE }, { "del", KEY_DELETE }, { "bksp", KEY_BACK }, { "runstop", KEY_BREAK },
        { "space", KEY_SPACE }, { "home", KEY_HOME }, { "pgup", KEY_PAGEUP }, { "pgdn", KEY_PAGEDOWN }, { "tab", KEY_TAB }, { "any", KEY_SPACE },
        { "ins", KEY_INSERT }, { "clear", KEY_CLEAR }, { "end", KEY_END },
        { "f1", KEY_F1 }, { "f2", KEY_F2 }, { "f3", KEY_F3 }, { "f4", KEY_F4 }, { "f5", KEY_F5 }, { "f6", KEY_F6 }, { "f7", KEY_F7 }, { "f8", KEY_F8 }
    };
    for (unsigned i = 0; i < sizeof(K) / sizeof(K[0]); i++) {
        if (!strcasecmp(name, K[i].n)) {
            return K[i].k;
        }
    }
    if (name[0] == '#' && name[1]) {                    // a raw code: the board's own keys enter by it
        return atoi(name + 1);
    }
    if (name[0] && !name[1] && (unsigned char)name[0] >= 0x20 && (unsigned char)name[0] < 0x7F) {
        return (unsigned char)name[0];
    }
    return -1;
}

// A key code as a `key` intent names it (what the snapshot advertises for a question).
void key_name(int k, char *out)
{
    out[0] = out[1] = out[2] = out[3] = out[4] = 0;
    if (k == KEY_RETURN) strcpy(out, "ret");
    else if (k == KEY_ESCAPE) strcpy(out, "esc");
    else if (k == KEY_LEFT) strcpy(out, "left");
    else if (k >= 0x20 && k < 0x7F) { out[0] = (char)k; }
    else snprintf(out, 8, "#%d", k);
}

// The intent that opens a view (the five navigation keys are intents of host_core).
int nav_act(int view)
{
    switch (view) {
    case HVW_MENU: return HCA_NAV_MENU;
    case HVW_BROWSE: return HCA_NAV_BROWSE;
    case HVW_DOWNLOAD: return HCA_NAV_DOWNLOAD;
    case HVW_EDIT: return HCA_NAV_EDIT;
    case HVW_SET: return HCA_NAV_SETTINGS;
    }
    return HCA_NONE;
}

bool q_act(int act, bool local = false);

// ---- rows and their ids -------------------------------------------------------------------------------------------------------------------
struct RowKey {
    char id[UIC_ID_MAX + 1];
};

void make_row_id(const char *prefix, const char *ident, int dup, char *out, int cap)
{
    uic_id_make(prefix, ident, out, cap);
    if (dup) {
        char suf[8];
        snprintf(suf, sizeof(suf), ".%d", dup + 1);
        int sl = (int)strlen(suf), l = (int)strlen(out);
        if (l + sl > UIC_ID_MAX) {
            l = UIC_ID_MAX - sl;
        }
        memcpy(out + l, suf, sl + 1);
    }
}

char g_seen[200][UIC_ID_MAX + 1];

// The id of row i of the list in the page; the same rule in the snapshot and in the lookup (a row whose identity another shares gets an ordinal).
int find_row(const HPage &pg, const char *id)
{
    if (!pg.list) {
        return -1;
    }
    int n = g_m->rows(pg.list);
    int nseen = 0;
    for (int i = 0; i < n; i++) {
        HRow r;
        if (!g_m->row(pg.list, i, &r)) {
            continue;
        }
        int dup = 0;
        for (int k = 0; k < nseen; k++) {
            char tmp[UIC_ID_MAX + 1];
            uic_id_make(pg.prefix, r.ident, tmp, sizeof(tmp));
            if (!strcmp(g_seen[k], tmp)) {
                dup++;
            }
        }
        char rid[UIC_ID_MAX + 1];
        make_row_id(pg.prefix, r.ident, dup, rid, sizeof(rid));
        if (nseen < 200) {
            uic_id_make(pg.prefix, r.ident, g_seen[nseen++], UIC_ID_MAX + 1);
        }
        if (!strcmp(rid, id)) {
            return i;
        }
    }
    return -1;
}

// T328 D10: F8 tab 2 shows the data lines of the page "net" above its rows, so the page "settings" lists them there
bool item_on_page(const HItem &it, const HPage &pg)
{
    return !strcmp(it.page, pg.id) || (!strcmp(pg.id, "settings") && !strcmp(it.page, "net") && g_m->set_tab() == 1);
}

const HItem *find_item_on(const HPage &pg, const char *id)
{
    const HostDecl &d = D();
    for (int i = 0; i < d.nitems; i++) {
        if (!item_on_page(d.items[i], pg)) {
            continue;
        }
        char iid[UIC_ID_MAX + 1];
        hd_item_id(d.items[i], iid, sizeof(iid));
        if (!strcmp(iid, id)) {
            return &d.items[i];
        }
    }
    return 0;
}

// An item by its full id, its short id, or its field key, on any page (a setting is set from wherever the menu is).
const HItem *find_item_any(const char *name)
{
    const HostDecl &d = D();
    const HItem *short_hit = 0;
    int shorts = 0;
    for (int i = 0; i < d.nitems; i++) {
        char iid[UIC_ID_MAX + 1];
        hd_item_id(d.items[i], iid, sizeof(iid));
        if (!strcmp(iid, name) || !strcmp(d.items[i].field, name)) {
            return &d.items[i];
        }
        if (!strcmp(d.items[i].id, name)) {
            short_hit = &d.items[i];
            shorts++;
        }
    }
    return shorts == 1 ? short_hit : 0;
}

const char *kind_name(int k)
{
    switch (k) {
    case HI_TOGGLE: return "toggle";
    case HI_VALUE: return "value";
    case HI_CHOICE: return "choice";
    case HI_TEXT: return "text";
    case HI_BUTTON: return "button";
    }
    return "info";
}

// ---- the owner of the keys --------------------------------------------------------------------------------------------------------------
const char *owner()
{
    if (g_m->picture_pending()) {
        return "picture";
    }
    if (g_m->find_open()) {
        return "search";                           // T192.4: the overlay owns every key; an intent of a remote client is refused with the reason (do_op, do_open, do_key)
    }
    if (g_waiting && (g_dlg.kind == DK_PAGE || g_dlg.kind == DK_ENTRY)) {
        return "dialog";                           // a pick list is rows to select and activate: the menu's own kind of screen
    }
    if (g_ask_text[0]) {
        return "dialog";
    }
    if (g_flow_on) {
        return "job";
    }
    if (g_m->dl_reading()) {
        return "download";                         // T239.4.2 D10: F5's read task is inside the registry client; nothing of a remote client reaches the app meanwhile
    }
    return "menu";
}

// F5's read is running: not a refusal for good but "not now" (the read ends on its own)
bool busy_reading(UicReply *r)
{
    if (!g_m->dl_reading()) {
        return false;
    }
    r->r = UR_BUSY;
    snprintf(r->why, sizeof(r->why), "F5 is reading the registries");
    return true;
}

bool action_applies(const HAction &a, HostModel &m)
{
    if (a.view >= 0 && a.view != m.view() && !(a.flags & HAF_GLOBAL)) {
        // a view-bound action is offered on its own view and runs from another one after the navigation key
    }
    if (a.mode >= 0 && m.view() == HVW_BROWSE && a.mode != m.mode()) {
        return false;
    }
    return true;
}

// Queues the action: the navigation key if the menu is on another view, the focus of its row or field, then its keys or its field step.
int queue_action(const HAction &a, int row, const char *text, char *why, int whycap)
{
    if (g_m->dl_reading()) {
        snprintf(why, whycap, "F5 is reading the registries");
        return UR_BUSY;
    }
    const int act = a.kind == HA_KEYS ? hc_act_by_name(a.name) : HCA_NONE;
    if (a.kind == HA_KEYS && act == HCA_NONE) {
        snprintf(why, whycap, "%s is not an intent of the host", a.name);
        return UR_BAD;
    }
    const char *list_src = a.src;
    bool nav = a.view >= 0 && a.view != g_m->view() && a.view != HVW_COLORS;
    if (a.mode >= 0 && !nav && g_m->view() == HVW_BROWSE && g_m->mode() != a.mode) {
        snprintf(why, whycap, "not in this mode of the browser");
        return UR_REFUSED;
    }
    if ((a.flags & HAF_ROW) && row < 0) {
        snprintf(why, whycap, "%s needs a row (target)", a.name);
        return UR_BAD;
    }
    if (g_qn + 8 > QMAX) {
        snprintf(why, whycap, "too many keys waiting");
        return UR_BUSY;
    }
    if (nav) {
        int na = nav_act(a.view);
        if (na != HCA_NONE) {
            q_act(na);
        }
    }
    if (a.kind == HA_KEYS && act == HCA_NET_COLORS) {
        q_act(HCA_SET_TAB1);                                    // T328: C is a key of F8 tab 1
    }
    bool ok = true;
    if (list_src && row >= 0) {
        ok = q_cmd(CMD_FOCUS_ROW, list_src, 0, row) && ok;
    }
    if (a.kind == HA_KEYS) {
        if (a.field) {
            ok = q_cmd(CMD_FOCUS_FIELD, a.field, 0, 0) && ok;
        }
        if ((a.flags & HAF_TEXT) && text && text[0]) {
            ok = q_cmd(CMD_ARM_TEXT, 0, text, 0) && ok;
        }
        q_act(act);
    } else if (a.kind == HA_FIELD) {
        ok = q_cmd(CMD_STEP, a.field, 0, a.dir) && ok;
    }
    if (!ok) {
        snprintf(why, whycap, "too many commands waiting");
        return UR_BUSY;
    }
    return UR_TAKEN;
}

}  // namespace

// ---- the domain -----------------------------------------------------------------------------------------------------------------------------
namespace {

void item_json(UicW &w, const HItem &it, const char *focus_field, HostModel &m, bool *focused_out, char *focus_id)
{
    HField f;
    memset(&f, 0, sizeof(f));
    if (!m.field(it.field, &f)) {
        f.visible = true;
        f.enabled = true;
    }
    if (!f.visible) {
        return;
    }
    char id[UIC_ID_MAX + 1];
    hd_item_id(it, id, sizeof(id));
    w.sep();
    w.open('{');
    w.ks("id", id);
    w.ks("kind", kind_name(it.kind));
    w.ks("title", it.title);
    if (f.value[0]) {
        w.ks("value", f.value);
    }
    w.kb("enabled", f.enabled);
    if (it.kind == HI_TOGGLE) {
        w.kb("on", f.on);
    }
    if (it.activate) {
        w.ks("act", it.activate);
    }
    if (focus_field && !strcmp(focus_field, it.field)) {
        w.kb("focused", true);
        if (f.help[0]) {
            w.ks("help", f.help);
        }
        snprintf(focus_id, UIC_ID_MAX + 1, "%s", id);
        *focused_out = true;
    }
    w.close('}');
}

void ops_json(UicW &w, HostModel &m)
{
    const HostDecl &d = D();
    const HPage &pg = hd_current_page(d, m);
    w.kopen("ops", '[');
    for (int i = 0; i < d.nactions; i++) {
        const HAction &a = d.actions[i];
        bool here = (a.flags & HAF_GLOBAL) || a.view < 0 || a.view == pg.view;
        if (!here || !action_applies(a, m)) {
            continue;
        }
        if (w.cap - w.p < 400) {
            break;
        }
        w.sep();
        w.open('{');
        w.ks("id", a.name);
        w.ks("title", a.title);
        if (a.flags & HAF_DESTRUCTIVE) w.kb("destructive", true);
        if (a.flags & HAF_ROW) w.kb("row", true);
        if (a.flags & HAF_TEXT) w.kb("text", true);
        if (a.flags & HAF_FLOW) w.kb("flow", true);
        w.close('}');
    }
    w.close(']');
}

class HostDomain : public UicDomain {
public:
    const char *app() override { return "host"; }
    const char *version() override { return g_version; }
    const char *keys_owner() override { return owner(); }

    void snapshot(UicW &w) override
    {
        const HostDecl &d = D();
        const HPage &pg = hd_current_page(d, *g_m);
        char tmp[200];
        w.ks("screen", pg.id);
        w.ks("title", pg.title);
        if (g_m->text("crumb", tmp, sizeof(tmp))) {
            w.ks("crumb", tmp);
        }
        w.kopen("areas", '[');
        for (int i = 0; i < d.npages; i++) {
            if (!d.pages[i].nav) {
                continue;
            }
            w.sep();
            w.open('{');
            w.ks("id", d.pages[i].id);
            w.ks("title", d.pages[i].title);
            w.ks("key", d.pages[i].nav);
            w.kb("active", d.pages[i].view == pg.view);
            w.close('}');
        }
        w.close(']');
        w.kopen("tabs", '[');
        w.close(']');
        // the cursor
        char cursor[80];
        cursor[0] = 0;
        g_m->text("cursor", cursor, sizeof(cursor));
        char focus[UIC_ID_MAX + 1];
        focus[0] = 0;
        bool focused = false;
        int rows_first = 0, rows_total = 0;
        w.kopen("items", '[');
        if (g_dlg.kind == DK_PICK) {
            for (int i = 0; i < g_dlg.pick_n; i++) {
                char id[UIC_ID_MAX + 1];
                make_row_id("pick:", g_dlg.pick_label[i], 0, id, sizeof(id));
                w.sep();
                w.open('{');
                w.ks("id", id);
                w.ks("kind", "choice");
                w.ks("title", g_dlg.pick_label[i]);
                w.kb("enabled", true);
                if (i == g_dlg.pick_sel) {
                    w.kb("focused", true);
                    snprintf(focus, sizeof(focus), "%s", id);
                    focused = true;
                }
                w.close('}');
            }
        } else {
            for (int i = 0; i < d.nitems; i++) {
                if (item_on_page(d.items[i], pg)) {
                    item_json(w, d.items[i], cursor, *g_m, &focused, focus);
                }
            }
            int first = 0, total = 0;
            if (pg.list) {
                total = g_m->rows(pg.list);
                int cur = g_m->cursor(pg.list);
                first = cur - 4 < 0 ? 0 : cur - 4;                       // the cursor row is near the top of the window: a cut at the size limit keeps it
                int last = first + ROWS_WINDOW < total ? first + ROWS_WINDOW : total;
                const char *const *acts = pg.view == HVW_EDIT ? d.row_actions_edit : pg.view == HVW_BROWSE ? d.row_actions_file : d.row_actions_entry;
                // the ordinals of rows that share an identity count from the first row, whatever the window
                int nseen = 0;
                for (int i = 0; i < last; i++) {
                    HRow r;
                    if (!g_m->row(pg.list, i, &r)) {
                        continue;
                    }
                    char base[UIC_ID_MAX + 1];
                    uic_id_make(pg.prefix, r.ident, base, sizeof(base));
                    int dup = 0;
                    for (int k = 0; k < nseen; k++) {
                        if (!strcmp(g_seen[k], base)) dup++;
                    }
                    if (nseen < 200) snprintf(g_seen[nseen++], UIC_ID_MAX + 1, "%s", base);
                    if (i < first) {
                        continue;
                    }
                    if (w.cap - w.p < 900) {
                        w.kb("more", true);
                        break;
                    }
                    char rid[UIC_ID_MAX + 1];
                    make_row_id(pg.prefix, r.ident, dup, rid, sizeof(rid));
                    w.sep();
                    w.open('{');
                    w.ks("id", rid);
                    w.ks("kind", !strcmp(pg.list, "entry") ? "entry" : r.dir ? "dir" : "file");
                    w.ks("title", r.title);
                    if (r.sub[0]) w.ks("sub", r.sub);
                    if (r.badge[0]) w.ks("badge", r.badge);
                    if (r.ver[0]) w.ks("ver", r.ver);
                    if (r.value[0]) w.ks("value", r.value);
                    w.kb("enabled", r.enabled);
                    if (r.def) w.kb("default", true);
                    if (r.configs) w.ki("configs", r.configs);
                    if (!strcmp(pg.list, "entry")) w.kb("startable", r.startable);
                    if (r.marked) w.kb("marked", true);
                    if (acts) {
                        w.kopen("acts", '[');
                        for (const char *const *a = acts; *a; a++) {
                            w.sep();
                            w.str(*a);
                        }
                        w.close(']');
                    }
                    if (i == cur) {
                        w.kb("focused", true);
                        snprintf(focus, sizeof(focus), "%s", rid);
                        focused = true;
                    }
                    w.close('}');
                }
            }
            rows_first = first;
            rows_total = total;
        }
        w.close(']');
        w.ks("focus", focused ? focus : "");
        w.kopen("rows", '{');
        w.ki("first", rows_first);
        w.ki("total", g_dlg.kind == DK_PICK ? g_dlg.pick_n : rows_total);
        w.close('}');
        if (g_m->text("path", tmp, sizeof(tmp))) {
            w.ks("path", tmp);
        }
        if (pg.view == HVW_BROWSE) {
            w.ks("mode", g_m->mode() == HMODE_PICK ? "pick" : g_m->mode() == HMODE_INSPECT ? "inspect" : "normal");
            if (g_m->text("detail", tmp, sizeof(tmp))) {
                w.ks("detail", tmp);
            }
        }
        if (g_m->text("footer", tmp, sizeof(tmp))) {
            w.kopen("footer", '{');
            w.ks("legend", tmp);
            w.close('}');
        }
        w.kopen("status", '{');
        if (g_m->text("note", tmp, sizeof(tmp))) {
            w.ks("text", tmp);
        } else {
            w.ks("text", "");
        }
        w.kb("bad", g_flow_bad);
        w.close('}');
        w.kb("picture_pending", g_m->picture_pending());
        // a header: what the chips say
        w.kopen("header", '{');
        if (g_m->text("chips", tmp, sizeof(tmp))) {
            w.ks("chips", tmp);
        }
        w.close('}');
        // the modal the app waits in
        if (g_dlg.kind == DK_PAGE) {
            w.kopen("modal", '{');
            w.ks("kind", g_dlg.page.bar >= 0 ? "progress" : "page");
            w.ks("title", g_dlg.page.title);
            w.kopen("lines", '[');
            for (int i = 0; i < g_dlg.page.nlines; i++) {
                w.sep();
                w.str(g_dlg.page.line[i]);
            }
            w.close(']');
            if (g_dlg.page.hint[0]) w.ks("hint", g_dlg.page.hint);
            if (g_dlg.page.msg[0]) w.ks("msg", g_dlg.page.msg);
            if (g_dlg.page.input) w.ks("typed", g_dlg.page.typed);
            if (g_dlg.page.bar >= 0) w.ki("bar", g_dlg.page.bar);
            if (g_dlg.page.pct[0]) w.ks("pct", g_dlg.page.pct);
            w.close('}');
        } else if (g_dlg.kind == DK_ENTRY) {
            w.kopen("modal", '{');
            w.ks("kind", "entry");
            w.ks("title", g_dlg.entry_title);
            w.ks("sub", g_dlg.entry_sub);
            w.ks("typed", g_dlg.entry_typed);
            w.ks("hint", g_dlg.entry_hint);
            w.close('}');
        } else if (g_dlg.kind == DK_PICK) {
            w.kopen("modal", '{');
            w.ks("kind", "pick");
            w.ks("title", g_dlg.pick_title);
            if (g_dlg.pick_hint[0]) w.ks("hint", g_dlg.pick_hint);
            w.close('}');
        } else if (g_ask_text[0]) {
            w.kopen("modal", '{');
            w.ks("kind", "page");
            w.ks("title", g_ask_text);
            w.close('}');
        }
        ops_json(w, *g_m);
    }

    // ---- intents -------------------------------------------------------------------------------------------------------------------------
    void intent(const UicIntent &in, UicReply *r) override
    {
        switch (in.kind) {
        case UD_SELECT:
        case UD_ACTIVATE:
            select_or_activate(in, r);
            return;
        case UD_SET:
            do_set(in, r);
            return;
        case UD_OP:
            do_op(in, r);
            return;
        case UD_KEY:
            do_key(in, r);
            return;
        case UD_TEXT: {                                   // T192 D21: the open text field gets the text (and RETURN with `submit`)
            if (g_dlg.kind != DK_ENTRY && !(g_dlg.kind == DK_PAGE && g_dlg.page.input)) {
                r->r = UR_BLOCKED;
                snprintf(r->why, sizeof(r->why), "no text field is open");
                return;
            }
            int n = (int)strlen(in.value);
            if (n + 2 + g_qn > QMAX) {
                r->r = UR_BUSY;
                snprintf(r->why, sizeof(r->why), "too much text at once");
                return;
            }
            if (g_dlg.kind == DK_ENTRY) {
                q_push(KEY_CLEAR);
            }
            for (int i = 0; i < n; i++) {
                q_push((unsigned char)in.value[i]);
            }
            if (in.submit) {
                q_push(KEY_RETURN);
            }
            r->r = UR_TAKEN;
            return;
        }
        case UD_BACK: {
            if (g_pend.used) {                                // back on a question the screen shows is its no
                Pend p = g_pend;
                g_pend.used = false;
                if (p.token) {
                    g_m->disarm(p.token);
                }
                uic_close(&g_svc, "remote", "no");
                hostapi_note("Cancelled. Nothing was changed.", false);
                r->r = UR_TAKEN;
                return;
            }
            if (g_dlg.kind == DK_NONE && !g_ask_text[0] && !g_flow_on) {
                q_act(HCA_BACK);
                r->r = UR_TAKEN;
                return;
            }
            q_push(g_dlg.kind == DK_PAGE ? g_dlg.no_key : g_ask_text[0] ? g_ask_no : KEY_ESCAPE);
            r->r = UR_TAKEN;
            return;
        }
        case UD_OPEN:
            do_open(in, r);
            return;
        default:
            r->r = UR_BAD;
        }
    }

    void select_or_activate(const UicIntent &in, UicReply *r)
    {
        const HostDecl &d = D();
        const HPage &pg = hd_current_page(d, *g_m);
        if (g_dlg.kind == DK_PICK) {
            for (int i = 0; i < g_dlg.pick_n; i++) {
                char id[UIC_ID_MAX + 1];
                make_row_id("pick:", g_dlg.pick_label[i], 0, id, sizeof(id));
                if (!strcmp(id, in.item)) {
                    int delta = i - g_dlg.pick_sel;
                    for (int k = 0; k < (delta < 0 ? -delta : delta) && g_qn < QMAX - 2; k++) {
                        q_push(delta < 0 ? KEY_UP : KEY_DOWN);
                    }
                    if (in.kind == UD_ACTIVATE) {
                        q_push(KEY_RETURN);
                    }
                    r->r = UR_TAKEN;
                    return;
                }
            }
            r->r = UR_GONE;
            snprintf(r->why, sizeof(r->why), "no choice with that id");
            return;
        }
        if (const HItem *it = find_item_on(pg, in.item)) {
            HField f;
            memset(&f, 0, sizeof(f));
            g_m->field(it->field, &f);
            if (!f.visible && f.value[0] == 0 && f.help[0] == 0 && false) {
                r->r = UR_GONE;
                return;
            }
            if (it->kind == HI_INFO && !it->activate) {
                r->r = UR_REFUSED;
                snprintf(r->why, sizeof(r->why), "that line only shows a state");
                return;
            }
            if (in.kind == UD_SELECT) {
                g_m->field_focus(it->field);
                r->r = UR_TAKEN;
                return;
            }
            if (!it->activate) {
                r->r = UR_REFUSED;
                snprintf(r->why, sizeof(r->why), "set it with a value (a typed address)");
                g_m->field_focus(it->field);
                return;
            }
            if (!f.enabled) {
                r->r = UR_REFUSED;
                snprintf(r->why, sizeof(r->why), "%s", f.help[0] ? f.help : "that row does nothing now");
                return;
            }
            g_m->field_focus(it->field);
            run_action_named(it->activate, -1, "", r);
            return;
        }
        int idx = find_row(pg, in.item);
        if (idx < 0) {
            r->r = UR_GONE;
            snprintf(r->why, sizeof(r->why), "no row or item with that id on this screen");
            return;
        }
        if (in.kind == UD_SELECT) {
            g_m->focus(pg.list, idx);
            r->r = UR_TAKEN;
            return;
        }
        if (!pg.activate) {
            g_m->focus(pg.list, idx);
            r->r = UR_REFUSED;
            snprintf(r->why, sizeof(r->why), "this screen's rows take actions: use op with one of the row's acts");
            return;
        }
        run_action_named(pg.activate, idx, "", r);
    }

    void do_set(const UicIntent &in, UicReply *r)
    {
        const char *name = in.key[0] ? in.key : in.item;
        const HItem *it = find_item_any(name);
        if (!it) {
            r->r = UR_GONE;
            snprintf(r->why, sizeof(r->why), "no such setting");
            return;
        }
        HField f;
        memset(&f, 0, sizeof(f));
        g_m->field(it->field, &f);
        if (it->kind == HI_INFO || it->kind == HI_BUTTON) {
            r->r = UR_REFUSED;
            snprintf(r->why, sizeof(r->why), "that item has no value to set (activate it)");
            return;
        }
        if (!f.enabled) {
            r->r = UR_REFUSED;
            snprintf(r->why, sizeof(r->why), "%s", f.help[0] ? f.help : "that setting does nothing now");
            return;
        }
        r->why[0] = 0;
        int rc = g_m->field_set(it->field, in.value, r->why, sizeof(r->why));
        r->r = rc == 0 ? UR_TAKEN : UR_REFUSED;
    }

    // An action by name, with the row of its list and a text; the destructive ones ask first (D19a).
    void run_action_named(const char *name, int row, const char *text, UicReply *r)
    {
        const HAction *a = hd_action(D(), name);
        if (!a) {
            r->r = UR_GONE;
            snprintf(r->why, sizeof(r->why), "no such action");
            return;
        }
        run_action(*a, row, text, r);
    }

    // The screen's arm that belongs to a declared action ("key, same key"), or 0.
    static int arm_act_of(const HAction &a)
    {
        if (!(a.flags & HAF_DESTRUCTIVE) || a.kind != HA_KEYS) {
            return HARM_NONE;
        }
        if (!strcmp(a.name, "entry.remove")) return HARM_ENTRY_REMOVE;
        if (!strcmp(a.name, "browse.delete")) return HARM_FILE_DELETE;
        if (!strcmp(a.name, "wifi.forget")) return HARM_WIFI_FORGET;
        return HARM_NONE;
    }

    void run_action(const HAction &a, int row, const char *text, UicReply *r)
    {
        if (a.flags & HAF_DESTRUCTIVE) {
            const int act = arm_act_of(a);
            if (act) {
                ask_on_screen(a, act, row, r);
                return;
            }
            if (!(a.flags & HAF_FLOW)) {                      // no way to ask: it does not run (a flow's own page is its question: Cores and ROMs, delete)
                r->r = UR_REFUSED;
                snprintf(r->why, sizeof(r->why), "%s has no confirmation", a.name);
                return;
            }
        }
        r->why[0] = 0;
        r->r = queue_action(a, row, text, r->why, sizeof(r->why));
    }

    // T192 D21: the question is the screen's own arm. The question slot is claimed first; the screen arms (its own first key's code, on its own view) and may refuse; only
    // then the service's question is raised, so a refusal leaves nothing open and nothing queued.
    void ask_on_screen(const HAction &a, int act, int row, UicReply *r)
    {
        if (g_pend.used || g_svc.q_open) {
            r->r = UR_BUSY;
            snprintf(r->why, sizeof(r->why), "a confirmation is open already");
            return;
        }
        if (busy_reading(r)) {
            return;
        }
        const char *own = owner();
        if (strcmp(own, "menu") || g_dlg.kind == DK_PICK) {    // a dialog, a typed entry, a pick list, a job: the user is in the middle of something
            r->r = UR_BLOCKED;
            snprintf(r->why, sizeof(r->why), "the keys belong to %s now", strcmp(own, "menu") ? own : "a choice list");
            return;
        }
        if (g_qn > 0) {
            r->r = UR_BUSY;
            snprintf(r->why, sizeof(r->why), "keys are still waiting: try again");
            return;
        }
        if (a.flags & HAF_ROW) {
            if (row < 0) {
                r->r = UR_BAD;
                snprintf(r->why, sizeof(r->why), "%s needs a row (target)", a.name);
                return;
            }
        }
        HRow rr;
        memset(&rr, 0, sizeof(rr));
        if (a.src && row >= 0 && !g_m->row(a.src, row, &rr)) {
            r->r = UR_GONE;
            snprintf(r->why, sizeof(r->why), "no row to ask about");
            return;
        }
        g_pend.used = true;                                   // claimed
        g_pend.token = 0;
        r->why[0] = 0;
        uint32_t tok = 0;
        int ar = g_m->arm(act, row, rr.ident, &tok, r->why, sizeof(r->why));
        if (ar != HARM_ARMED) {
            g_pend.used = false;                              // released: the screen's words are the reply
            r->r = ar == HARM_BUSY ? UR_BUSY : UR_REFUSED;
            return;
        }
        g_pend.token = tok;
        snprintf(g_pend.ask, sizeof(g_pend.ask), "%s%s%s", a.ask ? a.ask : "Run it?", rr.title[0] ? " " : "", rr.title);
        UicQuestion q;
        memset(&q, 0, sizeof(q));
        snprintf(q.text, sizeof(q.text), "%s", g_pend.ask);
        q.destructive = true;
        snprintf(q.def, sizeof(q.def), "no");
        q.timeout_ms = 60000;
        if (!uic_ask(&g_svc, q, r->q)) {                      // cannot be: the slot was free
            g_pend.used = false;
            g_m->disarm(tok);
            r->r = UR_BUSY;
            snprintf(r->why, sizeof(r->why), "a question is open already");
            return;
        }
        r->why[0] = 0;
        r->r = UR_ASKED;
    }

    // ---- T360: the web page's ops, screen-free. They run here, on the UI task (the one writer), whatever the board shows; a dialog, a flow or a typed entry at the board refuses
    // them (the person there is in the middle of something). The page names the entry by id and the list by revision: a list that changed since the page read it is refused
    // (`refused`, why "The list changed ..."), never applied to another entry.
    static bool jget(const UicIntent &in, const char *key, char *out, int cap) { return uic_json_get(in.args, (int)strlen(in.args), key, out, cap) != 0; }

    // The file operations of the page: web.fs.mkdir {path}, rename {path, name}, delete {path} (asks), copy and move {path, to, replace}. The same refusals as the menu ops.
    bool web_fs_op(const UicIntent &in, UicReply *r)
    {
        const char *op = in.item + 7;
        if (busy_reading(r)) {
            return true;
        }
        if (strcmp(owner(), "menu") || g_dlg.kind != DK_NONE || g_flow_on || g_wjob.pending) {
            r->r = UR_BLOCKED;
            snprintf(r->why, sizeof(r->why), "The board is busy with something else: finish it there first.");
            return true;
        }
        char path[220], to[220], name[260], np[260], what[100], rep[8];
        const char *why = "";
        int st;
        if (!jget(in, "path", path, sizeof(path))) {
            r->r = UR_BAD;
            snprintf(r->why, sizeof(r->why), "A path is needed.");
            return true;
        }
        FoFs &fs = *hostfs_fo();
        if (!strcmp(op, "mkdir")) {
            st = webfs_mkdir(fs, path, &why);
        } else if (!strcmp(op, "rename")) {
            if (!jget(in, "name", name, sizeof(name))) {
                r->r = UR_BAD;
                snprintf(r->why, sizeof(r->why), "A name is needed.");
                return true;
            }
            int idx[BOOT_MAX];
            const int nref = fo_boot_refs(hc_cfg(), path, idx, BOOT_MAX);
            st = webfs_rename(fs, path, name, np, sizeof(np), &why);
            if (!st) {
                core_touched(path);
                core_touched(np);
                for (int k = 0; k < nref; k++) {
                    hc_lazy_mark(idx[k]);
                }
            }
        } else if (!strcmp(op, "delete")) {
            st = webfs_delete_check(fs, path, what, sizeof(what), &why);
            if (!st) {
                if (g_pend.used || g_webq.used || g_svc.q_open) {
                    r->r = UR_BUSY;
                    snprintf(r->why, sizeof(r->why), "a confirmation is open already");
                    return true;
                }
                int idx[BOOT_MAX];
                const int nref = fo_boot_refs(hc_cfg(), path, idx, BOOT_MAX);
                UicQuestion q;
                memset(&q, 0, sizeof(q));
                if (nref) {
                    snprintf(q.text, sizeof(q.text), "Delete %s? %d menu entr%s point%s at it.", what, nref, nref == 1 ? "y" : "ies", nref == 1 ? "s" : "");
                } else {
                    snprintf(q.text, sizeof(q.text), "Delete %s?", what);
                }
                snprintf(g_webq.ask, sizeof(g_webq.ask), "%s", q.text);
                snprintf(g_webq.path, sizeof(g_webq.path), "%s", path);
                g_webq.kind = 1;
                g_webq.shown = false;
                g_webq.used = true;
                q.destructive = true;
                snprintf(q.def, sizeof(q.def), "no");
                q.timeout_ms = 60000;
                if (!uic_ask(&g_svc, q, r->q)) {
                    g_webq.used = false;
                    r->r = UR_BUSY;
                    snprintf(r->why, sizeof(r->why), "a question is open already");
                    return true;
                }
                r->r = UR_ASKED;
                return true;
            }
        } else if (!strcmp(op, "copy") || !strcmp(op, "move")) {
            const bool move = op[0] == 'm';
            if (!jget(in, "to", to, sizeof(to))) {
                r->r = UR_BAD;
                snprintf(r->why, sizeof(r->why), "A target folder is needed.");
                return true;
            }
            st = webfs_plan(fs, move, path, to, &g_wjob.plan, &why);
            const bool replace = jget(in, "replace", rep, sizeof(rep)) && !strcmp(rep, "true");
            if (st == 409 && replace) {
                st = 0;
            }
            if (!st) {
                g_wjob.move = move;
                g_wjob.replace = replace;
                g_wjob.pending = true;                        // runs after this reply, in hostapi_pass
                r->r = UR_TAKEN;
                return true;
            }
        } else {
            r->r = UR_GONE;
            snprintf(r->why, sizeof(r->why), "no such action: %s", in.item);
            return true;
        }
        if (!st) {
            hostapi_fs_touched();
        }
        r->r = !st ? UR_TAKEN : st == 400 ? UR_BAD : st == 404 ? UR_GONE : st == 423 ? UR_BUSY : UR_REFUSED;
        snprintf(r->why, sizeof(r->why), "%s", why);
        if (st == 409 && !strcmp(op, "copy") + !strcmp(op, "move") && why[0]) {
            snprintf(r->why, sizeof(r->why), "exists: %s", why);          // the page asks "Replace?" and repeats with replace
        }
        return true;
    }

    // The page's questions of the registry and of F8: asked once on the service (the page and the board show it), the yes runs it (a job, or at once).
    bool web_ask(UicReply *r, int kind, const char *text, const char *arg)
    {
        if (g_pend.used || g_webq.used || g_svc.q_open) {
            r->r = UR_BUSY;
            snprintf(r->why, sizeof(r->why), "a confirmation is open already");
            return false;
        }
        UicQuestion q;
        memset(&q, 0, sizeof(q));
        snprintf(q.text, sizeof(q.text), "%s", text);
        snprintf(g_webq.ask, sizeof(g_webq.ask), "%s", text);
        snprintf(g_webq.path, sizeof(g_webq.path), "%s", arg ? arg : "");
        g_webq.kind = kind;
        g_webq.shown = false;
        g_webq.used = true;
        q.destructive = true;
        snprintf(q.def, sizeof(q.def), "no");
        q.timeout_ms = 60000;
        if (!uic_ask(&g_svc, q, r->q)) {
            g_webq.used = false;
            r->r = UR_BUSY;
            snprintf(r->why, sizeof(r->why), "a question is open already");
            return false;
        }
        r->r = UR_ASKED;
        return true;
    }

    // web.reg.install|download|remove|all|close {id, medium}: the page's F5 (host_core_dl: the same client and rules as the board's F5).
    bool web_reg_op(const UicIntent &in, UicReply *r)
    {
        const char *op = in.item + 8;
        if (!g_wm || !g_wm->reg_act) {
            r->r = UR_GONE;
            snprintf(r->why, sizeof(r->why), "This host does not offer that.");
            return true;
        }
        if (!strcmp(op, "close")) {
            if (!(g_wm->view_busy && g_wm->view_busy()) && !g_flow_on) {
                g_wm->reg_close();
            }
            r->r = UR_TAKEN;
            return true;
        }
        if (strcmp(owner(), "menu") || g_dlg.kind != DK_NONE || g_flow_on || g_wjob.pending || (g_wm->view_busy && g_wm->view_busy())) {
            r->r = UR_BLOCKED;
            snprintf(r->why, sizeof(r->why), "The board is busy with something else: finish it there first.");
            return true;
        }
        if (busy_reading(r)) {
            return true;
        }
        char id[56] = "", med[16] = "", msg[200];
        jget(in, "id", id, sizeof(id));
        jget(in, "medium", med, sizeof(med));
        const bool all = !strcmp(op, "all");
        if (!all && !g_wm->reg_name(id)[0]) {
            r->r = UR_GONE;
            snprintf(r->why, sizeof(r->why), "That row is not in the list any more. It is read again.");
            return true;
        }
        g_reg_last = g_plat.now_ms ? g_plat.now_ms() : 0;
        if (!strcmp(op, "remove")) {
            if (!g_wm->reg_can_remove(id)) {
                r->r = UR_REFUSED;
                snprintf(r->why, sizeof(r->why), "That core is not installed from this registry.");
                return true;
            }
            char t[140];
            snprintf(t, sizeof(t), "Remove %s from the board? Its folder with ROMs and saves stays.", g_wm->reg_name(id));
            web_ask(r, 2, t, id);
            return true;
        }
        if (all) {
            const int n = g_wm->reg_updates();
            if (!n) {
                r->r = UR_REFUSED;
                snprintf(r->why, sizeof(r->why), "Nothing to update.");
                return true;
            }
            char t[100];
            snprintf(t, sizeof(t), "Update %d core%s from the registry?", n, n == 1 ? "" : "s");
            web_ask(r, 3, t, "");
            return true;
        }
        const int what = !strcmp(op, "download") ? 2 : 1;
        if (g_wm->reg_act(id, 0, med, msg, sizeof(msg)) == 2) {          // the home medium is not known: the page asks which
            r->r = UR_REFUSED;
            snprintf(r->why, sizeof(r->why), "home:%s", msg);
            return true;
        }
        g_wjob.reg = what;
        g_wjob.add = false;
        snprintf(g_wjob.regid, sizeof(g_wjob.regid), "%s", id);
        snprintf(g_wjob.regmedium, sizeof(g_wjob.regmedium), "%s", med);
        g_wjob.pending = true;
        r->r = UR_TAKEN;
        return true;
    }

    // web.sys.power {off}, web.sys.revoke, web.sys.update {path}: F8's actions; the first two ask.
    bool web_sys_op(const UicIntent &in, UicReply *r)
    {
        const char *op = in.item + 8;
        if (strcmp(owner(), "menu") || g_dlg.kind != DK_NONE || g_flow_on || g_wjob.pending) {
            r->r = UR_BLOCKED;
            snprintf(r->why, sizeof(r->why), "The board is busy with something else: finish it there first.");
            return true;
        }
        if (!strcmp(op, "power")) {
            char off[8];
            const bool o = jget(in, "off", off, sizeof(off)) && !strcmp(off, "true");
            web_ask(r, o ? 5 : 4, o ? "Power off the board? The page will not answer until it is switched on again." : "Power cycle the board? It starts again from the power-on state.", "");
            return true;
        }
        if (!strcmp(op, "revoke")) {
            web_ask(r, 6, "Remove all web access? Every browser has to ask for access again.", "");
            return true;
        }
        if (!strcmp(op, "update")) {
            char p[220], np[220];
            const char *why = "";
            int st = jget(in, "path", p, sizeof(p)) ? webfile_check(p, np, sizeof(np), &why) : 400;
            FoStat fst;
            const size_t l = st ? 0 : strlen(np);
            if (!st && (l < 5 || strcasecmp(np + l - 4, ".txu"))) {
                st = 400;
                why = "That is not an update file (.txu).";
            } else if (!st && (!hostfs_fo()->stat(np, &fst) || fst.dir)) {
                st = 404;
                why = "That file is not there.";
            }
            if (st || !g_wm || !g_wm->update_run) {
                r->r = st == 404 ? UR_GONE : UR_BAD;
                snprintf(r->why, sizeof(r->why), "%s", st ? why : "This host does not offer that.");
                return true;
            }
            g_wjob.reg = 5;
            g_wjob.add = false;
            snprintf(g_wjob.addpath, sizeof(g_wjob.addpath), "%s", np);
            g_wjob.pending = true;
            r->r = UR_TAKEN;
            return true;
        }
        r->r = UR_GONE;
        snprintf(r->why, sizeof(r->why), "no such action: %s", in.item);
        return true;
    }

    // The named configs and the core settings of the page: web.cfg.create {id, name, from}, rename {id, name, to}, delete {id, name} (asks), auto {id, name}, set {id, config, key, value}.
    // The entry is the page's id; the files are the core folder's (host_core_webcfg.cc); the host checks every name and value.
    bool web_cfg_op(const UicIntent &in, UicReply *r)
    {
        const char *op = in.item + 8;
        if (busy_reading(r)) {
            return true;
        }
        if (strcmp(owner(), "menu") || g_dlg.kind != DK_NONE || g_flow_on || g_wjob.pending) {
            r->r = UR_BLOCKED;
            snprintf(r->why, sizeof(r->why), "The board is busy with something else: finish it there first.");
            return true;
        }
        char id[16], a[CONFIG_NAME_MAX + 8], b[130], c[CONFIG_NAME_MAX + 8], key[64];
        a[0] = b[0] = c[0] = key[0] = 0;
        const int i = jget(in, "id", id, sizeof(id)) ? webapi_find(&hc_cfg(), id) : -1;
        if (i < 0 || !g_wm || !g_wm->cfg_op) {
            r->r = i < 0 ? UR_GONE : UR_BLOCKED;
            snprintf(r->why, sizeof(r->why), i < 0 ? "That entry is not in the list any more. It is read again." : "This host does not offer that.");
            return true;
        }
        int wop = 0;
        if (!strcmp(op, "create")) {
            wop = HWC_CREATE;
            jget(in, "name", a, sizeof(a));
            jget(in, "from", b, sizeof(b));
        } else if (!strcmp(op, "rename")) {
            wop = HWC_RENAME;
            jget(in, "name", a, sizeof(a));
            jget(in, "to", b, sizeof(b));
        } else if (!strcmp(op, "delete")) {
            wop = HWC_DELETE;
            jget(in, "name", a, sizeof(a));
        } else if (!strcmp(op, "auto")) {
            wop = HWC_AUTO;
            jget(in, "name", a, sizeof(a));
        } else if (!strcmp(op, "set")) {
            wop = HWC_SET;
            jget(in, "key", key, sizeof(key));
            jget(in, "value", b, sizeof(b));
            jget(in, "config", c, sizeof(c));
        } else {
            r->r = UR_GONE;
            snprintf(r->why, sizeof(r->why), "no such action: %s", in.item);
            return true;
        }
        if (wop == HWC_DELETE) {                                  // asked on the page and on the board; the yes deletes (hostapi_webq_answer)
            if (!a[0]) {
                r->r = UR_BAD;
                snprintf(r->why, sizeof(r->why), "A config name is needed.");
                return true;
            }
            char t[120];
            snprintf(t, sizeof(t), "Delete the config %s? The file goes.", a);
            if (web_ask(r, 7, t, a)) {
                snprintf(g_webq.id, sizeof(g_webq.id), "%s", id);
            }
            return true;
        }
        const char *why = "";
        const int st = g_wm->cfg_op(wop, hc_cfg().e[i].path, i, wop == HWC_SET ? key : a, b, c, &why);
        if (!st) {
            hc_ui_list_changed();                               // the number of configs is part of the page's list
        }
        r->r = !st ? UR_TAKEN : st == 400 ? UR_BAD : st == 404 ? UR_GONE : UR_REFUSED;
        snprintf(r->why, sizeof(r->why), "%s", why);
        return true;
    }

    bool web_op(const UicIntent &in, UicReply *r)
    {
        if (!strncmp(in.item, "web.cfg.", 8)) {
            return web_cfg_op(in, r);
        }
        if (!strncmp(in.item, "web.fs.", 7)) {
            return web_fs_op(in, r);
        }
        if (!strncmp(in.item, "web.reg.", 8)) {
            return web_reg_op(in, r);
        }
        if (!strncmp(in.item, "web.sys.", 8)) {
            return web_sys_op(in, r);
        }
        if (strncmp(in.item, "web.menu.", 9)) {
            return false;
        }
        const char *op = in.item + 9;
        if (busy_reading(r)) {
            return true;
        }
        if (strcmp(owner(), "menu") || g_dlg.kind != DK_NONE) {
            r->r = UR_BLOCKED;
            snprintf(r->why, sizeof(r->why), "The board is busy with something else: finish it there first.");
            return true;
        }
        const BootCfg &c = hc_cfg();
        char v[96], id[16], rv[16];
        if (jget(in, "rev", rv, sizeof(rv)) && strtoul(rv, 0, 10) != webapi_menu_rev(&c)) {
            r->r = UR_REFUSED;
            snprintf(r->why, sizeof(r->why), "The list changed at the board. It is read again.");
            return true;
        }
        if (!strcmp(op, "add")) {                                 // T360: add a core file to the boot menu (F3's A for a path of the page)
            char p[220], np[220];
            const char *why = "";
            if (g_wjob.pending || g_flow_on) {
                r->r = UR_BUSY;
                snprintf(r->why, sizeof(r->why), "Another job is running.");
                return true;
            }
            int st = jget(in, "path", p, sizeof(p)) ? webfile_check(p, np, sizeof(np), &why) : 400;
            FoStat fst;
            if (!st && (!hostfs_fo()->stat(np, &fst) || fst.dir)) {
                st = 404;
                why = "That file is not there.";
            } else if (!st && hc_in_menu(np) >= 0) {
                st = 409;
                why = "That file is in the boot menu already.";
            } else if (!st && c.n >= BOOT_MAX) {
                st = 409;
                why = "The boot menu is full: remove an entry first.";
            }
            if (st) {
                r->r = st == 404 ? UR_GONE : st == 400 ? UR_BAD : st == 403 ? UR_REFUSED : UR_REFUSED;
                snprintf(r->why, sizeof(r->why), "%s", why[0] ? why : "A path is needed.");
                return true;
            }
            g_wjob.add = true;
            snprintf(g_wjob.addpath, sizeof(g_wjob.addpath), "%s", np);
            g_wjob.pending = true;                              // runs after this reply, in hostapi_pass
            r->r = UR_TAKEN;
            return true;
        }
        int i = -1;
        if (strcmp(op, "boot")) {
            const bool clear = !strcmp(op, "default") && jget(in, "id", id, sizeof(id)) && !id[0];
            if (!clear) {
                i = jget(in, "id", id, sizeof(id)) ? webapi_find(&c, id) : -1;
                if (i < 0) {
                    r->r = UR_GONE;
                    snprintf(r->why, sizeof(r->why), "That entry is not in the list any more. It is read again.");
                    return true;
                }
            }
        }
        r->r = UR_TAKEN;
        int res = HCR_OK;
        if (!strcmp(op, "move")) {
            int t = -1;
            const bool after = jget(in, "after", v, sizeof(v));
            if (!(after || jget(in, "before", v, sizeof(v))) || (t = webapi_find(&c, v)) < 0 || t == i) {
                r->r = UR_GONE;
                snprintf(r->why, sizeof(r->why), "The place to move to is not in the list any more. It is read again.");
                return true;
            }
            const int want = t < i ? (after ? t + 1 : t) : (after ? t : t - 1);
            for (int cur = i; cur != want; cur += want > cur ? 1 : -1) {
                hc_entry_move(cur, want > cur ? 1 : -1);          // one step at a time: the default follows the entry
            }
        } else if (!strcmp(op, "rename")) {
            if (!jget(in, "name", v, sizeof(v))) {
                r->r = UR_BAD;
                snprintf(r->why, sizeof(r->why), "A name is needed.");
                return true;
            }
            res = hc_entry_rename(i, v);
            if (res == HCR_REFUSED) {
                r->r = UR_REFUSED;
                snprintf(r->why, sizeof(r->why), "That name cannot be used.");
            }
        } else if (!strcmp(op, "default")) {
            res = hc_entry_default(i);                              // i = -1: no default
        } else if (!strcmp(op, "boot")) {
            const int mode = jget(in, "mode", v, sizeof(v)) ? (!strcmp(v, "auto") ? BOOT_AUTO : !strcmp(v, "last") ? BOOT_LAST : !strcmp(v, "menu") ? BOOT_MENU : -1) : -1;
            if (mode < 0) {
                r->r = UR_BAD;
                snprintf(r->why, sizeof(r->why), "The boot mode is menu, auto or last.");
                return true;
            }
            res = hc_boot_set(mode);
        } else if (!strcmp(op, "remove")) {
            if (g_pend.used || g_webq.used || g_svc.q_open) {
                r->r = UR_BUSY;
                snprintf(r->why, sizeof(r->why), "a confirmation is open already");
                return true;
            }
            UicQuestion q;
            memset(&q, 0, sizeof(q));
            snprintf(q.text, sizeof(q.text), "Remove this entry from the boot menu? %s", c.e[i].name);
            snprintf(g_webq.ask, sizeof(g_webq.ask), "%s", q.text);
            q.destructive = true;
            snprintf(q.def, sizeof(q.def), "no");
            q.timeout_ms = 60000;
            g_webq.used = true;
            g_webq.shown = false;
            g_webq.kind = 0;
            snprintf(g_webq.id, sizeof(g_webq.id), "%s", id);
            if (!uic_ask(&g_svc, q, r->q)) {
                g_webq.used = false;
                r->r = UR_BUSY;
                snprintf(r->why, sizeof(r->why), "a question is open already");
                return true;
            }
            r->r = UR_ASKED;
        } else if (!strcmp(op, "start")) {
            const int cr = jget(in, "config", v, sizeof(v)) ? 1 : 0;    // absent: the entry's auto config
            char kind[8];
            const int k = uic_json_get(in.args, (int)strlen(in.args), "config", kind, sizeof(kind));   // 1 a name, 3 null: no config at all
            if (cr && k == 3) {
                hc_ui_web_config_none(c.e[i].path);
            } else if (cr && v[0]) {
                if (!hc_cfgov_exists(c.e[i].path, v)) {
                    r->r = UR_GONE;
                    snprintf(r->why, sizeof(r->why), "That entry has no config of that name.");
                    return true;
                }
                hc_ui_web_config(c.e[i].path, v);
            } else if (cr) {
                hc_ui_web_config_none(c.e[i].path);
            } else {
                hc_ui_web_config("", "");
            }
            UicIntent sub;
            memset(&sub, 0, sizeof(sub));
            sub.kind = UD_OP;
            snprintf(sub.item, sizeof(sub.item), "web.start");
            snprintf(sub.target, sizeof(sub.target), "#%d", i);
            do_op(sub, r);
            if (r->r != UR_TAKEN && r->r != UR_ASKED) {
                hc_ui_web_config("", "");                           // refused: nothing stays armed
            }
            return true;
        } else {
            r->r = UR_GONE;
            snprintf(r->why, sizeof(r->why), "no such action: %s", in.item);
            return true;
        }
        if (res == HCR_SAVE_FAILED) {
            snprintf(r->why, sizeof(r->why), "Done in memory, but the menu file could not be written.");
        }
        return true;
    }

    void do_op(const UicIntent &in, UicReply *r)
    {
        if (web_op(in, r)) {
            return;
        }
        const HAction *a = hd_action(D(), in.item);
        if (!a) {
            r->r = UR_GONE;
            snprintf(r->why, sizeof(r->why), "no such action: %s", in.item);
            return;
        }
        if (busy_reading(r)) {
            return;
        }
        const char *own = owner();
        bool free_action = (a->flags & HAF_GLOBAL) || !strcmp(a->name, "back") || !strncmp(a->name, "cursor.", 7);
        if (strcmp(own, "menu") && (!free_action || !strcmp(own, "search") || !strcmp(own, "download"))) {
            r->r = UR_BLOCKED;
            snprintf(r->why, sizeof(r->why), "the keys belong to %s now", own);
            return;
        }
        int row = -1;
        if (in.target[0] == '#') {                            // a row by its index (the T106 page knows no ids)
            row = atoi(in.target + 1);
            const HostDecl &d = D();
            (void)d;
            if (!a->src || row < 0 || row >= g_m->rows(a->src)) {
                r->r = UR_GONE;
                snprintf(r->why, sizeof(r->why), "no row with that index");
                return;
            }
        } else if (in.target[0]) {
            const HostDecl &d = D();
            const HPage *pg = 0;
            // the row belongs to the list of the action's own view
            for (int i = 0; i < d.npages && !pg; i++) {
                if (d.pages[i].list && a->src && !strcmp(d.pages[i].list, a->src) && (a->view < 0 || d.pages[i].view == a->view)) {
                    pg = &d.pages[i];
                }
            }
            if (!pg) {
                r->r = UR_BAD;
                snprintf(r->why, sizeof(r->why), "%s takes no row", a->name);
                return;
            }
            row = find_row(*pg, in.target);
            if (row < 0) {
                r->r = UR_GONE;
                snprintf(r->why, sizeof(r->why), "no row with that id");
                return;
            }
        } else if ((a->flags & HAF_ROW) && a->src) {
            row = g_m->cursor(a->src);                        // the row the cursor is on
            if (row < 0) {
                r->r = UR_GONE;
                snprintf(r->why, sizeof(r->why), "no row to act on");
                return;
            }
        }
        run_action(*a, row, in.value, r);
    }

    void do_key(const UicIntent &in, UicReply *r)
    {
        if (!strcmp(in.key, "text") || (!in.key[0] && in.value[0])) {
            if (g_dlg.kind != DK_ENTRY && !(g_dlg.kind == DK_PAGE && g_dlg.page.input)) {
                r->r = UR_BLOCKED;
                snprintf(r->why, sizeof(r->why), "no text field is open");
                return;
            }
            int n = (int)strlen(in.value);
            if (n + g_qn > QMAX) {
                r->r = UR_BUSY;
                snprintf(r->why, sizeof(r->why), "too much text at once (%d at most)", QMAX - g_qn);
                return;
            }
            for (int i = 0; i < n; i++) {
                q_push((unsigned char)in.value[i]);
            }
            r->r = UR_TAKEN;
            return;
        }
        if (g_pend.used && !in.local) {
            r->r = UR_BLOCKED;
            snprintf(r->why, sizeof(r->why), "a question is open: answer it first");
            return;
        }
        int k = in.key[0] ? key_code(in.key) : -1;
        if (k < 0) {
            r->r = UR_BAD;
            snprintf(r->why, sizeof(r->why), "unknown key name");
            return;
        }
        if (!q_push(k, in.local)) {
            r->r = UR_BUSY;
            snprintf(r->why, sizeof(r->why), "too many keys waiting");
            if (in.local) {
                hostapi_note("Key dropped: the key queue is full", true);
            }
            return;
        }
        r->r = UR_TAKEN;
    }

    void do_open(const UicIntent &in, UicReply *r)
    {
        const char *t = in.target;
        if (!t[0]) {
            r->r = UR_TAKEN;                                  // the host's menu is always open
            return;
        }
        if (busy_reading(r)) {
            return;
        }
        if (strcmp(owner(), "menu")) {
            r->r = UR_BLOCKED;
            snprintf(r->why, sizeof(r->why), "the keys belong to %s now", owner());
            return;
        }
        const HPage *p = 0;
        if (!strncmp(t, "browse:", 7)) {
            q_act(HCA_NAV_BROWSE);
            q_cmd(CMD_GOTO, t + 7, 0, 0);
            r->r = UR_TAKEN;
            return;
        }
        p = hd_page(D(), t);
        if (!p) {
            r->r = UR_GONE;
            snprintf(r->why, sizeof(r->why), "no such screen");
            return;
        }
        if (p->nav) {
            q_act(nav_act(p->view));
        } else if (!strcmp(p->id, "settings/wifi")) {
            q_act(HCA_NAV_SETTINGS);
            q_cmd(CMD_STEP, "settings.wifi", 0, 1);
        } else if (!strcmp(p->id, "settings/cores")) {
            q_act(HCA_NAV_SETTINGS);
            q_cmd(CMD_STEP, "settings.cores", 0, 1);
        } else if (!strcmp(p->id, "settings/eth")) {
            q_act(HCA_NAV_SETTINGS);
            q_cmd(CMD_STEP, "settings.eth", 0, 1);
        } else if (!strcmp(p->id, "net")) {
            q_act(HCA_NAV_NET);                                 // T328: the data box is F8 tab 2
        } else {
            q_act(HCA_NAV_SETTINGS);
            q_act(HCA_SET_TAB1);                                // the colour test is a key of tab 1
            q_act(HCA_NET_COLORS);
        }
        r->r = UR_TAKEN;
    }

    // ---- questions ------------------------------------------------------------------------------------------------------------------
    bool question(UicQuestion *q) override
    {
        if (g_webq.used) {                                      // T360: the page's remove: the service shows it on the page and on the screen until it is answered
            snprintf(q->text, sizeof(q->text), "%s", g_webq.ask);
            q->destructive = true;
            snprintf(q->def, sizeof(q->def), "no");
            q->timeout_ms = 60000;
            return true;
        }
        if (g_pend.used) {
            snprintf(q->text, sizeof(q->text), "%s", g_pend.ask);
            q->destructive = true;
            snprintf(q->def, sizeof(q->def), "no");
            q->timeout_ms = 60000;
            return true;
        }
        if (g_waiting && g_dlg.kind == DK_PAGE && g_dlg.page.bar < 0 && g_dlg.yes_key) {
            int o = snprintf(q->text, sizeof(q->text), "%s", g_dlg.page.title);
            for (int i = 0; i < g_dlg.page.nlines && o < (int)sizeof(q->text) - 2; i++) {
                if (g_dlg.page.line[i][0]) {
                    o += snprintf(q->text + o, sizeof(q->text) - o, " %s", g_dlg.page.line[i]);
                }
            }
            if (g_dlg.page.hint[0] && o < (int)sizeof(q->text) - 2) {
                snprintf(q->text + o, sizeof(q->text) - o, " [%s]", g_dlg.page.hint);
            }
            q->destructive = g_dlg.destructive;
            key_name(g_dlg.yes_key, q->yes_key);
            key_name(g_dlg.no_key, q->no_key);
            return true;
        }
        if (g_ask_text[0]) {
            snprintf(q->text, sizeof(q->text), "%s", g_ask_text);
            q->destructive = true;
            if (g_ask_remote) {                                 // D19a: a question a remote client raised answers no after 60 s; the board's own has no time-out
                snprintf(q->def, sizeof(q->def), "no");
                q->timeout_ms = 60000;
            }
            key_name(g_ask_yes, q->yes_key);
            key_name(g_ask_no, q->no_key);
            return true;
        }
        return false;
    }

    void answer(const char *choice) override
    {
        bool yes = !strcmp(choice, "yes");
        if (g_webq.used && g_webq.kind == 1) {                  // T360 B/2: the page's delete
            g_webq.used = false;
            if (!yes) {
                hostapi_note("Cancelled. Nothing was changed.", false);
                return;
            }
            int idx[BOOT_MAX];
            const int nref = fo_boot_refs(hc_cfg(), g_webq.path, idx, BOOT_MAX);
            const char *why = "";
            const int st = webfs_delete(*hostfs_fo(), g_webq.path, &why);
            if (st) {
                hostapi_note(why[0] ? why : "Not deleted.", true);
                return;
            }
            core_touched(g_webq.path);
            hostapi_fs_touched();
            for (int k = 0; k < nref; k++) {
                hc_lazy_mark(idx[k]);
            }
            if (hc_txp_under(g_webq.path)) {
                hc_cfgov_forget();
            }
            hostapi_note("Deleted.", false);
            return;
        }
        if (g_webq.used && g_webq.kind >= 2) {                  // T360: the registry's remove and update all, F8's power and revoke
            const int k = g_webq.kind;
            g_webq.used = false;
            if (!yes) {
                hostapi_note("Cancelled. Nothing was changed.", false);
                return;
            }
            if (k == 2 || k == 3) {
                g_wjob.reg = k == 2 ? 3 : 4;
                g_wjob.add = false;
                snprintf(g_wjob.regid, sizeof(g_wjob.regid), "%s", g_webq.path);
                g_wjob.regmedium[0] = 0;
                g_wjob.pending = true;
            } else if (k == 4 || k == 5) {
                const char *why = "";
                if (!g_wm || !g_wm->power || !g_wm->power(k == 5, &why)) {
                    hostapi_note(why && why[0] ? why : "The board did not power off.", true);
                } else {
                    hostapi_note(k == 5 ? "Power off requested." : "Power cycle requested.", false);
                }
            } else if (k == 7) {                              // delete a named config: the entry (id) and the name (path) the question held
                const int ei = webapi_find(&hc_cfg(), g_webq.id);
                const char *why = "";
                const int st = ei >= 0 && g_wm && g_wm->cfg_op ? g_wm->cfg_op(HWC_DELETE, hc_cfg().e[ei].path, ei, g_webq.path, "", "", &why) : 404;
                if (!st) {
                    hc_ui_list_changed();
                }
                hostapi_note(st == 0 ? "Config deleted." : (why && why[0] ? why : "Not deleted: the list changed at the board."), st != 0);
            } else if (k == 6) {
                hostapi_note("All web access is removed.", false);
                g_revoke_pending = true;                        // after the answer is done: the service's lock is not taken inside it
            }
            return;
        }
        if (g_webq.used) {
            g_webq.used = false;
            const int i = yes ? webapi_find(&hc_cfg(), g_webq.id) : -1;
            if (i >= 0) {
                hc_entry_remove(i);
                hostapi_note("Removed from the boot menu.", false);
            } else {
                hostapi_note(yes ? "Not done: the list changed at the board." : "Cancelled. Nothing was changed.", !yes);
            }
            return;
        }
        if (g_pend.used) {
            Pend p = g_pend;
            g_pend.used = false;
            if (yes) {                                        // the screen runs it only while it is armed with this token
                char why[120];
                why[0] = 0;
                if (!g_m->confirm(p.token, why, sizeof(why))) {
                    hostapi_note(why[0] ? why : "Not done: the screen is not armed for it any more", true);
                }
            } else {
                g_m->disarm(p.token);
                hostapi_note("Cancelled. Nothing was changed.", false);
            }
            return;
        }
        if (g_waiting && g_dlg.kind == DK_PAGE) {
            q_push(yes ? g_dlg.yes_key : g_dlg.no_key);
            return;
        }
        if (g_ask_text[0]) {
            q_push(yes ? g_ask_yes : g_ask_no);
        }
    }

    // T360 A: a client asks for the token: the UI loop shows the question with the code (hostapi_grant_pending) and reports the answer (hostapi_grant_answer)
    bool grant_asks() override { return true; }
    bool grant_begin(const char *code) override
    {
        snprintf(g_grant_code, sizeof(g_grant_code), "%s", code);
        g_grant_open = true;
        return true;
    }
    void grant_end() override { g_grant_open = false; }

    bool cancel_job(const char *) override { return false; }
    void set_text(const char *text) override
    {
        if (g_dlg.kind != DK_ENTRY) {
            return;
        }
        q_push(KEY_CLEAR);                                    // the field is cleared, then typed
        for (const char *c = text; *c && g_qn < QMAX - 1; c++) {
            q_push((unsigned char)*c);
        }
    }

    void tick(uint32_t) override
    {
        if (g_pend.used && g_pend.token && !g_m->armed(g_pend.token)) {      // the screen lost the arm without a word: the question closes (gone)
            hostapi_arm_end(g_pend.token, HARM_END_GONE);
        }
        if (g_flow_on && !g_flow_cancel_sent && uic_job_cancel_requested(&g_svc, g_flow_id)) {
            g_flow_cancel_sent = true;
            q_push(KEY_ESCAPE);                              // the flows poll the key path for the abort key
        }
    }
};

HostDomain g_dom;

// ---- the platform in the service's terms ---------------------------------------------------------------------------------------------------
uint32_t p_now(void *) { return g_plat.now_ms(); }
void p_lock(void *) { g_plat.lock(); }
void p_unlock(void *) { g_plat.unlock(); }
void p_sleep(void *, int ms) { g_plat.sleep_ms(ms); }
bool p_ui(void *) { return g_plat.on_ui(); }
int p_entropy(void *, uint8_t *out, int n) { return g_plat.entropy ? g_plat.entropy(out, n) : 0; }
int p_load(void *, char *b, int c) { return g_plat.file_load(b, c); }
bool p_save(void *, const char *b, int n) { return g_plat.file_save(b, n); }
bool p_remove(void *) { return g_plat.file_remove(); }

}  // namespace

void hostapi_init(HostModel *model, const HostApiPlatform *plat)
{
    if (g_up) {
        return;
    }
    g_m = model;
    g_plat = *plat;
    UicPort port;
    memset(&port, 0, sizeof(port));
    port.now_ms = p_now;
    port.lock = p_lock;
    port.unlock = p_unlock;
    port.sleep_ms = p_sleep;
    port.on_ui_task = p_ui;
    port.entropy = p_entropy;
    if (plat->file_load && plat->file_save && plat->file_remove) {
        port.file_load = p_load;
        port.file_save = p_save;
        port.file_remove = p_remove;
    }
    uic_init(&g_svc, &port, &g_dom, g_snap, sizeof(g_snap));
    g_up = true;
}

UicService *hostapi_service() { return g_up ? &g_svc : 0; }

void hostapi_apply(const UicIntent &in, UicReply *r)
{
    memset(r, 0, sizeof(*r));
    if (!g_m) {
        r->r = UR_BLOCKED;
        snprintf(r->why, sizeof(r->why), "the service is not up");
        return;
    }
    g_dom.intent(in, r);
}

void hostapi_bind_model(HostModel *model)
{
    if (!g_m) {
        g_m = model;
    }
}

// T360 B/2: the copy or move the page asked for runs here, after the intent was answered: a job of the service with its progress, cancelable; the result is its end note.
void hostapi_set_job_tick(bool (*tick)(const char *text)) { g_job_tick = tick; }
// One call per chunk: the number for the page, a line for the board's own screen, and a pass of the service in between (hostapi_pump) so a cancel from either side lands.
static void job_slice(const char *what, uint64_t done, uint64_t total, bool move)
{
    const int pct = total ? (int)(done * 100 / total) : 0;
    hostapi_flow_progress(pct, 100, what);
    char t[96];
    snprintf(t, sizeof(t), "%s: %d %%  (ESC cancels)", move ? "Moving" : "Copying", pct);
    if (g_job_tick && g_job_tick(t)) {
        hostapi_pump();
    }
}

static int web_job_cb(void *, int, uint64_t done, uint64_t total)
{
    job_slice(g_wjob.move ? "Moving" : "Copying", done, total, g_wjob.move);
    return uic_job_cancel_requested(&g_svc, g_flow_id) ? 1 : 0;
}

static uint32_t g_add_last;                                    // the total of the part being hashed: another total means the next part (application, icon, bitstream ...) began
static int g_add_part;
static void web_add_slice(uint32_t done, uint32_t total, void *)
{
    if (total != g_add_last) {
        g_add_last = total;
        g_add_part++;
    }
    const int pct = total ? (int)((uint64_t)done * 100 / total) : 0;
    char step[64];
    snprintf(step, sizeof(step), "Checking the package (SHA-256), part %d", g_add_part);
    hostapi_flow_progress(pct, 100, step);
    char t[96];
    snprintf(t, sizeof(t), "Checking the package, part %d: %d %%", g_add_part, pct);
    if (g_job_tick && g_job_tick(t)) {
        hostapi_pump();
    }
}

static void web_add_run(const char *path)
{
    g_add_part = 0;
    const char *nm = strrchr(path, '/');
    char title[120];
    snprintf(title, sizeof(title), "Adding %s", nm ? nm + 1 : path);
    if (!hostapi_flow_begin("add", title, false)) {
        hostapi_note("Not started: another job is running.", true);
        return;
    }
    char msg[160];
    msg[0] = 0;
    g_add_last = 0;
    if (g_wm && g_wm->add_progress) {
        g_wm->add_progress(web_add_slice, 0);                  // the SHA-256 of a large core takes seconds: it runs in chunks, and between them the job, the screen and a cancel go on
    }
    const bool ok = hc_ui_web_add(path, msg, sizeof(msg));
    if (g_wm && g_wm->add_progress) {
        g_wm->add_progress(0, 0);
    }
    hostapi_flow_end(ok, ok ? "Added to the boot menu." : (msg[0] ? msg : "Not added."));
    hostapi_note(ok ? "Added to the boot menu." : (msg[0] ? msg : "Not added."), !ok);
}

static void web_reg_run(const WebJob &j);
static void web_job_run()
{
    WebJob j = g_wjob;
    g_wjob.pending = false;
    g_wjob.add = false;
    g_wjob.reg = 0;
    if (j.reg) {
        web_reg_run(j);
        return;
    }
    if (j.add) {
        web_add_run(j.addpath);
        return;
    }
    char title[120];
    const char *nm = strrchr(j.plan.src, '/');
    snprintf(title, sizeof(title), "%s %s", j.move ? "Moving" : "Copying", nm ? nm + 1 : j.plan.src);
    if (!hostapi_flow_begin(j.move ? "move" : "copy", title, true)) {
        hostapi_note("Not started: another job is running.", true);
        return;
    }
    uint32_t blen = 32768;
    uint8_t *buf = (uint8_t *)malloc(blen);
    if (!buf) {
        blen = 8192;
        buf = (uint8_t *)malloc(blen);
    }
    const char *why = "";
    int st = buf ? webfs_run(*hostfs_fo(), j.move, j.plan, j.replace, buf, blen, web_job_cb, 0, &why) : 500;
    free(buf);
    if (!buf) {
        why = "No memory.";
    }
    core_touched(j.plan.src);
    core_touched(j.plan.dst);
    hostapi_fs_touched();
    if (j.move && st == 0) {
        int idx[BOOT_MAX];
        const int nref = fo_boot_refs(hc_cfg(), j.plan.src, idx, BOOT_MAX);
        for (int k = 0; k < nref; k++) {
            hc_lazy_mark(idx[k]);
        }
    }
    char t[160];
    snprintf(t, sizeof(t), "%s", st == 0 ? (j.move ? "Moved." : "Copied.") : st == 423 ? "Cancelled. Nothing was changed." : why);
    hostapi_flow_end(st == 0, t);
    hostapi_note(t, st != 0 && st != 423);
}


// ---- T360: the page's reads of the models (hostdomain.h HostWebModel) ---------------------------------------------------------------------------------------------
void hostapi_set_web_model(const HostWebModel *m) { g_wm = m; }

static int web_err(char *out, int cap, int *status, int code, const char *why)
{
    *status = code;
    int p = 0;
    return json_put(out, cap, &p, "{\"error\":%d,\"why\":", code) && json_put_string(out, cap, &p, why) && json_put(out, cap, &p, "}") ? p : -1;
}

// The settings of the host as its own declaration lists them (hostdecl.h ITEMS) with the model's field values: the page groups them by page id and lists them in declared order.
static int web_settings_json(char *out, int cap, int *status)
{
    const HostDecl &d = D();
    int p = 0;
    bool ok = json_put(out, cap, &p, "{\"tabs\":[");
    for (int t = 0; ok && t < 5; t++) {                                // the board's five tabs of F8, as it titles them
        ok = json_put(out, cap, &p, "%s", t ? "," : "") && json_put_string(out, cap, &p, g_wm && g_wm->tab_title ? g_wm->tab_title(t) : "");
    }
    ok = ok && json_put(out, cap, &p, "],\"items\":[");
    bool first = true;
    for (int i = 0; ok && i < d.nitems; i++) {
        const HItem &it = d.items[i];
        char id[UIC_ID_MAX + 1];
        hd_item_id(it, id, sizeof(id));
        HField f;
        memset(&f, 0, sizeof(f));
        g_m->field(it.field, &f);
        ok = json_put(out, cap, &p, "%s{\"id\":", first ? "" : ",") && json_put_string(out, cap, &p, id) && json_put(out, cap, &p, ",\"page\":") && json_put_string(out, cap, &p, it.page) &&
             json_put(out, cap, &p, ",\"kind\":%d,\"title\":", it.kind) && json_put_string(out, cap, &p, it.title) && json_put(out, cap, &p, ",\"value\":") && json_put_string(out, cap, &p, f.value) &&
             json_put(out, cap, &p, ",\"help\":") && json_put_string(out, cap, &p, f.help) &&
             json_put(out, cap, &p, ",\"enabled\":%s,\"visible\":%s,\"on\":%s,\"action\":%s", f.enabled ? "true" : "false", f.visible ? "true" : "false", f.on ? "true" : "false", it.activate ? "true" : "false");
        int tab = -1;
        if (ok && g_wm && g_wm->set_tab && !g_wm->set_tab(it.field, &tab)) {
            tab = -1;
        }
        ok = ok && json_put(out, cap, &p, ",\"tab\":%d", tab);
        for (int k = 0; ok && it.activate && k < d.nactions; k++) {         // a choice that the board steps to the left as well names that action
            const HAction &a = d.actions[k];
            if (a.kind == HA_FIELD && a.field && !strcmp(a.field, it.field) && a.dir < 0) {
                ok = json_put(out, cap, &p, ",\"prev\":") && json_put_string(out, cap, &p, a.name);
            }
        }
        ok = ok && json_put(out, cap, &p, "}");
        first = false;
    }
    ok = ok && json_put(out, cap, &p, "]}");
    *status = 200;
    return ok ? p : -1;
}

static int web_read_now(int kind, const char *q, char *out, int cap, int *status)
{
    *status = 200;
    if (kind == HWR_SETTINGS) {
        return web_settings_json(out, cap, status);
    }
    if (!g_wm) {
        return web_err(out, cap, status, 503, "This host does not offer that.");
    }
    if (kind == HWR_CONFIGS || kind == HWR_CSET) {                // the core's path, and for the settings "\n<config>\n<row to start at>"
        if (!g_wm || !g_wm->cfg_read) {
            return web_err(out, cap, status, 503, "This host does not offer that.");
        }
        char cp[220], arg[48];
        arg[0] = 0;
        int from = 0;
        snprintf(cp, sizeof(cp), "%s", q);
        char *nl = strchr(cp, '\n');
        if (nl) {
            *nl++ = 0;
            char *nl2 = strchr(nl, '\n');
            if (nl2) {
                *nl2++ = 0;
                from = atoi(nl2);
            }
            snprintf(arg, sizeof(arg), "%s", nl);
        }
        return g_wm->cfg_read(kind == HWR_CONFIGS ? 1 : 2, cp, arg, from, out, cap, status);
    }
    if (kind == HWR_ROMS) {
        return g_wm->roms_json ? g_wm->roms_json(q, out, cap, status) : web_err(out, cap, status, 503, "This host does not offer that.");
    }
    if (kind != HWR_REGISTRY || !g_wm->reg_open) {
        return web_err(out, cap, status, 404, "No such read.");
    }
    if (g_wm->view_busy && g_wm->view_busy()) {
        return web_err(out, cap, status, 409, "The board shows the Download page: use it there, or leave it, then this page can list the registries.");
    }
    char rd[8];
    const bool read = webapi_qfield(q, "read", rd, sizeof(rd)) && !strcmp(rd, "1");
    if (read || !g_wm->reg_is_open()) {
        g_wm->reg_open(read);
    }
    g_reg_last = g_plat.now_ms ? g_plat.now_ms() : 0;
    return g_wm->reg_json(out, cap);
}

struct WebCall {
    volatile int state;                    // 0 idle, 1 queued, 2 running, 3 done
    bool used;                             // a network task owns the slot
    int kind, n, status;
    char q[300];
    char *out;
    int cap;
};
static WebCall g_wc;

static void web_call_service()
{
    if (g_wc.state != 1) {
        return;
    }
    g_plat.lock();
    const bool take = g_wc.state == 1;
    if (take) {
        g_wc.state = 2;
    }
    g_plat.unlock();
    if (!take) {
        return;
    }
    g_wc.n = web_read_now(g_wc.kind, g_wc.q, g_wc.out, g_wc.cap, &g_wc.status);
    g_plat.lock();
    g_wc.state = 3;
    g_plat.unlock();
}

bool hostapi_web_read(int kind, const char *query, char *out, int cap, int *status, int *n)
{
    if (!g_up) {
        *status = 503;
        return false;
    }
    if (g_plat.on_ui && g_plat.on_ui()) {
        *n = web_read_now(kind, query ? query : "", out, cap, status);
        return true;
    }
    g_plat.lock();
    if (g_wc.used) {
        g_plat.unlock();
        *status = 503;
        return false;
    }
    g_wc.used = true;
    g_wc.kind = kind;
    snprintf(g_wc.q, sizeof(g_wc.q), "%s", query ? query : "");
    g_wc.out = out;
    g_wc.cap = cap;
    g_wc.state = 1;
    g_plat.unlock();
    const uint32_t t0 = g_plat.now_ms();
    for (;;) {
        g_plat.sleep_ms(5);
        g_plat.lock();
        const int st = g_wc.state;
        if (st == 3) {
            *n = g_wc.n;
            *status = g_wc.status;
            g_wc.state = 0;
            g_wc.used = false;
            g_plat.unlock();
            return true;
        }
        if (st == 1 && g_plat.now_ms() - t0 > 6000) {          // the UI task has not started it (a long job): the call is withdrawn
            g_wc.state = 0;
            g_wc.used = false;
            g_plat.unlock();
            *status = 503;
            return false;
        }
        g_plat.unlock();
    }
}

// The registry's progress for the page's job: the bytes as the job's number, a line on the board's screen, a pass of the service; a cancel from either side ends the download.
static bool web_reg_prog(uint32_t done, uint32_t total, const char *title)
{
    hostapi_flow_progress(total ? (int)((uint64_t)done * 100 / total) : 0, 100, title);
    char t[96];
    snprintf(t, sizeof(t), "%s: %d %%  (ESC cancels)", title, total ? (int)((uint64_t)done * 100 / total) : 0);
    if (g_job_tick && g_job_tick(t)) {
        hostapi_pump();
    }
    return uic_job_cancel_requested(&g_svc, g_flow_id);
}

static void web_reg_run(const WebJob &j)
{
    if (j.reg == 5) {                                    // the host update of an uploaded .txu: its own flow runs on this task and asks at the board
        if (g_wm && g_wm->update_run) {
            g_wm->update_run(j.addpath);
        }
        return;
    }
    if (!g_wm || !g_wm->reg_act) {
        return;
    }
    char title[120], msg[200];
    const char *nm = j.reg == 4 ? "all cores" : g_wm->reg_name(j.regid);
    snprintf(title, sizeof(title), "%s %s", j.reg == 3 ? "Removing" : j.reg == 4 ? "Updating" : j.reg == 2 ? "Downloading" : "Installing", nm);
    if (!hostapi_flow_begin("registry", title, j.reg != 3)) {
        hostapi_note("Not started: another job is running.", true);
        return;
    }
    g_wm->reg_progress(web_reg_prog);
    const int r = g_wm->reg_act(j.regid, j.reg, j.regmedium, msg, sizeof(msg));
    g_wm->reg_progress(0);
    hostapi_fs_touched();
    hostapi_flow_end(r == 0, msg[0] ? msg : (r == 0 ? "Done." : "Not done."));
    hostapi_note(msg[0] ? msg : "Done.", r != 0);
}

static void web_call_idle()
{
    if (g_wm && g_wm->reg_is_open && g_wm->reg_is_open() && g_plat.now_ms && g_plat.now_ms() - g_reg_last > 180000 && !g_wjob.pending && !g_flow_on) {
        g_wm->reg_close();                                    // the page left F5 or F1 without a word: the client goes back to the heap
    }
}

bool hostapi_pass(bool changed)
{
    if (!g_up) {
        return false;
    }
    web_call_service();
    web_call_idle();
    if (g_revoke_pending) {
        g_revoke_pending = false;
        hostapi_revoke_web_access();
    }
    if (g_wjob.pending && !g_flow_on && !g_in_pump) {
        web_job_run();
    }
    g_waiting = false;
    if (g_arm_text_set && g_qn == 0 && g_dlg.kind != DK_ENTRY && !g_flow_on) {
        g_arm_text_set = false;                               // the action's keys are spent and no entry opened: the text is not kept for the next one
    }
    if (changed) {
        uic_note(&g_svc);
    }
    return uic_service(&g_svc) > 0;
}

void hostapi_pump()
{
    if (!g_up || g_in_pump) {
        return;
    }
    g_in_pump = true;
    web_call_service();
    uic_service(&g_svc);
    g_in_pump = false;
}

void hostapi_waiting()
{
    if (!g_up) {
        return;
    }
    g_waiting = true;
    hostapi_pump();
}

void hostapi_local_key(int k)
{
    if (!g_up) {
        q_push(k);
        return;
    }
    if (k == KEY_ESCAPE && g_flow_on && !g_flow_cancel_sent && uic_job_cancel_local(&g_svc, g_flow_id)) {
        g_flow_cancel_sent = true;                            // the abort key of a cancelable flow, pressed at the board: the flow ends as cancelled, like after the cancel intent
    }
    UicIntent in;
    memset(&in, 0, sizeof(in));
    in.kind = UD_KEY;
    in.local = true;
    snprintf(in.key, sizeof(in.key), "#%d", k);
    UicReply r;
    uic_local(&g_svc, in, &r);
}

int hostapi_pop_key()
{
    while (g_qn > 0) {
        int v = g_q[g_qh];
        const int vc = v & ~QLOCAL;
        if (vc >= CMD_BASE && vc < CMD_BASE + CMD_N && g_m && g_m->dl_reading()) {
            break;                                           // T239.4.2 D10: the commands of the service wait until F5's read has ended (the keys behind them too: the order stays)
        }
        g_qh = (g_qh + 1) % QMAX;
        g_qn--;
        const bool local = (v & QLOCAL) != 0;
        v &= ~QLOCAL;
        if (v >= CMD_BASE && v < CMD_BASE + CMD_N) {
            int i = v - CMD_BASE;
            Cmd c = g_cmd[i];
            g_cmd_busy[i] = false;
            run_cmd(c);
            continue;
        }
        g_key_local = local || !g_up;
        return v;
    }
    g_key_local = true;
    return -1;
}

bool hostapi_key_local() { return g_key_local; }

void hostapi_arm_end(uint32_t token, int how)
{
    if (!g_up || !g_pend.used || !token || g_pend.token != token) {
        return;
    }
    g_pend.used = false;
    uic_close(&g_svc, "screen", how == HARM_END_YES ? "yes" : how == HARM_END_NO ? "no" : "");
    if (how == HARM_END_GONE) {
        hostapi_note("Cancelled. Nothing was changed.", false);
    }
}

bool hostapi_push_key(int k) { return q_push(k); }

void hostapi_rest_text(bool net, char *out, int n)
{
    if (!g_up) {
        snprintf(out, n, "off");
    } else if (!net) {
        snprintf(out, n, "waiting for the network");
    } else if (!g_svc.port.file_save) {
        snprintf(out, n, "on, port %d, no token", WEB_PORT);
    } else {
        uic_hold(&g_svc);
        bool have = g_svc.tok_have;
        uic_release(&g_svc);
        snprintf(out, n, "on, port %d, %s", WEB_PORT, have ? "token required" : "token required, none granted yet");
    }
}

int hostapi_render(char *out, int cap) { return g_up ? uic_render(&g_svc, out, cap) : -1; }

void hostapi_page(const HostPageInfo &p, int yes_key, int no_key, bool destructive)
{
    bool same = g_dlg.kind == DK_PAGE && g_dlg.yes_key == yes_key && g_dlg.no_key == no_key && !memcmp(&g_dlg.page, &p, sizeof(p));
    g_dlg.kind = DK_PAGE;
    g_dlg.page = p;
    g_dlg.yes_key = yes_key;
    g_dlg.no_key = no_key;
    g_dlg.destructive = destructive;
    if (g_flow_on && p.bar >= 0) {
        uic_job_step(&g_svc, g_flow_id, p.bar, 100, p.line[0]);
    }
    if (g_up && !same) {
        uic_note(&g_svc);
    }
}

void hostapi_page_end()
{
    if (g_dlg.kind == DK_PAGE) {
        g_dlg.kind = DK_NONE;
        if (g_up) uic_note(&g_svc);
    }
}

void hostapi_entry(const char *title, const char *sub, const char *typed, const char *hint)
{
    bool fresh = g_dlg.kind != DK_ENTRY;
    g_dlg.kind = DK_ENTRY;
    snprintf(g_dlg.entry_title, sizeof(g_dlg.entry_title), "%s", title ? title : "");
    snprintf(g_dlg.entry_sub, sizeof(g_dlg.entry_sub), "%s", sub ? sub : "");
    snprintf(g_dlg.entry_typed, sizeof(g_dlg.entry_typed), "%s", typed ? typed : "");
    snprintf(g_dlg.entry_hint, sizeof(g_dlg.entry_hint), "%s", hint ? hint : "");
    if (fresh && g_arm_text_set) {                           // an action brought its text along: it is typed and sent
        g_arm_text_set = false;
        q_push(KEY_CLEAR);
        for (const char *c = g_arm_text; *c && g_qn < QMAX - 2; c++) {
            q_push((unsigned char)*c);
        }
        q_push(KEY_RETURN);
    }
    if (g_up) uic_note(&g_svc);
}

void hostapi_entry_end()
{
    if (g_dlg.kind == DK_ENTRY) {
        g_dlg.kind = DK_NONE;
        if (g_up) uic_note(&g_svc);
    }
}

void hostapi_pick(const char *title, const char *const *labels, int n, int sel, const char *hint)
{
    g_dlg.kind = DK_PICK;
    snprintf(g_dlg.pick_title, sizeof(g_dlg.pick_title), "%s", title ? title : "");
    snprintf(g_dlg.pick_hint, sizeof(g_dlg.pick_hint), "%s", hint ? hint : "");
    g_dlg.pick_n = n < PICK_MAX ? n : PICK_MAX;
    for (int i = 0; i < g_dlg.pick_n; i++) {
        snprintf(g_dlg.pick_label[i], sizeof(g_dlg.pick_label[i]), "%s", labels[i]);
    }
    g_dlg.pick_sel = sel;
    if (g_up) uic_note(&g_svc);
}

void hostapi_pick_end()
{
    if (g_dlg.kind == DK_PICK) {
        g_dlg.kind = DK_NONE;
        if (g_up) uic_note(&g_svc);
    }
}

void hostapi_set_version(const char *v) { snprintf(g_version, sizeof(g_version), "%s", v ? v : ""); }

bool hostapi_grant_pending(char code[5])
{
    if (!g_up || !g_grant_open) {
        return false;
    }
    snprintf(code, 5, "%s", g_grant_code);
    return true;
}

void hostapi_grant_answer(bool yes)
{
    g_grant_open = false;
    if (g_up) {
        uic_grant_result(&g_svc, yes);
        uic_note(&g_svc);
    }
}

// T360 B/2 (S3): a question the page raised (remove an entry, delete a file) shows on the board's screen too; an answer at either place closes it at the other.
bool hostapi_webq_pending(char *text, int cap)
{
    if (!g_up || !g_webq.used || g_webq.shown) {
        return false;
    }
    g_webq.shown = true;
    snprintf(text, (size_t)cap, "%s", g_webq.ask);
    return true;
}

static volatile uint32_t g_fs_gen;
void hostapi_fs_touched() { g_fs_gen = g_fs_gen + 1; }
bool hostapi_fs_changed()
{
    static uint32_t seen;
    const uint32_t g = g_fs_gen;
    const bool c = g != seen;
    seen = g;
    return c;
}

bool hostapi_webq_open() { return g_up && g_webq.used; }

void hostapi_webq_answer(bool yes)
{
    if (!g_up || !g_webq.used) {
        return;
    }
    UicIntent in;
    memset(&in, 0, sizeof(in));
    in.kind = UD_ANSWER;
    in.local = true;
    uic_hold(&g_svc);
    snprintf(in.q, sizeof(in.q), "%s", g_svc.q_id);
    uic_release(&g_svc);
    snprintf(in.choice, sizeof(in.choice), "%s", yes ? "yes" : "no");
    UicReply r;
    uic_local(&g_svc, in, &r);
}

bool hostapi_revoke_web_access()
{
    return g_up && uic_revoke(&g_svc);
}

void hostapi_ask(const char *text, int yes_key, int no_key, bool remote)
{
    snprintf(g_ask_text, sizeof(g_ask_text), "%s", text ? text : "");
    g_ask_yes = yes_key;
    g_ask_no = no_key;
    g_ask_remote = remote && text && text[0];
    if (g_up) uic_note(&g_svc);
}

bool hostapi_flow_begin(const char *kind, const char *title, bool cancelable)
{
    if (!g_up || g_flow_on) {
        return false;
    }
    if (!uic_job_begin(&g_svc, kind, title, cancelable, g_flow_id)) {
        return false;
    }
    g_flow_on = true;
    uic_quiet(&g_svc, true);                                  // no token file read in the middle of a flash write
    g_flow_cancel_sent = false;
    g_flow_bad = false;
    g_flow_last_note[0] = 0;
    return true;
}

void hostapi_flow_progress(int done, int total, const char *step)
{
    if (!g_flow_on) {
        return;
    }
    uic_job_step(&g_svc, g_flow_id, done, total, step);
    hostapi_pump();
}

void hostapi_flow_end(bool ok, const char *text)
{
    if (!g_flow_on) {
        return;
    }
    g_flow_on = false;
    uic_quiet(&g_svc, false);
    bool good = ok && !g_flow_bad && !g_flow_cancel_sent;     // a flow that was asked to cancel ends as cancelled (the service sets that phase for a not-ok end after a cancel)
    uic_job_end(&g_svc, g_flow_id, good, text && text[0] ? text : g_flow_last_note);
    g_dlg.kind = g_dlg.kind == DK_PAGE ? DK_NONE : g_dlg.kind;
    uic_note(&g_svc);
}

bool hostapi_flow_running() { return g_flow_on; }

void hostapi_note(const char *text, bool bad)
{
    if (!g_up || !text || !text[0]) {
        return;
    }
    snprintf(g_flow_last_note, sizeof(g_flow_last_note), "%s", text);
    if (g_flow_on && bad) {
        g_flow_bad = true;
    }
    uic_toast(&g_svc, text);
}

void hostapi_history(const char *text)
{
    if (g_up) {
        uic_history_add(&g_svc, text);
    }
}
