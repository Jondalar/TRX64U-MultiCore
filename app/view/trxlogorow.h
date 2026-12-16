// The logo row (T239.6 D19): the entry list of the boot menu (a 32 x 32 logo or a text tile, the name, the version column, the core-type
// badge, the "auto" badge, the configs marker, the state pictogram) and the same row without the logo (the editor's entry row: name and
// path in two lines, pictogram + version, the "auto" and "N configs" badges). Nothing here knows what a core is: a caller gives the
// geometry (TrxLogoCfg) once and each row's texts (TrxLogoData) when it fills the row. Header only (like find.h): no build list changes.
//
// Built on trxview.h: the selection is trx_row_select's four strips (children 0..3 of the row, drawn at the caller's thickness), the
// state pictogram is trx_state_pic (A8 masks of menu_pictos.h, tinted green / yellow / red).
#ifndef TRX_LOGOROW_H
#define TRX_LOGOROW_H

#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "trxview.h"
#include "menu_pictos.h"

// ---- one label: as wide as its text (up to its room), so a changed text repaints its own extent, not the row's ----------------------------
// The room is the label's user data (set by trx_label_fit1). `s` cut in the middle ("Long na...me.cor") by trx_label_set_mid.
inline lv_obj_t *trx_label_fit1(lv_obj_t *l, int maxw)
{
    lv_obj_set_height(l, lv_font_get_line_height(lv_obj_get_style_text_font(l, LV_PART_MAIN)));
    lv_obj_set_width(l, maxw);
    lv_obj_set_user_data(l, (void *)(intptr_t)maxw);
    return l;
}

inline void trx_label_set(lv_obj_t *l, const char *s)
{
    if (!l) {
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

inline void trx_label_set_mid(lv_obj_t *l, const char *s)
{
    static char buf[256];
    const lv_font_t *f = lv_obj_get_style_text_font(l, LV_PART_MAIN);
    const int room = (int)(intptr_t)lv_obj_get_user_data(l) - 4;
    lv_point_t sz;
    lv_text_get_size(&sz, s, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    if (room <= 0 || sz.x <= room || strlen(s) >= sizeof(buf) - 4) {
        trx_label_set(l, s);
        return;
    }
    const int n = (int)strlen(s);
    int head = n / 2, tail = n - head;                 // start from the whole text and take one character off the longer side per step
    for (;;) {
        int h = head, t = tail;
        while (h > 0 && ((unsigned char)s[h] & 0xC0) == 0x80) {
            h--;                                       // never cut inside a UTF-8 sequence
        }
        while (t < n && ((unsigned char)s[n - t] & 0xC0) == 0x80) {
            t--;
        }
        memcpy(buf, s, (size_t)h);
        memcpy(buf + h, "...", 3);
        memcpy(buf + h + 3, s + n - t, (size_t)t);
        buf[h + 3 + t] = 0;
        lv_text_get_size(&sz, buf, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        if (sz.x <= room || h + t <= 2) {
            break;
        }
        if (head >= tail) {
            head--;
        } else {
            tail--;
        }
    }
    trx_label_set(l, buf);
}

inline void trx_obj_hidden(lv_obj_t *o, bool h)
{
    if (o && lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN) != h) {
        lv_obj_set_flag(o, LV_OBJ_FLAG_HIDDEN, h);
    }
}

// ---- the state pictogram: a disc with the glyph cut out (A8 mask), tinted: 0 usable (green), 1 check (yellow), 2 not usable (red) ----------
#define TRX_PIC_D 22
#define TRX_PIC_GREEN 0x35C25F
#define TRX_PIC_YELLOW 0xF2B01E
#define TRX_PIC_RED 0xE5484D
inline uint32_t trx_state_pic_color(int g) { return g == 0 ? TRX_PIC_GREEN : g == 1 ? TRX_PIC_YELLOW : TRX_PIC_RED; }
inline lv_draw_buf_t *trx_state_pic_buf(int g)
{
    static lv_draw_buf_t buf[3];
    if (!buf[0].data) {
        static const uint8_t *const d[3] = { PICTO_OK, PICTO_CHECK, PICTO_BAD };
        for (int k = 0; k < 3; k++) {
            lv_draw_buf_init(&buf[k], TRX_PIC_D, TRX_PIC_D, LV_COLOR_FORMAT_A8, 24, (void *)d[k], 24 * TRX_PIC_D);
        }
    }
    return &buf[g < 0 ? 0 : g > 2 ? 2 : g];
}
inline lv_obj_t *trx_state_pic(lv_obj_t *par, int x, int y, int g = 0)
{
    lv_obj_t *im = lv_image_create(par);
    lv_obj_set_pos(im, x, y);
    lv_obj_set_size(im, TRX_PIC_D, TRX_PIC_D);
    lv_image_set_src(im, trx_state_pic_buf(g));
    lv_obj_set_style_image_recolor_opa(im, LV_OPA_COVER, 0);
    lv_obj_set_style_image_recolor(im, lv_color_hex(trx_state_pic_color(g)), 0);
    return im;
}
inline void trx_state_pic_set(lv_obj_t *im, int g)       // nothing is touched while the group is the one drawn
{
    if (lv_image_get_src(im) != trx_state_pic_buf(g)) {
        lv_image_set_src(im, trx_state_pic_buf(g));
        lv_obj_set_style_image_recolor(im, lv_color_hex(trx_state_pic_color(g)), 0);
    }
}

inline int trx_state_pic_group(lv_obj_t *im)             // the group that is drawn (for the dumps)
{
    for (int g = 0; g < 3; g++) {
        if (lv_image_get_src(im) == trx_state_pic_buf(g)) {
            return g;
        }
    }
    return 0;
}

// ---- the row ------------------------------------------------------------------------------------------------------------------------------
// logo: the menu variant, a table: [logo] name | auto | config marker | version | type badge | pictogram (the columns keep their place whether
//   a row has a mark or not). No logo: the entry variant, a flow: name over sub line | "N configs" | auto | pictogram | version (far right).
struct TrxLogoCfg {
    bool logo;
    int h;                   // the row's height (inside its 1 px frame: h - 2)
    int logo_w, tile_w;      // the picture's side (square) and the text tile's width
    int name_x;              // where the name starts
    const lv_font_t *f_name, *f_small;
    int ver_max, ver_gap;    // the version label's widest width; the gap left of the version (logo: to the marker column, else to the pictogram)
    int type_w, type_gap;    // the core-type square and the gap left of the pictogram (logo variant)
    uint32_t type_bg, type_ink;
    int auto_w, cfg_w;       // the "auto" badge and the configs marker / badge widths
    int badge_h, badge_y;    // the badges' height and top (both variants)
    int auto_ly, cfg_ly;     // the labels' tops inside the badges
    int name_y, sub_y;       // the name's and the sub line's tops (entry variant)
    uint32_t ink, muted, panel, panel2, line, accent, bg;   // the row's colours
};

struct TrxLogoRow {
    lv_obj_t *box, *name, *sub, *ver, *pic, *type_box, *type_l, *auto_box, *auto_l, *cfg_box, *cfg_l;
    lv_obj_t *ic, *icl, *img;        // the logo tile, its text, its picture (logo variant)
    int w;
    lv_draw_buf_t dsc;               // the picture's source
    const uint16_t *ip;
    int gen;
    TrxLogoCfg c;
};

struct TrxLogoData {
    const char *name, *sub, *ver, *tile, *badge;    // badge: the marker ("C") or the badge ("3 configs"), "" for none
    int pic;                                        // 0 / 1 / 2: the state pictogram's group
    bool is_auto;
    char type;                                      // the core-type letter, 0 none (logo variant)
    const uint16_t *icon;                           // 32 x 32 RGB565, 0 for the text tile
    int icon_gen;                                   // changes when the picture's bytes were rewritten
    int ver_w;                                      // the version column's width, one for the whole list
};

// The selection: trx_row_select's four strips as the row's first children, `thick` hairlines and a `bar` on the left, drawn over the frame (-1, -1).
inline void trx_logo_row_marks(lv_obj_t *row, int w, int h, int thick, int bar, uint32_t col)
{
    lv_obj_t *m[4];
    m[0] = trx_box(row, -1, -1, w, thick, col);
    m[1] = trx_box(row, -1, -1 + h - thick, w, thick, col);
    m[2] = trx_box(row, -1, -1, bar, h, col);
    m[3] = trx_box(row, -1 + w - thick, -1, thick, h, col);
    for (int i = 0; i < 4; i++) {
        lv_obj_set_flag(m[i], LV_OBJ_FLAG_CLICKABLE, false);
        lv_obj_add_flag(m[i], LV_OBJ_FLAG_HIDDEN);
    }
}

inline void trx_logo_row_build(TrxLogoRow &r, lv_obj_t *par, int x, int y, int w, const TrxLogoCfg &c)
{
    r.c = c;
    r.w = w;
    const int h = c.h;
    r.box = trx_box(par, x, y, w, h, c.panel, 1, c.line);
    trx_logo_row_marks(r.box, w, h, 2, 5, c.accent);
    r.ic = r.icl = r.img = r.type_box = r.type_l = r.sub = 0;
    r.ip = 0;
    r.gen = 0;
    const int lh = lv_font_get_line_height(c.f_small);
    if (c.logo) {
        r.ic = trx_box(r.box, 10, (h - 2 - c.logo_w) / 2, c.tile_w, c.logo_w, c.panel2, 0);
        r.icl = trx_label_fit1(trx_txt(r.ic, 4, (c.logo_w - lh) / 2, "", c.f_small, c.muted, 40), 40);
        r.img = lv_image_create(r.ic);
        lv_obj_set_pos(r.img, 0, 0);
        lv_obj_set_size(r.img, c.logo_w, c.logo_w);   // the picture's own size: no bars, no fractional zoom
        lv_image_set_scale(r.img, 256);               // 1:1 in the 960 x 540 layer; the pixel layer's own x2 (PX_CTRL 0x22) is whole
        trx_obj_hidden(r.img, true);
        const int ty = (h - 2 - lv_font_get_line_height(c.f_name)) / 2;
        r.name = trx_label_fit1(trx_txt(r.box, c.name_x, ty, "", c.f_name, c.ink, w - c.name_x - 10), w - c.name_x - 10);
    } else {
        const int room = w - c.name_x - 10;           // the widest the name can be; the fill sets what the right group leaves
        r.name = trx_label_fit1(trx_txt(r.box, c.name_x, c.name_y, "", c.f_name, c.ink, room), room);
        r.sub = trx_label_fit1(trx_txt(r.box, c.name_x, c.sub_y, "", c.f_small, c.muted, room), room);
    }
    r.ver = trx_label_fit1(trx_txt(r.box, w - 10, (h - 2 - lh) / 2, "", c.f_small, c.muted, c.ver_max), c.ver_max);   // x is set by the fill
    lv_obj_set_style_text_align(r.ver, LV_TEXT_ALIGN_RIGHT, 0);
    r.pic = trx_state_pic(r.box, w - 10 - TRX_PIC_D, (h - 2 - TRX_PIC_D) / 2);
    if (c.logo) {
        r.type_box = trx_box(r.box, w - 10 - c.type_w, (h - 2 - c.type_w) / 2, c.type_w, c.type_w, c.type_bg, 0);
        r.type_l = trx_txt(r.type_box, 0, (c.type_w - lh) / 2, "", c.f_small, c.type_ink, c.type_w);
        lv_obj_set_style_text_align(r.type_l, LV_TEXT_ALIGN_CENTER, 0);
        r.auto_box = trx_box(r.box, w - 10 - 150 - c.auto_w - 6, c.badge_y, c.auto_w, c.badge_h, c.accent, 0);       // x is set by the fill
        r.cfg_box = trx_box(r.box, w - 10 - 150 - c.cfg_w - 6, c.badge_y, c.cfg_w, c.badge_h, c.panel2, 1, c.accent);
    } else {
        r.auto_box = trx_box(r.box, w - 10 - TRX_PIC_D - c.auto_w - 6, c.badge_y, c.auto_w, c.badge_h, c.accent, 0);
        r.cfg_box = trx_box(r.box, w - 10 - TRX_PIC_D - c.cfg_w - 6, c.badge_y, c.cfg_w, c.badge_h, c.panel2, 1, c.accent);
    }
    r.auto_l = trx_txt(r.auto_box, 0, c.auto_ly, "auto", c.f_small, c.bg, c.auto_w);
    lv_obj_set_style_text_align(r.auto_l, LV_TEXT_ALIGN_CENTER, 0);
    r.cfg_l = trx_label_fit1(trx_txt(r.cfg_box, 6, c.cfg_ly, "", c.f_small, c.accent, c.cfg_w - 12), c.cfg_w - 12);
}

// A hidden row is the caller's list running out; false then.
inline bool trx_logo_row_fill(TrxLogoRow &r, const TrxLogoData *d)
{
    if (!d) {
        trx_obj_hidden(r.box, true);
        return false;
    }
    trx_obj_hidden(r.box, false);
    const TrxLogoCfg &c = r.c;
    const int vw = d->ver_w;
    int nleft;
    if (c.logo) {
        char tl[8];
        snprintf(tl, sizeof(tl), "%s", d->tile);
        lv_point_t tsz = { 0, 0 };
        for (int n = (int)strlen(tl); n > 0; n--) {   // the tile text is centred in the tile and shortened by whole letters until it fits (never cut by dots)
            lv_text_get_size(&tsz, tl, c.f_small, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
            if (tsz.x + 4 <= 40) break;               // the label box is 40 wide (trx_label_set adds 4)
            tl[n - 1] = 0;
        }
        trx_label_set(r.icl, tl);
        lv_obj_set_x(r.icl, (c.tile_w - tsz.x - 4) / 2);
        const uint16_t *icon = d->icon;
        if (icon) {
            if (r.ip != icon || r.gen != d->icon_gen) {
                lv_draw_buf_init(&r.dsc, c.logo_w, c.logo_w, LV_COLOR_FORMAT_RGB565, c.logo_w * 2, (void *)icon, c.logo_w * c.logo_w * 2);
                lv_image_set_src(r.img, &r.dsc);
                lv_obj_invalidate(r.img);
                r.ip = icon;
                r.gen = d->icon_gen;
            }
        } else {
            r.ip = 0;
        }
        trx_obj_hidden(r.img, !icon);
        trx_obj_hidden(r.icl, icon != 0);
        // a picture sits in a box of exactly its size (the wide box is the text tile's); the text column stays where it is
        const int ix = icon ? 10 + (c.tile_w - c.logo_w) / 2 : 10, iw = icon ? c.logo_w : c.tile_w;
        const int iy = (c.h - 2 - c.logo_w) / 2;      // not the live height: a row hidden at its first fill has none yet
        if (lv_obj_get_x(r.ic) != ix) {
            lv_obj_set_pos(r.ic, ix, iy);
        }
        if (lv_obj_get_style_width(r.ic, LV_PART_MAIN) != iw) {
            lv_obj_set_width(r.ic, iw);
        }
        // from the right: the pictogram, the type badge left of it, the version left of that (as wide as its text); then the config marker, "auto"
        const int px = r.w - 10 - TRX_PIC_D;
        const int tx = px - c.type_gap - c.type_w;
        const int vx = tx - c.type_gap - vw;
        const int lx = vx - (vw ? c.ver_gap : 0);
        if (lv_obj_get_x(r.ver) != vx) {
            lv_obj_set_x(r.ver, vx);
        }
        if (lv_obj_get_x(r.pic) != px) {
            lv_obj_set_x(r.pic, px);
        }
        if (lv_obj_get_x(r.type_box) != tx) {
            lv_obj_set_x(r.type_box, tx);
        }
        const char lt[2] = { d->type, 0 };
        trx_label_set(r.type_l, lt);                  // the label is the square's width at x 0 and centred: the letter sits in the middle
        trx_obj_hidden(r.type_box, !d->type);
        const int cx = lx - 6 - c.cfg_w;
        const int dx = cx - 6 - c.auto_w;
        nleft = dx - 8;
        if (lv_obj_get_x(r.auto_box) != dx) {
            lv_obj_set_x(r.auto_box, dx);
        }
        if (lv_obj_get_x(r.cfg_box) != cx) {
            lv_obj_set_x(r.cfg_box, cx);
        }
        if (lv_obj_get_width(r.cfg_box) != c.cfg_w) {
            lv_obj_set_width(r.cfg_box, c.cfg_w);
        }
        const int want = nleft - c.name_x;
        if (want != (int)(intptr_t)lv_obj_get_user_data(r.name)) {
            lv_obj_set_width(r.name, want);
            lv_obj_set_user_data(r.name, (void *)(intptr_t)want);
        }
        trx_label_set_mid(r.name, d->name);
        trx_label_set(r.ver, d->ver);
        if (vw && lv_obj_get_style_width(r.ver, LV_PART_MAIN) != vw) {   // the label is the column's width; its text stands at the right
            lv_obj_set_width(r.ver, vw);
        }
        trx_state_pic_set(r.pic, d->pic);
        trx_obj_hidden(r.auto_box, !d->is_auto);
        trx_label_set(r.cfg_l, d->badge);
        lv_point_t msz = { 0, 0 };
        lv_text_get_size(&msz, d->badge, c.f_small, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
        lv_obj_set_x(r.cfg_l, (c.cfg_w - 2 - (msz.x + 4)) / 2);
        trx_obj_hidden(r.cfg_box, !d->badge[0]);
    } else {
        const int vx = r.w - 10 - vw;
        const int px = vx - (vw ? c.ver_gap : 0) - TRX_PIC_D;
        const int dx = px - 6 - c.auto_w;
        const int cx = (d->is_auto ? dx : px) - 6 - c.cfg_w;
        nleft = (d->badge[0] ? cx : d->is_auto ? dx : px) - 8;
        const int want = nleft - c.name_x;
        if (want != (int)(intptr_t)lv_obj_get_user_data(r.name)) {
            lv_obj_set_width(r.name, want);
            lv_obj_set_user_data(r.name, (void *)(intptr_t)want);
            lv_obj_set_width(r.sub, want);
            lv_obj_set_user_data(r.sub, (void *)(intptr_t)want);
        }
        trx_label_set_mid(r.name, d->name);
        trx_label_set(r.sub, d->sub);
        trx_label_set(r.ver, d->ver);
        if (vw && lv_obj_get_style_width(r.ver, LV_PART_MAIN) != vw) {
            lv_obj_set_width(r.ver, vw);
        }
        if (lv_obj_get_x(r.ver) != vx) {
            lv_obj_set_x(r.ver, vx);
        }
        if (lv_obj_get_x(r.pic) != px) {
            lv_obj_set_x(r.pic, px);
        }
        trx_state_pic_set(r.pic, d->pic);
        trx_obj_hidden(r.auto_box, !d->is_auto);
        if (lv_obj_get_x(r.auto_box) != dx) {
            lv_obj_set_x(r.auto_box, dx);
        }
        if (lv_obj_get_x(r.cfg_box) != cx) {
            lv_obj_set_x(r.cfg_box, cx);
        }
        trx_label_set(r.cfg_l, d->badge);
        trx_obj_hidden(r.cfg_box, !d->badge[0]);
    }
    return true;
}

inline void trx_logo_row_select(TrxLogoRow &r, bool on)
{
    trx_row_select(r.box, on);
}
inline lv_obj_t *trx_logo_row_mark(TrxLogoRow &r)         // the first of the selection's strips: not hidden = the row is selected
{
    return lv_obj_get_child(r.box, 0);
}

// The width the version text takes (as the label is set), 0 for none; the widest of a list is the list's column (it does not jump while it scrolls).
inline int trx_logo_ver_w(const char *s, const lv_font_t *f, int maxw)
{
    if (!s[0]) {
        return 0;
    }
    lv_point_t sz;
    lv_text_get_size(&sz, s, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    return sz.x + 4 < maxw ? sz.x + 4 : maxw;
}

#endif
