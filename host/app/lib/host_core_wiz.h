// The setup wizard (T294) as the core holds it: the flow (wizard.h, D3), the page in view, the data of the practical steps (picture D2, core folders, ROMs D5)
// and what RETURN does on them. The screen draws hc_wiz_view() when hc_wiz_rev() moved; every key is the wizard's while it is open (context HCX_WIZARD).
// The mark of the first start (D6) is the screen's (host.cfg, hostsetup.h): the core only opens and closes. No LVGL, no FreeRTOS.
// RAM: the flow, the cores, the picture step's and the ROM step's lists are one block of the heap while the wizard is open (hc_wiz_open / hc_wiz_close).
#ifndef HOST_HOSTCORE_WIZ_H
#define HOST_HOSTCORE_WIZ_H

#include <stdint.h>
#include "wizard.h"

struct HcWizEnv {
    CmFs *cm;                                                                // the cores (the listing, the records)
    FoFs *fo;                                                                // the files (the folders, the .cfg)
    int (*flow_load)(char *buf, int cap);                                    // WZ_FLOW_PATH: its length, -1 when there is none
    bool (*progress)(void *ctx, const char *what, int done, int total, const char *file);   // a scan step (the ROM step, the picture step); true: ESC
    void (*log)(const char *line);                                           // a console line, no newline; null: none
    // D7: a host.cfg choice item by its label (hostsetup.h hs_item_get / hs_item_set; set also makes the host's picture read its default again). Null: none.
    bool (*host_get)(const char *section, const char *item, char *out, int cap);
    bool (*host_set)(const char *section, const char *item, const char *label);
    void *ctx;
};
void hc_wiz_env(const HcWizEnv *e);

void hc_wiz_open(void);                    // reads the flow (the file, else the built-in one), page 1; its state is allocated here (RAM: nothing big is static)
void hc_wiz_close(void);                   // ... and freed here
bool hc_wiz_is_open(void);
uint32_t hc_wiz_rev(void);                 // moves with every change of what the page shows
void hc_wiz_key(int act);                  // HCA_WIZ_NEXT (RETURN), HCA_WIZ_BACK (LEFT), HCA_BACK (ESC ends), the cursor and page intents

#define HC_WIZ_ROWS 12                     // the most a page shows (720p: 11 under a text of two lines); each is 8 LVGL objects of the panel
enum { HCW_PIC_NONE = 0, HCW_PIC_OK, HCW_PIC_BAD };
struct HcWizRow {
    char a[72];                            // the row's text
    char b[56];                            // its second column ("" none)
    char cnt[6];                           // the ROM step: the missing count in the pictogram
    uint8_t pic;                           // HCW_PIC_*
    uint8_t tone;                          // HcTone of `a`
    bool sel;                              // the cursor is on it
};
struct HcWizView {
    char title[80];                        // "Setup 2/6 - Picture"
    const char *text;                      // the step's lines ('\n' between them)
    int nrows;                             // rows filled (at most the `rows` asked for)
    HcWizRow row[HC_WIZ_ROWS];
    int first, total;                      // the list's window: its first row, the rows the list has
    bool cursor;                           // the page has a cursor (ROMs, the picture's choices)
    char foot1[CM_MISS + 16];              // the ROM step: what the selected core misses; the folder step: the cores without folders (both within foot_chars)
    uint8_t foot1_tone;
    char foot2[CM_PATH + 16];              // the ROM step: its roms/ folder
    char note[160];                        // what the step before did, or why the built-in flow runs
    uint8_t note_tone;
    char keys[200];                        // the legend of the page
};
// What the page shows now; `rows`: the list rows the panel holds (the window follows the cursor); `foot_chars`: about how many characters the two lines of
// foot1 hold (0: no limit) - what is listed there is cut to it with "and N more" or "(or N other names)", so the screen's clip at two lines cuts nothing named.
void hc_wiz_view(HcWizView *v, int rows, int foot_chars);

#endif
