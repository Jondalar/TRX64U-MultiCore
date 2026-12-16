// The pick lists and the text entry of the view layer (trxpick.h).
#include "trxpick.h"
#include "trxview.h"
#include <stdio.h>
#include <string.h>
#include <stddef.h>

#define SW trx_canvas_w()
#define SH trx_canvas_h()
#define COMPACT (trx_compact())
#define C_BG (trx_theme().bg)
#define C_PANEL (trx_theme().surface)
#define C_PANEL2 (trx_theme().surface2)
#define C_INK (trx_theme().ink)
#define C_MUTED (trx_theme().muted)
#define C_LINE (trx_theme().line)
#define C_HOST (trx_theme().accent)
#define C_WARN (trx_theme().warn)
#define F_TITLE (&lv_font_montserrat_24)
#define F_TEXT (&lv_font_montserrat_16)
#define F_SMALL (&lv_font_montserrat_14)
#define MARK_T 2                         // the selection: a frame this thick and a bar on the left
#define MARK_BAR 5
#define DEF_W (COMPACT ? 70 : 78)        // the width of a badge

// ---- label helpers: a one-line label that is as wide as its text (at most the room it was given), as the host's lists draw ----
static lv_obj_t *line1(lv_obj_t *l)
{
    lv_obj_set_height(l, lv_font_get_line_height(lv_obj_get_style_text_font(l, LV_PART_MAIN)));
    return l;
}

// The widest width is kept in the label's user data; set_txt() narrows the box to the text (a box of the column's width costs a redraw of the whole column).
static lv_obj_t *fit1(lv_obj_t *l, int maxw)
{
    line1(l);
    lv_obj_set_width(l, maxw);
    lv_obj_set_user_data(l, (void *)(intptr_t)maxw);
    return l;
}

static void set_txt(lv_obj_t *l, const char *s)
{
    if (!l || !s) {
        return;
    }
    if (strcmp(lv_label_get_text(l), s)) {
        int maxw = (int)(intptr_t)lv_obj_get_user_data(l);
        if (maxw > 0) {
            lv_point_t sz;
            lv_text_get_size(&sz, s, lv_obj_get_style_text_font(l, LV_PART_MAIN), 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
            int w = sz.x + 4 < maxw ? sz.x + 4 : maxw;
            if (w < 1) {
                w = 1;
            }
            if (lv_obj_get_style_width(l, LV_PART_MAIN) != w) {
                lv_obj_set_width(l, w);
            }
        }
        lv_label_set_text(l, s);
    }
}

static void set_col(lv_obj_t *l, uint32_t col)
{
    if (!l) {
        return;
    }
    lv_color_t c = lv_color_hex(col);
    lv_color_t o = lv_obj_get_style_text_color(l, LV_PART_MAIN);
    if (o.red != c.red || o.green != c.green || o.blue != c.blue) {
        lv_obj_set_style_text_color(l, c, 0);
    }
}

static void set_hidden(lv_obj_t *o, bool h)
{
    if (!o) {
        return;
    }
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN) != h) {
        lv_obj_set_flag(o, LV_OBJ_FLAG_HIDDEN, h);
    }
}

// The selection is four thin objects (a frame and a wider bar on the left), shown or hidden: moving it redraws those strips and not the two rows.
static void marks_build(lv_obj_t **mk, lv_obj_t *par, int x, int y, int w, int h)
{
    mk[0] = trx_box(par, x, y, w, MARK_T, C_HOST);
    mk[1] = trx_box(par, x, y + h - MARK_T, w, MARK_T, C_HOST);
    mk[2] = trx_box(par, x, y, MARK_BAR, h, C_HOST);
    mk[3] = trx_box(par, x + w - MARK_T, y, MARK_T, h, C_HOST);
    for (int i = 0; i < 4; i++) {
        lv_obj_set_flag(mk[i], LV_OBJ_FLAG_CLICKABLE, false);
        set_hidden(mk[i], true);
    }
}

static void marks_show(lv_obj_t **mk, bool on)
{
    if (!mk[0]) {
        return;
    }
    for (int i = 0; i < 4; i++) {
        set_hidden(mk[i], !on);
    }
}

// ---- the modal pick list ----
struct PickGeo { int w, rp, hdr, ftr, rows, h, xb, xc, yb; };
static PickGeo pick_geo(void)
{
    PickGeo g;
    g.w = SW - 40 < 700 ? SW - 40 : 700;
    g.rp = COMPACT ? 22 : 26;
    g.hdr = 76;
    g.ftr = 54;
    g.rows = (SH - 24 - g.hdr - g.ftr) / g.rp;
    g.rows = g.rows > TRX_PICK_MAX ? TRX_PICK_MAX : (g.rows < 3 ? 3 : g.rows);
    g.h = g.hdr + g.rows * g.rp + g.ftr;
    g.xb = g.w - 20 - 250;
    g.xc = g.w - 20 - 90;
    g.yb = g.hdr + g.rows * g.rp + 6;
    return g;
}

int trx_pick_rows(const TrxPickList *p) { return p->rows; }

void trx_pick_build_panel(TrxPickList *p)
{
    const PickGeo g = pick_geo();
    p->rows = g.rows;
    p->root = trx_box(trx_overlay(), (SW - g.w) / 2, (SH - g.h) / 2, g.w, g.h, C_PANEL, 3, C_HOST);
    trx_page_hide(p->root);
    p->title = fit1(trx_txt(p->root, 20, 12, "", F_TITLE, C_INK, g.w - 40), g.w - 40);
    p->sub = fit1(trx_txt(p->root, 20, 46, "", F_SMALL, C_MUTED, g.w - 40), g.w - 40);
}

void trx_pick_build_row(TrxPickList *p, int i)
{
    const PickGeo g = pick_geo();
    const int y = g.hdr + i * g.rp;
    marks_build(p->mk[i], p->root, 12, y, g.w - 24, g.rp - 2);
    p->a[i] = fit1(trx_txt(p->root, 24, y + (COMPACT ? 2 : 3), "", F_TEXT, C_INK, g.xb - 36), g.xb - 36);
    p->b[i] = fit1(trx_txt(p->root, g.xb, y + (COMPACT ? 3 : 4), "", F_SMALL, C_MUTED, 150), 150);
    p->c[i] = fit1(trx_txt(p->root, g.xc, y + (COMPACT ? 3 : 4), "", F_SMALL, C_INK, 80), 80);
    lv_obj_set_style_text_align(p->c[i], LV_TEXT_ALIGN_RIGHT, 0);
}

void trx_pick_build_foot(TrxPickList *p)
{
    const PickGeo g = pick_geo();
    p->msg = fit1(trx_txt(p->root, 20, g.yb, "", F_SMALL, C_WARN, g.w - 40), g.w - 40);
    p->keys = line1(trx_txt(p->root, 20, g.yb + 22, "", F_SMALL, C_MUTED, g.w - 40));
}

void trx_pick_fill(TrxPickList *p, const TrxPickFill &f)
{
    set_txt(p->title, f.title);
    set_txt(p->sub, f.sub);
    set_col(p->sub, f.subcol);
    for (int i = 0; i < TRX_PICK_MAX; i++) {
        const int k = f.first + i;
        const bool on = i < p->rows && k < f.n;
        set_hidden(p->a[i], !on);
        set_hidden(p->b[i], !on);
        set_hidden(p->c[i], !on);
        marks_show(p->mk[i], on && k == f.sel);
        if (on) {
            set_txt(p->a[i], f.item[k].a);
            set_txt(p->b[i], f.item[k].b);
            set_txt(p->c[i], f.item[k].c);
            set_col(p->c[i], f.item[k].ccol);
        }
    }
    set_txt(p->msg, f.msg);
    set_col(p->msg, f.msgcol);
    set_txt(p->keys, f.keys);
}

// ---- the config overlay ----
static void cfgov_geo(TrxCfgOv *o)
{
    o->ow = SW - 40 < 600 ? SW - 40 : 600;
    o->hdr = 76;
    o->ftr = 34;
    o->rp = (SH - o->foot_h - 24 - o->hdr - o->ftr) / TRX_CFGOV_MAX;
    o->rp = o->rp > (COMPACT ? 26 : 32) ? (COMPACT ? 26 : 32) : o->rp;            // one line per row
    o->ay = (o->rp - 2 - lv_font_get_line_height(F_TEXT)) / 2;
}
#define CFGOV_MIN 5

void trx_cfgov_build_panel(TrxCfgOv *o, int foot_h)
{
    o->foot_h = foot_h;
    cfgov_geo(o);
    o->h = o->hdr + CFGOV_MIN * o->rp + o->ftr;
    o->root = trx_box(trx_overlay(), 0, 0, SW, SH - foot_h, 0x05080e, 0);          // the dimmer is the page's root: one TrxPage shows both
    lv_obj_set_style_bg_opa(o->root, 184, 0);                                      // 72 %, as the mock-up's dimmer
    trx_page_hide(o->root);
    o->panel = trx_box(o->root, (SW - o->ow) / 2, (SH - foot_h - o->h) / 2, o->ow, o->h, C_PANEL, 3, C_HOST);
    o->title = fit1(trx_txt(o->panel, 20, 12, "", F_TITLE, C_INK, o->ow - 40), o->ow - 40);
    o->sub = fit1(trx_txt(o->panel, 20, 46, "", F_SMALL, C_MUTED, o->ow - 40), o->ow - 40);
}

void trx_cfgov_build_row(TrxCfgOv *o, int i)
{
    cfgov_geo(o);
    const int ow = o->ow, y = o->hdr + i * o->rp;
    marks_build(o->mk[i], o->panel, 12, y, ow - 24, o->rp - 2);
    o->a[i] = fit1(trx_txt(o->panel, 24, y + o->ay, "", F_TEXT, C_INK, ow - 48 - DEF_W - 8), ow - 48 - DEF_W - 8);
    o->df[i] = trx_box(o->panel, ow - 24 - DEF_W, y + (o->rp - 2 - 22) / 2, DEF_W, 22, C_HOST, 0);          // the boot menu row's "auto" badge
    lv_obj_set_style_text_align(trx_txt(o->df[i], 0, 2, "auto", F_SMALL, C_BG, DEF_W), LV_TEXT_ALIGN_CENTER, 0);
    set_hidden(o->df[i], true);
    o->pb[i] = trx_box(o->panel, ow - 24 - DEF_W, y + (o->rp - 2 - 22) / 2, DEF_W, 22, C_PANEL2, 1, C_HOST);   // a patch row's badge, in the look of the "N configs" badge
    o->pl[i] = trx_txt(o->pb[i], 0, 2, "", F_SMALL, C_HOST, DEF_W);
    lv_obj_set_style_text_align(o->pl[i], LV_TEXT_ALIGN_CENTER, 0);
    set_hidden(o->pb[i], true);
}

void trx_cfgov_build_foot(TrxCfgOv *o)
{
    cfgov_geo(o);
    o->msg = fit1(trx_txt(o->panel, 20, o->hdr + CFGOV_MIN * o->rp + 6, "", F_SMALL, C_WARN, o->ow - 40), o->ow - 40);
}

void trx_cfgov_fill(TrxCfgOv *o, const TrxCfgFill &f)
{
    const int rows = f.n < CFGOV_MIN ? CFGOV_MIN : (f.n > TRX_CFGOV_MAX ? TRX_CFGOV_MAX : f.n);
    const int h = o->hdr + rows * o->rp + o->ftr;
    if (h != o->h) {
        o->h = h;
        lv_obj_set_height(o->panel, h);
        lv_obj_set_y(o->panel, (SH - o->foot_h - h) / 2);
        lv_obj_set_y(o->msg, o->hdr + rows * o->rp + 6);
    }
    {
        // the title is "<entry name> - start with": a name that does not fit is cut with "..." in front of the suffix, the suffix stays
        char t[96];
        snprintf(t, sizeof(t), "%s", f.title);
        const char *suf = strstr(f.title, " - start with");
        const lv_font_t *font = lv_obj_get_style_text_font(o->title, LV_PART_MAIN);
        const int room = (int)(intptr_t)lv_obj_get_user_data(o->title) - 4;
        char *dots = t + (suf ? suf - f.title : (int)strlen(t));
        for (;;) {
            lv_point_t sz;
            lv_text_get_size(&sz, t, font, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
            if (sz.x <= room || dots - t <= 1) {
                break;
            }
            dots--;                                                         // drop one more character of the name (UTF-8 continuation bytes with it)
            while (dots > t + 1 && ((unsigned char)*dots & 0xC0) == 0x80) {
                dots--;
            }
            snprintf(dots, sizeof(t) - (size_t)(dots - t), "...%s", suf ? suf : "");
        }
        set_txt(o->title, t);
    }
    set_txt(o->sub, f.sub);
    set_col(o->sub, f.subcol);
    for (int i = 0; i < TRX_CFGOV_MAX; i++) {
        const bool on = i < f.n;
        set_hidden(o->a[i], !on);
        marks_show(o->mk[i], on && i == f.sel);
        set_hidden(o->df[i], !(on && f.item[i].autob));
        set_hidden(o->pb[i], !(on && f.item[i].patch));
        if (on) {
            set_txt(o->a[i], f.item[i].name);
            const bool grey = f.item[i].patch == 2;                         // a greyed patch (its firmware is another one now) shows its reason where the badge is
            set_col(o->a[i], grey ? C_MUTED : C_INK);
            if (f.item[i].patch) {
                const int bw = grey ? (COMPACT ? 190 : 214) : DEF_W;
                lv_obj_set_width(o->pb[i], bw);
                lv_obj_set_x(o->pb[i], o->ow - 24 - bw);
                lv_obj_set_style_border_color(o->pb[i], lv_color_hex(grey ? C_WARN : C_HOST), 0);
                lv_obj_set_width(o->pl[i], bw);
                set_col(o->pl[i], grey ? C_WARN : C_HOST);
                set_txt(o->pl[i], f.item[i].patch_text);
            }
            lv_obj_set_x(o->df[i], o->ow - 24 - DEF_W - (f.item[i].patch ? DEF_W + 6 : 0));
        }
    }
    set_txt(o->msg, f.msg);
    set_col(o->msg, f.msgcol);
}

// ---- the text entry ----
void trx_entry_build(TrxEntry *e, bool cursor, const char *keys)
{
    const int w = SW - 40 < 700 ? SW - 40 : 700;
    e->root = trx_box(trx_overlay(), (SW - w) / 2, 150 + (SH - 540) / 2, w, 220, C_PANEL, 3, C_HOST);
    trx_page_hide(e->root);
    e->title = fit1(trx_txt(e->root, 20, 12, "", F_TITLE, C_INK, w - 40), w - 40);
    e->sub = fit1(trx_txt(e->root, 20, 46, "", F_SMALL, C_MUTED, w - 40), w - 40);
    lv_obj_t *inbox = trx_box(e->root, 20, 76, w - 40, 40, C_BG, 1, C_LINE);
    e->in = fit1(trx_txt(inbox, 10, 10, "", F_TEXT, C_INK, w - 80), w - 80);
    e->cur = cursor ? trx_box(inbox, 10, 7, 2, 24, C_HOST, 0) : 0;
    e->msg = fit1(trx_txt(e->root, 20, 128, "", F_SMALL, C_WARN, w - 40), w - 40);
    e->keys = line1(trx_txt(e->root, 20, 168, keys ? keys : "", F_SMALL, C_MUTED, w - 40));
}

void trx_entry_head(TrxEntry *e, const char *title, const char *sub, const char *keys)
{
    if (title) {
        set_txt(e->title, title);
    }
    if (sub) {
        set_txt(e->sub, sub);
    }
    if (keys) {
        set_txt(e->keys, keys);
    }
}

void trx_entry_input(TrxEntry *e, const char *text, int cur)
{
    set_txt(e->in, text);
    if (e->cur && cur >= 0) {
        char left[256];
        const int n = cur < (int)sizeof(left) - 1 ? cur : (int)sizeof(left) - 1;
        memcpy(left, text, (size_t)n);
        left[n] = 0;
        lv_point_t sz;
        sz.x = 0;
        if (n) {
            lv_text_get_size(&sz, left, F_TEXT, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        }
        lv_obj_set_x(e->cur, 10 + sz.x);
    }
}

void trx_entry_msg(TrxEntry *e, const char *text) { set_txt(e->msg, text); }

int trx_entry_width(const TrxEntry *e) { return (int)lv_obj_get_width(e->root); }

// ---- the page of framed rows ----
struct PageGeo { int sh, sp, y0, nw, hx, hw, tx, ty; };
static PageGeo page_geo(void)
{
    PageGeo g;
    g.sh = COMPACT ? 24 : 30;
    g.sp = g.sh + (COMPACT ? 3 : 4);
    g.y0 = COMPACT ? 76 : 96;
    g.nw = COMPACT ? 250 : 330;
    g.hx = 14 + g.nw + 10;
    g.hw = COMPACT ? 90 : 120;
    g.tx = g.hx + g.hw + 10;
    g.ty = COMPACT ? 2 : 4;
    return g;
}

void trx_pickpage_build_head(TrxPickPage *pg, lv_obj_t *parent, const TrxPickPageGeo &g, const char *title)
{
    pg->root = trx_box(parent, 0, 0, g.page_w, g.page_h, C_BG, 0);
    lv_obj_set_flag(pg->root, LV_OBJ_FLAG_HIDDEN, true);
    pg->title = trx_txt(pg->root, g.x0, COMPACT ? 8 : 14, title, F_TITLE, C_INK);
    pg->info = trx_txt(pg->root, g.x0, COMPACT ? 40 : 48, "", F_SMALL, C_MUTED, g.w);
}

void trx_pickpage_build_row(TrxPickPage *pg, int i, const TrxPickPageGeo &g)
{
    const PageGeo p = page_geo();
    pg->box[i] = trx_box(pg->root, g.x0, p.y0 + i * p.sp, g.w, p.sh, C_PANEL, 1, C_LINE);
    pg->name[i] = fit1(trx_txt(pg->box[i], 14, p.ty, "", F_TEXT, C_INK, p.nw), p.nw);
    pg->hz[i] = fit1(trx_txt(pg->box[i], p.hx, p.ty, "", F_TEXT, C_MUTED, p.hw), p.hw);
    pg->tag[i] = fit1(trx_txt(pg->box[i], p.tx, p.ty, "", F_TEXT, C_HOST, g.w - p.tx - 16), g.w - p.tx - 16);
    marks_build(pg->mk[i], pg->box[i], 0, 0, g.w, p.sh);
}

void trx_pickpage_build_foot(TrxPickPage *pg, const TrxPickPageGeo &g)
{
    pg->note = fit1(trx_txt(pg->root, g.x0, g.y_note, "", F_SMALL, C_MUTED, g.w), g.w);
}

void trx_pickpage_show(TrxPickPage *pg, bool on) { set_hidden(pg->root, !on); }
void trx_pickpage_info(TrxPickPage *pg, const char *text) { set_txt(pg->info, text); }

void trx_pickpage_row(TrxPickPage *pg, int i, bool on, const char *name, const char *hz, const char *tag, bool selected)
{
    set_hidden(pg->box[i], !on);
    if (!on) {
        return;
    }
    set_txt(pg->name[i], name);
    set_txt(pg->hz[i], hz);
    set_txt(pg->tag[i], tag);
    marks_show(pg->mk[i], selected);
}

void trx_pickpage_note(TrxPickPage *pg, const char *text, uint32_t col)
{
    set_txt(pg->note, text);
    set_col(pg->note, col);
}
