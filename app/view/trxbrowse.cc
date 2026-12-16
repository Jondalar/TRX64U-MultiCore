// The file browser's drawing, see trxbrowse.h. The geometry, fonts and colours are the host app's F3 of before T239.6 (D17: the picture stays).
#include "trxbrowse.h"

#include <string.h>
#include "trxview.h"

#define C_PANEL (trx_theme().surface)
#define C_INK   (trx_theme().ink)
#define C_MUTED (trx_theme().muted)
#define C_HOST  (trx_theme().accent)
#define C_OK    (trx_theme().ok)
#define F_TEXT  (&lv_font_montserrat_16)
#define F_SMALL (&lv_font_montserrat_14)

#define ROW_Y0 36                                           // the first list row; the pitch of the rows
#define ROW_P 26
#define MARK_T 2                                            // selection mark: frame thickness, the bar on the left
#define MARK_BAR 5

// ---- the labels' small helpers (as the host's: a label is as wide as its text, at most the width it was built with) ------------------------
static lv_obj_t *fit1(lv_obj_t *l, int maxw)
{
    lv_obj_set_height(l, lv_font_get_line_height(lv_obj_get_style_text_font(l, LV_PART_MAIN)));
    lv_obj_set_width(l, maxw);
    lv_obj_set_user_data(l, (void *)(intptr_t)maxw);
    return l;
}

static void set_txt(lv_obj_t *l, const char *s)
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

// A text that is wider than the label is cut in the middle ("Long na...me.cor").
static void set_txt_mid(lv_obj_t *l, const char *s)
{
    static char buf[256];
    const lv_font_t *f = lv_obj_get_style_text_font(l, LV_PART_MAIN);
    const int room = (int)(intptr_t)lv_obj_get_user_data(l) - 4;
    lv_point_t sz;
    lv_text_get_size(&sz, s, f, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
    if (room <= 0 || sz.x <= room || strlen(s) >= sizeof(buf) - 4) {
        set_txt(l, s);
        return;
    }
    const int n = (int)strlen(s);
    int head = n / 2, tail = n - head;
    for (;;) {
        int h = head, t = tail;
        while (h > 0 && ((unsigned char)s[h] & 0xC0) == 0x80) {
            h--;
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
    set_txt(l, buf);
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
    if (o && lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN) != h) {
        lv_obj_set_flag(o, LV_OBJ_FLAG_HIDDEN, h);
    }
}

static void put_cell(lv_obj_t *l, const TrxBrowseCell &c)
{
    if (c.text) {
        set_txt(l, c.text);
    }
    if (c.has_col) {
        set_col(l, c.col);
    }
}

// ---- geometry --------------------------------------------------------------------------------------------------------------------------------
int trx_browse_top(bool compact) { return compact ? 64 : 74; }

int trx_browse_rows(int h, bool compact)
{
    int n = (h - trx_browse_top(compact) - 30 - 40) / ROW_P;     // the panel ends above the note line; the last row sits inside it
    return n < 1 ? 1 : (n > TRX_BROWSE_ROWS_MAX ? TRX_BROWSE_ROWS_MAX : n);
}

void trx_browse_forget(TrxBrowse &b)
{
    memset(&b, 0, sizeof(b));
    b.keys_mode = -1;
    b.shown_y = 34;
}

// ---- build -----------------------------------------------------------------------------------------------------------------------------------
void trx_browse_build_list(TrxBrowse &b, lv_obj_t *p, const TrxBrowseGeo &g)
{
    // the list on the left, the file's panel on the right; the compact layout gives the panel less (a third) and the list the rest
    b.compact = g.compact;
    b.rw = g.compact ? (g.w - 16) / 2 : g.w / 2 - 8;
    b.lw = g.compact ? g.w - 16 - b.rw : g.w / 2 - 8;
    b.top = trx_browse_top(g.compact);
    b.ph = g.h - b.top - 30;                                  // the panels end 4 px above the note line, not under it
    b.szw = g.compact ? 70 : 86;
    // the value column of the right panel: compact, it starts after the longest key of either mode (a key is never cut to dots)
    static const char *const key_words[] = { "Version", "Contract", "FPGA", "Core", "Application", "SHA-256", "Status", "Size", "Contents", "Boot menu", "Access", "Format" };
    b.rk = 130;
    if (g.compact) {
        int kw = 0;
        for (const char *k : key_words) {
            lv_point_t ksz;
            lv_text_get_size(&ksz, k, F_SMALL, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE);
            kw = ksz.x > kw ? ksz.x : kw;
        }
        b.rk = 12 + kw + 10;
    }
    b.ky = g.compact ? 36 : 44;
    b.kp = g.compact ? 20 : 22;
    b.keys_mode = -1;
    b.shown_y = 34;
    const int lw = b.lw;
    b.left = trx_box(p, g.x, b.top, lw, b.ph, C_PANEL, 1);
    b.right = 0;
    b.path = fit1(trx_txt(b.left, 10, 6, "", F_TEXT, C_OK, lw - 20), lw - 20);
    b.pos = trx_txt(b.left, lw - 10 - 130, 8, "", F_SMALL, C_MUTED, 130);      // "13-24 of 784" on the path's line, right-aligned
    lv_obj_set_style_text_align(b.pos, LV_TEXT_ALIGN_RIGHT, 0);
    b.empty = trx_txt(b.left, 10, 40, "", F_SMALL, C_MUTED);
    const int x = 4, y = 34, w = lw - 8, h = 24;
    b.hl[0] = trx_box(b.left, x, y, w, MARK_T, C_HOST, 0);
    b.hl[1] = trx_box(b.left, x, y + h - MARK_T, w, MARK_T, C_HOST, 0);
    b.hl[2] = trx_box(b.left, x, y, MARK_BAR, h, C_HOST, 0);
    b.hl[3] = trx_box(b.left, x + w - MARK_T, y, MARK_T, h, C_HOST, 0);
    for (int i = 0; i < 4; i++) {
        lv_obj_set_flag(b.hl[i], LV_OBJ_FLAG_CLICKABLE, false);
        set_hidden(b.hl[i], true);
    }
    b.x = g.x;
}

void trx_browse_build_row(TrxBrowse &b, int i)
{
    const int y = ROW_Y0 + i * ROW_P, lw = b.lw, szw = b.szw;
    b.mark[i] = trx_txt(b.left, 12, y, "", F_SMALL, C_MUTED);
    b.name[i] = fit1(trx_txt(b.left, 34, y, "", F_SMALL, C_INK, lw - 34 - szw - 20), lw - 34 - szw - 20);
    b.size[i] = fit1(trx_txt(b.left, lw - szw - 10, y, "", F_SMALL, C_MUTED, szw), szw);
}

void trx_browse_build_panel(TrxBrowse &b, lv_obj_t *p)
{
    b.right = trx_box(p, b.x + b.lw + 16, b.top, b.rw, b.ph, C_PANEL, 1);
    b.title = fit1(trx_txt(b.right, 12, b.compact ? 8 : 10, "", F_TEXT, C_INK, b.rw - 24), b.rw - 24);
}

void trx_browse_build_kv(TrxBrowse &b, int i0, int i1)
{
    static const char *keys[TRX_BROWSE_KV] = { "Version", "Contract", "FPGA", "Core", "Application", "SHA-256", "Status" };
    for (int i = i0; i < TRX_BROWSE_KV && i < i1; i++) {
        b.key[i] = fit1(trx_txt(b.right, 12, b.ky + i * b.kp, keys[i], F_SMALL, C_MUTED, b.compact ? b.rk - 12 : 0), b.compact ? b.rk - 12 : 200);
        b.val[i] = fit1(trx_txt(b.right, b.rk, b.ky + i * b.kp, "", F_SMALL, C_INK, b.rw - b.rk - 12), b.rw - b.rk - 12);
    }
}

void trx_browse_build_msgs(TrxBrowse &b)
{
    b.msg = trx_txt(b.right, 12, b.ky + TRX_BROWSE_KV * b.kp + 8, "", F_SMALL, C_OK, b.rw - 24);
    b.err = trx_txt(b.right, 12, 40, "", F_SMALL, C_MUTED, b.rw - 24);
}

// ---- update ----------------------------------------------------------------------------------------------------------------------------------
void trx_browse_set_head(TrxBrowse &b, const char *path, const char *pos, const char *empty)
{
    int pw = b.lw - 20 - (pos[0] ? 140 : 0);                  // the path gives way to the position
    lv_obj_set_width(b.path, pw);
    lv_obj_set_user_data(b.path, (void *)(intptr_t)pw);
    set_txt(b.pos, pos);
    set_txt(b.path, path);
    set_txt(b.empty, empty);
}

void trx_browse_set_row(TrxBrowse &b, int i, bool on, const char *mark, const char *name, const char *size)
{
    set_hidden(b.mark[i], !on);
    set_hidden(b.name[i], !on);
    set_hidden(b.size[i], !on);
    if (!on) {
        return;
    }
    set_txt(b.mark[i], mark);
    set_txt_mid(b.name[i], name);                             // a long name is cut in the middle
    set_txt(b.size[i], size);
}

// The mark follows the selection: its four strips move to the row (the old and the new place are redrawn, nothing else).
void trx_browse_set_mark(TrxBrowse &b, bool on, int sel)
{
    int y = ROW_Y0 + sel * ROW_P - 2;
    for (int i = 0; i < 4; i++) {
        set_hidden(b.hl[i], !on);
    }
    if (y != b.shown_y) {
        static const int dy[4] = { 0, 22, 0, 0 };
        for (int i = 0; i < 4; i++) {
            lv_obj_set_y(b.hl[i], y + dy[i]);
        }
        b.shown_y = y;
    }
}

void trx_browse_set_panel(TrxBrowse &b, const TrxBrowsePanel &p)
{
    if (p.keys_mode != b.keys_mode) {
        for (int i = 0; i < TRX_BROWSE_KV; i++) {
            set_txt(b.key[i], p.keys[i]);
        }
        b.keys_mode = p.keys_mode;
    }
    for (int i = 0; i < TRX_BROWSE_KV; i++) {
        set_hidden(b.key[i], !p.kv_vis[i]);
        set_hidden(b.val[i], !p.kv_vis[i]);
    }
    set_hidden(b.msg, !p.msg_vis);
    set_hidden(b.err, !p.err_vis);
    put_cell(b.title, p.title);
    for (int i = 0; i < TRX_BROWSE_KV; i++) {
        put_cell(b.val[i], p.val[i]);
    }
    put_cell(b.msg, p.msg);
    put_cell(b.err, p.err);
}
