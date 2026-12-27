// T351: the pages of the first installer (D15: the look of docs/specs/T351-installer.petmate). Drawing only: no flash, no files, no keys. update_trx.cc fills the texts in;
// tests/updater/pages_dump.cc draws the same pages on the Mac. Rows 0-17 stay on every page (trx_screen.h), the six rows below them are the page's; a text starts in column 3 and
// ends before column 38, a longer one is cut with "..", so no name can break a page.
#ifndef TRXPAGES_H
#define TRXPAGES_H
#include <stdint.h>

#define PG_ROWS    6            // the page's own rows
#define PG_TOP     19
#define PG_X       3
#define PG_W       35
#define PG_ANSWERS 5            // answers seen at once; more of them scroll

#define PG_WHITE  1
#define PG_CYAN   3
#define PG_GREEN  5
#define PG_YELLOW 7
#define PG_DARK   11
#define PG_GREY   15

#define PG_CHECK  0x19          // tools/installer_screen.py SHAPES
#define PG_FULL   0x1A
#define PG_DITHER 0x1B
#define PG_TIP_A  0x80          // n pixels solid, the rest dithered
#define PG_TIP_B  0x88          // n pixels dithered, the rest empty

typedef void (*pg_cell_fn)(int x, int y, uint8_t code, uint8_t color);

void pg_init(pg_cell_fn cell, const char *line);        // line: "Installer 0.4.0"
void pg_frame(void);                                    // the whole screen: logo, line, step, bar, empty rows below
void pg_step(int step, int total);                      // 0 = no step number
void pg_bar(uint32_t done, uint32_t total);             // draws only what changed; never goes back
void pg_bar_reset(void);
void pg_clear(void);                                    // the six rows
void pg_row(int row, uint8_t color, const char *text);  // one row, the rest of it empty
void pg_right(int row, uint8_t color, const char *text);     // set right in the row, over what is there
void pg_head(uint8_t color, const char *text);
// a question: heading, up to four rows of text at the left, the answers at the right from row 1 on
void pg_question(const char *head, const char *const *text, int rows, const char *const *ans, int n, int sel);
// two answers side by side in one row, from column x on
void pg_pair(int row, int x, const char *const *ans, int n, int sel);

#endif
