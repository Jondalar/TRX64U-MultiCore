// T351: see trxpages.h.
#include "trxpages.h"
#include "trx_screen.h"
#include <string.h>

static pg_cell_fn put;
static char line_text[26];
static int step_n, step_of;
static uint32_t bar_px;                 // pixels of the bar that are green
static bool bar_drawn;

static void text_at(int x, int y, int max, uint8_t color, const char *t)
{
    const int len = (int)strlen(t);
    for (int i = 0; i < max && i < len; i++) {
        const uint8_t c = (len > max && i >= max - 2) ? '.' : (uint8_t)t[i];
        put(x + i, y, (c < 0x20 || c > 0x7E) ? '?' : c, color);
    }
}

void pg_init(pg_cell_fn cell, const char *line)
{
    put = cell;
    strncpy(line_text, line, sizeof(line_text) - 1);
    step_n = step_of = 0;
    pg_bar_reset();
}

static void draw_line(void)
{
    for (int x = 0; x < 40; x++) {
        put(x, SCR_LINE_ROW, ' ', PG_GREY);
    }
    text_at(PG_X, SCR_LINE_ROW, 24, PG_GREY, line_text);
    if (step_n) {                                   // "Step 1 / 9", its end above the end of the bar
        char s[16];
        int n = 0;
        const char *w = "Step ";
        while (*w) { s[n++] = *w++; }
        if (step_n > 9) { s[n++] = (char)('0' + step_n / 10); }
        s[n++] = (char)('0' + step_n % 10);
        s[n++] = ' '; s[n++] = '/'; s[n++] = ' ';
        if (step_of > 9) { s[n++] = (char)('0' + step_of / 10); }
        s[n++] = (char)('0' + step_of % 10);
        s[n] = 0;
        text_at(PG_X + PG_W - n, SCR_LINE_ROW, n, PG_CYAN, s);
    }
}

static void bar_cell(int i)
{
    if (i < 0 || i >= SCR_BAR_CELLS) {
        return;
    }
    const uint32_t full = bar_px / 8, part = bar_px % 8, whole = SCR_BAR_CELLS * 8;
    uint8_t code = ' ', color = PG_DARK;
    if ((uint32_t)i < full) {
        code = PG_FULL;
        color = PG_GREEN;
    } else if (bar_px < whole && bar_px > 0) {      // the dithered tip is eight pixels wide and moves with the end of the green
        if ((uint32_t)i == full) {
            code = part ? PG_TIP_A + part : PG_DITHER;
            color = part ? PG_GREEN : PG_DARK;
        } else if ((uint32_t)i == full + 1 && part) {
            code = PG_TIP_B + part;
        }
    }
    put(SCR_BAR_X + i, SCR_BAR_ROW, code, color);
}

void pg_bar_reset(void)
{
    bar_px = 0;
    bar_drawn = false;
}

void pg_bar(uint32_t done, uint32_t total)
{
    uint32_t px = total ? (uint32_t)(((uint64_t)(done > total ? total : done) * (SCR_BAR_CELLS * 8)) / total) : 0;
    if (px <= bar_px && bar_drawn) {
        return;
    }
    const uint32_t from = bar_drawn ? bar_px / 8 : 0;
    if (px > bar_px) {
        bar_px = px;
    }
    const uint32_t to = bar_drawn ? bar_px / 8 + 1 : SCR_BAR_CELLS - 1;
    bar_drawn = true;
    for (uint32_t i = from; i <= to; i++) {
        bar_cell((int)i);
    }
}

void pg_step(int step, int total)
{
    step_n = step;
    step_of = total;
    draw_line();
}

void pg_clear(void)
{
    for (int y = PG_TOP - 1; y < PG_TOP + PG_ROWS; y++) {
        for (int x = 0; x < 40; x++) {
            put(x, y, ' ', PG_GREY);
        }
    }
}

void pg_frame(void)
{
    for (int y = 0; y < SCR_FRAME_ROWS; y++) {
        for (int x = 0; x < 40; x++) {
            put(x, y, scr_code[y][x], scr_color[y][x]);
        }
    }
    draw_line();
    bar_drawn = false;
    pg_bar(0, 1);
    pg_clear();
}

void pg_row(int row, uint8_t color, const char *text)
{
    for (int x = 0; x < 40; x++) {
        put(x, PG_TOP + row, ' ', color);
    }
    text_at(PG_X, PG_TOP + row, PG_W, color, text);
}

void pg_right(int row, uint8_t color, const char *text)
{
    int n = (int)strlen(text);
    n = n > PG_W ? PG_W : n;
    text_at(PG_X + PG_W - n, PG_TOP + row, n, color, text);
}

void pg_head(uint8_t color, const char *text)
{
    pg_clear();
    pg_row(0, color, text);
}

void pg_pair(int row, int x, const char *const *ans, int n, int sel)
{
    for (int i = 0; i < n; i++) {
        const int len = (int)strlen(ans[i]);
        put(x, PG_TOP + row, i == sel ? PG_CHECK : ' ', PG_GREEN);
        text_at(x + 2, PG_TOP + row, len, i == sel ? PG_GREEN : PG_GREY, ans[i]);
        x += len + 3;
    }
}

void pg_question(const char *head, const char *const *text, int rows, const char *const *ans, int n, int sel)
{
    pg_head(PG_WHITE, head);
    for (int i = 0; i < rows; i++) {
        pg_row(2 + i, PG_GREY, text[i]);
    }
    int widest = 0;
    for (int i = 0; i < n; i++) {
        const int l = (int)strlen(ans[i]);
        widest = l > widest ? l : widest;
    }
    int x = PG_X + PG_W - widest;                       // column 24 as drawn; further left only for a long answer
    x = x > 24 ? 24 : x < 20 ? 20 : x;
    const int first = sel < PG_ANSWERS ? 0 : sel - PG_ANSWERS + 1;
    for (int i = first; i < n && i < first + PG_ANSWERS; i++) {
        const int y = PG_TOP + 1 + i - first;
        put(x - 2, y, i == sel ? PG_CHECK : ' ', PG_GREEN);
        text_at(x, y, PG_X + PG_W - x, i == sel ? PG_GREEN : PG_GREY, ans[i]);
    }
}
