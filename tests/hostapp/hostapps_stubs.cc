// What the two host-application tests (test_hostapps.cc, test_hostzip.cc) answer for the parts of the host they do not link.
#include <stdio.h>
#include <string.h>
#include "host_core_flow_fileops.h"
#include "host_core_rows.h"
#include "hostapps.h"
#include "hostops.h"
#include "keyboard.h"

// the page helpers of host_core_flow.cc, which would bring the flash flows with it
void hp_page(HcPage *pg, int border, const char *title) { memset(pg, 0, sizeof(*pg)); pg->border = (uint8_t)border; pg->bar = -1; snprintf(pg->title, sizeof(pg->title), "%s", title); }
void hp_line(HcPage *pg, int i, int tone, const char *text) { snprintf(pg->line[i], sizeof(pg->line[i]), "%s", text); pg->lcol[i] = (uint8_t)tone; }
void hp_choice(HcPage *pg, const char *id, const char *label, int key)
{
    if (pg->nchoice < HC_CHOICES) {
        HcChoice &c = pg->choice[pg->nchoice++];
        snprintf(c.id, sizeof(c.id), "%s", id);
        snprintf(c.label, sizeof(c.label), "%s", label);
        c.key = key;
    }
}
void hp_ok(HcPage *pg, const char *label) { pg->nchoice = 0; hp_choice(pg, "ok", label, KEY_RETURN); }
void hp_yesno(HcPage *pg, const char *yes, int yes_key, const char *no) { pg->nchoice = 0; hp_choice(pg, "yes", yes, yes_key); hp_choice(pg, "no", no, KEY_ESCAPE); }
extern void (*hc_file_labels)(const char *, char *, int);
void (*hc_file_labels)(const char *, char *, int);
int (*hc_apps_state)(void);                          // T324 D16: host_core_rows.cc's and host_core_flow_fileops.cc's
uint32_t (*hc_apps_rev)(void);
const HcAppAdd *hc_app_add;
const HcAppsList *hc_apps_list;                       // T324 D17
static CoreCtx g_host_ctx;
CoreCtx *hostops_ctx(void) { return &g_host_ctx; }
// T324 D7: the host draws an application's screens with the base's ui.cc (hostui.cc); a test has a screen and draws nothing.
bool ui_available(void) { return true; }
void ui_menu_forget_rows(void) { }
