// The setup wizard as the core holds it (host_core_wiz.h, T294).
#include "host_core_wiz.h"
#include "host_core.h"
#include "host_core_flow.h"
#include "hostvideo.h"
#include "corefolder.h"
#include "listwin.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>

namespace {

HcWizEnv g_env;
bool g_open;
uint32_t g_rev = 1;
WzFlow g_flow;
int g_show[WZ_STEPS], g_nshow, g_pos;          // the steps this machine shows (the picture step only for a screen without 50 Hz) and the one in view
char g_note[160];
uint8_t g_note_tone;

WzCore g_cores[WZ_CORES];                      // every medium's cores (wz_cores), read at the open
int g_ncores, g_cores_found;

// the picture step: the cores whose record has the setting, their store and the value their .cfg holds now
struct PicCore {
    uint8_t core;                              // index into g_cores
    char store[48];
    char now[24];
};
PicCore g_pic[WZ_CORES];
int g_npic;
bool g_pic_read;
int g_pic_sel;                                 // 0 yes, 1 no

// the folder step: the cores without their folders
bool g_fold_missing[WZ_CORES];
int g_nfold;

// the ROM step
CmRomList g_roms;
bool g_roms_read, g_roms_stopped;
int g_rom_sel, g_rom_first, g_rom_rows = 8;

void changed(void) { g_rev++; }

void log_line(const char *s)
{
    if (g_env.log) {
        g_env.log(s);
    }
}

const WzStep &step(void) { return g_flow.step[g_show[g_pos]]; }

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

void read_picture(void)
{
    const WzStep &s = step();
    g_npic = 0;
    g_pic_read = true;
    for (int i = 0; i < g_ncores; i++) {
        char path[CM_PATH], def[24];
        wz_core_path(g_cores[i], path, sizeof(path));
        if (g_env.progress && g_env.progress(g_env.ctx, "Reading cores", i + 1, g_ncores, g_cores[i].file)) {
            snprintf(g_note, sizeof(g_note), "Stopped with ESC: the list of cores is not complete.");
            g_note_tone = HCT_WARN;
            break;
        }
        PicCore &p = g_pic[g_npic];
        if (!g_env.cm->core_setting(path, s.setting, s.value, p.store, sizeof(p.store), def, sizeof(def))) {
            continue;
        }
        p.core = (uint8_t)i;
        if (!wz_cfg_read(*g_env.fo, path, p.store, s.setting, p.now, sizeof(p.now))) {
            snprintf(p.now, sizeof(p.now), "%s", def);       // nothing stored: the record's default is in force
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
        wz_core_path(g_cores[i], path, sizeof(path));
        g_fold_missing[i] = wz_folder_missing(*g_env.fo, path);
        g_nfold += g_fold_missing[i];
    }
}

void read_roms(void)
{
    ProgressCm pc(*g_env.cm);
    g_roms_stopped = !cm_rom_list(pc, &g_roms);
    g_roms_read = true;
    g_rom_sel = g_rom_first = 0;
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

// RETURN on the picture step. D7: the host's setting, which the cores take as their default; the cores' host layer is not there yet (spec §3, open), so
// nothing is written and the note says so. The per-core write of the first design is replaced by D7.
void apply_picture(void)
{
    const WzStep &s = step();
    if (!g_npic) {
        return;
    }
    if (g_pic_sel != 0) {
        snprintf(g_note, sizeof(g_note), "Nothing changed: the cores keep their %s.", s.setting);
    } else {
        snprintf(g_note, sizeof(g_note), "Not written: this host has no %s for the cores yet. Set it in a core's menu.", s.setting);
    }
    g_note_tone = HCT_MUTED;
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
        if (!g_fold_missing[i]) {
            continue;
        }
        char path[CM_PATH];
        wz_core_path(g_cores[i], path, sizeof(path));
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

int hc_wiz_page(int *total)
{
    if (total) {
        *total = g_nshow;
    }
    return g_pos + 1;
}

void hc_wiz_open(void)
{
    g_note[0] = 0;
    g_note_tone = HCT_NONE;
    static char text[WZ_FLOW_MAX + 1];
    int n = g_env.flow_load ? g_env.flow_load(text, WZ_FLOW_MAX) : -1;
    char why[120];
    if (n >= 0 && n < WZ_FLOW_MAX && wz_flow_parse(text, n, &g_flow, why, sizeof(why))) {
        log_line("[host] setup: the steps of " WZ_FLOW_PATH);
    } else {
        if (n >= 0) {
            if (n >= WZ_FLOW_MAX) {
                snprintf(why, sizeof(why), "longer than %d bytes", WZ_FLOW_MAX);
            }
            char l[200];
            snprintf(l, sizeof(l), "[host] wizardFlow.toml %s; the built-in steps run", why);
            log_line(l);
            snprintf(g_note, sizeof(g_note), "wizardFlow.toml: %s. The built-in steps run.", why);
            g_note_tone = HCT_WARN;
        }
        wz_flow_default(&g_flow);
    }
    g_ncores = g_env.cm ? wz_cores(*g_env.cm, g_cores, WZ_CORES, &g_cores_found) : 0;
    bool pic = screen_without_50hz();
    g_nshow = 0;
    for (int i = 0; i < g_flow.n; i++) {
        if (g_flow.step[i].type != WZT_PICTURE || pic) {
            g_show[g_nshow++] = i;
        }
    }
    g_pic_read = g_roms_read = false;
    g_open = g_nshow > 0 && g_env.cm && g_env.fo;
    if (g_open) {
        go(0);
    }
    changed();
}

void hc_wiz_close(void)
{
    if (g_open) {
        log_line("[host] setup: ended");
    }
    g_open = false;
    changed();
}

void hc_wiz_progress_note(const char *text)
{
    snprintf(g_note, sizeof(g_note), "%s", text);
    g_note_tone = HCT_HOST;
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
        } else if (s.type == WZT_ROMS && g_roms.n) {
            g_rom_sel = act == HCA_CURSOR_UP ? (g_rom_sel > 0 ? g_rom_sel - 1 : 0) : (g_rom_sel + 1 < g_roms.n ? g_rom_sel + 1 : g_rom_sel);
            listwin_fix(g_rom_sel, g_roms.n, g_rom_rows, &g_rom_first);
        }
        changed();
        return;
    case HCA_LIST_PAGE_DOWN:
    case HCA_LIST_PAGE_UP:
        if (s.type == WZT_ROMS && g_roms.n) {
            listwin_page(&g_rom_sel, &g_rom_first, g_roms.n, g_rom_rows, act == HCA_LIST_PAGE_DOWN ? 1 : -1);
            changed();
        }
        return;
    }
}

void hc_wiz_view(HcWizView *v, int rows)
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
        for (int i = 0; i < g_npic && n < rows - 3; i++) {
            HcWizRow &r = v->row[n++];
            const WzCore &c = g_cores[g_pic[i].core];
            snprintf(r.a, sizeof(r.a), "%s/cores/%s", c.medium, c.file);
            snprintf(r.b, sizeof(r.b), "%s: %s", s.setting, g_pic[i].now);
            r.tone = HCT_INK;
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
            snprintf(v->foot1, sizeof(v->foot1), "A config of a core (configs/) keeps its own %s.", s.setting);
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
            wz_core_path(g_cores[0], ex, sizeof(ex));
            snprintf(stem, sizeof(stem), "%s", g_cores[0].file);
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
            int o = snprintf(v->foot1, sizeof(v->foot1), "No folders yet (%s makes them): ", k_next);
            int listed = 0;
            for (int i = 0; i < g_ncores && o < (int)sizeof(v->foot1) - 1; i++) {
                if (g_fold_missing[i]) {
                    o += snprintf(v->foot1 + o, sizeof(v->foot1) - o, "%s%s", listed++ ? ", " : "", g_cores[i].file);
                }
            }
            v->foot1_tone = HCT_WARN;
        }
        break;
    }
    case WZT_ROMS: {
        g_rom_rows = rows;
        listwin_fix(g_rom_sel, g_roms.n, rows, &g_rom_first);
        v->first = g_rom_first;
        v->total = g_roms.n;
        v->cursor = g_roms.n > 0;
        for (int i = 0; i < rows && g_rom_first + i < g_roms.n; i++) {
            const CmRomCore &c = g_roms.core[g_rom_first + i];
            HcWizRow &r = v->row[i];
            snprintf(r.a, sizeof(r.a), "%s/cores/%s", c.medium, c.file);
            r.sel = g_rom_first + i == g_rom_sel;
            r.tone = HCT_INK;
            if (!c.folder) {
                snprintf(r.b, sizeof(r.b), "no folder");
                r.tone = HCT_MUTED;
                r.pic = c.need ? HCW_PIC_BAD : HCW_PIC_OK;
            } else {
                snprintf(r.b, sizeof(r.b), "%s", c.name);
                r.pic = c.have < c.need ? HCW_PIC_BAD : HCW_PIC_OK;
            }
            if (r.pic == HCW_PIC_BAD) {
                snprintf(r.cnt, sizeof(r.cnt), "%d", c.need - c.have);
            }
            v->nrows = i + 1;
        }
        if (g_roms.n) {
            const CmRomCore &c = g_roms.core[g_rom_sel];
            char base[56];
            snprintf(base, sizeof(base), "%s", c.file);
            base[strlen(base) - 4] = 0;
            if (c.have < c.need) {
                snprintf(v->foot1, sizeof(v->foot1), "Missing: %s", c.missing);
                v->foot1_tone = HCT_BAD;
            } else {
                snprintf(v->foot1, sizeof(v->foot1), "%s", c.need ? "Every ROM it needs is there." : "This core needs no ROM file.");
                v->foot1_tone = HCT_OK;
            }
            snprintf(v->foot2, sizeof(v->foot2), "Folder: /%s/cores/%s/roms/", c.medium, base);
            snprintf(sel, sizeof(sel), "%s/%s select    ", k_sel, k_dn);
            if (g_roms.n > rows) {
                snprintf(page, sizeof(page), "%s/%s page    ", k_pd, k_pu);
            }
        } else {
            snprintf(v->foot1, sizeof(v->foot1), "%s", g_roms_stopped ? "The scan was stopped with ESC." : "No .cor found in cores/ of a medium.");
            v->foot1_tone = HCT_MUTED;
        }
        if (g_roms.found > g_roms.n) {
            snprintf(v->foot2, sizeof(v->foot2), "%d of %d cores are listed.", g_roms.n, g_roms.found);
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
