// The setup wizard as the core holds it (host_core_wiz.h, T294).
#include "host_core_wiz.h"
#include "host_core.h"
#include "host_core_flow.h"
#include "hostvideo.h"
#include "corefolder.h"
#include "listwin.h"
#include "hostshare.h"
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#include <strings.h>

namespace {

HcWizEnv g_env;
bool g_open;
uint32_t g_rev = 1;
int g_show[WZ_STEPS], g_nshow, g_pos;          // the steps this machine shows (the picture step only for a screen without 50 Hz) and the one in view
char g_note[160];
uint8_t g_note_tone;
int g_ncores, g_cores_found;
int g_npic;
bool g_pic_read;
int g_pic_sel;                                 // 0 yes, 1 no
int g_nfold;
bool g_roms_read, g_roms_stopped;
int g_rom_sel, g_rom_first, g_rom_rows = 8;

// the picture step: the cores whose record has the setting, their store and the value in force for them
struct PicCore {
    uint8_t core;                              // index into the cores
    bool own;                                  // the value is the core's own (its .cfg): the host's setting does not reach it (D7)
    char name[48];                             // the manifest's name, "" when the .cor does not say (the row then shows the file)
    char store[48];
    char now[24];
};

// Everything big the wizard holds, one block of the heap while it is open (RAM, coordinator brief 2026-12-12).
struct WizMem {
    WzFlow flow;
    WzCore cores[WZ_CORES];                    // every medium's cores (wz_cores), read at the open
    PicCore pic[WZ_CORES];
    bool fold_missing[WZ_CORES];               // the folder step: the cores without their folders
    CmRomList roms;                            // the ROM step
};
WizMem *g_m;

void changed(void) { g_rev++; }

void log_line(const char *s)
{
    if (g_env.log) {
        g_env.log(s);
    }
}

const WzStep &step(void) { return g_m->flow.step[g_show[g_pos]]; }

// The progress of a scan step through the environment (the screen draws the note); true: ESC.
struct ProgressCm : CmFs {
    CmFs &in;
    explicit ProgressCm(CmFs &i) : in(i) { }
    int list(const char *dir, CmEntry *out, int max) { return in.list(dir, out, max); }
    bool core_name(const char *p, char *name, int n) { return in.core_name(p, name, n); }
    bool core_roms(const char *p, CmRows *out) { return in.core_roms(p, out); }
    bool core_setting(const char *p, const char *k, const char *v, char *s, int sc, char *d, int dc) { return in.core_setting(p, k, v, s, sc, d, dc); }
    bool progress(const char *what, int done, int total, const char *file) { return g_env.progress && g_env.progress(g_env.ctx, what, done, total, file); }
};

bool screen_without_50hz(void)
{
    const HvState *hs = hv_state();
    return hs && hs->have_edid && !(hs->mask & 0x0007);       // rows 0-2: 576p, 720p and 1080p at 50 Hz (edid.h: row = family * 6 + hdmi)
}

// The host's value of the step's setting as the cores' label (D7, hostshare.h); false when the host shares no such setting or holds no value of it.
bool host_value(const WzStep &st, char *out, int cap)
{
    const HostShare *h = hostshare_find(st.setting);
    char lab[48];
    const char *c = h && g_env.host_get && g_env.host_get(h->section, h->item, lab, sizeof(lab)) ? hostshare_core(h, lab) : 0;
    if (c) {
        snprintf(out, cap, "%s", c);
    }
    return c != 0;
}

void read_picture(void)
{
    const WzStep &s = step();
    g_npic = 0;
    g_pic_read = true;
    char hv[24] = "";
    const bool have_host = host_value(s, hv, sizeof(hv));
    for (int i = 0; i < g_ncores; i++) {
        char path[CM_PATH], def[24], st2[48], d2[24];
        wz_core_path(g_m->cores[i], path, sizeof(path));
        if (g_env.progress && g_env.progress(g_env.ctx, "Reading cores", i + 1, g_ncores, g_m->cores[i].file)) {
            snprintf(g_note, sizeof(g_note), "Stopped with ESC: the list of cores is not complete.");
            g_note_tone = HCT_WARN;
            break;
        }
        PicCore &p = g_m->pic[g_npic];
        if (!g_env.cm->core_setting(path, s.setting, s.value, p.store, sizeof(p.store), def, sizeof(def))) {
            continue;
        }
        p.core = (uint8_t)i;
        if (!g_env.cm->core_name(path, p.name, sizeof(p.name))) {
            p.name[0] = 0;
        }
        p.own = wz_cfg_read(*g_env.fo, path, p.store, s.setting, p.now, sizeof(p.now));
        if (!p.own) {
            // the core application's order (settings.cc): its .cfg, else the host's value when the core has it among its values (D7), else the record's default
            bool host = have_host && g_env.cm->core_setting(path, s.setting, hv, st2, sizeof(st2), d2, sizeof(d2));
            snprintf(p.now, sizeof(p.now), "%s", host ? hv : def);
        }
        g_npic++;
    }
    g_pic_sel = 0;
}

void read_folders(void)
{
    g_nfold = 0;
    for (int i = 0; i < g_ncores; i++) {
        char path[CM_PATH];
        wz_core_path(g_m->cores[i], path, sizeof(path));
        g_m->fold_missing[i] = wz_folder_missing(*g_env.fo, path);
        g_nfold += g_m->fold_missing[i];
    }
}

void read_roms(void)
{
    ProgressCm pc(*g_env.cm);
    g_roms_stopped = !cm_rom_list(pc, &g_m->roms);
    g_roms_read = true;
    g_rom_sel = g_rom_first = 0;
    if (g_roms_stopped) {                       // review nit: a list cut by ESC says so
        snprintf(g_note, sizeof(g_note), "Stopped with ESC: %d of %d cores are listed.", g_m->roms.n, g_m->roms.found);
        g_note_tone = HCT_WARN;
    }
}

// A core's label in a list: its name, else its file without ".cor"
void core_label(const char *name, const char *file, char *out, int cap)
{
    if (name[0]) {
        snprintf(out, cap, "%s", name);
        return;
    }
    snprintf(out, cap, "%s", file);
    size_t l = strlen(out);
    if (l > 4 && !strcasecmp(out + l - 4, ".cor")) {
        out[l - 4] = 0;
    }
}

// The data of the step in view, when it is entered.
void enter(void)
{
    switch (step().type) {
    case WZT_PICTURE:
        if (!g_pic_read) {
            read_picture();
        }
        break;
    case WZT_FOLDERS:
        read_folders();
        break;
    case WZT_ROMS:
        if (!g_roms_read) {
            read_roms();
        }
        break;
    }
    changed();
}

// RETURN on the picture step (D7): the host's setting, which every core without its own value takes as its default (the core application's host layer,
// settings.h HostCfgLayer). A core with its own saved value keeps it; the boot menu's safe start runs it with the host's (D8).
void apply_picture(void)
{
    const WzStep &s = step();
    if (!g_npic) {
        return;
    }
    if (g_pic_sel != 0) {
        snprintf(g_note, sizeof(g_note), "Nothing changed: the cores keep their %s.", s.setting);
        g_note_tone = HCT_MUTED;
        return;
    }
    const HostShare *h = hostshare_find(s.setting);
    const char *lab = hostshare_host(h, s.value);
    if (!lab || !g_env.host_set || !g_env.host_set(h->section, h->item, lab)) {
        snprintf(g_note, sizeof(g_note), "Not written: this host keeps no %s %s for the cores.", s.setting, s.value);
        g_note_tone = HCT_BAD;
        return;
    }
    int take = 0, keep = 0;
    for (int i = 0; i < g_npic; i++) {
        PicCore &p = g_m->pic[i];
        if (!p.own) {
            take++;
            snprintf(p.now, sizeof(p.now), "%s", s.value);
        } else if (strcasecmp(p.now, s.value)) {
            keep++;
        }
    }
    char l[160];
    snprintf(l, sizeof(l), "[host] setup: host.cfg [%s] %s = %s (%s %s for %d cores, %d keep their own)", h->section, h->item, lab, s.setting, s.value, take, keep);
    log_line(l);
    if (keep) {
        snprintf(g_note, sizeof(g_note), "%s %s set: %d core%s take%s it, %d keep%s its own (F1, RIGHT: safe start).", s.setting, s.value, take, take == 1 ? "" : "s",
                 take == 1 ? "s" : "", keep, keep == 1 ? "s" : "");
    } else {
        snprintf(g_note, sizeof(g_note), "%s %s set: %d core%s take%s it at the next start.", s.setting, s.value, take, take == 1 ? "" : "s", take == 1 ? "s" : "");
    }
    g_note_tone = HCT_OK;
}

// RETURN on the folder step: the missing folders are made.
void apply_folders(void)
{
    if (!g_nfold) {
        return;
    }
    int made = 0, bad = 0;
    char failed[CM_PATH + 64] = "", first_bad[CM_PATH + 64] = "";
    for (int i = 0; i < g_ncores; i++) {
        if (!g_m->fold_missing[i]) {
            continue;
        }
        char path[CM_PATH];
        wz_core_path(g_m->cores[i], path, sizeof(path));
        if (wz_folder_make(*g_env.fo, path, failed, sizeof(failed))) {
            made++;
            char l[200];
            snprintf(l, sizeof(l), "[host] setup: the folders of %s are there", path);
            log_line(l);
        } else if (!bad++) {
            snprintf(first_bad, sizeof(first_bad), "%s", failed);
        }
    }
    g_roms_read = false;                       // the ROM step reads the folders again
    if (bad) {
        snprintf(g_note, sizeof(g_note), "Folders made for %d of %d cores; cannot make %s.", made, made + bad, first_bad);
        g_note_tone = HCT_BAD;
    } else {
        snprintf(g_note, sizeof(g_note), "Folders made for %d core%s.", made, made == 1 ? "" : "s");
        g_note_tone = HCT_OK;
    }
}

void go(int pos)
{
    g_pos = pos;
    enter();
}

}  // namespace

void hc_wiz_env(const HcWizEnv *e) { g_env = *e; }
bool hc_wiz_is_open(void) { return g_open; }
uint32_t hc_wiz_rev(void) { return g_rev; }

void hc_wiz_open(void)
{
    g_note[0] = 0;
    g_note_tone = HCT_NONE;
    if (!g_m) {
        g_m = (WizMem *)malloc(sizeof(WizMem));
    }
    if (!g_m) {
        log_line("[host] setup: no memory for the wizard");
        g_open = false;
        changed();
        return;
    }
    memset(g_m, 0, sizeof(*g_m));
    char why[120];
    int fr = wz_flow_read(g_env.flow_load, &g_m->flow, why, sizeof(why));
    if (fr == WZF_FILE) {
        log_line("[host] setup: the steps of " WZ_FLOW_PATH);
    } else {
        if (fr != WZF_NONE) {
            char l[200];
            snprintf(l, sizeof(l), "[host] wizardFlow.toml %s; the built-in steps run", why);
            log_line(l);
            snprintf(g_note, sizeof(g_note), "wizardFlow.toml: %s. The built-in steps run.", why);
            g_note_tone = HCT_WARN;
        }
        wz_flow_default(&g_m->flow);
    }
    g_ncores = g_env.cm ? wz_cores(*g_env.cm, g_m->cores, WZ_CORES, &g_cores_found) : 0;
    bool pic = screen_without_50hz();
    g_nshow = 0;
    for (int i = 0; i < g_m->flow.n; i++) {
        if (g_m->flow.step[i].type != WZT_PICTURE || pic) {
            g_show[g_nshow++] = i;
        }
    }
    g_pic_read = g_roms_read = false;
    g_npic = g_nfold = 0;
    g_open = g_nshow > 0 && g_env.cm && g_env.fo;
    if (g_open) {
        go(0);
    } else {
        free(g_m);
        g_m = 0;
    }
    changed();
}

void hc_wiz_close(void)
{
    if (g_open) {
        log_line("[host] setup: ended");
    }
    g_open = false;
    free(g_m);
    g_m = 0;
    changed();
}

void hc_wiz_key(int act)
{
    if (!g_open) {
        return;
    }
    const WzStep &s = step();
    switch (act) {
    case HCA_BACK:
        hc_wiz_close();
        return;
    case HCA_WIZ_BACK:
        if (g_pos > 0) {
            g_note[0] = 0;
            go(g_pos - 1);
        }
        return;
    case HCA_WIZ_NEXT:
        g_note[0] = 0;
        g_note_tone = HCT_NONE;
        if (s.type == WZT_PICTURE) {
            apply_picture();
        } else if (s.type == WZT_FOLDERS) {
            apply_folders();
        }
        if (g_pos + 1 >= g_nshow) {
            hc_wiz_close();
        } else {
            go(g_pos + 1);
        }
        return;
    case HCA_CURSOR_UP:
    case HCA_CURSOR_DOWN:
        if (s.type == WZT_PICTURE && g_npic) {
            g_pic_sel = act == HCA_CURSOR_UP ? 0 : 1;
        } else if (s.type == WZT_ROMS && g_m->roms.n) {
            g_rom_sel = act == HCA_CURSOR_UP ? (g_rom_sel > 0 ? g_rom_sel - 1 : 0) : (g_rom_sel + 1 < g_m->roms.n ? g_rom_sel + 1 : g_rom_sel);
            listwin_fix(g_rom_sel, g_m->roms.n, g_rom_rows, &g_rom_first);
        }
        changed();
        return;
    case HCA_LIST_PAGE_DOWN:
    case HCA_LIST_PAGE_UP:
        if (s.type == WZT_ROMS && g_m->roms.n) {
            listwin_page(&g_rom_sel, &g_rom_first, g_m->roms.n, g_rom_rows, act == HCA_LIST_PAGE_DOWN ? 1 : -1);
            changed();
        }
        return;
    }
}

void hc_wiz_view(HcWizView *v, int rows, int foot_chars)
{
    memset(v, 0, sizeof(*v));
    v->text = "";
    if (!g_open) {
        return;
    }
    rows = rows < 1 ? 1 : rows > HC_WIZ_ROWS ? HC_WIZ_ROWS : rows;
    const WzStep &s = step();
    snprintf(v->title, sizeof(v->title), "Setup %d/%d - %s", g_pos + 1, g_nshow, s.title);
    v->text = s.text;
    snprintf(v->note, sizeof(v->note), "%s", g_note);
    v->note_tone = g_note_tone;
    char k_sel[16], k_next[16], k_back[16], k_end[16], k_pd[16], k_pu[16];
    hc_key_name(HCX_WIZARD, HCA_CURSOR_UP, k_sel, sizeof(k_sel));
    char k_dn[16];
    hc_key_name(HCX_WIZARD, HCA_CURSOR_DOWN, k_dn, sizeof(k_dn));
    hc_key_name(HCX_WIZARD, HCA_WIZ_NEXT, k_next, sizeof(k_next));
    hc_key_name(HCX_WIZARD, HCA_WIZ_BACK, k_back, sizeof(k_back));
    hc_key_name(HCX_WIZARD, HCA_BACK, k_end, sizeof(k_end));
    hc_key_name(HCX_WIZARD, HCA_LIST_PAGE_DOWN, k_pd, sizeof(k_pd));
    hc_key_name(HCX_WIZARD, HCA_LIST_PAGE_UP, k_pu, sizeof(k_pu));
    const bool last = g_pos + 1 >= g_nshow;
    char sel[48] = "", page[48] = "", back[32] = "";
    switch (s.type) {
    case WZT_PICTURE: {
        int n = 0;
        if (!g_npic) {
            snprintf(v->foot1, sizeof(v->foot1), "No core here has the setting %s with %s.", s.setting, s.value);
            v->foot1_tone = HCT_MUTED;
        }
        const int room = rows - 3 > 0 ? rows - 3 : 0;               // the cores, a blank row, the two choices
        const int shown = g_npic <= room ? g_npic : (room > 1 ? room - 1 : 0);   // review nit: one row says how many more there are
        for (int i = 0; i < shown; i++) {
            HcWizRow &r = v->row[n++];
            const WzCore &c = g_m->cores[g_m->pic[i].core];
            core_label(g_m->pic[i].name, c.file, r.a, sizeof(r.a));
            snprintf(r.b, sizeof(r.b), "%s: %s%s", s.setting, g_m->pic[i].now, g_m->pic[i].own ? " (its own)" : "");
            r.tone = HCT_INK;
        }
        if (shown < g_npic) {
            HcWizRow &r = v->row[n++];
            snprintf(r.a, sizeof(r.a), "and %d more core%s with %s", g_npic - shown, g_npic - shown == 1 ? "" : "s", s.setting);
            r.tone = HCT_MUTED;
        }
        if (g_npic) {
            n++;                                                   // a blank row between the cores and the choices
            HcWizRow &y = v->row[n++];
            snprintf(y.a, sizeof(y.a), "%s", s.yes);
            y.sel = g_pic_sel == 0;
            y.tone = HCT_INK;
            HcWizRow &no = v->row[n++];
            snprintf(no.a, sizeof(no.a), "%s", s.no);
            no.sel = g_pic_sel == 1;
            no.tone = HCT_INK;
            v->cursor = true;
            snprintf(v->foot1, sizeof(v->foot1), "The host keeps it for every core; a core with its own %s keeps that (F1, RIGHT: safe start runs the host's).", s.setting);
            v->foot1_tone = HCT_MUTED;
            snprintf(sel, sizeof(sel), "%s/%s choose    ", k_sel, k_dn);
        }
        v->nrows = n;
        v->total = n;
        break;
    }
    case WZT_FOLDERS: {
        char ex[CM_PATH] = "/SD/cores/<core>.cor", stem[56] = "<core>";
        if (g_ncores) {
            wz_core_path(g_m->cores[0], ex, sizeof(ex));
            snprintf(stem, sizeof(stem), "%s", g_m->cores[0].file);
            stem[strlen(stem) - 4] = 0;
        }
        char dir[CM_PATH + 8];
        if (!corefolder_dir(ex, dir, sizeof(dir))) {
            snprintf(dir, sizeof(dir), "/SD/cores/%s", stem);
        }
        struct { const char *b; } lab[6] = { { "the core" }, { "its folder" }, { "its settings" }, { "its ROM files" }, { "its saves" }, { "its configs" } };
        for (int i = 0; i < 6 && i < rows; i++) {
            HcWizRow &r = v->row[i];
            switch (i) {
            case 0: snprintf(r.a, sizeof(r.a), "%s", ex); break;
            case 1: snprintf(r.a, sizeof(r.a), "%s/", dir); break;
            case 2: snprintf(r.a, sizeof(r.a), "    %s.cfg", stem); break;
            case 3: snprintf(r.a, sizeof(r.a), "    roms/"); break;
            case 4: snprintf(r.a, sizeof(r.a), "    saves/"); break;
            default: snprintf(r.a, sizeof(r.a), "    configs/"); break;
            }
            snprintf(r.b, sizeof(r.b), "%s", lab[i].b);
            r.tone = i < 2 ? HCT_HOST : HCT_INK;
            v->nrows = i + 1;
        }
        v->total = v->nrows;
        if (!g_ncores) {
            snprintf(v->foot1, sizeof(v->foot1), "No .cor found in cores/ of a medium.");
            v->foot1_tone = HCT_MUTED;
        } else if (!g_nfold) {
            snprintf(v->foot1, sizeof(v->foot1), "Every core (%d) has its folders.", g_ncores);
            v->foot1_tone = HCT_OK;
        } else {
            // review S4: the cores without folders while they fit the two foot lines, then how many more
            const int budget = foot_chars > 0 && foot_chars < (int)sizeof(v->foot1) ? foot_chars : (int)sizeof(v->foot1) - 1;
            int o = snprintf(v->foot1, sizeof(v->foot1), "No folders yet (%s makes them): ", k_next);
            int listed = 0;
            for (int i = 0; i < g_ncores; i++) {
                if (!g_m->fold_missing[i]) {
                    continue;
                }
                char more[32] = "";                                     // room kept for the words that end a cut list
                const int left = g_nfold - listed - 1;                  // the cores after this one
                if (left) {
                    snprintf(more, sizeof(more), " and %d more", left);
                }
                const int need = (listed ? 2 : 0) + (int)strlen(g_m->cores[i].file);
                if (listed && o + need + (int)strlen(more) > budget) {
                    snprintf(v->foot1 + o, sizeof(v->foot1) - o, " and %d more", g_nfold - listed);
                    break;
                }
                o += snprintf(v->foot1 + o, sizeof(v->foot1) - o, "%s%s", listed++ ? ", " : "", g_m->cores[i].file);
                if (o >= (int)sizeof(v->foot1) - 1) {
                    break;
                }
            }
            v->foot1_tone = HCT_WARN;
        }
        break;
    }
    case WZT_ROMS: {
        g_rom_rows = rows;
        listwin_fix(g_rom_sel, g_m->roms.n, rows, &g_rom_first);
        v->first = g_rom_first;
        v->total = g_m->roms.n;
        v->cursor = g_m->roms.n > 0;
        for (int i = 0; i < rows && g_rom_first + i < g_m->roms.n; i++) {
            const CmRomCore &c = g_m->roms.core[g_rom_first + i];
            HcWizRow &r = v->row[i];
            core_label(c.name, c.file, r.a, sizeof(r.a));                  // review nit: the core's name first, its path second
            r.sel = g_rom_first + i == g_rom_sel;
            r.tone = HCT_INK;
            if (!c.folder) {
                snprintf(r.b, sizeof(r.b), "/%s/cores/%s, no folder", c.medium, c.file);
                r.tone = HCT_MUTED;
                r.pic = c.need ? HCW_PIC_BAD : HCW_PIC_OK;
            } else {
                snprintf(r.b, sizeof(r.b), "/%s/cores/%s", c.medium, c.file);
                r.pic = c.have < c.need ? HCW_PIC_BAD : HCW_PIC_OK;
            }
            if (r.pic == HCW_PIC_BAD) {
                snprintf(r.cnt, sizeof(r.cnt), "%d", c.need - c.have);
            }
            v->nrows = i + 1;
        }
        if (g_m->roms.n) {
            const CmRomCore &c = g_m->roms.core[g_rom_sel];
            char base[56];
            snprintf(base, sizeof(base), "%s", c.file);
            base[strlen(base) - 4] = 0;
            if (c.have < c.need) {
                // review S4: every missing role with its first name; its other names while the text fits the two foot lines
                static const char head[] = "Missing: ";
                const int room = (int)sizeof(v->foot1) - (int)sizeof(head);
                const int budget = foot_chars > 0 ? foot_chars - (int)sizeof(head) + 1 : room;
                memcpy(v->foot1, head, sizeof(head));
                cm_miss_text(c.missing, v->foot1 + sizeof(head) - 1, room + 1, budget > 0 && budget < room ? budget : room);
                v->foot1_tone = HCT_BAD;
            } else {
                snprintf(v->foot1, sizeof(v->foot1), "%s", c.need ? "Every ROM it needs is there." : "This core needs no ROM file.");
                v->foot1_tone = HCT_OK;
            }
            snprintf(v->foot2, sizeof(v->foot2), "Folder: /%s/cores/%s/roms/", c.medium, base);
            snprintf(sel, sizeof(sel), "%s/%s select    ", k_sel, k_dn);
            if (g_m->roms.n > rows) {
                snprintf(page, sizeof(page), "%s/%s page    ", k_pd, k_pu);
            }
        } else {
            snprintf(v->foot1, sizeof(v->foot1), "%s", g_roms_stopped ? "The scan was stopped with ESC." : "No .cor found in cores/ of a medium.");
            v->foot1_tone = HCT_MUTED;
        }
        if (g_m->roms.found > g_m->roms.n && !g_roms_stopped) {   // stopped: the note says it, with the same counts
            snprintf(v->foot2, sizeof(v->foot2), "%d of %d cores are listed.", g_m->roms.n, g_m->roms.found);
        }
        break;
    }
    default:
        break;
    }
    if (g_pos > 0) {
        snprintf(back, sizeof(back), "%s back    ", k_back);
    }
    snprintf(v->keys, sizeof(v->keys), "%s%s%s %s    %s%s ends - F8 > Setup starts it again", sel, page, k_next, last ? "ends" : "next", back, k_end);
}
