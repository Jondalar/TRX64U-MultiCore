// The modules host_core.cc calls that live on the board or in the hardware's policy (hostvideo, flashlock, ftpstate), as the host tests see them: recorded calls
// instead of a picture, a flash chip and a settings store. Prototypes as in hostvideo.h, flashlock.h and ftpstate.h (no board headers here).
#include <stdio.h>
#include "host_core.h"
#include "romimport.h"
#include <string.h>

int stub_pic_calls, stub_pic_last = -2, stub_keep_calls, stub_protect = -1, stub_ftp = -1, stub_load_default_calls;
bool stub_pic_ok = true, stub_pending = false, stub_video_moves = false;
int stub_video_sys = -9, stub_video_hdmi = -9;

bool hv_user_set(int hdmi, char *why, int why_n)
{
    stub_pic_calls++;
    stub_pic_last = hdmi;
    if (!stub_pic_ok) {
        snprintf(why, why_n, "the screen does not name it");
        return false;
    }
    return true;
}

bool hv_keep(void)
{
    stub_keep_calls++;
    return stub_pending;
}

bool hv_load_default(int boot_sys, int boot_hdmi)
{
    stub_load_default_calls++;
    stub_video_sys = boot_sys;
    stub_video_hdmi = boot_hdmi;
    return stub_video_moves;
}

void flashprot_set(bool on) { stub_protect = on; }
bool flashprot_is_locked(void) { return false; }
void ftp_state_set(bool on) { stub_ftp = on; }
static bool stub_ntp = true;
bool ntp_state_now(void) { return stub_ntp; }
void ntp_state_set(bool on) { stub_ntp = on; }

// hostvideo.h
#include "hostvideo.h"
#include <string>
#include <vector>
int stub_hv_init_calls, stub_hv_start_calls, stub_hv_tick_calls;
HvState stub_hv_state_data;
const HvState *hv_state(void) { return &stub_hv_state_data; }
void hv_init(const HostVideoIo *) { stub_hv_init_calls++; }
int stub_av_applied = -1;
int stub_avcol_applied = -1;
void hv_av_apply(int on, int col) { stub_av_applied = on; stub_avcol_applied = col; }
int stub_av_core_calls;
extern std::vector<std::string> stub_calls;
int (*hc_apps_state)(void);   // T324 D16: host_core_rows.cc's, which this test does not link
uint32_t (*hc_apps_rev)(void);
void hv_av_core(void) { stub_av_core_calls++; stub_calls.push_back("av_core"); }
void hv_start(bool, int *sys, int *hdmi) { stub_hv_start_calls++; *sys = 0; *hdmi = 1; }
HvEvent hv_tick(void) { stub_hv_tick_calls++; return HV_NONE; }

// ---- the start sequence's modules (legacy.h, flashlock.h): call-recording fakes. legacy_jump does not return on the board; here it throws StubJump. ----
#include "coreboot.h"
#include "legacy.h"
#include <string>
#include <vector>

std::vector<std::string> stub_calls;                 // what the sequence called, in order, with the arguments that matter
bool stub_stage_ok = true, stub_lock_ok = true;
int stub_stage_cb_abort = 0;                         // 1: the progress callback is called at the end of the stage and its answer is honoured (as the real stage does)

struct StubJump { };

bool stub_joymenu;                                   // T287: host.cfg [Input] Joystick in menus as hs_joystick_menu reads it (Off, its default)
static int stub_pause = VID_SYNC_PAUSE_DEFAULT, stub_confirm = VID_CONFIRM_DEFAULT;     // T395
int hv_sync_pause(void) { return stub_pause; }
bool hv_sync_pause_set(int i) { stub_pause = i; return true; }
int hv_confirm_time(void) { return stub_confirm; }
bool hv_confirm_time_set(int i) { stub_confirm = i; return true; }
bool hs_joystick_menu(void) { return stub_joymenu; }
bool hs_joystick_menu_set(bool on) { stub_joymenu = on; return true; }
char stub_home[160];                                 // T403: host.cfg [File Browser] Home directory
const char *hs_home(void) { return stub_home; }
bool hs_home_set(const char *p) { snprintf(stub_home, sizeof(stub_home), "%s", p); return true; }
char stub_romdir[160];                               // T414: host.cfg [ROMs] Folder
const char *hs_romdir(void) { return stub_romdir; }
bool hs_romdir_set(const char *p) { snprintf(stub_romdir, sizeof(stub_romdir), "%s", p); return true; }
static int stub_led[3];                              // T385: [LED] LED 1..3 (0 = Auto)
int hs_led(int n) { return stub_led[n]; }
bool hs_led_set(int n, int v) { stub_led[n] = v; return true; }

bool stub_in_flash = false;                          // T297: what legacy_stage reports
std::string stub_patch_seen;                         // T271: the patch path legacy_stage got ("" = none)
int stub_cor_origin = 0;                             // T290: the manifest origin legacy_stage reports for a .cor (COR_ORIGIN_*)
// T297 D16: host.cfg [Start] Core program as hs_app_flash reads it; true here so the sequences written before D16 (every large core armed) stay as they were
bool stub_app_flash = true;
bool hs_app_flash(void) { return stub_app_flash; }
bool hs_app_flash_set(bool flash) { stub_app_flash = flash; return true; }
bool stub_core_check = false;                        // T297 D17: [Start] Check the core copy
bool hs_core_check(void) { return stub_core_check; }
bool hs_core_check_set(bool on) { stub_core_check = on; return true; }
bool legacy_stage(const char *path, LegacyPlan *p, const char **why, core_progress_t cb, void *ctx, bool verify, const char *patch, bool app_sd, bool check)
{
    stub_patch_seen = patch ? patch : "";
    stub_calls.push_back(std::string("legacy_stage") + (verify ? " verify" : "") + (patch ? " patch" : "") + (app_sd ? " sd" : "") + (check ? " check" : ""));
    memset(p, 0, sizeof(*p));
    snprintf(p->check, sizeof(p->check), "%s", check ? "copy right, 0 wrong reads from the medium" : "");
    p->info.from_cor = !cfw_is_name(path);               // as cfw_probe sets it: a .cfw is no .cor; a .cor carries the manifest's origin
    p->info.cor_origin = p->info.from_cor ? stub_cor_origin : 0;
    p->app_sd = app_sd && p->info.from_cor && !cfw_vendor(p->info) && !patch;   // as legacy_stage decides it (D16)
    p->in_flash = stub_in_flash;                          // T297: 1b (the core is in the flash: the application is not staged) or 1a
    p->app_in_ram = !stub_in_flash;
    p->ms_check = 4000;
    p->ms_read = 9000;
    p->ms_bit = 2500;
    p->ms_app = 1800;
    p->ms_total = stub_in_flash ? 4100 : 14000;
    p->free_run = 500;
    p->cluster = 4096;
    if (cb && cb(STEP_VERIFY, 50, 0, ctx) && stub_stage_cb_abort) {
        *why = CORE_ABORTED;
        return false;
    }
    if (!stub_stage_ok) {
        *why = "cannot read the firmware";
        return false;
    }
    return true;
}

int stub_bling_calls = 0;                              // T290 D4: a core start switches the keyboard LED chain on
void bling_led_enable(void) { stub_bling_calls++; }

// T290: the fast start. The arm and the one-shot are recorded; the one-shot does not return on the board when the power cycle goes out (here: stub_fast_cycle throws StubJump).
// The clear is counted, not recorded, so the sequences of the starts that never had a record stay as they were.
bool stub_fast_arm_ok = true, stub_fast_cycle = false;
int stub_fast_clear_calls = 0;
bool legacy_fast_arm(const LegacyPlan &, int kind, const char **why, core_progress_t, void *)
{
    stub_calls.push_back(kind == 1 ? "fast_arm persistent" : "fast_arm oneshot");
    *why = stub_fast_arm_ok ? "" : "stub: not armed";
    return stub_fast_arm_ok;
}
void legacy_fast_clear(void) { stub_fast_clear_calls++; }
bool stub_restage_ok = true;
bool legacy_restage_app(const char *, LegacyPlan *p, const char **why, core_progress_t, void *, const char *patch)
{
    stub_calls.push_back(std::string("restage") + (patch ? " patch" : ""));
    if (!stub_restage_ok) {
        *why = "stub: cannot read the application";
        return false;
    }
    p->app_in_ram = true;
    return true;
}
bool legacy_fast_failed(void) { return false; }
const char *legacy_fast_text(void) { return "none was asked for"; }
bool legacy_fast_oneshot(const LegacyPlan &, const char **why, core_progress_t, void *)
{
    stub_calls.push_back("fast_oneshot");
    if (stub_fast_cycle) {
        throw StubJump();
    }
    *why = "stub: no power cycle";
    return false;
}

void legacy_jump(const LegacyPlan *)
{
    stub_calls.push_back("legacy_jump");
    throw StubJump();
}

bool flashprot_before_handover(const char **msg)
{
    stub_calls.push_back("lock_flash");
    *msg = stub_lock_ok ? "" : "the status register did not take it";
    return stub_lock_ok;
}

// host_core_wiz.cc names a busy flash drive through host_core_fh.cc (hc_save_failed_text); these benches link neither it nor a drive's lock: nothing holds it
const char *hc_save_failed_text(char *, int, const char *fallback) { return fallback; }

// T360: the web page's start (hostdomain.cc web_op) arms the screen's one-shot config and asks whether a config of that name exists
#include "host_core_cfgov.h"
__attribute__((weak)) bool hc_cfgov_exists(const char *, const char *name) { return name && !strcmp(name, "Demo"); }
char g_stub_wc_path[200], g_stub_wc_name[40];
int g_stub_wc_mode;                                      // what the last web start armed: 0 the auto config, 1 no config at all, 2 a named config
void hc_ui_web_config_none(const char *path) { snprintf(g_stub_wc_path, sizeof(g_stub_wc_path), "%s", path); g_stub_wc_name[0] = 0; g_stub_wc_mode = 1; }
char g_stub_add_path[220];
bool hc_ui_web_add(const char *path, char *msg, int cap)
{
    snprintf(g_stub_add_path, sizeof(g_stub_add_path), "%s", path);
    if (strstr(path, "bad")) {
        snprintf(msg, (size_t)cap, "refused: not a core");
        return false;
    }
    const bool ok = hc_entry_add("Added", path, "hh", 1, 1, 0) == HCR_OK;
    snprintf(msg, (size_t)cap, "Added is in the boot menu");
    return ok;
}
void hc_ui_web_config(const char *path, const char *name) { snprintf(g_stub_wc_path, sizeof(g_stub_wc_path), "%s", path); snprintf(g_stub_wc_name, sizeof(g_stub_wc_name), "%s", name); g_stub_wc_mode = name[0] ? 2 : 0; }
void hc_ui_list_changed(void) {}                       // the web page snapshot's trigger (host_core_ui.cc)

unsigned web_menu_rev(void) { return 0; }                       // webui.cc is not linked here

// romimport.cc's: the folder of dropped ROM files (test_romimport.cc has the real ones)
bool hc_roms_drop_root(const char *path) { return !strcmp(path, "/SD"); }
bool hc_roms_drop_ours(FoFs &, const char *) { return true; }
__attribute__((weak)) void ri_short(const char *path, char *out, int cap, int) { snprintf(out, cap, "%s", path); }      // the ROM folder in the head of Cores and ROMs
