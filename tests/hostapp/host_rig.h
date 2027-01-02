// The host application's menu on a native machine, shared by the render bench (tests/hostapp/render) and the menu simulator (tools/menusim,
// T236 D12): the firmware stubbed (WiFi, video, the file layer over the tree mktree.py makes, the media, the keyboard), the pixel layer as
// LVGL's native display, the PNG writers and the bench's CHECK. Included once per program.
#ifndef TESTS_HOSTAPP_HOST_RIG_H
#define TESTS_HOSTAPP_HOST_RIG_H

#include "host_core.h"
#include <set>
#include <string>
#include <string>
#include "lvgl.h"
#include "hostfs.h"
#include "hostpage.h"
#include "hostsetup.h"
#include "cor.h"
#include "coremaint.h"
#include "discover.h"
#include "legacy.h"
#include "bootcfg.h"
#include "videomode.h"
#include "drawgate.h"
#include "FreeRTOS.h"                     // the bench stub (render/stub): portTICK_PERIOD_MS
#include "hostvideo.h"
#include "webui.h"
#include "hostdomain.h"
#include "hostdecl.h"
#include "host_core_rows.h"
#include "hostreport_live.h"
#include "mediaglue.h"
#include "mediaui.h"
#include "fmt.h"
#include "trx_lv_port.h"
#include "menusnap.h"
#include "menurows.h"
#include "view_bounds.h"
#include "trxcanvas.h"
#include "trxview.h"
#include <vector>
#include "keyboard_usb.h"
#include "keyboard_c64.h"
#include "u64.h"
#include "flash.h"
#include "overlay_probe.h"
#include "flashfw.h"
#include "esp_loader_model.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <zlib.h>
#include <time.h>
#include <dirent.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <strings.h>
#include <unistd.h>
#include <string>
#include <sys/statvfs.h>
#include <errno.h>
#include "wifinet.h"
#include "hosteth.h"
#include "network_interface.h"
#include "ftpstate.h"
#include "ntpstate.h"

// T184: the WiFi driver (wifinet.cc, Gideon's wifi.cc) runs on the board only; the bench has a scripted module. g_ws is what the status reads, g_aps the
// scan, g_wc the "WiFi settings" store; the counters tell which calls the page made.
const char *const wifi_auth_names[WIFI_AUTH_N] = { "Open", "WEP", "WPA PSK", "WPA2 PSK", "WPA/WPA2 PSK", "WPA2 Enterprise", "WPA3 PSK", "WPA2/WPA3 PSK", "WAPI PSK" };
static WifiNetStatus g_ws;
static WifiNetAp g_aps[8];
static int g_naps;
static WifiNetCfg g_wc;
static bool g_wc_present = true;
static int g_w_radio_n, g_w_radio_last = -1;
static int g_w_rescan, g_w_conn, g_w_last, g_w_disc, g_w_forget, g_w_cfgset;
static bool g_w_busy_refuse;
void wifi_net_status(WifiNetStatus *s) { *s = g_ws; }
void wifi_net_rescan(void) { g_w_rescan++; }
bool wifi_net_radio(bool on) { g_w_radio_n++; g_w_radio_last = on; return g_ws.state != WN_NO_MODULE; }
int wifi_net_aps(WifiNetAp *out, int max) { int n = g_naps < max ? g_naps : max; for (int i = 0; i < n; i++) out[i] = g_aps[i]; return n; }
static bool job_start(int &n) { n++; if (g_w_busy_refuse) return false; g_ws.busy = true; g_ws.last = 1; return true; }       // the driver sets busy before its task runs
static char g_w_ssid[34], g_w_key[66];
static int g_w_auth;
bool wifi_net_connect(const char *s, const char *k, uint8_t a, bool) { snprintf(g_w_ssid, sizeof(g_w_ssid), "%s", s); snprintf(g_w_key, sizeof(g_w_key), "%s", k); g_w_auth = a; return job_start(g_w_conn); }
bool wifi_net_autoconnect(void) { return job_start(g_w_last); }
bool wifi_net_disconnect(void) { return job_start(g_w_disc); }
bool wifi_net_forget(void) { return job_start(g_w_forget); }
bool wifi_net_cfg_get(WifiNetCfg *c) { *c = g_wc; if (!g_wc_present) c->dhcp = true; return g_wc_present; }
bool wifi_net_cfg_set(const WifiNetCfg *c) { g_w_cfgset++; if (g_wc_present) g_wc = *c; return g_wc_present; }
// T328 D13: the cable's store ("Ethernet Settings"): a model with the same fields; every write counts (the page writes at once)
static WifiNetCfg g_ec = { true, "192.168.2.64", "255.255.255.0", "192.168.2.1", "8.8.8.8" };
static bool g_ec_present = true;
static int g_e_cfgset;
bool eth_net_cfg_get(WifiNetCfg *c) { *c = g_ec; if (!g_ec_present) c->dhcp = true; return g_ec_present; }
bool eth_net_cfg_set(const WifiNetCfg *c) { g_e_cfgset++; if (g_ec_present) g_ec = *c; return g_ec_present; }

UsbKb system_usb_keyboard;
volatile uint8_t U64II_KEYB_ROW, U64II_KEYB_COL, U64II_KEYB_JOY;
static uint16_t fbs[2][960 * 540];
static int cvw = 960, cvh = 540;                               // T164 D10a: the canvas of the display (the port's trx_lv_set_canvas)
static uint16_t *fb = fbs[0];        // the buffer the layer would show (flush of the last area), as in trx_lv_port.cc
// T236: the bench's clock steps 50 ms per call; the simulator's window sets the wall clock. rig_on_frame is called with every finished frame (fb
// holds it, cvw x cvh); the bench leaves it empty.
static uint32_t rig_tick_steps(void) { static uint32_t t; return t += 50; }
static uint32_t (*rig_tick)(void) = rig_tick_steps;
static void (*rig_on_frame)(void) = nullptr;
void (*g_bench_wait_hook)(void) = nullptr;
extern "C" uint32_t now_zero_tick(void) { return rig_tick(); }
uint32_t g_bench_ticks;               // see stub/task.h
static uint32_t g_key_gap_ms;         // the time that passes before each key the bench hands over

// The board half of webui.cc (WEBUI_NO_BOARD): the bench has no socket. The page and the routes are
// the same code; only the task is missing.
int g_web_starts;
void web_env_init(void) { }
void web_start(void) { g_web_starts++; }

// The board half of videomode.cc (VIDEOMODE_NO_BOARD): the bench has no HDMI and no I2C. It records
// what the application asked for, so a test can read it back.
int g_vid_sys = -1, g_vid_hdmi = -1;
bool video_read_edid(uint8_t *, int, int *len) { *len = 0; return false; }
void video_apply(int sys, int hdmi) { g_vid_sys = sys; g_vid_hdmi = hdmi; }
void video_start(int s, int h, int *us, int *uh)
{
    g_vid_sys = (s >= 0) ? s : 0;
    g_vid_hdmi = (h >= 0) ? h : 0;
    if (us) { *us = g_vid_sys; }
    if (uh) { *uh = g_vid_hdmi; }
}

extern void hostui_test_video(int sys, int hdmi);
extern void hostui_test_direct_video(bool done);
// T164 WP17: the hooks of hostvideo.h. No screen answers (the Q9 list: 576p/480p, 720p, 1080p), no mode-request register (the old path), and the
// stored choice lives in these two ints, counted.
int g_hv_stores, g_saved_hdmi = -1, g_saved_sys = 0;
static uint32_t g_hv_ms;
void hv_saved_load(int *h, int *s) { *h = g_saved_hdmi; *s = g_saved_sys; }
void hv_saved_store(int h, int s) { g_saved_hdmi = h; g_saved_sys = s; g_hv_stores++; }
static bool fk_hpd(void) { return true; }
uint8_t g_fk_edid[256];
int g_fk_edid_len;                                            // 0: nobody answers (the Q9 list); the menu simulator's --edid FILE fills it (T294)
static bool fk_edid(uint8_t *b, int max, int *len)
{
    if (!g_fk_edid_len) { *len = 0; return false; }
    memcpy(b, g_fk_edid, g_fk_edid_len < max ? g_fk_edid_len : max);
    *len = g_fk_edid_len;
    return true;
}
// T164 Q7: with g_gw_model the host answers the mode request (the board's 0x4F00..09), so a change waits for its key; without it the old path stores at once.
static bool g_gw_model;
static uint8_t g_gw_wr, g_gw_pr, g_gw_mode;
static bool fk_gwp(void) { return g_gw_model; }
static void fk_gww(int row) { g_gw_wr++; g_gw_pr = g_gw_wr; g_gw_mode = (uint8_t)row; }
static bool fk_gws(HvGwStatus *s)
{
    if (!g_gw_model) { return false; }
    s->written = g_gw_wr; s->processed = g_gw_pr; s->mode = g_gw_mode;
    s->flags = HV_GW_RUNNING | HV_GW_PIXLOCK | HV_GW_GTREADY;
    return true;
}
static void fk_legacy(int sys, int hdmi) { video_apply(sys, hdmi); }
static void fk_en(void) {}
static uint32_t fk_ms(void) { return g_hv_ms; }
static void fk_pause(int ms) { g_hv_ms += ms; }
static const HostVideoIo fake_io = { fk_hpd, fk_edid, fk_gwp, fk_gww, fk_gws, fk_legacy, fk_en, fk_ms, fk_pause };
const HostVideoIo *hostvideo_board_io(void) { return &fake_io; }
// T164 WP17: where the menu was put in the output (trx_lv_set_place), as the bench sees it
static int g_pl_x = -1, g_pl_y = -1, g_pl_w = -1, g_pl_h = -1, g_pl_calls;
void trx_lv_set_place(int x, int y, int w, int h) { g_pl_x = x; g_pl_y = y; g_pl_w = w; g_pl_h = h; g_pl_calls++; }
static void fresh_video(int sys, int hdmi) { g_saved_hdmi = -1; g_saved_sys = 0; hostui_test_video(sys, hdmi); }

bool trx_lv_open(void)
{
    lv_init();
    lv_tick_set_cb(now_zero_tick);
    lv_display_t *d = lv_display_create(cvw, cvh);
    lv_display_set_color_format(d, LV_COLOR_FORMAT_RGB565);
    lv_display_set_buffers(d, fbs[0], fbs[1], sizeof(fbs[0]), LV_DISPLAY_RENDER_MODE_DIRECT);
    lv_display_set_flush_cb(d, [](lv_display_t *dd, const lv_area_t *, uint8_t *px) {
        if (lv_display_flush_is_last(dd)) fb = (uint16_t *)px;
        lv_display_flush_ready(dd);
        if (lv_display_flush_is_last(dd) && rig_on_frame) { rig_on_frame(); }
    });
    ovp::install();
    ovp::g_single = true;                 // T167: the product shows the buffer LVGL draws into; the probe runs switch this display to one buffer
    return true;
}
int trx_lv_handler(void) { return (int)lv_timer_handler(); }
void trx_lv_set_canvas(int w, int h)
{
    if (w == cvw && h == cvh) { return; }
    cvw = w; cvh = h;
    lv_display_t *d = lv_display_get_default();
    if (d) {
        lv_display_set_resolution(d, w, h);
        lv_display_set_buffers(d, fbs[0], fbs[1], sizeof(fbs[0]), LV_DISPLAY_RENDER_MODE_DIRECT);
    }
}
// T146: the port's two buffers and the first-picture call; the bench counts them
static int g_pic_shown;
void trx_lv_buffers(uint16_t **a, uint16_t **b) { *a = fbs[0]; *b = fbs[1]; }
bool trx_lv_show_picture(const uint16_t *f) { g_pic_shown++; fb = (uint16_t *)f; return true; }
// T146: Flash:/menu.snap lives in memory; T146_START runs get a boot.cfg text and a picture from the run that saved them
static std::vector<uint8_t> g_snap;
static std::vector<uint8_t> g_rows;                 // T229: Flash:/menu.rows lives in memory too
static int g_rows_saves;
static int g_snap_saves;
static std::string g_t146_cfg;
static bool g_t146_cfg_set;

// ---- the file layer over a real directory tree (argv[2], made by mktree.py) ----
static char g_root[400];
static int g_saves;                  // writes of boot.cfg
static char g_last_save[4096];
static char g_stage_path[256];       // what the start was asked to stage
static const BootEntry *g_stage_trusted;
static int g_list_deep;              // directory listings below "/" (a search of the media would show here)
static unsigned long g_bytes_read;   // bytes the host app read from files through FileSource
static int g_stage_calls;
std::string g_started_cfg = "?";               // T198: the config of the last start file a core start wrote (T284: read back from the file)
static int g_opens, g_stats, g_loads;   // files opened / stat'ed / loaded through the stub FS (T101 S10: the start opens none of an entry)
static char g_load_path[256];
static int kbq[64], kbn;
static void kb_push(int k) { if (kbn < 64) kbq[kbn++] = k; }
static void kb_type(const char *s) { for (; *s; s++) kb_push((unsigned char)*s); }
static void (*g_kb_hook)(void);                         // the bench looks each time the keys are asked
int UsbKb::getch() { if (g_kb_hook) g_kb_hook(); if (!kbn) return -1; int k = kbq[0]; memmove(kbq, kbq + 1, sizeof(int) * --kbn); g_bench_ticks += g_key_gap_ms / 5; return k; }

static void fpath(char *out, size_t n, const char *p) { snprintf(out, n, "%s%s", g_root, p); }

static char g_rig_why[120];                       // T352: the sentence hostfs_why gives for a folder that cannot be read (a test sets it; "" = hostfs.cc's general one)
void hostfs_why(const char *path, char *out, int n)
{
    (void)path;
    snprintf(out, (size_t)n, "%s", g_rig_why[0] ? g_rig_why : "This folder cannot be read: check the card, stick or cable");
}
int hostfs_list_n(const char *path, HostDirEntry *out, int max, bool only_cor, int *total, bool *cut);
bool hostfs_hold(const char *const *, int) { return true; }
int hostfs_list(const char *path, HostDirEntry *out, int max, bool only_cor) { return hostfs_list_n(path, out, max, only_cor, 0); }
int hostfs_media(HostDirEntry *out, int max) { return hostfs_list("/", out, max, false); }      // no partitions in the bench: every medium is one volume
bool fm_setloc_poll(void) { return false; }                                                       // the settings medium does not come or go here (emu_t358.sh does that)
int hostfs_list_n(const char *path, HostDirEntry *out, int max, bool only_cor, int *total, bool *cut)
{
    if (cut) *cut = false;
    size_t pl = strlen(path);
    bool own = (pl > 8 && !strcmp(path + pl - 8, "/configs")) || (pl > 6 && !strcmp(path + pl - 6, "/media"));   // T198 S15: a core's own two folders, read once per generation
    if (strcmp(path, "/") && !own) g_list_deep++;
    char d[600];
    fpath(d, sizeof(d), path);
    struct dirent **nl;
    int c = scandir(d, &nl, 0, alphasort);
    if (c < 0) return -1;
    int n = 0, all = 0;
    for (int pass = 0; pass < 2; pass++) {
        for (int i = 0; i < c; i++) {
            const char *nm = nl[i]->d_name;
            if (nm[0] == '.') continue;
            char full[700];
            snprintf(full, sizeof(full), "%s/%s", d, nm);
            struct stat st;
            if (stat(full, &st)) continue;
            bool dir = S_ISDIR(st.st_mode);
            int l = strlen(nm);
            if ((pass == 0) != dir) continue;
            (void)l;
            if (!dir && only_cor && !discover_is_bundle(nm)) continue;
            all++;
            if (n >= max) continue;
            strncpy(out[n].name, nm, sizeof(out[n].name) - 1);
            out[n].name[sizeof(out[n].name) - 1] = 0;
            out[n].cut = strlen(nm) >= sizeof(out[n].name);
            out[n].dir = dir;
            out[n].size = st.st_size > 0xFFFFFFFFLL ? 0xFFFFFFFFu : (uint32_t)st.st_size;     // saturated, as hostfs.cc
            out[n].size64 = (uint64_t)st.st_size;
            n++;
        }
    }
    for (int i = 0; i < c; i++) free(nl[i]);
    free(nl);
    if (total) *total = all;
    return n;
}
int hostfs_visit(const char *path, void (*put)(void *ctx, const RcFile &f), void *ctx)    // hostfs.cc's (T407): every entry, no limit
{
    char d[600];
    fpath(d, sizeof(d), path);
    struct dirent **nl;
    const int c = scandir(d, &nl, 0, alphasort);
    if (c < 0) return -1;
    for (int i = 0; i < c; i++) {
        const char *nm = nl[i]->d_name;
        char full[700];
        snprintf(full, sizeof(full), "%s/%s", d, nm);
        struct stat st;
        RcFile f;
        memset(&f, 0, sizeof(f));
        if (nm[0] != '.' && strlen(nm) < sizeof(f.name) && !stat(full, &st)) {
            strncpy(f.name, nm, sizeof(f.name) - 1);
            f.dir = S_ISDIR(st.st_mode);
            f.size = f.dir ? 0 : (uint32_t)st.st_size;
            f.mtime = f.dir ? 0 : (uint32_t)st.st_mtime ? (uint32_t)st.st_mtime : 1;
            put(ctx, f);
        }
        free(nl[i]);
    }
    free(nl);
    return 0;
}
int hostfs_list_files(const char *path, HostDirEntry *out, int max, const char *suffix)   // hostfs.cc's: the files only, by the end of their names
{
    char d[600];
    fpath(d, sizeof(d), path);
    struct dirent **nl;
    int c = scandir(d, &nl, 0, alphasort);
    if (c < 0) return -1;
    int n = 0;
    const size_t sl = suffix ? strlen(suffix) : 0;
    for (int i = 0; i < c; i++) {
        const char *nm = nl[i]->d_name;
        char full[700];
        snprintf(full, sizeof(full), "%s/%s", d, nm);
        struct stat st;
        const size_t l = strlen(nm);
        if (nm[0] == '.' || stat(full, &st) || S_ISDIR(st.st_mode) || l < sl || strcasecmp(nm + l - sl, suffix ? suffix : "") || n >= max) continue;
        memset(&out[n], 0, sizeof(out[n]));
        strncpy(out[n].name, nm, sizeof(out[n].name) - 1);
        out[n].size = st.st_size > 0xFFFFFFFFLL ? 0xFFFFFFFFu : (uint32_t)st.st_size;
        out[n].size64 = (uint64_t)st.st_size;
        n++;
    }
    for (int i = 0; i < c; i++) free(nl[i]);
    free(nl);
    return n;
}
static bool g_loadback;              // T139: boot.cfg reads back what the host saved last
std::string g_txp_ack;                                 // T271: /Flash/trx/txp.cfg, the pairs the person answered yes to (kept in memory: the tree stays as mktree.py made it)
bool g_txp_ack_set;
std::string g_state_txt;                               // T290 D8: /Flash/trx/boot.state (in memory, like txp.cfg)
bool g_state_set;
int g_state_saves;
int hostfs_load(const char *path, char *buf, int max);
int hostfs_load_sure(const char *path, char *buf, int max) { return hostfs_load(path, buf, max); }      // the rig's files never fail to be read
int hostfs_load(const char *path, char *buf, int max)
{
    if (!strcmp(path, BOOTSTATE_PATH)) {
        if (!g_state_set) return -1;
        int n = (int)g_state_txt.size() < max ? (int)g_state_txt.size() : max;
        memcpy(buf, g_state_txt.data(), n);
        return n;
    }
    if (!strcmp(path, "/Flash/trx/txp.cfg")) {
        if (!g_txp_ack_set) return -1;
        int n = (int)g_txp_ack.size() < max ? (int)g_txp_ack.size() : max;
        memcpy(buf, g_txp_ack.data(), n);
        return n;
    }
    if (!strcmp(path, MR_PATH)) {
        if (g_rows.empty()) return -1;
        int n = (int)g_rows.size() < max ? (int)g_rows.size() : max;
        memcpy(buf, g_rows.data(), n);
        return n;
    }
    if (!strcmp(path, MS_PATH)) {
        if (g_snap.empty()) return -1;
        int n = (int)g_snap.size() < max ? (int)g_snap.size() : max;
        memcpy(buf, g_snap.data(), n);
        return n;
    }
    if (g_t146_cfg_set && !strcmp(path, BOOTCFG_PATH)) {
        int n = (int)g_t146_cfg.size() < max ? (int)g_t146_cfg.size() : max;
        memcpy(buf, g_t146_cfg.data(), n);
        return n;
    }
    if (g_loadback && !strcmp(path, BOOTCFG_PATH)) {
        int n = (int)strlen(g_last_save);
        if (n > max) n = max;
        memcpy(buf, g_last_save, n);
        return n;
    }
    g_loads++;
    snprintf(g_load_path, sizeof(g_load_path), "%s", path);
    char d[600]; fpath(d, sizeof(d), path);
    FILE *f = fopen(d, "rb");
    if (!f) return -1;
    int n = fread(buf, 1, max, f);
    fclose(f);
    return n;
}
// T162: the bug report the menu writes (the file of /SD/report) and what the board would have supplied for it
static std::string g_rep_text, g_rep_name;
static int g_rep_saves;
extern "C" uint32_t get_fattime(void) { return (46u << 25) | (10u << 21) | (30u << 16) | (14u << 11) | (5u << 5) | 5u; }   // 2026-10-30 14:05:10
extern "C" bool rtc_time_valid(void) { return true; }
const char *hostreport_board(void) { return "C64 Ultimate (bench)"; }
int hostlog_tail(char *out, int max)
{
    static const char t[] = "[host] bench log line 1\n[host] boot behaviour Auto\n[host] password=hunter2 must not appear\n[host] last line\n";
    int n = (int)sizeof(t) - 1 < max ? (int)sizeof(t) - 1 : max;
    memcpy(out, t, n);
    return n;
}
std::string g_pointer_txt;
// T358 D9, T373: the pages of a folder over the bench's listing, and the settings block's file access: nothing in the flash, a write is refused
int hostfs_page(const char *path, const char *after, bool after_dir, HostPageEntry *out, int n, int *total)
{
    static HostDirEntry e[256];
    const int c = hostfs_list(path, e, 256, false);
    int k = 0;
    bool on = !after || !after[0];
    for (int i = 0; i < c && k < n; i++) {
        if (on) {
            snprintf(out[k].name, sizeof(out[k].name), "%s", e[i].name);
            out[k].dir = e[i].dir;
            out[k++].size = e[i].size64;
        }
        on = on || (!strcmp(e[i].name, after) && e[i].dir == after_dir);
    }
    if (total) {
        *total = c;
    }
    return c < 0 ? -1 : k;
}
// T393: hostfs.cc's page with everything in the folder, the dot files too
int hostfs_page_all(const char *path, const char *after, bool after_dir, HostPageEntry *out, int n, int *total)
{
    char d[600];
    fpath(d, sizeof(d), path);
    DIR *dp = opendir(d);
    if (!dp) return -1;
    HostPage x = { after ? after : "", after_dir, out, n, 0, 0 };
    while (struct dirent *e = readdir(dp)) {
        char full[900];
        struct stat st;
        snprintf(full, sizeof(full), "%s/%s", d, e->d_name);
        if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..") && !stat(full, &st)) {
            hostpage_add(&x, e->d_name, S_ISDIR(st.st_mode), (uint64_t)st.st_size);
        }
    }
    closedir(dp);
    if (total) *total = x.total;
    return x.got;
}
struct RigSetIo : public SetIo {
    int read(const char *, char *, int) override { return -1; }
    int read_at(const char *, uint32_t, void *, int) override { return -1; }
    bool write(const char *, const char *, const void *, int) override { return false; }
    bool exists(const char *) override { return false; }
    bool remove(const char *) override { return false; }
};
SetIo &hostfs_setio(void) { static RigSetIo io; return io; }
bool hostfs_pointer_save(const char *text, int n) { g_pointer_txt.assign(text, n); return true; }   // T358 D13: the settings pointer
bool hostfs_save(const char *dir, const char *name, const void *buf, int len)
{
    if (!strcmp(dir, "/SD/report")) {
        g_rep_text.assign((const char *)buf, len);
        g_rep_name = name;
        g_rep_saves++;
        return true;
    }
    if (!strcmp(name, BOOTSTATE_FILE)) {
        g_state_txt.assign((const char *)buf, len);
        g_state_set = true;
        g_state_saves++;
        return true;
    }
    if (!strcmp(name, "trx64-start.txt") && len > 0) {           // T284: a large core's start hands its config over in the start file
        const char *c = strstr((const char *)buf, "\nconfig=");
        g_started_cfg = "";
        if (c) {
            c += 8;
            g_started_cfg.assign(c, strcspn(c, "\n"));
        }
        return true;
    }
    if (!strcmp(name, "txp.cfg")) {
        g_txp_ack.assign((const char *)buf, len);
        g_txp_ack_set = true;
        return true;
    }
    if (!strcmp(name, MR_FILE)) {
        g_rows.assign((const uint8_t *)buf, (const uint8_t *)buf + len);
        g_rows_saves++;
        return true;
    }
    if (!strcmp(name, MS_FILE)) {
        g_snap.assign((const uint8_t *)buf, (const uint8_t *)buf + len);
        g_snap_saves++;
        return true;
    }
    g_saves++;
    snprintf(g_last_save, sizeof(g_last_save), "%.*s", len < (int)sizeof(g_last_save) - 1 ? len : (int)sizeof(g_last_save) - 1, (const char *)buf);
    return true;                                      // recorded, not written: the tree stays as mktree.py made it
}
bool hostfs_exists(const char *) { return false; }
bool hostfs_save_cache(const char *dir, const char *name, const void *buf, int len, int) { return hostfs_save(dir, name, buf, len); }
// T139: the file layer of delete / copy / move over the same real tree. g_fake_free >= 0 makes every volume report that much room.
static int64_t g_fake_free = -1;
struct RealFo : FoFs {
    static void fp(char *out, size_t n, const char *p) { snprintf(out, n, "%s%s", g_root, p); }
    bool stat(const char *path, FoStat *st)
    {
        char d[700]; fp(d, sizeof(d), path);
        struct stat s;
        if (::stat(d, &s)) return false;
        st->dir = S_ISDIR(s.st_mode);
        st->size = (uint64_t)s.st_size;
        return true;
    }
    int dir_entries(const char *path)
    {
        char d[700]; fp(d, sizeof(d), path);
        DIR *dp = opendir(d);
        if (!dp) return -1;
        int n = 0;
        while (struct dirent *e = readdir(dp)) if (strcmp(e->d_name, ".") && strcmp(e->d_name, "..")) n++;
        closedir(dp);
        return n;
    }
    bool free_bytes(const char *path, uint64_t *b)
    {
        if (g_fake_free >= 0) { *b = (uint64_t)g_fake_free; return true; }
        char d[700]; fp(d, sizeof(d), path);
        struct statvfs v;
        if (statvfs(d, &v)) return false;
        *b = (uint64_t)v.f_bavail * v.f_frsize;
        return true;
    }
    bool same_volume(const char *a, const char *b)
    {
        const char *ea = strchr(a + 1, '/'), *eb = strchr(b + 1, '/');
        size_t la = ea ? (size_t)(ea - a) : strlen(a), lb = eb ? (size_t)(eb - b) : strlen(b);
        return la == lb && !strncasecmp(a, b, la);
    }
    void *open_read(const char *path) { char d[700]; fp(d, sizeof(d), path); return fopen(d, "rb"); }
    void *open_write(const char *path) { char d[700]; fp(d, sizeof(d), path); return fopen(d, "wb"); }
    int read(void *h, void *buf, uint32_t n) { return (int)fread(buf, 1, n, (FILE *)h); }
    bool write(void *h, const void *buf, uint32_t n) { return fwrite(buf, 1, n, (FILE *)h) == n; }
    bool close(void *h) { return fclose((FILE *)h) == 0; }
    bool remove(const char *path)
    {
        char d[700]; fp(d, sizeof(d), path);
        FoStat st;
        if (!stat(path, &st)) return false;
        return st.dir ? rmdir(d) == 0 : unlink(d) == 0;
    }
    bool make_dir(const char *path) { char d[700]; fp(d, sizeof(d), path); return mkdir(d, 0755) == 0 || errno == EEXIST; }
    bool rename(const char *from, const char *to)
    {
        char a[700], b[700]; fp(a, sizeof(a), from); fp(b, sizeof(b), to);
        FoStat st;
        if (stat(to, &st)) return false;                 // the FileManager does not rename over a file either
        return ::rename(a, b) == 0;
    }
};
FoFs *hostfs_fo(void) { static RealFo fo; return &fo; }
// T294: a .cor of the tree as cor_probe reads it (the board's HostCm reads it through FileSource, hostfs.cc)
struct RigCor : CorSource {
    FILE *f = 0;
    uint32_t n = 0;
    explicit RigCor(const char *path)
    {
        char p[600]; fpath(p, sizeof(p), path);
        f = fopen(p, "rb");
        if (f) { fseek(f, 0, SEEK_END); n = (uint32_t)ftell(f); }
    }
    ~RigCor() { if (f) fclose(f); }
    uint32_t size() { return n; }
    bool read(uint32_t off, void *buf, uint32_t len) { return f && fseek(f, (long)off, SEEK_SET) == 0 && fread(buf, 1, len, f) == len; }
};
// Record 6 of a .cor of the tree, as the board's HostCm::record (malloc, null when there is none)
static uint8_t *rig_record(const char *path, uint32_t *n)
{
    RigCor src(path);
    CorInfo ci;
    if (!src.f) return 0;
    cor_result_t r = cor_probe(src, ci);
    if ((r != COR_OK && r != COR_ERR_LARGE) || ci.size[COR_PART_DESC] == 0) return 0;
    uint8_t *rec = (uint8_t *)malloc(ci.size[COR_PART_DESC]);
    if (rec && !src.read(ci.off[COR_PART_DESC], rec, ci.size[COR_PART_DESC])) { free(rec); rec = 0; }
    *n = ci.size[COR_PART_DESC];
    return rec;
}
// T148: the listing of the Cores and ROMs page over the bench's tree; the manifest names of the .cor files the scenario makes (they hold no manifest)
struct BenchCm : CmFs {
    int list(const char *dir, CmEntry *out, int max)
    {
        HostDirEntry *tmp = (HostDirEntry *)malloc(sizeof(HostDirEntry) * (size_t)(max > 0 ? max : 1));      // as the board's HostCm::list (T292 P3): the caller's length
        if (!tmp) return -1;
        int n = hostfs_list(dir, tmp, max, false);
        for (int i = 0; i < n; i++) {
            snprintf(out[i].name, sizeof(out[i].name), "%s", tmp[i].name);
            out[i].dir = tmp[i].dir;
            out[i].size = tmp[i].size64;
            out[i].mtime = 0;
            char d[600], f[700];
            struct stat st;
            fpath(d, sizeof(d), dir);
            snprintf(f, sizeof(f), "%s/%s", d, tmp[i].name);
            if (!tmp[i].dir && !stat(f, &st)) out[i].mtime = (uint32_t)st.st_mtime ? (uint32_t)st.st_mtime : 1;   // T319: the date, as the rig's hostfs_stat gives it
        }
        free(tmp);
        return n;
    }
    // T319: the board's one read (hostfs.cc HostCm::core_read) over the tree: the name as core_name gives it, record 6 parsed once, the file's size and date
    bool core_read(const char *path, CmCoreRead *out)
    {
        char d[600];
        fpath(d, sizeof(d), path);
        struct stat st;
        if (stat(d, &st) || S_ISDIR(st.st_mode)) return false;
        out->size = (uint32_t)st.st_size;
        out->mtime = (uint32_t)st.st_mtime ? (uint32_t)st.st_mtime : 1;
        out->named = core_name(path, out->name, sizeof(out->name));
        if (!out->named) out->name[0] = 0;
        out->roms = false;
        out->shared = true;
        out->store[0] = 0;
        out->rows.n = 0;
        memset(out->share, 0, sizeof(out->share));
        uint32_t n = 0;
        uint8_t *rec = rig_record(path, &n);
        if (rec) cm_read_record(rec, n, out);
        free(rec);
        return true;
    }
    bool core_name(const char *path, char *name, int n)
    {
        const char *b = strrchr(path, '/');
        b = b ? b + 1 : path;
        if (!strcasecmp(b, "c16.cor")) { snprintf(name, n, "Commodore 264 (C16, Plus/4)"); return true; }
        if (!strcasecmp(b, "zx.cor")) { snprintf(name, n, "ZX Spectrum 48K / 128K"); return true; }
        RigCor src(path);                                // T294: a real bundle of the tree (the _wiz tree) names itself, as on the board
        CorInfo ci;
        if (src.f && cor_probe(src, ci) != COR_ERR_IO && ci.name[0]) { snprintf(name, n, "%s", ci.name); return true; }
        return false;
    }
    bool core_roms(const char *path, CmRows *out)
    {
        uint32_t n = 0;
        uint8_t *rec = rig_record(path, &n);
        bool ok = rec && cm_rows_from_record(rec, n, out);
        free(rec);
        return ok;
    }
    bool core_setting(const char *path, const char *key, const char *value, char *store, int scap, char *def, int dcap)
    {
        uint32_t n = 0;
        uint8_t *rec = rig_record(path, &n);
        bool ok = rec && cm_setting_from_record(rec, n, key, value, store, scap, def, dcap);
        free(rec);
        return ok;
    }
};
// T294 D6, D7, D20: host.cfg's [Setup] Wizard and the host's choice items (hostsetup.h). Wizard defaults to none, not due (the bench's menu comes up as
// before); the menu simulator's --first-start makes it new. The one choice item the bench keeps is [Video] System, as hostvideo_board.cc labels it.
bool g_rig_setup_due;
int g_rig_setup_marks;
std::string g_rig_host_system = "PAL 50 Hz";
bool g_rig_app_flash;                                    // T297 D16: [Start] Core program, "SD card" (false) as host.cfg's default
bool hs_app_flash(void) { return g_rig_app_flash; }
bool hs_app_flash_set(bool flash) { g_rig_app_flash = flash; return true; }
bool g_rig_core_check;                                   // T297 D17: [Start] Check the core copy, Off
bool hs_core_check(void) { return g_rig_core_check; }
bool hs_core_check_set(bool on) { g_rig_core_check = on; return true; }
int g_rig_pause = VID_SYNC_PAUSE_DEFAULT, g_rig_confirm = VID_CONFIRM_DEFAULT;     // T395: host.cfg [Video] "Sync pause", "Confirm time"
int hv_sync_pause(void) { return g_rig_pause; }
bool hv_sync_pause_set(int i) { g_rig_pause = i; return true; }
int hv_confirm_time(void) { return g_rig_confirm; }
bool hv_confirm_time_set(int i) { g_rig_confirm = i; return true; }
bool g_rig_joymenu;                                      // T287 D1: [Input] Joystick in menus, Off (false) as host.cfg's default
bool hs_joystick_menu(void) { return g_rig_joymenu; }
bool hs_joystick_menu_set(bool on) { g_rig_joymenu = on; return true; }
static char g_rig_home[160];                         // T403: host.cfg [File Browser] Home directory
const char *hs_home(void) { return g_rig_home; }
bool hs_home_set(const char *p) { snprintf(g_rig_home, sizeof(g_rig_home), "%s", p); return true; }
static char g_rig_romdir[160];                        // T414
const char *hs_romdir(void) { return g_rig_romdir; }
bool hs_romdir_set(const char *p) { snprintf(g_rig_romdir, sizeof(g_rig_romdir), "%s", p); return true; }
int g_rig_led[3];                                        // T385: [LED] LED 1..3, 0 (Auto) as host.cfg's default
int hs_led(int n) { return g_rig_led[n]; }
bool hs_led_set(int n, int v) { g_rig_led[n] = v; return true; }
int g_rig_setup_occ = 1;                                 // T299: the occasion --first-start names (1 new, 2 update: tour.h TO_*)
bool hs_wizard_due(void) { return g_rig_setup_due; }
int hs_wizard_occasion(void) { return g_rig_setup_due ? g_rig_setup_occ : 0; }
bool hs_wizard_mark(void) { g_rig_setup_due = false; g_rig_setup_marks++; return true; }
// T299 D15: the .txu install's mark belongs to host.cfg and the next real start; the rig counts it and leaves its own first-start flag alone (a .txu page of the
// render bench made every later hostui_test_init open the update flow, which took the keys of T271's config page)
int g_rig_update_marks;
bool g_rig_moveq;                                        // T358 D19: the question about the settings, not due in the bench
bool hs_move_ask_due(void) { return g_rig_moveq; }
bool hs_move_ask_done(void) { g_rig_moveq = false; return true; }
bool hs_wizard_mark_update(void) { g_rig_update_marks++; return true; }
bool hs_item_get(const char *section, const char *item, char *out, int cap)
{
    if (strcasecmp(section, "Video") || strcasecmp(item, "System")) return false;
    snprintf(out, cap, "%s", g_rig_host_system.c_str());
    return true;
}
bool hs_item_set(const char *section, const char *item, const char *label)
{
    static const char *const sys[] = { "PAL 50 Hz", "NTSC 60 Hz", "PAL 60 Hz", "NTSC 50 Hz" };
    if (strcasecmp(section, "Video") || strcasecmp(item, "System")) return false;
    for (const char *v : sys) {
        if (!strcasecmp(v, label)) { g_rig_host_system = v; return true; }
    }
    return false;
}
CmFs *hostfs_cm(void) { static BenchCm cm; return &cm; }
bool hostfs_stat(const char *path, uint32_t *size, uint32_t *mtime)
{
    g_stats++;
    char d[600]; fpath(d, sizeof(d), path);
    struct stat st;
    if (stat(d, &st) || S_ISDIR(st.st_mode)) return false;
    *size = (uint32_t)st.st_size;
    *mtime = (uint32_t)st.st_mtime ? (uint32_t)st.st_mtime : 1;
    return true;
}
FileSource::FileSource(const char *path) : file(0), sz(0)
{
    g_opens++;
    char d[600]; fpath(d, sizeof(d), path);
    FILE *f = fopen(d, "rb");
    if (f) { fseek(f, 0, SEEK_END); sz = ftell(f); file = f; }
}
FileSource::~FileSource() { if (file) fclose((FILE *)file); }
bool FileSource::read(uint32_t off, void *buf, uint32_t len)
{
    FILE *f = (FILE *)file;
    if (!f || off > sz || len > sz - off) return false;
    g_bytes_read += len;
    return !fseek(f, off, SEEK_SET) && fread(buf, 1, len, f) == len;
}
// T167: the overlay probe's totals over a run (every report of a progress page is one measurement of the states between its draw tasks)
static int g_ovp_n, g_ovp_bad, g_ovp_states, g_ovp_visits;
static const char *g_ovp_out;             // the bench output directory: the worst state of each overlay run goes there as a PNG
static void png(const char *path, int scale);
static void ovp_note(int bad, int st, int vi) { g_ovp_n++; g_ovp_bad += bad; g_ovp_states += st; g_ovp_visits += vi; }
static int g_page_areas = -1;            // T167 5.9: areas LVGL held when the start page changed to its next step (-1: not seen)
extern int hostui_test_fm_demo(int which, int *areas_unused);
extern int hostui_test_start_bar(int *track_w);
static bool g_stage_all;                 // T164: the staging reports every step of a start (verify .. jump) and records the start bar's fill after each report
static int g_bar_fill[64], g_bar_step[64], g_bar_pct[64], g_bar_n, g_bar_track;
static const char *g_bar_out;            // the bench output directory: pictures of the bar in the middle of the flash write and at the jump
static bool g_stage_progress;            // T167: the staging reports 0..100 % of two steps to the start page, as the real staging does
// T115: the firmware start is recorded, not run
static char g_legacy_path[256];
static int g_legacy_calls;
static bool g_legacy_verify;
static char g_legacy_patch[256];                  // T271: the patch path the last firmware start brought ("" = none)
// T152: with g_legacy_ok the stage succeeds and the jump is recorded - it returns to the bench by an exception (the real one never returns)
static bool g_legacy_ok;
struct JumpReached { };
static int g_jump_calls, g_lock_calls_at_jump;
bool legacy_stage(const char *path, LegacyPlan *, const char **why, core_progress_t cb, void *ctx, bool verify, const char *patch, bool, bool)
{
    snprintf(g_legacy_path, sizeof(g_legacy_path), "%s", path);
    snprintf(g_stage_path, sizeof(g_stage_path), "%s", path);
    snprintf(g_legacy_patch, sizeof(g_legacy_patch), "%s", patch ? patch : "");
    g_legacy_calls++;
    g_stage_calls++;
    g_legacy_verify = verify;
    if (g_stage_all) {                                // T164, T356: every step of a start as a copy reports it (legacy.cc, host_core.cc): the bar's fill after each report
        static const int seq[][2] = { { 0, PROGRESS_NONE }, { 0, 0 }, { 0, 20 }, { 0, 40 }, { 1, 50 }, { 1, 75 }, { 1, 100 }, { 2, 100 }, { 3, PROGRESS_NONE }, { 4, PROGRESS_NONE } };
        g_bar_n = 0;
        for (unsigned i = 0; i < sizeof(seq) / sizeof(seq[0]); i++) {
            const int step = seq[i][0], pct = seq[i][1];
            g_bench_ticks += START_UPDATE_MS / portTICK_PERIOD_MS;   // T297 D7: the panel draws at most every START_UPDATE_MS; one report per due draw
            cb(step, pct, NULL, ctx);
            if (g_bar_n < 64) {
                g_bar_fill[g_bar_n] = hostui_test_start_bar(&g_bar_track);
                g_bar_step[g_bar_n] = step;
                g_bar_pct[g_bar_n++] = pct;
            }
            char pp[600];
            if (g_bar_out && ((step == 1 && pct == 50) || (step == 2) || (step == STEPS - 1))) {
                snprintf(pp, sizeof(pp), "%s/start_bar_s%d_p%d.png", g_bar_out, step, pct); png(pp, 2);
            }
        }
    }
    if (g_stage_progress) {                           // T167: 0..100 % of two steps to the start page
        for (int step = 0; step < 2; step++) {
            for (int pct = 0; pct <= 100; pct += 9) {
                g_bench_ticks += START_UPDATE_MS / portTICK_PERIOD_MS;   // T297 D7: reports START_UPDATE_MS apart, so the page redraws on each
                bool first = step == 0 && pct == 0;
                if (!first) ovp::begin(fb, 180, 130, 600, 270);
                cb(step, step * 50 + pct / 2, NULL, ctx);     // T356: one bar over both steps
                if (!first) {
                    int st, vi, ar;
                    int bad = ovp::end(&st, &vi, 8, &ar);
                    ovp_note(bad, st, vi);
                    if (step == 1 && pct == 0) g_page_areas = ar;
                }
            }
        }
        if (g_ovp_out) {                              // the worst moment of the run, as the person saw it: the PNG that goes with the number
            ovp::Pic saved = ovp::paste_worst(fb);
            char pp[600]; snprintf(pp, sizeof(pp), "%s/overlay_start_worst.png", g_ovp_out); png(pp, 2);
            ovp::paste_back(fb, saved);
        }
    }
    if (g_legacy_ok) {
        *why = NULL;
        return true;
    }
    *why = "bench: no hardware";
    kb_push('x');                                     // "any key returns to the menu"
    return false;
}
// T152 D4/D6: the flash protection before the handover, as the host app sees it (the logic is flashlock.cc's, benched in test_flashlock.cc)
static bool g_prot_on = false, g_lock_fail;      // #499: off: with the setting on every update and restore asks first ("Deactivate once and update?"), the scenarios of the flashes turn it on where it is the topic
static int g_lock_calls, g_lock_off_calls;
bool g_rig_locked;                                  // #499: the chip is locked now (a power cycle of the rig clears it)
int g_rig_unlock_asks;
bool flashprot_is_locked(void) { return g_rig_locked; }
bool flashprot_enabled(void) { return g_prot_on; }
// T53 8.1 D4: the board's reads for tab 1's box: a 50T with a W25Q128; g_rig_board_dna / g_rig_board_serial make the identifiers available (the bench says nothing about a device)
#include "boardinfo.h"
#include "flashregion.h"
bool g_rig_board_dna = true, g_rig_board_serial = true;
void boardinfo_read(BoardRaw *r)
{
    memset(r, 0, sizeof(*r));
    r->caps = fw_host_caps();
    r->jedec_ok = true; r->jedec[0] = 0xEF; r->jedec[1] = 0x40; r->jedec[2] = 0x18;
    r->serial_ok = g_rig_board_serial;
    for (int i = 0; i < 8; i++) { r->serial[i] = (uint8_t)(0x10 + i); }
    r->dna_ok = g_rig_board_dna;
    for (int i = 0; i < 8; i++) { r->dna[i] = (uint8_t)(0xA0 + i); }
}
void flashprot_set(bool on) { g_prot_on = on; }
void flashprot_register(void) { }
void flashprot_status_text(char *out, int n) { snprintf(out, n, "Flash chip ef4018: status registers SR1 %s, SR2 %s now.", g_lock_calls ? "34" : "00", g_lock_calls ? "01" : "00"); }
bool flashprot_before_handover(const char **msg)
{
    if (!g_prot_on) {
        g_lock_off_calls++;
        return true;
    }
    g_lock_calls++;
    if (g_lock_fail) {
        *msg = "the flash status registers do not read back as set";
        kb_push('x');                                 // "any key returns to the menu" (the start screen's error waits for one)
        return false;
    }
    return true;
}
// T152 D11: the power cycle through the ESP32 control module, as the host app sees it (the request itself is espreboot.cc's, board only)
static int g_esp_calls;
static bool g_esp_ok = true;
static uint32_t g_esp_tick;
bool esp_power_cycle(const char **why)
{
    g_esp_calls++;
    g_esp_tick = g_bench_ticks;
    if (!g_esp_ok) {
        *why = "the ESP32 control module did not answer";
        return false;
    }
    return true;
}
// T305: the power off through the same module; counted apart from the power cycle
static int g_esp_off_calls;
bool esp_power_off(const char **why)
{
    g_esp_off_calls++;
    if (!g_esp_ok) {
        *why = "the ESP32 control module did not answer";
        return false;
    }
    return true;
}
// T271 D2: the version the ESP32 module reports; a scenario sets what it answers
static bool g_esp_ver_ok = true;
static uint16_t g_esp_ver_major = 1, g_esp_ver_minor = 14;
bool esp_module_version(uint16_t *major, uint16_t *minor)
{
    *major = g_esp_ver_major;
    *minor = g_esp_ver_minor;
    return g_esp_ver_ok;
}
void bling_led_enable(void) { }
// T290: the fast start is not part of what the render bench shows: no record is armed, a menu start goes on from here
bool legacy_fast_arm(const LegacyPlan &, int, const char **why, core_progress_t, void *) { *why = "render bench"; return false; }
void legacy_fast_clear(void) { }
bool legacy_restage_app(const char *, LegacyPlan *, const char **, core_progress_t, void *, const char *) { return true; }
bool legacy_fast_failed(void) { return false; }
const char *legacy_fast_text(void) { return "none was asked for"; }
bool legacy_fast_oneshot(const LegacyPlan &, const char **why, core_progress_t, void *) { *why = "render bench"; return false; }
void legacy_jump(const LegacyPlan *)
{
    if (g_legacy_ok) {
        g_jump_calls++;
        g_lock_calls_at_jump = g_lock_calls;
        throw JumpReached();
    }
    exit(1);
}
uint32_t core_cycles(void) { return 0; }


// ---- T111: the media the File Browser lists, as fakes (the board half is mediaglue.cc; its real code runs in test_exfatfmt) ----
struct FakeMed { const char *name; bool formattable, ready; uint32_t sectors; MediaType type; const char *label; const char *refuse; int parts; };
static FakeMed g_med[] = {
    { "Flash", false, true, 14 * 2048, MT_FAT12, "", 0, 1 },
    { "SD", true, true, 62333952, MT_FAT32, "SDCARD", 0, 1 },          // 29.7 GiB
    { "Usb0", true, true, 30310400, MT_FAT32, "STICK", 0, 1 },         // 14.4 GiB
};
static void png(const char *path, int scale);
static int g_fmt_calls;                  // formats started: the bench's count of writes
static char g_fmt_name[24];
static int g_fmt_cancel_at_call = -1;    // the bench presses the cancel key at this report of a running format
static bool g_ovp_fmt;                   // T167: the format page is measured while it changes
extern bool hostui_test_fm_key(char *text, int max, int *key_y, int *above_y2, int *box_y2);   // T152 D10
extern void hostui_test_fm_geom(int *scrim, int *box_);          // D11: the page is sized to its lines, so the probe asks where it is
static const char *g_fmt_shot;           // a picture of the progress page at the middle of the format
static const char *g_fmt_out;
static FakeMed *fake(const char *n) { for (auto &m : g_med) if (!strcasecmp(m.name, n)) return &m; return 0; }
bool media_info(const char *name, MediaInfo *mi)
{
    memset(mi, 0, sizeof(*mi));
    snprintf(mi->name, sizeof(mi->name), "%s", name);
    FakeMed *m = fake(name);
    if (!m) return false;
    mi->found = true;
    mi->formattable = m->formattable;
    mi->ready = m->ready;
    mi->sectors = m->sectors;
    mi->sector_size = 512;
    mi->sn.type = m->type;
    snprintf(mi->sn.label, sizeof(mi->sn.label), "%s", m->label);
    mi->sn.parts = m->type == MT_NONE ? 0 : 1;
    mi->sn.mbr = true;
    mi->sn.sectors = m->sectors;
    mi->refuse = m->formattable ? m->refuse : 0;
    return true;
}
bool media_present(const char *name) { FakeMed *m = fake(name); return m && m->ready; }
bool media_free_bytes(const char *, uint64_t *b) { *b = 15000000000ULL; return true; }
// T327 D10: F8 > Format flash drive; the bench counts the formats and can make one fail (the format itself is mediaglue.cc's, board only)
static int g_flashfmt_calls;
static bool g_flashfmt_ok = true;
bool media_reformat_flash(char *why, int n)
{
    g_flashfmt_calls++;
    if (!g_flashfmt_ok) {
        snprintf(why, n, "there is no flash drive");
        return false;
    }
    return true;
}
uint32_t media_free_heap(void) { return 8000000; }
FmtResult media_format(const char *name, FmtProgressCb cb, void *ctx, char *why, int n)
{
    g_fmt_calls++;
    snprintf(g_fmt_name, sizeof(g_fmt_name), "%s", name);
    FakeMed *m = fake(name);
    why[0] = 0;
    uint32_t total = 4u << 20, written = 0;
    int calls = 0;
    auto report = [&](int step) -> bool {
        calls++;
        g_bench_ticks += 40;                              // 200 ms pass between two reports
        if (calls == g_fmt_cancel_at_call) kb_push(KEY_ESCAPE);
        bool probe = calls > 1 && g_ovp_fmt;
        if (probe) { int sc[4], bx[4]; lv_refr_now(NULL); hostui_test_fm_geom(sc, bx); ovp::begin(fb, bx[0], bx[1], bx[2], bx[3]); }
        bool c = cb(ctx, step, written, total) != 0;
        if (probe) { int st, vi; int bad = ovp::end(&st, &vi); ovp_note(bad, st, vi); }
        if (g_fmt_shot && calls == 5) { char pp[600]; snprintf(pp, sizeof(pp), "%s/%s", g_fmt_out, g_fmt_shot); png(pp, 2); }
        return c;
    };
    auto cancelled = [&]() {
        snprintf(why, n, "%s", written ? "cancelled; the medium is blank" : "cancelled before the first write; the medium is as it was");
        if (written) m->type = MT_NONE;
        kb_push('x');                                   // the person leaves the result page
        return FMT_CANCELLED;
    };
    if (report(FST_RELEASE)) return cancelled();
    written = 512;
    if (report(FST_WRITE)) return cancelled();
    while (written < total - (256u << 10)) {
        written += 256u << 10;
        if (report(FST_WRITE)) return cancelled();
    }
    written = total;
    report(FST_SYNC);
    report(FST_VERIFY);
    m->type = MT_EXFAT;
    m->label = "";
    kb_push('x');                                       // the person leaves the result page
    return FMT_OK;
}

extern void hostui_test(int view, int sel, int browse_sel, bool start);
extern uint32_t hostui_test_move(bool full);
extern void hostui_test_init(const char *cfgtext);
extern void hostui_test_view(int v);
extern int hostui_test_canvas_w(void);
extern int hostui_test_canvas_h(void);
extern void hostui_test_mode(int sys, int hdmi);
extern void hostui_test_browse_media(void);
extern uint32_t hostui_test_key(int k);
extern int hostui_test_last_areas(void);
extern int hostui_test_inv_slots(void);
extern uint32_t hostui_test_chips(bool net);
extern void hostui_test_browse_at(const char *path);
extern void hostui_test_browse_keep(const char *path);
extern bool hostui_test_path_font_is_ui(void);
extern int hostui_test_msg_lines(void);
extern int hostui_test_foot_overflow(void);
extern int hostui_test_hint_overflow(void);
extern void hostui_test_web(int kind, int a, int b, const char *path);
extern int hostui_test_dump(char *out, int max);
extern bool hostui_test_startable(int i);
extern int hostui_test_cfg_n(void);
extern const char *hostui_test_cfg_path(int i);
extern int hostui_test_cfg_def(void);
extern void hostui_test_startup(void (*probe)(int step));
extern const char *hostui_test_hint(void);
extern void hostui_test_init_lazy(const char *cfgtext);
extern bool hostui_test_lazy_pass(int nkeys, uint32_t now, uint32_t last_key);
extern void hostui_test_lazy_drain(void);
extern bool hostui_test_lazy_busy(void);
extern const char *hostui_test_start_err(void);
extern bool hostui_test_hint_shown(void);

static void put_be(unsigned char *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static void chunk(FILE *f, const char *t, const unsigned char *d, uint32_t n)
{
    unsigned char h[8]; put_be(h, n); memcpy(h + 4, t, 4); fwrite(h, 1, 8, f);
    if (n) fwrite(d, 1, n, f);
    uLong c = crc32(0, (const Bytef *)t, 4); if (n) c = crc32(c, d, n);
    unsigned char e[4]; put_be(e, c); fwrite(e, 1, 4, f);
}
// The frame as a screen shows it: the 960 x 540 layer, each pixel S x S output pixels, its top left at (x0, y0) of an
// OW x OH output (pix_layer.v: PX_CTRL b5:4 scale, PX_POS); outside the layer the picture below, here black. png(path, 2)
// is the layer at 2 x 2 in its own size (OW = 1920, OH = 1080, x0 = y0 = 0 is the same picture).
static void png_out(const char *path, int scale, int OW, int OH, int x0, int y0)
{
    int W = OW, H = OH;
    unsigned char *raw = (unsigned char *)malloc((size_t)(W * 3 + 1) * H), *p = raw;
    for (int y = 0; y < H; y++) {
        *p++ = 0;
        for (int x = 0; x < W; x++) {
            int lx = x - x0, ly = y - y0;
            if (lx < 0 || ly < 0 || lx >= 960 * scale || ly >= 540 * scale) { *p++ = 0; *p++ = 0; *p++ = 0; continue; }
            uint16_t v = fb[(ly / scale) * 960 + lx / scale];
            unsigned r = (v >> 11) & 31, g = (v >> 5) & 63, b = v & 31;
            *p++ = (r << 3) | (r >> 2); *p++ = (g << 2) | (g >> 4); *p++ = (b << 3) | (b >> 2);   // the layer's bit replication
        }
    }
    uLongf cl = compressBound((W * 3 + 1) * H);
    unsigned char *z = (unsigned char *)malloc(cl);
    compress(z, &cl, raw, (W * 3 + 1) * H);
    FILE *f = fopen(path, "wb");
    fwrite("\x89PNG\r\n\x1a\n", 1, 8, f);
    unsigned char ih[13]; put_be(ih, W); put_be(ih + 4, H); ih[8] = 8; ih[9] = 2; ih[10] = ih[11] = ih[12] = 0;
    chunk(f, "IHDR", ih, 13); chunk(f, "IDAT", z, cl); chunk(f, "IEND", 0, 0);
    fclose(f);
    free(raw); free(z);
}
static void png(const char *path, int scale) { png_out(path, scale, 960 * scale, 540 * scale, 0, 0); }


// Is a 32 x 32 RGB565 picture somewhere in the frame, pixel for pixel (T114)?
static int count_icon(const uint16_t *ic)
{
    int n = 0;
    for (int y = 0; y + 32 <= 540; y++)
        for (int x = 0; x + 32 <= 960; x++) {
            if (fb[y * 960 + x] != ic[0]) continue;
            bool ok = true;
            for (int r = 0; r < 32 && ok; r++) ok = !memcmp(&fb[(y + r) * 960 + x], ic + r * 32, 64);
            if (ok) n++;
        }
    return n;
}
static bool find_icon(const uint16_t *ic) { return count_icon(ic) > 0; }

// T114 icon scale: the picture is found 1:1 (an LVGL zoom would not match pixel for pixel) and the pixels around it, left,
// right and at the corners, are the row's own background: no box wider than the picture.
static bool icon_no_bars(const uint16_t *ic)
{
    for (int y = 1; y + 33 <= 540; y++)
        for (int x = 1; x + 33 <= 960; x++) {
            if (fb[y * 960 + x] != ic[0]) continue;
            bool ok = true;
            for (int r = 0; r < 32 && ok; r++) ok = !memcmp(&fb[(y + r) * 960 + x], ic + r * 32, 64);
            if (!ok) continue;
            uint16_t bg = fb[(y - 1) * 960 + x - 1];
            bool clean = fb[(y + 32) * 960 + x + 32] == bg && fb[(y - 1) * 960 + x + 32] == bg && fb[(y + 32) * 960 + x - 1] == bg;
            for (int r = 0; r < 32; r++) clean = clean && fb[(y + r) * 960 + x - 1] == bg && fb[(y + r) * 960 + x + 32] == bg;
            return clean;
        }
    return false;
}

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

// T152 S8: the ROM loader model behind the host app's link (a scenario sets it); none: the link is absent
static EspLoaderModel *g_esp_model;
EspFlashLink *esp_flash_board_link(void) { return g_esp_model; }

// T163 S3: the bench's FTP store (on the board: the "Network Settings" store, ftpstate_board.cc)
static FtpState g_ftp = { true, FTPSTATE_PORT, false };
FtpState ftp_state_now(void) { return g_ftp; }
static int g_ftp_sets;
void ftp_state_set(bool on) { g_ftp.on = on; g_ftp_sets++; }
// T331 P5 (#436): the bench's NTP switch (on the board: CFG_NETWORK_NTP_EN of the same store, ntpstate_board.cc)
static bool g_ntp = true;
bool ntp_state_now(void) { return g_ntp; }
void ntp_state_set(bool on) { g_ntp = on; }

// ---- T328 UI-2: F5 Download and F8 tab 4 run the real registry client (regclient.cc) on the bench's tree; the network is the folder <tree>_reg ----------------
// An address "https://<host>/<path>" is the file <tree>_reg/<host>/<path> (render/mktree.py writes the registry's index and its .cor files there). The four checks
// of https_gate are the rig's: g_rig_gate_fail names the one that fails (0 none, 1 network, 2 clock, 3 TLS, 4 random generator, 5 random generator
// not in the gateware). A transfer passes the bench's
// clock 40 ms a chunk of 16 KiB, so the page draws its bar between them.
#include "regaccess.h"
#include "regclient.h"
#include "regload.h"
#include "regsetup.h"
#include "https.h"
#include "flashhealth_board.h"
#include "guard.h"
int g_rig_gate_fail;
int g_rig_get_calls;
static bool g_rig_show_test;
bool rs_show_test(void) { return g_rig_show_test; }
bool rs_show_test_set(bool on) { g_rig_show_test = on; return true; }
bool https_gate(HttpsGate *g)
{
    memset(g, 0, sizeof(*g));
    g->network = g_rig_gate_fail != 1;
    g->clock = g_rig_gate_fail != 2;
    g->tls = g_rig_gate_fail != 3;
    g->random = g_rig_gate_fail != 4 && g_rig_gate_fail != 5;
    g->random_fault = g_rig_gate_fail == 4 ? HTTPS_RANDOM_FAILED : g_rig_gate_fail == 5 ? HTTPS_RANDOM_ABSENT : HTTPS_RANDOM_OK;
    static const char *const why[6] = { "", "No network: plug in the Ethernet cable or connect the WiFi (F8, tab 2), then press RETURN.",
                                        "The clock is not set: the time server did not answer. Check the network, then press RETURN.",
                                        "The root certificates did not load. Install the host again, then press RETURN.",
                                        "The random generator failed its health test. Power the board off and on, then press RETURN.",
                                        "No random generator in this host's gateware; update the host" };
    snprintf(g->why, sizeof(g->why), "%s", why[g_rig_gate_fail >= 0 && g_rig_gate_fail <= 5 ? g_rig_gate_fail : 0]);
    return g_rig_gate_fail == 0;
}
static void (*g_rig_chunk)(void);                         // the bench looks at the screen between two chunks of a transfer (T328 D22)
// T239.4.2 D10, D11: https.h's watch (a connection, the body, a poll per chunk) and the kept TLS sessions (none on the bench: run_https.sh tests them)
static https_watch_fn g_rig_watch;
static void *g_rig_watch_ctx;
void https_watch(https_watch_fn fn, void *ctx) { g_rig_watch = fn; g_rig_watch_ctx = ctx; }
int https_sessions_take(const uint8_t *, size_t n) { return n ? -1 : 0; }
int https_sessions_image(uint8_t *out, size_t cap)
{
    static const uint8_t none[44] = { 'T', 'R', 'X', 'T', 'L', 'S', 'S', '1' };
    if (cap < sizeof(none)) return -1;
    memcpy(out, none, sizeof(none));
    return (int)sizeof(none);
}
bool https_sessions_changed(void) { return false; }
bool https_last_resumed(void) { return false; }
uint32_t g_rig_utc = 1797600000;                          // 2026-12-18 13:20 UTC: when the bench's registries are read
uint32_t https_utc(void) { return g_rig_utc; }
static int rig_watch(int what, const char *url, int64_t n)
{
    char host[64] = "";
    const char *h = strncmp(url, "https://", 8) ? url : url + 8;
    snprintf(host, sizeof(host), "%.*s", (int)strcspn(h, "/"), h);
    return g_rig_watch ? g_rig_watch(g_rig_watch_ctx, what, host, n) : 0;
}
// T239.4.2 D13: g_rig_cut_at > 0: the body of the next file the bench serves breaks off at that byte of it, once; a range is answered with 206 from its byte
long g_rig_cut_at;
int https_get_from(const char *url, int64_t from, int64_t *start, https_sink sink, void *ctx, char *why, int whylen)
{
    g_rig_get_calls++;
    if (start) {
        *start = -1;
    }
    if (strncmp(url, "https://", 8)) {
        snprintf(why, (size_t)whylen, "not https");
        return -1;
    }
    if (rig_watch(HTTPS_W_CONNECT, url, 0)) {
        snprintf(why, (size_t)whylen, "Cancelled");
        return -1;
    }
    char p[700];
    snprintf(p, sizeof(p), "%s_reg/%s", g_root, url + 8);
    FILE *f = fopen(p, "rb");
    if (!f) {
        return 404;
    }
    fseek(f, 0, SEEK_END);
    const long size = ftell(f);
    const long at = from > 0 && from < size ? (long)from : 0;
    fseek(f, at, SEEK_SET);
    if (start) {
        *start = at;
    }
    long cut = strstr(url, "/releases/download/index/") ? 0 : g_rig_cut_at;
    if (cut > 0) {
        g_rig_cut_at = 0;
    }
    if (rig_watch(HTTPS_W_BODY, url, size - at)) {
        fclose(f);
        snprintf(why, (size_t)whylen, "Cancelled");
        return -1;
    }
    static uint8_t buf[16384];
    size_t n;
    long pos = at;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) {
        g_bench_ticks += 40;
        if (g_rig_chunk) {
            g_rig_chunk();
        }
        if (rig_watch(HTTPS_W_POLL, url, 0)) {
            fclose(f);
            snprintf(why, (size_t)whylen, "Cancelled");
            return -1;
        }
        if (cut > 0 && pos + (long)n > cut) {                     // the bytes before the break still come
            if (cut > pos) {
                sink(ctx, buf, (size_t)(cut - pos));
            }
            fclose(f);
            snprintf(why, (size_t)whylen, "The transfer from github.com broke off after %ld of %ld bytes", cut, size);
            return -1;
        }
        if (sink(ctx, buf, n)) {
            fclose(f);
            snprintf(why, (size_t)whylen, "stopped");
            return -1;
        }
        pos += (long)n;
    }
    fclose(f);
    return at ? 206 : 200;
}
int https_get(const char *url, https_sink sink, void *ctx, char *why, int whylen) { return https_get_from(url, 0, 0, sink, ctx, why, whylen); }
int https_get_marked(const char *url, const char *mark, char *etag, int ecap, https_sink sink, void *ctx, char *why, int whylen)   // T407 E9: the bench's server names no mark
{
    (void)mark;
    if (etag && ecap > 0) etag[0] = 0;
    return https_get_from(url, 0, 0, sink, ctx, why, whylen);
}
void https_close_all(void) {}                                           // T331 P1: the client's destructor ends the kept connections
// The board's RcEnv (regclient_board.cc BoardEnv) over the bench's tree: the media of its root, the boot menu of the core, the .cor checks of cor.cc.
// g_rig_src_save_fail: the list of sources cannot be stored; g_rig_boot_remove_fail: the boot menu refuses to drop a line.
int g_rig_src_save_fail, g_rig_boot_remove_fail;
bool g_rig_rc_pend;                                 // T407: a row without a read file waits (as the board's core table answers); off: every ask reads
std::set<std::string> g_rig_rc_seen;
int g_rig_rc_reads;
struct RigRcEnv : RcEnv {
    bool cor_row(const char *path, uint32_t size, uint32_t mtime, bool read, RcCor *out)
    {
        char k[700];
        snprintf(k, sizeof(k), "%s%s|%u|%u", g_root, path, (unsigned)size, (unsigned)mtime);
        if (g_rig_rc_pend && !read && !g_rig_rc_seen.count(k)) {
            return false;
        }
        if (g_rig_rc_pend && read) {
            g_rig_rc_reads++;
        }
        g_rig_rc_seen.insert(k);
        return RcEnv::cor_row(path, size, mtime, read, out);
    }
    bool file_date(const char *path, uint64_t *size, uint32_t *mtime)
    {
        char p[700];
        struct stat st;
        snprintf(p, sizeof(p), "%s%s", g_root, path);
        if (stat(p, &st) || S_ISDIR(st.st_mode)) {
            return false;
        }
        *size = (uint64_t)st.st_size;
        *mtime = (uint32_t)st.st_mtime;
        return true;
    }
    FoFs &fs() { return *hostfs_fo(); }
    int fpga_type() { return 2; }
    int media(char out[][RC_MEDIUM_MAX], int max)
    {
        static HostDirEntry e[RC_MEDIA + 4];
        int n = hostfs_list("/", e, RC_MEDIA + 4, false), k = 0;
        for (int i = 0; i < n && k < max; i++) {
            if (e[i].dir && strcasecmp(e[i].name, "Flash") && strlen(e[i].name) < RC_MEDIUM_MAX) {
                snprintf(out[k++], RC_MEDIUM_MAX, "%s", e[i].name);
            }
        }
        return k;
    }
    const BootCfg &boot() { return hc_cfg(); }
    int boot_add(const char *path, char *why, int whylen)
    {
        RigCor src(path);
        static CorInfo ci;
        const cor_result_t r = src.f ? cor_probe(src, ci) : COR_ERR_IO;
        if (r != COR_OK && r != COR_ERR_LARGE) {
            snprintf(why, (size_t)whylen, "%s", cor_result_str(r));
            return 1;
        }
        uint32_t fsz = 0, mtime = 0;
        hostfs_stat(path, &fsz, &mtime);
        const int ar = hc_entry_add(ci.name, path, ci.sha[COR_PART_PARTIAL], ci.file_size, mtime, ci.hdr_digest);
        if (ar != HCR_OK) {
            snprintf(why, (size_t)whylen, "the menu cannot take the name");
            return 1;
        }
        return 0;
    }
    int scan(const char *dir, void (*put)(void *ctx, const RcFile &f), void *ctx)    // T407: as BoardEnv, over the tree
    {
        const int r = hostfs_visit(dir, put, ctx);
        FoStat st;
        return r == -1 && !hostfs_fo()->stat(dir, &st) ? 0 : r;
    }
    int boot_remove(int index) { return g_rig_boot_remove_fail ? 1 : hc_entry_remove(index) == HCR_OK ? 0 : 1; }
    bool cor_info(const char *path, char *version, int vcap, int *hooks)
    {
        RigCor src(path);
        CorInfo ci;
        if (!src.f) {
            return false;
        }
        cor_result_t r = cor_probe(src, ci);
        if (r != COR_OK && r != COR_ERR_LARGE) {
            return false;
        }
        snprintf(version, (size_t)vcap, "%s", ci.version);
        *hooks = 0;
        return true;
    }
    int files(const char *dir, const char *suffix, char out[][RC_FILE_MAX], int max)  // review A5: as BoardEnv, over the tree
    {
        static HostDirEntry e[RC_PARTS];
        const int n = hostfs_list_files(dir, e, max < RC_PARTS ? max : RC_PARTS, suffix);
        for (int i = 0; i < n; i++) snprintf(out[i], RC_FILE_MAX, "%s", e[i].name);
        return n;
    }
    int dirs(const char *path, char out[][RC_ID_MAX], int max)                       // T328 D19: as BoardEnv, over the tree
    {
        static HostDirEntry e[RC_DIRS];
        const int n = hostfs_list(path, e, max < RC_DIRS ? max : RC_DIRS, true);
        int k = 0;
        for (int i = 0; i < n && k < max; i++) {
            if (e[i].dir && strlen(e[i].name) < RC_ID_MAX) {
                snprintf(out[k++], RC_ID_MAX, "%s", e[i].name);
            }
        }
        return n < 0 ? -1 : k;
    }
    bool cor_name(const char *path, char *name, int ncap)
    {
        RigCor src(path);
        CorInfo ci;
        if (!src.f) {
            return false;
        }
        cor_result_t r = cor_probe(src, ci);
        if (r != COR_OK && r != COR_ERR_LARGE) {
            return false;
        }
        snprintf(name, (size_t)ncap, "%s", ci.name);
        return true;
    }
    const char *host_version() { return "0.3.4"; }
    bool show_test() { return g_rig_show_test; }
    bool set_show_test(bool on) { g_rig_show_test = on; return true; }
    int sources_load(char *buf, int cap) { return hostfs_load("/Flash/trx/registries.txt", buf, cap); }
    bool sources_save(const char *text, int n)                 // written into the tree (hostfs_save only records): the next client of this tree reads it
    {
        if (g_rig_src_save_fail) {
            return false;
        }
        char d[700];
        snprintf(d, sizeof(d), "%s/Flash/trx", g_root);
        mkdir(d, 0755);
        snprintf(d, sizeof(d), "%s/Flash/trx/registries.txt", g_root);
        FILE *f = fopen(d, "wb");
        bool ok = f && fwrite(text, 1, (size_t)n, f) == (size_t)n;
        if (f) fclose(f);
        return ok;
    }
};
// The board's client lives from reg_open to reg_close (regaccess_board.cc, regload.cc): a second reg_open while it is open gives the same one, reg_close drops it
// with the app, and the app's free functions answer no more. The bench does the same: reg_close deletes the client, and the thunks below (regload.cc's) call
// the app's functions (rig_regclient.cc) only while one is open. A switch to another tree while one is open makes a new one; the earlier is not deleted (a
// screen may still hold it). g_rig_reg_fail: reg_open fails with the board's line for a registry app that is missing (1) or does not match (2).
static RegClient *g_rig_rc;
static char g_rig_rc_root[sizeof(g_root)];
static int g_rig_reg_opens;                       // the registry client asked for: tab 4 reads its list of sources through it (hc_reg_refresh)
int g_rig_reg_fail;
RegClient *reg_open(char *why, int whylen)
{
    static RigRcEnv env;
    g_rig_reg_opens++;
    if (g_rig_reg_fail) {
        snprintf(why, (size_t)whylen, "%s", g_rig_reg_fail == 1 ? REGLOAD_MISSING : REGLOAD_MISMATCH);
        return 0;
    }
    if (!g_rig_rc || strcmp(g_rig_rc_root, g_root)) {
        g_rig_rc = new RegClient(env);
        snprintf(g_rig_rc_root, sizeof(g_rig_rc_root), "%s", g_root);
    }
    return g_rig_rc;
}
void reg_close(void)
{
    delete g_rig_rc;
    g_rig_rc = 0;
}
const char *rc_result_str_app(int r);
bool rc_home_medium_app(const BootCfg &cfg, char *out, int cap);
bool rc_source_url_app(const char *typed, char *out, int cap, char *name, int ncap);
const char *rc_result_str(int r) { return g_rig_rc ? rc_result_str_app(r) : "the registry app is not loaded"; }
bool rc_home_medium(const BootCfg &cfg, char *out, int cap) { return g_rig_rc && rc_home_medium_app(cfg, out, cap); }
bool rc_source_url(const char *typed, char *out, int cap, char *name, int ncap) { return g_rig_rc && rc_source_url_app(typed, out, cap, name, ncap); }

// ---- T327 S7: the flash drive's page (host_core_fh.cc) on a drive the bench describes: the check (flashhealth.cc needs a FAT volume, the bench has none) is
// this rig's. g_rig_fh: 0 a tidy drive (the three slots, files in one run, no lost cluster), 1 a fragmented one (the application slot split, lost clusters, a
// core larger than the setting), 2 the same without the lost clusters; freeing the lost clusters turns 1 into 2, a compaction (its progress in steps) makes it tidy.
int g_rig_fh;
bool g_rig_fh_copy = true;                          // T327 Q10: a core copy (/legacy/fullcore.*) is on the rig's drive; fh_delete_core_copy removes it and says so only when it was there
bool g_rig_fh_refuse;                               // the rig's drive refuses to remove the core copy (a read-only file)
bool g_rig_fh_torn;                                 // the rig's root directory is torn (a damaged drive: Compact refuses unless a backup waits)
int g_rig_fh_probes;                                // fh_board_find_backup calls: one per read of the backup place
int g_rig_fh_restores;                              // fh_restore calls: Compact took the restore path
bool g_rig_fh_backup;                               // a backup of a cut rewrite waits on the backup place (fh_board_find_backup finds it)
static uint32_t g_rig_app_slot = 512;
uint32_t hs_app_slot(void) { return g_rig_app_slot; }
bool hs_app_slot_set(uint32_t c) { if (c < 256 || c > 1024) return false; g_rig_app_slot = c; return true; }
static uint32_t g_rig_fh_app = 512;
void fh_board_set_app_clusters(uint32_t c) { g_rig_fh_app = c < 64 ? 512 : c; }
const char *g_rig_stage_guard = 0;                     // T327 review 2: set by a bench to say the drive's files are only in DDR2
const char *fh_board_stage_guard(void) { return g_rig_stage_guard; }
uint32_t fh_board_app_clusters(void) { return g_rig_fh_app; }
FhConfig fh_board_config(void) { FhConfig c = FH_DEFAULT_CONFIG; c.app_clusters = g_rig_fh_app; return c; }
bool fh_board_io(FhIo *io) { memset(io, 0, sizeof(*io)); return true; }
struct RigSink : FhSink {
    const char *nm;
    explicit RigSink(const char *n) : nm(n) { }
    const char *where() { return nm; }
    uint64_t capacity() { return 0; }
    bool begin_write() { return true; }
    bool append(const void *, uint32_t) { return true; }
    bool end_write() { return true; }
    bool begin_read() { return false; }
    int read(void *, uint32_t) { return 0; }
    void end_read() { }
    bool discard() { return true; }
};
FhSink *fh_board_sink_ddr2(void) { return new RigSink("DDR2"); }
FhSink *fh_board_sink_medium(char *name, int max) { snprintf(name, (size_t)max, "SD card"); return new RigSink("SD card"); }
const GuardInfo &guard_info(void) { static GuardInfo g; return g; }   // the board's half (guard_board.cc) is not in the bench: no recovery start, no restore image (as tools/menusim/hostsim.cc)
FhSink *fh_board_find_backup(const FhIo &) { g_rig_fh_probes++; return g_rig_fh_backup ? new RigSink("SD card") : 0; }   // T327 review 2: a backup of a cut rewrite only when the bench says so
static uint8_t g_rig_fh_map[3041];
static int g_rig_fh_checks;                       // the drive read: tab 3 reads it when it comes up (hc_fh_invalidate, then the view)
bool fh_check(const FhIo &, const FhConfig &cfg, const FhCoreApp *cores, int ncores, FhHealth *h)
{
    g_rig_fh_checks++;
    memset(h, 0, sizeof(*h));
    const uint32_t total = 3041;
    h->ok = true;
    h->csize = 4096;
    h->total = total;
    uint8_t *m = g_rig_fh_map;
    memset(m, FH_C_FREE, total);
    uint32_t at = 0;
    auto run = [&](uint32_t n, uint8_t c) { for (uint32_t i = 0; i < n && at < total; i++) m[at++] = c; };
    const char *paths[FH_SLOTS] = { FH_PATH_BIT, FH_PATH_APP, FH_PATH_REC };
    const uint32_t want[FH_SLOTS] = { cfg.bit_clusters, cfg.app_clusters, cfg.rec_clusters };
    for (int i = 0; i < FH_SLOTS; i++) {
        h->slot[i].path = paths[i];
        h->slot[i].want = want[i];
        h->slot[i].exists = true;
        h->slot[i].one_run = true;
        h->slot[i].clusters = want[i];
    }
    if (g_rig_fh == 0) {
        run(cfg.bit_clusters, FH_C_BIT); run(cfg.app_clusters, FH_C_APP); run(cfg.rec_clusters, FH_C_REC);
        run(14, FH_C_DIR); run(420, FH_C_FILE);
    } else {
        const uint8_t lost = g_rig_fh == 1 ? FH_C_LOST : FH_C_FREE;
        run(cfg.bit_clusters, FH_C_BIT); run(300, FH_C_APP); run(60, FH_C_FILE); run(90, FH_C_FREE); run(12, lost);
        run(cfg.rec_clusters, FH_C_REC); run(140, FH_C_FILE); run(210, FH_C_APP); run(70, FH_C_FREE); run(8, FH_C_DIR);
        run(160, FH_C_FILE); run(40, FH_C_FREE); run(9, lost); run(150, FH_C_FILE);
        h->slot[FH_SLOT_APP].one_run = false;
        h->slot[FH_SLOT_APP].clusters = 510;
    }
    for (uint32_t i = 0; i < total; i++) {
        switch (m[i]) {
        case FH_C_FREE: h->free_sum++; break;
        case FH_C_LOST: h->lost++; h->used++; break;
        case FH_C_FILE: h->files++; h->used++; h->other_clusters++; break;
        case FH_C_DIR: h->dirs++; h->used++; h->other_clusters++; break;
        default: h->used++; h->slot_clusters++; break;
        }
    }
    uint32_t best = 0, cur = 0, second = 0;
    for (uint32_t i = 0; i <= total; i++) {
        if (i < total && m[i] == FH_C_FREE) {
            cur++;
            continue;
        }
        if (cur) {
            h->free_runs++;
            second = cur > best ? best : (cur > second ? cur : second);
            best = cur > best ? cur : best;
        }
        cur = 0;
    }
    h->largest_free = best;
    h->free_second = second;
    h->walk_exact = true;
    h->lost_freeable = h->lost;
    h->lost_chains = h->lost ? 2 : 0;
    h->slots_ok = h->slot[FH_SLOT_APP].one_run;
    h->need_run = h->slots_ok ? 0 : cfg.app_clusters;
    h->needs_room = !h->slots_ok && best < h->need_run;
    h->compactable = true;
    h->fragmented = best < h->free_sum;
    for (int i = 0; i < ncores; i++) {
        h->over_max = cores[i].clusters > h->over_max ? cores[i].clusters : h->over_max;
        if (cores[i].clusters > cfg.app_clusters && h->over_n < FH_OVER_MAX) {
            h->over[h->over_n++] = cores[i];
        }
    }
    if (g_rig_fh && !h->over_n) {
        static const FhCoreApp big = { "Amiga 1200", 600 };
        h->over[h->over_n++] = big;
        h->over_max = 600;
    }
    if (g_rig_fh_torn) {
        h->damaged = 1; h->torn = 1; h->walk_exact = false; h->compactable = false; h->not_compactable = "Directory damaged. Format or restore a backup";
    }
    h->core_copy = g_rig_fh_copy;
    h->map = m;
    return true;
}
void fh_release(FhHealth *h) { h->map = 0; }
bool fh_free_lost(const FhIo &, FhResult *r)
{
    memset(r, 0, sizeof(*r));
    r->ok = true;
    r->freed = g_rig_fh == 1 ? 21 : 0;
    g_rig_fh = g_rig_fh == 1 ? 2 : g_rig_fh;
    return true;
}
void (*g_rig_fh_tick)(int pct);                        // a bench looks at the screen while Compact runs (the foot of a running job)
bool fh_compact(const FhIo &, FhSink &, fh_progress_t prog, void *pctx, FhResult *r)
{
    memset(r, 0, sizeof(*r));
    for (int pct = 0; pct <= 100; pct += 5) {
        g_bench_ticks += 60;
        if (g_rig_fh_tick) g_rig_fh_tick(pct);
        // as the real code: a stop request is honoured only while the files are backed up (to 40 %), before anything is deleted
        if (prog && prog(pctx, pct, pct < 40 ? "Backing up the flash drive" : FH_PHASE_WRITE) && pct < 40) {
            r->why = "stopped with <- before anything was deleted";
            return false;
        }
    }
    r->ok = true;
    r->files = 23;
    r->largest_before = g_rig_fh ? 90 : 1615;
    g_rig_fh = 0;
    r->largest_after = 1615;
    r->compacted = true;
    return true;
}
int fh_delete_core_copy(const FhIo &) { if (g_rig_fh_refuse) return g_rig_fh_copy ? FH_DEL_REFUSED : FH_DEL_NONE; const bool had = g_rig_fh_copy; g_rig_fh_copy = false; return had ? FH_DEL_REMOVED : FH_DEL_NONE; }
bool fh_restore_due(const FhIo &, FhSink &) { return false; }
bool fh_restore(const FhIo &, FhSink &, fh_progress_t, void *, FhResult *r) { g_rig_fh_restores++; memset(r, 0, sizeof(*r)); r->why = "no backup"; return false; }
// the drive's lock (guardnote.h, flashhealth_board.h): the rig has one task and no FTP server
bool fdrive_try(const char *) { return true; }
void fdrive_take(const char *) { }
void fdrive_give(void) { }
const char *fdrive_holder(void) { return 0; }
const char *fh_board_busy(void) { return 0; }
bool fh_board_try_hold(const char *) { return true; }
void fh_board_release(void) { }

#endif
