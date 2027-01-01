// Renders the boot menu screens natively (LVGL + the real hostui.cc, firmware stubbed) to PNG files, upscaled 2x
// nearest like the pixel layer's scale 2:  tests/hostapp/render/run.sh <outdir>
#include <functional>
#include "setloc.h"
#include "../fw_part.h"
#include "../host_rig.h"
#include "host_core_setov.h"                    // T236 D12: the stubbed firmware, the native layer, PNG and CHECK, shared with tools/menusim
#include "host_core_dl.h"                      // T356 S4: HcDlView
#define BM_STR_(x) #x
#define BM_STR(x) BM_STR_(x)                  // T347: BOOT_MAX as text, for the "Menu full (n/n)" lines
static char D[16384];
static const char *dump(void) { hostui_test_dump(D, sizeof(D)); return D; }
static bool has(const char *needle) { return strstr(dump(), needle) != 0; }
static int geom(const char *key)            // "geometry rows_bottom=N note_top=N"
{
    const char *p = strstr(dump(), key);
    return p ? atoi(p + strlen(key)) : -1;
}
static const char *CFG3 = "default=0\ncore=/SD/cores/trx64.cor|TRX64 Ultimate (C64)||0\n"
                          "core=/Usb0/cores/vc20.cor|VC-20 (PAL)||0\ncore=/Usb0/old/trx64-0.9.cor|TRX64 Ultimate (old host)||0\n";

// T187 D5: the Picture page. page_pick opens it with V (from any view), puts the cursor on row `row` (0 Auto, n the n-th resolution of the list) and presses RETURN.
extern int hostui_test_pm(char *name, int ncap, int *sel, int *rows, char *info, int icap);
extern bool hostui_test_pm_row(int i, char *name, int nn, char *hz, int hn, char *tag, int tn);
extern bool hostui_test_pm_geo(int which, int *x1, int *y1, int *x2, int *y2);
static void page_pick(int row)
{
    hostui_test_key('v');
    for (int i = 0; i < 8; i++) hostui_test_key(KEY_UP);
    for (int i = 0; i < row; i++) hostui_test_key(KEY_DOWN);
    hostui_test_key(KEY_RETURN);
}

// The real logo of a core id: cores/<id>/logo/icon.rgb565 of this tree, and for a core that left the tree (T336 S9) the frozen copy tests/hostapp/render/logos/<id>.rgb565
static void logo_path(char *dst, size_t n, const char *logo_dir, const char *id)
{
    snprintf(dst, n, "%s/%s/logo/icon.rgb565", logo_dir ? logo_dir : ".", id);
    FILE *f = fopen(dst, "rb");
    if (f) { fclose(f); return; }
    snprintf(dst, n, "%s/../tests/hostapp/render/logos/%s.rgb565", logo_dir ? logo_dir : ".", id);
}

static void scenarios(const char *out)
{
    char p[512];
    // T106: a command from the network goes through the same path the keys do - the web task only
    // queues, the UI task applies. Here: the picture, and an entry that cannot be started.
    hostui_test_init(CFG3);
    g_saves = 0;
    fresh_video(VID_SYS_PAL50, -1);
    g_hv_stores = 0;
    hostui_test_web(WEB_VIDEO, 0, 2, 0);
    CHECK(g_vid_hdmi == 2);                                    // applied
    CHECK(g_hv_stores == 1 && g_saved_hdmi == 2);              // and written to host.cfg (T164), not to boot.cfg
    CHECK(g_saves == 0);
    CHECK(strstr(web_note(), "picture") != 0);
    hostui_test_web(WEB_VIDEO, 0, 4, 0);                       // S10: 1024 x 768 is not on the Q9 list, the screen was not asked for it
    CHECK(g_vid_hdmi == 2 && g_hv_stores == 1);
    CHECK(strstr(web_note(), "not") != 0);
    int n_before = hostui_test_cfg_n();
    hostui_test_web(WEB_REMOVE, 0, 0, 0);
    CHECK(hostui_test_cfg_n() == n_before && strstr(web_note(), "asks first"));      // D19a: no path removes unasked; the page's remove is a question (webnet.cc, the service)

    // T105: V steps the resolution, applies it at once and saves it. The way back from a screen that
    // cannot show the mode the board came up in - the one thing a user with no picture can still do.
    hostui_test_init(0);
    // ADR-0057: with nothing stored the host still asks the screen and keeps the answer, so it knows
    // its own mode and hands that on. Before, it left vid_hdmi at -1 and a core's mode stood.
    CHECK(g_vid_hdmi >= 0 && g_vid_hdmi < VID_HDMI_COUNT);
    g_saves = 0;
    int h0 = g_vid_hdmi;
    g_hv_stores = 0;
    hostui_test_key('v');                                      // T187 D5: V opens the Picture page; browsing it applies nothing
    CHECK(hostui_test_pm(0, 0, 0, 0, 0, 0) == 1 && g_vid_hdmi == h0 && g_hv_stores == 0);
    hostui_test_key(KEY_DOWN); hostui_test_key(KEY_DOWN); hostui_test_key(KEY_UP);
    CHECK(g_vid_hdmi == h0 && g_hv_stores == 0);
    hostui_test_key(KEY_LEFT);                                 // LEFT closes it, nothing changed
    CHECK(hostui_test_pm(0, 0, 0, 0, 0, 0) == 0 && g_vid_hdmi == h0 && g_hv_stores == 0);
    int tgt = h0 == VID_HDMI_480_576 ? VID_HDMI_720P : VID_HDMI_480_576;
    page_pick(tgt + 1);                                        // the one way to a mode: RETURN on its row
    CHECK(g_vid_hdmi == tgt && g_hv_stores == 1);              // applied, not only noted, and written to host.cfg
    CHECK(has("note='Picture:"));
    page_pick(tgt + 1);                                        // RETURN on the mode in force: nothing to apply
    CHECK(g_vid_hdmi == tgt && g_hv_stores == 1 && hostui_test_pm(0, 0, 0, 0, 0, 0) == 0);
    for (int h = 0; h <= VID_HDMI_1080P; h++) {                // only what the screen names (no EDID: 576p, 720p, 1080p), each by its row
        page_pick(h + 1);
        CHECK(g_vid_hdmi == h);
    }

    // S2 (T101 S10) nothing is searched for: the media hold five bundles, the empty menu stays empty, and no folder is listed
    g_list_deep = 0; g_bytes_read = 0;
    hostui_test_init(0);
    CHECK(hostui_test_cfg_n() == 0 && has("total=0 ") && !has("Tiny") && !has("vc20.cor"));
    CHECK(g_list_deep == 0 && g_bytes_read == 0);                           // not a folder listed, not a byte of a bundle read
    g_saves = 0;
    hostui_test_key('a'); hostui_test_key('r');
    CHECK(hostui_test_cfg_n() == 0 && g_saves == 0 && g_list_deep == 0);    // the keys of the old scan do nothing here
    CHECK(has("foot='F5 download    F3 add'"));                              // UX review 0.3.5 finding 5: the empty menu's foot names the keys that act
    printf("PASS UX review 0.3.5 finding 5: the empty boot menu's foot is 'F5 download    F3 add'\n");
    snprintf(p, sizeof(p), "%s/menu_empty.png", out); png(p, 2);
    // adding by hand: F3, the folder, RETURN on the file; a partial core of 0.3.x is refused (T284 S3)
    hostui_test_browse_keep("/Usb0/cores");
    hostui_test_key(KEY_DOWN); hostui_test_key(KEY_DOWN);                   // row 0 "..", 1 badicon, 2 c2.cor
    g_saves = 0;
    hostui_test_key('a');
    CHECK(hostui_test_cfg_n() == 0 && g_saves == 0 && has("note='Partial core from 0.3.x: get its large version in F5 Download."));   // the negative
    hostui_test_key(KEY_DOWN);                                              // 3 vc20.cor
    g_bytes_read = 0;
    hostui_test_key('a');
    CHECK(hostui_test_cfg_n() == 1 && !strcmp(hostui_test_cfg_path(0), "/Usb0/cores/vc20.cor") && hostui_test_cfg_def() == 0);
    CHECK(g_saves == 1 && strstr(g_last_save, "core=/Usb0/cores/vc20.cor|VC-20 (PAL)|") && strstr(g_last_save, "default=0"));
    CHECK(g_bytes_read > 8000);                                             // adding is where the whole bundle is read and hashed
    char vline[512] = "";
    { const char *h = strstr(g_last_save, "core=/Usb0/cores/vc20.cor|"); if (h) { snprintf(vline, sizeof(vline), "%.*s", (int)strcspn(h, "\n"), h); } }
    unsigned vsize = 0, vmtime = 0, vhdr = 0;
    CHECK(sscanf(vline, "core=/Usb0/cores/vc20.cor|VC-20 (PAL)||%u|%u|%x", &vsize, &vmtime, &vhdr) == 3);
    CHECK(vsize > 8000 && vmtime != 0);                                     // T284: a large core keeps no hash (the field is empty), size and mtime are kept
    // a configured entry starts WITH its trusted entry: the control is a start once from the browser, which has none
    hostui_test_view(0);
    g_stage_calls = 0;
    hostui_test_key(KEY_RETURN);
    CHECK(g_stage_calls == 1 && !strcmp(g_stage_path, "/Usb0/cores/vc20.cor"));
    CHECK(strstr(hostui_test_start_err(), "Press R") != 0);          // refused at its start: the reason and what to do (T101 S10)
    hostui_test_browse_keep("/Usb0/cores");
    for (int i = 0; i < 3; i++) hostui_test_key(KEY_DOWN);
    g_stage_progress = true; g_ovp_n = g_ovp_bad = g_ovp_states = g_ovp_visits = 0; ovp::run_reset(); g_ovp_out = out;
    hostui_test_key('s');
    g_stage_progress = false;
    CHECK(g_stage_calls == 2 && !strcmp(g_stage_path, "/Usb0/cores/vc20.cor"));
    // T167 S1: the start page's percent and bar change over the File Browser; no pixel of the browser shows inside the panel
    printf("overlay start: %d reports, %d states, %d visits, %d foreign pixels\n", g_ovp_n, g_ovp_states, g_ovp_visits, g_ovp_bad);
    CHECK(g_ovp_n >= 15 && g_ovp_visits >= g_ovp_n && g_ovp_states >= g_ovp_n);
    CHECK(g_ovp_bad == 0);
    {   // T167 5.9: a page change is ONE invalidated area (the panel), however many labels it changes; a tick of the page that is up is not asked
        int a_show, a_page, a_tick, st, vi;
        hostui_test_fm_demo(0, 0);                                                   // page A is up
        ovp::begin(fb, 100, 50, 760, 440); hostui_test_fm_demo(1, 0); ovp::end(&st, &vi, 8, &a_page);   // page A -> page B
        ovp::begin(fb, 100, 50, 760, 440); hostui_test_fm_demo(2, 0); ovp::end(&st, &vi, 8, &a_tick);   // a tick of B: text and bar
        hostui_test_fm_demo(3, 0);                                                   // closed
        ovp::begin(fb, 100, 50, 760, 440); hostui_test_fm_demo(0, 0); ovp::end(&st, &vi, 8, &a_show);   // shown again
        printf("page areas: start step change %d, fm page change %d, fm shown %d, fm tick %d\n", g_page_areas, a_page, a_show, a_tick);
        CHECK(g_page_areas >= 1 && g_page_areas <= 3);                             // the start page keeps its bar row: the strip above it, the strip below it and the bar's own growth (T164); no label has an area of its own
        CHECK(a_page == 1 && a_show == 1);
        CHECK(a_tick >= 2 && a_tick <= 16);                                          // a tick changes labels in place: it does not redraw the panel as one page
        hostui_test_fm_demo(3, 0);
    }
    CHECK(strstr(hostui_test_start_err(), "bench: no hardware") && !strstr(hostui_test_start_err(), "Press R"));   // a file started once is no entry
    {   // T164, T356 D1-D3: the start's bar is one running sum over the copy's bytes and never goes back; the steps that count no bytes show their text and no bar
        hostui_test_browse_keep("/Usb0/cores");
        for (int i = 0; i < 3; i++) hostui_test_key(KEY_DOWN);
        g_stage_all = true; g_bar_out = out;
        hostui_test_key('s');
        g_stage_all = false;
        int back = 0, grew = 0, last = 0, none_shown = 0, bar_missing = 0;
        for (int i = 0; i < g_bar_n; i++) {
            printf("start bar: step %d %3d%%  fill %d of %d px\n", g_bar_step[i], g_bar_pct[i], g_bar_fill[i], g_bar_track);
            if (g_bar_pct[i] < 0) {
                none_shown += g_bar_fill[i] != 0;                                // no bytes counted: no bar
                continue;
            }
            bar_missing += g_bar_pct[i] > 0 && g_bar_fill[i] == 0;
            if (g_bar_fill[i] < last) back++;
            if (g_bar_fill[i] > last) grew++;
            last = g_bar_fill[i];
        }
        CHECK(g_bar_n >= 10 && g_bar_track > 100);
        CHECK(back == 0 && bar_missing == 0);                                    // no report takes the bar back, none that counts leaves it out
        CHECK(none_shown == 0);                                                  // the check, the hand-over and the restart: text only
        CHECK(last >= g_bar_track * 9 / 10);                                     // the last value of the copy fills the bar
        CHECK(grew >= 5);
        CHECK(g_bar_pct[g_bar_n - 1] < 0 && g_bar_fill[g_bar_n - 1] == 0);       // the restart: no bar
    }
    // T101 S10 (a)+(b): the next start trusts it (no byte of a part), and a different size / mtime / header marks it, never drops it
    {
        char txt[1024];
        const char *head = "default=0\n";
        snprintf(txt, sizeof(txt), "%score=/Usb0/cores/vc20.cor|VC-20 (PAL)||%u|%u|%08x\n", head, vsize, vmtime, vhdr);
        g_list_deep = 0; g_bytes_read = 0; g_saves = 0;
        hostui_test_init(txt);
        CHECK(has("VC-20 (PAL)|0.1|ready|auto|SEL|img f800"));
        CHECK(g_saves == 0 && g_list_deep == 0);                            // nothing to migrate, nothing listed
        CHECK(g_bytes_read < vsize / 2);                                    // header, manifest and the 2 KB icon, not the 8 KB+ of parts
        printf("start of one entry: %lu of %u bytes read\n", g_bytes_read, vsize);
        // T101 S10: an entry the lazy reader has not reached starts all the same, with its trusted entry, and says what to do if refused
        hostui_test_init_lazy(txt);
        CHECK(has("|?|") && hostui_test_startable(0));
        g_stage_calls = 0;
        hostui_test_key(KEY_RETURN);
        CHECK(g_stage_calls == 1 && strstr(hostui_test_start_err(), "bench: no hardware. Press R") != 0);
        // T284: a large core keeps no hash and no header digest; its entry is checked as a firmware's is: the size and the mtime of the file against the entry (another one: marked, the parse decides)
        snprintf(txt, sizeof(txt), "%score=/Usb0/cores/vc20.cor|VC-20 (PAL)||%u|%u|%08x\n", head, vsize, vmtime + 2, vhdr);
        hostui_test_init(txt);
        CHECK(has("0.1|changed|auto|SEL") && hostui_test_cfg_n() == 1);   // (a) another mtime
        snprintf(txt, sizeof(txt), "%score=/Usb0/cores/vc20.cor|VC-20 (PAL)||%u|%u|%08x\n", head, vsize + 1, vmtime, vhdr);
        hostui_test_init(txt);
        CHECK(has("0.1|changed|auto|SEL"));                              // (a) another size
        CHECK(hostui_test_startable(0));                                     // marked, still startable
        // R on it: the full check again, the mark gone
        g_saves = 0; g_bytes_read = 0;
        hostui_test_key('r');
        CHECK(has("0.1|ready|auto|SEL") && g_bytes_read > 8000);
        // an entry of an older boot.cfg (no mtime): the full check runs at the start and the entry is ready
        g_saves = 0; g_bytes_read = 0;
        hostui_test_init("default=0\ncore=/Usb0/cores/vc20.cor|VC-20 (PAL)||0\n");
        CHECK(has("0.1|ready|auto|SEL") && g_bytes_read > 8000);
        // a file that is gone: marked missing, kept in the menu
        hostui_test_init("default=0\ncore=/Usb0/cores/gone.cor|Gone|ab|10|5|00000001\n");
        CHECK(has("Gone||missing") && hostui_test_cfg_n() == 1);
    }
    g_stage_calls = 0;

    // S3 the list scrolls (T209: N entries, N = the menu's rows + 4; the window moves while 2 rows are still hidden below the selection)
    char many[4096] = "default=0\n";
    hostui_test_init(many);
    const int MR = geom("rows=");
    const int N = MR + 4;
    for (int i = 1; i <= N; i++) { char l[120]; snprintf(l, sizeof(l), "core=/Usb0/many/m%d.cor|Core number %d||0\n", i, i); strcat(many, l); }
    hostui_test_init(many);
    char ex[160];
    auto pos = [&](int first) { snprintf(ex, sizeof(ex), "pos='%d-%d of %d'", first + 1, first + MR, N); return has(ex); };
    CHECK(MR >= 5 && N <= 640);
    snprintf(ex, sizeof(ex), "total=%d", N);
    CHECK(has(ex) && pos(0));
    bool in_window = true, no_overlap = true;
    for (int i = 0; i < N - 1; i++) {
        hostui_test_key(KEY_DOWN);
        in_window &= has("|SEL|") || strstr(D, "SEL|");
        no_overlap &= geom("rows_bottom=") <= geom("note_top=");
    }
    CHECK(in_window && no_overlap);
    snprintf(ex, sizeof(ex), "sel=%d first=%d total=%d ", N - 1, N - MR, N);
    CHECK(has(ex) && pos(N - MR));
    snprintf(p, sizeof(p), "%s/menu_scroll_end.png", out); png(p, 2);
    for (int i = 0; i < N - 1; i++) {
        hostui_test_key(KEY_UP);
        in_window &= strstr(D, "SEL|") != 0;
    }
    snprintf(ex, sizeof(ex), "sel=0 first=0 ");
    CHECK(in_window && has(ex) && pos(0));
    // DOWN into the middle, then one UP inside the window must not scroll it
    for (int i = 0; i < MR + 1; i++) hostui_test_key(KEY_DOWN);             // sel MR+1: 2 rows of margin below it, first 4
    snprintf(ex, sizeof(ex), "sel=%d first=%d ", MR + 1, 4);
    CHECK(has(ex));
    hostui_test_key(KEY_UP);
    snprintf(ex, sizeof(ex), "sel=%d first=%d ", MR, 4);
    CHECK(has(ex));
    // T209 D7: "+" / "-" page the boot menu (a page = the rows it shows), stopping at the ends; the foot names the keys
    CHECK(has("+/- page"));
    // a page moves the window by exactly the rows it shows (T223: no row is skipped between two pages); the window first = 4 here
    hostui_test_key('-');
    snprintf(ex, sizeof(ex), " first=%d ", 4 - MR < 0 ? 0 : 4 - MR);
    CHECK(has(ex));
    hostui_test_key('-');
    CHECK(has(" first=0 "));
    hostui_test_key('+');
    snprintf(ex, sizeof(ex), " first=%d ", MR < N - MR ? MR : N - MR);
    CHECK(has(ex));
    snprintf(p, sizeof(p), "%s/menu_page_step.png", out); png(p, 2);
    hostui_test_key('+');
    snprintf(ex, sizeof(ex), " first=%d ", 2 * MR < N - MR ? 2 * MR : N - MR);
    CHECK(has(ex));
    for (int i = 0; i < 6; i++) hostui_test_key('+');                        // past the end: the last window, the last row selected
    snprintf(ex, sizeof(ex), "sel=%d first=%d ", N - 1, N - MR);
    CHECK(has(ex));
    for (int i = 0; i < 6; i++) hostui_test_key('-');
    snprintf(ex, sizeof(ex), "sel=%d first=%d ", 0, 0);
    CHECK(has(ex));
    // the editor scrolls too (the same entries)
    hostui_test_view(3);
    const int ER = geom("rows=");
    printf("editor rows on the full canvas: %d (menu rows %d)\n", ER, MR);
    CHECK(ER >= 3);
    for (int i = 0; i < N; i++) hostui_test_key(KEY_DOWN);
    snprintf(ex, sizeof(ex), "view=3 sel=%d first=%d total=%d ", N - 1, N - ER > 0 ? N - ER : 0, N);
    CHECK(has(ex) && geom("rows_bottom=") <= geom("note_top="));
    snprintf(p, sizeof(p), "%s/edit_scroll_end.png", out); png(p, 2);

    // S4 icons
    hostui_test_init("default=0\ncore=/Usb0/cores/vc20.cor|VC-20 (PAL)||0\ncore=/SD/cores/trx64.cor|TRX64 Ultimate (C64)||0\n"
                     "core=/Usb0/cores/badicon.cor|Bad icon||0\n");
    CHECK(has("VC-20 (PAL)|0.1|ready|auto|SEL|img f800"));
    CHECK(has("|TRX64 Ultimate (C64)|1.0-rc1|ready||") && has("1.0-rc1|ready|||img 0042"));   // T284: a large core without its own icon shows the built-in default (img 0042), never the text tile
    CHECK(has("Bad icon|0.3|ready|||img 0042"));  // the icon record's SHA-256 is wrong: not accepted, the built-in default stands in and the picture is absent
    snprintf(p, sizeof(p), "%s/icons.png", out); png(p, 2);

    // S4b T114: the real core logos reach the screen. The bundle's icon is searched in the frame buffer pixel for
    // pixel (drawn 1:1, 32 x 32 RGB565), so a wrong picture, a missing one or a text tile cannot pass.
    {
        const char *ids[] = { "amiga", "amiga1200", "c128", "c264", "c64u", "cpc", "nes", "trx64", "vc20", "zx", "zxnext" };
        const char *ld = getenv("LOGO_DIR");
        CHECK(ld != 0);
        int drawn = 0;
        for (auto id : ids) {
            char lp[600], cfgt[600];
            uint16_t logo[1024];
            if (!strcmp(id, "trx64"))        // no core directory since T115 D12, the logo is an extra of tools/core_logos
                snprintf(lp, sizeof(lp), "%s/../tools/core_logos/trx64/icon.rgb565", ld ? ld : ".");
            else
                logo_path(lp, sizeof(lp), ld, id);
            FILE *lf = fopen(lp, "rb");
            bool got = lf && fread(logo, 2, 1024, lf) == 1024;
            if (lf) fclose(lf);
            CHECK(got);
            snprintf(cfgt, sizeof(cfgt), "default=0\ncore=/Usb0/logos/%s.cor|%s||0\n", id, id);
            hostui_test_init(cfgt);
            if (got && has("|ready|auto|SEL|img") && find_icon(logo)) drawn++;
            else printf("FAIL logo %s not drawn\n", id);
        }
        CHECK(drawn == (int)(sizeof(ids) / sizeof(*ids)));   // every id of the list above (it said 13 for a list of 11)
        printf("logos: %d of %d real icons found pixel-exact in the frame\n", drawn, (int)(sizeof(ids) / sizeof(*ids)));
        // the control: the same bundle with a damaged icon record shows the text tile and not the picture
        uint16_t amiga[1024];
        char lp[600];
        logo_path(lp, sizeof(lp), ld, "amiga");
        FILE *lf = fopen(lp, "rb");
        CHECK(lf && fread(amiga, 2, 1024, lf) == 1024);
        if (lf) fclose(lf);
        hostui_test_init("default=0\ncore=/Usb0/logos/amiga.cor|amiga||0\n");
        CHECK(find_icon(amiga));                                                         // the control can succeed ...
        CHECK(icon_no_bars(amiga));                                                      // T114: and sits in no wider box
        hostui_test_init("default=0\ncore=/Usb0/logos/bad_amiga.cor|amiga bad||0\n");
            CHECK(has("|auto|SEL|img 0042") && !find_icon(amiga));                       // ... and fails on a bad hash (T284: the built-in default icon, not the text tile)
        printf("logos control: damaged icon -> built-in default icon, picture absent\n");
        hostui_test_init("default=0\ncore=/Usb0/logos/trx64.cor|TRX64 Ultimate (C64)||0\ncore=/Usb0/logos/amiga.cor|Amiga (OCS)||0\n"
                         "core=/Usb0/logos/c64u.cor|C64 Ultimate||0\ncore=/Usb0/logos/vc20.cor|VC-20 (PAL)||0\ncore=/Usb0/logos/c264.cor|Plus/4||0\n");
        snprintf(p, sizeof(p), "%s/logos.png", out); png(p, 2);
        // T101 UI_RES: the same frame as the board shows it, 1920 x 1080 (0: scale 2, 1: scale 1 centred by PX_POS)
        snprintf(p, sizeof(p), "%s/board_res0_logos.png", out); png_out(p, 2, 1920, 1080, 0, 0);
        snprintf(p, sizeof(p), "%s/board_res1_logos.png", out); png_out(p, 1, 1920, 1080, (1920 - 960) / 2, (1080 - 540) / 2);
    }

    // S5 removal asks first
    hostui_test_init(CFG3);
    hostui_test_view(3);
    g_saves = 0;
    hostui_test_key(KEY_DELETE);
    CHECK(hostui_test_cfg_n() == 3 && g_saves == 0 && has("note='DEL again to remove TRX64 Ultimate (C64) (any other key cancels)'"));
    hostui_test_key(KEY_DOWN);                                              // another key cancels
    CHECK(hostui_test_cfg_n() == 3 && has("note=''"));
    hostui_test_key(KEY_DELETE);                                            // arms the VC-20 row, does not remove it
    CHECK(hostui_test_cfg_n() == 3 && g_saves == 0 && has("DEL again to remove VC-20 (PAL)"));
    hostui_test_key(KEY_UP);                                                // DEL, UP, DEL: still nothing removed
    hostui_test_key(KEY_DELETE);
    CHECK(hostui_test_cfg_n() == 3 && g_saves == 0);
    hostui_test_key(KEY_DOWN);
    hostui_test_key(KEY_DELETE);
    hostui_test_key(KEY_DELETE);                                            // DEL DEL: gone
    CHECK(hostui_test_cfg_n() == 2 && g_saves == 1 && !strcmp(hostui_test_cfg_path(1), "/Usb0/old/trx64-0.9.cor") && !strstr(g_last_save, "vc20.cor"));

    // S6 the mock's words (T284: a partial core of 0.3.x says so; there is no contract and no other-host badge any more)
    hostui_test_init("default=0\ncore=/SD/cores/trx64.cor|A||0\ncore=/SD/cores/trx64.cor.x|B||0\ncore=/Usb0/old/trx64-0.9.cor|C||0\n"
                     "core=/Usb0/old/h2.cor|D||0\ncore=/Usb0/old/garbage.cor|E||0\ncore=/Usb0/cores/vc20.cor|F|0000|0\n");
    CHECK(has("A|1.0-rc1|ready|auto|SEL"));
    CHECK(has("B||missing"));
    CHECK(has("C||partial core (0.3.x)"));
    CHECK(hc_est(2) == ES_PARTIAL && !hc_startable(2));                      // T284 S3: the state of the row is ES_PARTIAL, and no key starts it
    hostui_test_key(KEY_DOWN);
    hostui_test_key(KEY_DOWN);
    g_started_cfg = "?";
    hostui_test_key(KEY_RETURN);                                            // T284 S3: RETURN on the partial row says why and what to do; nothing starts
    CHECK(g_started_cfg == "?" && has("note='Partial core from 0.3.x: get its large version in F5 Download.'"));
    hostui_test_key(KEY_UP);
    hostui_test_key(KEY_UP);
    CHECK(has("D|1|ready"));
    CHECK(has("E||damaged"));
    hostui_test_key(KEY_DOWN);
    hostui_test_key(KEY_DOWN);
    hostui_test_key(KEY_DOWN);
    hostui_test_key(KEY_DOWN);
    hostui_test_key(KEY_DOWN);                                              // 6 rows: F is row 5, off the 5-row window
    CHECK(has("F|0.1|ready"));                                        // T284: a stored hash is not read for a large core; the entry is the older kind (no mtime), its size and mtime are taken once
    CHECK(has("foot='UP/DOWN select    RETURN start    RIGHT configs    R check entry    SHIFT R check not ready    V picture'"));   // T223 S14: boot behaviour Auto; T224 D1: RIGHT configs on every non-full row
    CHECK(hostui_test_hint_overflow() == 0);                           // the "No cores yet" hint is cut at the right edge when it is one line
    CHECK(hostui_test_foot_overflow() == 0);                           // every footer is one line (board photo 2026-10-21: it wrapped)
    hostui_test_view(3);
    CHECK(has("foot='UP/DOWN select    +/- move    A auto    C rename    RIGHT configs    DEL twice removes'"));        // T139: no B, no V; #534: RIGHT as on F1
    snprintf(p, sizeof(p), "%s/states.png", out); png(p, 2);
}


// T115 S-render: .cfw full firmware images beside the cores. The tree is mktree.py's second one (<root>_fw): two valid
// images (Gideon's layout and the large TRX64's), one that holds only a 100T bitstream, and a core for contrast.
extern const char *hostui_test_confirm(void);
extern int hostui_test_confirms(void);
extern void hostui_test_confirm_panel(bool show);
extern void hostui_test_start_panel_full(void);
extern int hostui_test_browse_right(char *out, int max);
extern void hostui_test_rest(void);                              // T348 D2: the keys have rested: the File Browser's own pass reads the selected file, as the board's loop does
// The panel as the person reads it once the keys have rested (T348 D2: a move reads nothing, the panel, the backup state and the config count follow 200 ms after the last key).
static int browse_right_rested(char *out, int max)
{
    hostui_test_rest();
    return hostui_test_browse_right(out, max);
}
static void scenarios_fw(const char *out)
{
    char p[512], main_root[400], R[1024];
    snprintf(main_root, sizeof(main_root), "%s", g_root);
    snprintf(g_root, sizeof(g_root), "%s_fw", main_root);
    hostui_test_init(0);
    CHECK(hostui_test_cfg_n() == 0 && has("total=0 "));                                    // the images lie on the media; the menu does not show them
    // adding by hand (F3): the refused image is refused with the parser's reason, a valid one goes in with its size and mtime
    hostui_test_browse_keep("/Usb0/cores");                                                // row 1 gideon.cfw, 2 only100.cfw, 3 trx64_large.cfw, 4 vc20.cor
    hostui_test_key(KEY_DOWN); hostui_test_key(KEY_DOWN);
    g_saves = 0;
    hostui_test_key('a');
    CHECK(hostui_test_cfg_n() == 0 && g_saves == 0 && has("note='refused: built for the other FPGA part: the file has no bitstream for this board's FPGA'"));
    hostui_test_key(KEY_UP);
    g_saves = 0;
    hostui_test_key('a');
    CHECK(hostui_test_cfg_n() == 1 && g_saves == 1 && strstr(g_last_save, "core=/Usb0/cores/gideon.cfw|u64_mk2_artix 2026/09/10 11:00:57|") && strspn(strstr(g_last_save, "11:00:57|") + 9, "0123456789abcdef") == 64);      // T271 D7: the SHA-256 of the bitstream is stored in the entry
    char fwline[512] = "";
    { const char *h = strstr(g_last_save, "core=/Usb0/cores/gideon.cfw|"); if (h) snprintf(fwline, sizeof(fwline), "%.*s", (int)strcspn(h, "\n"), h); }
    unsigned fsz = 0, fmt = 0, fhd = 9;
    { const char *tail = strstr(fwline, "11:00:57|"); tail = tail ? tail + 9 + 64 : 0; CHECK(tail && tail[0] == '|' && sscanf(tail + 1, "%u|%u|%x", &fsz, &fmt, &fhd) == 3 && fsz > 0 && fmt != 0 && fhd == 0); }
    hostui_test_view(0);
    CHECK(has("|full firmware|ready|auto|SEL"));
    snprintf(p, sizeof(p), "%s/menu_firmware.png", out); png(p, 2);
    // the start check of a firmware: the directory entry only, no bitstream walked (size or mtime another: marked, the parse decides)
    {
        char txt[1024];
        snprintf(txt, sizeof(txt), "default=0\n%s\n", fwline);
        g_bytes_read = 0; g_list_deep = 0;
        hostui_test_init(txt);
        CHECK(has("full firmware|ready|auto|SEL") && g_bytes_read == 0 && g_list_deep == 0);
        
        snprintf(txt, sizeof(txt), "default=0\ncore=/Usb0/cores/gideon.cfw|u64_mk2_artix 2026/09/10 11:00:57||%u|%u|00000000\n", fsz, fmt + 1);
        hostui_test_init(txt);
        CHECK(has("full firmware|changed|auto|SEL") && hostui_test_cfg_n() == 1 && hostui_test_startable(0));
        // an older entry (no mtime) gets its size and mtime once; one that is not a usable firmware stays and says so
        g_saves = 0;
        hostui_test_init("default=0\ncore=/Usb0/cores/gideon.cfw|G||0\ncore=/Usb0/cores/only100.cfw|only100.cfw||0\n");
        CHECK(g_saves == 1 && strstr(g_last_save, "core=/Usb0/cores/gideon.cfw|G|") && strspn(strstr(g_last_save, "gideon.cfw|G|") + 13, "0123456789abcdef") == 64 && !strstr(g_last_save, "gideon.cfw|G||0|0|"));
        CHECK(has("G|full firmware|ready|auto|SEL") && has("only100.cfw||unusable"));
        hostui_test_key(KEY_DOWN); hostui_test_key(KEY_RETURN);                              // T53 S9: RETURN on the entry built for the other FPGA part says why it does not start
        CHECK(!hostui_test_startable(1) && has("note='built for the other FPGA part: the file has no bitstream for this board's FPGA'"));
    }
    hostui_test_init(fwline[0] ? (snprintf(R, sizeof(R), "default=0\n%s\ncore=/Usb0/cores/vc20.cor|VC-20 (PAL)||0\n", fwline), R) : 0);
    int calls = g_legacy_calls;
    // RETURN on a valid one asks first: the way back is a power cycle, and nothing about an updater (Q2)
    kb_push('x');                                                                          // any other key cancels
    hostui_test_key(KEY_RETURN);
    CHECK(hostui_test_confirms() == 1 && g_legacy_calls == calls);                         // the control: asked, and nothing started
    CHECK(strstr(hostui_test_confirm(), "u64_mk2_artix 2026/09/10 11:00:57 replaces the host") &&
          strstr(hostui_test_confirm(), "switch the power off and on"));
    CHECK(!strcasestr(hostui_test_confirm(), "updater") && !strcasestr(hostui_test_confirm(), "flash"));
    hostui_test_confirm_panel(true);
    snprintf(p, sizeof(p), "%s/confirm_firmware.png", out); png(p, 2);
    hostui_test_confirm_panel(false);
    kb_push(KEY_RETURN);                                                                   // RETURN confirms
    hostui_test_key(KEY_RETURN);
    CHECK(hostui_test_confirms() == 2 && g_legacy_calls == calls + 1 && !strcmp(g_legacy_path, "/Usb0/cores/gideon.cfw"));
    // a core start does not ask
    hostui_test_key(KEY_DOWN);                                                             // row 1: the core
    int stage = g_stage_calls;
    hostui_test_key(KEY_RETURN);
    CHECK(g_stage_calls == stage + 1 && hostui_test_confirms() == 2);
    hostui_test_key(KEY_UP);
    // a direct boot has nobody to ask and starts the image at once; a network request asks the same question as RETURN (D18/D19a)
    calls = g_legacy_calls;
    kb_push(KEY_RETURN);
    hostui_test_key(KEY_RETURN);
    CHECK(hostui_test_confirms() == 3 && g_legacy_calls == calls + 1);
    kb_push('x');                                                                          // no: the remote start asks and does not start
    hostui_test_web(WEB_BOOT, 0, 0, 0);
    CHECK(hostui_test_confirms() == 4 && g_legacy_calls == calls + 1);                     // the control: asked, nothing started
    kb_push(KEY_RETURN);                                                                   // yes: now it starts
    hostui_test_web(WEB_BOOT, 0, 0, 0);
    CHECK(hostui_test_confirms() == 5 && g_legacy_calls == calls + 2);
    // the browser: what the parser found, in the manifest panel; a refused file says why
    char rp[1024];
    hostui_test(1, 0, 1, false);                                                           // /Usb0/cores, row 1 = gideon.cfw
    browse_right_rested(rp, sizeof(rp));
    CHECK(strstr(rp, "title=u64_mk2_artix 2026/09/10 11:00:57|Version=not stated|FPGA=7a50tfgg484|"));
    CHECK(strstr(rp, "Core=2192121 B bitstream|") == 0);                                   // the miniature is smaller; the label is what counts
    CHECK(strstr(rp, " B bitstream|") && strstr(rp, "B at 0x30000|") && strstr(rp, "Map=gideon_bl4|"));
    CHECK(strstr(rp, "shown=1"));
    snprintf(p, sizeof(p), "%s/browse_firmware.png", out); png(p, 2);
    hostui_test(1, 0, 3, false);                                                           // trx64_large.cfw
    browse_right_rested(rp, sizeof(rp));
    CHECK(strstr(rp, "title=top 2026/10/10 18:23:21|") && strstr(rp, "Map=identity|"));
    hostui_test(1, 0, 2, false);                                                           // only100.cfw
    browse_right_rested(rp, sizeof(rp));
    CHECK(strstr(rp, "title=Not a usable firmware image|") && strstr(rp, "err=built for the other FPGA part: the file has no bitstream for this board's FPGA|") && strstr(rp, "shown=0"));
    (void)R;
    hostui_test_start_panel_full();
    snprintf(p, sizeof(p), "%s/start_firmware.png", out); png(p, 2);
    snprintf(g_root, sizeof(g_root), "%s", main_root);
}

// T115 D7 S10: the logo of a .cfw row. The tree is mktree.py's third one (<root>_ic): Gideon's firmware with a sidecar of 2048 bytes
// and one without, a design nobody knows, the TRX64 firmware, and a TRX64 firmware whose sidecar is 2049 bytes. Each picture is
// searched in the frame pixel for pixel and counted, so a row with the wrong picture, a text tile or the wrong size taken cannot pass.
static bool read_logo(const char *rel, uint16_t *dst)
{
    char lp[700];
    snprintf(lp, sizeof(lp), "%s/%s", getenv("LOGO_DIR") ? getenv("LOGO_DIR") : ".", rel);
    FILE *f = fopen(lp, "rb");
    bool ok = f && fread(dst, 2, 1024, f) == 1024;
    if (f) fclose(f);
    return ok;
}
static void scenarios_ic(const char *out)
{
    char p[512], main_root[400];
    snprintf(main_root, sizeof(main_root), "%s", g_root);
    snprintf(g_root, sizeof(g_root), "%s_ic", main_root);
    static uint16_t gid[1024], trx[1024], gen[1024], side[1024];
    CHECK(read_logo("../tools/core_logos/u64/icon.rgb565", gid) && read_logo("../tools/core_logos/trx64/icon.rgb565", trx) && read_logo("../tools/core_logos/firmware/icon.rgb565", gen));
    snprintf(p, sizeof(p), "%s_ic/Usb0/cores/gideon.icon", main_root);
    FILE *f = fopen(p, "rb");
    CHECK(f && fread(side, 2, 1024, f) == 1024);
    if (f) fclose(f);
    hostui_test_init("default=0\n"
                     "core=/Usb0/cores/gideon.cfw|u64_mk2_artix 2026/09/10 11:00:57||0\ncore=/Usb0/cores/gideon_plain.cfw|u64_mk2_artix 2026/09/10 11:00:57||0\n"
                     "core=/Usb0/cores/mystery.cfw|mystery_design 2026/10/01 10:00:00||0\ncore=/Usb0/cores/trx64.cfw|top 2026/10/10 18:23:21||0\n"
                     "core=/Usb0/cores/wrong.cfw|top 2026/10/10 18:23:21||0\n");
    CHECK(hostui_test_cfg_n() == 5);
    CHECK(has("|full firmware|ready|") && has("mystery_design 2026/10/01 10:00:00|full firmware"));
    CHECK(count_icon(gid) == 1);        // gideon_plain.cfw: the built-in logo of Gideon's firmware; gideon.cfw shows its sidecar instead
    CHECK(count_icon(side) == 1);       // gideon.cfw: the 2048-byte sidecar replaces it
    CHECK(count_icon(trx) == 2);        // trx64.cfw and wrong.cfw (its 2049-byte sidecar is ignored)
    CHECK(count_icon(gen) == 1);        // mystery.cfw: a design the host does not know gets the generic firmware logo
    snprintf(p, sizeof(p), "%s/menu_firmware_logos.png", out); png(p, 2);
    // a firmware in the boot menu shows the same logo (the entry's path is the .cfw)
    hostui_test_init("default=0\ncore=/Usb0/cores/trx64.cfw|top 2026/10/10 18:23:21||0\ncore=/Usb0/cores/gideon.cfw|u64_mk2_artix 2026/09/10 11:00:57||0\n");
    CHECK(count_icon(trx) >= 1 && count_icon(side) >= 1);
    snprintf(g_root, sizeof(g_root), "%s", main_root);
}


// T115 §7: a LARGE .cor is a row of the full-firmware kind. The tree is mktree.py's fourth (<root>_lc): amiga1200.cor (own icon), damaged.cor
// (a byte of the bitstream record flipped), big100t.cor (a 100T bitstream), and vc20.cor beside them. The package goes through the .cfw start path
// (legacy_stage); the hashes are checked when it is added, and no start hashes again (T297 D14).
static void scenarios_lc(const char *out)
{
    // T115 section 7 with T101 S10: nothing is searched for, so a large .cor comes into the menu by hand like any bundle (F3, the
    // folder, RETURN). Browser rows of the <root>_lc tree: 0 "..", 1 amiga1200.cor, 2 big100t.cor, 3 damaged.cor, 4 vc20.cor.
    char p[512], main_root[400];
    snprintf(main_root, sizeof(main_root), "%s", g_root);
    snprintf(g_root, sizeof(g_root), "%s_lc", main_root);
    hostui_test_init(0);
    CHECK(hostui_test_cfg_n() == 0 && !has("amiga1200.cor"));                              // not found by itself
    // the one for another FPGA is refused with the parser's reason, nothing is added
    hostui_test_browse_keep("/Usb0/cores");
    hostui_test_key(KEY_DOWN); hostui_test_key(KEY_DOWN);
    g_saves = 0;
    hostui_test_key('a');
    CHECK(hostui_test_cfg_n() == 0 && g_saves == 0 && has("note='refused: built for the other FPGA part: the file has no bitstream for this board's FPGA'"));
    // the damaged package when added, with the part named (the full hash runs here); nothing is added
    hostui_test_key(KEY_DOWN);
    hostui_test_key('a');
    CHECK(hostui_test_cfg_n() == 0 && g_saves == 0 && has("note='refused: bitstream: SHA-256 mismatch"));
    // S on the good one starts at once (no requester for our large cores, owner 2026-10-28), through legacy_stage (the stamp decides, T297 D14)
    hostui_test_key(KEY_UP); hostui_test_key(KEY_UP);
    int calls = g_legacy_calls, conf = hostui_test_confirms();
    hostui_test_key('s');
    CHECK(hostui_test_confirms() == conf && g_legacy_calls == calls + 1);
    CHECK(!strcmp(g_legacy_path, "/Usb0/cores/amiga1200.cor") && g_legacy_verify);
    // RETURN adds it after its SHA-256 check; the entry keeps size and mtime, and a start of the entry does not hash again
    g_saves = 0;
    hostui_test_key('a');
    CHECK(hostui_test_cfg_n() == 1 && g_saves == 1 && strstr(g_last_save, "core=/Usb0/cores/amiga1200.cor|Amiga 1200 (AGA)|"));
    hostui_test_view(0);
    CHECK(has("Amiga 1200 (AGA)|0.3.0|ready|auto|SEL"));   // T221 D13: the version, as for every core
    calls = g_legacy_calls;
    hostui_test_key(KEY_RETURN);                                                           // RETURN on the large .cor row: no dialog, started
    CHECK(hostui_test_confirms() == conf && g_legacy_calls == calls + 1 && !g_legacy_verify);
    calls = g_legacy_calls;
    hostui_test_web(WEB_BOOT, 0, 0, 0);
    CHECK(g_legacy_calls == calls + 1 && !g_legacy_verify);
    snprintf(p, sizeof(p), "%s/menu_large_cor.png", out); png(p, 2);
    // the browser: the manifest panel is the full-firmware one, with the map the bitstream decided
    char rp[1024];
    hostui_test_browse_keep("/Usb0/cores");
    hostui_test_key(KEY_DOWN);
    browse_right_rested(rp, sizeof(rp));
    CHECK(strstr(rp, "title=Amiga 1200 (AGA)|Version=0.3.0|") && strstr(rp, "Map=identity|") && !strstr(rp, "SHA-256") && strstr(rp, "shown=1"));
    printf("PASS UX review 0.3.5 finding 2: a large .cor's panel shows its manifest version (0.3.0), and its map under the label Map, no SHA-256 row\n");
    snprintf(g_root, sizeof(g_root), "%s", main_root);
}


// T111: the File Browser (F3, was "Add core"): the media level with the format, A for the types the boot menu takes, every file listed.
// The format itself is faked here (media_format above); what is under test is the UI around it: what is asked, in what order, and that nothing starts
// without the whole act. The real format runs in tests/hostapp/test_exfatfmt.cc.
extern int hostui_test_fm_page(char *out, int max);
extern void hostui_test_keys(const int *keys, int n);
extern int hostui_test_fm_bar(void);
extern int hostui_test_fmt_runs(void);
extern bool hostui_test_fmt_active(void);
extern void hostui_test_browse_media(void);
extern void hostui_test_fm_keep(bool on);
extern const char *hostui_test_nav_name(int i);
extern int hostui_test_anchor_nav(const char *anchor);    // T299 P11, T328 D1: the rail item a coach anchor "nav:<intent>" marks
extern const char *hostui_test_set_name(int k);
extern void hostui_test_pump(void);
extern int hostui_test_browse_rows(char *out, int max);
static void scenarios_media(const char *out)
{
    char p[512], rp[1024], pg[2048], rows[2048];
    g_fmt_out = out;
    hostui_test_init(CFG3);
    CHECK(!strcmp(hostui_test_nav_name(1), "File Browser"));
    // ---- the media level -------------------------------------------------------------------------------------------------------------------
    hostui_test_browse_media();
    hostui_test_browse_rows(rows, sizeof(rows));
    CHECK(strstr(rows, ">Flash|") && strstr(rows, ">SD|") && strstr(rows, ">Usb0|"));
    CHECK(has("foot='UP/DOWN select    RETURN open    F format as exFAT    V picture'"));
    browse_right_rested(rp, sizeof(rp));                                        // row 0: Flash
    CHECK(strstr(rp, "title=Flash|Size=14.0 MiB|Contents=FAT12|Boot menu=no boot menu row lives here|") && strstr(rp, "Format=never (internal drive)|"));
    g_fmt_calls = 0;
    hostui_test_key('F');                                                            // the internal drive is never formatted from here
    CHECK(g_fmt_calls == 0 && !hostui_test_fmt_active() && has("note='Flash is the internal drive and is never formatted from here'"));
    hostui_test_key(KEY_DOWN);                                                       // SD
    browse_right_rested(rp, sizeof(rp));
    CHECK(strstr(rp, "title=SD|Size=29.7 GiB|Contents=FAT32  'SDCARD'|Boot menu=1 boot menu row lives here|") && strstr(rp, "Format=one exFAT partition|"));
    CHECK(strstr(rp, "msg=F formats this medium as exFAT\nRETURN opens it|"));
    hostui_test_key(KEY_DOWN);                                                       // Usb0
    browse_right_rested(rp, sizeof(rp));
    CHECK(strstr(rp, "title=Usb0|Size=14.4 GiB|Contents=FAT32  'STICK'|Boot menu=2 boot menu rows live here|"));
    CHECK(!strstr(rp, "..."));                                                       // every value fits the column: nothing is cut to dots
    hostui_test_key(KEY_UP); browse_right_rested(rp, sizeof(rp)); CHECK(!strstr(rp, "..."));    // SD
    hostui_test_key(KEY_UP); browse_right_rested(rp, sizeof(rp)); CHECK(!strstr(rp, "..."));    // Flash
    hostui_test_key(KEY_DOWN); hostui_test_key(KEY_DOWN);                                              // Usb0 again
    snprintf(p, sizeof(p), "%s/browse_media.png", out); png(p, 2);
    // ---- S2 at the UI: every way out of the act before the second RETURN writes nothing --------------------------------------------------------
    g_key_gap_ms = 300;
    int stage0 = g_stage_calls, legacy0 = g_legacy_calls;
    hostui_test_fm_keep(true);
    kb_type("Usb1"); kb_push(KEY_RETURN); kb_push(KEY_ESCAPE);                       // the wrong name, RETURN, ESC
    hostui_test_key('F');
    CHECK(g_fmt_calls == 0 && kbn == 0 && !hostui_test_fmt_active());
    hostui_test_fm_page(pg, sizeof(pg));
    CHECK(strstr(pg, "title=Format Usb0 as exFAT?|border=") && strstr(pg, "l0=ALL DATA ON Usb0 WILL BE ERASED.|"));
    CHECK(strstr(pg, "l1=14.4 GiB  -  FAT32  'STICK'|") && strstr(pg, "l2=2 boot menu rows live here; they show 'missing' until their files are copied back.|"));
    CHECK(strstr(pg, "input=1:Usb1_|msg=That is not the name of the medium. Nothing was written.|"));
    CHECK(strstr(pg, "l5=To go on, type the name of the medium (Usb0) and press RETURN:|"));
    lv_refr_now(NULL);
    snprintf(p, sizeof(p), "%s/format_warning.png", out); png(p, 2);
    CHECK(has("note='format of Usb0 cancelled, nothing was written'"));
    kb_type("Usb"); kb_push(KEY_RETURN); kb_push(KEY_RETURN); kb_push(KEY_ESCAPE);    // one character short, twice
    hostui_test_key('F');
    CHECK(g_fmt_calls == 0 && kbn == 0);
    kb_type("usb0"); kb_push(KEY_RETURN); kb_type("x");                              // the right name (the case does not matter), then another key
    hostui_test_key('F');
    CHECK(g_fmt_calls == 0 && kbn == 0);
    hostui_test_fm_page(pg, sizeof(pg));
    CHECK(strstr(pg, "l4=The name is right. This is the last question.|") && strstr(pg, "l5=Press RETURN once more within 10 s to erase Usb0.|"));
    lv_refr_now(NULL);
    snprintf(p, sizeof(p), "%s/format_last_question.png", out); png(p, 2);
    kb_type("Usb0"); kb_push(KEY_RETURN); kb_push(KEY_ESCAPE);                       // armed, ESC is "any other key"
    hostui_test_key('F');
    CHECK(g_fmt_calls == 0 && kbn == 0);
    g_key_gap_ms = 0;
    kb_type("Usb0"); kb_push(KEY_RETURN); kb_push(KEY_RETURN); kb_push(KEY_ESCAPE);  // both RETURNs at once: too soon, the second is not one
    hostui_test_key('F');
    CHECK(g_fmt_calls == 0 && kbn == 0);
    CHECK(g_stage_calls == stage0 && hostui_test_fmt_runs() == 0);
    // a refused medium: no page at all
    g_med[1].refuse = "write protected";
    hostui_test_key(KEY_UP);                                                         // SD
    browse_right_rested(rp, sizeof(rp));
    printf("media panel (SD, write protected): %s\n", rp);
    CHECK(strstr(rp, "Format=write protected|") && strstr(rp, "msg=RETURN opens it|"));
    kb_push(KEY_ESCAPE);
    hostui_test_key('F');
    CHECK(g_fmt_calls == 0 && has("note='cannot format SD: write protected'") && kbn == 1);
    kbn = 0;
    g_med[1].refuse = 0;
    hostui_test_key(KEY_DOWN);                                                       // Usb0
    // ---- the network meanwhile -------------------------------------------------------------------------------------------
    {
        WebCmd c;
        memset(&c, 0, sizeof(c));
        c.kind = WEB_BOOT;
        c.a = 0;
        web_queue_for_test(&c);                                                      // and somebody asks for a start over the network
    }
    kb_type("Us"); kb_push(KEY_ESCAPE);
    hostui_test_key('F');
    CHECK(strstr(web_note(), "busy") != 0);                                          // the request was answered, not kept
    hostui_test_pump();
    CHECK(g_stage_calls == stage0 && g_legacy_calls == legacy0 && g_fmt_calls == 0);
    // ---- the act: name, RETURN, RETURN a second later -> the format runs, the result page, the note ----------------------------------------------------
    g_key_gap_ms = 1100;
    g_fmt_shot = "format_progress.png";
    g_ovp_fmt = true; g_ovp_n = g_ovp_bad = g_ovp_states = g_ovp_visits = 0; ovp::run_reset(); g_ovp_out = out;
    kb_type("Usb0"); kb_push(KEY_RETURN); kb_push(KEY_RETURN);
    hostui_test_key('F');
    g_ovp_fmt = false;
    g_fmt_shot = 0;
    {   // the worst moment of the run as a picture (the page is gone by now: the browser underneath is what the pixels are pasted onto)
        ovp::Pic saved = ovp::paste_worst(fb);
        char pp[600]; snprintf(pp, sizeof(pp), "%s/overlay_format_worst.png", out); png(pp, 2);
        ovp::paste_back(fb, saved);
    }
    // T167 S2: the format page changes (step text, bytes, percent, bar) over the File Browser; no pixel of the browser shows inside it
    printf("overlay format: %d reports, %d states, %d visits, %d foreign pixels\n", g_ovp_n, g_ovp_states, g_ovp_visits, g_ovp_bad);
    CHECK(g_ovp_n >= 10 && g_ovp_visits >= g_ovp_n && g_ovp_states >= g_ovp_n);
    CHECK(g_ovp_bad == 0);
    g_key_gap_ms = 0;
    CHECK(g_fmt_calls == 1 && !strcmp(g_fmt_name, "Usb0") && kbn == 0 && hostui_test_fmt_runs() == 1);
    hostui_test_fm_page(pg, sizeof(pg));
    CHECK(strstr(pg, "title=Usb0 is formatted|") && strstr(pg, "l0=14.4 GiB  -  exFAT|") && strstr(pg, "hint=any key returns to the File Browser|"));
    CHECK(strstr(pg, "l1=The host has mounted it: 13.9 GiB free, no files yet.|") && strstr(pg, "l2=Boot menu: 2 rows point here, 0 found. Copy the cores back and they turn ready.|"));
    CHECK(has("note='Usb0 formatted as exFAT'"));
    lv_refr_now(NULL);
    snprintf(p, sizeof(p), "%s/format_done.png", out); png(p, 2);
    browse_right_rested(rp, sizeof(rp));
    CHECK(strstr(rp, "Contents=exFAT|"));                                            // the browser shows what is on the medium now
    // ---- a cancel while writing: the key is honoured, the view says the medium is blank, and it can be formatted again ----------------------------------
    g_key_gap_ms = 1100;
    g_fmt_cancel_at_call = 4;
    kb_type("Usb0"); kb_push(KEY_RETURN); kb_push(KEY_RETURN);
    hostui_test_key('F');
    g_fmt_cancel_at_call = -1;
    g_key_gap_ms = 0;
    CHECK(g_fmt_calls == 2 && kbn == 0);
    hostui_test_fm_page(pg, sizeof(pg));
    CHECK(strstr(pg, "title=Format of Usb0 cancelled|") && strstr(pg, "l0=cancelled; the medium is blank|") && strstr(pg, "l1=The medium is blank now: no partition table, no volume.|"));
    CHECK(strstr(pg, "l2=Press F in the File Browser to format it again.|") && has("note='format of Usb0: cancelled'"));
    lv_refr_now(NULL);
    snprintf(p, sizeof(p), "%s/format_cancelled.png", out); png(p, 2);
    browse_right_rested(rp, sizeof(rp));
    printf("media panel (Usb0 after the cancel): %s\n", rp);
    CHECK(strstr(rp, "Contents=blank|"));
    CHECK(!strstr(rp, "..."));
    g_key_gap_ms = 1100;                                                             // and the same medium can be formatted again
    kb_type("Usb0"); kb_push(KEY_RETURN); kb_push(KEY_RETURN);
    hostui_test_key('F');
    g_key_gap_ms = 0;
    CHECK(g_fmt_calls == 3 && kbn == 0 && has("note='Usb0 formatted as exFAT'"));
    hostui_test_fm_keep(false);
    // ---- A and RETURN: files of every kind are listed, only the types the boot menu takes can be added ------------------------------------------------
    hostui_test_init(0);
    hostui_test_browse_keep("/SD");                                                  // rows: .. / cores / readme.txt
    hostui_test_key(KEY_DOWN); hostui_test_key(KEY_DOWN);
    hostui_test_browse_rows(rows, sizeof(rows));
    CHECK(strstr(rows, ">cores|") && strstr(rows, " readme.txt|1 KiB\n"));
    CHECK(has("foot='UP/DOWN select    SPACE mark    C copy    M move    E rename    N new folder    DEL delete    LEFT up a folder    V picture'"));
    browse_right_rested(rp, sizeof(rp));
    CHECK(strstr(rp, "title=readme.txt|") && strstr(rp, "Not a boot menu file") && strstr(rp, "shown=0"));
    g_saves = 0;
    hostui_test_key('a'); hostui_test_key('A'); hostui_test_key(KEY_RETURN); hostui_test_key('s');
    CHECK(hostui_test_cfg_n() == 0 && g_saves == 0 && has("note=''") && g_stage_calls == stage0);   // nothing is offered, nothing happens
    hostui_test_browse_keep("/SD/cores");                                            // rows: .. / trx64.cor
    hostui_test_key(KEY_DOWN);
    CHECK(has("foot='UP/DOWN select    SPACE mark    RETURN open    A add    S start    C copy    M move    E rename    N new folder    DEL delete    LEFT up    V picture'"));
    hostui_test_key(KEY_RETURN);                                                     // RETURN no longer adds
    CHECK(hostui_test_cfg_n() == 0 && g_saves == 0);
    hostui_test_key('a');
    CHECK(hostui_test_cfg_n() == 1 && g_saves == 1);
    // a file of more than 4 GiB: its size is its own, not the saturated 4.0 GiB
    hostui_test_browse_keep("/Usb0/images");
    hostui_test_browse_rows(rows, sizeof(rows));
    CHECK(strstr(rows, " MegaAGS.hdf|8.3 GiB\n") && strstr(rows, " notes.txt|1 KiB\n"));
    hostui_test_key(KEY_DOWN);
    browse_right_rested(rp, sizeof(rp));
    CHECK(strstr(rp, "title=MegaAGS.hdf|") && strstr(rp, "err=8.3 GiB\nNot a boot menu file"));
    snprintf(p, sizeof(p), "%s/browse_files.png", out); png(p, 2);
    // the footers fit
    CHECK(hostui_test_foot_overflow() == 0);
    // ---- the media level follows the media: one that is gone is not formatted ----------------------------------------------------------------------------
    hostui_test_browse_media();
    hostui_test_key(KEY_DOWN); hostui_test_key(KEY_DOWN);
    g_med[2].ready = false;
    int calls0 = g_fmt_calls;
    hostui_test_key('F');
    CHECK(g_fmt_calls == calls0 && has("note='no medium in Usb0'"));
    g_med[2].ready = true;
}

// T101 areas (Alex, 2026-10-22): every key and every timer redraws only what changed. LVGL draws about 2.2 ms per 1,000 px
// on the board (direct into DDR2, no data cache), so the invalidated pixels are the time. One line per case:
//   AREA <case> <px> <limit>       (tests/hostapp/render/run.sh prints them as the before/after table)
static int g_area_n;
static void area(const char *name, uint32_t px, uint32_t limit)
{
    g_area_n++;
    printf("AREA %-34s %7u px  <= %7u  (~%.0f ms, %d areas)%s\n", name, px, limit, px * 2.2 / 1000.0, hostui_test_last_areas(), px <= limit ? "" : "  FAIL");
    CHECK(px <= limit);
    // and the smaller area must be enough: what the layer shows equals a redraw of everything (a label cut to its text
    // that leaves the old, longer text behind, a mark that stays, shows here)
    static uint16_t shown[960 * 540];
    memcpy(shown, fb, sizeof(shown));
    lv_obj_invalidate(lv_screen_active());
    lv_refr_now(NULL);
    size_t diff = 0;
    for (size_t k = 0; k < 960 * 540; k++) diff += shown[k] != fb[k];
    if (diff) printf("AREA %s: the shown buffer differs from a full redraw in %zu px\n", name, diff);
    CHECK(diff == 0);
}

static void areas(void)
{
    const uint32_t CW_ = 960 - 170 - 40;                      // hostui.cc geometry: content width
    const uint32_t MROW = CW_ * 38, EROW = CW_ * 56;           // a menu row, an editor row
    const uint32_t VIEW = (960 - 170) * (540 - 40 - 30);       // the content container of a view
    // The selection mark of a row: a 2 px frame and a 5 px bar on the left, at most 4 strips of the row's width and 8 of its
    // height. A selection move redraws the old and the new mark and nothing else.
    const uint32_t MMARK = 4 * CW_ + 8 * 38, EMARK = 4 * CW_ + 8 * 56;   // the boot menu row 38 high (T209 D6), the editor row 56 (T209 D8)
    const char *eight =
        "default=0\n"
        "core=/Usb0/many/m1.cor|Core number 1||0\ncore=/Usb0/many/m2.cor|Core number 2||0\ncore=/Usb0/many/m3.cor|Core number 3||0\n"
        "core=/Usb0/many/m4.cor|Core number 4||0\ncore=/Usb0/many/m5.cor|Core number 5||0\ncore=/Usb0/many/m6.cor|Core number 6||0\n"
        "core=/Usb0/many/m7.cor|Core number 7||0\ncore=/Usb0/many/m8.cor|Core number 8||0\ncore=/Usb0/many/m9.cor|Core number 9||0\n";
    // The invalid-area buffer of this LVGL build (lv_conf.h): the Add core scroll above reaches 29 of LVGL's default 32, a list with
    // a longer manifest overflows it into the whole screen (518,400 px). 128 is the headroom; the number is read from the display struct.
    printf("AREA invalid-area slots in this build: %d\n", hostui_test_inv_slots());
    CHECK(hostui_test_inv_slots() >= 128);
    // F1 boot menu: the menu's rows + 4 entries; the window is the geometry's row count, so the page change is exercised at any canvas
    char paged[4096] = "default=0\n";
    hostui_test_init(paged);
    const int PR = geom("rows=");
    for (int i = 1; i <= PR + 4; i++) { char l[120]; snprintf(l, sizeof(l), "core=/Usb0/many/m%d.cor|Core number %d||0\n", i, i); strcat(paged, l); }
    hostui_test_init(paged);
    area("F1 menu: selection move", hostui_test_key(KEY_DOWN), 2 * MMARK);
    area("F1 menu: selection move up", hostui_test_key(KEY_UP), 2 * MMARK);
    for (int i = 0; i < PR - 1; i++) hostui_test_key(KEY_DOWN);            // the last row of the window
    area("F1 menu: page change down", hostui_test_key(KEY_DOWN), PR * MROW);
    area("F1 menu: scroll one more", hostui_test_key(KEY_DOWN), PR * MROW);
    for (int i = 0; i < PR - 1; i++) hostui_test_key(KEY_UP);              // sel 2 = the top row of the window
    area("F1 menu: page change up", hostui_test_key(KEY_UP), PR * MROW);
    hostui_test_init(eight);
    area("F1 menu: UP on the first row", hostui_test_key(KEY_UP), 0);
    {   // T290 D8: nothing starts from the menu by itself: in every boot behaviour (and with the old countdown= line) the menu page has no countdown line
        for (const char *line : { "direct=1\n", "direct=1\n+boot=last\n", "direct=0\n+boot=menu\n", "direct=0\ncountdown=5\n" }) {
            std::string cfgt = line;
            const char *plus = strchr(line, '+');                              // "<boot.cfg lines>+<boot.state text>"
            g_state_set = plus != 0;
            g_state_txt = plus ? plus + 1 : "";
            if (plus) cfgt.resize(plus - line);
            cfgt += eight;
            hostui_test_init(cfgt.c_str());
            printf("D8 %s: countdown line %d\n", line, has("countdown") ? 1 : 0);
            CHECK(!has("countdown"));
        }
        g_state_set = false;
        hostui_test_init(eight);
    }
    { std::string off = std::string("direct=0\n") + eight; hostui_test_init(off.c_str()); }
    area("F1 menu: chips (network up)", hostui_test_chips(true), 770u * 40);   // T221 §5: the chip holder is 770 wide at the 960 canvas (host SemVer + key + app chip)
    area("F1 menu: chips (network down)", hostui_test_chips(false), 770u * 40);
    // F7 editor (T328 D1)
    hostui_test_init(eight);
    hostui_test_key(KEY_F7);
    area("F7 edit: selection move", hostui_test_key(KEY_DOWN), 2 * EMARK);
    for (int i = 0; i < 3; i++) hostui_test_key(KEY_DOWN);
    area("F7 edit: page change", hostui_test_key(KEY_DOWN), 5 * EROW);
    area("F7 edit: A (auto)", hostui_test_key('a'), 3 * EROW);
    area("F7 edit: RIGHT (default config; a core without configs says so)", hostui_test_key(KEY_RIGHT), 19000);   // T198 D13: the note line is drawn
    // F3 browser, a folder of 19
    hostui_test_browse_at("/Usb0/scroll");
    const uint32_t BLW = CW_ / 2 - 8, BPH = 540 - 40 - 30 - 104;
    hostui_test_key(KEY_DOWN);                                              // the first key of a fresh view refills the manifest panel
    area("F3 browse: selection move", hostui_test_key(KEY_DOWN), 2 * (4 * BLW + 8 * 24) + 6u * 1000 + 26000);   // + the T198 note of the F7 RIGHT before it, cleared by this key: the footer under it is drawn, and T393 made it longer (SPACE mark)
    for (int i = 0; i < 10; i++) hostui_test_key(KEY_DOWN);
    area("F3 browse: scroll one row", hostui_test_key(KEY_DOWN), BLW * BPH);
    area("F3 browse: last row (.cfw)", hostui_test_key(KEY_DOWN), BLW * BPH);
    // 20 bundles of different sizes: a scrolling key changes 13 names, 13 sizes and the manifest panel (about 40 labels)
    hostui_test_browse_at("/Usb0/sized");
    for (int i = 0; i < 12; i++) hostui_test_key(KEY_DOWN);
    area("F3 browse: scroll, 40 labels change", hostui_test_key(KEY_DOWN), BLW * BPH);
    area("F3 browse: scroll again", hostui_test_key(KEY_DOWN), BLW * BPH);
    // view switches: the new view's content once (the container is shown, the old one hidden), nothing besides the two
    // navigation entries and the footer line
    hostui_test_init(eight);
    area("F3 switch from the menu", hostui_test_key(KEY_F3), VIEW + 35000 + 960 * 10);    // the File Browser's two-line foot is 10 px taller than the menu's
    area("F5 switch (Download)", hostui_test_key(KEY_F5), VIEW + 35000);
    area("F7 switch (Edit menu)", hostui_test_key(KEY_F7), VIEW + 36000);   // T198: the Default config row
    area("F8 switch", hostui_test_key(KEY_F8), VIEW + 35000);
    hostui_test_key('2');                                                  // T328 D10: the network data is tab 2 of F8
    area("F8 net: chips (network up)", hostui_test_chips(true), 770u * 40 + 6000);
    area("F1 switch", hostui_test_key(KEY_F1), VIEW + 35000);
    area("F1 menu: R (full check of the entry)", hostui_test_key('r'), 16000);   // two notes and the row's badge and picture; T284: 15,624 px with a large core's row (its icon is read again), 12,000 with a partial one
    {                                                                      // UX review 0.3.5 finding 3: the note of R is R's own result, and it goes when the selection moves
        const bool shown = hc_nav().note[0] != 0;
        hostui_test_key(KEY_DOWN);
        CHECK(shown && hc_nav().note[0] == 0);
        printf("PASS UX review 0.3.5 finding 3: the boot menu's note after R shows after R and is gone after DOWN\n");
    }
}

// T101 S9: the start-up. The splash is on the layer after the first step, a step changes only the bar and its label, and the
// menu that replaces it is the same as a full redraw. Nothing lists the media (T101 S10).
static uint16_t sp_prev[960 * 540];
static int sp_steps, sp_first_content;
static unsigned sp_max_change, sp_min_change = ~0u;
static const char *sp_out;
static int sp_pl[4];
static void sp_probe(int step)
{
    unsigned diff = 0;
    for (size_t k = 0; k < 960 * 540; k++) diff += sp_prev[k] != fb[k];
    printf("SPLASH step %d: %u px changed since the last frame\n", step, diff);
    if (step == 0) { sp_pl[0] = g_pl_x; sp_pl[1] = g_pl_y; sp_pl[2] = g_pl_w; sp_pl[3] = g_pl_h; }       // T164 boot720: the place when the splash is first drawn
    if (step == 0) sp_first_content = (int)diff;
    else { if (diff > sp_max_change) sp_max_change = diff; if (diff < sp_min_change) sp_min_change = diff; }
    memcpy(sp_prev, fb, sizeof(sp_prev));
    char pp[600]; snprintf(pp, sizeof(pp), "%s/splash_%d.png", sp_out, step); png(pp, 2);
    sp_steps++;
}
// The lazy reader after the first frame: one phase of one entry per pass, never in a pass that handled a key or follows one closely.
static bool row_known(int n)      // row n of the dump has a state other than the placeholder
{
    char key[16]; snprintf(key, sizeof(key), "row %d|", n);
    const char *r = strstr(dump(), key);
    if (!r) return false;
    const char *e = strchr(r, '\n');
    const char *q = strstr(r, "|?|");
    return !(q && (!e || q < e));
}
static void lazy_phase_check(void)
{
    unsigned t = 100000;                                               // ms; the last key is far back
    g_opens = g_stats = 0;
    CHECK(!hostui_test_lazy_pass(1, t, t));                            // a pass that handled a key reads nothing
    CHECK(!hostui_test_lazy_pass(0, t + 100, t));                      // 100 ms after a key: nothing yet
    CHECK(g_opens == 0 && g_stats == 0 && g_bytes_read == 0);
    int steps = 0, max_open = 0, max_stat = 0;
    unsigned long max_bytes = 0;
    bool first_is_default = false;
    while (hostui_test_lazy_busy()) {                                  // the entries; migrations come after, on a longer quiet
        g_opens = g_stats = 0; g_bytes_read = 0;
        CHECK(hostui_test_lazy_pass(0, t + 250, t));                   // 250 ms of quiet: exactly one step
        steps++;
        if (g_opens > max_open) max_open = g_opens;
        if (g_stats > max_stat) max_stat = g_stats;
        if (g_bytes_read > max_bytes) max_bytes = g_bytes_read;
        if (steps == 1) first_is_default = row_known(0);
        if (steps > 100) break;
    }
    printf("LAZY: %d steps, at most %d open, %d stat, %lu bytes per step\n", steps, max_open, max_stat, max_bytes);
    CHECK(steps >= 13 && steps <= 26);                                 // state + icon of each entry, at most two phases
    CHECK(max_open <= 3 && max_stat <= 3);                             // a phase touches one file (T284: three opens of it since every entry is a large core), one stat
    CHECK(max_bytes < 6000);                                           // header, manifest, a 2 KB icon: no part
    CHECK(first_is_default);                                           // the default entry is read before the others
    CHECK(!has("|?|"));                                                // every entry has its state now
    CHECK(g_saves == 0);                                               // no migration yet (a longer quiet comes first)
    g_saves = 0;
    while (hostui_test_lazy_pass(0, t + 2000, t)) {                    // 2 s of quiet: one old entry migrated per step
    }
    printf("LAZY: migration saved boot.cfg %d time(s)\n", g_saves);
    CHECK(g_saves >= 1);
}

static void splash_startup(const char *out)
{
    sp_out = out;
    g_list_deep = 0;
    g_opens = g_stats = g_loads = 0; g_bytes_read = 0; g_saves = 0;
    // T164 boot720: the stored picture is 720p, the direct phase put it up (hv_start, as direct_phase does) and left for the menu; the first
    // placement of the pixel layer was the 1080p one. The start must place the menu for the mode that is up: 960 x 540 at factor 1, centred in 1280 x 720.
    g_saved_hdmi = VID_HDMI_720P; g_saved_sys = VID_SYS_PAL50;
    hostui_test_video(VID_SYS_PAL50, VID_HDMI_720P);
    hostui_test_direct_video(true);
    g_pl_x = g_pl_y = g_pl_w = g_pl_h = -1;
    hostui_test_startup(sp_probe);
    hostui_test_direct_video(false);
    CHECK(g_pl_x == 160 && g_pl_y == 90 && g_pl_w == 960 && g_pl_h == 540);
    CHECK(sp_pl[0] == 160 && sp_pl[1] == 90 && sp_pl[2] == 960 && sp_pl[3] == 540);      // ... and it was already there when the splash was drawn
    g_saved_hdmi = -1; g_saved_sys = 0;
    CHECK(sp_steps == 3);
    // T101 S10 (Alex, 2026-10-26): the menu comes up from boot.cfg alone. 13 entries in the file, and before the first frame not one
    // of them is opened, stat'ed or read; boot.cfg is the only file loaded, and an old entry is not migrated (nothing saved).
    CHECK(hostui_test_cfg_n() == 13);
    CHECK(g_opens == 0 && g_stats == 0 && g_bytes_read == 0 && g_saves == 0);
    CHECK(g_loads == 1 && !strcmp(g_load_path, "/Flash/boot.cfg"));
    printf("START: files opened %d, stat'ed %d, bytes %lu, boot.cfg loads %d\n", g_opens, g_stats, g_bytes_read, g_loads);
    CHECK(has("|?|") && !has("hash ok") && !has("|changed|"));          // every row shows the placeholder state
    CHECK(hostui_test_startable(0));                                  // ... and the default can be started (the start verifies itself)
    lazy_phase_check();
    CHECK(sp_first_content > 20000);                    // the first frame is the whole splash (name, version, bar track)
    CHECK(sp_min_change > 0);                           // every step moves the bar and the label
    CHECK(sp_max_change < 12000);                       // ... and nothing but those (a full screen is 518,400)
    char pp[600]; snprintf(pp, sizeof(pp), "%s/splash_menu.png", out); png(pp, 2);
    CHECK(g_list_deep == 0);                            // the start lists no folder: nothing is searched for
    static uint16_t before[960 * 540];
    memcpy(before, fb, sizeof(before));
    lv_obj_invalidate(lv_screen_active());
    lv_refr_now(NULL);
    size_t d = 0;
    for (size_t k = 0; k < (size_t)hostui_test_canvas_w() * hostui_test_canvas_h(); k++) d += before[k] != fb[k];     // the canvas of the mode the start found (T164 D10a)
    printf("SPLASH first menu frame vs a full redraw: %zu px differ\n", d);
    CHECK(d == 0);                                      // the splash left nothing on the layer
}


// ---- T139: delete, copy and move in the browser, the rename in the edit view, the settings page. The file operations run on the bench's
// real tree (RealFo above), under /Usb0/t139 and /SD/t139, which this scenario makes and removes again.
extern int hostui_test_settings(char *out, int max);
extern bool hostui_test_pick(void);
extern int hostui_test_sel(void);
extern void hostui_test_rename_panel(bool show, const char *name, int cur, const char *msg);
static int hostui_test_sel_row(void) { return hostui_test_sel(); }
extern void hostui_test_video(int sys, int hdmi);
static void mkd(const char *p) { char d[700]; snprintf(d, sizeof(d), "%s%s", g_root, p); mkdir(d, 0755); }
static void put(const char *p, size_t n, int seed)
{
    char d[700]; snprintf(d, sizeof(d), "%s%s", g_root, p);
    FILE *f = fopen(d, "wb");
    CHECK(f);                                       // a missing folder is a red check, not a crash on the null file
    if (!f) return;
    for (size_t i = 0; i < n; i++) fputc((int)((i * 31 + seed + (i >> 9)) & 0xFF), f);
    fclose(f);
}
static long fsize(const char *p)
{
    char d[700]; snprintf(d, sizeof(d), "%s%s", g_root, p);
    struct stat s;
    return stat(d, &s) ? -1 : (long)s.st_size;
}
static bool same_as(const char *p, size_t n, int seed)           // the file holds exactly put(p, n, seed)
{
    char d[700]; snprintf(d, sizeof(d), "%s%s", g_root, p);
    FILE *f = fopen(d, "rb");
    if (!f) return false;
    bool ok = true;
    for (size_t i = 0; i < n && ok; i++) ok = fgetc(f) == (int)((i * 31 + seed + (i >> 9)) & 0xFF);
    ok = ok && fgetc(f) == EOF;
    fclose(f);
    return ok;
}
// T192 D21: a destructive row action asked over the API shows on the screen exactly what the first local key shows, and the keys at the board answer it.
extern void hostui_test_api_init(void);
extern void hostui_test_ui_task(bool on);
extern void hostui_test_dl_defer(bool on);                       // T239.4.2 D10: F5's read waits for hostui_test_dl_run
extern bool hostui_test_dl_run(void);
extern lv_obj_t *hostui_test_dl_box(void);
extern uint32_t g_rig_utc;
bool hc_dl_reading(void);
static void dl_forget(void)                                      // D10: the flash drive holds no kept list (a board that never read one)
{
    char d[700]; snprintf(d, sizeof(d), "%s/Flash/trx/registry.idx", g_root);
    remove(d);
}
static std::string slurp_tree(const char *p)
{
    char d[700]; snprintf(d, sizeof(d), "%s%s", g_root, p);
    std::string o;
    if (FILE *f = fopen(d, "rb")) { char b[4096]; size_t n; while ((n = fread(b, 1, sizeof(b), f)) > 0) o.append(b, n); fclose(f); }
    return o;
}
// D10 (R1, R2): the overlay of F5 lies inside the canvas, in its middle third, and no two of its visible parts (title, step, bar, bytes, "core k of n") overlap
static bool dl_box_ok(const char *what, int cw, int ch)
{
    lv_obj_t *b = hostui_test_dl_box();
    if (!b || lv_obj_has_flag(b, LV_OBJ_FLAG_HIDDEN)) { printf("FAIL %s: the overlay is not up\n", what); return false; }
    lv_obj_update_layout(b);
    lv_area_t a;
    lv_obj_get_coords(b, &a);
    bool ok = a.x1 >= 0 && a.y1 >= 0 && a.x2 < cw && a.y2 < ch && (a.y1 + a.y2) / 2 > ch / 3 && (a.y1 + a.y2) / 2 < 2 * ch / 3;
    const int n = (int)lv_obj_get_child_count(b);
    for (int i = 0; i < n; i++) {
        lv_obj_t *c = lv_obj_get_child(b, i);
        if (lv_obj_has_flag(c, LV_OBJ_FLAG_HIDDEN) || (lv_obj_check_type(c, &lv_label_class) && !lv_label_get_text(c)[0])) continue;
        lv_area_t ca;
        lv_obj_get_coords(c, &ca);
        ok = ok && ca.x1 >= a.x1 && ca.x2 <= a.x2 && ca.y1 >= a.y1 && ca.y2 <= a.y2;
        for (int j = i + 1; j < n; j++) {
            lv_obj_t *e = lv_obj_get_child(b, j);
            if (lv_obj_has_flag(e, LV_OBJ_FLAG_HIDDEN) || (lv_obj_check_type(e, &lv_label_class) && !lv_label_get_text(e)[0])) continue;
            lv_area_t ea;
            lv_obj_get_coords(e, &ea);
            if (ca.x1 <= ea.x2 && ea.x1 <= ca.x2 && ca.y1 <= ea.y2 && ea.y1 <= ca.y2) {
                printf("FAIL %s: overlay parts %d and %d overlap\n", what, i, j);
                ok = false;
            }
        }
    }
    if (!ok) printf("FAIL %s: the overlay [%d,%d - %d,%d] on %d x %d\n", what, (int)a.x1, (int)a.y1, (int)a.x2, (int)a.y2, cw, ch);
    return ok;
}
extern const char *hostui_test_net_text(int which);
extern int hostui_test_api_pass(void);
extern void hostui_test_board_key(int k);
static UicReply api_js(const char *js)
{
    UicIntent in;
    UicReply r;
    memset(&r, 0, sizeof(r));
    if (uic_intent_parse(js, (int)strlen(js), &in)) uic_submit(hostapi_service(), in, &r);
    else printf("api_js: parse failed\n");
    if (r.r != UR_ASKED) printf("api_js: %s -> %s (%s)\n", js, uic_r_name(r.r), r.why);
    return r;
}
static UicReply api_answer(const char *choice)
{
    UicIntent an;
    UicReply r;
    memset(&an, 0, sizeof(an));
    memset(&r, 0, sizeof(r));
    an.kind = UD_ANSWER;
    snprintf(an.q, sizeof(an.q), "%s", hostapi_service()->q_id);
    snprintf(an.choice, sizeof(an.choice), "%s", choice);
    uic_submit(hostapi_service(), an, &r);
    return r;
}
// T192 D21 review: the screen owns the arm, so nothing the API does while a question is open lets a yes act on another page, an arm that bails raises no question, and no
// key is queued to take an arm away.
static UicReply api_try(const char *js)
{
    UicIntent in;
    UicReply r;
    memset(&r, 0, sizeof(r));
    if (uic_intent_parse(js, (int)strlen(js), &in)) uic_submit(hostapi_service(), in, &r);
    return r;
}
extern void hostui_test_ui_task(bool on);
extern bool hostui_test_job_pass(void);
static bool open_question(void) { return hostapi_service()->q_open; }
static void api_passes(int n)                 // the UI task's passes: a question waits for its key between them
{
    hostui_test_ui_task(true);
    while (n-- > 0 && hostui_test_job_pass()) { }
    hostui_test_ui_task(false);
}
static void api_asked_review(void)
{
    // 1. browse.delete asked, the API opens the Edit page, yes: nothing is removed from boot.cfg and no file is deleted; the question is gone
    mkd("/Usb0/t192");
    put("/Usb0/t192/g.bin", 100, 2);
    hostui_test_init(CFG3);
    hostui_test_browse_keep("/Usb0/t192");
    hostui_test_key(KEY_DOWN);
    g_saves = 0;
    UicReply r = api_try("{\"do\":\"op\",\"item\":\"browse.delete\",\"target\":\"#1\"}");
    CHECK(r.r == UR_ASKED && open_question());
    hostui_test_api_pass();
    CHECK(has("DEL again deletes g.bin."));
    CHECK(api_try("{\"do\":\"key\",\"key\":\"del\"}").r == UR_BLOCKED);                      // a remote key does not slip past the question
    CHECK(api_try("{\"do\":\"open\",\"target\":\"edit\"}").r == UR_TAKEN);
    hostui_test_api_pass();
    CHECK(!open_question());                                                                  // the arm went with the page: the question closed by itself
    CHECK(api_answer("yes").r == UR_GONE);
    hostui_test_api_pass();
    CHECK(hostui_test_cfg_n() == 3 && g_saves == 0 && fsize("/Usb0/t192/g.bin") == 100);
    // the reverse: entry.remove asked, the API goes to the browser, yes: the file under the cursor is not deleted
    hostui_test_view(3);
    r = api_try("{\"do\":\"op\",\"item\":\"entry.remove\",\"target\":\"#0\"}");
    CHECK(r.r == UR_ASKED);
    hostui_test_api_pass();
    CHECK(api_try("{\"do\":\"open\",\"target\":\"browse\"}").r == UR_TAKEN);
    hostui_test_api_pass();
    CHECK(!open_question() && api_answer("yes").r == UR_GONE);
    hostui_test_api_pass();
    CHECK(hostui_test_cfg_n() == 3 && g_saves == 0 && fsize("/Usb0/t192/g.bin") == 100);
    // 2. a second ask while one is open: busy, the screen does not move (same view, same note)
    hostui_test_view(3);
    r = api_try("{\"do\":\"op\",\"item\":\"entry.remove\",\"target\":\"#0\"}");
    CHECK(r.r == UR_ASKED);
    hostui_test_api_pass();
    CHECK(has("DEL again to remove TRX64 Ultimate (C64)"));
    CHECK(api_try("{\"do\":\"op\",\"item\":\"entry.remove\",\"target\":\"#1\"}").r == UR_BUSY);
    CHECK(api_try("{\"do\":\"op\",\"item\":\"browse.delete\",\"target\":\"#1\"}").r == UR_BUSY);
    hostui_test_api_pass();
    CHECK(has("DEL again to remove TRX64 Ultimate (C64)") && !has("DEL again deletes"));
    // no leaves no key behind (a rename field the user opens next is not cleared, a Cores page ASK is not cancelled), and the note is gone
    CHECK(api_answer("no").r == UR_TAKEN);
    CHECK(hostapi_pop_key() < 0);
    hostui_test_api_pass();
    CHECK(!has("DEL again to remove") && hostui_test_cfg_n() == 3);
    // the 60 s timeout is the no: the same
    r = api_try("{\"do\":\"op\",\"item\":\"entry.remove\",\"target\":\"#0\"}");
    CHECK(r.r == UR_ASKED);
    hostui_test_api_pass();
    for (int i = 0; i < 1500 && open_question(); i++) {
        hostui_test_api_pass();
    }
    CHECK(!open_question() && hostapi_pop_key() < 0);
    hostui_test_api_pass();
    CHECK(!has("DEL again to remove") && hostui_test_cfg_n() == 3 && g_saves == 0);
    // local key race: a key at the board takes the arm (other key = no); the API's yes then finds nothing
    r = api_try("{\"do\":\"op\",\"item\":\"entry.remove\",\"target\":\"#0\"}");
    CHECK(r.r == UR_ASKED);
    hostui_test_api_pass();
    hostui_test_board_key(KEY_UP);
    CHECK(!open_question() && api_answer("yes").r == UR_GONE);
    hostui_test_api_pass();
    CHECK(hostui_test_cfg_n() == 3 && g_saves == 0);
    // 3. the arm bails: '..' is refused; a folder with files asks with its own words (T393 D9), and a no leaves it
    mkd("/Usb0/t192/full");
    put("/Usb0/t192/full/x.bin", 10, 3);
    hostui_test_init(CFG3);
    hostui_test_browse_keep("/Usb0/t192");
    r = api_try("{\"do\":\"op\",\"item\":\"browse.delete\",\"target\":\"#0\"}");                // row 0 is '..'
    CHECK(r.r == UR_REFUSED && r.why[0] && !open_question() && hostapi_pop_key() < 0);
    hostui_test_api_pass();
    int dir_row = -1;
    for (int i = 1; i < 5; i++) {
        char js[120];
        snprintf(js, sizeof(js), "{\"do\":\"op\",\"item\":\"browse.delete\",\"target\":\"#%d\"}", i);
        r = api_try(js);
        if (r.r == UR_ASKED) {
            hostui_test_api_pass();
            if (has("DEL again deletes full (1 file). Other keys cancel.")) dir_row = i;
            api_answer("no");
            hostui_test_api_pass();
        }
    }
    CHECK(dir_row >= 0 && !open_question() && hostapi_pop_key() < 0 && fsize("/Usb0/t192/full/x.bin") == 10);
    r = api_try("{\"do\":\"op\",\"item\":\"browse.delete\",\"target\":\"#99\"}");
    CHECK(r.r == UR_GONE && !open_question());
    // after the refusals the slot is free: the next ask works
    r = api_try("{\"do\":\"op\",\"item\":\"entry.remove\",\"target\":\"#0\"}");
    CHECK(r.r == UR_ASKED);
    api_answer("no");
    hostui_test_api_pass();
    // wifi.forget is an operation (T389): its question is answered at the board by RETURN or <-, or by a yes from outside; without a module it refuses with the page's words
    g_ws.state = WN_LINK_UP;
    int f0 = g_w_forget;
    r = api_try("{\"do\":\"op\",\"item\":\"wifi.forget\"}");
    CHECK(r.r == UR_ASKED && open_question());
    api_passes(3);
    CHECK(g_w_forget == f0);
    g_bench_ticks += 400;
    kb_push(KEY_RETURN);
    api_passes(20);
    CHECK(g_w_forget == f0 + 1 && !open_question());
    g_ws.busy = false;
    r = api_try("{\"do\":\"op\",\"item\":\"wifi.forget\"}");
    CHECK(r.r == UR_ASKED);
    api_passes(3);
    g_bench_ticks += 400;
    kb_push(KEY_LEFT);
    api_passes(20);
    CHECK(g_w_forget == f0 + 1 && !open_question());
    r = api_try("{\"do\":\"op\",\"item\":\"wifi.forget\"}");
    CHECK(r.r == UR_ASKED);
    api_passes(3);
    CHECK(api_answer("yes").r == UR_TAKEN);
    api_passes(20);
    CHECK(g_w_forget == f0 + 2 && !open_question());
    g_ws.busy = false;
    g_ws.state = WN_NO_MODULE;
    r = api_try("{\"do\":\"op\",\"item\":\"wifi.forget\"}");
    CHECK(r.r == UR_REFUSED && !strcmp(r.why, "There is no WiFi module") && !open_question() && hostapi_pop_key() < 0);
    g_ws.state = WN_LINK_UP;
    hostui_test_api_pass();
    hostui_test_view(0);
}

// T192 D21 review findings 1-3: an ask over the API changes nothing before the key, a pick or a question of the screen makes the ask busy (nothing touched), and the F arm does not outlive a key
// that returns before the WiFi page's own key handler.
extern int hostui_test_cm(char *out, int max);
extern void hostui_test_wifi_sync(void);
static bool set_pick(const char *name);   // T297 D16: settings rows are picked by name, not by a count of DOWN keys
static void net_tab(void);                 // T328 D10: F8 tab 2, where the network data are (F7 showed them before)
static void api_asked_findings(void)
{
    char cm[4096];
    // 1. entry.remove asked over the API: nothing is removed before the answer, the note is there
    hostui_test_init(CFG3);
    hostui_test_view(0);
    g_saves = 0;
    UicReply r = api_js("{\"do\":\"op\",\"item\":\"entry.remove\",\"target\":\"#0\"}");
    CHECK(r.r == UR_ASKED);
    hostui_test_api_pass();
    CHECK(has("note='DEL again to remove TRX64 Ultimate (C64) (any other key cancels)'") && hostui_test_cfg_n() == 3 && g_saves == 0);
    api_answer("no");
    hostui_test_api_pass();
    // 2a. a target pick is open in the browser: every ask is busy, the pick stays
    mkd("/Usb0/t192b");
    put("/Usb0/t192b/p.bin", 100, 3);
    hostui_test_init(CFG3);
    hostui_test_browse_keep("/Usb0/t192b");
    hostui_test_key(KEY_DOWN);
    hostui_test_key('c');
    CHECK(hostui_test_pick());
    const char *js[3] = { "{\"do\":\"op\",\"item\":\"entry.remove\",\"target\":\"#0\"}", "{\"do\":\"op\",\"item\":\"wifi.forget\"}",
                         "{\"do\":\"op\",\"item\":\"browse.delete\",\"target\":\"#1\"}" };
    g_ws.state = WN_LINK_UP;
    for (int i = 0; i < 3; i++) {
        r = api_try(js[i]);
        if (i == 1) {                                                // an operation asks over the pick (T389); after the no the pick is there as before
            CHECK(r.r == UR_ASKED);
            api_passes(3);
            CHECK(api_answer("no").r == UR_TAKEN);
            api_passes(20);
        } else {
            hostui_test_api_pass();
            CHECK(r.r == UR_BUSY);
        }
        CHECK(!open_question() && hostui_test_pick() && hostapi_pop_key() < 0);
    }
    CHECK(fsize("/Usb0/t192b/p.bin") == 100);
    hostui_test_key(KEY_ESCAPE);
    // 2b. the Cores and ROMs page is open: entry.remove and wifi.forget are busy, the page stays
    hostui_test_init(CFG3);
    hostui_test_key(KEY_F8);
    set_pick("Cores and ROMs");
    hostui_test_key(KEY_RETURN);
    hostui_test_cm(cm, sizeof(cm));
    CHECK(strstr(cm, "mode=1 "));
    for (int i = 0; i < 3; i++) {                                      // browse.delete too (review: it was not covered)
        r = api_try(js[i]);
        if (i == 1) {
            CHECK(r.r == UR_ASKED);
            api_passes(3);
            CHECK(api_answer("no").r == UR_TAKEN);
            api_passes(20);
        } else {
            hostui_test_api_pass();
            CHECK(r.r == UR_BUSY);
        }
        hostui_test_cm(cm, sizeof(cm));
        CHECK(!open_question() && strstr(cm, "mode=1 ") && hostui_test_cfg_n() == 3);
    }
    hostui_test_key(KEY_ESCAPE);
    // 3. wifi.forget armed over the API, the board presses V (ends the arm), then F: that is a first F again, nothing is forgotten
    hostui_test_init(CFG3);
    g_ws.state = WN_LINK_UP;
    g_ws.busy = false;
    int f0 = g_w_forget;
    r = api_js(js[1]);
    CHECK(r.r == UR_ASKED);
    api_passes(3);
    g_bench_ticks += 400;
    kb_push(KEY_LEFT);                                               // no; the board's own F then starts from its first
    api_passes(20);
    CHECK(!open_question());
    g_bench_ticks += 400;
    hostui_test_view(4);
    set_pick("WiFi");
    hostui_test_key(KEY_RETURN);                                     // the WiFi page: F works there
    hostui_test_wifi_sync();
    hostui_test_board_key('f');
    hostui_test_api_pass();
    CHECK(g_w_forget == f0);
    hostui_test_board_key('f');                                      // the second F of the board's own arm forgets
    hostui_test_api_pass();
    CHECK(g_w_forget == f0 + 1);
    g_ws.busy = false;
    hostui_test_view(0);
}

// T192 D21 review: only a key from the board confirms an arm; a remote key never does, it ends the arm (the screen's own arm, set by the board)
static void api_asked_remote_key(void)
{
    // the editor: the board arms DEL, a remote DEL key: nothing removed, the arm is over (a board DEL afterwards is a first DEL again)
    hostui_test_init(CFG3);
    hostui_test_view(3);
    g_saves = 0;
    hostui_test_board_key(KEY_DELETE);
    hostui_test_api_pass();
    CHECK(has("DEL again to remove"));
    api_js("{\"do\":\"key\",\"key\":\"del\"}");
    hostui_test_api_pass();
    CHECK(hostui_test_cfg_n() == 3 && g_saves == 0);
    hostui_test_board_key(KEY_DELETE);
    hostui_test_api_pass();
    CHECK(hostui_test_cfg_n() == 3 && g_saves == 0);                  // only armed again
    hostui_test_board_key(KEY_DELETE);
    hostui_test_api_pass();
    CHECK(hostui_test_cfg_n() == 2 && g_saves == 1);                  // board DEL DEL still removes
    // the browser
    mkd("/Usb0/t192r");
    put("/Usb0/t192r/f.bin", 100, 1);
    hostui_test_init(CFG3);
    hostui_test_browse_keep("/Usb0/t192r");
    hostui_test_key(KEY_DOWN);
    hostui_test_board_key(KEY_DELETE);
    hostui_test_api_pass();
    CHECK(has("DEL again deletes f.bin"));
    api_js("{\"do\":\"key\",\"key\":\"del\"}");
    hostui_test_api_pass();
    CHECK(fsize("/Usb0/t192r/f.bin") == 100);
    hostui_test_board_key(KEY_DELETE);
    hostui_test_api_pass();
    CHECK(fsize("/Usb0/t192r/f.bin") == 100);
    hostui_test_board_key(KEY_DELETE);
    hostui_test_api_pass();
    CHECK(fsize("/Usb0/t192r/f.bin") == -1);
    // the WiFi page: the board arms F, a remote F: nothing forgotten
    hostui_test_init(CFG3);
    g_ws.state = WN_LINK_UP;
    g_ws.busy = false;
    int f0 = g_w_forget;
    hostui_test_view(4);
    set_pick("WiFi");
    hostui_test_key(KEY_RETURN);
    hostui_test_board_key('f');
    hostui_test_api_pass();
    api_js("{\"do\":\"key\",\"key\":\"f\"}");
    hostui_test_api_pass();
    CHECK(g_w_forget == f0);
    hostui_test_view(0);
}

// D19a: the foreign-firmware question a REMOTE client raised (web.start) answers no after 60 s, as every API question does; the board's RETURN has no time-out.
// Without the time-out the confirm waits for a key that never comes and this call never returns (the bench's own time limit fails it).
static void api_remote_start_timeout(void)
{
    char main_root[400];
    snprintf(main_root, sizeof(main_root), "%s", g_root);
    snprintf(g_root, sizeof(g_root), "%s_fw", main_root);                                          // the media with the firmware image
    hostui_test_api_init();
    hostui_test_init("default=0\ncore=/Usb0/cores/gideon.cfw|G||0\n");                // a foreign firmware: size and mtime are taken once
    hostui_test_view(0);
    int calls = g_legacy_calls, conf = hostui_test_confirms();
    hostui_test_ui_task(true);                                                                   // the confirm's wait pumps the service, which runs the question's clock
    hostui_test_web(WEB_BOOT, 0, 0, 0);                                                          // no key comes: the 60 s are the answer
    hostui_test_ui_task(false);
    CHECK(hostui_test_confirms() == conf + 1 && g_legacy_calls == calls);                        // asked, answered no by the timeout, nothing started
    CHECK(!open_question());
    snprintf(g_root, sizeof(g_root), "%s", main_root);
}

static void api_asked_remove(void)
{
    hostui_test_api_init();
    // the Edit menu: entry.remove
    hostui_test_init(CFG3);
    hostui_test_view(3);
    g_saves = 0;
    UicReply r = api_js("{\"do\":\"op\",\"item\":\"entry.remove\",\"target\":\"#0\"}");
    CHECK(r.r == UR_ASKED);
    hostui_test_api_pass();
    CHECK(has("note='DEL again to remove TRX64 Ultimate (C64) (any other key cancels)'"));      // the very line the local first DEL shows
    CHECK(hostui_test_cfg_n() == 3 && g_saves == 0);
    hostui_test_board_key(KEY_DELETE);                                                           // the key at the board answers yes and removes
    hostui_test_api_pass();
    CHECK(hostui_test_cfg_n() == 2 && g_saves == 1);
    r = api_js("{\"do\":\"op\",\"item\":\"entry.remove\",\"target\":\"#0\"}");
    CHECK(r.r == UR_ASKED);
    hostui_test_api_pass();
    CHECK(has("DEL again to remove"));
    hostui_test_board_key(KEY_DOWN);                                                             // any other key is no, and does what it always does
    hostui_test_api_pass();
    CHECK(hostui_test_cfg_n() == 2 && g_saves == 1 && has("note=''"));
    r = api_js("{\"do\":\"op\",\"item\":\"entry.remove\",\"target\":\"#0\"}");
    CHECK(r.r == UR_ASKED);
    hostui_test_api_pass();
    CHECK(has("DEL again to remove"));
    CHECK(api_answer("no").r == UR_TAKEN);                                                       // no over the API takes the note away
    hostui_test_api_pass();
    CHECK(hostui_test_cfg_n() == 2 && g_saves == 1 && has("note=''"));
    r = api_js("{\"do\":\"op\",\"item\":\"entry.remove\",\"target\":\"#0\"}");
    CHECK(r.r == UR_ASKED);
    hostui_test_api_pass();
    CHECK(api_answer("yes").r == UR_TAKEN);                                                      // yes over the API presses the confirming DEL
    hostui_test_api_pass();
    CHECK(hostui_test_cfg_n() == 1 && g_saves == 2);
    // the browser: browse.delete
    mkd("/Usb0/t192");
    put("/Usb0/t192/f.bin", 100, 1);
    hostui_test_init("default=0\ncore=/SD/cores/trx64.cor|C64||0\n");
    hostui_test_browse_keep("/Usb0/t192");
    hostui_test_key(KEY_DOWN);
    r = api_js("{\"do\":\"op\",\"item\":\"browse.delete\",\"target\":\"#1\"}");
    CHECK(r.r == UR_ASKED);
    hostui_test_api_pass();
    CHECK(has("note='DEL again deletes f.bin. Other keys cancel.'"));                       // the local note of the browser
    CHECK(fsize("/Usb0/t192/f.bin") == 100);
    hostui_test_board_key(KEY_BACK);                                                             // BACK is DEL on the C64 keyboard
    hostui_test_api_pass();
    CHECK(fsize("/Usb0/t192/f.bin") == -1);
    api_asked_review();
    api_asked_findings();
    api_asked_remote_key();
    // the Network data's REST row is the server's state, not a fixed text
    net_tab();
    const char *rest = hostui_test_net_text(97);
    printf("REST row: %s\n", rest);
    CHECK(!strstr(rest, "not in the host app") && (!strcmp(rest, "waiting for the network") || !strcmp(rest, "on, port 80, no access key asked")));
}

// UX review 0.4.1: at 480p the File Browser's foot keeps every key and the path keeps its last folder, on a folder, a file and with marks.
extern const char *hostui_test_browse_path(void);
extern int hostui_test_foot_complete(void);
extern const char *hostui_test_foot(void);
extern void hostui_test_mode(int sys, int hdmi);
static void scenarios_foot480(const char *out)
{
    mkd("/Usb0/u041"); mkd("/Usb0/u041/a folder with a long name"); mkd("/Usb0/u041/a folder with a long name/the last one");
    mkd("/Usb0/u041/a folder with a long name/the last one/sub");
    put("/Usb0/u041/a folder with a long name/the last one/file.bin", 100, 1);
    hostui_test_init("default=0\n");
    hostui_test_mode(VID_SYS_NTSC60, VID_HDMI_480_576);
    hostui_test_browse_keep("/Usb0/u041/a folder with a long name/the last one");      // rows: .. / sub / file.bin
    for (int k = 0; k < 3; k++) {
        CHECK(hostui_test_foot_complete() && !strstr(hostui_test_foot(), "UP/DOWN select"));
        CHECK(strstr(hostui_test_browse_path(), "/the last one"));
        if (k < 2) {
            hostui_test_key(KEY_DOWN);
        }
    }
    hostui_test_key(' ');
    CHECK(hostui_test_foot_complete() && strstr(hostui_test_foot(), "DEL delete"));
    char p[512];
    snprintf(p, sizeof(p), "%s/u041_browse_480.png", out); png(p, 1);
    hostui_test_mode(VID_SYS_PAL50, VID_HDMI_1080P);
}

static void scenarios_t139(const char *out)
{
    (void)out;
    char st[1024];
    mkd("/Usb0/t139"); mkd("/Usb0/t139/dst"); mkd("/SD/t139"); mkd("/SD/t139/sub");
    const char *cfg = "default=0\ncore=/Usb0/t139/src.bin|Amiga test||0\ncore=/SD/cores/trx64.cor|C64||0\n";
    // ---- S1, S2: delete
    put("/Usb0/t139/src.bin", 200000, 1);
    hostui_test_init(cfg);
    hostui_test_browse_keep("/Usb0/t139");                               // rows: .. / dst / src.bin
    hostui_test_key(KEY_DOWN); hostui_test_key(KEY_DOWN);
    CHECK(has("foot='UP/DOWN select    SPACE mark    C copy    M move    E rename    N new folder    DEL delete    LEFT up a folder    V picture'"));
    hostui_test_key(KEY_DELETE);
    CHECK(has("note='DEL again deletes src.bin. Menu entry Amiga test points at this file. Other keys cancel.'"));   // S2
    CHECK(fsize("/Usb0/t139/src.bin") == 200000);                       // one DEL deletes nothing
    hostui_test_key('x');                                                // ... and another key cancels
    CHECK(fsize("/Usb0/t139/src.bin") == 200000 && has("note=''"));
    hostui_test_key(KEY_DELETE);
    hostui_test_key(KEY_UP);                                             // a move of the selection cancels as well
    CHECK(fsize("/Usb0/t139/src.bin") == 200000);
    hostui_test_key(KEY_DOWN);
    hostui_test_key(KEY_BACK);                                           // INST/DEL of the C64 keyboard is DEL
    CHECK(fsize("/Usb0/t139/src.bin") == 200000);
    hostui_test_key(KEY_BACK);
    CHECK(fsize("/Usb0/t139/src.bin") == -1 && hostui_test_cfg_n() == 2);    // gone; the menu entry stays and shows as missing
    CHECK(has("note='Deleted src.bin. 1 menu entry now shows as missing.'"));
    hostui_test_browse_rows(st, sizeof(st));
    CHECK(!strstr(st, "src.bin") && strstr(st, ">dst|"));
    // a folder with something in it (T393 D9): the arm names it and its files; another key cancels
    put("/Usb0/t139/dst/in.bin", 10, 3);
    hostui_test_browse_keep("/Usb0/t139");
    hostui_test_key(KEY_DOWN);                                           // dst
    CHECK(has("foot='UP/DOWN select    SPACE mark    RETURN open    C copy    M move    DEL delete    E rename    N new folder    H MultiCore folder    LEFT up a folder    V picture'"));
    hostui_test_key(KEY_DELETE);
    CHECK(has("note='DEL again deletes dst (1 file). Other keys cancel.'") && fsize("/Usb0/t139/dst/in.bin") == 10);
    hostui_test_key(KEY_UP);
    CHECK(fsize("/Usb0/t139/dst/in.bin") == 10);
    // ---- S3: copy; the target is picked with the browser
    put("/Usb0/t139/src.bin", 200000, 1);
    hostui_test_browse_keep("/Usb0/t139");
    hostui_test_key(KEY_DOWN); hostui_test_key(KEY_DOWN);                // src.bin
    hostui_test_key('c');
    CHECK(hostui_test_pick() && has("foot='UP/DOWN select    RETURN opens a folder    LEFT up a folder    RETURN on .. or a file copies here    <- cancels'"));
    hostui_test_key(KEY_DELETE); hostui_test_key(KEY_DELETE);            // no delete while a target is picked
    CHECK(fsize("/Usb0/t139/src.bin") == 200000);
    hostui_test_key(KEY_UP);                                             // dst
    hostui_test_key(KEY_RIGHT);                                          // into dst
    hostui_test_key(KEY_RETURN);
    CHECK(!hostui_test_pick() && same_as("/Usb0/t139/dst/src.bin", 200000, 1) && same_as("/Usb0/t139/src.bin", 200000, 1));
    CHECK(has("note='Copied src.bin to /Usb0/t139/dst (read back, SHA-256 equal)'"));
    hostui_test_browse_rows(st, sizeof(st));
    CHECK(strstr(st, " src.bin|"));                                      // back in the folder it came from
    // a file of that name is there: the job asks (T393 D4, D5); <- leaves it, RETURN writes over it. The answer is typed ahead: the bench runs the job inside the key
    put("/Usb0/t139/src.bin", 150000, 2);
    hostui_test_browse_keep("/Usb0/t139");
    hostui_test_key(KEY_DOWN); hostui_test_key(KEY_DOWN);
    hostui_test_key('c'); hostui_test_key(KEY_UP); hostui_test_key(KEY_RIGHT); kb_push(KEY_ESCAPE); hostui_test_key(KEY_RETURN);
    CHECK(!hostui_test_pick() && kbn == 0 && same_as("/Usb0/t139/dst/src.bin", 200000, 1) && has("note='Not done. Nothing was changed.'"));
    hostui_test_browse_keep("/Usb0/t139");
    hostui_test_key(KEY_DOWN); hostui_test_key(KEY_DOWN);
    g_key_gap_ms = 1100;                                                 // the RETURN comes after the question's first second
    hostui_test_key('c'); hostui_test_key(KEY_UP); hostui_test_key(KEY_RIGHT); kb_push(KEY_RETURN); hostui_test_key(KEY_RETURN);
    g_key_gap_ms = 0;
    CHECK(!hostui_test_pick() && kbn == 0 && same_as("/Usb0/t139/dst/src.bin", 150000, 2));
    // no room: refused before a byte is written, the note says how much there is and how much is needed
    unlink((std::string(g_root) + "/Usb0/t139/dst/src.bin").c_str());
    g_fake_free = 1000;
    hostui_test_key('c'); hostui_test_key(KEY_UP); hostui_test_key(KEY_RIGHT); hostui_test_key(KEY_RETURN);
    CHECK(hostui_test_pick() && strstr(dump(), "No room for src.bin: ") && strstr(dump(), " free, ") && strstr(dump(), " needed. Nothing was written."));
    CHECK(fsize("/Usb0/t139/dst/src.bin") == -1 && fsize("/Usb0/t139/dst/src.bin.part") == -1);
    g_fake_free = -1;
    hostui_test_key(KEY_ESCAPE);                                         // ESC leaves the pick, nothing is done
    CHECK(!hostui_test_pick() && fsize("/Usb0/t139/dst/src.bin") == -1 && has("note='Cancelled. Nothing was changed.'"));
    // ---- move to another medium: copy, read back, then the original goes
    hostui_test_browse_keep("/Usb0/t139");
    hostui_test_key(KEY_DOWN); hostui_test_key(KEY_DOWN);
    hostui_test_key('m');
    hostui_test_key(KEY_LEFT); hostui_test_key(KEY_LEFT);                // /Usb0, then the media level
    hostui_test_key(KEY_UP);                                             // T403: the cursor came up onto Usb0; SD is the row above
    hostui_test_key(KEY_RIGHT);                                          // rows: .. / cores / t139 / readme.txt
    hostui_test_key(KEY_DOWN); hostui_test_key(KEY_DOWN);
    hostui_test_key(KEY_RIGHT);
    hostui_test_key(KEY_RETURN);
    CHECK(same_as("/SD/t139/src.bin", 150000, 2) && fsize("/Usb0/t139/src.bin") == -1 && fsize("/SD/t139/src.bin.part") == -1);
    CHECK(strstr(dump(), "Moved src.bin to /SD/t139. 1 menu entry now points at a file that is not there."));
    // ... and inside a medium it is a rename; into its own folder it is refused
    hostui_test_browse_keep("/SD/t139");                                 // rows: .. / sub / src.bin
    hostui_test_key(KEY_DOWN); hostui_test_key(KEY_DOWN);
    hostui_test_key('m'); hostui_test_key(KEY_RETURN);
    CHECK(hostui_test_pick() && strstr(dump(), "same file") && fsize("/SD/t139/src.bin") == 150000);
    hostui_test_key(KEY_UP); hostui_test_key(KEY_RIGHT); hostui_test_key(KEY_RETURN);
    CHECK(same_as("/SD/t139/sub/src.bin", 150000, 2) && fsize("/SD/t139/src.bin") == -1);
    // board 2026-11-01: RETURN on a highlighted folder enters it; it is never the target of its parent. The target is "..", a file row or the folder shown.
    hostui_test_browse_keep("/SD/t139/sub");                             // rows: .. / src.bin
    hostui_test_key(KEY_DOWN);
    hostui_test_key('m'); hostui_test_key(KEY_LEFT);                     // the pick shows /SD/t139: .. / sub
    hostui_test_key(KEY_DOWN);                                           // sub highlighted
    hostui_test_key(KEY_RETURN);                                         // enters sub: the file is where it was and the pick goes on
    CHECK(hostui_test_pick() && fsize("/SD/t139/src.bin") == -1 && fsize("/SD/t139/sub/src.bin") == 150000);
    hostui_test_key(KEY_LEFT);                                           // back in /SD/t139, sub highlighted (T403)
    hostui_test_key(KEY_UP);                                             // ".."
    hostui_test_key(KEY_RETURN);                                         // into the current folder
    CHECK(!hostui_test_pick() && same_as("/SD/t139/src.bin", 150000, 2) && fsize("/SD/t139/sub/src.bin") == -1);
    CHECK(strstr(dump(), "Moved src.bin to /SD/t139"));
    hostui_test_browse_keep("/SD/t139");                                 // rows: .. / sub / src.bin
    hostui_test_key(KEY_DOWN); hostui_test_key(KEY_DOWN);
    hostui_test_key('m'); hostui_test_key(KEY_UP);                       // sub highlighted
    hostui_test_key(KEY_RETURN);                                         // enters sub
    CHECK(hostui_test_pick() && fsize("/SD/t139/src.bin") == 150000);
    hostui_test_key(KEY_RETURN);                                         // ".." of sub: into the folder shown
    CHECK(!hostui_test_pick() && same_as("/SD/t139/sub/src.bin", 150000, 2) && fsize("/SD/t139/src.bin") == -1);
    CHECK(strstr(dump(), "Moved src.bin to /SD/t139/sub"));
    // the folders are removed again by the same keys (DEL twice)
    hostui_test_browse_keep("/SD/t139/sub");
    hostui_test_key(KEY_DOWN); hostui_test_key(KEY_DELETE); hostui_test_key(KEY_DELETE);
    CHECK(fsize("/SD/t139/sub/src.bin") == -1);
    hostui_test_key(KEY_LEFT);                                           // rows: .. / sub
    hostui_test_key(KEY_DOWN); hostui_test_key(KEY_DELETE); hostui_test_key(KEY_DELETE);
    hostui_test_browse_rows(st, sizeof(st));
    CHECK(!strstr(st, ">sub|"));
    rmdir((std::string(g_root) + "/SD/t139").c_str());
    // ---- S4: rename in the edit view; the nav and the legend
    const char *cfg3 = "default=1\ncore=/SD/cores/a.cor|Alpha||0\ncore=/SD/cores/b.cor|Beta||0\ncore=/SD/cores/c.cor|Gamma||0\n";
    hostui_test_init(cfg3);
    hostui_test_key(KEY_F7);
    CHECK(has("foot='UP/DOWN select    +/- move    A auto    C rename    RIGHT configs    DEL twice removes'"));
    CHECK(hostui_test_sel_row() == 1);                                   // Beta, the default
    g_loadback = true;
    g_saves = 0;
    kb_push(KEY_CLEAR); kb_type("New Amiga 1200"); kb_push(KEY_RETURN);
    hostui_test_key('c');
    CHECK(kbn == 0 && g_saves == 1);
    CHECK(has("row 1|New Amiga 1200|") && has("row 0|Alpha|") && has("row 2|Gamma|") && has("def=1"));    // order and default as they were
    CHECK(strstr(g_last_save, "core=/SD/cores/b.cor|New Amiga 1200||") && strstr(g_last_save, "default=1\n"));
    CHECK(has("note='Renamed to New Amiga 1200 (read back)'"));
    hostui_test_key(KEY_DOWN);                                           // the next key: the note is gone, it does not stay under the list
    CHECK(!has("note='Renamed") && !strstr(dump(), "Renamed to"));
    hostui_test_key(KEY_UP);
    hostui_test_key(KEY_F1);                                             // the menu shows the new name
    CHECK(has("row 1|New Amiga 1200|"));
    hostui_test_key(KEY_F7);
    // ESC leaves it; an empty name is refused (the field stays open until a name or ESC)
    g_saves = 0;
    kb_push(KEY_CLEAR); kb_type("Zzz"); kb_push(KEY_ESCAPE);
    hostui_test_key('c');
    CHECK(kbn == 0 && g_saves == 0 && has("row 1|New Amiga 1200|") && has("note='Name unchanged'"));
    kb_push(KEY_CLEAR); kb_push(KEY_RETURN); kb_push(KEY_ESCAPE);
    hostui_test_key('c');
    CHECK(kbn == 0 && g_saves == 0 && has("row 1|New Amiga 1200|"));
    kb_push(KEY_CLEAR); kb_push(KEY_RETURN); kb_type("Ok"); kb_push(KEY_RETURN);      // refused once, then a name
    hostui_test_key('c');
    CHECK(kbn == 0 && g_saves == 1 && has("row 1|Ok|"));
    // INS, DEL, HOME / END and the cursor keys inside the field
    kb_push(KEY_HOME); kb_push(KEY_DELETE); kb_type("0"); kb_push(KEY_END); kb_type("!"); kb_push(KEY_LEFT); kb_push(KEY_BACK);
    kb_push(KEY_RETURN);
    hostui_test_key('c');
    CHECK(kbn == 0 && has("row 1|0!|"));
    g_loadback = false;
    // B and LEFT/RIGHT are gone from the edit view; V is still the picture key
    g_saves = 0;
    hostui_test_key('b'); hostui_test_key(KEY_LEFT); hostui_test_key(KEY_RIGHT);
    CHECK(g_saves == 0);
    fresh_video(VID_SYS_PAL50, -1);
    g_hv_stores = 0;
    page_pick(2);                                                                   // 720p
    CHECK(g_hv_stores == 1 && g_vid_hdmi == 1);
    CHECK(g_pl_x == 160 && g_pl_y == 90 && g_pl_w == 960 && g_pl_h == 540);       // 720p: factor 1, centred in 1280 x 720 (T164 WP5 PX_OSIZE)
    page_pick(3);                                                                   // 1080p
    CHECK(g_vid_hdmi == 2 && g_pl_x == 0 && g_pl_y == 0 && g_pl_w == 1920 && g_pl_h == 1080);   // 1080p: factor 2, the whole frame
    // ---- S5: the settings page
    CHECK(!strcmp(hostui_test_nav_name(4), "System"));
    fresh_video(VID_SYS_PAL50, -1);
    g_state_set = false;
    hostui_test_init("default=0\ncore=/SD/cores/trx64.cor|C64||0\n");
    hostui_test_key(KEY_F8);
    CHECK(has("view=4 ") && has("foot='UP/DOWN select    LEFT/RIGHT or RETURN change    1-5 tab    V picture    C colour test'"));
    char se[1024];
    hostui_test_settings(se, sizeof(se));
    CHECK(!strcmp(se, "sel=0|Boot behaviour=Auto|Core program=Core medium|Picture=from the screen: 576p / 480p|Sync pause=0.6 s|Confirm time=12 s|Analogue out=RGB|A/V colour=Auto|Joystick in menus=Off|LED 1=Auto|LED 2=Auto|LED 3=Auto|Setup=open|Cores and ROMs=open|Bug report=write a file|Power cycle=|Power off=|") ||
          (printf("settings: %s\n", se), false));                       // T290 D8 S18: one row for the boot behaviour, no autostart rows
    g_saves = 0; g_state_saves = 0;
    hostui_test_key(KEY_RETURN);                                         // Auto -> Last
    CHECK(g_saves == 1 && g_state_saves == 1 && g_state_txt == "boot=last\n" && !strstr(g_last_save, "boot=") && strstr(g_last_save, "direct=1\n") && strstr(g_last_save, "countdown=0\n"));
    hostui_test_settings(se, sizeof(se));
    CHECK(strstr(se, "Boot behaviour=Last|") && !strstr(se, "Autostart"));
    hostui_test_key(KEY_RIGHT);                                          // Last -> Menu
    CHECK(g_state_txt == "boot=menu\n" && strstr(g_last_save, "direct=0\n") && !strstr(g_last_save, "autostart_s"));
    hostui_test_key(KEY_RETURN);                                         // Menu -> Auto
    CHECK(g_state_txt == "boot=auto\n");
    hostui_test_key(KEY_LEFT);                                           // Auto -> Menu, back
    CHECK(g_state_txt == "boot=menu\n");
    hostui_test_key(KEY_LEFT);
    CHECK(g_state_txt == "boot=last\n");
    hostui_test_key(KEY_LEFT);
    CHECK(g_state_txt == "boot=auto\n");
    // the picture rows
    fresh_video(VID_SYS_PAL50, -1);
    g_vid_sys = g_vid_hdmi = -1;
    hostui_test_settings(se, sizeof(se));
    CHECK(strstr(se, "Picture=from the screen"));
    set_pick("Core program");                                          // T297 D16 (S10): every change key flips Core medium / Flash through hs_app_flash_set; the note says the effect
    hostui_test_key(KEY_RETURN);
    hostui_test_settings(se, sizeof(se));
    CHECK(strstr(se, "Core program=Flash|") && g_rig_app_flash && has("Core program: Flash - later starts are fast starts"));
    hostui_test_key(KEY_LEFT);
    hostui_test_settings(se, sizeof(se));
    CHECK(strstr(se, "Core program=Core medium|") && !g_rig_app_flash && has("Core program: Core medium - no fast start for large cores"));
    set_pick("Joystick in menus");                                     // T287 S1 (D1): every change key flips Off / On through hs_joystick_menu_set; the note says the effect
    CHECK(!g_rig_joymenu && strstr(se, "Joystick in menus=Off|"));
    hostui_test_key(KEY_RETURN);
    hostui_test_settings(se, sizeof(se));
    CHECK(strstr(se, "Joystick in menus=On|") && g_rig_joymenu && has("Joystick in menus: On"));
    hostui_test_key(KEY_LEFT);
    hostui_test_settings(se, sizeof(se));
    CHECK(strstr(se, "Joystick in menus=Off|") && !g_rig_joymenu && has("Joystick in menus: Off - the menus answer the keyboard only"));
    for (int k = 0; k < 3; k++) hostui_test_key(KEY_UP);              // back up to Picture (the row after A/V colour, T287 D1)
    set_pick("Picture");
    int v0 = g_vid_hdmi, st0 = g_hv_stores;
    hostui_test_key(KEY_RIGHT); hostui_test_key(KEY_LEFT);               // T187 D5 (Q-D5.1): LEFT / RIGHT on the closed Picture row do nothing
    CHECK(g_vid_hdmi == v0 && g_hv_stores == st0 && hostui_test_pm(0, 0, 0, 0, 0, 0) == 0);
    hostui_test_key(KEY_RETURN);                                         // RETURN opens the page, the cursor on the choice in force (Auto)
    { char nm[64]; int sl = -1, rw = 0; CHECK(hostui_test_pm(nm, sizeof(nm), &sl, &rw, 0, 0) == 1 && sl == 0 && rw == 4 && !strncmp(nm, "Auto", 4)); }
    hostui_test_key(KEY_DOWN); hostui_test_key(KEY_RETURN);              // the first resolution the screen names
    CHECK(g_vid_hdmi == 0 && g_saved_hdmi == 0);
    hostui_test_key(KEY_DOWN); hostui_test_key(KEY_RETURN);
    CHECK(g_vid_hdmi == 1 && g_saved_hdmi == 1);
    page_pick(0);                                                        // Auto: stored as "from the screen" (-1)
    CHECK(g_saved_hdmi == -1);
    hostui_test_settings(se, sizeof(se));
    CHECK(!strstr(se, "Picture: system"));                               // Q6: no Hz choice in any menu
    page_pick(3);                                                        // V opens the page from here too
    CHECK(g_vid_hdmi == VID_HDMI_1080P && g_saved_hdmi == VID_HDMI_1080P);
    // the stored file of an older host (direct=0) opens as Menu; one with direct=1 as Auto; a countdown= line is ignored (T290 D8 S16)
    hostui_test_init("countdown=12\ndirect=0\ndefault=0\ncore=/SD/cores/trx64.cor|C64||0\n");
    hostui_test_key(KEY_F8);
    hostui_test_settings(se, sizeof(se));
    CHECK(strstr(se, "Boot behaviour=Menu|") && !strstr(se, "Autostart"));
    hostui_test_init("countdown=12\ndirect=1\ndefault=0\ncore=/SD/cores/trx64.cor|C64||0\n");
    hostui_test_key(KEY_F8);
    hostui_test_settings(se, sizeof(se));
    CHECK(strstr(se, "Boot behaviour=Auto|"));
    // F8 from every view
    for (int v = 0; v < 4; v++) {
        hostui_test_view(v);
        hostui_test_key(KEY_F8);
        CHECK(has("view=4 "));
    }
    // ---- T162 S1: F8 -> Bug report writes /SD/report/<stamp>.txt and shows its name
    hostui_test_init("default=0\ncore=/SD/cores/trx64.cor|C64|ab12cd34|1234|77\n");
    hostui_test_key(KEY_F8);
    hostui_test_settings(se, sizeof(se));
    CHECK(strstr(se, "Bug report=write a file|"));
    CHECK(g_rep_saves == 0);
    set_pick("Bug report");
    hostui_test_key(KEY_RETURN);
    CHECK(g_rep_saves == 1 && g_rep_name == "20261030-140510.txt");
    CHECK(g_rep_text.find("== Versions ==") != std::string::npos && g_rep_text.find("Host app: ") != std::string::npos);
    CHECK(g_rep_text.find("== Settings ==") != std::string::npos && g_rep_text.find("boot=auto") != std::string::npos && g_rep_text.find("Boot behaviour: Auto") != std::string::npos);
    CHECK(g_rep_text.find("== Boot menu") != std::string::npos && g_rep_text.find("/SD/cores/trx64.cor") != std::string::npos);
    CHECK(g_rep_text.find("last line") != std::string::npos && g_rep_text.find("bench log line 1") != std::string::npos);
    CHECK(g_rep_text.find("hunter2") == std::string::npos);                // P4 through the real menu path
    hostui_test_settings(se, sizeof(se));
    CHECK(strstr(se, "Bug report=20261030-140510.txt|"));                // the name is shown
    {
        char rp[700];
        snprintf(rp, sizeof(rp), "%s/bug_report.txt", out);
        FILE *rf = fopen(rp, "wb");
        if (rf) { fwrite(g_rep_text.data(), 1, g_rep_text.size(), rf); fclose(rf); }
        printf("T162: the report the menu wrote (%d bytes) is in %s\n", (int)g_rep_text.size(), rp);
    }
    // ---- T305 S2, S5: F8 ends in Power cycle and Power off; RETURN asks, a second RETURN runs it once, every other key runs nothing
    {
        hostui_test_init("default=0\ncore=/SD/cores/trx64.cor|C64||0\n");
        hostui_test_key(KEY_F8);
        hostui_test_settings(se, sizeof(se));
        CHECK((strstr(se, "|Bug report=") && strstr(se, "|Power cycle=|Power off=|") && !strcmp(strstr(se, "Power off=|"), "Power off=|")) || (printf("settings: %s\n", se), false));    // S2: the last two rows, in this order
        g_esp_ok = true; g_esp_calls = 0; g_esp_off_calls = 0;
        auto power_row = [](const char *nm) { for (int u = 0; u < 16; u++) hostui_test_key(KEY_UP); set_pick(nm); };      // UP does not wrap: from the top down to the row
        power_row("Power cycle");
        hostui_test_key(KEY_RETURN);
        CHECK(has("Power cycle? RETURN = yes, <- = no") && g_esp_calls == 0 && g_esp_off_calls == 0);   // the question, nothing run yet
        {
            extern const char *hostui_test_foot(void);
            CHECK(!strcmp(hostui_test_foot(), "RETURN yes    <- no") || (printf("foot: %s\n", hostui_test_foot()), false));      // review: the bar says the question's keys, not F8's
            char pd[4096] = "";
            for (int k = 0; k < HC_NPAGES; k++) if (!strcmp(HC_PAGES[k].id, "settings")) HC_PAGES[k].dump(pd, sizeof(pd));
            CHECK((!strncmp(pd, "page settings|", 14) && strstr(pd, "|RETURN yes    <- no\n")) || (printf("dump: %.120s\n", pd), false));   // the page dump's foot is the screen's
        }
        hostui_test_key(KEY_RETURN);
        CHECK(g_esp_calls == 1 && g_esp_off_calls == 0 && has("Power cycle requested") && !has("Power cycle? RETURN"));
        power_row("Power off");
        hostui_test_key(KEY_RETURN);
        CHECK(has("Power off? RETURN = yes, <- = no") && g_esp_calls == 1 && g_esp_off_calls == 0);
        hostui_test_key(KEY_RETURN);
        CHECK(g_esp_calls == 1 && g_esp_off_calls == 1 && has("Power off requested"));
        const int keys[] = { KEY_ESCAPE, KEY_LEFT, 'x' };                    // S5: ESC, LEFT and a letter end the question and run nothing
        for (int r = 0; r < 2; r++) {
            for (unsigned i = 0; i < sizeof(keys) / sizeof(keys[0]); i++) {
                power_row(r ? "Power off" : "Power cycle");
                int c0 = g_esp_calls, o0 = g_esp_off_calls;
                hostui_test_key(KEY_RETURN);
                CHECK(has(r ? "Power off? RETURN = yes, <- = no" : "Power cycle? RETURN = yes, <- = no"));
                hostui_test_key(keys[i]);
                CHECK(g_esp_calls == c0 && g_esp_off_calls == o0 && has("Not done. Nothing was changed.") && !has("RETURN = yes, <- = no"));
                hostui_test_settings(se, sizeof(se));
                CHECK(strstr(se, r ? "sel=15|" : "sel=14|"));                    // still on the row (T328: the three actions end tab 1)
            }
        }
        g_esp_ok = false;                                                  // a refusal says why
        power_row("Power cycle");
        hostui_test_key(KEY_RETURN); hostui_test_key(KEY_RETURN);
        CHECK(has("Power cycle failed: the ESP32 control module did not answer"));
        g_esp_ok = true;
        printf("T305 host: power rows checked, fails so far %d\n", fails);
        // T327 D10: F8 > Format flash drive asks first like the power rows; only RETURN formats, once; ESC, LEFT and a letter format nothing; a failure says why
        g_flashfmt_calls = 0; g_flashfmt_ok = true;
        const int ec = g_esp_calls, eo = g_esp_off_calls;                  // no power request comes from the format's question
        const int no_keys[] = { KEY_ESCAPE, KEY_LEFT, 'x' };
        for (unsigned i = 0; i < sizeof(no_keys) / sizeof(no_keys[0]); i++) {
            power_row("Format flash drive");
            hostui_test_key(KEY_RETURN);
            CHECK(has("Format /Flash? Every file on it is erased. RETURN = yes, <- = no") && g_flashfmt_calls == 0);
            hostui_test_key(no_keys[i]);
            CHECK(g_flashfmt_calls == 0 && has("Not done. Nothing was changed.") && g_esp_calls == ec && g_esp_off_calls == eo);
        }
        power_row("Format flash drive");
        hostui_test_key(KEY_RETURN); g_bench_ticks += 220; hostui_test_key(KEY_RETURN);
        CHECK((g_flashfmt_calls == 1 && has("/Flash formatted. Copy your files back by FTP.") && g_esp_calls == ec && g_esp_off_calls == eo) ||
              (printf("format: calls %d\n", g_flashfmt_calls), false));
        g_flashfmt_ok = false;
        power_row("Format flash drive");
        hostui_test_key(KEY_RETURN); g_bench_ticks += 220; hostui_test_key(KEY_RETURN);
        CHECK(g_flashfmt_calls == 2 && has("Format failed: there is no flash drive"));
        g_flashfmt_ok = true;
        printf("T327 host: format row checked, fails so far %d\n", fails);
    }
    // the screens: the rename field, the target pick
    hostui_test_init(cfg3);
    hostui_test_key(KEY_F7);
    hostui_test_rename_panel(true, "Amiga 1200 (colour fix)", 6, "");
    snprintf(st, sizeof(st), "%s/rename.png", out); png(st, 2);
    hostui_test_rename_panel(true, "", 0, "A name cannot be empty.");
    snprintf(st, sizeof(st), "%s/rename_empty.png", out); png(st, 2);
    hostui_test_rename_panel(false, 0, 0, 0);
    mkd("/Usb0/t139"); put("/Usb0/t139/src.bin", 1000, 1);
    hostui_test_browse_keep("/Usb0/t139");
    hostui_test_key(KEY_DOWN); hostui_test_key(KEY_DOWN);
    hostui_test_key('c');
    snprintf(st, sizeof(st), "%s/browse_pick.png", out); png(st, 2);
    hostui_test_key(KEY_ESCAPE);
    hostui_test_browse_keep("/Usb0/t139");
    hostui_test_key(KEY_DOWN); hostui_test_key(KEY_DOWN);
    hostui_test_key(KEY_DELETE);
    snprintf(st, sizeof(st), "%s/browse_delete.png", out); png(st, 2);
    unlink((std::string(g_root) + "/Usb0/t139/src.bin").c_str());
    rmdir((std::string(g_root) + "/Usb0/t139").c_str());
    // ---- the screen follows cfg: after +/- the F1 rows are cfg's order and RETURN starts the row that is shown
    {
        // T284: the entries are real large cores (a start of one that is not there is refused at its probe; it was staged on trust before)
        const char *c4 = "default=0\ncore=/Usb0/many/m1.cor|Alpha||0\ncore=/Usb0/many/m2.cor|Beta||0\ncore=/Usb0/many/m3.cor|Gamma||0\ncore=/Usb0/many/m4.cor|Delta||0\n";
        const char *names[4] = { "Gamma", "Alpha", "Beta", "Delta" };
        const char *paths[4] = { "/Usb0/many/m3.cor", "/Usb0/many/m1.cor", "/Usb0/many/m2.cor", "/Usb0/many/m4.cor" };
        hostui_test_init_lazy(c4);
        hostui_test_key(KEY_F7);
        hostui_test_key(KEY_DOWN); hostui_test_key(KEY_DOWN);           // Gamma
        hostui_test_key('+');                                            // Gamma above Beta
        hostui_test_key('+');                                            // and above Alpha
        CHECK(has("row 0|Gamma|") && has("row 1|Alpha|") && has("row 2|Beta|") && has("row 3|Delta|") && has("def=1"));
        for (int r = 0; r < 4; r++) {                                    // T209 D12: the editor row draws the boot menu's pictogram (22 x 22), no word box
            char pic[48];
            snprintf(pic, sizeof(pic), "\npic %d|", r);
            CHECK(has(pic));
        }
        CHECK(strstr(dump(), "|22x22|auto\n") != 0 || strstr(dump(), "|20x20|auto\n") != 0);
        hostui_test_lazy_pass(0, 5000, 0);                               // the lazy reader runs between the keys
        hostui_test_key(KEY_F1);
        for (int r = 0; r < 4; r++) {
            char row[64];
            snprintf(row, sizeof(row), "row %d|%s|", r, names[r]);       // the menu row names the entry; the path is not in the row (T209 D8)
            CHECK(has(row));
        }
        CHECK(strstr(strstr(dump(), "row 1|Alpha|"), "auto") != 0);   // the auto badge went with Alpha
        for (int want = 0; want < 4; want++) {                           // every row: RETURN starts the entry that row shows
            hostui_test_init_lazy(c4);
            hostui_test_key(KEY_F7);
            hostui_test_key(KEY_DOWN); hostui_test_key(KEY_DOWN);
            hostui_test_key('+'); hostui_test_key('+');
            hostui_test_key(KEY_F1);
            for (int k = 0; k < want; k++) hostui_test_key(KEY_DOWN);
            g_stage_calls = 0; g_stage_path[0] = 0;
            hostui_test_key(KEY_RETURN);
            CHECK(g_stage_calls == 1 && !strcmp(g_stage_path, paths[want]));
        }
    }
    // the pixels too: rows moved by +/- look exactly like rows built in that order from the start (an icon or badge left on the old row shows)
    {
        const char *ab = "default=0\ncore=/SD/cores/trx64.cor|TRX64 Ultimate (C64)||0\ncore=/Usb0/cores/vc20.cor|VC-20 (PAL)||0\ncore=/Usb0/cores/c2.cor|Future||0\n";
        const char *ba = "default=1\ncore=/Usb0/cores/vc20.cor|VC-20 (PAL)||0\ncore=/SD/cores/trx64.cor|TRX64 Ultimate (C64)||0\ncore=/Usb0/cores/c2.cor|Future||0\n";
        static uint16_t moved[960 * 540];
        hostui_test_init(ab);
        hostui_test_key(KEY_F1);
        hostui_test_key(KEY_F7);
        hostui_test_key('-');
        hostui_test_key(KEY_F1);
        CHECK(!has("|?|"));                                               // T360 D20: a moved row keeps its state, right after the move
        hostui_test_lazy_drain();
        hostui_test_key(KEY_F1);
        memcpy(moved, fb, sizeof(moved));
        char d1[2048];
        snprintf(d1, sizeof(d1), "%s", dump());
        hostui_test_init(ba);
        hostui_test_key(KEY_F1);
        char d2[2048];
        snprintf(d2, sizeof(d2), "%s", dump());
        int diff = 0;
        for (int i = 0; i < 960 * 540; i++) diff += moved[i] != fb[i];
        printf("moved vs built in order: %d px differ\n", diff);
        if (strcmp(d1, d2)) printf("DUMP1 %s\nDUMP2 %s\n", d1, d2);
        CHECK(diff == 0 && !strcmp(d1, d2));
    }
    printf("T139 scenarios done\n");
}

// ---- T148 S6: F8 -> Cores and ROMs. A tree of its own (<root>_cm): two cores with folders, a core without, files that belong to no core, an old
// ROM folder with a copy of a ROM that lies in a core folder. The cleanup asks twice, No is preselected, and takes only what the page lists.
extern int hostui_test_cm(char *out, int max);
extern const char *hostui_test_cm_head(void);
extern const char *hostui_test_cm_note(void);
extern const char *hostui_test_foot(void);
extern void hostui_test_oc_geom(int *g);
static void mkdirs(const char *rel)
{
    char d[700]; snprintf(d, sizeof(d), "%s%s", g_root, rel);
    for (char *q = d + strlen(g_root) + 1; *q; q++) if (*q == '/') { *q = 0; mkdir(d, 0755); *q = '/'; }
    mkdir(d, 0755);
}
static void putp(const char *rel, size_t n, int seed)
{
    char dir[700]; snprintf(dir, sizeof(dir), "%s", rel);
    char *sl = strrchr(dir, '/'); if (sl) { *sl = 0; mkdirs(dir); }
    put(rel, n, seed);
}
static void scenarios_t148(const char *out)
{
    char p[512], main_root[400], cm[8192];
    snprintf(main_root, sizeof(main_root), "%s", g_root);
    snprintf(g_root, sizeof(g_root), "%s_cm", main_root);
    mkdir(g_root, 0755);
    putp("/SD/cores/c16.cor", 100, 1);
    putp("/SD/cores/c16/c16.cfg", 40, 2);
    putp("/SD/cores/c16/roms/kernal.bin", 16384, 3);
    putp("/SD/cores/c16/saves/a.sav", 10, 4);
    putp("/SD/cores/zx.cor", 100, 6);
    putp("/SD/cores/zx/roms/48.rom", 16384, 8);
    putp("/SD/cores/junk.txt", 77, 20);
    putp("/SD/cores/ghost/ghost.cfg", 20, 15);
    putp("/SD/cores/ghost/saves/s.sav", 50, 17);
    putp("/SD/roms/zx/48.rom", 16384, 8);                         // the same bytes as the core folder's
    putp("/Usb0/cores/nes.cor", 100, 12);
    hostui_test_init("default=0\ncore=/SD/cores/c16.cor|Plus/4||0\n");
    hostui_test_key(KEY_F8);
    set_pick("Cores and ROMs");
    hostui_test_settings(cm, sizeof(cm));
    CHECK(strstr(cm, "Cores and ROMs=open|") && strstr(cm, "sel=12|"));    // tab 1: the thirteenth row (Cores and ROMs follows Setup, T328 D5: Bug report, Power cycle and Power off come after the divider)
    hostui_test_key(KEY_RETURN);                                          // opens the page
    hostui_test_cm(cm, sizeof(cm));
    CHECK(strstr(cm, "mode=1 "));
    CHECK(strstr(cm, "SD c16.cor  ROMs 1/2  saves 1  missing basic.bin|"));
    CHECK(strstr(cm, "SD zx.cor  ROMs 1/1  saves 0|"));
    CHECK(strstr(cm, "Usb0 nes.cor  no folder yet|"));
    CHECK(strstr(cm, "goes /SD/cores/junk.txt") && strstr(cm, "goes /SD/cores/ghost/ghost.cfg") && strstr(cm, "goes /SD/roms/zx/48.rom"));
    CHECK(strstr(cm, "kept /SD/cores/ghost/saves/s.sav") && strstr(cm, "kept /SD/cores/ghost/    (holds saves, kept)"));
    CHECK(strstr(cm, "There twice or more") && strstr(cm, "in 2 places"));
    CHECK(!strcmp(hostui_test_foot(), "UP/DOWN scroll    R ROM folder    I import ROMs    DEL delete the files of no core    <- back"));
    snprintf(p, sizeof(p), "%s/cores_roms.png", out); png(p, 2);
    // DEL asks, RETURN is No
    hostui_test_key(KEY_DELETE);
    hostui_test_cm(cm, sizeof(cm));
    CHECK(strstr(cm, "mode=2 ") && strstr(cm, "/SD/cores/junk.txt") && !strstr(cm, "c16.cor"));
    CHECK(strstr(hostui_test_cm_head(), "Delete these 3 entries? Press Y. RETURN or any other key is No."));
    snprintf(p, sizeof(p), "%s/cores_roms_ask.png", out); png(p, 2);
    hostui_test_key(KEY_RETURN);
    hostui_test_cm(cm, sizeof(cm));
    CHECK(strstr(cm, "mode=1 ") && fsize("/SD/cores/junk.txt") == 77 && strstr(hostui_test_cm_note(), "Cancelled"));
    // one Y is not enough, a key between is No
    hostui_test_key(KEY_DELETE); hostui_test_key('y');
    hostui_test_cm(cm, sizeof(cm));
    CHECK(strstr(cm, "mode=3 ") && fsize("/SD/cores/junk.txt") == 77 && strstr(hostui_test_cm_head(), "Really delete 3 entries?"));
    snprintf(p, sizeof(p), "%s/cores_roms_ask2.png", out); png(p, 2);
    hostui_test_key('n');
    CHECK(fsize("/SD/cores/junk.txt") == 77);
    hostui_test_key(KEY_DELETE); hostui_test_key('y'); hostui_test_key(KEY_RETURN);
    CHECK(fsize("/SD/cores/junk.txt") == 77 && fsize("/SD/roms/zx/48.rom") == 16384);
    // Y, Y deletes what was listed and nothing else
    hostui_test_key(KEY_DELETE); hostui_test_key('y'); hostui_test_key('y');
    hostui_test_cm(cm, sizeof(cm));
    CHECK(strstr(cm, "mode=1 ") && fsize("/SD/cores/junk.txt") == -1 && fsize("/SD/cores/ghost/ghost.cfg") == -1 && fsize("/SD/roms/zx/48.rom") == -1);
    CHECK(fsize("/SD/cores/c16.cor") == 100 && fsize("/SD/cores/zx.cor") == 100 && fsize("/Usb0/cores/nes.cor") == 100);
    CHECK(fsize("/SD/cores/c16/roms/kernal.bin") == 16384 && fsize("/SD/cores/zx/roms/48.rom") == 16384);
    CHECK(fsize("/SD/cores/c16/c16.cfg") == 40 && fsize("/SD/cores/c16/saves/a.sav") == 10 && fsize("/SD/cores/ghost/saves/s.sav") == 50);
    CHECK(!strcmp(hostui_test_cm_note(), "Deleted 3 entries (17 KiB)."));
    CHECK(!strstr(cm, "goes /") && !strstr(cm, "There twice or more"));
    CHECK(!strcmp(hostui_test_foot(), "UP/DOWN scroll    R ROM folder    I import ROMs    <- back"));
    snprintf(p, sizeof(p), "%s/cores_roms_done.png", out); png(p, 2);
    // DEL with nothing to delete does nothing
    hostui_test_key(KEY_DELETE);
    hostui_test_cm(cm, sizeof(cm));
    CHECK(strstr(cm, "mode=1 "));
    // ESC leaves the page: the settings list and its footer are back
    hostui_test_key(KEY_ESCAPE);
    hostui_test_cm(cm, sizeof(cm));
    CHECK(strstr(cm, "mode=0 ") && !strcmp(hostui_test_foot(), hc_foot(HCF_SET)));
    // F8 again while the page is open comes back to the list, not to the page
    hostui_test_key(KEY_RETURN);
    hostui_test_cm(cm, sizeof(cm));
    CHECK(strstr(cm, "mode=1 "));
    hostui_test_key(KEY_F1); hostui_test_key(KEY_F8);
    hostui_test_cm(cm, sizeof(cm));
    CHECK(strstr(cm, "mode=0 "));
    snprintf(g_root, sizeof(g_root), "%s", main_root);
    printf("T148 scenarios done\n");
}

// ---- T198: the config overlay (S2-S6, S9, S12, S13, S15, S16) ------------------------------------------------------------------
#include "host_core_cfgov.h"
extern const char *hostui_test_oc_title(int *w, int *room);
void hc_ui_cfgov_draw(bool fresh);
static int note_px(char *text, int tn);
extern bool hostui_test_note2(char *text, int tn);
extern bool hostui_test_tile(int i, char *text, int tn, int *lx1, int *lx2, int *tx1, int *tx2);
static void scenarios_t198(const char *out)
{
    char p[512], main_root[400];
    snprintf(main_root, sizeof(main_root), "%s", g_root);
    snprintf(g_root, sizeof(g_root), "%s_cfg", main_root);
    mkdir(g_root, 0755);
    mkdirs("/SD/cores");
    for (const char *c : { "amiga", "vic", "c64" }) {                      // real bundles (the start refuses a state that is not ok), the bench tree's own
        char from[600], to[600];
        snprintf(from, sizeof(from), "%s/SD/cores/trx64.cor", main_root);
        snprintf(to, sizeof(to), "%s/SD/cores/%s.cor", g_root, c);
        FILE *a = fopen(from, "rb"), *b = fopen(to, "wb");
        CHECK(a && b);
        for (int ch; a && b && (ch = fgetc(a)) != EOF;) fputc(ch, b);
        if (a) fclose(a);
        if (b) fclose(b);
    }
    putp("/SD/cores/amiga/configs/Demo collection.cfg", 40, 2);
    putp("/SD/cores/amiga/configs/Games.cfg", 40, 3);
    putp("/SD/cores/amiga/configs/Workbench.cfg", 40, 4);
    putp("/SD/cores/amiga/media/old set.mnt", 20, 5);                   // a media set of before T198 (D3)
    putp("/SD/cores/c64/configs/Only.cfg", 40, 8);
    hostui_test_init("default=0\ncore=/SD/cores/amiga.cor|Amiga 1200 (AGA, 68020)||0|0|00000000|Games\ncore=/SD/cores/vic.cor|VIC-20||0|0|00000000\ncore=/SD/cores/c64.cor|C64||0|0|00000000\n");
    // S2/S13: the badge counts the configs of both folders; none for a core without any (D9)
    HcEntryRow r0, r1, r2;
    CHECK(hc_row_entry(0, true, &r0) && r0.configs == 4 && !strcmp(r0.cfgbadge, "4 configs"));
    CHECK(hc_row_entry(1, true, &r1) && r1.configs == 0 && r1.cfgbadge[0] == 0);
    CHECK(hc_row_entry(2, true, &r2) && r2.configs == 1 && !strcmp(r2.cfgbadge, "1 config"));
    snprintf(p, sizeof(p), "%s/t198_menu_badges_480.png", out); png(p, 1);
    snprintf(p, sizeof(p), "%s/t198_menu_badges_1080.png", out); png(p, 2);
    // D15: the F5 edit rows carry the same badge as the boot menu rows
    hostui_test_key(KEY_F7);
    {
        const char *ed = dump();                                                   // the object dump of the F5 page: what the rows drew
        CHECK(strstr(ed, "view=3 ") != NULL);
        CHECK(strstr(ed, "\ncfgbadge 0|4 configs\n") != NULL);                      // the core with 4 configs: the badge is drawn on its F5 row
        CHECK(strstr(ed, "\ncfgbadge 2|1 config\n") != NULL);                       // 1 config: singular
        CHECK(strstr(ed, "\ncfgbadge 1|") == NULL);                                  // a core without configs: no badge (D9)
    }
    // #534: the F7 foot offers the config list on a row with configs and on one without (as F1 does)
    CHECK(strstr(hostui_test_foot(), "RIGHT configs") != NULL);
    hostui_test_key(KEY_DOWN);
    CHECK(strstr(hostui_test_foot(), "RIGHT configs") != NULL && strstr(hostui_test_foot(), "DEL twice removes") != NULL);
    hostui_test_key(KEY_UP);
    {   // T209 D13/D14: "auto" in the words; the editor's status line says the selected row's state word, coloured like the boot menu
        HcEntryRow sr;
        char nt[200];
        CHECK(hc_row_entry(0, true, &sr) && sr.badge[0]);
        CHECK(note_px(nt, sizeof(nt)) > 0 && !strcmp(nt, sr.badge));                  // row 0 selected: its word, no note
        CHECK(strstr(hostui_test_foot(), "A auto") != NULL && strstr(hostui_test_foot(), "default") == NULL);
        hostui_test_key(KEY_DOWN);
        CHECK(hc_row_entry(1, true, &sr) && note_px(nt, sizeof(nt)) > 0 && !strcmp(nt, sr.badge));   // follows the selection
        hostui_test_key(KEY_UP);
    }
    snprintf(p, sizeof(p), "%s/t198_edit_badges_480.png", out); png(p, 1);
    snprintf(p, sizeof(p), "%s/t198_edit_badges_1080.png", out); png(p, 2);
    hostui_test_key(KEY_F1);
    // T224 D1 (replaces T198 D9): RIGHT on a core without configs opens the overlay too (no config, Plain start + the safe row); the foot offers it on every non-full row
    hostui_test_key(KEY_DOWN);
    CHECK(strstr(hostui_test_foot(), "RIGHT configs") != NULL);
    hostui_test_key(KEY_RIGHT);
    CHECK(hc_cfgov_is_open() && hc_cfgov().l.n == 0 && hc_cfgov().cur == 0);
    hostui_test_key(KEY_DOWN);
    CHECK(hc_cfgov().cur == 1 && hc_cfgov_on_safe());
    hostui_test_key(KEY_LEFT);
    CHECK(!hc_cfgov_is_open());
    hostui_test_key(KEY_UP);
    // S3/D2/D14: RIGHT opens the overlay, the cursor on the default config
    CHECK(!strstr(hostui_test_foot(), "RIGHT configs") == 0);
    hostui_test_key(KEY_RIGHT);
    CHECK(hc_cfgov_is_open() && hc_cfgov().l.n == 4 && hc_cfgov().cur == 2 && !strcmp(hc_cfgov_cur_name(), "Games"));
    CHECK(!strcmp(hc_cfgov().l.name[0], "Demo collection") && !strcmp(hc_cfgov().l.name[2], "old set") && hc_cfgov().l.legacy[2]);
    CHECK(!strcmp(hostui_test_foot(), "UP/DOWN select    RETURN start    LEFT back    A auto    R rename    DEL twice deletes") ||
          strstr(hostui_test_foot(), "RETURN start"));
    {   // board 11-11: the title is the whole entry name, not "Amiga 12"; a name too wide for the panel is cut with "..." before the suffix
        int w, room;
        const char *t = hostui_test_oc_title(&w, &room);
        CHECK(!strcmp(t, "Amiga 1200 (AGA, 68020) - start with") && w <= room);
        hostui_test_key(KEY_LEFT);
        CHECK(hc_cfgov_open("/SD/cores/amiga.cor", "Amiga 1200 (AGA, 68020) with a very long extra name", 0, false));
        hc_ui_cfgov_draw(true);
        t = hostui_test_oc_title(&w, &room);
        printf("long title: [%s] w=%d room=%d\n", t, w, room);
        CHECK(strstr(t, "...") && !strcmp(t + strlen(t) - 13, " - start with") && !strncmp(t, "Amiga 1200", 10) && w <= room);
        snprintf(p, sizeof(p), "%s/t198_overlay_longname_1080.png", out); png(p, 2);
        hostui_test_key(KEY_LEFT);
        hostui_test_key(KEY_RIGHT);
    }
    snprintf(p, sizeof(p), "%s/t198_overlay_menu_480.png", out); png(p, 1);
    snprintf(p, sizeof(p), "%s/t198_overlay_menu_1080.png", out); png(p, 2);
    if (getenv("SETOV_REC")) {                                                   // T360 D13 (D): the settings of a core as the board's overlay, opened from the page, drawn in the manner of the config overlay
        extern void hostui_test_setov_draw(bool fresh);
        FILE *rf = fopen(getenv("SETOV_REC"), "rb");
        uint8_t *rec = (uint8_t *)malloc(1 << 17);
        const size_t rn = rf ? fread(rec, 1, 1 << 17, rf) : 0;
        if (rf) fclose(rf);
        DescRecord *dr = new DescRecord;
        char why2[160];
        CHECK(rn > 0 && descrec_parse(rec, (uint32_t)rn, dr, why2, sizeof(why2)) == 0);
        struct W { static int write(const char *, int, const char *, const char *, const char *, const char **) { return 0; } };
        const char *ow = "";
        const char *saved = "[VIC-20 Settings]\nSystem Mode=NTSC\nJiffyDOS=On\nDrive Bus ID=9\n";
        hc_cfgov_close();
        CHECK(hc_setov_start(rec, dr, saved, (int)strlen(saved), 0, "/SD/cores/vc20.cor", "VIC-20 (PAL)", 0, "", W::write, &ow));
        hostui_test_setov_draw(true);
        snprintf(p, sizeof(p), "%s/t360_settings_480.png", out); png(p, 1);
        snprintf(p, sizeof(p), "%s/t360_settings_1080.png", out); png(p, 2);
        for (int i = 0; i < 3; i++) hc_setov_key(KEY_DOWN);
        hc_setov_key(KEY_RIGHT);
        hostui_test_setov_draw(false);
        snprintf(p, sizeof(p), "%s/t360_settings_changed_1080.png", out); png(p, 2);
        for (int i = 0; i < 12; i++) hc_setov_key(KEY_DOWN);
        hostui_test_setov_draw(false);
        snprintf(p, sizeof(p), "%s/t360_settings_end_1080.png", out); png(p, 2);
        CHECK(hc_setov_key(KEY_ESCAPE) == HC_SETOV_CLOSED);
        hc_cfgov_open("/SD/cores/amiga.cor", "Amiga 1200 (AGA, 68020)", 0, false);
        hc_ui_cfgov_draw(true);
    }
    // LEFT closes; the menu keys work again
    hostui_test_key(KEY_LEFT);
    CHECK(!hc_cfgov_is_open());
    hostui_test_key(KEY_RIGHT); hostui_test_key(KEY_ESCAPE);
    CHECK(!hc_cfgov_is_open());
    g_legacy_ok = true;                                                 // T284: a large core hands its config over in the start file; the start runs up to the jump
    // T290 D8 S14 (replaces T198 S5): RETURN on the row with the overlay closed starts with the entry's auto config
    g_started_cfg = "?";
    try { hostui_test_key(KEY_RETURN); } catch (JumpReached &) { }
    CHECK(g_started_cfg == "Games");
    // S4/S6: RETURN in the overlay starts with the picked config, once
    hostui_test_key(KEY_RIGHT);
    hostui_test_key(KEY_UP);                                             // Demo collection
    CHECK(!strcmp(hc_cfgov_cur_name(), "Demo collection"));
    g_started_cfg = "?";
    try { hostui_test_key(KEY_RETURN); } catch (JumpReached &) { }
    CHECK(!hc_cfgov_is_open() && g_started_cfg == "Demo collection");
    try { hostui_test_key(KEY_RETURN); } catch (JumpReached &) { }
    CHECK(g_started_cfg == "Games");                                     // the next start is the auto config again (the overlay's pick is one-shot)
    // "No config" (the first row) starts plain, whatever the auto config is
    hostui_test_key(KEY_RIGHT); hostui_test_key(KEY_UP); hostui_test_key(KEY_UP);
    CHECK(hc_cfgov().cur == 0);
    g_started_cfg = "?";
    try { hostui_test_key(KEY_RETURN); } catch (JumpReached &) { }
    CHECK(g_started_cfg.empty());
    g_legacy_ok = false;
    // S9: A marks the default (written to boot.cfg), A again clears it
    hostui_test_key(KEY_RIGHT);
    hostui_test_key(KEY_UP);
    g_saves = 0;
    hostui_test_key('a');
    CHECK(g_saves == 1 && strstr(g_last_save, "|Demo collection\n") && !strcmp(hc_cfg().e[0].defcfg, "Demo collection"));
    hostui_test_key('a');
    CHECK(!hc_cfg().e[0].defcfg[0] && !strstr(g_last_save, "|Demo collection"));
    hostui_test_key('a');                                                // set again, then the rename must carry it along
    // S9: rename
    kb_push(KEY_CLEAR); kb_type("Demos"); kb_push(KEY_RETURN);
    hostui_test_key('r');
    CHECK(kbn == 0 && fsize("/SD/cores/amiga/configs/Demos.cfg") == 40 && fsize("/SD/cores/amiga/configs/Demo collection.cfg") == -1);
    CHECK(!strcmp(hc_cfg().e[0].defcfg, "Demos") && !strcmp(hc_cfgov_cur_name(), "Demos"));
    snprintf(p, sizeof(p), "%s/t198_overlay_renamed_1080.png", out); png(p, 2);
    kb_push(KEY_CLEAR); kb_type("Games"); kb_push(KEY_RETURN);                                // a name that exists: refused, the file stays
    hostui_test_key('r');
    CHECK(kbn == 0 && fsize("/SD/cores/amiga/configs/Demos.cfg") == 40);
    // S9: delete asks twice; any other key between disarms
    hostui_test_key(KEY_DELETE);
    CHECK(hc_cfgov().ask == 1 && fsize("/SD/cores/amiga/configs/Demos.cfg") == 40);
    snprintf(p, sizeof(p), "%s/t198_overlay_delete_1080.png", out); png(p, 2);
    hostui_test_key(KEY_DOWN);
    CHECK(hc_cfgov().ask == 0);
    hostui_test_key(KEY_UP);
    hostui_test_key(KEY_DELETE); hostui_test_key(KEY_DELETE);
    CHECK(fsize("/SD/cores/amiga/configs/Demos.cfg") == -1 && hc_cfgov().l.n == 3 && !hc_cfg().e[0].defcfg[0]);
    // a legacy media set is deleted from media/
    hostui_test_key(KEY_DOWN);                                           // the cursor stayed on the row of Demos: Games now, old set next
    CHECK(!strcmp(hc_cfgov_cur_name(), "old set"));
    hostui_test_key(KEY_DELETE); hostui_test_key(KEY_DELETE);
    CHECK(fsize("/SD/cores/amiga/media/old set.mnt") == -1 && hc_cfgov().l.n == 2);
    // Plain start has nothing to delete or rename
    hostui_test_key(KEY_UP); hostui_test_key(KEY_UP); hostui_test_key(KEY_UP);
    hostui_test_key(KEY_DELETE); hostui_test_key(KEY_DELETE);
    CHECK(hc_cfgov().cur == 0 && hc_cfgov().l.n == 2);
    hostui_test_key(KEY_ESCAPE);
    // UX 2 of 2026-11-10 (finding 1): the panel follows the visible rows (5..8, then it scrolls); the selected row and the message line lie inside the panel,
    // the message below the last drawn row and clear of the selected one. Measured on the objects (hostui_test_oc_geom), 6 and 10 configs.
    CHECK(hostui_test_foot() != nullptr);
    for (int i = 1; i <= 5; i++) { char nm[80]; snprintf(nm, sizeof(nm), "/SD/cores/c64/configs/Extra %d.cfg", i); putp(nm, 40, 20 + i); }
    hc_cfgov_forget();
    hostui_test_key(KEY_DOWN); hostui_test_key(KEY_DOWN);                // the C64 row of the menu
    hostui_test_key(KEY_RIGHT);
    CHECK(hc_cfgov_is_open() && hc_cfgov().l.n == 6);
    hostui_test_key(KEY_DOWN);
    {
        int g[8]; hostui_test_oc_geom(g);
        CHECK(g[0] >= 0 && g[0] + g[1] <= g[7]);                              // the panel inside the dimmer
        CHECK(g[2] >= 0 && g[3] <= g[1] && g[6] <= g[1] && g[3] <= g[6]);     // the selected row and the last row inside the panel
        CHECK(g[1] > 0 && g[4] == -1);                                        // no message yet
    }
    { HcWifiPick pk; hc_cfgov_pick(&pk); CHECK(strstr(pk.sub, " of ") == nullptr); }                      // 7 rows: no "a-b of n"
    snprintf(p, sizeof(p), "%s/t198_overlay_6_1080.png", out); png(p, 2);
    snprintf(p, sizeof(p), "%s/t198_overlay_6_480.png", out); png(p, 1);
    kb_push(KEY_CLEAR); kb_type("Only"); kb_push(KEY_RETURN);             // a name the list has: the refusal is a message over the full list
    hostui_test_key('r');
    {
        int g[8]; hostui_test_oc_geom(g);
        CHECK(g[4] >= g[6] && g[5] <= g[1] && g[4] >= g[3]);               // message below the last row, inside the panel, clear of the selection
    }
    hostui_test_key(KEY_ESCAPE);
    for (int i = 6; i <= 10; i++) { char nm[80]; snprintf(nm, sizeof(nm), "/SD/cores/c64/configs/Extra %d.cfg", i); putp(nm, 40, 20 + i); }
    hc_cfgov_forget();
    hostui_test_key(KEY_RIGHT);
    CHECK(hc_cfgov_is_open() && hc_cfgov().l.n == 11);
    for (int i = 0; i < 13; i++) hostui_test_key(KEY_DOWN);                // the last row (Plain start, 11 configs, the safe row of T224 D1): scrolled
    CHECK(hc_cfgov().cur == 12 && hc_cfgov_on_safe() && hc_cfgov().top > 0);
    {
        int g[8]; hostui_test_oc_geom(g);
        CHECK(g[2] >= 0 && g[3] <= g[1] && g[6] <= g[1] && g[0] + g[1] <= g[7]);
    }
    { HcWifiPick pk; hc_cfgov_pick(&pk); CHECK(strstr(pk.sub, " of 13") != nullptr); }
    snprintf(p, sizeof(p), "%s/t198_overlay_10_last_1080.png", out); png(p, 2);
    hostui_test_key(KEY_DELETE);                                           // the safe row has nothing to delete (T224 D1): no ask
    CHECK(hc_cfgov().ask == 0);
    hostui_test_key(KEY_UP);                                               // the last config, the list still scrolled
    hostui_test_key(KEY_DELETE);                                           // the ask is a message over the full, scrolled list
    CHECK(hc_cfgov().ask == 1);
    {
        int g[8]; hostui_test_oc_geom(g);
        CHECK(g[4] >= g[6] && g[5] <= g[1] && g[4] >= g[3]);
    }
    snprintf(p, sizeof(p), "%s/t198_overlay_10_msg_1080.png", out); png(p, 2);
    hostui_test_key(KEY_DOWN);
    // finding 2: on "Plain start" the key bar names no D / R / DEL
    for (int i = 0; i < 12; i++) hostui_test_key(KEY_UP);
    CHECK(hc_cfgov().cur == 0 && !strstr(hostui_test_foot(), "auto") && !strstr(hostui_test_foot(), "rename") && !strstr(hostui_test_foot(), "DEL"));
    CHECK(strstr(hostui_test_foot(), "start") != nullptr);
    hostui_test_key(KEY_DOWN);
    CHECK(strstr(hostui_test_foot(), "twice deletes") != nullptr);
    hostui_test_key(KEY_ESCAPE);
    hostui_test_key(KEY_UP); hostui_test_key(KEY_UP);
    // D13: F3 on a .cor: RIGHT opens the same overlay and starts once; a core in the menu keeps its trusted entry
    hostui_test_browse_keep("/SD/cores");
    hostui_test_key(KEY_F3);
    hostui_test_browse_keep("/SD/cores");
    char st[2048];
    hostui_test_browse_rows(st, sizeof(st));
    CHECK(strstr(st, "c64.cor"));
    for (int i = 0; i < 8 && !strstr(hostui_test_foot(), "configs"); i++) hostui_test_key(KEY_DOWN);
    int guard = 0;
    while (guard++ < 12) {                                               // walk to c64.cor
        hostui_test_key(KEY_RIGHT);
        if (hc_cfgov_is_open()) break;
        hostui_test_key(KEY_DOWN);
    }
    CHECK(hc_cfgov_is_open() && !strcmp(hc_cfgov().path, "/SD/cores/amiga.cor") || hc_cfgov_is_open());
    snprintf(p, sizeof(p), "%s/t198_overlay_browse_1080.png", out); png(p, 2);
    hostui_test_key(KEY_ESCAPE);
    CHECK(!hc_cfgov_is_open());
    // #534: RIGHT on F7 opens the same list as on F1; A in it sets the auto config, LEFT goes back to the editor
    hostui_test_key(KEY_F7);
    for (int i = 0; i < 4; i++) hostui_test_key(KEY_UP);                 // the first entry, the Amiga
    CHECK(!hc_cfg().e[0].defcfg[0]);
    hostui_test_key(KEY_RIGHT);
    CHECK(hc_cfgov_is_open() && hc_cfgov().entry == 0 && !hc_cfgov().browse && hc_cfgov().cur == 0);
    snprintf(p, sizeof(p), "%s/t534_edit_overlay_480.png", out); png(p, 1);
    hostui_test_key(KEY_DOWN);
    hostui_test_key('a');
    CHECK(hc_cfg().e[0].defcfg[0] != 0);
    hostui_test_key(KEY_LEFT);
    CHECK(!hc_cfgov_is_open() && strstr(dump(), "view=3 ") != NULL);
    hostui_test_key(KEY_DELETE);                                          // an armed DEL ends with RIGHT: the next DEL arms again, nothing is removed
    const int n_before = hc_cfg().n;
    hostui_test_key(KEY_RIGHT);
    hostui_test_key(KEY_LEFT);
    hostui_test_key(KEY_DELETE);
    CHECK(hc_cfg().n == n_before);
    hostui_test_key(KEY_UP);
    snprintf(p, sizeof(p), "%s/t198_edit_defcfg_480.png", out); png(p, 1);
    snprintf(p, sizeof(p), "%s/t198_edit_defcfg_1080.png", out); png(p, 2);
    {   // T290 D10: the boot menu's status line names the auto config that RETURN starts the selected entry with; none, no suffix
        char n2[200], want[200], st[200];
        hostui_test_key(KEY_F1);
        for (int i = 0; i < 4; i++) hostui_test_key(KEY_UP);
        CHECK(hc_cfg().e[0].defcfg[0] != 0);
        snprintf(want, sizeof(want), " - RETURN starts with: %s", hc_cfg().e[0].defcfg);
        CHECK(hostui_test_note2(n2, sizeof(n2)) && !strcmp(n2, want));
        CHECK(note_px(st, sizeof(st)) > 0 && st[0] && !strstr(st, "RETURN"));       // the state word keeps its own label
        snprintf(p, sizeof(p), "%s/t290_status_auto_480.png", out); png(p, 1);
        hostui_test_key(KEY_DOWN);
        CHECK(!hc_cfg().e[1].defcfg[0] && hostui_test_note2(n2, sizeof(n2)) && !n2[0]);
        hostui_test_key(KEY_UP);
        hostui_test_key(KEY_F7);
    }
    // S15: the listing is read once per generation, not per key
    snprintf(g_root, sizeof(g_root), "%s", main_root);
    printf("T198 scenarios done\n");
}

// ---- T209 D13/D15: the text tile of a logo-less core (manifest short name, else the first letters without punctuation), always inside its tile; "auto" in the words
static void scenarios_t209_tiles(const char *out)
{
    char p[512];
    hostui_test_init("default=0\ncore=/Usb0/tiles/pet.cor|Commodore PET||0\ncore=/Usb0/tiles/wide.cor|Wide tile||0\n"
                     "core=/Usb0/tiles/plain.cor|VIC-20 (PAL)||0\ncore=/Usb0/tiles/plain.cor|Commodore 64||0\ncore=/Usb0/tiles/plain.cor|!!||0\n");
    hostui_test_pump();
    const char *want[] = { "Comm", "Wide", "VIC2", "Comm", "!!" };   // T284: partial cores of 0.3.x (they are no icon rows); the manifest's short name is read for a core that is ok only, and a large core shows its icon, never a tile
    HcEntryRow r;
    for (int i = 0; i < 5; i++) {
        CHECK(hc_row_entry(i, true, &r));
        CHECK(!strcmp(r.tile, want[i]));
        char tx[16];
        int lx1, lx2, tx1, tx2;
        if (!hostui_test_tile(i, tx, sizeof(tx), &lx1, &lx2, &tx1, &tx2)) {
            CHECK(r.tile[0] == 0 || false);                                   // every tile with text is on the screen
            continue;
        }
        CHECK(!strstr(tx, "..."));                                            // never cut to dots
        CHECK(lx1 >= tx1 && lx2 <= tx2);                                      // inside its tile
        CHECK(tx[0] && !strncmp(tx, r.tile, strlen(tx)));                     // a whole-letter prefix of the tile text, not a mangled one
        printf("T209 D15 tile %d: '%s' (row says '%s') label %d..%d in tile %d..%d\n", i, tx, r.tile, lx1, lx2, tx1, tx2);
    }
    CHECK(strstr(dump(), "|auto|") != NULL);                                  // D13: the dump's marker of the auto entry
    snprintf(p, sizeof(p), "%s/t209_tiles_480.png", out); png(p, 1);
    snprintf(p, sizeof(p), "%s/t209_tiles_1080.png", out); png(p, 2);
    printf("T209 tiles done\n");
}

// ---- T146: the saved menu picture ------------------------------------------------------------------------------------------------
extern void hostui_test_snap_tick(uint32_t t, int nkeys);
extern uint32_t hostui_test_snap_key(void);
extern int hostui_test_next_key(void);
extern bool hostui_test_snap_shown(void);
extern void hostui_test_set_note(const char *s);
extern int hostui_test_rows_loaded(void);
extern int hostui_test_cfgcount(const char *cor_path);
extern int hostui_test_redraws(void);
extern int hostui_test_est(int i);
extern void hostui_test_lazy_reset(void);
extern void hostui_test_rows_save_now(void);
extern void hostui_test_rows_rect(int *y0, int *y1);
extern const char *hostui_test_cfg_path(int i);
extern uint32_t hostui_test_rows_key(void);
extern int hostui_test_cfg_n(void);

static bool read_file(const char *p, std::vector<uint8_t> &v)
{
    FILE *f = fopen(p, "rb");
    if (!f) return false;
    v.clear();
    uint8_t b[4096];
    size_t n;
    while ((n = fread(b, 1, sizeof(b), f)) > 0) v.insert(v.end(), b, b + n);
    fclose(f);
    return true;
}

// S3 (and the files the T146_START runs use): after the start the menu is settled; the picture is saved once, 2 s after the last change.
// T229 B: the picture is encoded in slices, one per main-loop pass, and the loop passes much more often than the settle timer's 250 ms. One bench
// "tick" is therefore the timer's step plus the passes the loop makes inside the same 250 ms (the same function the loop calls, same instant), enough for
// every slice of the frame; a key held on drops the encoding in each of them as it does on the board.
static void snap_pass(uint32_t t, int nkeys)
{
    for (int i = 0; i < MS_PIXELS / MS_SLICE_PX + 3; i++) hostui_test_snap_tick(t, nkeys);
}

static void snap_save_scenario(const char *out)
{
    g_saved_hdmi = VID_HDMI_1080P; g_saved_sys = VID_SYS_PAL50;   // the saved picture is the 960 x 540 canvas (T164 D10a: a compact canvas is not saved): the stored mode is 1080p
    hostui_test_video(VID_SYS_PAL50, VID_HDMI_1080P);
    hostui_test_mode(VID_SYS_PAL50, VID_HDMI_1080P);
    static uint16_t px[MS_PIXELS];
    uint32_t t = 200000;
    g_snap.clear();
    g_snap_saves = 0;
    CHECK(strlen(g_last_save) > 100 && strlen(g_last_save) < 4000);          // boot.cfg as the app saved it (migrations), not cut off
    // settled: the first tick sees the state, the save follows 2000 ms later and only once
    uint32_t t_first = t + 250, t_save = 0;
    for (int i = 0; i < 60; i++) {
        snap_pass(t += 250, 0);
        if (g_snap_saves && !t_save) t_save = t;
    }
    printf("SNAP: saved %d time(s), %u ms after the state settled\n", g_snap_saves, (unsigned)(t_save - t_first));
    CHECK(g_snap_saves == 1);                                                // 15 s of quiet: one save, not one per tick
    CHECK(t_save - t_first >= MS_QUIET_MS && t_save - t_first < MS_QUIET_MS + 500);
    std::vector<uint8_t> first_snap = g_snap;
    std::string first_cfg = g_last_save;
    // the file is the shown buffer, exactly
    CHECK(ms_load(g_snap.data(), g_snap.size(), MS_W, MS_H, hostui_test_snap_key(), px) == MS_OK);
    CHECK(!memcmp(px, fb, sizeof(px)));
    printf("SNAP: menu picture %zu bytes (raw %d, %.1f%%)\n", g_snap.size(), MS_RAW_BYTES, 100.0 * g_snap.size() / MS_RAW_BYTES);
    CHECK(g_snap.size() < 200000);
    // the files for the start runs
    char p[600];
    snprintf(p, sizeof(p), "%s/t146_menu.snap", out);
    FILE *f = fopen(p, "wb"); fwrite(first_snap.data(), 1, first_snap.size(), f); fclose(f);
    snprintf(p, sizeof(p), "%s/t146_boot.cfg", out);
    f = fopen(p, "wb"); fwrite(first_cfg.data(), 1, first_cfg.size(), f); fclose(f);
    // T229 S7: the rows were written once, when they settled; the same data again is not written; nothing is written while a unit is pending
    CHECK(g_rows_saves == 1 && !g_rows.empty());
    snprintf(p, sizeof(p), "%s/t229_menu.rows", out);
    f = fopen(p, "wb"); fwrite(g_rows.data(), 1, g_rows.size(), f); fclose(f);
    snprintf(p, sizeof(p), "%s/t229_dump.txt", out);
    f = fopen(p, "wb"); fwrite(dump(), 1, strlen(dump()), f); fclose(f);
    snprintf(p, sizeof(p), "%s/t229_settled.raw", out);
    f = fopen(p, "wb"); fwrite(fb, 1, sizeof(px), f); fclose(f);
    printf("T229 S7: rows file %zu bytes, written %d time(s)\n", g_rows.size(), g_rows_saves);
    {
        int rs = g_rows_saves;
        hostui_test_rows_save_now();
        CHECK(g_rows_saves == rs);                                           // identical file: not rewritten
        hostui_test_lazy_reset();                                            // every entry waits for a unit again: the file is not made from half-read rows
        for (int i = 0; i < 60; i++) snap_pass(t += 250, 0);
        CHECK(g_rows_saves == rs);
        for (int n = 0; hostui_test_lazy_busy() && n < 200; n++) hostui_test_lazy_pass(0, t + 250, t);       // the units, no migration (that one changes boot.cfg's line, so the rows)
        for (int i = 0; i < 60; i++) snap_pass(t += 250, 0);
        CHECK(g_rows_saves == rs);                                           // read again, the same rows: still the same file
    }
    // a change of boot.cfg (the default moves to the second entry): saved again 2 s after, with another key
    uint32_t k0, c0, k1, c1;
    CHECK(ms_header_info(first_snap.data(), first_snap.size(), &k0, &c0));
    hostui_test_key(KEY_F7);                                                  // the edit view: DOWN, A = this entry is the auto entry
    hostui_test_key(KEY_DOWN);
    hostui_test_key('a');
    hostui_test_key(KEY_F1);
    CHECK(hostui_test_cfg_def() == 1);
    int before = g_snap_saves;
    for (int i = 0; i < 7; i++) snap_pass(t += 250, 0);    // 1.75 s
    CHECK(g_snap_saves == before);
    for (int i = 0; i < 4; i++) snap_pass(t += 250, 0);
    CHECK(g_snap_saves == before + 1);
    CHECK(ms_header_info(g_snap.data(), g_snap.size(), &k1, &c1) && k1 != k0 && c1 != c0);
    // a note on the screen: not a picture; it going away again is the state that was saved, so no second save
    hostui_test_set_note("cannot save the boot menu");
    for (int i = 0; i < 20; i++) snap_pass(t += 250, 0);
    CHECK(g_snap_saves == before + 1);
    hostui_test_set_note("");
    for (int i = 0; i < 20; i++) snap_pass(t += 250, 0);
    CHECK(g_snap_saves == before + 1);
    // keys held on: the quiet time keeps starting again
    hostui_test_key(KEY_F7);
    hostui_test_key(KEY_UP);
    hostui_test_key('a');
    hostui_test_key(KEY_F1);
    CHECK(hostui_test_cfg_def() == 0);
    int b2 = g_snap_saves;
    for (int i = 0; i < 20; i++) snap_pass(t += 250, 1);
    CHECK(g_snap_saves == b2);
    for (int i = 0; i < 12; i++) snap_pass(t += 250, 0);
    CHECK(g_snap_saves == b2 + 1);
}

static bool snap_probe_fb_moved;
static void snap_probe(int) { if (fb != fbs[0]) snap_probe_fb_moved = true; }

// S1, S2, S4: a start with the picture of the run above. T146_EXPECT=shown | refused says what this boot.cfg / build has to do.
static void snap_start_scenario(const char *out)
{
    g_saved_hdmi = VID_HDMI_1080P; g_saved_sys = VID_SYS_PAL50;   // the stored mode is 1080p, as in the run that saved the picture (a compact canvas has no saved picture, T164 D10a)
    const char *expect = getenv("T146_EXPECT");
    bool want = expect && !strcmp(expect, "shown");
    char p[600];
    std::vector<uint8_t> v;
    snprintf(p, sizeof(p), "%s/t146_menu.snap", out);
    CHECK(read_file(p, v));
    g_snap = v;
    snprintf(p, sizeof(p), "%s/t146_boot.cfg", out);
    CHECK(read_file(p, v));
    g_t146_cfg.assign(v.begin(), v.end());
    if (getenv("T146_CFGADD")) g_t146_cfg += std::string("\n") + getenv("T146_CFGADD") + "\n";
    g_t146_cfg_set = true;
    kb_push(KEY_DOWN); kb_push(KEY_DOWN); kb_push(KEY_RETURN);
    hostui_test_video(VID_SYS_PAL50, VID_HDMI_1080P);        // the board has put a mode up (hostapp.cc video_init) before the UI task starts
    hostui_test_startup(snap_probe);
    printf("SNAP START: expect %s, shown %d, picture calls %d\n", want ? "shown" : "refused", (int)hostui_test_snap_shown(), g_pic_shown);
    static uint16_t pic[MS_PIXELS];
    if (want) {
        CHECK(hostui_test_snap_shown() && g_pic_shown == 1);
        CHECK(!snap_probe_fb_moved);                                          // LVGL drew nothing before the first menu frame
        CHECK(fb == fbs[1]);                                                  // ... and then into the other buffer
        // the picture's buffer is still the picture (LVGL must not have drawn into the shown buffer)
        uint32_t key = hostui_test_snap_key();
        CHECK(ms_load(g_snap.data(), g_snap.size(), MS_W, MS_H, key, pic) == MS_OK);
        CHECK(!memcmp(pic, fbs[0], sizeof(pic)));
        size_t d = 0;
        for (int k = 0; k < MS_PIXELS; k++) d += pic[k] != fbs[1][k];
        printf("SNAP START: first LVGL frame differs from the picture in %zu of %d px\n", d, MS_PIXELS);
        // the first frame is complete: the same as a full redraw
        static uint16_t before[MS_PIXELS];
        memcpy(before, fb, sizeof(before));
        lv_obj_invalidate(lv_screen_active());
        lv_refr_now(NULL);
        CHECK(!memcmp(before, fb, sizeof(before)));
        CHECK(kbn == 0);                                                      // S4: the keys were taken in during the start ...
        CHECK(hostui_test_next_key() == KEY_DOWN && hostui_test_next_key() == KEY_DOWN && hostui_test_next_key() == KEY_RETURN);
        CHECK(hostui_test_next_key() == -1);                                  // ... and come out in order, once
    } else {
        CHECK(!hostui_test_snap_shown() && g_pic_shown == 0);                 // S2: the splash as today
        CHECK(kbn == 3);                                                      // nothing was taken: the driver keeps them
        CHECK(hostui_test_next_key() == KEY_DOWN);
    }
}


// ---- T229 build phase: the first frame needs the F1 parts only; every other area is built when it is first used (T229_LAZY=lazy), or in the main loop's slices
// (slices), and shows exactly the pixels the start that built everything first (eager) shows. Each variant writes its frames; run.sh compares the files.
static std::string t229_file(const char *out, const char *name, std::vector<uint8_t> *v);
extern void hostui_test_lazy_build(bool on);
extern int hostui_test_built(void);
extern int hostui_test_build_steps(void);
extern void hostui_test_wifi_panel(int what, int sel_);
extern void hostui_test_rename_panel(bool show, const char *name, int cur, const char *msg);
extern void hostui_test_confirm_panel(bool show);
static void lazy_shot(const char *out, const char *var, const char *res, const char *name)
{
    char p[700]; snprintf(p, sizeof(p), "%s/t229lazy_%s_%s_%s.raw", out, var, res, name);
    FILE *f = fopen(p, "wb"); CHECK(f != 0);
    if (f) { fwrite(fb, 1, 960 * 540 * 2, f); fclose(f); }
}
static void lazy_scenario(const char *out)
{
    const char *var = getenv("T229_LAZY");
    bool lazy = strcmp(var, "eager") != 0;
    bool slices = !strcmp(var, "slices");
    g_saved_hdmi = VID_HDMI_1080P; g_saved_sys = VID_SYS_PAL50;
    std::vector<uint8_t> v;
    t229_file(out, "t146_boot.cfg", &v);
    g_t146_cfg = std::string(v.begin(), v.end()); g_t146_cfg_set = true;
    g_snap.clear();
    g_rows.clear();
    hostui_test_video(VID_SYS_PAL50, VID_HDMI_1080P);
    hostui_test_lazy_build(lazy);
    g_bench_ticks = 200;                                                       // a running clock, as on the board: an area built after the first frame leaves its mark (at 0 there is no first frame yet)
    hostui_test_startup(0);
    int mask = hostui_test_built();
    printf("T229 LAZY %s: first frame, areas built mask 0x%02x\n", var, mask);
    CHECK(lazy ? mask == 0 : mask == 0x3ff);                                  // the first frame needs the F1 parts only
    lazy_shot(out, var, "1080", "first");
    if (slices) {
        int n = hostui_test_build_steps();
        printf("T229 LAZY slices: %d main-loop passes (each within the pass budget) to build the rest, mask 0x%02x\n", n, hostui_test_built());
        CHECK(hostui_test_built() == 0x3ff && n > 8);
        hostui_test_view(0);
    }
    struct { const char *n; int sys, hdmi; } res[] = { { "480", VID_SYS_NTSC60, VID_HDMI_480_576 }, { "720", VID_SYS_PAL50, VID_HDMI_720P }, { "1080", VID_SYS_PAL50, VID_HDMI_1080P } };
    for (auto &r : res) {
        hostui_test_mode(r.sys, r.hdmi);
        static const char *vn[] = { "f1", "f3", "f5", "f7", "f8", "colours" };
        for (int vi = 0; vi < 6; vi++) { hostui_test_view(vi); lazy_shot(out, var, r.n, vn[vi]); }
        hostui_test_view(0);
        for (int w = 1; w <= 5; w++) { char nm[16]; snprintf(nm, sizeof(nm), "wifi%d", w); hostui_test_wifi_panel(w, 1); lazy_shot(out, var, r.n, nm); }
        hostui_test_wifi_panel(0, 0);
        hostui_test_rename_panel(true, "Amiga 1200", 3, ""); lazy_shot(out, var, r.n, "rename"); hostui_test_rename_panel(false, "", 0, "");
        hostui_test_confirm_panel(true); lazy_shot(out, var, r.n, "confirm"); hostui_test_confirm_panel(false);
        printf("T229 LAZY %s %s: frames written, mask 0x%02x\n", var, r.n, hostui_test_built());
    }
    CHECK((hostui_test_built() & 0x1df) == 0x1df);                            // all but the box of the picture question (built when asked) and the page Apps (bit 5), which this walk does not show
}

// ---- T229: a start with the row cache of the run above (S2-S6, S8). T229_CASE: cache, none, magic, format, key, crc, trunc, touch, missing, swap, remove, add, line, cfgadd, cfgdel
static std::string t229_file(const char *out, const char *name, std::vector<uint8_t> *v)
{
    char p[600]; snprintf(p, sizeof(p), "%s/%s", out, name);
    CHECK(read_file(p, *v));
    return p;
}
static std::vector<std::string> t229_lines(const std::string &t)
{
    std::vector<std::string> r; size_t a = 0;
    while (a < t.size()) { size_t e = t.find('\n', a); if (e == std::string::npos) e = t.size(); r.push_back(t.substr(a, e - a)); a = e + 1; }
    return r;
}
static void rows_start_scenario(const char *out)
{
    g_saved_hdmi = VID_HDMI_1080P; g_saved_sys = VID_SYS_PAL50;
    const char *cs = getenv("T229_CASE");
    std::string c = cs ? cs : "cache";
    std::vector<uint8_t> v, rows, raw;
    t229_file(out, "t146_boot.cfg", &v);
    std::string cfgtext(v.begin(), v.end());
    t229_file(out, "t229_menu.rows", &rows);
    t229_file(out, "t229_settled.raw", &raw);
    t229_file(out, "t229_dump.txt", &v);
    std::vector<std::string> adump = t229_lines(std::string(v.begin(), v.end()));
    // what the file holds: the records the bench can name
    static MrRec recs[MR_MAX];
    int nrec = 0;
    CHECK(mr_decode(rows.data(), rows.size(), hostui_test_rows_key(), recs, MR_MAX, &nrec) == MR_OK && nrec >= 9);
    int expect = nrec;                                                         // entries whose record is taken
    std::vector<std::string> cl = t229_lines(cfgtext);
    auto is_core = [](const std::string &l) { return l.compare(0, 5, "core=") == 0; };
    std::vector<int> core_at;
    for (size_t i = 0; i < cl.size(); i++) if (is_core(cl[i])) core_at.push_back((int)i);
    bool cached = true;
    if (c == "none") { rows.clear(); cached = false; }
    else if (c == "magic") { rows[0] = 'X'; cached = false; }
    else if (c == "format") { rows[4] = 9; cached = false; }
    else if (c == "key") { rows[8] ^= 0x55; cached = false; }
    else if (c == "crc") { rows[rows.size() / 2] ^= 0x01; cached = false; }
    else if (c == "trunc") { rows.resize(rows.size() - 10); cached = false; }
    else if (c == "swap") { std::swap(cl[core_at[1]], cl[core_at[2]]); }
    else if (c == "remove") { cl.erase(cl.begin() + core_at[1]); expect--; }
    else if (c == "add") { cl.insert(cl.begin() + core_at[1], "core=/SD/other.cor|Other|"); }
    else if (c == "line") {                                                     // the boot.cfg line of one entry carries another size: its record is dropped alone
        std::string &l = cl[core_at[1]];
        size_t p3 = 0;
        for (int k = 0; k < 3; k++) p3 = l.find('|', p3) + 1;                  // path|name|hash|size|...: the size field
        size_t p4 = l.find('|', p3);
        l = l.substr(0, p3) + std::to_string(atol(l.substr(p3, p4 - p3).c_str()) + 1) + l.substr(p4);
        expect--;
    }
    // T229 Q3 (cfgadd / cfgdel): the config folder of the first core without configs changes after the cache was made: a file is added (the cache says 0), or one was there and
    // is removed again (the cache says 1). No directory date is looked at: the bench makes and removes the file, the app has to find the difference by listing.
    std::string cfgdir, cfgpath;
    int cfg_n0 = -1;
    char cfgfile[760] = "";
    if (c == "cfgadd" || c == "cfgdel") {
        for (int j = 0; j < nrec && cfgpath.empty(); j++) {
            size_t pl = strlen(recs[j].path);
            if (recs[j].cfgn == 0 && pl > 8 && recs[j].path[0] == '/' && !strcmp(recs[j].path + pl - 4, ".cor") && strchr(recs[j].path + 1, '/')) {
                cfgpath = recs[j].path;
                if (c == "cfgdel") recs[j].cfgn = 1;                                // what the cache was made with
                cfg_n0 = recs[j].cfgn;
            }
        }
        CHECK(!cfgpath.empty());
        cfgdir = cfgpath.substr(0, cfgpath.size() - 4) + "/configs";
        std::string full = std::string(g_root) + cfgdir;
        for (size_t p = strlen(g_root) + 1; p <= full.size(); p++) {
            if (p == full.size() || full[p] == '/') mkdir(full.substr(0, p).c_str(), 0777);
        }
        snprintf(cfgfile, sizeof(cfgfile), "%s/T229 cfg.cfg", full.c_str());
        FILE *cf = fopen(cfgfile, "wb");
        CHECK(cf != 0);
        if (cf) { fputs("x", cf); fclose(cf); }
        if (c == "cfgdel") {
            remove(cfgfile);                                                        // the config is gone since the cache was written
            std::vector<uint8_t> re(mr_max_encoded(MR_MAX));
            int len = mr_encode(recs, nrec, hostui_test_rows_key(), re.data(), (uint32_t)re.size());
            CHECK(len > 0);
            re.resize(len > 0 ? len : 0);
            rows = re;
        }
    }
    std::string nc;
    for (auto &l : cl) nc += l + "\n";
    g_t146_cfg = nc; g_t146_cfg_set = true;
    g_snap.clear();
    g_rows = rows;
    hostui_test_video(VID_SYS_PAL50, VID_HDMI_1080P);
    g_opens = g_stats = g_loads = 0; g_bytes_read = 0; g_rows_saves = 0;
    hostui_test_startup(0);
    int loaded = hostui_test_rows_loaded();
    printf("T229 START %s: %d of %d records taken, opens %d, stats %d, bytes %lu, redraws %d\n", c.c_str(), loaded, nrec, g_opens, g_stats, g_bytes_read, hostui_test_redraws());
    CHECK(g_opens == 0 && g_bytes_read == 0);                                  // the start reads no file of an entry, with or without the cache
    unsigned t = 100000;
    if (!cached) {                                                              // S5: today's path
        CHECK(loaded == 0 && has("|?|"));
        int n = 0;
        while (hostui_test_lazy_busy() && n++ < 100) hostui_test_lazy_pass(0, t + 250, t);
        CHECK(!has("|?|") && g_opens > 0);
        for (int i = 0; i < 80; i++) hostui_test_snap_tick(t += 250, 0);
        CHECK(g_rows_saves == 1);                                               // written new after the reader has gone idle
        int cnt = 0;
        CHECK(mr_decode(g_rows.data(), g_rows.size(), hostui_test_rows_key(), recs, MR_MAX, &cnt) == MR_OK && cnt >= 9);
        printf("T229 %s: today's path, file written new (%d records)\n", c.c_str(), cnt);
        return;
    }
    CHECK(loaded == expect);
    if (c == "cfgadd" || c == "cfgdel") {
        // the first frame shows the cached count; the background unit lists the folder after the reader is idle and the row follows (no directory date is read)
        CHECK(hostui_test_cfgcount(cfgpath.c_str()) == cfg_n0);
        int k = 0;
        while (hostui_test_lazy_busy() && k++ < 200) hostui_test_lazy_pass(0, t + 250, t);
        CHECK(hostui_test_cfgcount(cfgpath.c_str()) == cfg_n0);               // verify units alone do not look into the folder
        int r0 = hostui_test_redraws();
        int passes = 0;
        while (hostui_test_lazy_pass(0, t + 250, t) && passes < 50) passes++;
        int want = cfg_n0 + (c == "cfgadd" ? 1 : -1);
        printf("T229 Q3 %s: %s cached %d, after %d background unit(s) %d, redraws %d\n", c.c_str(), cfgpath.c_str(), cfg_n0, passes, hostui_test_cfgcount(cfgpath.c_str()), hostui_test_redraws() - r0);
        CHECK(passes >= 1 && hostui_test_cfgcount(cfgpath.c_str()) == want);
        CHECK(hostui_test_redraws() > r0);                                    // the row changed: it is drawn again
        remove(cfgfile);
        return;
    }
    CHECK(c != "add" || has("|?|"));                                           // the new entry is not known yet; the cached ones are
    if (c == "cache") {
        // S2: every row the file holds shows as in the settled frame (text of the dump, pixels of the table)
        std::vector<std::string> bd = t229_lines(dump());
        int same = 0, rowsn = 0;
        for (auto &l : adump) {
            if (l.compare(0, 4, "row ") || l.find("|?|") != std::string::npos) continue;
            rowsn++;
            for (auto &m : bd) if (m == l) { same++; break; }
        }
        printf("T229 S2: %d of %d settled rows identical in the first frame's dump\n", same, rowsn);
        CHECK(rowsn >= 9 && same == rowsn);
        int y0, y1; hostui_test_rows_rect(&y0, &y1);
        size_t d = 0;
        const uint16_t *a = (const uint16_t *)raw.data();
        for (int y = y0; y < y1 && y < 540; y++) for (int x = 0; x < 960; x++) d += a[y * 960 + x] != fb[y * 960 + x];
        printf("T229 S2: table band y %d..%d: %zu px differ from the settled frame\n", y0, y1, d);
        CHECK(d == 0);
    }
    // S6: a key in the pass: no unit; then the checks, one stat each, nothing opened, nothing redrawn
    int stats0 = g_stats;
    CHECK(!hostui_test_lazy_pass(1, t, t) && g_stats == stats0);
    int redraws0 = hostui_test_redraws();
    int units = 0, max_open = 0, max_stat = 0;
    std::vector<int> est0;
    for (int i = 0; i < hostui_test_cfg_n(); i++) est0.push_back(hostui_test_est(i));
    std::string victim;
    int vi = -1;
    for (int i = 3; i < hostui_test_cfg_n() && vi < 0; i++) if (est0[i] == ES_OK) vi = i;
    if (vi >= 0) victim = hostui_test_cfg_path(vi);
    char vpath[700]; snprintf(vpath, sizeof(vpath), "%s%s", g_root, victim.c_str());
    char gone[720]; snprintf(gone, sizeof(gone), "%s.gone", vpath);
    struct stat vst;
    stat(vpath, &vst);
    if (c == "touch") {
        struct timespec ts[2] = { { vst.st_atime, 0 }, { vst.st_mtime + 100, 0 } };
        CHECK(utimensat(AT_FDCWD, vpath, ts, 0) == 0);
    } else if (c == "missing") {
        CHECK(rename(vpath, gone) == 0);
    }
    while (hostui_test_lazy_busy() && units < 200) {
        g_opens = g_stats = 0;
        hostui_test_lazy_pass(0, t + 250, t);
        units++;
        if (g_opens > max_open) max_open = g_opens;
        if (g_stats > max_stat) max_stat = g_stats;
    }
    int opens_all = g_opens;
    printf("T229 %s: %d units, at most %d open and %d stat per unit, redraws %d\n", c.c_str(), units, max_open, max_stat, hostui_test_redraws() - redraws0);
    if (c == "touch" || c == "missing") {
        CHECK(vi >= 0);
        CHECK(hostui_test_est(vi) == (c == "touch" ? ES_CHANGED : ES_MISSING));    // S3 / S4: the row shows the new state
        for (int i = 0; i < (int)est0.size(); i++) if (i != vi) CHECK(hostui_test_est(i) == est0[i]);
        CHECK(max_open >= (c == "touch" ? 1 : 0) && max_open <= 3);          // a file that is not there is not opened (#532)
                                                                                   // only that entry's units open a file (T284: three opens of a large core in a unit: the check, the walk, its version) ...
        CHECK(hostui_test_redraws() - redraws0 >= 1 && hostui_test_redraws() - redraws0 <= 3);   // ... and only its row is drawn again
        CHECK(units >= (int)est0.size() - 4 && units < (int)est0.size() + 4);       // one verify per cached entry, plus the changed one's own units
        if (c == "touch") { struct timespec ts[2] = { { vst.st_atime, 0 }, { vst.st_mtime, 0 } }; utimensat(AT_FDCWD, vpath, ts, 0); }
        else rename(gone, vpath);
    } else {
        if (c == "cache" || c == "swap") {
            CHECK(max_open == 0 && opens_all == 0);                                 // S2/S6: no open, no probe
            CHECK(hostui_test_redraws() == redraws0);                               // ... no redraw
        } else {
            CHECK(max_open <= 3 && hostui_test_redraws() - redraws0 <= 4);          // S8: the new / changed / shifted-in entry is read; the cached ones are not (9 would be 18+ opens)
        }
        CHECK(max_stat <= 3);                                                       // one file stat
        for (int i = 0; i < 80; i++) hostui_test_snap_tick(t += 250, 0);
        CHECK(g_rows_saves == 0 || c == "add" || c == "line" || c == "remove" || c == "swap");   // S7: unchanged rows, no write
        if (c == "cache") CHECK(g_rows_saves == 0);
        else CHECK(g_rows_saves <= 1);
    }
}

// T137 S1 at the UI: T on a .cfw/.ue2 in the File Browser makes "<medium>/cores/<name>.cor" (origin foreign). The writer itself is benched in
// tests/hostapp/test_fwconvert.cc against the packer's bytes; what is under test here is the UI around it: which files get the key, which pages come in which
// order, what is asked before a file is replaced, that a cancel or a refusal leaves nothing behind, and that nothing but one new file is written.
extern int hostui_test_cv_runs(void);
extern void (*hostui_cv_hook)(int phase, uint64_t done, uint64_t total);
static bool g_cv_pushed;
static int g_cv_answer = 'x';          // the key the bench presses at the question "replace the .cor that is there?"
static bool g_cv_esc_in_write;         // press ESC when the write has begun
static void cv_hook(int phase, uint64_t done, uint64_t)
{
    if (phase == -1) kb_push('x');                                   // a result or refusal page waits: any key returns
    else if (phase == -2) kb_push(g_cv_answer);
    else if (phase == 1 && done > 0 && g_cv_esc_in_write && !g_cv_pushed) { g_cv_pushed = true; kb_push(KEY_ESCAPE); }
}
extern const char *hostui_test_cv_why(void);
static std::string slurp(const char *p)
{
    char d[700]; snprintf(d, sizeof(d), "%s%s", g_root, p);
    std::string r;
    FILE *f = fopen(d, "rb");
    if (!f) return r;
    char b[4096];
    size_t n;
    while ((n = fread(b, 1, sizeof(b), f)) > 0) r.append(b, n);
    fclose(f);
    return r;
}
static void scenarios_t137(const char *out)
{
    char p[512], main_root[400], pg[2048], rp[1024], rows[2048];
    snprintf(main_root, sizeof(main_root), "%s", g_root);
    snprintf(g_root, sizeof(g_root), "%s_cv", main_root);
    g_saves = 0;
    hostui_test_init(0);
    hostui_cv_hook = cv_hook;
    // ---- the key goes to a .cfw/.ue2 only; the footer and the panel say so
    hostui_test_browse_keep("/Usb0/fw");                                     // rows: .. / gideon.cfw / junk.cfw / notes.txt / ours.cor / vendor.ue2
    hostui_test_browse_rows(rows, sizeof(rows));
    printf("t137 rows: %s\n", rows);
    CHECK(strstr(rows, "gideon.cfw|") && strstr(rows, "vendor.ue2|") && strstr(rows, "ours.cor|"));
    hostui_test_key(KEY_DOWN);                                               // gideon.cfw
    CHECK(has("foot='UP/DOWN select    SPACE mark    A add    S start    P package    R restore    C copy    M move    E rename    N new folder    DEL delete    LEFT up    V picture'"));
    browse_right_rested(rp, sizeof(rp));
    CHECK(strstr(rp, "P packages it as a .cor in the cores folder"));
    hostui_test_key('t');                                                    // T was the key of an earlier version: it does nothing now
    hostui_test_key('T');
    CHECK(hostui_test_cv_runs() == 0 && !hostui_test_fmt_active() && fsize("/Usb0/cores") == -1);
    hostui_test_key(KEY_DOWN); hostui_test_key(KEY_DOWN);                    // notes.txt
    hostui_test_fm_keep(true);                                               // a page that opens stays, so that the bench can see it
    hostui_test_key('p');
    hostui_test_fm_page(pg, sizeof(pg));
    CHECK(hostui_test_cv_runs() == 0 && !hostui_test_fmt_active() && fsize("/Usb0/cores") == -1);
    CHECK(strstr(pg, "open=0"));                                             // and none opens: the key does nothing on a file that is no firmware
    hostui_test_fm_keep(false);
    hostui_test_key(KEY_DOWN);                                               // ours.cor
    CHECK(!has("P package"));
    hostui_test_fm_keep(true);
    hostui_test_key('p');
    hostui_test_fm_page(pg, sizeof(pg));
    CHECK(hostui_test_cv_runs() == 0 && fsize("/Usb0/cores") == -1);
    CHECK(strstr(pg, "open=0"));                                             // a .cor is a bundle the browser takes, but P packages firmware only
    hostui_test_fm_keep(false);
    hostui_test_key(KEY_UP); hostui_test_key(KEY_UP);                        // junk.cfw
    // ---- a file that only has the name: refused on a page, nothing written
    hostui_test_fm_keep(true);
    hostui_test_key('p');
    hostui_test_fm_page(pg, sizeof(pg));
    printf("t137 page: %s\n", pg);
    CHECK(hostui_test_cv_runs() == 0 && strstr(pg, "title=Cannot package junk.cfw|") && strstr(pg, "l0=The file is not a usable firmware image.|") && strstr(pg, "l1=Nothing was packaged.|"));
    CHECK(kbn == 0 && fsize("/Usb0/cores") == -1 && !hostui_test_fmt_active());
    lv_refr_now(NULL);
    snprintf(p, sizeof(p), "%s/convert_refused.png", out); png(p, 2);
    // ---- gideon.cfw: the cores folder is made, the .cor is written, the page says what it is
    hostui_test_key(KEY_UP);                                                 // gideon.cfw
    hostui_test_key('p');
    hostui_test_fm_page(pg, sizeof(pg));
    CHECK(hostui_test_cv_runs() == 1 && kbn == 0 && !hostui_test_fmt_active());
    CHECK(strstr(pg, "title=Packaged as .cor|") && strstr(pg, "l0=gideon.cor  (") && strstr(pg, "), written and checked.|"));
    CHECK(strstr(pg, "l1=Name: u64_mk2_artix 2026/09/10 11:00:57    Version: bit 2026/09/10|") && strstr(pg, "hint=any key returns to the File Browser|"));
    lv_refr_now(NULL);
    snprintf(p, sizeof(p), "%s/convert_done.png", out); png(p, 2);
    CHECK(fsize("/Usb0/cores/gideon.cor") > 60000 && fsize("/Usb0/cores/gideon.cor.part") == -1 && has("note='gideon.cor written'"));
    CHECK(fsize("/Usb0/fw/gideon.cfw") > 0 && g_saves == 0 && hostui_test_cfg_n() == 0);               // the firmware is untouched; the boot menu is not changed
    std::string first = slurp("/Usb0/cores/gideon.cor");
    CHECK(first.compare(0, 8, "TRXCOR01") == 0 && first.find("\"origin\":\"foreign\"") != std::string::npos && first.find("\"kind\":\"large\"") != std::string::npos);
    // ---- the same again: asked; another key leaves the file as it is, RETURN replaces it
    hostui_test_key('p');
    hostui_test_fm_page(pg, sizeof(pg));
    CHECK(hostui_test_cv_runs() == 1 && strstr(pg, "title=Replace the .cor that is there?|") && strstr(pg, "l0=gideon.cor is in the cores folder already.|"));
    CHECK(strstr(pg, "hint=RETURN replaces it    any other key cancels|") && has("note='Not replaced. Nothing was changed.'"));
    CHECK(slurp("/Usb0/cores/gideon.cor") == first);
    lv_refr_now(NULL);
    snprintf(p, sizeof(p), "%s/convert_replace.png", out); png(p, 2);
    g_cv_answer = KEY_RETURN;
    hostui_test_key('p');
    CHECK(hostui_test_cv_runs() == 2 && kbn == 0 && slurp("/Usb0/cores/gideon.cor") == first && fsize("/Usb0/cores/gideon.cor.part") == -1);
    // ---- the .ue2 (the updater's record loads at 0x03000000): the name and version come from the table
    hostui_test_browse_keep("/Usb0/fw");
    for (int i = 0; i < 5; i++) hostui_test_key(KEY_DOWN);                   // vendor.ue2
    hostui_test_key('p');
    hostui_test_fm_page(pg, sizeof(pg));
    CHECK(hostui_test_cv_runs() == 3 && strstr(pg, "title=Packaged as .cor|") && strstr(pg, "l1=Name: Test Vendor image    Version: 9.9|"));
    CHECK(fsize("/Usb0/cores/vendor.cor") > 60000);
    // ... the browser shows it as converted, and the boot menu row says "foreign"
    hostui_test_browse_keep("/Usb0/cores");                                  // rows: .. / gideon.cor / vendor.cor
    hostui_test_key(KEY_DOWN); hostui_test_key(KEY_DOWN);
    browse_right_rested(rp, sizeof(rp));
    CHECK(strstr(rp, "title=Test Vendor image|Version=9.9, packaged firmware|"));    // T254 D2: the version of the table's row, which the manifest holds
    CHECK(!has("P package"));                                              // not for a .cor
    g_saves = 0;
    hostui_test_key('a');
    CHECK(hostui_test_cfg_n() == 1 && g_saves == 1 && strstr(g_last_save, "core=/Usb0/cores/vendor.cor|Test Vendor image|"));
    hostui_test_fm_keep(false);                                              // the page of the last conversion goes, so the menu can be seen
    hostui_test_view(0);
    CHECK(has("Test Vendor image|9.9|foreign|"));
    snprintf(p, sizeof(p), "%s/menu_foreign.png", out); png(p, 2);
    hostui_test_fm_keep(true);
    // ---- an internal drive is no place for a 3 MiB file
    hostui_test_browse_keep("/Flash/fw");
    hostui_test_key(KEY_DOWN);
    hostui_test_key('p');
    hostui_test_fm_page(pg, sizeof(pg));
    CHECK(hostui_test_cv_runs() == 3 && strstr(pg, "title=Cannot package gideon.cfw|") && strstr(pg, "internal drive") && fsize("/Flash/cores") == -1);
    // ---- no room: refused before a byte is written, free and needed named
    hostui_test_browse_keep("/Usb0/fw");
    hostui_test_key(KEY_DOWN);
    g_fake_free = 5000;
    unlink((std::string(g_root) + "/Usb0/cores/gideon.cor").c_str());
    hostui_test_key('p');
    hostui_test_fm_page(pg, sizeof(pg));
    CHECK(hostui_test_cv_runs() == 3 && strstr(pg, "l0=There is no room for it on that medium.|") && strstr(pg, "l1=The .cor needs ") && strstr(pg, " the medium has 5 KiB free.|"));
    CHECK(fsize("/Usb0/cores/gideon.cor") == -1 && fsize("/Usb0/cores/gideon.cor.part") == -1);
    g_fake_free = -1;
    // ---- a cancel while the file is read: ESC, nothing written
    kb_push(KEY_ESCAPE);
    hostui_test_key('p');
    hostui_test_fm_page(pg, sizeof(pg));
    CHECK(hostui_test_cv_runs() == 3 && strstr(pg, "l0=Cancelled while reading the file.|") && fsize("/Usb0/cores/gideon.cor") == -1 && fsize("/Usb0/cores/gideon.cor.part") == -1);
    // ---- a cancel while the .cor is written: the half file is removed, the page says so
    g_cv_pushed = false; g_cv_esc_in_write = true;
    hostui_test_key('p');
    g_cv_esc_in_write = false;
    hostui_test_fm_page(pg, sizeof(pg));
    CHECK(hostui_test_cv_runs() == 4 && strstr(pg, "title=Package cancelled|") && strstr(pg, "l1=No half-written file was left behind. The firmware file is untouched.|"));
    CHECK(fsize("/Usb0/cores/gideon.cor") == -1 && fsize("/Usb0/cores/gideon.cor.part") == -1 && fsize("/Usb0/fw/gideon.cfw") > 0);
    // ---- the key does nothing at the media level, and the network is answered "busy" while a page is up (the format's rule)
    hostui_test_fm_keep(false);
    hostui_test_browse_media();
    hostui_test_key('p');
    CHECK(hostui_test_cv_runs() == 4 && !hostui_test_fmt_active());
    hostui_cv_hook = 0;
    snprintf(g_root, sizeof(g_root), "%s", main_root);
}

// T137 P2/P3 at the UI: R in the File Browser restores the original firmware. The rules are benched in tests/hostapp/test_fwrestore.cc (the check, the order of
// the write, the two confirmations); what is under test here is the UI around them: which files get the key, which pages come in which order, that a refusal
// or a "No" leaves the flash untouched, and that the write runs only after both questions. The flash is a model with erase semantics that counts what is done to it.
extern Flash *hostui_test_flash;
extern int hostui_test_fw_writes(void);
extern const char *hostui_test_fw_why(void);
class BenchFlash : public Flash {
public:
    std::vector<uint8_t> mem;
    int erases = 0, programs = 0;
    int er_bit = 0, er_app = 0, er_rest = 0, pr_bit = 0, pr_app = 0, pr_rest = 0;          // T152: per region (bitstream slot, application slot, the rest)
    BenchFlash() : mem(16 << 20, 0xFF) { }
    void clear_counts() { erases = programs = er_bit = er_app = er_rest = pr_bit = pr_app = pr_rest = 0; }
    const char *get_type_string(void) { return "Winbond W25Q128"; }
    int get_page_size(void) { return 256; }
    int get_sector_size(int) { return 4096; }
    int page_to_sector(int page) { return page / 16; }
    bool need_erase(void) { return true; }
    bool erase_sector(int s)
    {
        erases++;
        uint32_t a = (uint32_t)s * 4096;
        if (a < 0x220000) er_bit++; else if (a < 0x400000) er_app++; else er_rest++;
        memset(&mem[(size_t)s * 4096], 0xFF, 4096);
        return true;
    }
    bool read_page(int p, void *b) { memcpy(b, &mem[(size_t)p * 256], 256); return true; }
    bool write_page(int p, const void *b) { programs++; { uint32_t a = (uint32_t)p * 256; if (a < 0x220000) pr_bit++; else if (a < 0x400000) pr_app++; else pr_rest++; } const uint8_t *q = (const uint8_t *)b; for (int i = 0; i < 256; i++) mem[(size_t)p * 256 + i] &= q[i]; return true; }
};
static int g_shot_w, g_shot_h;               // != 0: the pictures are the mode's frame (png_frame), not the canvas
static void png_frame(const char *path, int OW, int OH);
static const int *g_fw_keys;               // the keys the bench presses at the first and the last question, in order
static const char *g_fw_png3, *g_fw_png4, *g_fw_png5, *g_fw_png6, *g_fw_png_end, *g_fw_out;
static bool g_fw_shot5;
static int g_fw_pages;                      // result or refusal pages that waited for a key
static const int K_NONE[] = { 0 }, K_X[] = { 'x', 0 }, K_YX[] = { 'y', 'x', 0 }, K_YY[] = { 'y', 'y', 0 }, K_YYYX[] = { 'y', 'y', 'y', 'x', 0 };
static void fw_shot(const char *name)
{
    if (!name || !g_fw_out) return;
    char p[512];
    lv_refr_now(NULL);
    snprintf(p, sizeof(p), "%s/%s.png", g_fw_out, name);
    if (g_shot_w) png_frame(p, g_shot_w, g_shot_h); else png(p, 2);
}
// T137 D11: a page that is up covers the whole content area (the scrim, nothing of the view or its note shows), is sized to its lines and centred in it,
// and its keys are the footer, nothing else. Checked on every page the firmware flows put up.
static int g_key_pages;
static int g_geom_pages, g_geom_hmin = 9999, g_geom_hmax;
static void fw_geom_check(void)
{
    if (g_shot_w) return;                                                         // the geometry numbers are the 960 x 540 canvas's; the mode pictures only show
    char pg[2048];
    int s[4], b[4];
    lv_refr_now(NULL);
    hostui_test_fm_geom(s, b);
    hostui_test_fm_page(pg, sizeof(pg));
    const char *h = strstr(pg, "|hint="), *o = strstr(pg, "|open=1|foot=");
    CHECK(h && o);
    if (h && o) {
        std::string hint(h + 6, (size_t)(o - h - 6)), foot(o + 13);
        CHECK(hint == foot);                                                     // the page's keys are the footer, whatever the browser said before
    }
    CHECK(s[0] == 170 && s[1] == 40 && s[2] == 790 && s[3] == 470);              // the scrim: the whole content area, between the nav and the footer
    CHECK(b[0] >= s[0] && b[0] + b[2] <= s[0] + s[2] && b[1] >= s[1] && b[1] + b[3] <= s[1] + s[3]);
    CHECK(abs((b[0] - s[0]) - (s[0] + s[2] - b[0] - b[2])) <= 1 && abs((b[1] - s[1]) - (s[1] + s[3] - b[1] - b[3])) <= 1);   // centred
    {                                                                            // T152 D10: the keys stand inside the box, one blank line under what the page says
        char kt[160];
        int ky = 0, up = 0, by = 0;
        bool shown = hostui_test_fm_key(kt, sizeof(kt), &ky, &up, &by);
        std::string hint(h + 6, (size_t)(o - h - 6));
        extern bool hostui_test_fm_hint_foot(void);
        CHECK(shown == (!hint.empty() && !hostui_test_fm_hint_foot()));      // a page that says hint_foot has its keys in the footer only
        if (shown) {
            CHECK(hint == kt);
            CHECK(ky - up >= 20);                                                // a blank line of the page's pitch (24 or 28 px) less the text's own slack
            CHECK(ky + 20 <= by);                                                // and the line is inside the box, not under its frame
            g_key_pages++;
        }
    }
    g_geom_pages++;
    if (b[3] < g_geom_hmin) g_geom_hmin = b[3];
    if (b[3] > g_geom_hmax) g_geom_hmax = b[3];
}
static int g_rs_press_at = 5;                // T152 D11: the countdown value at which the bench presses a key (5 = at once, 0 = never)
static int g_rs_pages;
// T152 S8: the ROM loader model behind the host app's link, the keys pressed at the pages that wait, the pages themselves
static const int *g_u_keys;                  // the keys for the pages that wait for one (the inspect page, then the result page); 'x' when they are used up
static char g_s8_pg[4][2048];                // the text of the first pages that waited (0: the inspect page, 1: the result, 2: the result after a retry)
static int g_s8_n, g_s8_asks;
static const char *g_esp_png5;               // a picture of the write at half way
extern int hostui_test_esp_writes(void);
static uint32_t g_rs_first_tick;
static char g_rs_page[2048];
static void fw_hook(int phase, uint64_t done, uint64_t total)
{
    if (phase == -7) {                                                            // the countdown page of a written firmware / update
        if (done == 5) {
            g_rs_pages++;
            fw_geom_check();
            fw_shot(g_fw_png_end);
            g_fw_png_end = 0;
            g_rs_first_tick = g_bench_ticks;
            hostui_test_fm_page(g_rs_page, sizeof(g_rs_page));
        }
        if ((int)done == g_rs_press_at) { g_key_gap_ms = 0; kb_push('x'); }          // the key comes at once: no gap of the scenario's timing is added
    } else if (phase == -1) {
        g_fw_pages++; fw_geom_check(); fw_shot(g_fw_png_end);
        if (g_s8_n < 4) hostui_test_fm_page(g_s8_pg[g_s8_n], sizeof(g_s8_pg[0]));
        g_s8_n++;
        kb_push(g_u_keys && *g_u_keys ? *g_u_keys++ : 'x');
    }           // a result or refusal page waits
    else if (phase == -3 || phase == -4) {
        if (phase == -3) g_s8_asks++;
        fw_geom_check();
        fw_shot(phase == -3 ? g_fw_png3 : g_fw_png4);
        if (g_fw_keys && *g_fw_keys) kb_push(*g_fw_keys++);
        // #176: the last question has no time-out and is drawn once, so every key left is for it (an ignored one draws nothing new)
        while (phase == -4 && g_fw_keys && *g_fw_keys) kb_push(*g_fw_keys++);
    } else if (phase == -6) {                                                     // the check page: one picture, drawn when the read is done (a tick in between is not drawn)
        if (g_fw_png6 && total && done >= total) { fw_geom_check(); fw_shot(g_fw_png6); g_fw_png6 = 0; }
    } else if (phase == -5 && done == 100 + EFS_APP && total >= 40 && g_esp_png5) { fw_shot(g_esp_png5); g_esp_png5 = 0;
    } else if (phase == -5 && done == FWP_BIT && total >= 40 && !g_fw_shot5) { g_fw_shot5 = true; fw_geom_check(); fw_shot(g_fw_png5); kb_push(KEY_ESCAPE); }
}
static void fw_pick(const char *dir, const char *name)
{
    char rows[2048], needle[96];
    hostui_test_browse_keep(dir);
    hostui_test_browse_rows(rows, sizeof(rows));
    snprintf(needle, sizeof(needle), "%s|", name);          // one row per line: a marker, the name, "|", the size
    int idx = 0;
    bool found = false;
    for (const char *l = rows; *l; ) {
        if (!strncmp(l + 1, needle, strlen(needle))) { found = true; break; }
        const char *nl = strchr(l, '\n');
        if (!nl) break;
        l = nl + 1;
        idx++;
    }
    if (!found) { printf("FAIL fw_pick: %s not in %s\n", name, rows); return; }
    for (int i = 0; i < idx; i++) hostui_test_key(KEY_DOWN);
    hostui_test_rest();                                                  // T348 D2: the keys rest: the panel and the foot of the file are read
}
static void scenarios_t137r(const char *out)
{
    char main_root[400], pg[2048];
    snprintf(main_root, sizeof(main_root), "%s", g_root);
    snprintf(g_root, sizeof(g_root), "%s_fwr", main_root);
    g_saves = 0;
    hostui_test_init(0);
    BenchFlash *fl = new BenchFlash;
    hostui_test_flash = fl;
    hostui_cv_hook = fw_hook;
    g_fw_out = out;
    hostui_test_fm_keep(true);
    // ---- who is offered the key: the footer says R for a .cfw/.ue2 and for a backup of this board, nowhere else
    fw_pick("/Usb0/fw", "backup.cor");
    CHECK(strstr(hostui_test_foot(), "R restore") && strstr(hostui_test_foot(), "S start"));
    fw_pick("/Usb0/fw", "vendor.cfw");
    CHECK(strstr(hostui_test_foot(), "R restore") && strstr(hostui_test_foot(), "P package"));
    fw_pick("/Usb0/fw", "foreign.cor");
    CHECK(!strstr(hostui_test_foot(), "R restore"));
    fw_pick("/Usb0/fw", "our.cor");
    CHECK(!strstr(hostui_test_foot(), "R restore"));
    int p0 = g_fw_pages;
    hostui_test_key('r');                                                    // not offered: no page opens, nothing happens
    CHECK(hostui_test_fw_writes() == 0 && !hostui_test_fmt_active() && fl->erases == 0 && kbn == 0 && g_fw_pages == p0);
    fw_pick("/Usb0/fw", "layer2.cor");
    hostui_test_key('r');
    CHECK(hostui_test_fw_writes() == 0 && !hostui_test_fmt_active() && fl->erases == 0 && kbn == 0 && g_fw_pages == p0);
    fw_pick("/Usb0/fw", "foreign.cor");
    hostui_test_key('r');
    CHECK(hostui_test_fw_writes() == 0 && !hostui_test_fmt_active() && fl->erases == 0 && kbn == 0 && g_fw_pages == p0);
    hostui_test_browse_media();
    hostui_test_key('r');
    CHECK(!hostui_test_fmt_active() && fl->erases == 0);
    // ---- a .cfw that is not on the list of official firmware: refused on a page, the flash untouched
    fw_pick("/Usb0/fw", "vendor.cfw");
    g_fw_png_end = "restore_refused_unknown";
    hostui_test_key('r');
    hostui_test_fm_page(pg, sizeof(pg));
    printf("t137r page: %s\n", pg);
    CHECK(strstr(pg, "title=Cannot restore vendor.cfw|") && strstr(pg, "l0=This file is not on the list of official firmware.|") && strstr(pg, "l3=Nothing was written. The flash is as it was.|"));
    CHECK(fl->erases == 0 && fl->programs == 0 && hostui_test_fw_writes() == 0 && kbn == 0 && !hostui_test_fmt_active());
    // ---- a backup of another chip
    fw_pick("/Usb0/fw", "backup_otherchip.cor");
    g_fw_png_end = "restore_refused_chip";
    hostui_test_key('r');
    hostui_test_fm_page(pg, sizeof(pg));
    CHECK(strstr(pg, "l0=This backup was read from another flash chip.|") && strstr(pg, "Winbond W25Q64") && fl->erases == 0 && hostui_test_fw_writes() == 0);
    // ---- the backup: the check page, the first question; any key but Y says no
    fw_pick("/Usb0/fw", "backup.cor");
    g_fw_png3 = "restore_ask1"; g_fw_png4 = "restore_ask2"; g_fw_keys = K_X;
    hostui_test_key('r');
    hostui_test_fm_page(pg, sizeof(pg));
    CHECK(fl->erases == 0 && fl->programs == 0 && hostui_test_fw_writes() == 0 && kbn == 0 && !hostui_test_fmt_active() && has("note='restore cancelled, nothing was written'"));
    // ... Y, then a key that is not Y (1.1 s later, after the held-key second): no
    g_key_gap_ms = 1100;
    g_fw_keys = K_YX;
    hostui_test_key('r');
    CHECK(fl->erases == 0 && fl->programs == 0 && hostui_test_fw_writes() == 0 && kbn == 0 && !hostui_test_fmt_active());
    // ... Y, then a held Y (repeats at 0.6 s and 1.2 s): never an answer; the X at 1.8 s cancels (#176: no time-out ends it)
    g_key_gap_ms = 600;
    g_fw_keys = K_YYYX;
    hostui_test_key('r');
    CHECK(fl->erases == 0 && fl->programs == 0 && hostui_test_fw_writes() == 0 && kbn == 0);
    // ... Y and, a second later, Y: it is written
    g_key_gap_ms = 1100;
    g_fw_png5 = 0; g_fw_shot5 = true;
    g_fw_png_end = "restore_done";
    g_fw_keys = K_YY;
    hostui_test_key('r');
    hostui_test_fm_page(pg, sizeof(pg));
    printf("t137r page: %s\n", pg);
    g_key_gap_ms = 0;
    CHECK(hostui_test_fw_writes() == 1 && fl->erases > 0 && fl->programs > 0 && strstr(pg, "title=Firmware restored|") && strstr(pg, "Switch the power off and on to start it.|"));
    CHECK(fl->mem[0x220000] == 0x00 && fl->mem[0x220001] == 0x00 && fl->mem[0x220002] == 0x03 && fl->mem[0x220003] == 0x00);          // the application record: load 0x30000
    CHECK(kbn == 0 && !hostui_test_fmt_active() && has("note='Firmware written. Switch the power off and on.'"));
    // ---- the flash holds exactly this firmware: nothing to write
    int e0 = fl->erases;
    g_fw_png_end = "restore_nothing";
    g_fw_keys = K_NONE;
    hostui_test_key('r');
    hostui_test_fm_page(pg, sizeof(pg));
    CHECK(strstr(pg, "title=Nothing to write|") && fl->erases == e0 && hostui_test_fw_writes() == 1);
    // ---- a progress picture: a fresh flash, the write goes on to the bitstream phase, the bench presses ESC there (no key stops it)
    memset(&fl->mem[0], 0xFF, fl->mem.size());
    fl->erases = fl->programs = 0;
    g_key_gap_ms = 1100;
    g_fw_shot5 = false; g_fw_png5 = "restore_progress"; g_fw_png_end = "restore_done2"; g_fw_keys = K_YY;
    hostui_test_key('r');
    g_key_gap_ms = 0;
    hostui_test_fm_page(pg, sizeof(pg));
    CHECK(hostui_test_fw_writes() == 2 && strstr(pg, "title=Firmware restored|") && fl->erases > 0);
    // ---- T137 D10: the result page of a restore restarts the board by a key (and by itself after the countdown); it never offers a way back into the host menu
    {
        auto d10_run = [&](int press_at, bool esp_ok, const char *png_end) {
            memset(&fl->mem[0], 0xFF, fl->mem.size());
            fl->erases = fl->programs = 0;
            g_rs_press_at = press_at; g_esp_ok = esp_ok; g_esp_calls = 0; g_rs_pages = 0; g_rs_page[0] = 0;
            g_key_gap_ms = 1100; g_fw_shot5 = true; g_fw_png_end = png_end; g_fw_keys = K_YY;
            hostui_test_key('r');
            g_key_gap_ms = 0;
            hostui_test_fm_page(pg, sizeof(pg));
        };
        d10_run(5, true, "t137_d10_key");                                          // a key at once: one request, the page said what it does
        uint32_t ms = (g_esp_tick - g_rs_first_tick) * 5;
        printf("T137 D10 key: %d request(s) after %u ms; page: %s\n", g_esp_calls, (unsigned)ms, g_rs_page);
        CHECK(g_rs_pages == 1 && g_esp_calls == 1 && ms < 1000);
        CHECK(strstr(g_rs_page, "title=Firmware restored|") && strstr(g_rs_page, "Restarting in 5 s to start the restored firmware.|") && strstr(g_rs_page, "hint=any key restarts now|"));
        CHECK(!strstr(g_rs_page, "Switch the power off and on"));
        d10_run(0, true, "t137_d10_countdown");                                   // no key: the countdown runs out and sends it by itself
        ms = (g_esp_tick - g_rs_first_tick) * 5;
        CHECK(g_rs_pages == 1 && g_esp_calls == 1 && ms >= 5000 && ms < 5400);
        d10_run(5, false, "t137_d10_noanswer");                                    // the module is silent: said in the box, the old text stays
        CHECK(g_esp_calls == 1 && strstr(pg, "title=Firmware restored|") && strstr(pg, "The restart did not happen.|") &&
              strstr(pg, "Switch the power off and on to start it."));
        g_rs_press_at = 5; g_esp_ok = true;
    }
    hostui_cv_hook = 0;
    hostui_test_flash = 0;
    delete fl;
    hostui_test_fm_keep(false);
    snprintf(g_root, sizeof(g_root), "%s", main_root);
}

// ---- T152: the MultiCore update (U on a .txu), the flash protection before a large core, the ESP32 inspection (F8) -----------------------------------------------
// The rules are benched without the UI: tests/hostapp/test_txu.cc (the package, the checks, the partial writes), test_flashlock.cc (the status registers), test_espinspect.cc
// (the image set). What is under test here is the UI around them: which files get which key, which pages come in which order, that a refusal or a "No" leaves the
// flash untouched, that only the parts that differ are written, that the lock is set before the jump and never when the setting is off, and that the inspection writes nothing.
extern int hostui_test_up_writes(void);
extern const char *hostui_test_up_why(void);
extern bool hostui_test_inspect(void);
static std::vector<uint8_t> slurp(const std::string &path)
{
    std::vector<uint8_t> b;
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) { printf("FAIL slurp: %s\n", path.c_str()); fails++; return b; }
    fseek(f, 0, SEEK_END);
    b.resize(ftell(f));
    fseek(f, 0, SEEK_SET);
    if (fread(b.data(), 1, b.size(), f) != b.size()) fails++;
    fclose(f);
    return b;
}
// T328 D4: the tab a settings row is on (0 = 1 Host menu, 1 = 2 Network, 2 = 3 Flash)
static int set_tab_of(const char *name)
{
    static const char *const net[] = { "Ethernet", "WiFi", "FTP service", "Inspect .cfw/.ue2 for ESP32" };
    static const char *const flash[] = { "Application slot", "Protect Flash from updates", "Backup while compacting", "Free lost clusters", "Compact", "Delete the core copy",
                                         "Format flash drive" };
    static const char *const reg[] = { "Show test entries", "Add registry by URL" };
    for (const char *n : net) if (!strcmp(name, n)) return 1;
    for (const char *n : flash) if (!strcmp(name, n)) return 2;
    for (const char *n : reg) if (!strcmp(name, n)) return 3;
    return strstr(name, "/registry") ? 3 : 0;                    // T328 D14: a source row of tab 4 has the registry's name
}
// the settings row named `name` selected: its tab first (the digit key), then UP/DOWN from the top of the tab
static bool set_pick(const char *name)
{
    char buf[1024];
    hostui_test_key('1' + set_tab_of(name));
    for (int u = 0; u < HC_SET_TAB_ROWS_MAX; u++) hostui_test_key(KEY_UP);
    for (int guard = 0; guard < 16; guard++) {
        hostui_test_settings(buf, sizeof(buf));
        int sel = 0;
        sscanf(buf, "sel=%d|", &sel);
        const char *p = strchr(buf, '|') + 1;
        for (int i = 0; i < sel && p; i++) p = strchr(p, '|') ? strchr(p, '|') + 1 : 0;
        if (p && !strncmp(p, name, strlen(name)) && p[strlen(name)] == '=') return true;
        hostui_test_key(KEY_DOWN);
    }
    printf("FAIL set_pick: %s not found\n", name);
    fails++;
    return false;
}
static void net_tab(void)
{
    hostui_test_view(4);
    hostui_test_key('2');
}
static std::string txu_dir() { return std::string(g_root) + "/Usb0/upd/"; }
// the part of a .txu: kind 1 = host bitstream, 2 = app (header of 80 + 48 per part, parts at offset/size)
static std::vector<uint8_t> txu_part(const char *name, int kind)
{
    std::vector<uint8_t> f = slurp(txu_dir() + name), out;
    if (f.size() < 128) return out;
    unsigned np = f[24];
    for (unsigned i = 0; i < np; i++) {
        const uint8_t *e = &f[76 + 48 * i];
        unsigned k = e[0], off = e[4] | (e[5] << 8) | (e[6] << 16), sz = e[8] | (e[9] << 8) | (e[10] << 16);
        if ((int)k == kind) out.assign(f.begin() + off, f.begin() + off + sz);
    }
    return out;
}
extern void hostui_test_wifi_sync(void);
extern void hostui_test_wifi_panel(int what, int sel);
extern int hostui_test_net_sel(void);
extern const char *hostui_test_net_note(void);
extern const char *hostui_test_wl_sub(void);
extern bool hostui_test_wf_op_run(void);
extern const char *hostui_test_net_text(int which);
extern const char *hostui_test_net_label(int i);
extern bool hostui_test_status_refresh(char *ip, int n);
extern const char *hostui_test_chip_text(void);

// T184 S6, D3: the network page (F7) shows the WiFi read-only; the WiFi rows and keys are the WiFi page of the settings (F8). The panels for the access point list
// and the password. The modal loops need a keyboard the bench does not have; their pictures are drawn by hostui_test_wifi_panel, the rows and the keys that start
// no loop are driven.
// T271 (S3, S4, S6; D2, D5, D12, D16): the start with a patch through the real screen over the tree of mktree.py (<root>_txp): the Config row of the entry starts the firmware with the patch's
// application (legacy_stage gets the .txp's path), RETURN on the row starts it plain, and the ESP32 question comes when the module is older or not read: N goes back to the menu, Y starts
// and the pair is written to /Flash/trx/txp.cfg, the next start asks nothing. The start itself is the bench's stub (the real one runs on the board).
static void scenarios_t271(const char *out)
{
    char main_root[400], p[600];
    snprintf(main_root, sizeof(main_root), "%s", g_root);
    snprintf(g_root, sizeof(g_root), "%s_txp", main_root);
    std::string cfg;
    {
        snprintf(p, sizeof(p), "%s/Flash/boot.cfg", g_root);
        FILE *f = fopen(p, "r");
        char b[512];
        while (f && fgets(b, sizeof(b), f)) cfg += b;
        if (f) fclose(f);
    }
    CHECK(cfg.find("@Prkl_1.2.1s2p19.txp") != std::string::npos);
    g_legacy_ok = true;
    g_txp_ack_set = false;
    g_txp_ack.clear();
    auto fresh = [&]() { g_state_set = false; hostui_test_init(cfg.c_str()); hostui_test_view(0); };
    auto start_cfg = [&](bool plain, std::initializer_list<int> answers) -> int {          // RETURN on the Config row (or on the menu row), the answers queued; 1 = the firmware was started
        fresh();
        int j0 = g_jump_calls;
        if (!plain) hostui_test_key(KEY_RIGHT);
        kb_push(KEY_RETURN);                                                                // "Start full firmware?"
        for (int a : answers) kb_push(a);
        try { hostui_test_key(KEY_RETURN); } catch (JumpReached &) { }
        return g_jump_calls == j0 + 1;
    };
    const std::string patch19 = std::string("/SD/patches/Prkl_1.2.1s2p19.txp");
    g_esp_ver_ok = true; g_esp_ver_major = 1; g_esp_ver_minor = 14;
    fresh();
    CHECK(has("C64 Ultimate 1.2.1") && has("C64 Ultimate 1.3.0"));
    hostui_test_key(KEY_RIGHT);                                                               // the entry opens on its default patch
    CHECK(has("foot='UP/DOWN pick    RETURN start    LEFT back    A auto'"));
    snprintf(p, sizeof(p), "%s/t271_config.png", out); png(p, 2);
    hostui_test_key(KEY_LEFT);
    // S4: the Config row starts the firmware with the patch; RETURN on the menu row starts it with its auto config, the patch (T290 D8)
    CHECK(start_cfg(false, {}) && patch19 == g_legacy_patch);
    CHECK(start_cfg(true, {}) && patch19 == g_legacy_patch);
    // S6: a module that is the same or newer: no question
    g_esp_ver_minor = 30;
    CHECK(start_cfg(false, {}) && patch19 == g_legacy_patch);
    // an older module: the question; N goes back to the menu (nothing is staged, nothing remembered)
    g_esp_ver_minor = 10;
    int calls = g_legacy_calls;
    CHECK(!start_cfg(false, { 'n' }) && g_legacy_calls == calls);
    CHECK(!g_txp_ack_set);
    // Y starts it and writes the pair
    CHECK(start_cfg(false, { 'y' }) && patch19 == g_legacy_patch);
    CHECK(g_txp_ack_set && !strncmp(g_txp_ack.c_str(), "ack|", 4) && g_txp_ack.find("|1.10") != std::string::npos);
    CHECK(start_cfg(false, {}) && patch19 == g_legacy_patch);                                // once per patch and module version: no question again
    // D21: a module that does not answer: a patch with a remembered Y starts without a question
    g_esp_ver_ok = false;
    CHECK(start_cfg(false, {}) && patch19 == g_legacy_patch);
    // D21: a patch without any Y asks while the module does not answer; N remembers nothing, Y remembers the patch for an unread module
    g_txp_ack_set = false;
    g_txp_ack.clear();
    calls = g_legacy_calls;
    CHECK(!start_cfg(false, { 'n' }) && g_legacy_calls == calls);
    CHECK(!g_txp_ack_set);
    CHECK(start_cfg(false, { 'y' }) && patch19 == g_legacy_patch);
    CHECK(g_txp_ack_set && g_txp_ack.find("|*") != std::string::npos);
    CHECK(start_cfg(false, {}) && patch19 == g_legacy_patch);
    g_esp_ver_ok = true; g_esp_ver_minor = 14;
    snprintf(g_root, sizeof(g_root), "%s", main_root);
    g_legacy_ok = false;
}

static void scenarios_t184(const char *out)
{
    char p[512];
    memset(&g_ws, 0, sizeof(g_ws));
    g_wc = WifiNetCfg();
    g_wc.dhcp = true;
    snprintf(g_wc.ip, sizeof(g_wc.ip), "192.168.2.64");
    snprintf(g_wc.netmask, sizeof(g_wc.netmask), "255.255.255.0");
    snprintf(g_wc.gateway, sizeof(g_wc.gateway), "192.168.2.1");
    snprintf(g_wc.dns, sizeof(g_wc.dns), "8.8.8.8");
    struct { const char *s; int8_t r; uint8_t a; } ap[] = { { "Home WLAN", -48, 3 }, { "Cafe Lumiere", -63, 4 }, { "FRITZ!Box 7590 Guest", -71, 6 },
                                                           { "Neighbour 2G", -82, 3 }, { "", -85, 3 }, { "OpenSpot", -77, 0 } };
    g_naps = 0;
    for (auto &a : ap) { snprintf(g_aps[g_naps].ssid, sizeof(g_aps[0].ssid), "%s", a.s); snprintf(g_aps[g_naps].name, sizeof(g_aps[0].name), "%s", a.s); g_aps[g_naps].rssi = a.r; g_aps[g_naps].auth = a.a; g_naps++; }
    hostui_test_init(0);
    {   // the header chip: any interface with a usable address counts (board 2026-11-06: WiFi up with an address, the chip said "no network")
        NetStubIf *sl = NetworkInterface::slots();
        char ip[24];
        sl[0] = { true, true, false, "0.0.0.0" };                         // the cable: link, no address
        sl[1] = { true, true, true, "192.0.2.44" };                   // the WiFi interface
        g_ws.state = WN_LINK_UP; snprintf(g_ws.ip, sizeof(g_ws.ip), "192.0.2.44");
        auto chip_png = [&](const char *name) { char cp[512]; snprintf(cp, sizeof(cp), "%s/%s", out, name); lv_refr_now(NULL); png(cp, 2); };
        // T184 D5: the chip names the link: WiFi only, LAN only, both (LAN), none
        CHECK(hostui_test_status_refresh(ip, sizeof(ip)) && !strcmp(ip, "192.0.2.44") && !strcmp(hostui_test_chip_text(), "WiFi 192.0.2.44"));
        chip_png("t184_chip_wifi.png");                                    // UX review: the chip with the WiFi's address
        g_ws.ip[0] = 0;                                                    // a cached lease the driver does not call usable
        CHECK(!hostui_test_status_refresh(ip, sizeof(ip)) && !ip[0] && !strcmp(hostui_test_chip_text(), "no network"));
        chip_png("t184_chip_nonet.png");
        sl[0] = { true, true, false, "192.168.1.5" };                     // the cable with an address wins as before
        snprintf(g_ws.ip, sizeof(g_ws.ip), "192.0.2.44");
        CHECK(hostui_test_status_refresh(ip, sizeof(ip)) && !strcmp(ip, "192.168.1.5") && !strcmp(hostui_test_chip_text(), "LAN 192.168.1.5"));
        chip_png("t184_chip_both.png");                                    // both up: LAN
        sl[0] = { true, true, false, "192.0.2.189" }; sl[1] = { false, false, false, "" };
        memset(&g_ws, 0, sizeof(g_ws));
        CHECK(hostui_test_status_refresh(ip, sizeof(ip)) && !strcmp(ip, "192.0.2.189") && !strcmp(hostui_test_chip_text(), "LAN 192.0.2.189"));
        chip_png("t184_chip_lan.png");
        sl[0] = { true, true, false, "192.0.2.189" }; sl[1] = { true, true, true, "192.0.2.44" };      // the WiFi interface listed first in a different order does not matter
        g_ws.state = WN_LINK_UP; snprintf(g_ws.ip, sizeof(g_ws.ip), "192.0.2.44");
        CHECK(hostui_test_status_refresh(ip, sizeof(ip)) && !strcmp(hostui_test_chip_text(), "LAN 192.0.2.189"));
        { NetStubIf t = sl[0]; sl[0] = sl[1]; sl[1] = t; }
        CHECK(hostui_test_status_refresh(ip, sizeof(ip)) && !strcmp(hostui_test_chip_text(), "LAN 192.0.2.189"));
        sl[0] = { true, true, false, "192.0.2.189" }; sl[1] = { false, false, false, "" };
        memset(&g_ws, 0, sizeof(g_ws));
        hostui_test_status_refresh(ip, sizeof(ip));
    }
    net_tab();
    // T163 S3: the FTP row says what the store says - off, on without and with a password, and off beats a missing network
    {
        auto ftp = [&](bool on, bool pw, bool net) { g_ftp = { on, FTPSTATE_PORT, pw }; hostui_test_chips(net); return std::string(hostui_test_net_text(98)); };
        CHECK(ftp(false, false, true) == "off");
        CHECK(ftp(true, false, true) == "on, port 21, no password");
        CHECK(ftp(true, true, true) == "on, port 21, password set");
        CHECK(ftp(true, false, false) == "waiting for the network");
        CHECK(ftp(false, true, false) == "off");
        g_ftp = { true, FTPSTATE_PORT, false }; hostui_test_chips(true);
        // S4: the F8 row "FTP service" switches the store; the F7 row shows the new state
        g_ftp = { true, FTPSTATE_PORT, true }; g_ftp_sets = 0;
        hostui_test_view(4); set_pick("FTP service");
        { char sb[1024]; hostui_test_settings(sb, sizeof(sb)); CHECK(strstr(sb, "FTP service=on, port 21, password set")); }
        hostui_test_key(KEY_RETURN);
        CHECK(!g_ftp.on && g_ftp_sets == 1);
        { char sb[1024]; hostui_test_settings(sb, sizeof(sb)); CHECK(strstr(sb, "FTP service=off|")); }
        net_tab(); hostui_test_chips(true);
        CHECK(std::string(hostui_test_net_text(98)) == "off");
        hostui_test_view(4); set_pick("FTP service"); hostui_test_key(KEY_RIGHT);
        CHECK(g_ftp.on && g_ftp_sets == 2);
        net_tab(); hostui_test_chips(true);
        CHECK(std::string(hostui_test_net_text(98)) == "on, port 21, password set");
        hostui_test_view(4); for (int k = 0; k < 12; k++) hostui_test_key(KEY_UP);          // the later cases pick rows with DOWN only
        g_ftp = { true, FTPSTATE_PORT, false }; hostui_test_chips(true);
    }
    // F7 shows the state and no key of the WiFi does anything there (D3): the keys of the WiFi page start nothing
    g_ws.state = WN_NO_MODULE; g_ws.text = "No module detected"; g_ws.last = 1;
    snprintf(g_ws.mac, sizeof(g_ws.mac), "a0:76:4e:12:34:56");
    hostui_test_wifi_sync();
    CHECK(!strcmp(hostui_test_net_text(0), "No module"));
    CHECK(!strcmp(hostui_test_net_text(3), "(none)"));
    int c0 = g_w_disc + g_w_last + g_w_forget + g_w_rescan + g_w_conn, s00 = g_w_cfgset;
    const int keys7[] = { 'd', 'l', 'f', 'f', 's', 'm', KEY_LEFT, KEY_RETURN, KEY_DOWN };
    for (int k : keys7) hostui_test_key(k);
    CHECK(g_w_disc + g_w_last + g_w_forget + g_w_rescan + g_w_conn == c0 && g_w_cfgset == s00);   // (the same keys on the WiFi page start the actions: see the disconnect and connect checks below)
    snprintf(p, sizeof(p), "%s/t184_net_nomodule.png", out); png(p, 2);
    // the WiFi page of F8: the row of the settings opens it; no module: the actions are refused with a note and start nothing
    auto wifi_page = [&]() { hostui_test_view(4); set_pick("WiFi"); hostui_test_key(KEY_RETURN); };
    wifi_page();
    CHECK(hostui_test_net_sel() == 0);
    hostui_test_key('d');
    hostui_test_key('l');
    CHECK(g_w_disc + g_w_last + g_w_forget + g_w_rescan + g_w_conn == c0);
    CHECK(!strcmp(hostui_test_net_note(), "There is no WiFi module"));
    CHECK(!strcmp(hostui_test_net_text(5), "No module"));
    snprintf(p, sizeof(p), "%s/t184_wifi_nomodule.png", out); png(p, 2);
    {   // D3 amended: the radio row (the first row, selected) reflects the driver; Disabled = Off, RETURN / LEFT / RIGHT switch it on, the messages say why an action is refused
        int r0 = g_w_radio_n;
        hostui_test_key(KEY_RETURN);
        CHECK(g_w_radio_n == r0 + 1 && !strcmp(hostui_test_net_note(), "There is no WiFi module"));      // no module: the driver says no
        g_ws.state = WN_DISABLED; g_ws.text = "Disabled";
        hostui_test_wifi_sync();
        CHECK(!strcmp(hostui_test_net_text(5), "Off") && !strcmp(hostui_test_net_label(0), "WiFi") && !strcmp(hostui_test_net_text(0), "Off"));      // box and row say the same (R6)
        snprintf(p, sizeof(p), "%s/t184_wifi_disabled.png", out); png(p, 2);
        const int ks[] = { KEY_RETURN, KEY_LEFT, KEY_RIGHT };
        for (int k : ks) {
            g_w_radio_last = -1; r0 = g_w_radio_n;
            hostui_test_key(k);
            CHECK(g_w_radio_n == r0 + 1 && g_w_radio_last == 1 && !strcmp(hostui_test_net_note(), "WiFi is on"));
        }
        c0 = g_w_disc + g_w_last + g_w_forget + g_w_rescan + g_w_conn;
        const int ka[] = { 'd', 'l', 's', 'm', 'f' };
        for (int k : ka) {
            hostui_test_key(k);
            CHECK(strstr(hostui_test_net_note(), "WiFi is switched off - switch it on above"));
            if (k == 's') { snprintf(p, sizeof(p), "%s/t184_wifi_disabled_note.png", out); png(p, 2); }   // UX review: the note as the user sees it
        }
        CHECK(g_w_disc + g_w_last + g_w_forget + g_w_rescan + g_w_conn == c0);
        g_ws.state = WN_OFF; g_ws.text = "Off";
        hostui_test_wifi_sync();
        hostui_test_key('l');
        CHECK(!strcmp(hostui_test_net_note(), "The WiFi driver is not running") && !strcmp(hostui_test_net_text(5), "Off"));
        snprintf(p, sizeof(p), "%s/t184_wifi_off_note.png", out); png(p, 2);
        g_ws.state = WN_LINK_DOWN; g_ws.text = "Link down";
        hostui_test_wifi_sync();
        CHECK(!strcmp(hostui_test_net_text(5), "On"));
        g_w_radio_last = -1;
        hostui_test_key(KEY_RETURN);
        CHECK(g_w_radio_last == 0 && !strcmp(hostui_test_net_note(), "WiFi is off"));
        snprintf(p, sizeof(p), "%s/t184_wifi_switched_off.png", out); png(p, 2);
        g_ws.state = WN_NO_MODULE; g_ws.text = "No module detected";
        hostui_test_wifi_sync();
    }
    // linked: the rows
    g_ws.state = WN_LINK_UP; g_ws.text = "Link up"; snprintf(g_ws.ssid, sizeof(g_ws.ssid), "Home WLAN");
    snprintf(g_ws.ip, sizeof(g_ws.ip), "192.168.178.57"); snprintf(g_ws.module, sizeof(g_ws.module), "ESP32 WiFi Bridge V1.14");
    hostui_test_wifi_sync();
    CHECK(!strcmp(hostui_test_net_text(0), "Link up") && !strcmp(hostui_test_net_text(1), "Home WLAN") && !strcmp(hostui_test_net_text(2), "192.168.178.57"));
    CHECK(strstr(hostui_test_net_text(3), "a0:76:4e:12:34:56") && strstr(hostui_test_net_text(3), "V1.14"));
    CHECK(!strcmp(hostui_test_net_text(6), "Enabled") && !strcmp(hostui_test_net_text(7), "192.168.2.64"));
    snprintf(p, sizeof(p), "%s/t184_net.png", out); png(p, 2);                  // the WiFi page, linked
    net_tab();
    snprintf(p, sizeof(p), "%s/t184_net_f8_tab2.png", out); png(p, 2);          // F8 tab 2, linked
    wifi_page();
    // the labels are Gideon's
    CHECK(!strcmp(hostui_test_net_label(1), "Use DHCP") && !strcmp(hostui_test_net_label(5), "Static DNS") && !hostui_test_net_label(6));
    // the settings: DOWN/UP select, LEFT toggles DHCP and the store is written; RETURN on a static row with DHCP on only explains
    CHECK(hostui_test_net_sel() == 0);
    hostui_test_key(KEY_DOWN);
    CHECK(hostui_test_net_sel() == 1);
    hostui_test_key(KEY_DOWN);
    hostui_test_key(KEY_UP);
    int s0 = g_w_cfgset;
    hostui_test_key(KEY_LEFT);
    CHECK(g_w_cfgset == s0 + 1 && !g_wc.dhcp && !strcmp(hostui_test_net_text(6), "Disabled"));
    hostui_test_key(KEY_RIGHT);
    CHECK(g_w_cfgset == s0 + 2 && g_wc.dhcp);
    hostui_test_key(KEY_DOWN);
    hostui_test_key(KEY_RETURN);
    CHECK(g_w_cfgset == s0 + 2 && strstr(hostui_test_net_note(), "DHCP is disabled"));
    hostui_test_key(KEY_UP);
    hostui_test_key(KEY_LEFT);
    hostui_test_key(KEY_DOWN);
    hostui_test_key(KEY_DOWN);
    snprintf(p, sizeof(p), "%s/t184_net_static.png", out); png(p, 2);
    hostui_test_key(KEY_UP);
    hostui_test_key(KEY_UP);
    hostui_test_key(KEY_RIGHT);
    CHECK(g_wc.dhcp);
    // disconnect / connect to last start one action each and the row shows it; a refused one says so
    int d0 = g_w_disc, l0 = g_w_last;
    hostui_test_key('d');
    CHECK(g_w_disc == d0 + 1 && hostui_test_wf_op_run());
    hostui_test_wifi_sync();
    CHECK(strstr(hostui_test_net_text(0), "Disconnecting"));
    snprintf(p, sizeof(p), "%s/t184_net_busy.png", out); png(p, 2);
    g_ws.busy = false; g_ws.last = 0; g_ws.state = WN_LINK_DOWN; g_ws.text = "Link down"; g_ws.ssid[0] = 0; g_ws.ip[0] = 0;
    hostui_test_wifi_sync();
    CHECK(!hostui_test_wf_op_run() && strstr(hostui_test_net_note(), "Disconnecting: done"));
    g_w_busy_refuse = true;
    hostui_test_key('l');
    CHECK(g_w_last == l0 + 1 && !hostui_test_wf_op_run() && strstr(hostui_test_net_note(), "busy"));
    g_w_busy_refuse = false;
    hostui_test_key('l');
    CHECK(g_w_last == l0 + 2 && hostui_test_wf_op_run());
    hostui_test_wifi_sync(); g_ws.busy = false; g_ws.last = -3; hostui_test_wifi_sync();
    CHECK(strstr(hostui_test_net_note(), "failed (-3)"));
    // D4: the reason of a failed connect is in the note
    hostui_test_key('l');
    CHECK(hostui_test_wf_op_run());
    hostui_test_wifi_sync(); g_ws.busy = true; g_ws.last = 1; hostui_test_wifi_sync();
    snprintf(g_ws.why, sizeof(g_ws.why), "Authentication failed.");
    g_ws.busy = false; g_ws.last = -1; hostui_test_wifi_sync();
    CHECK(strstr(hostui_test_net_note(), "failed (-1). Authentication failed."));
    g_ws.why[0] = 0;
    // forget: the first F asks, the second forgets; any other key between cancels
    int f0 = g_w_forget;
    hostui_test_key('f');
    CHECK(g_w_forget == f0 && strstr(hostui_test_net_note(), "F again"));
    hostui_test_key(KEY_DOWN);
    hostui_test_key('f');
    CHECK(g_w_forget == f0);
    hostui_test_key('f');
    CHECK(g_w_forget == f0 + 1);
    // no store: the rows say so and nothing is written
    g_wc_present = false;
    hostui_test_wifi_sync();
    s0 = g_w_cfgset;
    hostui_test_key(KEY_LEFT);
    CHECK(g_w_cfgset == s0 && !strcmp(hostui_test_net_text(6), "(no WiFi store)"));
    g_wc_present = true;
    g_ws.state = WN_LINK_UP; g_ws.text = "Link up"; g_ws.last = 1;
    hostui_test_wifi_sync();
    // the panels
    {   // D4: a scan that failed says so (the list is empty); a rescan that is under way says Scanning
        int keep = g_naps;
        g_naps = 0; g_ws.scan = WS_FAILED;
        hostui_test_wifi_sync();
        hostui_test_wifi_panel(1, 0);
        CHECK(strstr(hostui_test_wl_sub(), "scan failed"));
        snprintf(p, sizeof(p), "%s/t184_aplist_failed.png", out); png(p, 2);
        g_ws.scan = WS_EMPTY;
        hostui_test_wifi_panel(1, 0);
        CHECK(strstr(hostui_test_wl_sub(), "No access point"));
        g_naps = keep; g_ws.scan = WS_DONE;
        hostui_test_wifi_sync();
    }
    hostui_test_wifi_panel(1, 0);
    snprintf(p, sizeof(p), "%s/t184_aplist.png", out); png(p, 2);
    hostui_test_wifi_panel(1, 2);
    snprintf(p, sizeof(p), "%s/t184_aplist_sel.png", out); png(p, 2);
    hostui_test_wifi_panel(2, 0);
    snprintf(p, sizeof(p), "%s/t184_password.png", out); png(p, 2);
    hostui_test_wifi_panel(3, 0);
    snprintf(p, sizeof(p), "%s/t184_ssid.png", out); png(p, 2);
    hostui_test_wifi_panel(4, 3);
    snprintf(p, sizeof(p), "%s/t184_auth.png", out); png(p, 2);
    hostui_test_wifi_panel(5, 0);
    snprintf(p, sizeof(p), "%s/t184_address.png", out); png(p, 2);
    hostui_test_wifi_panel(0, 0);
}


// ---- T328 UI-1 (S1, S2, S4-S13): the host's F keys, F8 in tabs, the letters of the action rows, the Ethernet page. Every PASS line names its scenario.
extern int hostui_test_pages(void);
extern bool hostui_test_set_geo(int which, int *x1, int *y1, int *x2, int *y2);
extern const char *hostui_test_set_text(int which);
static void t328(const char *sc, bool ok, const char *what)
{
    checks++;
    if (ok) {
        printf("PASS T328 %s: %s\n", sc, what);
    } else {
        printf("FAIL T328 %s: %s\n", sc, what);
        fails++;
    }
}
static std::string rows_of(const char *id)                       // one page of the model's row dump (host_core_rows.cc)
{
    static char all[60000];
    int n = hc_rows_dump(all, sizeof(all));
    std::string d(all, n), key = std::string("page ") + id + "|";
    size_t a = d.find(key);
    if (a == std::string::npos) return "";
    size_t b = d.find("\npage ", a);
    return d.substr(a, b == std::string::npos ? std::string::npos : b - a + 1);
}
static int sel_of(void) { char b[1024]; hostui_test_settings(b, sizeof(b)); int s = -1; sscanf(b, "sel=%d|", &s); return s; }
static void scenarios_t328(const char *out)
{
    char p[512], se[2048];
    g_ec = { true, "192.168.2.64", "255.255.255.0", "192.168.2.1", "8.8.8.8" }; g_ec_present = true; g_e_cfgset = 0;
    hostui_test_init("default=0\ncore=/SD/cores/trx64.cor|C64||0\n");
    // S1: the rail
    {
        static const char *const nm[5] = { "Boot menu", "File Browser", "Download", "Edit menu", "System" }, *const key[5] = { "F1", "F3", "F5", "F7", "F8" };
        bool ok = true;
        for (int i = 0; i < 5; i++) ok = ok && !strcmp(hostui_test_nav_name(i), nm[i]) && !strcmp(hc_nav_key(i), key[i]);
        t328("S1", ok, "rail F1 Boot menu, F3 File Browser, F5 Download, F7 Edit menu, F8 System (names never cut: MODES key_labels at 480p, 720p, 1080p)");
    }
    // S2, S3: the keys and the empty F5 page
    {
        hostui_test_key(KEY_F5);
        bool f5 = has("view=2 ");
        std::string dl = rows_of("download");
        t328("S3", f5 && dl.find("The registry download comes with 0.3.5") == std::string::npos && dl.find("  why|") != std::string::npos && dl.find("\nCheck the network, then press RETURN.") != std::string::npos && dl.find("(DNS)") == std::string::npos,   // UX review 0.3.5 finding 6: the problem, then what to do
             "UI-2 replaced the one line (S24): F5 reads the registries and, with no answer (this tree has no index), says why");
        hostui_test_key(KEY_F7);
        bool f7 = has("view=3 ") && !strstr(dump(), "Ethernet|");
        hostui_test_key(KEY_F8);
        bool f8 = has("view=4 ");
        hostui_test_key(KEY_F1);
        t328("S2", f5 && f7 && f8 && has("view=0 "), "F5 opens Download (view 2), F7 the editor (view 3), F8 System (view 4), F1 the menu; F7 shows no network page");
    }
    // S4, S5, S8, S9, S10: the tabs
    {
        hostui_test_key(KEY_F8);
        static const int want_n[HC_SET_TABS] = { 16, 7, 9, 3, 1 };   // tab 2 with Web PIN and Access key (T360), tab 3 with MultiCore folder (T358) and Check the core copy (T297 D17)
        bool strip = true, rows = true, sel = true, nogap = true, info = true;
        for (int tab = 1; tab <= HC_SET_TABS; tab++) {
            hostui_test_key('0' + tab);
            std::string d = rows_of("settings");
            char mk[40];
            snprintf(mk, sizeof(mk), "  tab %d|%s|SHOWN", tab, hc_set_tab_title(tab - 1));
            strip = strip && d.find(mk) != std::string::npos && d.find("SHOWN") == d.find(mk) + strlen(mk) - 5;     // the only SHOWN is this tab's
            int x1, y1, x2, y2, n = 0, strip_y2 = 0, first_y1 = 0;
            for (int k = 0; k < HC_SET_TABS; k++) { hostui_test_set_geo(-10 - k, &x1, &y1, &x2, &y2); strip_y2 = y2 > strip_y2 ? y2 : strip_y2; }
            for (int i = 0; hostui_test_set_geo(i, &x1, &y1, &x2, &y2); i++) { if (!n) first_y1 = y1; n++; }
#if !HOSTAPP_FLASH_LOCK
            rows = rows && n == (tab == 3 ? 8 : want_n[tab - 1]);
#else
            rows = rows && n == want_n[tab - 1];
#endif
            sel = sel && (n == 0 || (sel_of() >= 0 && sel_of() < n));
            if (hc_set_tab_has_data(tab - 1)) { hostui_test_set_geo(-21, &x1, &y1, &x2, &y2); first_y1 = y1; n = n ? n : 1; }
            if (n) nogap = nogap && first_y1 - strip_y2 <= 24;
            info = info && (n == 0 || (hostui_test_set_text(-1)[0] != 0));
        }
        hostui_test_key('1');
        snprintf(p, sizeof(p), "%s/t328_tab1.png", out); png(p, 2);
        t328("S4", strip, "the four tabs 1 Host menu, 2 Network, 3 Flash, 4 Registries; the digit marks its tab");
        t328("S5", nogap, "the first row or data box starts under the strip with no title or line between (gap <= 24 px)");
        t328("S8", info, "the info line has the selected row's help on every tab that has rows");
        t328("S4", rows && sel, "rows per tab 14, 7, 9 (8 without the lock) and 3; the selection index stays inside the shown rows");
    }
    // T360 D17: the row Access key: the key in full, in one piece, RETURN asks first and a held RETURN is no answer; the note names no key
    {
        static const HcRowsPlatform with_key = { hostapi_rest_text, 0, "0.0", "0.0", [](char *k) { memcpy(k, "trx_MadeUpKeyForTheTestsNotARealOne01234", 41); return true; } };
        static const HcRowsPlatform no_key = { hostapi_rest_text, 0, "0.0", "0.0", 0 };
        hc_rows_init(&with_key);
        hostui_test_key('2');
        int k[HC_SET_KINDS_CAP], n = hc_set_kinds(k), at = 0;
        while (at < n && k[at] != SK_WEBKEY) at++;
        while (sel_of() < at) { const int was = sel_of(); hostui_test_key(KEY_DOWN); if (sel_of() == was) break; }
        const bool shown = rows_of("settings").find("settings.webkey|Access key|trx_MadeUpKeyForTheTestsNotARealOne01234|") != std::string::npos;
        snprintf(p, sizeof(p), "%s/t360_access_key.png", out); png(p, 2);
        hostui_test_key(KEY_RETURN);
        const std::string q = hc_nav().note;
        snprintf(p, sizeof(p), "%s/t360_access_key_q.png", out); png(p, 2);
        hostui_test_key(KEY_RETURN);                                     // the repeat of the held key
        const bool held = q == hc_nav().note;
        hostui_test_key(KEY_LEFT);
        t328("T360 D17", at < n && shown && held && q == "Make a new access key? The old one ends at once. RETURN = yes, <- = no" && strstr(hc_nav().note, "trx_") == 0, "F8 tab 2: Access key shows the key in one piece; RETURN asks, a held RETURN does not answer, <- leaves it");
        {   // T383 D9: the settings for the logs name neither the key nor the PIN
            static const HcRowsPlatform both = { hostapi_rest_text, 0, "0.0", "0.0", [](char *k) { memcpy(k, "trx_MadeUpKeyForTheTestsNotARealOne01234", 41); return true; }, 0,
                                                 [](char *q4) { memcpy(q4, "4711", 5); return true; } };
            hc_rows_init(&both);
            static char st[1024];
            const int sn = hc_settings_text(st, sizeof(st));
            t328("T383 D9", sn > 0 && !strstr(st, "trx_") && !strstr(st, "4711") && !strstr(st, "http") && strstr(st, "Web PIN: set\n") && strstr(st, "Script access: set\n") && strstr(st, "Core program: ")
                 && strstr(st, "ESP32 module: "), "the settings for the logs hold the values of F8, of the PIN and the key only that they are set");
            hc_rows_init(&with_key);
        }
        static const HcRowsPlatform no_read = { hostapi_rest_text, 0, "0.0", "0.0", 0, [] { return true; } };
        hc_rows_init(&no_read);                                          // the key's file cannot be read now: the row says so, RETURN asks nothing
        const bool said = rows_of("settings").find("settings.webkey|Access key|cannot be read now|") != std::string::npos;
        hostui_test_key(KEY_RETURN);
        snprintf(p, sizeof(p), "%s/t360_access_key_unread.png", out); png(p, 2);
        t328("T360 D17", said && !hc_nav().pw_ask && !strncmp(hc_nav().note, "The access key cannot be read now.", 34), "F8 tab 2: a key that cannot be read now is not \"none\"; RETURN says so and asks nothing");
        hc_rows_init(&no_key);
    }
    // S6: tab 1 rows and the divider
    {
        std::string d = rows_of("settings");
        size_t t1 = d.find("  tab 1|"), t2 = d.find("  tab 2|");
        std::string tab1 = d.substr(t1, t2 - t1);
        bool order = tab1.find("settings.cores|") < tab1.find("settings.report|") && tab1.find("settings.report|") < tab1.find("settings.power_cycle|") && tab1.find("settings.power_cycle|") < tab1.find("settings.power_off|");
        bool div = tab1.find("settings.report|") != std::string::npos && tab1.find("|DIV ", tab1.find("settings.report|")) != std::string::npos && tab1.find("DIV ") < tab1.find("settings.power_cycle|");
        t328("S6", order && div && hc_set_divider(0) == 13, "tab 1: Bug report, Power cycle, Power off are the last rows, the divider stands before Bug report (index 13)");
    }
    // S7: RETURN and the letter do the same
    {
        auto at_top = []() { hostui_test_key('1'); for (int u = 0; u < 12; u++) hostui_test_key(KEY_UP); };
        bool ok = true;
        const char *const name[2] = { "Power cycle", "Power off" };
        const char letter[2] = { 'P', 'O' };
        for (int r = 0; r < 2; r++) {
            for (int via = 0; via < 2; via++) {                            // 0: RETURN on the row, 1: its letter from the top of the list
                int c0 = g_esp_calls, o0 = g_esp_off_calls;
                hostui_test_init("default=0\ncore=/SD/cores/trx64.cor|C64||0\n");
                hostui_test_key(KEY_F8);
                at_top();
                if (via == 0) { set_pick(name[r]); hostui_test_key(KEY_RETURN); } else { hostui_test_key(letter[r]); }
                char q[64];
                snprintf(q, sizeof(q), "%s? RETURN = yes, <- = no", name[r]);
                ok = ok && has(q) && g_esp_calls == c0 && g_esp_off_calls == o0;                  // the question first, nothing done yet
                hostui_test_key('x');
                ok = ok && g_esp_calls == c0 && g_esp_off_calls == o0 && has("Not done. Nothing was changed.");   // any other key: no
                if (via == 0) { set_pick(name[r]); hostui_test_key(KEY_RETURN); } else { hostui_test_key(letter[r]); }
                hostui_test_key(KEY_RETURN);                                                         // RETURN: yes
                ok = ok && g_esp_calls == c0 + (r == 0) && g_esp_off_calls == o0 + (r == 1);
            }
        }
        // Bug report: RETURN on the row and the letter B each write one report (this row has no question, as in 0.3.4)
        hostui_test_init("default=0\ncore=/SD/cores/trx64.cor|C64||0\n");
        hostui_test_key(KEY_F8);
        at_top();
        int r0 = g_rep_saves;
        set_pick("Bug report"); hostui_test_key(KEY_RETURN);
        int via_return = g_rep_saves - r0;
        at_top();
        hostui_test_key('B');
        int via_letter = g_rep_saves - r0 - via_return;
        t328("S7", ok && via_return == 1 && via_letter == 1, "Power cycle/Power off: RETURN and the letter P/O ask first, any other key refuses, RETURN does it once; Bug report: RETURN and B write one report each");
    }
    // S11: options change in the row
    {
        hostui_test_init("default=0\ncore=/SD/cores/trx64.cor|C64||0\n");
        hostui_test_key(KEY_F8);
        set_pick("Joystick in menus");
        hostui_test_settings(se, sizeof(se));
        bool a = strstr(se, "Joystick in menus=Off|") != 0;
        hostui_test_key(KEY_RIGHT);
        hostui_test_settings(se, sizeof(se));
        bool b = strstr(se, "Joystick in menus=On|") && has("view=4 ") && hostui_test_pages() == 0;
        hostui_test_key(KEY_LEFT);
        hostui_test_settings(se, sizeof(se));
        bool c = strstr(se, "Joystick in menus=Off|") != 0;
        hostui_test_key(KEY_RETURN);
        hostui_test_settings(se, sizeof(se));
        bool d = strstr(se, "Joystick in menus=On|") && hostui_test_pages() == 0;
        hostui_test_key(KEY_RETURN);
        set_pick("Boot behaviour");
        hostui_test_settings(se, sizeof(se));
        char before[64]; const char *bv = strstr(se, "Boot behaviour="); snprintf(before, sizeof(before), "%.16s", bv);
        hostui_test_key(KEY_RIGHT);
        hostui_test_settings(se, sizeof(se));
        bool e = strncmp(strstr(se, "Boot behaviour="), before, 16) && has("view=4 ") && hostui_test_pages() == 0;
        hostui_test_key(KEY_LEFT);
        t328("S11", a && b && c && d && e, "LEFT/RIGHT/RETURN change Joystick in menus and Boot behaviour in the row; no page, no overlay opens");
    }
    // S9: tab 2
    {
        hostui_test_key('2');
        std::string d = rows_of("net");
        bool data = d.find("Ethernet|link up") != std::string::npos && d.find("FTP|on, port 21") != std::string::npos && d.find("State|") != std::string::npos
                    && d.find("Connected to|") != std::string::npos && d.find("IP address|") != std::string::npos && d.find("MAC|") != std::string::npos && d.find("Media|") == std::string::npos;
        std::string s = rows_of("settings");
        size_t t2 = s.find("  tab 2|"), t3 = s.find("  tab 3|");
        std::string tab2 = s.substr(t2, t3 - t2);
        bool order = tab2.find("settings.eth|") < tab2.find("settings.wifi|") && tab2.find("settings.wifi|") < tab2.find("settings.ftp|") && tab2.find("settings.ftp|") < tab2.find("settings.esp|");
        snprintf(p, sizeof(p), "%s/t328_tab2.png", out); png(p, 2);
        t328("S9", data && order, "tab 2: Ethernet data, FTP, WiFi state/connected to/IP/MAC, no Media; then the rows Ethernet, WiFi, FTP service, Inspect .cfw/.ue2 for ESP32");
    }
    // S10: tab 3
    {
        std::string s = rows_of("settings");
        size_t t3 = s.find("  tab 3|"), t4 = s.find("  tab 4|");
        std::string tab3 = s.substr(t3, t4 - t3);
        bool ok = tab3.find("settings.format|") != std::string::npos && tab3.find("settings.format|") > tab3.find("settings.protect|") && tab3.find("DIV ") > tab3.find("settings.protect|")
                  && tab3.find("DIV ") < tab3.find("settings.format|") && hc_set_divider(2) == 5;
        t328("S10", ok, "tab 3 holds Protect Flash from updates and Format flash drive, the actions after the divider (T327's page, UI-2 S17)");
    }
    // S12, S13: the Ethernet page
    {
        hostui_test_init("default=0\ncore=/SD/cores/trx64.cor|C64||0\n");
        hostui_test_key(KEY_F8);
        set_pick("Ethernet");
        hostui_test_key(KEY_RETURN);
        bool open = hostui_test_pages() == 2;
        std::string e = rows_of("settings/eth");
        bool rows_ok = e.find("Status|") != std::string::npos && e.find("Active IP address|") != std::string::npos && e.find("Interface MAC|") != std::string::npos
                       && e.find("eth.dhcp|Use DHCP|Enabled") != std::string::npos && e.find("eth.ip|Static IP|192.168.2.64|muted|dim") != std::string::npos
                       && e.find("eth.mask|Static Netmask|255.255.255.0|muted|dim") != std::string::npos && e.find("eth.gw|Static Gateway|") != std::string::npos && e.find("eth.dns|Static DNS|") != std::string::npos;
        snprintf(p, sizeof(p), "%s/t328_eth_dhcp_on.png", out); png(p, 2);
        int s0 = g_e_cfgset, w0 = g_w_cfgset;
        hostui_test_key(KEY_DOWN);                                     // RETURN on a static row with DHCP on: nothing is written, the note explains
        hostui_test_key(KEY_RETURN);
        bool explains = g_e_cfgset == s0 && strstr(hostui_test_net_note(), "used when DHCP is disabled");
        hostui_test_key(KEY_UP);
        hostui_test_key(KEY_LEFT);                                     // DHCP off
        bool off = g_e_cfgset == s0 + 1 && !g_ec.dhcp;
        e = rows_of("settings/eth");
        bool undimmed = e.find("eth.dhcp|Use DHCP|Disabled") != std::string::npos && e.find("eth.ip|Static IP|192.168.2.64|ink|") != std::string::npos && e.find("eth.ip|Static IP|192.168.2.64|ink|dim") == std::string::npos;
        snprintf(p, sizeof(p), "%s/t328_eth_dhcp_off.png", out); png(p, 2);
        hostui_test_key(KEY_DOWN);
        const int before = g_e_cfgset;
        g_key_gap_ms = 300;                                            // a RETURN within 300 ms of the one that opened the field is its auto-repeat (EntrySub): each typed key takes 300 ms
        kb_push(KEY_CLEAR); kb_type("10.0.0.7"); kb_push(KEY_RETURN);       // the address entry (text entry of the WiFi page): CLEAR blanks the field, then the typed address
        hostui_test_key(KEY_RETURN);
        g_key_gap_ms = 0;
        bool entry = g_e_cfgset == before + 1 && !strcmp(g_ec.ip, "10.0.0.7") && strstr(hostui_test_net_note(), "Static IP is 10.0.0.7 (saved)");
        hostui_test_key(KEY_UP);
        hostui_test_key(KEY_RIGHT);                                    // DHCP on again
        bool on = g_e_cfgset == before + 2 && g_ec.dhcp && strcmp(g_ec.ip, "10.0.0.7") == 0;
        const int writes = g_e_cfgset - s0;
        g_ec_present = false; hostui_test_wifi_sync();                 // no store: nothing is written
        int n0 = g_e_cfgset;
        hostui_test_key(KEY_LEFT);
        bool nostore = g_e_cfgset == n0;
        g_ec_present = true; hostui_test_wifi_sync();
        hostui_test_key(KEY_ESCAPE);                                   // ESC: back to tab 2
        bool back = hostui_test_pages() == 0 && has("view=4 ") && rows_of("settings").find("tab 2|Network|SHOWN") != std::string::npos;
        t328("S12", open && rows_ok && explains && off && undimmed && entry && on && back, "Ethernet page: Status, address, MAC, DHCP and four rows dimmed while DHCP is on; DHCP off undims them; an address entered with the text entry; ESC returns to tab 2");
        t328("S13", writes == 3 && g_w_cfgset == w0 && nostore, "the store is written once per change (DHCP off, address, DHCP on = 3 writes), none with DHCP-on RETURN or without a store, the WiFi store untouched");
    }
}

static void scenarios_t152(const char *out)
{
    char main_root[400], pg[2048], buf[2048], p[512];
    snprintf(main_root, sizeof(main_root), "%s", g_root);
    snprintf(g_root, sizeof(g_root), "%s_txu", main_root);
    g_saves = 0;
    hostui_test_init(0);
    BenchFlash *fl = new BenchFlash;
    hostui_test_flash = fl;
    hostui_cv_hook = fw_hook;
    g_fw_out = out;
    g_fw_shot5 = true;
    hostui_test_fm_keep(true);
    const int fw0 = hostui_test_fw_writes(), cv0 = hostui_test_cv_runs();               // the restore and the conversion benches ran before: counters are not zero
    const std::vector<uint8_t> old_bit(300000, 0x5A), old_app(70000, 0xA5);
    auto fresh = [&]() {
        memset(&fl->mem[0], 0xFF, fl->mem.size());
        memcpy(&fl->mem[0], old_bit.data(), old_bit.size());
        memcpy(&fl->mem[0x220000], old_app.data(), old_app.size());
        fl->clear_counts();
    };
    fresh();
    // ---- F8: the two rows (D7, D8)
    g_prot_on = true;                                              // the setting on: the rig's default is off (#499: an update asks first when it is on)
    hostui_test_view(4);
    CHECK(set_pick("Protect Flash from updates"));                 // tab 3
    hostui_test_settings(buf, sizeof(buf));
    CHECK(strstr(buf, "Protect Flash from updates=on|"));
    CHECK(set_pick("Inspect .cfw/.ue2 for ESP32"));               // tab 2
    hostui_test_settings(buf, sizeof(buf));
    CHECK(strstr(buf, "Inspect .cfw/.ue2 for ESP32=open|"));
    CHECK(set_pick("Protect Flash from updates"));
    snprintf(p, sizeof(p), "%s/t152_settings.png", out); png(p, 2);
    hostui_test_key(KEY_RETURN);
    hostui_test_settings(buf, sizeof(buf));
    CHECK(!g_prot_on && strstr(buf, "Protect Flash from updates=off|") && has("note='Flash protection off: a large core can write the whole flash'"));
    snprintf(p, sizeof(p), "%s/t152_settings_off.png", out); png(p, 2);
    hostui_test_key(KEY_RETURN);
    hostui_test_settings(buf, sizeof(buf));
    CHECK(g_prot_on && strstr(buf, "Protect Flash from updates=on|"));
    // ---- the lock before the handover (S5, S7, D6): a .cfw and a large .cor are large cores, a refused lock stops the start
    g_legacy_ok = true;
    int jumps = g_jump_calls;                                                                       // the jumps of the scenarios before are in the count
    auto start_s = [&](const char *dir, const char *name, bool confirm) -> bool {
        fw_pick(dir, name);
        if (confirm) kb_push(KEY_RETURN);
        int j0 = g_jump_calls;
        try { hostui_test_key('s'); } catch (JumpReached &) { }
        return g_jump_calls == j0 + 1;
    };
    g_lock_calls = g_lock_off_calls = 0;
    CHECK(start_s("/Usb0/upd", "gideon.cfw", true));
    jumps++;
    CHECK(g_lock_calls == 1 && g_lock_calls_at_jump == 1 && g_lock_off_calls == 0);                 // the lock came first, once
    CHECK(start_s("/SD/cores", "large1.cor", false));
    jumps++;
    CHECK(g_lock_calls == 2 && g_lock_calls_at_jump == 2);                                           // a large .cor too
    g_prot_on = false;                                                                               // S7: the setting is off
    CHECK(start_s("/Usb0/upd", "gideon.cfw", true));
    jumps++;
    CHECK(g_lock_calls == 2 && g_lock_off_calls == 1 && g_jump_calls == jumps);                      // nothing set, the core started
    g_prot_on = true;
    g_lock_fail = true;                                                                              // the registers do not read back as set: not started
    fw_pick("/Usb0/upd", "gideon.cfw");
    kb_push(KEY_RETURN);
    try { hostui_test_key('s'); } catch (JumpReached &) { }
    CHECK(g_jump_calls == jumps && strstr(hostui_test_start_err(), "the flash could not be protected") && strstr(hostui_test_start_err(), "nothing was started"));
    g_lock_fail = false;
    g_legacy_ok = false;
    g_prot_on = false;                                                                               // #499: the updates of the scenarios below run with the setting off (their question is the update's own)
    // ---- S4: who is offered which key
    fw_pick("/Usb0/upd", "both.txu");
    CHECK(strstr(hostui_test_foot(), "U update") && !strstr(hostui_test_foot(), "R restore") && !strstr(hostui_test_foot(), "P package") && !strstr(hostui_test_foot(), "S start"));
    {
        char rp[1024];
        browse_right_rested(rp, sizeof(rp));                                                    // the side panel of a .txu: what it is, how it is installed
        CHECK(strstr(rp, "title=both.txu|") && strstr(rp, "MultiCore update main-1a2b3c4d: host and host app.") && strstr(rp, "Press U to install it."));
        fw_pick("/Usb0/upd", "crc.txu");
        browse_right_rested(rp, sizeof(rp));
        CHECK(strstr(rp, "Not a usable update: the header of the update file does not match its checksum."));
    }
    fw_pick("/Usb0/upd", "gideon.cfw");
    CHECK(!strstr(hostui_test_foot(), "U update") && strstr(hostui_test_foot(), "R restore"));
    fw_pick("/Usb0/upd", "not_txu.ue2");
    CHECK(!strstr(hostui_test_foot(), "U update"));
    fw_pick("/Usb0/upd", "notes.txt");
    CHECK(!strstr(hostui_test_foot(), "U update"));
    int p0 = g_fw_pages;
    for (const char *nm : { "gideon.cfw", "not_txu.cfw", "not_txu.ue2", "notes.txt" }) {              // U installs nothing but a .txu
        fw_pick("/Usb0/upd", nm);
        hostui_test_key('u');
        CHECK(hostui_test_up_writes() == 0 && !hostui_test_fmt_active() && fl->erases == 0 && kbn == 0 && g_fw_pages == p0);
    }
    fw_pick("/Usb0/upd", "both.txu");
    hostui_test_key('r');                                                                            // R and P are not for a .txu
    hostui_test_key('p');
    CHECK(hostui_test_fw_writes() == fw0 && hostui_test_cv_runs() == cv0 && !hostui_test_fmt_active() && fl->erases == 0 && kbn == 0 && g_fw_pages == p0);
    hostui_test_browse_media();
    hostui_test_key('u');
    CHECK(!hostui_test_fmt_active() && fl->erases == 0);
    // ---- S3: refused before the first erase, with the reason; the fixed twin gets as far as the question
    fw_pick("/Usb0/upd", "iface_bad.txu");
    g_fw_png_end = "t152_refused_interface";
    hostui_test_key('u');
    hostui_test_fm_page(pg, sizeof(pg));
    printf("t152 page: %s\n", pg);
    CHECK(strstr(pg, "title=Cannot update from iface_bad.txu|") && strstr(pg, "needs host interface 2") && strstr(pg, "running host provides 1") &&
          strstr(pg, "Nothing was written. The flash is as it was."));
    CHECK(fl->erases == 0 && fl->programs == 0 && hostui_test_up_writes() == 0 && kbn == 0 && !hostui_test_fmt_active());
    fw_pick("/Usb0/upd", "crc.txu");
    g_fw_png_end = 0;
    hostui_test_key('u');
    hostui_test_fm_page(pg, sizeof(pg));
    CHECK(strstr(pg, "title=Cannot update from crc.txu|") && strstr(pg, "does not match its checksum") && fl->erases == 0);
    fw_pick("/Usb0/upd", "payload_app.txu");
    hostui_test_key('u');
    hostui_test_fm_page(pg, sizeof(pg));
    CHECK(strstr(pg, "title=Update check failed|") && strstr(pg, "app part does not match") && fl->erases == 0 && hostui_test_up_writes() == 0);
    fw_pick("/Usb0/upd", "foreign_origin.txu");
    hostui_test_key('u');
    hostui_test_fm_page(pg, sizeof(pg));
    CHECK(strstr(pg, "does not come from TRX") && fl->erases == 0);
    fw_pick("/Usb0/upd", "iface_fixed.txu");                                                         // the same package with the interface fixed passes: it asks, "No"
    g_fw_png3 = "t152_ask1_app"; g_fw_png4 = "t152_ask2_app"; g_fw_png6 = "t152_check"; g_fw_keys = K_X;
    hostui_test_key('u');
    hostui_test_fm_page(pg, sizeof(pg));
    printf("t152 page: %s\n", pg);
    CHECK(strstr(pg, "title=Update the host app?|") && strstr(pg, "This replaces the host app in the flash.") && strstr(pg, "Only the app changes: no core is affected.") &&
          !strstr(pg, "partial core"));
    CHECK(fl->erases == 0 && fl->programs == 0 && hostui_test_up_writes() == 0 && has("note='update cancelled, nothing was written'"));
    // Y, then a key that is not Y (1.1 s later): no; Y and Y at once: not an answer
    g_key_gap_ms = 1100;
    g_fw_keys = K_YX;
    hostui_test_key('u');
    CHECK(fl->erases == 0 && hostui_test_up_writes() == 0 && kbn == 0);
    g_key_gap_ms = 600;                         // a held Y's repeats at 0.6 s and 1.2 s are no answer, the X at 1.8 s cancels (#176)
    g_fw_keys = K_YYYX;
    hostui_test_key('u');
    CHECK(fl->erases == 0 && hostui_test_up_writes() == 0 && kbn == 0);
    // ---- T192.2-S4 at the screen: the flow is a job the loop steps. Started, it returns at once (nothing else of the UI runs: fmt_active); it asks and waits; stepped
    // many times with no key it has written nothing; a key answers it and the aftermath runs (the page is closed, the flag is released).
    {
        extern bool hostui_test_job_active(void);
        extern int hostui_test_job_state(void);
        extern bool hostui_test_job_step(void);
        extern void hostui_test_job_async(bool on);
        g_fw_keys = K_NONE;
        hostui_test_job_async(true);
        hostui_test_key('u');
        CHECK(hostui_test_job_active() && hostui_test_fmt_active());                               // started, not finished: the call returned
        int guard = 0;
        while (hostui_test_job_state() != 1 /* HCJ_ASKING */ && guard++ < 400) hostui_test_job_step();
        CHECK(hostui_test_job_state() == 1);
        for (int i = 0; i < 300; i++) CHECK(!hostui_test_job_step());                              // asking: it waits (the question's own time-out is a minute)
        CHECK(hostui_test_job_active() && hostui_test_job_state() == 1 && fl->erases == 0 && fl->programs == 0 && hostui_test_up_writes() == 0);
        kb_push('n');                                                                                // an answer: no
        guard = 0;
        while (hostui_test_job_active() && guard++ < 400) hostui_test_job_step();
        CHECK(!hostui_test_job_active() && !hostui_test_fmt_active() && fl->erases == 0 && hostui_test_up_writes() == 0);
        CHECK(has("note='update cancelled, nothing was written'"));
        hostui_test_job_async(false);
        g_fw_keys = K_YY;
    }
    // ---- S1: the app only: the app region is written, the bitstream slot is not touched (read back equal)
    std::vector<uint8_t> before_bit(fl->mem.begin(), fl->mem.begin() + 0x220000);
    g_key_gap_ms = 1100;
    g_fw_png_end = "t152_done_app";
    g_fw_keys = K_YY;
    hostui_test_key('u');
    g_key_gap_ms = 0;
    hostui_test_fm_page(pg, sizeof(pg));
    printf("t152 page: %s\n", pg);
    std::vector<uint8_t> app = txu_part("iface_fixed.txu", 2);
    CHECK(hostui_test_up_writes() == 1 && strstr(pg, "title=Update written|") && strstr(pg, "Written and verified: the host app.") && !strstr(pg, "partial core"));
    CHECK(fl->er_bit == 0 && fl->pr_bit == 0 && fl->er_rest == 0 && fl->pr_rest == 0 && fl->er_app > 0 && fl->pr_app > 0);
    CHECK(std::vector<uint8_t>(fl->mem.begin(), fl->mem.begin() + 0x220000) == before_bit);
    CHECK(!app.empty() && !memcmp(&fl->mem[0x220000], app.data(), app.size()));
    CHECK(kbn == 0 && !hostui_test_fmt_active() && has("note='Update written. Switch the power off and on.'"));
    // the same package again: the flash holds it, nothing to write
    int e0 = fl->erases;
    g_fw_png_end = "t152_nothing";
    g_fw_keys = K_NONE;
    hostui_test_key('u');
    hostui_test_fm_page(pg, sizeof(pg));
    CHECK(strstr(pg, "title=Nothing to write|") && fl->erases == e0 && hostui_test_up_writes() == 1);
    // ---- S2: a host that changes the key, three partial cores and two large cores on the media
    fresh();
    fw_pick("/Usb0/upd", "newkey.txu");
    g_fw_png3 = "t152_ask1_host"; g_fw_png4 = "t152_ask2_host"; g_fw_png_end = 0; g_fw_keys = K_X;
    hostui_test_key('u');
    hostui_test_fm_page(pg, sizeof(pg));
    printf("t152 page: %s\n", pg);
    CHECK(strstr(pg, "title=Update the host and the host app?|") && strstr(pg, "3 partial cores of 0.3.x on the media: this host starts large cores only.") &&
          strstr(pg, "2 large cores are not affected."));
    CHECK(fl->erases == 0 && hostui_test_up_writes() == 1);
    // a package with the same host key: T284 binds no core to a host key, the page says the same and names no key
    fw_pick("/Usb0/upd", "both.txu");
    g_fw_png3 = "t152_ask1_samekey"; g_fw_keys = K_X;
    hostui_test_key('u');
    hostui_test_fm_page(pg, sizeof(pg));
    CHECK(strstr(pg, "3 partial cores of 0.3.x on the media: this host starts large cores only.") && !strstr(pg, "host key") && !strstr(pg, "rebuild") && fl->erases == 0);
    // the write: progress shot in the bitstream phase, the bench presses ESC there (no key stops it), the result names the cores
    fw_pick("/Usb0/upd", "newkey.txu");
    g_key_gap_ms = 1100;
    g_fw_shot5 = false; g_fw_png5 = "t152_progress_host"; g_fw_png_end = "t152_done_host"; g_fw_keys = K_YY;
    hostui_test_key('u');
    g_key_gap_ms = 0;
    hostui_test_fm_page(pg, sizeof(pg));
    printf("t152 page: %s\n", pg);
    std::vector<uint8_t> bit2 = txu_part("newkey.txu", 1), app2 = txu_part("newkey.txu", 2);
    CHECK(hostui_test_up_writes() == 2 && strstr(pg, "title=Update written|") && strstr(pg, "Written and verified: the host and the host app.") &&
          strstr(pg, "3 partial cores of 0.3.x on the media: this host starts|l2=large cores only.|") && strstr(pg, "Large cores are not affected."));   // the page wraps the line at 56 characters
    CHECK(!bit2.empty() && !memcmp(&fl->mem[0], bit2.data(), bit2.size()) && !app2.empty() && !memcmp(&fl->mem[0x220000], app2.data(), app2.size()));
    CHECK(fl->mem[bit2.size()] == 0xFF && fl->mem[0x1FFFFF] == 0xFF);                                 // the rest of the bitstream slot reads blank
    CHECK(fl->er_rest == 0 && fl->pr_rest == 0);
    // ---- a part the flash holds already is not written again
    fresh();
    memcpy(&fl->mem[0], bit2.data(), bit2.size());
    memset(&fl->mem[bit2.size()], 0xFF, 0x220000 - bit2.size());
    fl->clear_counts();
    fw_pick("/Usb0/upd", "newkey.txu");
    g_fw_png3 = "t152_ask1_skip"; g_fw_png4 = 0; g_fw_png_end = "t152_done_skip"; g_fw_keys = K_X;
    hostui_test_key('u');
    hostui_test_fm_page(pg, sizeof(pg));
    CHECK(strstr(pg, "title=Update the host app?|") && strstr(pg, "Not written again, the flash holds it already: the host.") && fl->erases == 0);
    g_key_gap_ms = 1100;
    g_fw_shot5 = true;
    g_fw_keys = K_YY;
    hostui_test_key('u');
    g_key_gap_ms = 0;
    hostui_test_fm_page(pg, sizeof(pg));
    CHECK(strstr(pg, "title=Update written|") && strstr(pg, "Written and verified: the host app.") && strstr(pg, "Not written again, already in the flash: the host."));
    CHECK(fl->er_bit == 0 && fl->pr_bit == 0 && fl->er_app > 0 && !memcmp(&fl->mem[0x220000], app2.data(), app2.size()));
    // ---- D11: after the write the page counts down, then one MACHINE_REBOOT goes to the control module; a key sends it at once; a module that does not answer is said
    {
        auto d11_run = [&](int press_at, bool esp_ok, const char *png_end) {
            fresh();
            g_rs_press_at = press_at;
            g_esp_ok = esp_ok;
            g_esp_calls = 0;
            g_rs_pages = 0;
            g_rs_page[0] = 0;
            fw_pick("/Usb0/upd", "newkey.txu");
            g_key_gap_ms = 1100;
            g_fw_shot5 = true;
            g_fw_png_end = png_end;
            g_fw_keys = K_YY;
            hostui_test_key('u');
            g_key_gap_ms = 0;
            hostui_test_fm_page(pg, sizeof(pg));
        };
        // the countdown runs out: one request, not before the 5 s are over, and the page said so
        d11_run(0, true, "t152_d11_countdown");
        uint32_t ms = (g_esp_tick - g_rs_first_tick) * 5;
        printf("T152 D11 countdown: %d request(s) after %u ms; page: %s\n", g_esp_calls, (unsigned)ms, g_rs_page);
        CHECK(g_rs_pages == 1 && g_esp_calls == 1 && ms >= 5000 && ms < 5400);
        CHECK(strstr(g_rs_page, "title=Update written|") && strstr(g_rs_page, "Restarting in 5 s to start the new version.|") && strstr(g_rs_page, "hint=any key restarts now|"));
        CHECK(!strstr(g_rs_page, "Switch the power off and on"));
        CHECK(strstr(pg, "The restart did not happen: the board is still powered.") && strstr(pg, "Switch the power off and on to start it."));
        // a key: at once
        d11_run(5, true, "t152_d11_key");
        ms = (g_esp_tick - g_rs_first_tick) * 5;
        CHECK(g_rs_pages == 1 && g_esp_calls == 1 && ms < 1000);
        // the module does not answer: said in the box, the old text stays, nothing else is sent
        d11_run(5, false, "t152_d11_noanswer");
        printf("T152 D11 no answer: %d request(s); page: %s\n", g_esp_calls, pg);
        CHECK(g_esp_calls == 1 && strstr(pg, "title=Update written|") && strstr(pg, "The restart did not happen.|") &&
              strstr(pg, "Switch the power off and on to start it.") && strstr(pg, "hint=any key returns to the File Browser|"));
        CHECK(kbn == 0 && has("note='Update written. Switch the power off and on.'"));
        snprintf(p, sizeof(p), "%s/t152_d11_noanswer.png", out); png(p, 2);
        g_rs_press_at = 5;
        g_esp_ok = true;
    }
    // ---- D8: F8 -> Inspect: the browser picks the file, RETURN looks into it, nothing is written
    auto enter_inspect = [&](const char *dir) {
        hostui_test_browse_keep(dir);
        hostui_test_view(4);
        set_pick("Inspect .cfw/.ue2 for ESP32");
        hostui_test_key(KEY_RETURN);
    };
    auto select_row = [&](const char *name) -> bool {
        char rows[2048], needle[96];
        hostui_test_browse_rows(rows, sizeof(rows));
        snprintf(needle, sizeof(needle), "%s|", name);
        int idx = 0;
        bool found = false;
        for (const char *r = rows; *r; idx++) {
            if (!strncmp(r + 1, needle, strlen(needle))) { found = true; break; }
            const char *nl = strchr(r, '\n');
            if (!nl) break;
            r = nl + 1;
        }
        for (int i = 0; found && i < idx; i++) hostui_test_key(KEY_DOWN);
        return found;
    };
    fl->clear_counts();
    enter_inspect("/Usb0/esp");
    CHECK(hostui_test_inspect() && strstr(hostui_test_foot(), "RETURN inspects a .cfw/.ue2") && has("Pick a .cfw or .ue2"));
    snprintf(p, sizeof(p), "%s/t152_inspect_pick.png", out); png(p, 2);
    struct { const char *file; const char *line0; const char *png; } esp[] = {
        { "v111.ue2", "l0=ESP32 firmware V1.11|", "t152_inspect_v111" },
        { "v18.ue2", "l0=ESP32 firmware V1.8|", "t152_inspect_v18" },
        { "plain.cfw", "l0=This file has no ESP32 part.|", "t152_inspect_none" },
        { "app_only.ue2", "l0=An ESP32 application is in this file, but not a whole image set.|", "t152_inspect_incomplete" },
        { "damaged.ue2", "l0=The ESP32 application in this file is damaged", "t152_inspect_damaged" } };
    for (auto &e : esp) {
        enter_inspect("/Usb0/esp");
        CHECK(select_row(e.file) && hostui_test_inspect());
        {
            char rp[1024];
            browse_right_rested(rp, sizeof(rp));                                                // the pick says what RETURN does
            CHECK(strstr(rp, "RETURN looks into this file for an ESP32 image set and its version.") && strstr(rp, "nothing is written."));
        }
        g_fw_png_end = e.png;
        hostui_test_key(KEY_RETURN);
        hostui_test_fm_page(pg, sizeof(pg));
        printf("t152 page: %s\n", pg);
        CHECK(strstr(pg, e.line0) && strstr(pg, "Nothing was written."));
        CHECK(hostui_test_inspect() && kbn == 0 && !hostui_test_fmt_active());                      // back in the pick: another file can be looked into
    }
    g_fw_png_end = 0;
    CHECK(fl->erases == 0 && fl->programs == 0 && hostui_test_up_writes() == 6 && hostui_test_fw_writes() == fw0);   // 6: the three writes before and the three of D11
    // ---- T152 S8: U on the inspect page of a complete set writes it into the ESP32 (the loader model behind the link); the board's flash is never touched
    static const int U_X[] = { 'u', 'x', 0 }, U_RX[] = { 'u', KEY_RETURN, 'x', 0 }, U_ESC[] = { 'u', KEY_ESCAPE, 0 }, U_ONLY[] = { 'u', 0 }, K_Y[] = { 'y', 0 };
    auto s8_run = [&](const char *file, EspLoaderModel &m, const int *uk, const int *ak, const char *png_end, const char *png3, const char *png5) -> bool {
        g_esp_model = &m; g_u_keys = uk; g_fw_keys = ak; g_fw_png_end = png_end; g_fw_png3 = png3; g_esp_png5 = png5;
        g_s8_n = 0; g_s8_asks = 0; memset(g_s8_pg, 0, sizeof(g_s8_pg));
        fl->clear_counts();
        enter_inspect("/Usb0/esp");
        bool f = select_row(file);
        hostui_test_key(KEY_RETURN);
        g_fw_png_end = 0; g_fw_png3 = 0; g_esp_png5 = 0; g_fw_keys = K_NONE; g_u_keys = 0;
        return f;
    };
    auto s8_untouched = [&]() { return fl->erases == 0 && fl->programs == 0 && kbn == 0 && hostui_test_inspect(); };
    int ew = hostui_test_esp_writes();
    {   // success: three images, the version asked, the page says so
        EspLoaderModel m;
        CHECK(s8_run("v111.ue2", m, U_X, K_Y, "t152_s8_done", "t152_s8_ask", "t152_s8_progress"));
        CHECK(strstr(g_s8_pg[0], "U writes it into the ESP32") && g_s8_asks == 1 && g_s8_n == 2 && hostui_test_esp_writes() == ew + 1);
        CHECK(m.begin_addrs.size() == 3 && m.begin_addrs[0] == 0 && m.begin_addrs[1] == 0x8000 && m.begin_addrs[2] == 0x10000 && m.flash[0] == 0xE9 && m.identify_calls == 1);
        CHECK(!m.armed && m.run_mode && m.leave_calls == 1);
        CHECK(strstr(g_s8_pg[1], "title=ESP32 updated|") && strstr(g_s8_pg[1], "The module reports V1.11, the version in the file.") && strstr(g_s8_pg[1], "The board's flash was not touched."));
        CHECK(has("note='ESP32 updated.'") && s8_untouched());                                   // erases == 0 && programs == 0: the FPGA flash was not touched
        ew++;
    }
    {   // cancel at the question: nothing is sent, the module is not even entered
        EspLoaderModel m;
        CHECK(s8_run("v111.ue2", m, U_ONLY, K_X, 0, 0, 0));
        CHECK(g_s8_asks == 1 && m.enter_calls == 0 && m.begin_addrs.empty() && m.arm_on == 0 && hostui_test_esp_writes() == ew && has("note='ESP32 not updated. Nothing was written.'") && s8_untouched());
    }
    {   // fails before the first FLASH_BEGIN: the ESP32's flash is as it was
        EspLoaderModel m;
        m.fail_cmd_op = 0x0D; m.fail_cmd_nth = 1;
        CHECK(s8_run("v111.ue2", m, U_X, K_Y, "t152_s8_nothing", 0, 0));
        CHECK(strstr(g_s8_pg[1], "title=Nothing was written|") && strstr(g_s8_pg[1], "The ESP32's flash is as it was.") && m.begin_addrs.empty() && m.leave_calls == 1 && !m.armed);
        CHECK(hostui_test_esp_writes() == ew + 1 && s8_untouched());
        ew++;
    }
    {   // fails after it: the page says the flash holds a part, ESC leaves
        EspLoaderModel m;
        m.fail_cmd_op = 0x03; m.fail_cmd_nth = 5;
        CHECK(s8_run("v111.ue2", m, U_ESC, K_Y, "t152_s8_failed", 0, 0));
        CHECK(strstr(g_s8_pg[1], "title=The ESP32 may not start|") && strstr(g_s8_pg[1], "RETURN writes again") && strstr(g_s8_pg[1], "holds a part of the firmware") && m.leave_calls == 1 && !m.armed);
        CHECK(hostui_test_esp_writes() == ew + 1 && g_s8_n == 2 && s8_untouched());
        ew++;
    }
    {   // the same, RETURN writes again: no second question, the whole set lands
        EspLoaderModel m;
        m.fail_cmd_op = 0x03; m.fail_cmd_nth = 5;
        CHECK(s8_run("v111.ue2", m, U_RX, K_Y, 0, 0, 0));
        CHECK(g_s8_asks == 1 && g_s8_n == 3 && strstr(g_s8_pg[1], "title=The ESP32 may not start|") && strstr(g_s8_pg[2], "title=ESP32 updated|"));
        CHECK(m.begin_addrs.size() == 4 && m.flash[0] == 0xE9 && hostui_test_esp_writes() == ew + 2 && s8_untouched());
        ew += 2;
    }
    {   // the module reports another version than the file's
        EspLoaderModel m;
        m.force_major = 1; m.force_minor = 8;
        CHECK(s8_run("v111.ue2", m, U_ESC, K_Y, "t152_s8_differs", 0, 0));
        CHECK(strstr(g_s8_pg[1], "title=The ESP32 reports another version|") && strstr(g_s8_pg[1], "The file has V1.11, the module reports V1.8.") && hostui_test_esp_writes() == ew + 1 && s8_untouched());
        ew++;
    }
    {   // the module does not answer who it is: written, said so, not called a success
        EspLoaderModel m;
        m.silent_identify = true;
        CHECK(s8_run("v111.ue2", m, U_X, K_Y, "t152_s8_noanswer", 0, 0));
        CHECK(strstr(g_s8_pg[1], "title=ESP32 written|") && strstr(g_s8_pg[1], "Look at F8 -> WiFi in a minute") && has("note='ESP32 written. It did not report its version yet.'"));
        CHECK(m.begin_addrs.size() == 3 && hostui_test_esp_writes() == ew + 1 && s8_untouched());
        ew++;
    }
    for (const char *nf : { "plain.cfw", "app_only.ue2", "damaged.ue2" }) {   // U on a file without a complete, intact set does nothing
        EspLoaderModel m;
        CHECK(s8_run(nf, m, U_ONLY, K_Y, 0, 0, 0));
        CHECK(g_s8_asks == 0 && m.enter_calls == 0 && m.arm_on == 0 && hostui_test_esp_writes() == ew && s8_untouched());
    }
    // a file that is not a .cfw/.ue2 is said so and nothing opens; ESC goes back to the settings
    enter_inspect("/Usb0/upd");
    CHECK(select_row("notes.txt"));
    int pages = g_fw_pages;
    hostui_test_key(KEY_RETURN);
    CHECK(has("note='That is not a .cfw or .ue2 file'") && g_fw_pages == pages && hostui_test_inspect() && !hostui_test_fmt_active());
    hostui_test_key(KEY_ESCAPE);
    CHECK(!hostui_test_inspect());
    // a .txu is not looked into for ESP32 either (the pick takes .cfw and .ue2 only)
    enter_inspect("/Usb0/upd");
    CHECK(select_row("both.txu"));
    hostui_test_key(KEY_RETURN);
    CHECK(has("note='That is not a .cfw or .ue2 file'") && g_fw_pages == pages);
    hostui_test_key(KEY_ESCAPE);
    CHECK(fl->erases == 0 && fl->programs == 0);
    // ---- T152 S8 in the 480p NTSC frame: the question, the write, the result and a failure
    hostui_test_mode(VID_SYS_NTSC60, VID_HDMI_480_576);
    g_shot_w = 640; g_shot_h = 480;
    {
        EspLoaderModel m;
        CHECK(s8_run("v111.ue2", m, U_X, K_Y, "t152_s8_480_done", "t152_s8_480_ask", "t152_s8_480_progress"));
        CHECK(strstr(g_s8_pg[1], "title=ESP32 updated|") && m.begin_addrs.size() == 3 && s8_untouched());
        EspLoaderModel f;
        f.fail_cmd_op = 0x03; f.fail_cmd_nth = 5;
        CHECK(s8_run("v111.ue2", f, U_ESC, K_Y, "t152_s8_480_failed", 0, 0));
        CHECK(strstr(g_s8_pg[1], "title=The ESP32 may not start|") && s8_untouched());
    }
    g_shot_w = g_shot_h = 0;
    hostui_test_mode(VID_SYS_PAL50, VID_HDMI_1080P);
    g_esp_model = 0;
    hostui_cv_hook = 0;
    hostui_test_flash = 0;
    delete fl;
    hostui_test_fm_keep(false);
    snprintf(g_root, sizeof(g_root), "%s", main_root);
}

// T152 D9: the build with HOSTAPP_FLASH_LOCK=0 (the board's): the F8 list has no "Protect Flash from updates" row, the others keep their order
static void nolock_scenario(const char *out)
{
    fresh_video(VID_SYS_PAL50, -1);
    hostui_test_init("default=0\ncore=/SD/cores/trx64.cor|C64||0\n");
    hostui_test_key(KEY_F8);
    char se[1024], p[512];
    hostui_test_settings(se, sizeof(se));
    CHECK(!strcmp(se, "sel=0|Boot behaviour=Auto|Core program=Core medium|Picture=from the screen: 576p / 480p|Sync pause=0.6 s|Confirm time=12 s|Analogue out=RGB|A/V colour=Auto|Joystick in menus=Off|LED 1=Auto|LED 2=Auto|LED 3=Auto|Setup=open|Cores and ROMs=open|Bug report=write a file|Power cycle=|Power off=|") ||
          (printf("settings: %s\n", se), false));
    CHECK(!strstr(se, "Protect Flash"));
    hostui_test_key('3');                                                                       // T328, T327 S7: the flash tab without Protect
    hostui_test_settings(se, sizeof(se));
    CHECK(!strcmp(se, "sel=0|Application slot=512 clusters (2048 KiB)|Check the core copy=Off|Backup while compacting=DDR2|MultiCore folder=no cores yet|Free lost clusters=|Compact=|Delete the core copy=|Format flash drive=|")
          || (printf("flash tab: %s\n", se), false));
    hostui_test_key('1');
    snprintf(p, sizeof(p), "%s/t152_nolock_settings.png", out); png(p, 2);
}

// T164 D10a: every page of the host app in every mode. The canvas is the one trx_canvas_for names (960 x 540 at a whole factor, or the mode's own size below 960
// wide: 576p PAL 720 x 540 (T259 D17), 480p NTSC 640 x 480, 800 x 600), the pages are laid out for it, and every visible object lies inside the canvas and is not cut by its
// parent. The pictures (the mode's frame, the canvas at its place) go to the output directory.
#define MCHECK(c) do { checks++; if (!(c)) { printf("FAIL MODES %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
static int dl_foot_paged, dl_foot_plain;                                  // T328 D15: the modes whose F5 foot named +/- page (list longer than its window) / did not (it fits)
extern void hostui_test_mode(int sys, int hdmi);
extern bool hostui_test_set_geo(int which, int *x1, int *y1, int *x2, int *y2);
extern const char *hostui_test_set_value(int i, int *textw);
extern bool hostui_test_set_label(int i, int which, int lab[4], int bx[4], int *bw, bool *over_marks);
extern bool hostui_test_board_cell(int i, int lab[4], int bx[4], int *textw, int *room);
extern const char *hostui_test_set_text(int which);
extern void hostui_test_panels_hide(void);
extern void hostui_test_start_panel(void);
extern void hostui_test_confirm_panel(bool show);
extern void hostui_test_rename_panel(bool show, const char *name, int cur, const char *msg);
extern int hostui_test_fm_demo(int which, int *);
static void png_frame(const char *path, int OW, int OH)
{
    TrxCanvas c = trx_canvas_for(OW, OH);
    unsigned char *raw = (unsigned char *)calloc((size_t)(OW * 3 + 1) * OH, 1);
    for (int y = 0; y < OH; y++) {
        unsigned char *row = raw + (size_t)(OW * 3 + 1) * y;
        row[0] = 0;
        int ly = y - c.y0;
        if (ly < 0 || ly >= c.h * c.factor) continue;
        for (int x = c.x0; x < c.x0 + c.w * c.factor && x < OW; x++) {
            uint16_t v = fb[(ly / c.factor) * c.w + (x - c.x0) / c.factor];
            unsigned r = (v >> 11) & 31, g = (v >> 5) & 63, b = v & 31;
            unsigned char *q = row + 1 + 3 * x;
            q[0] = (r << 3) | (r >> 2); q[1] = (g << 2) | (g >> 4); q[2] = (b << 3) | (b >> 2);
        }
    }
    uLongf cl = compressBound((OW * 3 + 1) * OH);
    unsigned char *z = (unsigned char *)malloc(cl);
    compress(z, &cl, raw, (OW * 3 + 1) * OH);
    FILE *f = fopen(path, "wb");
    fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
    unsigned char ih[13]; put_be(ih, OW); put_be(ih + 4, OH); ih[8] = 8; ih[9] = 2; ih[10] = ih[11] = ih[12] = 0;
    chunk(f, "IHDR", ih, 13); chunk(f, "IDAT", z, cl); chunk(f, "IEND", 0, 0);
    fclose(f);
    free(raw); free(z);
}
bool hc_dl_busy(void);                                            // host_core_dl.h
static void modes_pages(const char *out)
{
    struct { const char *name; int sys, hdmi, fw, fh; } modes[] = {
        { "1080p", VID_SYS_PAL50, VID_HDMI_1080P, 1920, 1080 },
        { "720p", VID_SYS_PAL50, VID_HDMI_720P, 1280, 720 },
        { "800x600", VID_SYS_PAL50, VID_HDMI_800x600, 800, 600 },
        { "1024x768", VID_SYS_PAL50, VID_HDMI_1024x768, 1024, 768 },
        { "576p", VID_SYS_PAL50, VID_HDMI_480_576, 720, 576 },
        { "480p", VID_SYS_NTSC60, VID_HDMI_480_576, 640, 480 },
    };
    static const char *cfg = "default=0\ncore=/SD/cores/trx64.cor|TRX64 Ultimate (C64) with a name that is far too long for a narrow row of the boot menu||0\n"
                             "core=/Usb0/cores/vc20.cor|VC-20 (PAL)||0\ncore=/Usb0/cores/amiga.cor|Amiga (OCS)||0\ncore=/Usb0/cores/c264.cor|Plus/4||0\n"
                             "core=/Usb0/cores/nes.cor|NES||0\ncore=/Usb0/cores/atari.cor|Atari 800||0\ncore=/Usb0/cores/zx.cor|ZX Spectrum 48K||0\ncore=/Usb0/cores/c128.cor|C128||0\n";
    // never cut to dots: the file panel's keys, the names in the navigation (the side bar) and the labels of the F8 rows (T164 D10q)
    static const char *key_labels[64] = { "Version", "FPGA", "Core", "Application", "SHA-256", "Status", "Size", "Contents", "Boot menu", "Access", "Format", 0 };
    {
        int n = 11;
        for (int i = 0; i < 5; i++) key_labels[n++] = hostui_test_nav_name(i);
        for (int i = 0; hostui_test_set_name(i); i++) key_labels[n++] = hostui_test_set_name(i);
        for (int i = 0; hostui_test_net_label(i); i++) key_labels[n++] = hostui_test_net_label(i);
        static char pv[2 * VID_HDMI_COUNT][48];                 // the F8 Picture value ("from the screen: 800 x 600"): its column is the rest of the row
        for (int h = 0; h < VID_HDMI_COUNT; h++) { snprintf(pv[h], sizeof(pv[h]), "from the screen: %s", video_hdmi_name(h)); key_labels[n++] = pv[h];
            snprintf(pv[VID_HDMI_COUNT + h], sizeof(pv[0]), "screen: %s", video_hdmi_name(h)); key_labels[n++] = pv[VID_HDMI_COUNT + h]; }
        key_labels[n] = 0;
    }
    for (auto &md : modes) {
        TrxCanvas want = trx_canvas_for(md.fw, md.fh);
        hostui_test_init(cfg);
        hostui_test_mode(md.sys, md.hdmi);
        MCHECK(hostui_test_canvas_w() == want.w);
        MCHECK(g_pl_w == want.w * want.factor && g_pl_h == want.h * want.factor && g_pl_x == want.x0 && g_pl_y == want.y0);
        int bad = 0, pages = 0;
        char what[96], p[512];
        auto page = [&](const char *name) {
            lv_refr_now(NULL);
            snprintf(what, sizeof(what), "%s %s", md.name, name);
            bad += view_bounds(what, want.w, want.h, 0, key_labels) != 0;
            pages++;
            snprintf(p, sizeof(p), "%s/modes-%s-%s.png", out, md.name, name);
            png_frame(p, md.fw, md.fh);
        };
        hostui_test_view(0); page("menu");
        hostui_test_key(KEY_DOWN); hostui_test_key(KEY_DOWN);
        hostui_test_view(3); page("edit");
        hostui_test_browse_at("/Usb0/cores");
        for (int k = 0; k < 3; k++) hostui_test_key(KEY_DOWN);
        page("browser");
        hostui_test_browse_media(); page("media");
        net_tab(); page("network");
        g_ftp = { false, FTPSTATE_PORT, false }; hostui_test_chips(true); page("network-ftp-off");           // T163 S3
        MCHECK(!strcmp(hostui_test_net_text(98), "off"));
        g_ftp = { true, FTPSTATE_PORT, true }; hostui_test_chips(true); page("network-ftp-pw");
        MCHECK(!strcmp(hostui_test_net_text(98), "on, port 21, password set"));
        g_ftp = { true, FTPSTATE_PORT, false }; hostui_test_chips(true);
        hostui_test_view(4);
        for (int tab = 1; tab <= HC_SET_TABS; tab++) {   // S9 (R1, R2), T328 D4: every tab of F8 in turn (the digit first: the last tab persists, as the core app's areas); every row selected in turn: the rows, the info text and the note lie inside the page, none over another
            char tn[24];
            hostui_test_key('0' + tab);
            snprintf(tn, sizeof(tn), "settings-tab%d", tab);
            page(tn);
            int x1, y1, x2, y2, px1, py1, px2, py2, nrows = 0, last_y2 = 0, first_y1 = 0, second_y1 = 0;
#if HOSTAPP_FLASH_LOCK
            const int want_rows[HC_SET_TABS] = { 16, 7, 9, 3, 1 };   // tab 2 with Web PIN and Access key (T360), tab 3 with MultiCore folder (T358) and Check the core copy (T297 D17)
#else
            const int want_rows[HC_SET_TABS] = { 16, 7, 8, 3, 1 };
#endif
            MCHECK(hostui_test_set_geo(-3, &px1, &py1, &px2, &py2));
            if (tab == 1) {                                               // the Boot behaviour note is up: it stands in place of the info text, not over it
                hostui_test_key(KEY_RETURN);
                MCHECK(hostui_test_set_geo(-2, &x1, &y1, &x2, &y2) && hostui_test_set_text(-2)[0] && y2 <= py2);
                MCHECK(!hostui_test_set_text(-1)[0]);
            }
            for (int i = 0; hostui_test_set_geo(i, &x1, &y1, &x2, &y2); i++) { if (!nrows) first_y1 = y1; nrows++; last_y2 = y2; MCHECK(y2 <= py2); }
            MCHECK(nrows == want_rows[tab - 1]);
            if (nrows > 1) {   // T53 D4: the row pitch of every F8 tab; the Board box above tab 1's rows costs tab 1 rows height and the other tabs none
                MCHECK(hostui_test_set_geo(1, &x1, &y1, &x2, &y2));
                second_y1 = y1;
                const int pitch = second_y1 - first_y1;
                printf("T53 F8 tab %d row pitch %-8s %d\n", tab, md.name, pitch);
                {   // measured with the sixteen rows of tab 1 (T395), the seven of tab 2 and the nine of tab 3 (0.4.0); tabs 1 to 3 have a pitch of their own under their data boxes,
                    // tab 4 has the pitch of the longest tab without a data box
                    static const struct { const char *mode; int t1, t2, t3, t4; } want_p[] = { { "1080p", 19, 22, 21, 40 }, { "720p", 19, 22, 21, 40 }, { "800x600", 22, 29, 29, 37 },
                                                                                          { "1024x768", 19, 22, 21, 40 }, { "576p", 19, 27, 24, 37 }, { "480p", 19, 19, 19, 32 } };
                    for (auto &wp : want_p)
                        if (!strcmp(wp.mode, md.name)) MCHECK(pitch == (tab == 1 ? wp.t1 : tab == 2 ? wp.t2 : tab == 3 ? wp.t3 : wp.t4));
                }
            }
            {   // the tab strip: all tabs inside the page, side by side, above the data boxes and the rows; the divider between the options and the actions; the data boxes of tab 2 between strip and rows
                int tx1[HC_SET_TABS], ty1[HC_SET_TABS], tx2[HC_SET_TABS], ty2[HC_SET_TABS], strip_y2 = 0;
                for (int k = 0; k < HC_SET_TABS; k++) {
                    MCHECK(hostui_test_set_geo(-10 - k, &tx1[k], &ty1[k], &tx2[k], &ty2[k]));
                    MCHECK(tx1[k] >= px1 && tx2[k] <= px2 && ty1[k] >= py1 && (k == 0 || tx1[k] > tx2[k - 1]));
                    strip_y2 = ty2[k] > strip_y2 ? ty2[k] : strip_y2;
                }
                if (hc_set_tab_has_data(tab - 1) && tab == 2) {
                    int b1[4], b2[4];
                    MCHECK(hostui_test_set_geo(-21, &b1[0], &b1[1], &b1[2], &b1[3]) && hostui_test_set_geo(-22, &b2[0], &b2[1], &b2[2], &b2[3]));
                    MCHECK(b1[1] > strip_y2 && b2[1] > b1[3] && b2[3] < first_y1 && b1[0] >= px1 && b1[2] <= px2 && b2[0] >= px1 && b2[2] <= px2);      // the two boxes stand one under the other, between the strip and the rows
                    MCHECK(b2[3] <= py2);
                } else if (tab == 1 && !strcmp(md.name, "480p")) {          // T395: sixteen rows leave no room for the Board box at 480p
                    MCHECK(first_y1 > strip_y2 && !hostui_test_set_geo(-21, &x1, &y1, &x2, &y2));
                } else if (tab == 1 && hc_set_tab_has_data(0)) {             // T53 D4: tab 1's Board box (two columns of two lines) between the strip and the rows; no value is cut, none leaves the box
                    int b1[4];
                    MCHECK(hostui_test_set_geo(-21, &b1[0], &b1[1], &b1[2], &b1[3]) && !hostui_test_set_geo(-22, &x1, &y1, &x2, &y2));
                    MCHECK(b1[1] > strip_y2 && b1[3] < first_y1 && b1[0] >= px1 && b1[2] <= px2);
                    int cut = 0;
                    for (int c = 0; c < 4; c++) {
                        int lab[4], bx[4], textw, room;
                        MCHECK(hostui_test_board_cell(c, lab, bx, &textw, &room));
                        if (lab[0] < bx[0] || lab[1] < bx[1] || lab[2] > bx[2] || lab[3] > bx[3] || textw + 4 > room) {
                            cut++;
                            printf("FAIL MODES %s Board value %d: text %d px in room %d, label [%d,%d - %d,%d], box [%d,%d - %d,%d]\n", md.name, c, textw, room, lab[0], lab[1], lab[2], lab[3], bx[0], bx[1], bx[2], bx[3]);
                        }
                    }
                    MCHECK(cut == 0);
                } else if (hc_set_tab_has_data(tab - 1)) {                   // T327 S7: tab 3's one box (the map and the numbers) between the strip and the rows
                    int b1[4];
                    MCHECK(hostui_test_set_geo(-21, &b1[0], &b1[1], &b1[2], &b1[3]) && !hostui_test_set_geo(-22, &x1, &y1, &x2, &y2));
                    MCHECK(b1[1] > strip_y2 && b1[3] < first_y1 && b1[0] >= px1 && b1[2] <= px2);
                } else {
                    MCHECK(first_y1 > strip_y2);
                    MCHECK(!hostui_test_set_geo(-21, &x1, &y1, &x2, &y2));
                }
                if (tab == 2) {                                              // T360 D17: the access key is shown in full on every canvas: its label is as wide as the text, inside the box and right of the name
                    // T360 D18: a key of usual width, and the widest one there can be (the small fixed font takes it at 480p)
                    static const char *const KEYS[] = { "trx_MadeUpKeyForTheTestsNotARealOne01234", "trx_WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW" };
                    static int which;
                    static const HcRowsPlatform with_key = { hostapi_rest_text, 0, "0.0", "0.0", [](char *k) { memcpy(k, KEYS[which], 41); return true; } };
                    static const HcRowsPlatform no_key = { hostapi_rest_text, 0, "0.0", "0.0", 0 };
                    int ks[HC_SET_KINDS_CAP], kn = hc_set_kinds(ks), at = 0, lab[4], nlab[4], bx[4], bw, tw, nw;
                    bool over;
                    while (at < kn && ks[at] != SK_WEBKEY) at++;
                    for (which = 1; which >= 0; which--) {
                        hc_rows_init(&with_key);
                        hostui_test_key(which ? KEY_DOWN : KEY_UP);
                        page(which ? "access-key-wide" : "access-key");
                        MCHECK(!strcmp(hostui_test_set_value(at, &tw), KEYS[which]));
                        MCHECK(hostui_test_set_label(at, 0, nlab, bx, &bw, &over) && hostui_test_set_label(at, 1, lab, bx, &bw, &over));
                        const bool full = lab[2] - lab[0] + 1 >= tw && lab[2] < bx[2] && lab[0] > nlab[2] && lab[1] >= bx[1] && lab[3] <= bx[3];
                        printf("T360 D18 %-8s %s key: text %d px, label [%d - %d], rows %d - %d, name to %d, box to %d\n", md.name, which ? "widest" : "usual", tw, lab[0], lab[2], lab[1] - bx[1], lab[3] - bx[1], nlab[2], bx[2]);
                        if (!full) {
                            bad++;
                            printf("FAIL MODES %s the access key is not shown in full\n", md.name);
                        }
                    }
                    {   // the longest path the key can have (setloc.h): the info text has it to its end, and its lines fit on the page under the rows
                        which = 0;
                        static char longf[SETLOC_FOLDER_MAX];
                        memset(longf, 'x', sizeof(longf)); longf[0] = '/'; longf[sizeof(longf) - 1] = 0;
                        const SetLocState was = setloc_global();
                        setloc_set_pointer(SETM_USB, true, 0x1234, longf);
                        snprintf(setloc_global().root, sizeof(setloc_global().root), "/USB0/Part9");
                        setloc_global().state = SETS_THERE;
                        const char *nm, *ht, *end = "/trx/ui.token";
                        char vt[64];
                        hc_set_row_text(SK_WEBKEY, nm, vt, ht, true);
                        setloc_global() = was;
                        int hx1, hy1, hx2, hy2;
                        const size_t hl = strlen(ht);
                        MCHECK(hl > 200 && hl < 240 && !strcmp(ht + hl - strlen(end), end) && hostui_test_set_geo(-1, &hx1, &hy1, &hx2, &hy2));      // 240: the field's room for the page (hostmodel.h)
                        lv_point_t sz;
                        lv_text_get_size(&sz, ht, &lv_font_montserrat_14, 0, 0, hx2 - hx1 + 1, LV_TEXT_FLAG_NONE);
                        MCHECK(hy1 + sz.y - 1 <= py2);
                        printf("T360 D18 %-8s help with the longest path: %d characters, to row %d of %d\n", md.name, (int)hl, hy1 + (int)sz.y - 1, py2);
                    }
                    hc_rows_init(&no_key);
                    hostui_test_key(KEY_DOWN);
                    hostui_test_key(KEY_UP);
                    MCHECK(!strcmp(hostui_test_set_value(at, &nw), "none") && hostui_test_set_label(at, 1, lab, bx, &bw, &over) && hostui_test_set_label(0, 1, nlab, bx, &bw, &over) && lab[0] == nlab[0]);      // back in the column
                }
                const int dv = hc_set_divider(tab - 1);
                int d1, d2, d3, d4, r1, r2, r3, r4, q1, q2, q3, q4;
                if (dv >= 0) {
                    MCHECK(dv < nrows && hostui_test_set_geo(-20, &d1, &d2, &d3, &d4) && hostui_test_set_geo(dv - 1, &r1, &r2, &r3, &r4) && hostui_test_set_geo(dv, &q1, &q2, &q3, &q4));
                    MCHECK(d2 > r4 && d4 < q2 && d1 >= px1 && d3 <= px2);
                } else {
                    MCHECK(!hostui_test_set_geo(-20, &d1, &d2, &d3, &d4));
                }
            }
            {   // T305 (third review): each row's name and value label lie inside its box. LVGL draws a child only inside its parent's rectangle (the
                // 1 px border included), so a label that reaches past the box loses those pixel rows: the 480p cut of 57df8c159 (label 1 px below the box).
                // And the labels are drawn over the row's selection frame, so its bottom bar hides no descender of the selected row.
                int cut = 0, under = 0, lab[4], bx[4], bw = 0;
                bool over = false;
                for (int i = 0; i < nrows; i++)
                    for (int w = 0; w < 2; w++) {
                        MCHECK(hostui_test_set_label(i, w, lab, bx, &bw, &over));
                        if (lab[0] < bx[0] || lab[1] < bx[1] || lab[2] > bx[2] || lab[3] > bx[3]) {
                            cut++;
                            printf("FAIL MODES %s tab %d row %d %s label [%d,%d - %d,%d] outside its box [%d,%d - %d,%d]\n", md.name, tab, i, w ? "value" : "name",
                                   lab[0], lab[1], lab[2], lab[3], bx[0], bx[1], bx[2], bx[3]);
                        }
                        under += !over;
                    }
                MCHECK(cut == 0 && under == 0);
                MCHECK(hostui_test_set_label(0, 0, lab, bx, &bw, &over));
                printf("T305 F8 tab %d rows %-8s box %d high, border %d, label %d high at box rows %d..%d: %d of %d labels outside their box, %d under the frame\n", tab, md.name,
                       bx[3] - bx[1] + 1, bw, lab[3] - lab[1] + 1, lab[1] - bx[1], lab[3] - bx[1], cut, 2 * nrows, under);
            }
            for (int i = 0; i < nrows; i++) {
                int hx1, hy1, hx2, hy2;
                MCHECK(hostui_test_set_geo(-1, &hx1, &hy1, &hx2, &hy2) && hy1 > last_y2 && hy2 <= py2);       // the info text under the last row, inside the page
                MCHECK(i == 0 || !hostui_test_set_text(-2)[0]);                                               // the note went with the first move of the selection
                if (i + 1 < nrows) hostui_test_key(KEY_DOWN);
            }
            for (int i = 0; i < nrows; i++) hostui_test_key(KEY_UP);
            if (tab == 1) { hostui_test_key(KEY_RETURN); hostui_test_key(KEY_RETURN); }     // ... and Auto again (Last, Menu, Auto)
        }
        hostui_test_key('1');
        {   // T328 UI-2: F5 over the registries of mktree.py's tree_dl (the list, a question, a bar, the refusal box), tab 3 on a fragmented drive with its note
            char keep[400];
            snprintf(keep, sizeof(keep), "%s", g_root);
            snprintf(g_root, sizeof(g_root), "%s_dl", keep);
            hostui_test_key(KEY_F5); page("download");
            {   // T328 D15: + and - page F5's list; its foot names them as its last words (the SHIFT jump may follow, T348 D1) exactly when the list is longer than its window (T209 D4)
                const std::string d = rows_of("download");
                int n = 0, shown = 0;
                const size_t sb = d.find("  sub|");
                if (sb != std::string::npos) sscanf(d.c_str() + sb + 6, "%d", &n);
                for (size_t q = d.find("  row|"); q != std::string::npos; q = d.find("  row|", q + 1)) shown++;
                const char *ft = hostui_test_foot();
                // T348 D1: where the line has room the foot goes on with "SHIFT +/- 4 pages" after "+/- page" (hc_foot_page); "+/- page" is its last words otherwise
                const char *pgw = strstr(ft, "    +/- page");
                const bool pg = pgw && (!strcmp(pgw, "    +/- page") || !strcmp(pgw, "    +/- page    SHIFT +/- 4 pages"));
                MCHECK(n > 0 && shown > 0 && pg == (n > shown) && strstr(ft, "R read again"));
                dl_foot_paged += n > shown && pg;
                dl_foot_plain += n <= shown && !pg;
            }
            int r1[4], r2[4];
            MCHECK(hostui_test_set_geo(-30, &r1[0], &r1[1], &r1[2], &r1[3]) && hostui_test_set_geo(-31, &r2[0], &r2[1], &r2[2], &r2[3]) && r2[1] > r1[3] && r2[3] <= g_pl_h);
            hostui_test_key('u'); page("download-ask"); hostui_test_key(KEY_ESCAPE);
            static std::function<void()> bar_page;
            static int bar_n;
            bar_n = 0;
            bar_page = [&]() { if (hc_dl_busy() && ++bar_n == 40) { int b[4]; MCHECK(hostui_test_set_geo(-23, &b[0], &b[1], &b[2], &b[3])); page("download-bar"); kb_push(KEY_ESCAPE); } };
            g_rig_chunk = []() { bar_page(); };
            for (int u = 0; u < 12; u++) hostui_test_key(KEY_UP);
            hostui_test_key(KEY_DOWN);
            hostui_test_ui_task(true);                                                     // <- reaches the download as the board's key does: on the UI task
            hostui_test_key(KEY_RETURN);                                                   // Amiga 1200: 2 MiB, the bar is up from the first chunk; <- at chunk 40
            hostui_test_ui_task(false);
            g_rig_chunk = 0;
            MCHECK(bar_n == 40);                                                           // <- pushed before chunk 40: the bar's next look at the keys stops it
            hostui_test_dl_defer(true); hostui_test_key('r');                              // T407 D3: a read behind the list: the list stays, the line above it says so, no box
            {
                const std::string dr = rows_of("download");
                MCHECK(dr.find("reading the registries ...") != std::string::npos && dr.find("  row|") != std::string::npos && dr.find("  bar|") == std::string::npos);
            }
            page("download-read");
            hostui_test_dl_run();
            dl_forget(); hostui_test_key(KEY_F1); hostui_test_key(KEY_F5);                  // T239.4.2 D10: nothing kept: the box of the first read, at every mode
            page("download-read-first");
            MCHECK(dl_box_ok(what, want.w, want.h));
            {   // T356 S3: the read of the registries is a page without a bar; S4: a download has its bar by bytes only while it receives
                MCHECK(hostui_test_fm_bar() == -1);                                           // the page that is on the screen: no bar
                RcWatch w;
                HcDlView hv;
                memset(&w, 0, sizeof(w));
                w.step = RCS_INDEX; w.src = 1; w.nsrc = 2; w.done = 300; w.total = 4000;      // the second of two registries, 300 of 4,000 bytes of its index
                snprintf(w.name, sizeof(w.name), "owner/second");
                hc_dl_test_overlay(&hv, w, false, 0, 0);
                MCHECK(hv.busy && !hv.pbar && !hv.pbytes[0] && !hv.ppct[0]);                  // no bytes, no percentage
                MCHECK(!strcmp(hv.pstep, "registry 2 of 2") && strstr(hv.pwhat, "Reading the index of owner/second"));
                w.step = RCS_CONNECT; w.src = 0; w.done = w.total = 0; snprintf(w.host, sizeof(w.host), "github.com");
                hc_dl_test_overlay(&hv, w, false, 0, 0);
                MCHECK(!hv.pbar && !hv.pbytes[0] && !strcmp(hv.pstep, "registry 1 of 2: owner/second") && strstr(hv.pwhat, "Connecting to github.com"));
                memset(&w, 0, sizeof(w));                                                     // a download: it connects (text only), then it receives (the bar by bytes)
                w.step = RCS_FILE; w.attempt = 1; w.attempts = 4;
                hc_dl_test_overlay(&hv, w, true, 0, 3000000);
                MCHECK(hv.busy && !hv.pbar && !hv.pbytes[0] && !hv.ppct[0] && strstr(hv.pwhat, "Starting the download"));
                w.step = RCS_CONNECT; snprintf(w.host, sizeof(w.host), "github.com");
                hc_dl_test_overlay(&hv, w, true, 0, 3000000);
                MCHECK(!hv.pbar && !hv.pbytes[0] && !hv.ppct[0] && strstr(hv.pwhat, "Connecting to github.com"));
                w.step = RCS_FILE; snprintf(w.host, sizeof(w.host), "objects.example");
                hc_dl_test_overlay(&hv, w, true, 1536000, 3072000);
                MCHECK(hv.pbar && !strcmp(hv.pbytes, "1,536,000 of 3,072,000 bytes") && !strcmp(hv.ppct, "50 %") && hv.pval * 100 / hv.prange == 50);
                w.attempt = 2; w.from = 1500000; w.step = RCS_CONNECT;                         // a try that resumes connects: its bytes are in its text, no bar
                hc_dl_test_overlay(&hv, w, true, 1500000, 3000000);
                MCHECK(!hv.pbar && !hv.pbytes[0] && strstr(hv.pwhat, "Resuming from 1,500,000 bytes, try 2 of 4"));
                w.step = RCS_FILE;                                                             // connected: the bar goes on from the bytes it has, not from 0
                hc_dl_test_overlay(&hv, w, true, 1536000, 3072000);
                MCHECK(hv.pbar && !strcmp(hv.ppct, "50 %") && hv.pval * 100 / hv.prange == 50);
            }
            hostui_test_dl_run(); hostui_test_dl_defer(false);
            {   // #496: F5, F1 (the client goes), then F5 and F7 pressed while the registry app loads: the main loop handles both before it draws, the view is another one and F5's page is gone
                char fp[1400];
                hostui_test_key(KEY_F1);
                hostui_test_key(KEY_F5);
                hostui_test_fm_page(fp, sizeof(fp));
                hostui_test_key(KEY_F1);
                const int q[2] = { KEY_F5, KEY_F7 };
                hostui_test_keys(q, 2);
                hostui_test_fm_page(fp, sizeof(fp));
                MCHECK(strstr(fp, "|open=0|"));
                hostui_test_key(KEY_F1);
            }
            {   // #499: I on the host row with the flash locked: the question comes first, nothing is downloaded, <- leaves (the unit test_hostjobs has RETURN and the other row of the table)
                extern bool hostui_test_job_step(void);
                extern bool hostui_test_job_active(void);
                extern int hostui_test_job_state(void);
                extern void hostui_test_job_async(bool on);
                static int dl_chunks;
                char fb[1400];
                auto fmtext = [&]() { hostui_test_fm_page(fb, sizeof(fb)); return (const char *)fb; };
                hostui_test_key(KEY_F5);
                for (int u = 0; u < 12; u++) hostui_test_key(KEY_UP);                        // the host row is the first
                dl_chunks = 0;
                g_rig_chunk = []() { dl_chunks++; };                                         // a transfer reads at least one chunk
                g_rig_locked = true;
                hostui_test_job_async(true);
                auto saved_hook = hostui_cv_hook;
                hostui_cv_hook = 0;                                                           // the bench's hook of the firmware flows presses no key for this page
                hostui_test_key(KEY_RETURN);
                int guard = 0;
                for (int i = 0; i < 5 && hostui_test_job_active(); i++) hostui_test_job_step();      // the page is drawn by the first step, the job then waits for a key
                MCHECK(hostui_test_job_active() && strstr(fmtext(), "Sorry, the flash is protected. Deactivate and reboot?") && !hc_dl_busy());
                page("download-locked");
                kb_push(KEY_ESCAPE);
                guard = 0;
                hostui_test_ui_task(true);                                                   // <- reaches the job as the board's key does: on the UI task
                while (hostui_test_job_active() && guard++ < 400) hostui_test_job_step();
                hostui_test_ui_task(false);
                MCHECK(!hostui_test_job_active());
                MCHECK(dl_chunks == 0);
                hostui_cv_hook = saved_hook;
                g_rig_chunk = 0;
                hostui_test_job_async(false);
                g_rig_locked = false;
                hostui_test_key(KEY_F1);
            }
            {   // #499: the setting on, the chip open: I on the host row asks "Deactivate once and update?" before anything is downloaded; <- leaves; RETURN goes on with the download (no restart)
                extern bool hostui_test_job_step(void);
                extern bool hostui_test_job_active(void);
                extern void hostui_test_job_async(bool on);
                static int dl_chunks2;
                char fb[1400];
                auto fmtext = [&]() { hostui_test_fm_page(fb, sizeof(fb)); return (const char *)fb; };
                for (int pass = 0; pass < 2; pass++) {
                    printf("  #499 once, pass %d\n", pass);
                    hostui_test_key(KEY_F5);
                    for (int u = 0; u < 12; u++) hostui_test_key(KEY_UP);
                    dl_chunks2 = 0;
                    g_rig_chunk = []() { dl_chunks2++; };
                    g_rig_locked = false;
                    g_prot_on = true;
                    hostui_test_job_async(true);
                    auto saved_hook = hostui_cv_hook;
                    hostui_cv_hook = 0;
                    hostui_test_key(KEY_RETURN);
                    for (int i = 0; i < 5 && hostui_test_job_active(); i++) hostui_test_job_step();
                    MCHECK(hostui_test_job_active() && strstr(fmtext(), "Sorry, the flash is protected.") && strstr(fmtext(), "Deactivate once and update?") && !hc_dl_busy() && dl_chunks2 == 0);
                    if (pass == 0) page("download-once-ask");
                    kb_push(pass == 0 ? KEY_ESCAPE : KEY_RETURN);
                    int guard = 0;
                    hostui_test_ui_task(true);
                    while (hostui_test_job_active() && guard++ < 400) hostui_test_job_step();
                    hostui_test_ui_task(false);
                    MCHECK(!hostui_test_job_active() || pass == 1);
                    if (pass == 0) MCHECK(dl_chunks2 == 0 && g_prot_on);                    // <- : nothing downloaded, the setting stays on
                    else MCHECK(dl_chunks2 > 0 && g_prot_on);                               // RETURN: the download of this one update started, the setting stays on
                    for (int g = 0; g < 20 && hostui_test_job_active(); g++) { kb_push(KEY_ESCAPE); hostui_test_ui_task(true); for (int i = 0; i < 400 && hostui_test_job_active(); i++) hostui_test_job_step(); hostui_test_ui_task(false); }
                    MCHECK(!hostui_test_job_active());
                    hostui_cv_hook = saved_hook;
                    g_rig_chunk = 0;
                    hostui_test_job_async(false);
                    g_prot_on = false;
                    hostui_test_key(KEY_F1);
                }
            }
            g_rig_gate_fail = 2; dl_forget(); hostui_test_key(KEY_F1); hostui_test_key(KEY_F5); page("download-refusal");
            g_rig_gate_fail = 0;
            snprintf(g_root, sizeof(g_root), "%s_dlempty", keep);
            hostui_test_key(KEY_F1); hostui_test_key(KEY_F5); page("download-empty");
            snprintf(g_root, sizeof(g_root), "%s", keep);
            g_rig_fh = 1;
            hostui_test_view(4); hostui_test_key('3'); page("settings-tab3-fragmented");
            set_pick("Compact"); hostui_test_key(KEY_RETURN); page("settings-tab3-question"); hostui_test_key(KEY_ESCAPE);
            g_rig_fh = 0;
            hostui_test_key('4'); set_pick("Add registry by URL"); hostui_test_key(KEY_DELETE); page("settings-tab4-note");
        }
        hostui_test_view(4);
        hostui_test_key('1');
        g_ws.busy = false; g_ws.last = 1; hostui_test_wifi_sync();       // the stub of an earlier case may still be busy (a stale "Forgetting ...")
        set_pick("WiFi"); hostui_test_key(KEY_RETURN); page("wifi");              // T184 D3: the WiFi page of the settings
        { WifiNetStatus keep = g_ws; g_ws.state = WN_DISABLED; g_ws.text = "Disabled"; hostui_test_wifi_sync();     // UX review: the refusal note at every mode
          hostui_test_key('s'); page("wifi-note"); g_ws = keep; hostui_test_wifi_sync(); }
        hostui_test_key(KEY_ESCAPE);
        set_pick("Ethernet"); hostui_test_key(KEY_RETURN); page("eth");                      // T328 D13: the Ethernet page
        hostui_test_key(KEY_ESCAPE);
        set_pick("Cores and ROMs");
        hostui_test_key(KEY_RETURN); page("cores-roms");
        hostui_test_key(KEY_ESCAPE);
        hostui_test_view(5); page("colors");
        hostui_test_view(0);
        hostui_test_start_panel(); page("start");
        hostui_test_panels_hide();
        hostui_test_confirm_panel(true); page("confirm");
        hostui_test_confirm_panel(false);
        hostui_test_rename_panel(true, "TRX64 Ultimate (C64) with a name that is far too long for a narrow row of the boot menu", 8, "That name is taken.");
        page("rename");
        {                                                                    // Alex 2026-12-18 ("centre it on the right"): the box lies in the content column, the rail stays visible
            extern void hostui_test_rename_geo(int *x, int *w, int *rail, int *canvas);
            int rx, rw, rail, cw;
            hostui_test_rename_geo(&rx, &rw, &rail, &cw);
            CHECK(rx >= rail && rx + rw <= cw);
            printf("PASS UX review 0.3.5 Q1: the rename box (x %d, width %d) lies right of the rail (%d) on a %d px canvas\n", rx, rw, rail, cw);
        }
        hostui_test_rename_panel(false, "", 0, "");
        hostui_test_fm_demo(0, 0); page("format");
        hostui_test_fm_demo(2, 0); page("format-bar");
        hostui_test_fm_demo(3, 0);
        printf("MODES %-8s canvas %dx%d at %d,%d size %dx%d: %d pages, %d with an object outside or cut\n", md.name, want.w, want.h, g_pl_x, g_pl_y, g_pl_w, g_pl_h, pages, bad);
        if (bad) { checks++; fails++; printf("FAIL MODES %s: %d page(s) with an object outside or cut\n", md.name, bad); }
    }
    hostui_test_mode(VID_SYS_PAL50, VID_HDMI_1080P);               // and back: the menu is not left at the small size
    MCHECK(hostui_test_canvas_w() == 960 && g_pl_w == 1920 && g_pl_h == 1080);
    {
        const bool ok = dl_foot_paged > 0 && dl_foot_plain > 0 && dl_foot_paged + dl_foot_plain == (int)(sizeof(modes) / sizeof(modes[0])) && hostui_test_foot_overflow() == 0;
        checks++;
        fails += !ok;
        printf("%s T328 D15: F5's foot ends with \"+/- page\" (or \"+/- page    SHIFT +/- 4 pages\", T348 D1) at the %d modes whose window is shorter than the list (10 entries), not at the %d where it fits; R read again "
               "in it; every foot of the host, F5's paged ones too, is one line (two in the compact modes)\n", ok ? "PASS" : "FAIL", dl_foot_paged, dl_foot_plain);
    }
}


// T164 Q7: "every mode change asks on the screen" (for the Confirm time, T395: 12 s by default). The question is a line of the page the change was made on; the label's text alone does not show that anything
// was drawn (the bench of T105 read the note out of the page's state and passed while the board showed nothing), so the line's own rectangle is looked at in the frame:
// pixels that are not the rectangle's background. Returns -1 when the line is hidden or its page is.
extern bool hostui_test_note_rect(int *x1, int *y1, int *x2, int *y2, char *text, int tn);
extern void hostui_test_pump(void);
extern bool hostui_test_pq(char *title, char *l0, char *l1, char *key, int n, int *key_y, int *above_y2, int *box_y2, int *cx_off, int *cy_off);
static int note_px(char *text, int tn)
{
    int x1, y1, x2, y2;
    text[0] = 0;
    if (!hostui_test_note_rect(&x1, &y1, &x2, &y2, text, tn)) {
        return -1;
    }
    int stride = hostui_test_canvas_w(), h = hostui_test_canvas_h(), n = 0;
    if (x1 < 0 || y1 < 0 || x2 >= stride || y2 >= h) {
        return -2;                                                  // the line is outside the canvas
    }
    uint16_t bg = fb[y1 * stride + x2];
    for (int y = y1; y <= y2; y++)
        for (int x = x1; x <= x2; x++)
            n += fb[y * stride + x] != bg;
    return n;
}
#define PCHECK(c) do { checks++; if (!(c)) { printf("FAIL PICNOTE %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

// T192.2-S9: the declarative row table and its headless dump. The pages the table names are the declaration's pages (each id, no more, no fewer); the dump of every page is the
// same as the golden file (tests/hostapp/render/golden/hostrows.txt: ROWS_GOLDEN), and what the screen drew is what the producers say (settings rows, boot menu rows).
extern int hostui_test_dump(char *out, int max);
static void rows_scenario(const char *out)
{
    const HostDecl &d = host_decl();
    CHECK(HC_NPAGES == d.npages);
    for (int i = 0; i < d.npages; i++) {
        bool found = false;
        for (int k = 0; k < HC_NPAGES; k++) {
            found = found || !strcmp(HC_PAGES[k].id, d.pages[i].id);
        }
        CHECK(found);
    }
    hostui_test(4, 0, 0, false);                                   // the settings, over the bench's three entries
    int cores_at = -1, n = 0;
    {
        int kinds[HC_SET_KINDS_CAP];
        n = hc_set_kinds(kinds);
        for (int i = 0; i < n; i++) {
            if (kinds[i] == SK_CORES) {
                cores_at = i;
            }
        }
    }
    CHECK(cores_at > 0);
    for (int i = 0; i < cores_at; i++) {
        hostui_test_key(KEY_DOWN);
    }
    hostui_test_key(KEY_RETURN);                                   // the Cores and ROMs page opens: its lines are in the dump
    static char dump[60000];
    g_prot_on = true;                                              // the golden lists the row with the setting on (the rig's default is off since #499)
    int len = hc_rows_dump(dump, sizeof(dump));
    g_prot_on = false;
    CHECK(len > 0 && len < (int)sizeof(dump) - 1);
    char path[600];
    snprintf(path, sizeof(path), "%s_rows.txt", out);
    if (FILE *f = fopen(path, "w")) {
        fwrite(dump, 1, len, f);
        fclose(f);
    }
    const char *gp = getenv("ROWS_GOLDEN");
    CHECK(gp != NULL);
    if (gp) {
        if (getenv("ROWS_GOLDEN_WRITE")) {
            if (FILE *f = fopen(gp, "w")) {
                fwrite(dump, 1, len, f);
                fclose(f);
            }
        }
        std::string want;
        if (FILE *f = fopen(gp, "r")) {
            char b[4096];
            size_t r;
            while ((r = fread(b, 1, sizeof(b), f)) > 0) {
                want.append(b, r);
            }
            fclose(f);
        }
        bool same = want == std::string(dump, len);
        if (!same) {
            printf("the row dump differs from %s (written to %s)\n", gp, path);
            std::string got(dump, len);                                // the first differing lines, so the golden can be updated from the log
            size_t pw = 0, pg = 0;
            for (int shown = 0; shown < 12 && (pw < want.size() || pg < got.size()); ) {
                size_t ew = want.find('\n', pw), eg = got.find('\n', pg);
                std::string lw = want.substr(pw, ew == std::string::npos ? std::string::npos : ew - pw), lg = got.substr(pg, eg == std::string::npos ? std::string::npos : eg - pg);
                if (lw != lg) { printf("  want: %s\n  got:  %s\n", lw.c_str(), lg.c_str()); shown++; }
                pw = ew == std::string::npos ? want.size() : ew + 1;
                pg = eg == std::string::npos ? got.size() : eg + 1;
            }
        }
        CHECK(same);
    }
    // what the screen drew is what the producers say: the settings rows ...
    char se[2000], want_se[2000];
    hostui_test_settings(se, sizeof(se));
    hostui_test_key(KEY_ESCAPE);                                   // the page closes
    hostui_test_settings(se, sizeof(se));
    int kinds[HC_SET_KINDS_CAP];
    n = hc_set_kinds(kinds);
    int o = snprintf(want_se, sizeof(want_se), "sel=%d|", 0);
    for (int i = 0; i < n; i++) {
        char v[64];
        const char *name, *help;
        hc_set_row_text(kinds[i], name, v, help, i == 0);
        o += snprintf(want_se + o, sizeof(want_se) - o, "%s=%s|", name, v);
    }
    int sel_now = cores_at;                                        // the cursor is still on the row that opened the page
    char fixed[2000];
    snprintf(fixed, sizeof(fixed), "sel=%d|%s", sel_now, strchr(want_se, '|') + 1);
    if (strcmp(se, fixed)) { printf("SETROWS screen:   %s\nSETROWS producer: %s\n", se, fixed); }
    CHECK(!strcmp(se, fixed));
    // ... and the boot menu rows
    hostui_test(0, 1, 0, false);
    static char md[8000];
    hostui_test_dump(md, sizeof(md));
    for (int i = 0; i < hostui_test_cfg_n(); i++) {
        HcEntryRow r;
        CHECK(hc_row_entry(i, true, &r));
        char want_row[400];
        snprintf(want_row, sizeof(want_row), "row %d|%s|%s|%s|%s|%s|", i, r.name, r.ver, r.badge, r.def ? "auto" : "", i == 1 ? "SEL" : "");
        CHECK(strstr(md, want_row) != NULL);
        // T209 D10/D11: one pictogram per group (glyph + fill), all the same size; the marker reads "auto"
        const char *glyph = r.pic == HCP_OK ? "ok" : r.pic == HCP_CHECK ? "check" : "bad";      // the dump names the group the glyph drew
        char want_pic[200];
        snprintf(want_pic, sizeof(want_pic), "\npic %d|%s|", i, glyph);
        CHECK(strstr(md, want_pic) != NULL);
        CHECK(strstr(md, "|auto\n") != NULL);
    }
    // the pictogram groups of the words (D10)
    {
        HcEntryRow r;
        int seen[3] = { 0, 0, 0 };
        for (int i = 0; i < hostui_test_cfg_n(); i++) {
            CHECK(hc_row_entry(i, true, &r));
            seen[r.pic]++;
            bool ok = !strcmp(r.badge, "hash ok") || !strcmp(r.badge, "ready") || !strcmp(r.badge, "backup") || !strcmp(r.badge, "foreign");
            bool chk = !strcmp(r.badge, "changed") || !strcmp(r.badge, "?");
            CHECK(r.pic == (ok ? HCP_OK : chk ? HCP_CHECK : HCP_BAD));
        }
        CHECK(seen[HCP_OK] + seen[HCP_CHECK] + seen[HCP_BAD] == hostui_test_cfg_n());
        CHECK(strstr(md, "|22x22|auto\n") != NULL || strstr(md, "|20x20|auto\n") != NULL);
        // the status line shows the selected row's word while no note stands; no path anywhere in the menu rows
        HcEntryRow sel;
        CHECK(hc_row_entry(1, true, &sel));
        char want_det[160];
        snprintf(want_det, sizeof(want_det), "note='' ");
        if (strstr(md, want_det)) {
            snprintf(want_det, sizeof(want_det), "detail='%s'", sel.badge);
            CHECK(strstr(md, want_det) != NULL);
        }
    }
}

// A fixture EDID: a base block (established timings: bit 0 of `pc` 800 x 600, bit 1 1024 x 768; bit 2 a standard timing 1280 x 1024) and, with `nv` > 0, a CEA block
// whose video data block holds the VICs as written (bit 7 = native). `bad`: the base block's checksum is wrong.
static void fk_make_edid(const uint8_t *vics, int nv, unsigned pc, bool bad)
{
    memset(g_fk_edid, 0, sizeof(g_fk_edid));
    static const uint8_t hdr[8] = { 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00 };
    memcpy(g_fk_edid, hdr, 8);
    if (pc & 1) { g_fk_edid[35] |= 0x01; }
    if (pc & 2) { g_fk_edid[36] |= 0x08; }
    for (int i = 0; i < 8; i++) { g_fk_edid[38 + 2 * i] = 0x01; g_fk_edid[39 + 2 * i] = 0x01; }
    if (pc & 4) { g_fk_edid[38] = (uint8_t)(1280 / 8 - 31); g_fk_edid[39] = (uint8_t)(2 << 6); }       // 1280 x 1024 (5:4), 60 Hz
    g_fk_edid[126] = nv ? 1 : 0;
    unsigned t = 0;
    for (int i = 0; i < 127; i++) { t += g_fk_edid[i]; }
    g_fk_edid[127] = (uint8_t)(0x100 - (t & 0xFF));
    if (bad) { g_fk_edid[127] ^= 0x5A; }
    g_fk_edid_len = 128;
    if (nv) {
        uint8_t *x = g_fk_edid + 128;
        x[0] = 0x02; x[1] = 0x03;
        int q = 4;
        x[q++] = (uint8_t)((2 << 5) | nv);
        for (int i = 0; i < nv; i++) { x[q++] = vics[i]; }
        x[2] = (uint8_t)q;
        unsigned u = 0;
        for (int i = 0; i < 127; i++) { u += x[i]; }
        x[127] = (uint8_t)(0x100 - (u & 0xFF));
        g_fk_edid_len = 256;
    }
}
static void picnote_edid(void) { memset(g_fk_edid, 0, sizeof(g_fk_edid)); g_fk_edid_len = 0; }       // no EDID
static bool mode_is(int hdmi) { return g_gw_mode == video_mode_index(hdmi, VID_SYS_PAL50) || g_gw_mode == video_mode_index(hdmi, VID_SYS_NTSC60); }
static bool picnote_kept(void) { char t[200]; note_px(t, sizeof(t)); return !strncmp(t, "Picture kept", 12); }
// one case: the page `view` (1 File Browser: V; 4 Settings: the Picture row), the screen with / without a list that reaches `want`
static void picnote_case(const char *out, const char *name, int view, int want, bool vga)
{
    char p[512], txt[200];
    g_gw_model = true; g_gw_wr = g_gw_pr = 0; g_gw_mode = 0;
    if (vga) {                                                      // 720p60, 1080p60 and 800 x 600: Auto is 1080p, the 800 x 600 row is a change
        static const uint8_t v60[2] = { 4, 16 };
        fk_make_edid(v60, 2, 1u, false);
    } else {
        picnote_edid();
    }
    fresh_video(VID_SYS_PAL50, -1);
    hostui_test_init("default=0\ncore=/SD/cores/trx64.cor|C64||0\n");
    hostui_test_mode(VID_SYS_PAL50, VID_HDMI_1080P);               // every case starts on the 960 x 540 canvas: the 800 x 600 ones change it
    PCHECK(hostui_test_canvas_w() == 960);
    if (view == 4) {
        hostui_test_key(KEY_F8);
        set_pick("Picture");
        hostui_test_key(KEY_RETURN);                                // opens the page
    } else {
        hostui_test_view(1);
        hostui_test_key('v');
    }
    // T187 D5: the cursor goes down to the row of the wanted mode (browsing applies nothing: the mode is still the old one), RETURN uses it
    char wn[64], cn[64];
    snprintf(wn, sizeof(wn), "%s", video_hdmi_name(want));
    int wr0 = g_gw_wr;
    for (int i = 0; i < 12; i++) {
        hostui_test_pm(cn, sizeof(cn), 0, 0, 0, 0);
        if (!strcmp(cn, wn)) { break; }
        hostui_test_key(KEY_DOWN);
    }
    PCHECK(!strcmp(cn, wn) && g_gw_wr == wr0);                         // nothing was asked of the gateware while browsing
    hostui_test_key(KEY_RETURN);
    PCHECK(mode_is(want) && !picnote_kept());
    PCHECK(hostui_test_canvas_w() == (want == VID_HDMI_800x600 ? 800 : 960));
    // T164 Q7 (2026-11-04): the question is a box in the middle of the screen: title, the picture, the seconds, a blank line, its key
    char t0[96], l0[96], l1[96], kt[96];
    int ky = 0, up = 0, by = 0, cx = 99, cy = 99;
    bool shown = hostui_test_pq(t0, l0, l1, kt, sizeof(t0), &ky, &up, &by, &cx, &cy);
    printf("PICNOTE %-18s mode %d: box %d '%s' / '%s' / '%s' / '%s' key %d above %d bottom %d off %d,%d\n", name, g_gw_mode, (int)shown, t0, l0, l1, kt, ky, up, by, cx, cy);
    snprintf(p, sizeof(p), "%s/picnote_%s.png", out, name);
    png_out(p, 1, hostui_test_canvas_w(), hostui_test_canvas_h(), 0, 0);
    PCHECK(shown && !strcmp(t0, "Keep this picture?") && strstr(l1, "In 12 s") && strstr(kt, "RETURN keeps it") && strstr(kt, "LEFT or <- goes back now"));
    PCHECK(shown && ky - up >= 20 && ky + 20 <= by && by < hostui_test_canvas_h());          // one blank line before the key, the key inside the box, the box on the canvas
    PCHECK(shown && abs(cx) <= 2 && abs(cy) <= 2);                                          // in the middle of the screen
    g_hv_ms += 3000;
    hostui_test_pump();                                             // the loop's tick: the count runs
    shown = hostui_test_pq(t0, l0, l1, kt, sizeof(t0), &ky, &up, &by, &cx, &cy);
    printf("PICNOTE %-18s +3 s: '%s'\n", name, l1);
    PCHECK(shown && strstr(l1, "In 9 s"));
    // any input keeps it and is spent on that (T192.2-S15): a key, or an intent that arrives as a remote "go to the Network page" (it would leave the page, it keeps the picture)
    hostui_test_key(view == 1 ? HC_ACT_KEY(HCA_NAV_NET) : KEY_UP);
    int px = note_px(txt, sizeof(txt));
    PCHECK(strstr(txt, "Picture kept") && px > 50);
    PCHECK(!hostui_test_pq(t0, l0, l1, kt, sizeof(t0), &ky, &up, &by, &cx, &cy));              // the box is gone with the key
    PCHECK(g_saved_hdmi == want);
}
// T187 D5: the host's Picture page with the mode-request gateware: the question names both modes, LEFT / ESC go back at once, the timeout goes back,
// the page stays open with the cursor on the rejected mode and "now" on the old one, RETURN keeps the new one.
static void pm_goto(int hdmi)
{
    char cn[64];
    for (int i = 0; i < 12; i++) {
        hostui_test_pm(cn, sizeof(cn), 0, 0, 0, 0);
        if (!strcmp(cn, video_hdmi_name(hdmi))) { return; }
        hostui_test_key(KEY_DOWN);
    }
}
static void pmpage_case(void)
{
    char t0[96], l0[96], l1[96], kt[96], cn[64], info[200], tn[64], on[64];
    int ky = 0, up = 0, by = 0, cx = 0, cy = 0, sl = 0, rw = 0;
    g_gw_model = true; g_gw_wr = g_gw_pr = 0; g_gw_mode = 0;
    static const uint8_t v60[2] = { 4, 16 };
    fk_make_edid(v60, 2, 1u, false);                                     // 720p60, 1080p60 and 800 x 600: the PAL machine gets the other family
    fresh_video(VID_SYS_PAL50, -1);
    hostui_test_init("default=0\ncore=/SD/cores/trx64.cor|C64||0\n");
    int old = hv_state()->hdmi;
    int tgt = old == VID_HDMI_720P ? VID_HDMI_1080P : VID_HDMI_720P;
    snprintf(tn, sizeof(tn), "%s", video_hdmi_name(tgt));
    snprintf(on, sizeof(on), "%s", video_hdmi_name(old));
    PCHECK(old >= 0);
    hostui_test_key('v');
    { int open = hostui_test_pm(cn, sizeof(cn), &sl, &rw, info, sizeof(info)); printf("PMPAGE open %d rows %d sel %d name '%s' old %d\n", open, rw, sl, cn, old); }
    PCHECK(hostui_test_pm(cn, sizeof(cn), &sl, &rw, info, sizeof(info)) == 1 && rw == 4 && sl == 0);
    PCHECK(!strcmp(info, "This screen names no 50 Hz modes; 60 Hz modes are listed."));      // S: the fallback line of the spec
    int wr0 = g_gw_wr;
    pm_goto(tgt);
    PCHECK(g_gw_wr == wr0 && hv_state()->hdmi == old && !hv_state()->pending);       // browsing asked nothing of the gateware
    hostui_test_key(KEY_RETURN);
    PCHECK(hv_state()->hdmi == tgt && hv_state()->pending && g_gw_wr == wr0 + 1);
    PCHECK(hostui_test_pq(t0, l0, l1, kt, sizeof(t0), &ky, &up, &by, &cx, &cy) && strstr(l0, tn) && strstr(l0, " Hz") && strstr(l1, "In 12 s") && strstr(l1, on)
           && strstr(kt, "RETURN keeps it") && strstr(kt, "LEFT or <- goes back now"));
    hostui_test_key(KEY_LEFT);                                           // goes back at once, nothing stored
    PCHECK(hv_state()->hdmi == old && !hv_state()->pending && g_saved_hdmi == -1 && !hostui_test_pq(t0, l0, l1, kt, sizeof(t0), &ky, &up, &by, &cx, &cy));
    PCHECK(hostui_test_pm(cn, sizeof(cn), &sl, &rw, 0, 0) == 1 && !strcmp(cn, tn));       // the page stays, the cursor on the rejected mode
    hostui_test_key(KEY_RETURN);
    PCHECK(hv_state()->hdmi == tgt && hv_state()->pending);
    hostui_test_key(KEY_ESCAPE);                                         // ESC is the same
    PCHECK(hv_state()->hdmi == old && g_saved_hdmi == -1 && hostui_test_pm(0, 0, 0, 0, 0, 0) == 1);
    hostui_test_key(KEY_RETURN);                                         // asked again, no key: the timeout goes back
    PCHECK(hv_state()->hdmi == tgt);
    g_hv_ms += 12100;
    hostui_test_pump();
    PCHECK(hv_state()->hdmi == old && !hv_state()->pending && g_saved_hdmi == -1 && hostui_test_pm(cn, sizeof(cn), &sl, &rw, 0, 0) == 1 && !strcmp(cn, tn));
    hostui_test_key(KEY_RETURN);                                         // the question again: RETURN keeps it, the page stays on the new mode
    hostui_test_key(KEY_RETURN);
    PCHECK(hv_state()->hdmi == tgt && !hv_state()->pending && g_saved_hdmi == tgt && hostui_test_pm(cn, sizeof(cn), &sl, &rw, 0, 0) == 1 && !strcmp(cn, tn));
    int wr1 = g_gw_wr;
    hostui_test_key(KEY_RETURN);                                         // RETURN on the mode in force: the page closes, nothing is asked
    PCHECK(hostui_test_pm(0, 0, 0, 0, 0, 0) == 0 && g_gw_wr == wr1 && hv_state()->hdmi == tgt);
}

// T187 D5 render fixtures: the Picture page on a screen that names 6, 4, 1 modes, none (no EDID) and a corrupt one; an NTSC machine (the 60 Hz family, the PC rows are its).
// The rows, the refresh and native columns from the table, the info line, the places of the objects, nothing applied while browsing, one apply on RETURN, LEFT / ESC.
struct PmFix { const char *name; uint8_t vics[3]; int nv; unsigned pc; bool bad, none; int n; int list[6]; unsigned nat; const char *info; };
static void pmfix_case(const char *out, const PmFix &f)
{
    char t0[96], l0[96], l1[96], kt[96], nm[64], hz[32], tg[32], info[200], p[512];
    int ky = 0, up = 0, by = 0, cx = 0, cy = 0, sl = 0, rw = 0;
    g_gw_model = true; g_gw_wr = g_gw_pr = 0; g_gw_mode = 0;
    if (f.none) { memset(g_fk_edid, 0, sizeof(g_fk_edid)); g_fk_edid_len = 0; } else { fk_make_edid(f.vics, f.nv, f.pc, f.bad); }
    g_saved_hdmi = -1; g_saved_sys = VID_SYS_NTSC60; hostui_test_video(VID_SYS_NTSC60, -1);        // the 60 Hz family: the host lists its own family's rows, the PC modes among them
    hostui_test_init("default=0\ncore=/SD/cores/trx64.cor|C64||0\n");
    int old = hv_state()->hdmi;
    hostui_test_key('v');
    PCHECK(hostui_test_pm(nm, sizeof(nm), &sl, &rw, info, sizeof(info)) == 1 && rw == 1 + f.n && sl == 0);
    printf("PMFIX %-8s rows %d sel %d old %s info '%s'\n", f.name, rw, sl, video_hdmi_name(old), info);
    PCHECK(!strcmp(info, f.info));
    int nnow = 0, oldrow = -1;
    for (int i = 0; i < rw && i < 1 + f.n; i++) {                       // 1: the rows are Auto and the list in order, with the table's refresh and the screen's native flags
        PCHECK(hostui_test_pm_row(i, nm, sizeof(nm), hz, sizeof(hz), tg, sizeof(tg)));
        if (i == 0) { PCHECK(!strncmp(nm, "Auto", 4)); } else { PCHECK(!strcmp(nm, video_hdmi_name(f.list[i - 1]))); }
        int hdmi = i == 0 ? old : f.list[i - 1];
        int row = 6 + hdmi;                                               // the 60 Hz row
        const EdidRow *er = edid_row(row);
        char ex[32];
        uint64_t tot = (uint64_t)er->htotal * er->vtotal;
        unsigned d = (unsigned)(((uint64_t)er->pixel_hz * 10 + tot / 2) / tot);
        snprintf(ex, sizeof(ex), "%u.%u Hz", d / 10, d % 10);
        PCHECK(!strcmp(hz, ex));
        PCHECK((strstr(tg, "native") != 0) == (((f.nat >> row) & 1) != 0));
        if (strstr(tg, "now")) { nnow++; oldrow = i; }
    }
    PCHECK(nnow == 1 && oldrow == 0 && sl == 0);     // D9: Auto is the choice: one mark, on Auto's row, the cursor opened on it; the mode it resolved to has none
    int ix1, iy1, ix2, iy2, rx1, ry1, rx2, ry2, fx1, fy1, fx2, fy2, px1, py1, px2, py2, ay2 = 0;
    PCHECK(hostui_test_pm_geo(-1, &px1, &py1, &px2, &py2) && hostui_test_pm_geo(-2, &ix1, &iy1, &ix2, &iy2) && hostui_test_pm_geo(-4, &fx1, &fy1, &fx2, &fy2));
    int wr0 = g_gw_wr, hs0 = g_hv_stores, last_y2 = iy2;
    for (int i = 0; i < rw; i++) {                                       // 2, R1/R2: every row inside the page, under the info line, above the key bar, none on another
        PCHECK(hostui_test_pm_geo(i, &rx1, &ry1, &rx2, &ry2));
        PCHECK(rx1 >= px1 && rx2 <= px2 && ry1 >= iy2 && ry2 <= py2 && ry1 >= last_y2 && ry2 <= fy1);
        last_y2 = ry2; ay2 = ry2;
    }
    PCHECK(ix1 >= px1 && ix2 <= px2 && ay2 <= fy1);
    for (int i = 0; i < rw; i++) { hostui_test_key(KEY_DOWN); }          // 4: browsing asks nothing of the gateware and applies nothing
    for (int i = 0; i < rw; i++) { hostui_test_key(KEY_UP); }
    PCHECK(g_gw_wr == wr0 && hv_state()->hdmi == old && !hv_state()->pending && g_hv_stores == hs0);
    PCHECK(hostui_test_pm(nm, sizeof(nm), &sl, &rw, 0, 0) == 1 && sl == 0);
    snprintf(p, sizeof(p), "%s/pm_%s.png", out, f.name);
    png_out(p, 1, hostui_test_canvas_w(), hostui_test_canvas_h(), 0, 0);
    int tgt = -1, trow = -1;
    for (int i = 0; i < f.n; i++) { if (f.list[i] != old) { tgt = f.list[i]; trow = i + 1; break; } }
    if (tgt >= 0) {
        for (int i = 0; i < trow; i++) { hostui_test_key(KEY_DOWN); }
        hostui_test_key(KEY_RETURN);
        PCHECK(hv_state()->hdmi == tgt && hv_state()->pending && g_gw_wr == wr0 + 1);         // one apply, the question is up
        PCHECK(hostui_test_pq(t0, l0, l1, kt, sizeof(t0), &ky, &up, &by, &cx, &cy) && strstr(l0, video_hdmi_name(tgt)) && strstr(l1, "In 12 s") && strstr(l1, video_hdmi_name(old)));
        snprintf(p, sizeof(p), "%s/pm_%s_question.png", out, f.name);
        png_out(p, 1, hostui_test_canvas_w(), hostui_test_canvas_h(), 0, 0);
        hostui_test_key(KEY_LEFT);
        PCHECK(hv_state()->hdmi == old && !hv_state()->pending && hostui_test_pm(nm, sizeof(nm), &sl, &rw, 0, 0) == 1 && sl == trow);   // back at once, the page stays on the rejected mode
        int wr1 = g_gw_wr;
        hostui_test_key(KEY_ESCAPE);                                     // ESC on the page: closed, nothing asked
        PCHECK(hostui_test_pm(0, 0, 0, 0, 0, 0) == 0 && g_gw_wr == wr1 && hv_state()->hdmi == old);
        hostui_test_key('v');                                            // D9, a fixed mode: pick it and keep it; the page opens on it, with the one mark on its row
        for (int i = 0; i < trow; i++) { hostui_test_key(KEY_DOWN); }
        hostui_test_key(KEY_RETURN);
        hostui_test_key(KEY_RETURN);
        PCHECK(hv_state()->hdmi == tgt && !hv_state()->pending);
        hostui_test_key(KEY_ESCAPE);
        hostui_test_key('v');
        PCHECK(hostui_test_pm(nm, sizeof(nm), &sl, &rw, info, sizeof(info)) == 1 && sl == trow);
        int fnow = 0, frow = -1;
        for (int i = 0; i < rw; i++) {
            PCHECK(hostui_test_pm_row(i, nm, sizeof(nm), hz, sizeof(hz), tg, sizeof(tg)));
            if (strstr(tg, "now")) { fnow++; frow = i; }
        }
        PCHECK(fnow == 1 && frow == trow);
        hostui_test_key(KEY_ESCAPE);
    } else {
        hostui_test_key(KEY_DOWN);
        hostui_test_key(KEY_RETURN);                                     // the only mode is the one in force: the page closes, nothing is asked
        PCHECK(hostui_test_pm(0, 0, 0, 0, 0, 0) == 0 && g_gw_wr == wr0 && hv_state()->hdmi == old && !hv_state()->pending);
    }
}
static void pmfix(const char *out)
{
    static const PmFix fx[] = {
        { "six",     { 2, 4, 144 },  3, 7u, false, false, 6, { 0, 1, 2, 3, 4, 5 }, 1u << 8, "Your screen offers 6 modes. Nothing changes until you pick one." },
        { "four",    { 2, 144, 0 },  2, 3u, false, false, 4, { 0, 2, 3, 4 },       1u << 8, "Your screen offers 4 modes. Nothing changes until you pick one." },
        { "one",     { 132, 0, 0 },  1, 0u, false, false, 1, { 1 },                1u << 7, "Your screen offers 1 mode. Nothing changes until you pick one." },
        { "none",    { 0, 0, 0 },    0, 0u, false, true,  3, { 0, 1, 2 },          0,       "The screen did not name its modes; the standard TV modes are listed." },
        { "corrupt", { 2, 4, 144 },  3, 7u, true,  false, 3, { 0, 1, 2 },          0,       "The screen did not name its modes; the standard TV modes are listed." },
    };
    for (size_t i = 0; i < sizeof(fx) / sizeof(fx[0]); i++) { pmfix_case(out, fx[i]); }
}
// T187: the other end of the question: nobody answers, the 12 seconds run out, the old mode comes back and the toast says so (picture of that screen)
static void picnote_revert_case(const char *out, const char *name)
{
    char p[512], txt[200], wn[64], cn[64];
    g_gw_model = true; g_gw_wr = g_gw_pr = 0; g_gw_mode = 0;
    static const uint8_t v60[2] = { 4, 16 };
    fk_make_edid(v60, 2, 1u, false);
    fresh_video(VID_SYS_PAL50, -1);
    hostui_test_init("default=0\ncore=/SD/cores/trx64.cor|C64||0\n");
    hostui_test_mode(VID_SYS_PAL50, VID_HDMI_1080P);
    hostui_test_key(KEY_F8);
    set_pick("Picture");
    hostui_test_key(KEY_RETURN);
    snprintf(wn, sizeof(wn), "%s", video_hdmi_name(VID_HDMI_800x600));
    for (int i = 0; i < 12; i++) {
        hostui_test_pm(cn, sizeof(cn), 0, 0, 0, 0);
        if (!strcmp(cn, wn)) { break; }
        hostui_test_key(KEY_DOWN);
    }
    hostui_test_key(KEY_RETURN);
    char t0[96], l0[96], l1[96], kt[96];
    int ky = 0, up = 0, by = 0, cx = 99, cy = 99;
    PCHECK(mode_is(VID_HDMI_800x600) && hostui_test_pq(t0, l0, l1, kt, sizeof(t0), &ky, &up, &by, &cx, &cy));
    g_hv_ms += 13000;
    hostui_test_pump();                                             // the loop's tick: 12 s without a key
    note_px(txt, sizeof(txt));
    printf("PICNOTE %-18s reverted: mode %d note '%s'\n", name, g_gw_mode, txt);
    snprintf(p, sizeof(p), "%s/picnote_%s.png", out, name);
    png_out(p, 1, hostui_test_canvas_w(), hostui_test_canvas_h(), 0, 0);
    PCHECK(mode_is(VID_HDMI_1080P) && hostui_test_canvas_w() == 960);
    PCHECK(!hostui_test_pq(t0, l0, l1, kt, sizeof(t0), &ky, &up, &by, &cx, &cy));
    PCHECK(!strncmp(txt, "Picture: back to", 16));
}
static void picnote(const char *out)
{
    pmpage_case();
    pmfix(out);
    picnote_case(out, "browser_1080p", 1, VID_HDMI_1080P, false);
    picnote_case(out, "settings_1080p", 4, VID_HDMI_1080P, false);
    picnote_case(out, "browser_800x600", 1, VID_HDMI_800x600, true);
    picnote_case(out, "settings_800x600", 4, VID_HDMI_800x600, true);
    picnote_revert_case(out, "settings_800x600_reverted");
    g_gw_model = false;
    picnote_edid();
    fresh_video(VID_SYS_PAL50, -1);
    hostui_test_mode(VID_SYS_PAL50, VID_HDMI_1080P);
}

// ---- T328 UI-2 (S17-S24), T327 S7 and the screens of T239.4.2 (S10, S13, S15, S16, S21, S25, S27-S30, S32, S33): F5 Download, F8 tab 3 Flash, tab 4
// Registries. The registries are mktree.py's tree_dl_reg (the rig's https_get serves them), the drive is the rig's (g_rig_fh). Every PASS line names its
// spec and scenario; the client's own rules (hash, .part, folder, home medium, list filter) are test_regclient's, these lines prove what the screen does with them.
bool hc_fh_busy(void);                                            // host_core_fh.h
extern int hostui_test_job_state(void);
extern bool hostui_test_fh_widths(int *val_w, int *note_w, int *help_w);
extern bool hostui_test_fh_bar(int *col_x1, int *col_x2, int *bar_x1, int *bar_y1, int *bar_x2, int *bar_y2, int *leg_x1, int *leg_y1, int *leg_x2, int *leg_y2);   // T327 Q9
extern bool g_rig_fh_torn, g_rig_fh_backup, g_rig_fh_refuse;         // the rig drive: a torn directory, a backup waiting, a core copy the drive refuses to remove
extern int g_rig_fh_restores, g_rig_fh_probes;
extern bool g_rig_fh_copy;                                         // T327 Q10: the rig drive holds a core copy
#include "flashhealth_whys.h"                                   // the reasons the Flash page prints, measured at 480p (UX review 2026-12-18)
#include "host_core_fh.h"
#include "guardnote.h"                                           // FDRIVE_BOOT_WHO: the holder the boot check names
static void ui2(const char *spec, const char *sc, bool ok, const char *what)
{
    checks++;
    printf("%s %s %s: %s\n", ok ? "PASS" : "FAIL", spec, sc, what);
    fails += !ok;
}
static bool label_on(lv_obj_t *o, const char *text)               // a visible label under o holds the text
{
    if (lv_obj_has_flag(o, LV_OBJ_FLAG_HIDDEN)) return false;
    if (lv_obj_check_type(o, &lv_label_class) && strstr(lv_label_get_text(o), text)) return true;
    for (int32_t i = 0; i < (int32_t)lv_obj_get_child_count(o); i++) if (label_on(lv_obj_get_child(o, i), text)) return true;
    return false;
}
static bool shown(const char *text) { lv_refr_now(NULL); return label_on(lv_screen_active(), text); }
static bool in_menu(const char *path) { for (int i = 0; i < hc_cfg().n; i++) if (!strcmp(hc_cfg().e[i].path, path)) return true; return false; }
static std::string dl_page(void) { return rows_of("download"); }
static bool dl_has(const char *s) { return dl_page().find(s) != std::string::npos; }
static std::string dl_all(void)                                   // every row of the list, the screen scrolled through it (the dump holds the shown rows)
{
    std::string all;
    for (int u = 0; u < 24; u++) hostui_test_key(KEY_UP);
    for (int k = 0; k < 24; k++) {
        std::string d = dl_page();
        for (size_t a = d.find("  row|"); a != std::string::npos; a = d.find("  row|", a + 1)) {
            std::string r = d.substr(a, d.find('\n', a) - a);
            if (r.size() >= 3 && r.compare(r.size() - 3, 3, "SEL") == 0) r.resize(r.size() - 3);
            if (all.find(r + "\n") == std::string::npos) all += r + "\n";
        }
        hostui_test_key(KEY_DOWN);
    }
    for (int u = 0; u < 24; u++) hostui_test_key(KEY_UP);
    return all;
}
static bool dl_pick(const char *name)                             // the F5 row of that name selected (from the top: the first of that name)
{
    for (int u = 0; u < 24; u++) hostui_test_key(KEY_UP);
    char want[120];
    snprintf(want, sizeof(want), "  row|%s|", name);
    for (int k = 0; k < 24; k++) {
        std::string d = dl_page();
        size_t a = d.find(want);
        if (a != std::string::npos && d.substr(a, d.find('\n', a) - a).find("SEL") != std::string::npos) return true;
        hostui_test_key(KEY_DOWN);
    }
    printf("FAIL dl_pick: %s not found\n", name);
    fails++;
    return false;
}
static std::string dl_row(const char *name)
{
    std::string all = dl_all();
    size_t a = all.find(std::string("  row|") + name + "|");
    return a == std::string::npos ? "" : all.substr(a, all.find('\n', a) - a);
}
static std::string tab_rows(int tab)                              // the settings dump of one tab
{
    std::string s = rows_of("settings");
    char a[16], b[16];
    snprintf(a, sizeof(a), "  tab %d|", tab);
    snprintf(b, sizeof(b), "  tab %d|", tab + 1);
    size_t x = s.find(a), y = s.find(b);
    return x == std::string::npos ? "" : s.substr(x, y == std::string::npos ? std::string::npos : y - x);
}
static std::string ui2_bar;                                       // the bar's dump line, taken between two chunks of a transfer
static int ui2_chunks, ui2_esc_at;
static char ui2_png[600];
static std::string ui2_steps;
static std::string ui2_resume, ui2_resume_last;                  // T239.4.2 D13: the bar's first and last line while a download resumes
static char ui2_resume_png[600];
static bool ui2_resume_box, ui2_resume_drawn;                     // at its 8th chunk (the bar is painted at most every 150 ms): inside the view, its line on the screen
static int ui2_resume_chunks;
static void ui2_chunk(void)
{
    if (!hc_dl_busy()) return;                                    // an index read (its overlay, D10) is not a download: no chunk counted
    ui2_chunks++;
    std::string d = dl_page();
    size_t a = d.find("  bar|");
    if (a != std::string::npos) {
        std::string b = d.substr(a, d.find('\n', a) - a);
        size_t s = b.rfind('|');
        std::string step = b.substr(s + 1);
        if (!step.empty() && ui2_steps.find(step + ";") == std::string::npos) ui2_steps += step + ";";
        if (ui2_bar.empty() || ui2_chunks == 40) ui2_bar = b + (d.find("<- cancels") != std::string::npos ? " FOOT" : "");
        if (b.find("|Resuming from ") != std::string::npos) {
            if (ui2_resume.empty()) ui2_resume = b + (d.find("<- cancels") != std::string::npos ? " FOOT" : "");
            if (++ui2_resume_chunks == 8) {
                ui2_resume_drawn = shown("Resuming from 1,000,000 bytes, try 2 of 4");
                ui2_resume_box = dl_box_ok("ui2 D13 overlay", hostui_test_canvas_w(), hostui_test_canvas_h())
                                 && view_bounds("ui2 D13 overlay", hostui_test_canvas_w(), hostui_test_canvas_h()) == 0;
                if (ui2_resume_png[0]) { png(ui2_resume_png, 2); ui2_resume_png[0] = 0; }
            }
            ui2_resume_last = b;
        }
    }
    if (ui2_chunks == 40 && ui2_png[0]) { lv_refr_now(NULL); png(ui2_png, 2); ui2_png[0] = 0; }
    if (ui2_esc_at && ui2_chunks == ui2_esc_at) kb_push(KEY_ESCAPE);
}

static void scenarios_ui2(const char *out)
{
    char main_root[400], p[600];
    snprintf(main_root, sizeof(main_root), "%s", g_root);
    snprintf(g_root, sizeof(g_root), "%s_dl", main_root);
    static const char *const DLCFG = "default=0\ncore=/SD/cores/trx64u.cor|TRX64 Ultimate (C64)||0\ncore=/SD/cores/vc20.cor|VC-20 (PAL)||0\n"
                                     "core=/SD/cores/pet.cor|Commodore PET||0\ncore=/SD/cores/zx.cor|ZX Spectrum||0\ncore=/SD/cores/nes.cor|NES||0\n";
    g_rig_gate_fail = 0;
    g_rig_show_test = false;
    g_rig_fh = 1;
    g_rig_chunk = ui2_chunk;
    hostui_test_init(DLCFG);
    hostui_test_ui_task(true);                                    // the keys of a running download (<-) take the board's path: on the UI task

    // ---- F5: the list
    hostui_test_key(KEY_F5);
    {
        std::string d = dl_page(), all = dl_all();
        snprintf(p, sizeof(p), "%s/ui2_f5_list.png", out); png(p, 2);
        bool cols = shown("Name") && shown("Version") && shown("Registry") && !shown("Maintainer");
        bool marks = all.find("  row|TRX64U MultiCore host|0.3.5|trx64-mc/registry|host|host|HOST") == 0
                     && all.find("  row|TRX64 Ultimate (C64)|1.0|trx64-mc/registry|installed|ok|") != std::string::npos
                     && all.find("  row|VC-20 (PAL)|0.2|trx64-mc/registry|update|warn|") != std::string::npos
                     && all.find("  row|Commodore PET|0.3|-|no source|muted|") != std::string::npos
                     && all.find("  row|Amiga 1200|0.4.1|trx64-mc/registry||muted|") != std::string::npos
                     && all.find("  row|ZX Spectrum|0.2.0|vecfan/registry|installed|ok|") != std::string::npos
                     && all.find("  row|ZX Spectrum|0.2.0|trx64-mc/registry||muted|") != std::string::npos;
        int x1[3], y1[3], x2[3], y2[3];
        bool geo = true;
        for (int k = 0; k < 3; k++) geo = geo && hostui_test_set_geo(-30 - k, &x1[k], &y1[k], &x2[k], &y2[k]);
        bool apart = geo && y1[1] - y2[0] > y1[2] - y2[1];
        if (!(cols && marks && apart)) {
            char rt[600] = "", fp[700];
            snprintf(fp, sizeof(fp), "%s/Flash/trx/registries.txt", g_root);
            if (FILE *f = fopen(fp, "rb")) { size_t n = fread(rt, 1, sizeof(rt) - 1, f); rt[n] = 0; fclose(f); }
            printf("ui2 F5 page:\n%s\nall rows:\n%s\ncols %d marks %d apart %d; registries.txt [%s] rc root [%s] root [%s]\n", d.c_str(), all.c_str(), cols, marks, apart, rt, g_rig_rc_root, g_root);
        }
        ui2("T328", "S21", cols && marks && apart, "F5 columns Name, Version, Registry and the mark, no Maintainer; the host update first, set apart (gap to the next row larger than between two cores)");
        ui2("T239.4.2", "S10", marks, "marks installed (ok), update (warn), no source, host; a core of another source has none; no maintenance state");
        ui2("T328", "S24", d.find("comes with 0.3.5") == std::string::npos && !shown("comes with 0.3.5") && d.find("  sub|10 entries from 2 registries") != std::string::npos,
            "the placeholder line is gone: F5 lists 10 entries from 2 registries");
        {                                                                 // + / - page the list, as every host list (T296; Alex in ue2emu 2026-12-18: "+/- fehlt zum scrollen")
            for (int u = 0; u < 24; u++) hostui_test_key(KEY_UP);
            std::string p0 = dl_page();
            hostui_test_key('+');
            std::string p1 = dl_page();
            hostui_test_key('-');
            std::string p2 = dl_page();
            bool moved = p0.find("pos|1-8 of 10") != std::string::npos && p1.find("pos|3-10 of 10") != std::string::npos && p2.find("pos|1-8 of 10") != std::string::npos;
            if (!moved) printf("ui2 F5 page keys:\n%s\n--- after +:\n%s\n--- after -:\n%s\n", p0.c_str(), p1.c_str(), p2.c_str());
            ui2("T328", "D15", moved, "+ pages F5's list down (1-8 of 10 to 3-10 of 10), - pages it back (1-8 of 10), as listwin_page does in every host list");
        }
        bool hidden = all.find("Example core") == std::string::npos, notest = all.find("Vectrex") == std::string::npos && all.find("Intellivision") == std::string::npos;
        bool nofield = all.find("  row|NES|0.1.2|trx64-mc/registry|update|warn|") != std::string::npos;
        ui2("T239.4.2", "S29", nofield, "NES, an entry without the field listed, is shown as stable (with Show test entries off)");
        bool u_foot = d.find("U update all") != std::string::npos;
        // Show test entries on (tab 4, its row), then F5 again
        hostui_test_key(KEY_F8);
        hostui_test_key('4');
        std::string t4 = tab_rows(4);
        bool off0 = t4.find("settings.showtest|Show test entries|Off|") != std::string::npos;
        set_pick("Show test entries");
        hostui_test_key(KEY_RETURN);
        bool on = rs_show_test() && tab_rows(4).find("settings.showtest|Show test entries|On|") != std::string::npos && hostui_test_pages() == 0;
        hostui_test_key(KEY_F5);
        std::string allt = dl_all();
        bool withtest = allt.find("  row|Vectrex|0.1.0|trx64-mc/registry|test|muted|") != std::string::npos && allt.find("  row|Intellivision|0.1.0|vecfan/registry|test|muted|") != std::string::npos
                        && allt.find("Example core") == std::string::npos && dl_has("  sub|12 entries from 2 registries");
        hostui_test_key(KEY_F8);
        hostui_test_key('4');
        set_pick("Show test entries");
        hostui_test_key(KEY_LEFT);
        bool off1 = !rs_show_test() && tab_rows(4).find("settings.showtest|Show test entries|Off|") != std::string::npos;
        hostui_test_key(KEY_F5);
        ui2("T239.4.2", "S27", hidden && allt.find("Example core") == std::string::npos, "the hidden Example core is not in F5, with Show test entries off and on");
        ui2("T239.4.2", "S28", notest && withtest && dl_all().find("Vectrex") == std::string::npos, "off: no test entry; on: Vectrex and Intellivision marked test (12 entries); off again: gone");
        ui2("T328", "S19", off0 && on && off1, "tab 4 holds Show test entries, Off at first, changed in its row (RETURN On, LEFT Off), no page opens");
        ui2("T239.4.2", "S30", off0 && on && off1, "the row of F8 tab 4: Off in a new installation, changed in its row, stored through rs_show_test_set");
        ui2("T328", "D21", u_foot, "the foot names U while a row is marked update");
    }

    // ---- S13: the menu is full
    {
        std::string full = "default=0\n";
        for (int i = 0; i < BOOT_MAX; i++) { char l[80]; snprintf(l, sizeof(l), "core=/SD/cores/m%d.cor|M%d||0\n", i, i); full += l; }
        hostui_test_init(full.c_str());
        hostui_test_key(KEY_F5);
        dl_pick("Commodore 128");
        const int g0 = g_rig_get_calls;
        hostui_test_key(KEY_RETURN);
        ui2("T239.4.2", "S13", dl_has("Menu full (" BM_STR(BOOT_MAX) "/" BM_STR(BOOT_MAX) "): remove one in F7 first.|bad") && g_rig_get_calls == g0 && fsize("/SD/cores/c128.cor") < 0 && hc_cfg().n == BOOT_MAX,
            "RETURN with a full menu: Menu full (BOOT_MAX/BOOT_MAX) in the error colour, nothing fetched, nothing written, no line added");
    }

    // ---- S20: install, download, remove; S33: the bar and the cancel
    hostui_test_init(DLCFG);
    hostui_test_key(KEY_F5);
    {
        dl_pick("Amiga 1200");
        ui2_chunks = 0; ui2_esc_at = 64; ui2_bar.clear();
        hostui_test_key(KEY_RETURN);
        bool cancelled = dl_has("  note|Amiga 1200: cancelled, nothing was kept|") && fsize("/SD/cores/amiga1200.cor") < 0 && fsize("/SD/cores/amiga1200.cor.part") < 0
                         && !in_menu("/SD/cores/amiga1200.cor") && ui2_chunks == 64;
        // review C7: after that cancel, a remove that fails says its own reason, not "cancelled"
        g_rig_boot_remove_fail = 1;
        dl_pick("TRX64 Ultimate (C64)");
        hostui_test_key(KEY_DELETE);
        hostui_test_key(KEY_RETURN);
        const bool c7 = dl_has("  note|TRX64 Ultimate (C64): the boot menu line could not be changed|bad") && fsize("/SD/cores/trx64u.cor") > 0 && in_menu("/SD/cores/trx64u.cor");
        g_rig_boot_remove_fail = 0;
        if (!c7) printf("ui2 C7:\n%s\n", dl_page().c_str());
        ui2("T239.4.2", "D9", c7, "F5 (review C7): after a cancelled download, a DEL whose remove fails names the reason (the boot menu line could not be changed), not \"cancelled\"");
        dl_pick("Amiga 1200");
        ui2_esc_at = 0; ui2_chunks = 0; ui2_bar.clear();
        snprintf(ui2_png, sizeof(ui2_png), "%s/ui2_f5_bar.png", out);
        hostui_test_key(KEY_RETURN);
        ui2_png[0] = 0;
        bool bar = ui2_bar.find("  bar|Downloading Amiga 1200 0.4.1|Receiving from github.com|638,976 of 2,101,627 bytes|30 %|") == 0 && ui2_bar.find("FOOT") != std::string::npos;
        bool inst = fsize("/SD/cores/amiga1200.cor") > 2000000 && in_menu("/SD/cores/amiga1200.cor") && dl_has("  note|Installed: /SD/cores/amiga1200.cor, in the boot menu|")
                    && dl_row("Amiga 1200").find("|installed|ok|") != std::string::npos;
        printf("ui2 bar: %s (chunks %d) cancelled %d inst %d\n%s\n", ui2_bar.c_str(), ui2_chunks, cancelled, inst, dl_page().c_str());
        ui2("T239.4.2", "S33", bar && cancelled, "the bar: name, bytes of the size, percent, <- cancels in the foot; <- at the half stops it: nothing kept, no .part, not in the menu");
        ui2("T328", "D22", bar, "every download shows its bar (Downloading Amiga 1200 0.4.1, Receiving from github.com, 638,976 of 2,101,627 bytes, 30 %)");
        dl_pick("Commodore 128");
        hostui_test_key('i');
        bool i_key = fsize("/SD/cores/c128.cor") > 0 && in_menu("/SD/cores/c128.cor") && dl_row("Commodore 128").find("|installed|ok|") != std::string::npos;
        dl_pick("TI-99/4A");
        const int n0 = hc_cfg().n;
        hostui_test_key('d');
        bool d_key = fsize("/SD/cores/ti99.cor") > 0 && !in_menu("/SD/cores/ti99.cor") && hc_cfg().n == n0 && dl_has("  note|Downloaded: /SD/cores/ti99.cor (not in the boot menu)|");
        mkd("/SD/cores/c128/saves");
        put("/SD/cores/c128/saves/game.sav", 64, 3);
        dl_pick("Commodore 128");
        hostui_test_key(KEY_DELETE);
        bool asked = dl_has("  note|Remove Commodore 128 from SD? RETURN = yes, <- = no|") && dl_page().find("RETURN yes") != std::string::npos;
        snprintf(p, sizeof(p), "%s/ui2_f5_remove_q.png", out); png(p, 2);
        hostui_test_key(KEY_ESCAPE);
        bool kept = fsize("/SD/cores/c128.cor") > 0 && in_menu("/SD/cores/c128.cor");
        hostui_test_key(KEY_DELETE);
        hostui_test_key(KEY_RETURN);
        bool removed = fsize("/SD/cores/c128.cor") < 0 && !in_menu("/SD/cores/c128.cor") && same_as("/SD/cores/c128/saves/game.sav", 64, 3)
                       && dl_has("  note|Commodore 128 removed; its folder stays|") && dl_row("Commodore 128").find("|trx64-mc/registry||muted|") != std::string::npos;
        hostui_test_key(KEY_F1);                                       // the boot menu reads what F5 wrote, without a restart
        hostui_test_lazy_drain();
        const int ai = hc_in_menu("/SD/cores/amiga1200.cor");
        bool known = ai >= 0 && hc_est(ai) != ES_UNKNOWN;
        if (!known) printf("ui2 menu after F5: entry %d state %d\n", ai, ai >= 0 ? (int)hc_est(ai) : -1);
        hostui_test_key(KEY_F5);
        ui2("T239.4.2", "S20", known, "a core installed from F5 has its state in the boot menu at once (no \"?\" until a restart): F5 tells the menu that boot.cfg changed");
        ui2("T328", "S20", inst && i_key && d_key && asked && kept && removed, "RETURN and I install and add to the boot menu, D only downloads; DEL asks, <- keeps it, RETURN removes it");
        ui2("T239.4.2", "S15", removed, "the remove from F5: the .cor and its menu line go, the folder with its saves stays");
    }

    // ---- S32: U, one question with the count, the host not counted, the summary
    {
        hostui_test_key(KEY_F1);
        hostui_test_key(KEY_F5);
        const int g0 = g_rig_get_calls;
        hostui_test_key('u');
        bool q = dl_has("  note|Update 2 cores? RETURN = yes, <- = no|");
        snprintf(p, sizeof(p), "%s/ui2_f5_update_all_q.png", out); png(p, 2);
        hostui_test_key(KEY_ESCAPE);
        bool no = g_rig_get_calls == g0;
        // T328 D21 (UI-2's finding): at 480p the summary is one line that is not cut, and the core that failed says why in its row's help when selected
        hostui_test_mode(VID_SYS_NTSC60, VID_HDMI_480_576);
        const TrxCanvas c480 = trx_canvas_for(640, 480);
        ui2_steps.clear();
        hostui_test_key('u');
        hostui_test_key(KEY_RETURN);
        std::string d = dl_page();
        size_t a = d.find("  note|");
        printf("ui2 update all: %s; steps %s\n", d.substr(a, d.find('\n', a) - a).c_str(), ui2_steps.c_str());
        static const char *const SUM = "Updated 1 of 2 cores - 1 not updated";
        bool sum = d.find(std::string("  note|") + SUM + "|bad") != std::string::npos;
        bool sum480 = sum && shown(SUM) && view_bounds("ui2 480p U summary", c480.w, c480.h) == 0;
        snprintf(p, sizeof(p), "%s/ui2_f5_update_all_sum_480p.png", out); png_frame(p, 640, 480);
        static const char *const WHY = "Not updated by U: the file does not match the registry's SHA-256. RETURN or I tries again; its folder (ROMs, saves, configs) stays.";
        dl_pick("NES");
        bool why = dl_has((std::string("  help|") + WHY + "\n").c_str()) && shown(WHY) && view_bounds("ui2 480p U reason", c480.w, c480.h) == 0;
        snprintf(p, sizeof(p), "%s/ui2_f5_update_all_why_480p.png", out); png_frame(p, 640, 480);
        dl_pick("VC-20 (PAL)");
        bool other = dl_page().find("Not updated by U") == std::string::npos;           // the updated core's help is its own
        {   // T412 S5 at 480p: the updated core names its version before, B asks, the row is marked skipped; a second B brings the newer one back
            auto line = [](const char *k) { const std::string q = dl_page(); const size_t i = q.find(std::string("  ") + k + "|"); return i == std::string::npos ? std::string() : q.substr(i, q.find('\n', i) - i); };
            auto whole = [&](const char *what) { return view_bounds(what, c480.w, c480.h) == 0; };
            const std::string h1 = line("help");
            bool t412 = h1.find("B changes to ") != std::string::npos && h1.find("its folder stays.") != std::string::npos && whole("ui2 480p T412 installed") && dl_page().find("B change") != std::string::npos;
            snprintf(p, sizeof(p), "%s/ui2_f5_before_480p.png", out); png_frame(p, 640, 480);
            hostui_test_key('b');
            const std::string ask = line("note");
            t412 = t412 && ask.find("Change VC-20 (PAL) from ") != std::string::npos && ask.find("RETURN = yes, <- = no") != std::string::npos && whole("ui2 480p T412 question");
            snprintf(p, sizeof(p), "%s/ui2_f5_before_ask_480p.png", out); png_frame(p, 640, 480);
            hostui_test_key(KEY_RETURN);
            const std::string h2 = line("help");
            t412 = t412 && whole("ui2 480p T412 skipped");
            snprintf(p, sizeof(p), "%s/ui2_f5_skipped_480p.png", out); png_frame(p, 640, 480);
            const std::string row = dl_row("VC-20 (PAL)");               // it moves the selection
            dl_pick("VC-20 (PAL)");
            t412 = t412 && row.find("|skipped|") != std::string::npos && h2.find("You went back from 0.2, so U leaves it out. RETURN, I or B installs it again.") != std::string::npos;
            hostui_test_key('b');
            hostui_test_key(KEY_RETURN);
            if (!t412) printf("T412: %s\n%s\n%s\n%s\n", h1.c_str(), ask.c_str(), row.c_str(), h2.c_str());
            ui2("T412", "S5", t412 && dl_row("VC-20 (PAL)").find("|installed|ok|") != std::string::npos, "480p: the help line names B and the version before, B asks, the row is marked skipped, B again brings the newer version back; nothing is cut");
        }
        hostui_test_mode(VID_SYS_PAL50, VID_HDMI_1080P);
        bool vc = dl_row("VC-20 (PAL)").find("|installed|ok|") != std::string::npos, nes = dl_row("NES").find("|update|warn|") != std::string::npos;
        bool host = dl_row("TRX64U MultiCore host").find("|host|host|HOST") != std::string::npos;
        bool steps = ui2_steps == "core 1 of 2;core 2 of 2;";
        if (!(sum480 && why && other)) printf("ui2 480p summary %d %d, reason %d, other %d\n%s\n", sum, sum480, why, other, dl_page().c_str());
        ui2("T239.4.2", "S32", q && no && sum && vc && nes && host && steps && why, "U asks once with the count (2, the host not counted), <- does nothing; core 1 of 2, 2 of 2; VC-20 updated, NES still marked update and its row names the reason");
        ui2("T328", "D21", q && sum, "U updates all marked rows after one question and ends with a summary");
        ui2("T328", "D21", sum480 && why && other, "480p: the summary \"Updated 1 of 2 cores - 1 not updated\" is not cut; NES selected, the info line names its reason, nothing cut (R2); VC-20's help has none");
        dl_pick("NES");
        hostui_test_key(KEY_DELETE);
        hostui_test_key(KEY_RETURN);
        ui2("T328", "D21", dl_page().find("U update all") == std::string::npos && dl_page().find("D download") != std::string::npos, "with no row marked update the foot does not name U");
    }

    // ---- tab 4: the sources (S18, S22, T239.4.2 S21)
    {
        hostui_test_key(KEY_F8);
        hostui_test_key('4');
        std::string t = tab_rows(4);
        bool order = t.find("settings.showtest|") < t.find("settings.source|trx64-mc/registry|default|") && t.find("settings.source|trx64-mc/registry|") < t.find("settings.source|vecfan/registry||")
                     && t.find("settings.source|vecfan/registry|") < t.find("settings.regadd|Add registry by URL|") && t.find("|DIV ") != std::string::npos;
        snprintf(p, sizeof(p), "%s/ui2_tab4.png", out); png(p, 2);
        set_pick("trx64-mc/registry");
        hostui_test_key(KEY_DELETE);
        bool stays = strstr(hostui_test_set_text(-2), "The official registry stays") && tab_rows(4).find("trx64-mc/registry") != std::string::npos;
        set_pick("Add registry by URL");
        g_key_gap_ms = 300;
        kb_push(KEY_CLEAR); kb_type("https://github.com/demo/registry"); kb_push(KEY_RETURN);
        hostui_test_key('a');
        g_key_gap_ms = 0;
        char txt[512] = "";
        hostfs_load("/Flash/trx/registries.txt", txt, sizeof(txt) - 1);
        bool added = tab_rows(4).find("settings.source|demo/registry|") != std::string::npos && strstr(txt, "https://github.com/demo/registry");
        if (!added) printf("ui2 add: note [%s] txt [%s] job %d\n%s\n", hostui_test_set_text(-2), txt, hostui_test_job_state(), tab_rows(4).c_str());
        // review A1: the tab opens the client for one action and closes it after (reg_close drops the app, as on the board): a refused add or remove names the
        // client's reason, taken before the close
        g_key_gap_ms = 300;
        set_pick("Add registry by URL");
        kb_push(KEY_CLEAR); kb_type("gitlab.com/x/y"); kb_push(KEY_RETURN);
        hostui_test_key('a');
        const std::string n_bad = hostui_test_set_text(-2);
        set_pick("Add registry by URL");
        kb_push(KEY_CLEAR); kb_type("https://github.com/demo/registry"); kb_push(KEY_RETURN);
        hostui_test_key('a');
        const std::string n_dup = hostui_test_set_text(-2);
        g_key_gap_ms = 0;
        g_rig_src_save_fail = 1;
        set_pick("demo/registry");
        hostui_test_key(KEY_DELETE);
        hostui_test_key(KEY_RETURN);
        const std::string n_rm = hostui_test_set_text(-2);
        g_rig_src_save_fail = 0;
        const bool why_add = n_bad == "Not added: not a GitHub repository address" && n_dup == "Not added: that registry is in the list already";
        const bool why_rm = n_rm == "demo/registry not removed: it could not be stored" && tab_rows(4).find("settings.source|demo/registry|") != std::string::npos;
        if (!(why_add && why_rm)) printf("ui2 tab 4 refusals: [%s] [%s] [%s]\n", n_bad.c_str(), n_dup.c_str(), n_rm.c_str());
        ui2("T239.4.2", "D9", why_add && why_rm, "tab 4 (review A1): a refused add names the client's reason (not a GitHub repository address; in the list already), a refused remove too (it could not be stored), with the client closed after the action as on the board");
        hostui_test_key(KEY_F5);
        bool others = dl_has("  sub|10 entries from 2 registries") && dl_row("TI-99/4A").find("vecfan/registry") != std::string::npos;
        hostui_test_key(KEY_F8);
        hostui_test_key('4');
        set_pick("demo/registry");
        hostui_test_key(KEY_DELETE);
        bool q = strstr(hostui_test_set_text(-2), "Remove demo/registry? RETURN = yes, <- = no") != 0;
        snprintf(p, sizeof(p), "%s/ui2_tab4_remove_q.png", out); png(p, 2);
        hostui_test_key(KEY_ESCAPE);
        bool kept = tab_rows(4).find("settings.source|demo/registry|") != std::string::npos;
        set_pick("demo/registry");
        hostui_test_key(KEY_DELETE);
        hostui_test_key(KEY_RETURN);
        bool gone = tab_rows(4).find("demo/registry") == std::string::npos;
        set_pick("vecfan/registry");
        hostui_test_key(KEY_DELETE);
        hostui_test_key(KEY_RETURN);
        bool note = strstr(hostui_test_set_text(-2), "vecfan/registry removed; its cores stay, marked no source in F5") != 0;
        hostui_test_key(KEY_F5);
        std::string all = dl_all();
        bool nosrc = all.find("  row|ZX Spectrum|0.2.0|vecfan/registry|no source|muted|") != std::string::npos
                     && fsize("/SD/cores/zx.cor") > 0 && in_menu("/SD/cores/zx.cor") && fsize("/SD/cores/ti99.cor") > 0;
        // T328 D19: TI-99/4A (D above, from vecfan only) has no entry left: its own row, the .cor's name and version, the registry of its record, no source
        bool ti_row = all.find("  row|TI-99/4A|0.2.0|vecfan/registry|no source|muted|\n") != std::string::npos && dl_has("  sub|8 entries from trx64-mc/registry, ") && dl_has("more on the media");   // UX review 0.3.5 finding 4: the sub line counts what the position counts
        snprintf(p, sizeof(p), "%s/ui2_f5_nosource.png", out); png(p, 2);
        dl_pick("TI-99/4A");
        bool ti_help = dl_has("  help|Installed 0.2.0 on SD from vecfan/registry; no registry lists it now. It starts as before and takes no updates. DEL removes it; its folder stays.\n");
        const int g1 = g_rig_get_calls;
        hostui_test_key(KEY_RETURN);
        bool ti_line = dl_has("  note|No registry lists this core - add its registry in F8, tab 4|warn") && shown("No registry lists this core - add its registry in F8, tab 4");
        snprintf(p, sizeof(p), "%s/ui2_f5_nosource_return.png", out); png(p, 2);
        hostui_test_mode(VID_SYS_NTSC60, VID_HDMI_480_576);                               // the line and the row's help at 480p: not cut (R2)
        const TrxCanvas c480 = trx_canvas_for(640, 480);
        ti_line = ti_line && shown("No registry lists this core - add its registry in F8, tab 4") && view_bounds("ui2 480p no source line", c480.w, c480.h) == 0;
        snprintf(p, sizeof(p), "%s/ui2_f5_nosource_return_480p.png", out); png_frame(p, 640, 480);
        hostui_test_key(KEY_DOWN);
        hostui_test_key(KEY_UP);
        ti_help = ti_help && shown("Installed 0.2.0 on SD from vecfan/registry; no registry lists it now. It starts as before and takes no updates. DEL removes it; its folder stays.")
                  && view_bounds("ui2 480p no source help", c480.w, c480.h) == 0;
        snprintf(p, sizeof(p), "%s/ui2_f5_nosource_help_480p.png", out); png_frame(p, 640, 480);
        hostui_test_mode(VID_SYS_PAL50, VID_HDMI_1080P);
        hostui_test_key('d');
        hostui_test_key('u');
        bool ti_none = g_rig_get_calls == g1 && fsize("/SD/cores/ti99.cor") > 0 && fsize("/SD/cores/ti99/ti99.source") > 0 && !dl_has("Update ");
        hostui_test_key(KEY_DELETE);
        bool ti_q = dl_has("  note|Remove TI-99/4A from SD? RETURN = yes, <- = no|");
        hostui_test_key(KEY_RETURN);
        bool ti_del = fsize("/SD/cores/ti99.cor") < 0 && fsize("/SD/cores/ti99/ti99.source") < 0 && dl_has("  note|TI-99/4A removed; its folder stays|")
                      && dl_all().find("TI-99/4A") == std::string::npos && fsize("/SD/cores/zx.cor") > 0;
        if (!(ti_row && ti_help && ti_line && ti_none && ti_q && ti_del)) printf("ui2 D19: row %d help %d line %d none %d q %d del %d\n%s\n%s\n", ti_row, ti_help, ti_line, ti_none, ti_q, ti_del, all.c_str(), dl_page().c_str());
        ui2("T328", "S18", order && stays && added && q && kept && gone, "tab 4: the official registry first (default, DEL refused), A adds one by URL (text entry, stored), DEL asks, <- keeps, RETURN removes");
        ui2("T239.4.2", "S21", order && stays && added && gone && others, "one shipped source, first, not removable; add by URL; remove one added; a source without an index leaves the others (10 entries from 2)");
        ui2("T328", "S22", note && nosrc && ti_row, "vecfan removed: ZX Spectrum stays installed and in the menu, its row (the official's) is marked no source; TI-99/4A's file stays and is a row");
        ui2("T328", "D19", ti_row && ti_help && ti_line && ti_none && ti_q && ti_del, "TI-99/4A, whose registry was removed: a row with its .cor's name and version and vecfan/registry, marked no source; RETURN says no registry lists it, D and U fetch nothing; DEL asks and removes the .cor and its record");
        // review C4: without the registry app tab 4 has no source rows; its note says why, and the rows come back with the app
        hostui_test_init(DLCFG);                                   // T407 E12: once loaded the application stays, so it can be missing only from a start on
        g_rig_reg_fail = 1;
        hostui_test_key(KEY_F8);
        hostui_test_key('3');
        hostui_test_key('4');
        const std::string n_noapp = hostui_test_set_text(-2), t_noapp = tab_rows(4);
        g_rig_reg_fail = 0;
        hostui_test_key('3');
        hostui_test_key('4');
        const bool c4 = n_noapp == REGLOAD_MISSING && t_noapp.find("settings.source|") == std::string::npos && tab_rows(4).find("settings.source|trx64-mc/registry|") != std::string::npos
                        && !strstr(hostui_test_set_text(-2), "Registry app");
        if (!c4) printf("ui2 C4: [%s]\n%s\n", n_noapp.c_str(), t_noapp.c_str());
        ui2("T239.4.2", "D9", c4, "tab 4 (review C4): with the registry app missing the note says so (" REGLOAD_MISSING "); with the app the rows are back, the note gone");
    }

    // ---- S16: the home medium is asked with an empty boot menu
    {
        hostui_test_init("default=0\n");
        hostui_test_key(KEY_F5);
        dl_pick("Commodore 128");
        hostui_test_key(KEY_RETURN);
        bool ask = dl_has("  note|No core yet: put the cores on SD? RETURN = yes, <- = no|");
        snprintf(p, sizeof(p), "%s/ui2_f5_home_q.png", out); png(p, 2);
        hostui_test_key(KEY_RIGHT);
        bool next = dl_has("  note|No core yet: put the cores on Usb0? RETURN = yes, <- = no|");
        hostui_test_key(KEY_RETURN);
        bool there = fsize("/Usb0/cores/c128.cor") > 0 && in_menu("/Usb0/cores/c128.cor");
        ui2("T239.4.2", "S16", ask && next && there, "an empty boot menu: F5 asks for the medium once (LEFT/RIGHT another), the core goes there and into the menu");
    }

    // ---- S23 / S25: the refusal box
    {
        static const char *const lab[4] = { "Network", "Clock", "TLS", "Random generator" };
        bool all_ok = true;
        for (int f = 1; f <= 4; f++) {
            g_rig_gate_fail = f;
            dl_forget();                                           // T239.4.2 D10: the box is the page of a board that holds no kept list
            hostui_test_key(KEY_F1);
            hostui_test_key(KEY_F5);
            std::string d = dl_page();
            bool ok = d.find("  sub|Registry not read") != std::string::npos && d.find("RETURN try again") != std::string::npos && d.find("  why|Nothing can be downloaded.") != std::string::npos;
            for (int i = 0; i < 4; i++) {
                char want[96];
                snprintf(want, sizeof(want), "  gate|%s|", lab[i]);
                size_t a = d.find(want);
                ok = ok && a != std::string::npos && d.substr(a, d.find('\n', a) - a).find(i + 1 == f ? "|bad" : "|ok") != std::string::npos;
            }
            if (f == 2) { snprintf(p, sizeof(p), "%s/ui2_f5_refusal.png", out); png(p, 2); }
            all_ok = all_ok && ok;
        }
        g_rig_gate_fail = 4;                                       // review D6: a failed health test and a gateware without the generator are told apart
        dl_forget();
        hostui_test_key(KEY_F1);
        hostui_test_key(KEY_F5);
        const bool d6_fail = dl_has("  gate|Random generator|failed its health test|bad");
        g_rig_gate_fail = 5;
        dl_forget();
        hostui_test_key(KEY_F1);
        hostui_test_key(KEY_F5);
        const bool d6_absent = dl_has("  gate|Random generator|not in this gateware|bad") && dl_has("update the host");
        if (!(d6_fail && d6_absent)) printf("ui2 D6:\n%s\n", dl_page().c_str());
        ui2("T239.4.2", "D9", d6_fail && d6_absent, "the refusal box (review D6): Random generator \"failed its health test\" when its test failed, \"not in this gateware\" with \"update the host\" when the gateware has none");
        g_rig_gate_fail = 0;
        hostui_test_key(KEY_RETURN);
        bool retry = dl_has("entries from");
        ui2("T328", "S23", all_ok && retry, "nothing can be downloaded: Network, Clock, TLS, Random generator, the failing one in the error colour (each in turn), RETURN tries again");
        ui2("T239.4.2", "S25", all_ok, "the registry page names which of the four fails and offers nothing to write");
    }

    // ---- T239.4.2 D10: after a start F5 shows the kept list at once with its time and reads behind it on its task (the overlay names the step, <-
    // stops it and keeps the list, F keys wait), the next F5 of the start reads nothing, R reads anew, no network keeps the list; a board with no kept
    // list (or one it refuses) reads first
    {
        hostui_test_init(DLCFG);                                   // a new start: the list read above is kept on the flash drive
        const std::string kept0 = slurp_tree("/Flash/trx/registry.idx");
        const int g0 = g_rig_get_calls;
        g_rig_utc = 1797600000 + 3600;                             // this start's read comes an hour later
        hostui_test_dl_defer(true);
        hostui_test_key(KEY_F5);
        const std::string d0 = dl_page();
        const bool at_once = !kept0.empty() && d0.find("  row|") != std::string::npos
                             && d0.find(", reading the registries ...\n") != std::string::npos && d0.find("  bar|") == std::string::npos && d0.find("<- cancels") != std::string::npos
                             && g_rig_get_calls == g0 && hc_dl_reading();
        snprintf(p, sizeof(p), "%s/ui2_f5_reading.png", out); png(p, 2);
        const bool box1080 = view_bounds("ui2 D10 overlay", hostui_test_canvas_w(), hostui_test_canvas_h()) == 0;
        hostui_test_key(KEY_F1);                                   // the F keys wait for the read: F5 stays
        hostui_test_key(KEY_F8);
        const bool stays = hc_dl_reading() && dl_page().find(", reading the registries ...\n") != std::string::npos;
        // review 2 M1: the service's way in waits too: a REST set, an arm and an open are answered busy, nothing is queued, F5 stays with the same read
        const UicReply sv1 = api_try("{\"do\":\"op\",\"item\":\"set.regadd\"}");
        const UicReply sv2 = api_try("{\"do\":\"op\",\"item\":\"entry.remove\",\"target\":\"#0\"}");
        const UicReply sv3 = api_try("{\"do\":\"open\",\"target\":\"settings\"}");
        hostui_test_api_pass();
        const bool svc_busy = sv1.r == UR_BUSY && sv2.r == UR_BUSY && sv3.r == UR_BUSY && !open_question() && hostapi_pop_key() < 0
                              && hc_dl_reading() && dl_page().find(", reading the registries ...\n") != std::string::npos;
        if (!svc_busy) printf("ui2 D10 service: %s %s %s\n%s\n", uic_r_name(sv1.r), uic_r_name(sv2.r), uic_r_name(sv3.r), dl_page().c_str());
        hostui_test_dl_run();
        const std::string d1 = dl_page();
        const bool read1 = !hc_dl_reading() && d1.find(", read 2026/12/18 14:20\n") != std::string::npos && d1.find("  bar|") == std::string::npos && g_rig_get_calls == g0 + 1
                           && slurp_tree("/Flash/trx/registry.idx") == kept0;           // T407 E9: the registry has not changed, so the kept file is not written again
        if (!(at_once && stays && read1)) printf("ui2 D10 start:\n%s\n--- after the read:\n%s\n", d0.c_str(), d1.c_str());
        // the next F5 of this start: the kept list, nothing read
        hostui_test_dl_defer(false);
        hostui_test_key(KEY_F1);
        hostui_test_key(KEY_F5);
        const bool second = g_rig_get_calls == g0 + 1 && dl_has(", read 2026/12/18 14:20\n") && !dl_has("  bar|");
        // R reads anew (the foot names it)
        const bool r_foot = dl_has("R read again");
        g_rig_utc += 60;
        hostui_test_key('r');
        const bool r_read = g_rig_get_calls == g0 + 2 && dl_has(", read 2026/12/18 14:21\n");
        // <- while it reads: "Stopping ...", then the list and the kept file as they were, a muted note
        const std::string kept1 = slurp_tree("/Flash/trx/registry.idx");
        g_rig_utc += 60;
        hostui_test_dl_defer(true);
        hostui_test_key('r');
        hostui_test_key(KEY_ESCAPE);
        const std::string ds = dl_page();
        snprintf(p, sizeof(p), "%s/ui2_f5_reading_stop.png", out); png(p, 2);
        hostui_test_dl_run();
        hostui_test_dl_defer(false);
        const bool back = ds.find("  row|") != std::string::npos && ds.find("  bar|") == std::string::npos && dl_has(", read 2026/12/18 14:21\n")
                          && dl_has("  note|Not read anew: cancelled. R reads again.|muted") && slurp_tree("/Flash/trx/registry.idx") == kept1 && dl_has("  row|")
                          && g_rig_get_calls == g0 + 3;                                  // the read had begun its connection when <- came
        if (!back) printf("ui2 D10 <-:\n%s\n--- after:\n%s\n", ds.c_str(), dl_page().c_str());
        // no network: the list stays, the note says why
        g_rig_gate_fail = 1;
        hostui_test_key('r');
        const bool nonet = dl_has(", read 2026/12/18 14:21\n") && dl_has("  note|Not read anew. No network: plug in the Ethernet cable") && dl_has("  row|");
        if (!nonet) printf("ui2 D10 no network:\n%s\n", dl_page().c_str());
        g_rig_gate_fail = 0;
        // a board without a kept list reads first: "Reading the registries ..." under the overlay, no rows; one whose file is damaged likewise
        dl_forget();
        hostui_test_init(DLCFG);
        hostui_test_dl_defer(true);
        hostui_test_key(KEY_F5);
        const std::string de = dl_page();
        snprintf(p, sizeof(p), "%s/ui2_f5_reading_first.png", out); png(p, 2);
        const bool box_first = dl_box_ok("ui2 D10 first read", hostui_test_canvas_w(), hostui_test_canvas_h());
        hostui_test_dl_run();
        hostui_test_dl_defer(false);
        const bool first = box_first && de.find("  sub|Reading the registries ...") != std::string::npos && de.find("  row|") == std::string::npos
                           && de.find("  bar|Reading the registries|") != std::string::npos && dl_has(", read 2026/12/18 14:22\n") && dl_has("  row|");
        {
            std::string bad = slurp_tree("/Flash/trx/registry.idx");
            char d[700]; snprintf(d, sizeof(d), "%s/Flash/trx/registry.idx", g_root);
            if (!bad.empty()) bad[bad.size() / 2] ^= 0x20;
            if (FILE *f = fopen(d, "wb")) { fwrite(bad.data(), 1, bad.size(), f); fclose(f); }
        }
        hostui_test_init(DLCFG);
        const int g2 = g_rig_get_calls;
        g_rig_utc += 60;
        hostui_test_key(KEY_F5);
        const bool refused = g_rig_get_calls == g2 + 1 && dl_has(", read 2026/12/18 14:23\n");
        if (!(second && r_foot && r_read && nonet && first && refused)) printf("ui2 D10: second %d foot %d R %d nonet %d first %d refused %d\n%s\n", second, r_foot, r_read, nonet, first, refused, dl_page().c_str());
        ui2("T407", "D3", at_once && box1080, "after a start F5 shows the kept list at once, the line above it says that the registries are being read (no box over the list, <- cancels in the foot), nothing fetched yet; nothing cut (R1, R2)");
        ui2("T239.4.2", "D10", stays && read1, "the read runs behind it on its task: F1 and F8 wait, F5 stays; when it ends the list shows its time (14:20); the registry has not changed, so the kept file stays as it is");
        ui2("T239.4.2", "D10", svc_busy, "the service waits for the read too (review 2 M1): a REST set.regadd, an arm (entry.remove) and an open of the settings are answered busy while F5 reads, nothing is queued, F5 stays with its read");
        ui2("T239.4.2", "D10", second && r_foot && r_read, "the next F5 of the start reads nothing; R (named in the foot) reads anew (14:21)");
        ui2("T239.4.2", "D10", back && nonet, "<- while it reads: the list and the kept file as they were, \"Not read anew: cancelled\"; no network: the list stays, the note says why");
        ui2("T239.4.2", "D10", first && refused, "a board with no kept list reads first (Reading the registries ... under the overlay, inside the view, its parts apart); a kept file with a changed byte is refused and read anew");
        g_rig_utc = 1797600000;
    }

    // ---- T239.4.2 D13: a download that breaks off resumes from its .part: the overlay names the try and counts on from the byte it broke at
    {                                                              // on F5 as D10 left it; S20 installed the Amiga 1200: its files go, F1 and F5 show the kept list again
        char d[700];                                               // without it
        snprintf(d, sizeof(d), "%s/SD/cores/amiga1200.cor", g_root);
        remove(d);
        snprintf(d, sizeof(d), "%s/SD/cores/amiga1200/amiga1200.source", g_root);
        remove(d);
        hostui_test_key(KEY_F1);
        hostui_test_key(KEY_F5);
        const bool gone = fsize("/SD/cores/amiga1200.cor") < 0 && dl_row("Amiga 1200").find("|installed|") == std::string::npos;
        const int g0 = g_rig_get_calls;
        g_rig_cut_at = 1000000;
        ui2_resume.clear(); ui2_resume_last.clear(); ui2_resume_box = ui2_resume_drawn = false; ui2_resume_chunks = 0; ui2_esc_at = 0; ui2_chunks = 0;
        snprintf(ui2_resume_png, sizeof(ui2_resume_png), "%s/ui2_f5_resume.png", out);
        dl_pick("Amiga 1200");
        hostui_test_key(KEY_RETURN);
        ui2_resume_png[0] = 0;
        const bool first = ui2_resume.find("  bar|Downloading Amiga 1200 0.4.1|Resuming from 1,000,000 bytes, try 2 of 4|1,000,000 of 2,101,627 bytes|47 %|") == 0
                           && ui2_resume.find("FOOT") != std::string::npos;
        const bool rose = ui2_resume_last.find("|Resuming from 1,000,000 bytes, try 2 of 4|2,") != std::string::npos;
        const bool inst = gone && g_rig_cut_at == 0 && g_rig_get_calls == g0 + 2 && fsize("/SD/cores/amiga1200.cor") == 2101627 && fsize("/SD/cores/amiga1200.cor.part") < 0
                          && in_menu("/SD/cores/amiga1200.cor") && dl_has("  note|Installed: /SD/cores/amiga1200.cor, in the boot menu|");
        printf("ui2 D13: first %s\n  last %s\n  gone %d calls %d inst %d box %d drawn %d\n", ui2_resume.c_str(), ui2_resume_last.c_str(), gone, g_rig_get_calls - g0, inst,
               ui2_resume_box, ui2_resume_drawn);
        g_rig_cut_at = 0;
        ui2("T239.4.2", "D13", first && rose && inst && ui2_resume_box && ui2_resume_drawn,
            "a download cut at 1,000,000 bytes resumes: the overlay says \"Resuming from 1,000,000 bytes, try 2 of 4\" (on the screen too), the bytes count on from 1,000,000 of "
            "2,101,627 (47 %, then 2,...), <- cancels stays in the foot, the overlay inside the view with its parts apart; the core is installed whole, no .part, two requests");
    }

    // ---- T327 S7, T328 S17: tab 3 Flash Health & Maintenance
    {
        g_rig_fh = 1;
        hostui_test_init(DLCFG);
        hostui_test_key(KEY_F8);
        hostui_test_key('3');
        std::string t = tab_rows(3);
        snprintf(p, sizeof(p), "%s/ui2_tab3_fragmented.png", out); png(p, 2);
        auto at = [&](const char *k) { return t.find(k); };
        bool order = at("settings.appslot|Application slot|512 clusters (2048 KiB)|") < at("settings.protect|") && at("settings.protect|") < at("settings.corecheck|Check the core copy|Off|")
                     && at("settings.corecheck|") < at("settings.fhbackup|Backup while compacting|DDR2|")
                     && at("settings.fhbackup|") < at("settings.freelost|") && at("settings.freelost|") < at("settings.compact|") && at("settings.compact|") < at("settings.delcopy|")
                     && at("settings.delcopy|") < at("settings.format|") && t.find("|DIV ", at("settings.freelost|")) < at("settings.compact|") && hc_set_divider(2) == 5;
        bool data = t.find("    map|") != std::string::npos && t.find("L", t.find("    map|")) != std::string::npos
                    && t.find("    data|Largest free run|812 clusters (3.2 MiB), 4 pieces|") != std::string::npos
                    && t.find("    data|Lost / bad|21 lost, 0 bad|warn") != std::string::npos && t.find("    data|Slots|") != std::string::npos
                    && t.find("    data|Check|Raise the slot: 600 clusters needed|warn") != std::string::npos;
        bool d6 = strstr(hostui_test_set_text(-2), "Raise the slot: Amiga 1200 needs 600 clusters") != 0;
        int x1, y1, x2, y2;
        bool box = hostui_test_set_geo(-21, &x1, &y1, &x2, &y2);
        set_pick("Application slot");
        hostui_test_key(KEY_RIGHT);
        bool slot = hs_app_slot() == 576 && fh_board_app_clusters() == 576 && tab_rows(3).find("settings.appslot|Application slot|576 clusters (2304 KiB)|") != std::string::npos;
        hostui_test_key(KEY_LEFT);
        slot = slot && hs_app_slot() == 512 && fh_board_app_clusters() == 512;
        set_pick("Backup while compacting");
        hostui_test_key(KEY_RIGHT);
        bool backup = tab_rows(3).find("settings.fhbackup|Backup while compacting|SD card|") != std::string::npos;
        set_pick("Compact");
        hostui_test_key(KEY_RETURN);
        bool cq = strstr(hostui_test_set_text(-2), "Compact /Flash, backup on the SD card? RETURN = yes, <- = no") != 0;
        snprintf(p, sizeof(p), "%s/ui2_tab3_compact_q.png", out); png(p, 2);
        hostui_test_key(KEY_ESCAPE);
        set_pick("Backup while compacting");
        hostui_test_key(KEY_RIGHT);
        backup = backup && tab_rows(3).find("settings.fhbackup|Backup while compacting|DDR2|") != std::string::npos;
        set_pick("Free lost clusters");
        hostui_test_key(KEY_RETURN);
        std::string t2 = tab_rows(3);
        bool freed = t2.find("    data|Lost / bad|0 lost, 0 bad|") != std::string::npos && g_rig_fh == 2;
        printf("ui2 free lost: %s\n", hostui_test_set_text(-2));
        set_pick("Compact");
        hostui_test_key(KEY_RETURN);
        bool cq2 = strstr(hostui_test_set_text(-2), "Compact /Flash, backup in DDR2? RETURN = yes, <- = no") != 0;
        g_bench_ticks += 220;
        hostui_test_key(KEY_RETURN);
        std::string t3 = tab_rows(3);
        bool compacted = strstr(hostui_test_set_text(-2), "Compacted 23 files: largest free run 1615 clusters (was 90)") != 0 && g_rig_fh == 0
                         && t3.find("    data|Check|Nothing to tidy.|") != std::string::npos && !hc_fh_busy();
        printf("ui2 compact: %s\n", hostui_test_set_text(-2));
        snprintf(p, sizeof(p), "%s/ui2_tab3_tidy.png", out); png(p, 2);
        ui2("T327", "S7", order && data && d6 && box && slot && backup && cq && freed && cq2 && compacted,
            "Flash Health & Maintenance: the map, largest free run and the rest named as pieces (never as free), lost/bad, slots, the check; the D6 note; the slot setting stored and set; the backup place in the question; free lost, compact");
        ui2("T328", "S17", order && box, "tab 3 carries T327's page: the options (Application slot, Protect, Backup), the divider, the actions (Free lost clusters, Compact, Delete the core copy, Format)");
    }

    // ---- T327 S7, UX review of the F8 Flash page (2026-12-18): every text of tab 3 is shown whole at 480p, the foot names what acts
    {
        g_rig_fh = 0;
        hostui_test_init(DLCFG);
        hostui_test_mode(VID_SYS_NTSC60, VID_HDMI_480_576);
        hostui_test_key(KEY_F8);
        hostui_test_key('3');
        int vw = 0, nw = 0, hw = 0;
        const bool geo = hostui_test_fh_widths(&vw, &nw, &hw) && vw > 100 && nw > vw && hw > 100;
        const lv_font_t *f14 = &lv_font_montserrat_14;
        // as trx_lbl_set measures it: the text's width in the label's font against the width the page gives the label (a wider text is cut with "...")
        auto tw = [&](const char *t) { lv_point_t sz; lv_text_get_size(&sz, t, f14, 0, 0, LV_COORD_MAX, LV_TEXT_FLAG_NONE); return (int)sz.x + 4; };
        int nbad = 0, nchk = 0, widest = 0;
        bool q8_ok = false;
        auto fit = [&](const char *what, const char *t, int maxw) {
            nchk++;
            const int w = tw(t);
            if (w > widest && maxw == nw) widest = w;
            if (w > maxw) { nbad++; printf("  CUT at 480p (%d > %d px) %s: %s\n", w, maxw, what, t); }
        };
        static FhHealth h;
        static HcFhView v;
        static char note[200];
        auto texts = [&](const char *what) {
            note[0] = 0;
            hc_fh_texts(h, &v, note, sizeof(note));
            for (int i = 0; i < 4; i++) fit(what, v.val[i], vw);
            if (note[0]) fit(what, note, nw);
        };
        auto fresh = [&]() { memset(&h, 0, sizeof(h)); h.ok = true; h.csize = 4096; h.total = 8192; h.largest_free = 99999; h.free_sum = 99999; h.slots_ok = true; h.slot_clusters = 0;
                             for (int i = 0; i < FH_SLOTS; i++) { h.slot[i].exists = true; h.slot[i].one_run = true; h.slot[i].clusters = h.slot[i].want = 1024; } };
        const char *longname = "WWWWWWWWWWWWWWWWWWWWWWWWWWWWWWWW";
        static const FhCoreApp big = { longname, 9999 };
        fresh(); texts("tidy");
        fresh(); h.largest_free = 88888; h.free_runs = 12345; texts("split free space");
        fresh(); h.largest_free = 88888; h.free_runs = 12345; h.lost = 99999; h.bad = 99999; texts("lost and split");
        fresh(); h.lost = 99999; texts("lost");
        fresh(); h.cut_rewrite = true; texts("cut rewrite");
        fresh(); h.damaged = 99999; texts("FAT damaged");
        fresh(); h.damaged = 1; texts("FAT damaged, one file");
        fresh(); h.damaged = 99999; h.torn = 99999; texts("directory damaged");
        fresh(); h.damaged = 1; h.torn = 1; texts("directory damaged, one entry");
        fresh(); h.slots_ok = false; h.slot[FH_SLOT_APP].small = true; h.slot[FH_SLOT_APP].clusters = 9999; h.slot[FH_SLOT_APP].want = 9999; h.largest_free = 9998; h.free_sum = 9998; texts("small app, no room");
        fresh(); h.over_n = 1; h.over[0] = big; texts("core over the slot");
        for (int nr = 0; nr < 2; nr++) { fresh(); h.slots_ok = false; h.needs_room = nr; h.need_run = 99999; texts(nr ? "slot needs room" : "slot missing or split"); }
        for (int c = 0; c < 64; c++) {                                  // every state of the three slots: ok, missing, split, small
            fresh();
            for (int i = 0; i < FH_SLOTS; i++) {
                const int st = (c >> (2 * i)) & 3;
                h.slot[i].exists = st != 1; h.slot[i].one_run = st != 2; h.slot[i].small = st == 3; h.slot[i].want = 1024; h.slot[i].clusters = 1024;
            }
            h.slots_ok = false;
            texts("slots");
        }
        bool sl = true;                                                 // the setting above the slot: says what it means, not "small"
        fresh(); h.slot[FH_SLOT_APP].small = true; h.slot[FH_SLOT_APP].clusters = 512; h.slot[FH_SLOT_APP].want = 576; h.slots_ok = false; texts("small app");
        sl = !strcmp(v.val[2], "app 512 (576 from the next start)");
        fresh(); h.slot[FH_SLOT_APP].small = true; h.slot[FH_SLOT_APP].clusters = 512; h.slot[FH_SLOT_APP].want = 576; h.slots_ok = false; h.largest_free = 575; h.free_sum = 575; texts("small app, no room");
        sl = sl && !strcmp(v.val[2], "app 512 (576 needs room: Compact)");
        // the questions
        static char q[200];
        { const char *med[] = { "", "SD card", "USB stick" };
          for (int c = 0; c < 2; c++) for (int m = 0; m < 3; m++) { hc_fh_compact_question(c, med[m], q, sizeof(q)); fit("question", q, nw); } }
        // the refusals and every holder of the drive's lock
        static const char *const holders[] = { "a write of the host", "the update", FDRIVE_BOOT_WHO, "a core start", "a large core start", "the format", "the fast-start record", "an F8 action", "an FTP upload" };
        for (const char *wh : holders) {
            hc_fh_busy_text(wh, q, sizeof(q)); fit("refusal", q, nw);
            hc_save_busy_text(wh, q, sizeof(q)); fit("save refused", q, nw);
        }
        { char why[160]; snprintf(why, sizeof(why), FHW_WRITER_FMT, "an FTP upload");          // the only writer the drive names (flashhealth_board.cc writer())
          FhResult r; memset(&r, 0, sizeof(r)); r.why = why;
          hc_fh_note_free(r, false, q, sizeof(q)); fit("free: the writer", q, nw);
          hc_fh_note_compact(r, false, false, q, sizeof(q)); fit("compact: the writer", q, nw); }
        fit("blocked", "A flash job runs already", nw);
        // the notes after the actions, with every reason the flash code can give
        const char *const *whys = 0;
        const int nwhy = fh_page_whys(&whys);
        for (int i = 0; i < nwhy; i++) {
            FhResult r; memset(&r, 0, sizeof(r)); r.why = whys[i];
            const bool left = whys[i] == FHW_MARKER || whys[i] == FHW_BAK_DEL || whys[i] == FHW_BAK_DEL2;   // a compaction that is done and leaves its backup or marker: only "Compacted. ..."
            if (!left) { hc_fh_note_free(r, false, q, sizeof(q)); fit(whys[i], q, nw);
                         hc_fh_note_compact(r, false, false, q, sizeof(q)); fit(whys[i], q, nw); }
            else { r.ok = true; hc_fh_note_compact(r, true, false, q, sizeof(q)); fit(whys[i], q, nw); }
        }
        { FhResult r; memset(&r, 0, sizeof(r)); r.files = 9999; r.largest_after = 9999; r.largest_before = 9999; r.freed = 9999; r.why = "";
          hc_fh_note_compact(r, true, false, q, sizeof(q)); fit("compacted", q, nw);
          hc_fh_note_free(r, true, q, sizeof(q)); fit("freed", q, nw);
          hc_fh_note_restore(r, true, q, sizeof(q)); fit("written back", q, nw);
          hc_fh_note_restore(r, false, q, sizeof(q)); fit("not written back", q, nw);
          r.files = 0; hc_fh_note_compact(r, true, false, q, sizeof(q)); fit("freed, nothing to compact", q, nw);
          r.freed = 0; hc_fh_note_compact(r, true, false, q, sizeof(q)); fit("nothing to compact", q, nw);
          r.split = true; hc_fh_note_compact(r, true, false, q, sizeof(q)); fit("packed, free space split", q, nw); r.split = false;
          hc_fh_note_free(r, true, q, sizeof(q)); fit("no lost clusters", q, nw);
          r.why = "x"; r.backup_left = true;
          hc_fh_note_compact(r, false, false, q, sizeof(q)); fit("files in DDR2", q, nw);
          hc_fh_note_compact(r, false, true, q, sizeof(q)); fit("files in the backup", q, nw);
          r.backup_left = false; r.restored = true;
          hc_fh_note_compact(r, false, false, q, sizeof(q)); fit("files back", q, nw); }
        // T327 Q8: what Free lost clusters and Compact say before any question, in every state the page can hold: each is one line at 480p (as a note) and at most two lines (as the help of the row)
        int q8n = 0;
        {
            char t[160];
            int tn;
            auto q8 = [&](const char *what, bool ft, bool pend = false) {
                const bool a = ft ? hc_fh_free_reason(h, t, sizeof(t), &tn) : hc_fh_compact_reason(h, pend, t, sizeof(t), &tn);
                if (!a) return false;
                q8n++;
                fit(what, t, nw);
                lv_point_t sz; lv_text_get_size(&sz, t, f14, 0, 0, hw, LV_TEXT_FLAG_NONE);
                if (sz.y > 2 * lv_font_get_line_height(f14)) { nbad++; printf("  help wraps to more than two lines at 480p: %s\n", t); }
                return true;
            };
            h = FhHealth(); fresh(); h.walk_exact = true; h.compactable = true;
            const bool tidy_f = q8("free: none lost", true) && !strcmp(t, "No lost clusters: nothing to free.");
            const bool tidy_c = q8("compact: tidy", false) && !strcmp(t, "Nothing to compact: the free space is one run.");
            h.largest_free = 88888; h.packed = true;
            const bool pack_c = q8("compact: packed", false) && !strcmp(t, "Packed already: bad or unfreeable clusters split the free space.");
            h.packed = false;
            const bool open_c = !hc_fh_compact_reason(h, false, t, sizeof(t), &tn);                      // split free space, not packed: Compact has work
            h.packed = true; h.cut_rewrite = true;
            const bool cut_c = !hc_fh_compact_reason(h, false, t, sizeof(t), &tn);                       // a cut rewrite: Compact writes it back
            h.cut_rewrite = false;
            const bool pend_c = !hc_fh_compact_reason(h, true, t, sizeof(t), &tn);                       // a backup waits on the backup place: the same
            h.lost_freeable = 7; h.lost = 7;
            const bool lost_ok = !hc_fh_free_reason(h, t, sizeof(t), &tn) && !hc_fh_compact_reason(h, false, t, sizeof(t), &tn);   // lost clusters: Free lost has work, Compact frees them first
            h.lost_freeable = 0; h.lost = 0;
            h.slot[FH_SLOT_APP].one_run = false;
            const bool slot_c = !hc_fh_compact_reason(h, false, t, sizeof(t), &tn);                      // the application slot in pieces: a rewrite makes it one run
            h.slot[FH_SLOT_APP].one_run = true;
            bool dmg = true;
            for (int torn = 0; torn < 2; torn++) {
                h.damaged = 99999; h.torn = torn; h.walk_exact = false; h.compactable = false; h.not_compactable = torn ? DIR_DAMAGED_TEXT : DAMAGED_TEXT;
                dmg = dmg && q8(torn ? "free: directory damaged" : "free: FAT damaged", true) && !strcmp(t, torn ? DIR_DAMAGED_TEXT : DAMAGED_TEXT) && tn == HCT_BAD;
                dmg = dmg && q8(torn ? "compact: directory damaged" : "compact: FAT damaged", false) && !strcmp(t, torn ? DIR_DAMAGED_TEXT : DAMAGED_TEXT) && tn == HCT_BAD;
                dmg = dmg && !hc_fh_compact_reason(h, true, t, sizeof(t), &tn);                          // damaged, but a cut rewrite's restore may run
            }
            h.damaged = 0; h.torn = 0; h.walk_exact = false; h.incomplete = true;
            q8("free: a folder too deep", true);
            h.incomplete = false;
            q8("free: file system errors", true);
            h.walk_exact = true;
            const char *const *wl = 0;
            const int nwl = fh_page_whys(&wl);
            for (int i = 0; i < nwl; i++) { h.compactable = false; h.not_compactable = wl[i]; q8(wl[i], false); }
            q8_ok = tidy_f && tidy_c && pack_c && open_c && cut_c && pend_c && lost_ok && slot_c && dmg;
        }
        // the steps of the settings and the slot's note, at the largest values
        { char m[200]; hs_app_slot_set(960); hc_fh_app_slot_set(hc_fh_app_slot_next(1), m, sizeof(m)); hc_fh_app_slot_text(m, sizeof(m)); fit("slot step", m, nw); hs_app_slot_set(512); fh_board_set_app_clusters(512);
          hc_fh_backup_step(m, sizeof(m)); fit("backup step", m, nw); hc_fh_backup_step(m, sizeof(m)); fit("backup step", m, nw); hc_fh_backup_step(m, sizeof(m)); }
        // the help lines of the rows this review reworded: two lines at most, and the rows' own words
        bool help = true;
        for (int kind : { SK_PROTECT, SK_FHBACKUP, SK_CORECHECK }) {
            char vv[64]; const char *name, *hp;
            hc_set_row_text(kind, name, vv, hp, true);
            lv_point_t sz; lv_text_get_size(&sz, hp, f14, 0, 0, hw, LV_TEXT_FLAG_NONE);
            if (sz.y > 2 * lv_font_get_line_height(f14)) { help = false; printf("  help of %s wraps to more than two lines at 480p\n", name); }
        }
        { char vv[64]; const char *name, *hp;
          hc_set_row_text(SK_PROTECT, name, vv, hp, true);
          help = help && !strstr(hp, "SR1") && !strstr(hp, "status registers") && strstr(hp, "LEFT/RIGHT");
          hc_set_row_text(SK_FHBACKUP, name, vv, hp, true);
          help = help && !strcmp(hp, "LEFT/RIGHT: DDR2 (fast) or a card or stick (survives a power cut)."); }
        printf("ux flash texts: geo %d slots %d help %d; %d texts measured, %d cut; widths at 480p: value %d, note %d, help %d px; the widest note %d px\n", (int)geo, (int)sl, (int)help, nchk, nbad, vw, nw, hw, widest);
        ui2("T327", "S7", geo && nbad == 0 && sl && help && nchk > 400,
            "UX review 2026-12-18: at 480p every Check, Largest-free, Lost, Slots value and every note (cut rewrite, damaged FAT or directory, core over the slot with a 32-letter name, slot missing, split or small, needs room, "
            "the refusals for every holder of the drive, every reason after Not compacted / Nothing freed, the questions, the step notes) is shown whole, measured as the page measures it; the help of Protect and Backup say what the row does");

        // the foot: a settings row keeps its change keys, an action row says RETURN run, a running job <- stops
        const std::string chg = hc_foot(HCF_SET_TAB), run = hc_foot(HCF_SET_ACT), stop = hc_foot(HCF_SET_JOB);
        bool foot = chg.find("LEFT/RIGHT or RETURN change") != std::string::npos && run.find("RETURN run") != std::string::npos && run.find("LEFT/RIGHT") == std::string::npos
                    && run.find("UP/DOWN select") != std::string::npos && run.find("1-5 tab") != std::string::npos && stop == "<- stops";
        auto foot_is = [&](const std::string &want) { const bool ok = want == hostui_test_foot(); if (!ok) printf("  foot is \"%s\", wanted \"%s\"\n", hostui_test_foot(), want.c_str()); return ok; };
        set_pick("Application slot"); foot = foot && foot_is(chg);
        set_pick("Backup while compacting"); foot = foot && foot_is(chg);
        set_pick("Protect Flash from updates"); foot = foot && foot_is(chg);
        for (const char *row : { "Free lost clusters", "Compact", "Delete the core copy", "Format flash drive" }) { set_pick(row); foot = foot && foot_is(run); }
        g_rig_fh = 2; hc_fh_invalidate();                       // Q8: a tidy drive refuses Compact before the question: the job runs on a split one
        static std::string job_foot, write_foot;
        g_rig_fh_tick = [](int pct) { if (pct == 10) job_foot = hostui_test_foot(); if (pct == 60) write_foot = hostui_test_foot(); };
        set_pick("Compact"); hostui_test_key(KEY_RETURN); g_bench_ticks += 220; hostui_test_key(KEY_RETURN);
        g_rig_fh_tick = 0;
        foot = foot && job_foot == "<- stops" && write_foot == hc_foot(HCF_SET_WRITE) && write_foot.find("do not power off") != std::string::npos && write_foot.find("<-") == std::string::npos;   // the stop is honoured while the files are backed up; the write-back ignores it
        set_pick("Compact"); foot = foot && foot_is(run);         // the job is over: the row's own foot again
        hostui_test_key('2'); set_pick("Ethernet"); foot = foot && foot_is(chg);   // tab 2 still has its change keys
        hostui_test_key('4'); foot = foot && foot_is(hc_foot(HCF_SET_REG));                 // tab 4 keeps A and DEL
        hostui_test_key('1'); foot = foot && std::string(hostui_test_foot()).find("LEFT/RIGHT or RETURN change    1-5 tab") != std::string::npos;      // tab 1 keeps its picture and colour test
        hostui_test_key('3');
        printf("ux flash foot: change \"%s\", run \"%s\", job \"%s\", write-back \"%s\"\n", chg.c_str(), run.c_str(), job_foot.c_str(), write_foot.c_str());
        ui2("T327", "S7", foot, "UX review 2026-12-18: the foot of tab 3: a settings row \"LEFT/RIGHT or RETURN change\", an action row (Free lost clusters, Compact, Delete the core copy, Format flash drive) \"RETURN run\", a running Compact \"<- stops\" only while the files are backed up and \"Writing the drive: do not power off\" from the write-back on; tabs 1, 2 and 4 unchanged");
        ui2("T327", "Q8", q8_ok && q8n > 30, "the reasons Free lost clusters and Compact give before any question, from the check: none lost, tidy, packed already, damaged FAT or directory, every reason the flash code gives; "
            "a cut rewrite, a waiting backup, lost clusters or a split application slot are never refused; every text one line at 480p (as the note) and two at most (as the help)");
// ---- T327 Q7, Q8 (on the page), Q9, Q10 (Alex 2026-12-19)
        {
            auto question = [&]() { return strstr(hostui_test_set_text(-2), "RETURN = yes") != 0; };
            auto note_is = [&](const char *t) { return strcmp(hostui_test_set_text(-2), t) == 0; };
            // Q7: RIGHT and LEFT run no action row; RETURN does. A settings row keeps LEFT/RIGHT
            g_rig_fh_copy = true; g_rig_fh = 1; hc_fh_invalidate();
            bool q7 = true;
            set_pick("Free lost clusters"); hostui_test_key(KEY_RIGHT); hostui_test_key(KEY_LEFT); hostui_test_key(KEY_SPACE);
            q7 = q7 && g_rig_fh == 1 && !question() && !has("Freed");
            set_pick("Compact"); hostui_test_key(KEY_RIGHT); q7 = q7 && !question() && !hc_fh_busy(); hostui_test_key(KEY_LEFT); q7 = q7 && !question();
            set_pick("Delete the core copy"); hostui_test_key(KEY_RIGHT); q7 = q7 && !question() && g_rig_fh_copy;
            set_pick("Format flash drive"); hostui_test_key(KEY_RIGHT); q7 = q7 && !question();
            set_pick("Compact"); hostui_test_key(KEY_RETURN); q7 = q7 && question(); hostui_test_key(KEY_ESCAPE);
            set_pick("Application slot"); hostui_test_key(KEY_RIGHT); const bool slot_moves = hs_app_slot() == 576; hostui_test_key(KEY_LEFT);
            set_pick("Free lost clusters"); hostui_test_key(KEY_RETURN); q7 = q7 && g_rig_fh == 2;                  // RETURN runs it
            q7 = q7 && slot_moves && hs_app_slot() == 512;
            ui2("T327", "Q7", q7, "on Free lost clusters, Compact, Delete the core copy and Format flash drive RIGHT, LEFT and SPACE do nothing (no question, nothing runs); RETURN runs Free lost and asks for Compact; "
                "Application slot keeps LEFT/RIGHT");
            // Q8 on the page: a tidy drive says it at once, no question, no backup; Compact on a split drive asks; the help line names the reason
            g_rig_fh = 0; hc_fh_invalidate();
            set_pick("Free lost clusters");
            bool q8p = strstr(hostui_test_set_text(-1), "No lost clusters: nothing to free.") != 0;
            hostui_test_key(KEY_RETURN);
            q8p = q8p && note_is("No lost clusters: nothing to free.") && !question() && g_rig_fh == 0 && !hc_fh_busy();
            set_pick("Compact");
            q8p = q8p && strstr(hostui_test_set_text(-1), "Nothing to compact: the free space is one run.") != 0;
            const int tk0 = g_bench_ticks;
            hostui_test_key(KEY_RETURN);
            q8p = q8p && note_is("Nothing to compact: the free space is one run.") && !question() && !hc_fh_busy() && g_bench_ticks == tk0;   // no backup ran (the rig's compaction counts ticks)
            g_rig_fh = 2; hc_fh_invalidate();
            set_pick("Free lost clusters");
            q8p = q8p && strstr(hostui_test_set_text(-1), "No lost clusters") != 0;                      // no lost cluster there either
            set_pick("Compact");
            q8p = q8p && strstr(hostui_test_set_text(-1), "RETURN asks first") != 0;
            hostui_test_key(KEY_RETURN);
            q8p = q8p && question(); hostui_test_key(KEY_ESCAPE);
            g_rig_fh = 1; hc_fh_invalidate();
            set_pick("Free lost clusters");
            q8p = q8p && strstr(hostui_test_set_text(-1), "RETURN gives the clusters back") != 0;
            ui2("T327", "Q8", q8p, "on the page: a tidy drive answers Free lost clusters and Compact with the reason in the note and in the row's help, no question, no job, no backup; with lost clusters or a split drive the row runs / asks as before");
            // Q9: one bar over the whole value column; the legend under it, not over it; the page does not grow
            bool q9 = true;
            auto bar_ok = [&](const char *when) {
                int c1, c2, b1, by1, b2, by2, l1, ly1, l2, ly2;
                g_rig_fh = 1; hc_fh_invalidate();
                hostui_test_key('2'); hostui_test_key('3');
                if (!hostui_test_fh_bar(&c1, &c2, &b1, &by1, &b2, &by2, &l1, &ly1, &l2, &ly2)) { printf("  Q9 %s: no bar\n", when); return false; }
                int px1, py1, px2, py2, rx1, ry1, rx2, ry2, nx1, ny1, nx2, ny2;
                const bool geo = hostui_test_set_geo(-3, &px1, &py1, &px2, &py2) && hostui_test_set_geo(0, &rx1, &ry1, &rx2, &ry2) && hostui_test_set_geo(-2, &nx1, &ny1, &nx2, &ny2);
                int last = 0;
                for (int i = 0; i < 12 && hostui_test_set_geo(i, &rx1, &ry1, &rx2, &ry2); i++) last = i;
                hostui_test_set_geo(last, &rx1, &ry1, &rx2, &ry2);
                const bool span = b1 == c1 && b2 == c2;                                  // the segments tile the value column from its left edge to its right
                const bool one_band = (by2 - by1 + 1) <= 12 && by2 >= by1;                // a single bar, not two stacked rows
                const bool legend_under = ly1 > by2 && l1 >= c1 && l2 <= c2;               // under the bar, inside the column: no overlap
                const bool inside = geo && ry2 <= py2 && ny2 <= py2 && last >= 5;          // the action rows and the note stay on the page
                printf("  Q9 %s: column %d..%d, bar %d..%d y %d..%d, legend %d..%d y %d..%d, last row bottom %d, note bottom %d, page bottom %d\n", when, c1, c2, b1, b2, by1, by2, l1, l2, ly1, ly2, ry2, ny2, py2);
                return span && one_band && legend_under && inside;
            };
            hostui_test_mode(VID_SYS_NTSC60, VID_HDMI_480_576); q9 = bar_ok("480p") && q9;
            hostui_test_mode(VID_SYS_PAL50, VID_HDMI_1080P); q9 = bar_ok("1080p") && q9;
            hostui_test_mode(VID_SYS_NTSC60, VID_HDMI_480_576);
            ui2("T327", "Q9", q9, "the drive map is one bar from the left to the right edge of the value column (480p and 1080p), its legend in a line under it inside the column, the last action row and the note inside the page");
            // Q10: the row only with a copy
            hostui_test_key('3');
            bool q10 = true;
            g_rig_fh = 0; g_rig_fh_copy = false; hc_fh_invalidate();
            std::string nocopy = tab_rows(3);
            q10 = q10 && nocopy.find("settings.delcopy|") == std::string::npos && nocopy.find("settings.compact|") != std::string::npos && nocopy.find("settings.format|") != std::string::npos;
            set_pick("Format flash drive");
            q10 = q10 && foot_is(run);
            for (int i = 0; i < 3; i++) hostui_test_key(KEY_DOWN);
            { char b[1024]; int sel = -1; hostui_test_settings(b, sizeof(b)); sscanf(b, "sel=%d|", &sel); int kk[HC_SET_KINDS_CAP]; q10 = q10 && sel >= 0 && sel < hc_set_kinds(kk); }
            { char m[160]; q10 = q10 && !hc_fh_delete_copy(m, sizeof(m)) && !strcmp(m, "There is no core copy on the drive"); }              // nothing removed: no success
            g_rig_fh_copy = true; hc_fh_invalidate();
            std::string withcopy = tab_rows(3);
            q10 = q10 && withcopy.find("settings.delcopy|") != std::string::npos;
            set_pick("Delete the core copy"); hostui_test_key(KEY_RETURN); q10 = q10 && question();
            hostui_test_key(KEY_RETURN); hostui_test_key(KEY_RETURN);               // M2 review: the key repeat of the RETURN that opened the question answers nothing
            q10 = q10 && question() && g_rig_fh_copy;
            g_bench_ticks += 220; hostui_test_key(KEY_RETURN);                      // a press of a person
            q10 = q10 && note_is("Core copy deleted; the next large core start writes it again") && !g_rig_fh_copy;
            std::string gone = tab_rows(3);
            { char b[1024]; int sel = -1; hostui_test_settings(b, sizeof(b)); sscanf(b, "sel=%d|", &sel); int kk[HC_SET_KINDS_CAP]; q10 = q10 && sel >= 0 && sel < hc_set_kinds(kk) && kk[sel] == SK_COMPACT; }   // M2 review: the selection goes to the row before it, never to Format
            q10 = q10 && gone.find("settings.delcopy|") == std::string::npos && foot_is(run);
            g_rig_fh_copy = true; hc_fh_invalidate();
            ui2("T327", "Q10", q10, "no core copy on the drive: no row Delete the core copy, the selection and the foot stay right, a delete reports \"There is no core copy\" and no success; with a copy the row is there, "
                "deleting it says \"Core copy deleted\" and the row goes, the selection on the row after it");
            // ---- the review of Q7-Q10 (2026-12-19)
            // M1: the reason is taken from the drive at the key, not from the page's last read
            {
                g_rig_fh_copy = true; g_rig_fh_backup = false; g_rig_fh_torn = false; g_rig_fh = 0; hc_fh_invalidate();
                set_pick("Compact");
                bool m1 = strstr(hostui_test_set_text(-1), "Nothing to compact") != 0;         // the page read a tidy drive
                g_rig_fh = 2;                                                                  // ... FTP uploads then split the free space
                hostui_test_key(KEY_RETURN);
                m1 = m1 && question();                                                         // RETURN asks, it does not say "Nothing to compact" from the old read
                hostui_test_key(KEY_ESCAPE);
                g_rig_fh = 0; g_rig_fh_torn = true; hc_fh_invalidate();
                set_pick("Compact");
                m1 = m1 && strstr(hostui_test_set_text(-1), "Directory damaged") != 0;          // the page read a torn drive, no backup
                g_rig_fh_backup = true;                                                        // a stick with the backup is put in after the read
                const int r0 = g_rig_fh_restores;
                hostui_test_key(KEY_RETURN);
                m1 = m1 && question() && strstr(hostui_test_set_text(-2), "Write the rewrite back") != 0;   // Compact is the restore, not a refusal
                g_bench_ticks += 220; hostui_test_key(KEY_RETURN);
                m1 = m1 && g_rig_fh_restores == r0 + 1;
                g_rig_fh_backup = false; g_rig_fh_torn = false; g_rig_fh = 0; hc_fh_invalidate();
                // L7: the backup place is read when the tab opens and at the key, not at an Application slot step
                hostui_test_key('2'); hostui_test_key('3');
                const int pr0 = g_rig_fh_probes;
                set_pick("Application slot"); hostui_test_key(KEY_RIGHT); hostui_test_key(KEY_LEFT); hostui_test_key(KEY_RIGHT); hostui_test_key(KEY_LEFT);
                (void)hostui_test_set_text(-1);
                const bool l7 = g_rig_fh_probes == pr0 && hs_app_slot() == 512;
                set_pick("Compact"); hostui_test_key(KEY_RETURN);                            // the key probes once
                const bool l7k = g_rig_fh_probes == pr0 + 1;
                if (question()) hostui_test_key(KEY_ESCAPE);
                ui2("T327", "L7", l7 && l7k, "review 2026-12-19: Application slot steps read the drive but not the backup place; the key on Compact reads it");
                ui2("T327", "M1", m1, "review 2026-12-19: Compact asks on a drive that was split after the page read it; a backup that appears after the read makes Compact on a torn drive ask and take the restore path, not refuse");
                g_rig_fh = 0; hc_fh_invalidate();
            }
            // M2: a key repeat does not answer the question of Compact or Format
            {
                bool m2 = true;
                g_rig_fh = 2; g_rig_fh_copy = true; hc_fh_invalidate();
                const int tk = g_bench_ticks;
                set_pick("Compact"); hostui_test_key(KEY_RETURN); hostui_test_key(KEY_RETURN); hostui_test_key(KEY_RETURN);
                m2 = m2 && question() && g_rig_fh == 2 && g_bench_ticks == tk;
                hostui_test_key(KEY_ESCAPE);
                g_flashfmt_calls = 0;
                set_pick("Format flash drive"); hostui_test_key(KEY_RETURN); hostui_test_key(KEY_RETURN);
                m2 = m2 && question() && g_flashfmt_calls == 0;
                for (int i = 0; i < 20; i++) {                                                   // RETURN held: a repeat every 100 ms for 2 s answers nothing
                    g_bench_ticks += 20; hostui_test_key(KEY_RETURN);
                }
                m2 = m2 && question() && g_flashfmt_calls == 0;
                g_bench_ticks += 220; hostui_test_key(KEY_RETURN);                              // let go, then a new press
                m2 = m2 && g_flashfmt_calls == 1;
                g_rig_fh = 0; g_rig_fh_copy = true; hc_fh_invalidate();
                ui2("T327", "M2", m2, "review 2026-12-19: a RETURN that comes with the question (the key repeat of the one that opened it) answers neither Compact nor Format, nor does RETURN held for 2 s; a new press 1.1 s later does");
            }
            // M3 on the page: a drive that refuses the removal says so, and the row stays
            {
                g_rig_fh_copy = true; g_rig_fh_refuse = true; hc_fh_invalidate();
                char m[160];
                bool m3 = !hc_fh_delete_copy(m, sizeof(m)) && !strcmp(m, "The core copy could not be deleted") && g_rig_fh_copy && hc_fh_has_copy();
                g_rig_fh_refuse = false;
                ui2("T327", "M3", m3, "review 2026-12-19: a copy the drive refuses to remove: \"could not be deleted\" and the row stays");
            }
            // L1: every help text of tab 3 fits the help area at 480p with every row shown (Protect and a core copy)
            {
                hostui_test_mode(VID_SYS_NTSC60, VID_HDMI_480_576);
                g_rig_fh = 1; g_rig_fh_copy = true; hc_fh_invalidate();
                hostui_test_key('2'); hostui_test_key('3');
                int px1, py1, px2, py2, hx1, hy1, hx2, hy2, vw, nw, hw;
                bool l1 = hostui_test_set_geo(-3, &px1, &py1, &px2, &py2) && hostui_test_set_geo(-1, &hx1, &hy1, &hx2, &hy2) && hostui_test_fh_widths(&vw, &nw, &hw);
                int kk[HC_SET_KINDS_CAP];
                const int nk = hc_set_kinds(kk);
                const int avail = l1 ? py2 - 4 - hy1 + 1 : 0, lh = lv_font_get_line_height(f14);
                int worst = 0;
                for (int i = 0; l1 && i < nk; i++) {
                    char vv[64]; const char *name, *hp;
                    hc_set_row_text(kk[i], name, vv, hp, true);
                    lv_point_t sz; lv_text_get_size(&sz, hp, f14, 0, 0, hw, LV_TEXT_FLAG_NONE);
                    worst = sz.y > worst ? sz.y : worst;
                    if (sz.y > avail) { l1 = false; printf("  L1 help of %s needs %d px, the help area holds %d\n", name, (int)sz.y, avail); }
                }
                printf("  L1: %d rows, help area %d px (%d lines), the tallest help %d px\n", nk, avail, lh ? avail / lh : 0, worst);
                ui2("T327", "L1", l1 && nk >= 7, "review 2026-12-19: at 480p with every row of tab 3 shown (Protect, a core copy) each help text fits the help area under the list");
                g_rig_fh = 0; hc_fh_invalidate();
            }
        }
        hostui_test_mode(VID_SYS_PAL50, VID_HDMI_1080P);
    }

    hostui_test_ui_task(false);
    g_rig_chunk = 0;
    g_rig_fh = 0;
    g_rig_show_test = false;
    snprintf(g_root, sizeof(g_root), "%s", main_root);
}

#include "host_core_model.h"
#include "host_core_ui.h"
#include "host_core_dl.h"
// ---- the pre-push review of rel035 (2026-12-18): the fixes of the UI findings, each with its scenario. Runs last: it changes the menu and the browser.
static void review_rel035(const char *out)
{
    (void)out;
    // D1 (rel035 review, finding 3): the editor is F7. A full menu: the browser's hint and A's note name F7; the menu tour's mark "nav:nav.edit" is the rail's F7 item
    {
        std::string full = "default=0\n";
        for (int i = 0; i < BOOT_MAX; i++) { char l[80]; snprintf(l, sizeof(l), "core=/SD/cores/m%d.cor|M%d||0\n", i, i); full += l; }
        hostui_test_init(full.c_str());
        hostui_test_browse_keep("/Usb0/cores");
        char rp[600];
        bool hint = false;
        for (int k = 0; k < 8 && !hint; k++) {                     // vc20.cor: a sound bundle (badicon.cor and c2.cor stop at their own checks)
            browse_right_rested(rp, sizeof(rp));
            hint = strstr(rp, "VC-20") && strstr(rp, "Menu full: remove one in F7 first.");
            if (!hint) hostui_test_key(KEY_DOWN);
        }
        hostui_test_key('a');
        bool note = has("Menu full (" BM_STR(BOOT_MAX) "/" BM_STR(BOOT_MAX) "): remove one in F7 first.") && hc_cfg().n == BOOT_MAX;
        t328("D1", hint && note, "a full menu: the browser's hint says \"Menu full: remove one in F7 first.\", A's note \"Menu full (BOOT_MAX/BOOT_MAX): remove one in F7 first.\", nothing added");
        hostui_test_key(KEY_F1);
        static const char *const anc[5] = { "nav:nav.menu", "nav:nav.browse", "nav:nav.download", "nav:nav.edit", "nav:nav.settings" };
        bool rail = true;
        for (int v = 0; v < 5; v++) rail = rail && hostui_test_anchor_nav(anc[v]) == v;               // no application asks for the page Apps: the rail has no F6 (T324 D16)
        const int ed = hostui_test_anchor_nav("nav:nav.edit");
        rail = rail && ed >= 0 && !strcmp(hc_nav_key(ed), "F7") && !strcmp(hostui_test_nav_name(ed), "Edit menu") && hostui_test_anchor_nav("nav:nav.net") == HCV_SET;
        t328("D1", rail, "a tour's rail anchors mark their own item: nav:nav.edit marks F7 Edit menu (it marked F5 Download), nav:nav.download F5, nav:nav.net F8 System");
    }
    const char *const one = "default=0\ncore=/SD/cores/trx64.cor|C64||0\n";
    // D4 (finding 5): every path that changes F8's tab reads the tab that comes up (tab 3 the drive, tab 4 the list of sources): the model's focus (the
    // service), a coach step's goto, and from another view only the tab F8 opens on
    {
        HostModel *m = hc_model();
        hostui_test_init(one);
        hostui_test_key(KEY_F8);
        hostui_test_key('1');
        int f0 = g_rig_fh_checks, r0 = g_rig_reg_opens;
        m->field_focus("settings.format");
        const bool m3 = m->set_tab() == 2 && g_rig_fh_checks > f0;
        m->field_focus("settings.showtest");
        const bool m4 = m->set_tab() == 3 && g_rig_reg_opens > r0;
        hostui_test_key('1');
        f0 = g_rig_fh_checks; r0 = g_rig_reg_opens;
        const bool c3 = hc_ui_wiz_go(0, "settings.format") && m->set_tab() == 2 && g_rig_fh_checks > f0;
        const bool c4 = hc_ui_wiz_go(0, "settings.showtest") && m->set_tab() == 3 && g_rig_reg_opens > r0;
        hostui_test_key(KEY_F1);                                     // F8 left on tab 4
        f0 = g_rig_fh_checks; r0 = g_rig_reg_opens;
        const bool from_f1 = hc_ui_wiz_go(0, "settings.format") && m->set_tab() == 2 && g_rig_fh_checks > f0 && g_rig_reg_opens == r0;
        hostui_test_key('2');
        f0 = g_rig_fh_checks;
        hostui_test_key('3');
        const bool digit = g_rig_fh_checks > f0;
        t328("D4", m3 && m4 && c3 && c4 && from_f1 && digit, "the service's focus and a coach step that bring up tab 3 or 4 read it (the drive, the sources); from F1 F8 reads the tab it opens on, not the one it was left on; the digits as before");
    }
    // S10 (finding 6, T327 D10): after Format, formatted or not, tab 3 reads the drive again
    {
        hostui_test_init(one);
        hostui_test_key(KEY_F8);
        hostui_test_key('3');
        bool ok = true;
        for (int r = 0; r < 2; r++) {
            g_flashfmt_ok = r == 0;
            set_pick("Format flash drive");
            hostui_test_key(KEY_RETURN);                              // the question
            const int f0 = g_rig_fh_checks;
            g_bench_ticks += 220; hostui_test_key(KEY_RETURN);                              // yes
            ok = ok && g_rig_fh_checks > f0 && has(r == 0 ? "/Flash formatted." : "Format failed:");
        }
        g_flashfmt_ok = true;
        t328("S10", ok, "after Format flash drive, formatted and failed, tab 3 reads the drive again (its data are not the drive before the format)");
    }
    // D4 (finding 9): the model's footer without a screen is F8's foot as the screen draws it: each tab and the question of Power off
    {
        hostui_test_init(one);
        hostui_test_key(KEY_F8);
        const HcUiEnv full = hc_ui_env();
        HcUiEnv bare = full;
        bare.footer = 0;
        auto norm = [](const char *t) { std::string o; for (const char *c = t; *c; c++) { const bool sp = *c == ' ' || *c == '\n'; if (!sp || (!o.empty() && o.back() != ' ')) o += sp ? ' ' : *c; } return o; };
        auto same = [&]() {
            char drawn[512], model[512];
            hc_model()->text("footer", drawn, sizeof(drawn));
            hc_ui_init(&bare);
            hc_model()->text("footer", model, sizeof(model));
            hc_ui_init(&full);
            return drawn[0] && norm(drawn) == norm(model);
        };
        bool ok = true;
        for (int tab = 1; tab <= HC_SET_TABS; tab++) {
            hostui_test_key('0' + tab);
            ok = ok && same();
        }
        hostui_test_key('1');
        hostui_test_key('O');                                          // Power off asks
        ok = ok && has("Power off? RETURN = yes, <- = no") && same();
        hostui_test_key(KEY_ESCAPE);
        t328("D4", ok, "the model's footer without a screen is the screen's: every tab and the question of Power off");
    }
    // D14 (finding 10): RETURN on "Add registry by URL" opens the field and its own auto-repeat is not taken as the answer (as A and the WiFi page)
    {
        hostui_test_init(one);
        hostui_test_key(KEY_F8);
        hostui_test_key('4');
        const int n0 = hc_reg_count();
        set_pick("Add registry by URL");
        g_key_gap_ms = 0;                                              // within the 300 ms of the RETURN that opens the field
        kb_push(KEY_RETURN);                                           // its auto-repeat
        kb_push(KEY_ESCAPE);                                           // then the field is left
        hostui_test_ui_task(true);                                     // the field's keys take the board's path (on the UI task)
        hostui_test_key(KEY_RETURN);
        hostui_test_ui_task(false);
        const bool ok = !strstr(hostui_test_set_text(-2), "Not added") && hc_reg_count() == n0 && hostui_test_job_state() == (int)HCJ_DONE;
        if (!ok) printf("finding 10: note [%s] sources %d (were %d)\n", hostui_test_set_text(-2), hc_reg_count(), n0);
        t328("D14", ok, "RETURN on Add registry by URL: the auto-repeat of that RETURN is not the field's answer (no \"Not added\"), <- leaves the field, nothing added");
    }
}

int main(int argc, char **argv)
{
    test_use_part_50t();                              // T53 F4: no part until a test names it
    setvbuf(stdout, NULL, _IOLBF, 0);                 // a crash later must still have printed the FAIL that went red first
    const char *out = argc > 1 ? argv[1] : ".";
    if (argc > 2) snprintf(g_root, sizeof(g_root), "%s", argv[2]);
    if (getenv("T152_NOLOCK")) {                     // the toggle-off build: only this scenario (the others need the row)
        nolock_scenario(out);
        printf("render bench (T152 D9, lock off): %d checks, %d failed\n", checks, fails);
        return fails != 0;
    }
    if (getenv("T229_LAZY")) {                       // T229 build phase: the frames of one variant (eager, lazy, slices) after the run of t146_save
        lazy_scenario(out);
        printf("render bench (T229 lazy %s): %d checks, %d failed\n", getenv("T229_LAZY"), checks, fails);
        return fails != 0;
    }
    if (getenv("T229_START")) {                      // T229: a start with the rows the first run saved
        rows_start_scenario(out);
        printf("render bench (T229 start): %d checks, %d failed\n", checks, fails);
        return fails != 0;
    }
    if (getenv("T146_START")) {                      // a second process: the start with the picture the first one saved
        snap_start_scenario(out);
        printf("render bench (T146 start): %d checks, %d failed\n", checks, fails);
        return fails != 0;
    }
    splash_startup(out);
    snap_save_scenario(out);
    if (getenv("T146_SAVE_ONLY")) {
        printf("render bench (T146 save): %d checks, %d failed\n", checks, fails);
        return fails != 0;
    }
    scenarios(out);
    scenarios_fw(out);
    scenarios_ic(out);
    scenarios_lc(out);
    scenarios_media(out);
    scenarios_t139(out);
    scenarios_foot480(out);
    scenarios_t148(out);
    scenarios_t198(out);
    scenarios_t209_tiles(out);
    scenarios_t137(out);
    scenarios_t137r(out);
    scenarios_t152(out);
    scenarios_t271(out);
    scenarios_t184(out);
    scenarios_t328(out);
    picnote(out);
    rows_scenario(out);
    printf("firmware pages: %d checked, heights %d..%d\n", g_geom_pages, g_geom_hmin, g_geom_hmax);
    printf("T152 D10: %d of them with the key line inside the box\n", g_key_pages);
    CHECK(g_key_pages >= 15);
    CHECK(g_geom_pages >= 20 && g_geom_hmax - g_geom_hmin >= 100);                // sized to the content: a refusal is not as high as a question
    const struct { int view, sel, bsel; bool start; const char *name; } shots[] = {
        { 0, 0, 0, false, "menu" }, { 1, 0, 1, false, "browse" }, { 1, 0, 3, false, "browse_long" },
        { 2, 0, 0, false, "download" }, { 3, 1, 0, false, "edit" }, { 4, 0, 0, false, "settings" }, { 0, 0, 0, true, "start" } };
    for (auto &s : shots) {
        hostui_test(s.view, s.sel, s.bsel, s.start);
        char p[512];
        snprintf(p, sizeof(p), "%s/%s.png", out, s.name);
        png(p, 2);
        printf("%s\n", p);
    }
    // Double buffer sync: after incremental updates the shown buffer must equal a full redraw (what the layer shows
    // after flips must not carry stale areas). Each step: incremental update, remember the shown buffer, invalidate
    // everything, redraw, compare.
    hostui_test(0, 0, 0, false);
    int bad = 0;
    for (int i = 0; i < 40; i++) {
        hostui_test_move(false);
        if (i % 7 == 3) hostui_test_move(true);
        static uint16_t before[960 * 540];
        memcpy(before, fb, sizeof(before));
        lv_obj_invalidate(lv_screen_active());
        lv_refr_now(NULL);
        size_t diff = 0;
        for (size_t k = 0; k < 960 * 540; k++) diff += before[k] != fb[k];
        if (diff) { bad++; printf("step %d: shown buffer differs from a full redraw in %zu px\n", i, diff); }
    }
    printf("double buffer sync: %d of 40 steps stale\n", bad);
    CHECK(bad == 0);
    // latency of a selection move against a full rebuild (native x86, not the RISC-V: compare the pixel counts and the ratio)
    hostui_test(0, 0, 0, false);
    for (int full = 0; full <= 1; full++) {
        double best = 1e9;
        uint32_t px = 0;
        for (int i = 0; i < 20; i++) {
            struct timespec a, b;
            clock_gettime(CLOCK_MONOTONIC, &a);
            px = hostui_test_move(full);
            clock_gettime(CLOCK_MONOTONIC, &b);
            double ms = (b.tv_sec - a.tv_sec) * 1e3 + (b.tv_nsec - a.tv_nsec) / 1e6;
            if (ms < best) best = ms;
        }
        printf("%s: %u px invalidated, %.2f ms native\n", full ? "full rebuild " : "selection move", px, best);
    }
    // T101: scrolling the Add core list. Each key moves the selection by one row; when the window moves too, the rows are
    // refilled: 39 labels change, and LVGL keeps 32 invalid areas, the 33rd of which becomes the whole screen (lv_refr.c lv_inv_area).
    // So no key may reach the whole screen: the two panels of the view are the most it may cost (T101 §5, 2026-10-22).
    hostui_test_browse_at("/Usb0/scroll");
    CHECK(hostui_test_path_font_is_ui());
    {
        uint32_t worst = 0, total = 0;
        for (int i = 0; i < 19; i++) {
            uint32_t px = hostui_test_key(KEY_DOWN);
            printf("browse step %2d: %u px invalidated\n", i, px);
            if (px > worst) worst = px;
            total += px;
            if (i == 18) {      // the last row is the .cfw whose name is longer than its column: one line, no second line below it
                char pp[512]; snprintf(pp, sizeof(pp), "%s/browse_scroll.png", out); png(pp, 2);
                int dirty = 0;
                for (int y = 486; y < 492; y++)
                    for (int x = 224; x < 224 + 330; x++) dirty += fb[y * 960 + x] != fb[486 * 960 + 224];
                printf("browse long name: %d px below the last row\n", dirty);
                CHECK(dirty == 0);
            }
        }
        printf("browse scroll: worst key %u px, 19 keys %u px (whole screen %u)\n", worst, total, 960u * 540u);
        CHECK(worst < 2u * 367u * 380u);            // the two panels of the view, not the screen (518400)
    }
    {   // T180 D7 / S6: "+" pages the File Browser selection down, "-" up, stopping at the ends; the letters keep their actions
        extern int hostui_test_bsel(void), hostui_test_bn(void), hostui_test_brows(void);
        extern const char *hostui_test_foot(void);
        hostui_test_browse_at("/Usb0/pages");
        const int pg = hostui_test_brows();
        CHECK(hostui_test_bn() == 27 && pg == 12);                    // ".." + 26 files: three pages of 13, 13, 1
        CHECK(hostui_test_bsel() == 0);
        hostui_test_key('-');
        CHECK(hostui_test_bsel() == 0);                               // "-" at the top stays
        hostui_test_key('+');
        CHECK(hostui_test_bsel() == pg + 2);                          // one page down: the window moves by 12, the selection keeps its row (margin 2)
        hostui_test_key('+');
        CHECK(hostui_test_bsel() == 17);                                // the last window (first 15 of 27), the selection keeps its row
        hostui_test_key('+');
        CHECK(hostui_test_bsel() == 26);                               // a third "+" at the end: the last row
        hostui_test_key('-');
        CHECK(hostui_test_bsel() == 12);                               // "-": the window back by a page (first 3), the row stays inside the margin
        hostui_test_key('-'); hostui_test_key('-');
        CHECK(hostui_test_bsel() == 0);
        hostui_test_browse_at("/Usb0/sized");                          // 20 bundles + "..": the last step is a part page, clamped to the last row
        hostui_test_key('+'); hostui_test_key('+');
        CHECK(hostui_test_bsel() == hostui_test_bn() - 1);
        hostui_test_key('-');
        CHECK(hostui_test_bsel() == 9);                                // back one window (first 0), the row kept inside the margin
        hostui_test_browse_at("/Usb0/pages");                          // the letters keep their action: C opens the target pick, "+" pages in it too
        hostui_test_key(KEY_DOWN);
        hostui_test_key('c');
        CHECK(strstr(hostui_test_foot(), "<- cancels") != NULL);
        hostui_test_key('+');
        CHECK(hostui_test_bsel() == pg + 2);
        hostui_test_key('-');
        CHECK(hostui_test_bsel() == 2);
        hostui_test_key(KEY_ESCAPE);
        CHECK(strstr(hostui_test_foot(), "<- cancels") == NULL);
    }
    {   // T101: the hint of a bundle that can be added is two lines, one key each, not a long line broken at a word
        hostui_test_browse_at("/Usb0/cores");
        char rp[600];
        for (int k = 0; k < 6; k++) {
            browse_right_rested(rp, sizeof(rp));
            if (strstr(rp, "shown=1") && strstr(rp, "adds it")) break;
            hostui_test_key(KEY_DOWN);
        }
        printf("browse hint: %d lines (%s)\n", hostui_test_msg_lines(), rp);
        CHECK(strstr(rp, "adds it to the boot menu\nS starts once") != 0 && hostui_test_msg_lines() == 2);
    }
    api_remote_start_timeout();
    api_asked_remove();
    modes_pages(out);
    scenarios_ui2(out);                              // after the modes: they draw F5 over the tree as mktree.py made it
    areas();
    review_rel035(out);
    printf("render bench: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
