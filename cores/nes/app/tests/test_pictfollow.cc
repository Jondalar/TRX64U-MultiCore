// T164 WP16 (S10, S11, S12, Q7, G11-G14 on the application side): the Picture item of a core lists "Default from Host", "Default from EDID" and the resolutions the screen names, with no rate in the choice (T259 D12, T235 D4; the rate is the
// machine's, its System Mode), follows the screen when it changes, and picks the mode in the order core choice > host default > best fit; a mode chosen from the open menu is kept by any key or taken back
// after 8 s. The host is faked: the gateware's request and status (video_apply_gateware, video_gateware_row), the hot-plug line and the EDID that
// the screen answers. The EDIDs are synthetic (a CEA block with the VICs that name the rows), the rows are those of host/hdmi_modes.vh:
// 0 576p50, 1 720p50, 2 1080p50, 6 480p60, 7 720p60, 8 1080p60, 9 800 x 600, 10 1024 x 768, 11 1280 x 1024 (60 Hz).
#include <string>
#include <utility>
#include "check.h"
#include "fakes.h"
#include "test_core.h"
#include "cores.h"
#include "boot.h"
#include "ops_glue.h"
#include "nes_regs.h"
#include "regset.h"
#include "picture.h"
#include "menuctl.h"
#include "keyboard.h"
#include "videomode.h"

// ---- the faked host ------------------------------------------------------------------------------------------------------------------
static std::vector<std::pair<int, int>> g_gw;       // every request the gateware got
static int g_gw_row = 2;                            // the status register's row (the gateware starts in 1080p50)
static bool g_gw_ok = true;
bool video_apply_gateware(int sys, int hdmi)
{
    g_gw.push_back({ sys, hdmi });
    if (g_gw_ok) {
        g_gw_row = video_mode_index(hdmi, sys);
    }
    return g_gw_ok;
}
bool video_gateware_present(void) { return true; }
int video_gateware_row(void) { return g_gw_row; }
void video_apply(int, int) { }

static bool g_attached = true;                      // the hot-plug line
static bool g_answers = true;                       // the screen answers on the DDC lines
static uint32_t g_sig = 1;                          // its signature
static uint8_t g_edid[256];
static int g_edid_len = 0;
static int g_sig_reads = 0, g_edid_reads = 0;
bool video_edid_sig(uint32_t *sig)
{
    g_sig_reads++;
    if (!g_attached) {
        return false;
    }
    *sig = g_sig;
    return true;
}
bool video_read_edid(uint8_t *buf, int max, int *len)
{
    g_edid_reads++;
    *len = 0;
    if (!g_attached || !g_answers) {
        return false;
    }
    memcpy(buf, g_edid, g_edid_len < max ? g_edid_len : max);
    *len = g_edid_len;
    return true;
}

extern const CoreDesc nes_desc;          // cores.h lists the shared app's cores; the NES is its own app (cores/nes/app/lib)
const CoreDesc *const core_table[] = { &nes_desc, 0 };

// ---- synthetic EDIDs -------------------------------------------------------------------------------------------------------------------
static void fix_sum(uint8_t *b)
{
    unsigned t = 0;
    for (int i = 0; i < 127; i++) {
        t += b[i];
    }
    b[127] = (uint8_t)(0x100 - (t & 0xFF));
}

// A television: the CEA video data block names `vics`. VIC 31 1080p50, 19 720p50, 17 576p50, 16 1080p60, 4 720p60, 3 480p60.
static void screen_tv(const uint8_t *vics, int n, uint32_t sig)
{
    static const uint8_t hdr[8] = { 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00 };
    memset(g_edid, 0, sizeof(g_edid));
    memcpy(g_edid, hdr, 8);
    for (int i = 0; i < 8; i++) {
        g_edid[38 + 2 * i] = 0x01;
        g_edid[39 + 2 * i] = 0x01;
    }
    g_edid[126] = 1;
    fix_sum(g_edid);
    uint8_t *x = g_edid + 128;
    x[0] = 0x02;
    x[1] = 0x03;
    int p = 4;
    x[p++] = (uint8_t)((2 << 5) | n);
    for (int i = 0; i < n; i++) {
        x[p++] = vics[i];
    }
    x[2] = (uint8_t)p;
    fix_sum(x);
    g_edid_len = 256;
    g_sig = sig;
    g_attached = true;
    g_answers = true;
}
static void tv50(uint32_t sig = 1) { static const uint8_t v[] = { 31, 19, 17, 16 }; screen_tv(v, 4, sig); }     // rows 2 1 0 8
static void tv50_no1080(uint32_t sig = 2) { static const uint8_t v[] = { 19, 17 }; screen_tv(v, 2, sig); }       // rows 1 0
static void tv60only(uint32_t sig = 3) { static const uint8_t v[] = { 16, 4, 3 }; screen_tv(v, 3, sig); }        // rows 8 7 6
// T235 §5: exactly the six television rows, no PC mode - the same mask as no EDID (EDID_LIST_NONE), yet a screen that named its modes
static void tv_six(uint32_t sig = 6) { static const uint8_t v[] = { 31, 19, 17, 16, 4, 3 }; screen_tv(v, 6, sig); }   // rows 2 1 0 8 7 6
// a PC monitor with no CEA block: 1024 x 768 at 60 Hz in the detailed timing (row 10 only)
static void screen_pc(uint32_t sig = 4)
{
    static const uint8_t hdr[8] = { 0x00, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0x00 };
    memset(g_edid, 0, sizeof(g_edid));
    memcpy(g_edid, hdr, 8);
    for (int i = 0; i < 8; i++) {
        g_edid[38 + 2 * i] = 0x01;
        g_edid[39 + 2 * i] = 0x01;
    }
    uint8_t *d = g_edid + 54;
    int hact = 1024, htot = 1344, vact = 768, vtot = 806, hbl = htot - hact, vbl = vtot - vact;
    long c = 65000000L / 10000;
    d[0] = (uint8_t)(c & 0xFF); d[1] = (uint8_t)(c >> 8);
    d[2] = (uint8_t)(hact & 0xFF); d[3] = (uint8_t)(hbl & 0xFF); d[4] = (uint8_t)(((hact >> 8) << 4) | (hbl >> 8));
    d[5] = (uint8_t)(vact & 0xFF); d[6] = (uint8_t)(vbl & 0xFF); d[7] = (uint8_t)(((vact >> 8) << 4) | (vbl >> 8));
    fix_sum(g_edid);
    g_edid_len = 128;
    g_sig = sig;
    g_attached = true;
    g_answers = true;
}

// a television that also names 1024 x 768 at 60 Hz in the detailed timing of its base block: television rows 2 1 0 8 and the PC row 10
static void screen_tvpc(uint32_t sig = 5)
{
    tv50(sig);
    uint8_t *d = g_edid + 54;
    int hact = 1024, htot = 1344, vact = 768, vtot = 806, hbl = htot - hact, vbl = vtot - vact;
    long c = 65000000L / 10000;
    d[0] = (uint8_t)(c & 0xFF); d[1] = (uint8_t)(c >> 8);
    d[2] = (uint8_t)(hact & 0xFF); d[3] = (uint8_t)(hbl & 0xFF); d[4] = (uint8_t)(((hact >> 8) << 4) | (hbl >> 8));
    d[5] = (uint8_t)(vact & 0xFF); d[6] = (uint8_t)(vbl & 0xFF); d[7] = (uint8_t)(((vact >> 8) << 4) | (vbl >> 8));
    fix_sum(g_edid);
}

// the labels of the Picture item: the two defaults, then the resolutions the screen names (T259 D12)
static std::string list_of(const CoreDesc &d)
{
    int pi = picture_index(&d);
    std::string s;
    for (int v = 0; v < d.settings[pi].nvalues; v++) {
        s += d.settings[pi].values[v];
        s += v + 1 < d.settings[pi].nvalues ? "|" : "";
    }
    return s;
}
#define DEFAULTS "Default from Host|Default from EDID"
#define LIST_TV DEFAULTS "|576p / 480p|1280 x 720|1920 x 1080"      // the television rows of the machine's family: no EDID, a corrupt one, six television names, a 50 Hz screen
// the plain resolution names the host writes into host.cfg
#define H576 "576p / 480p"
#define H720 "1280 x 720"
#define H1080 "1920 x 1080"
// the page's rows after the defaults: their names, "-" for none
static std::string page_rows(const CoreDesc &d)
{
    CoreCtx c; memset(&c, 0, sizeof(c));
    c.desc = &d;
    PictureModes pm;
    picture_modes(&c, &pm);
    std::string s;
    for (int i = pm.ndefault; i < pm.n; i++) {
        s += (s.empty() ? "" : "|") + std::string(pm.row[i].name);
    }
    return s.empty() ? "-" : s;
}

struct Rig {
    FakeIo io; FakeFs fs; PxRec px; CoreDesc ext; Setting items[SETTINGS_MAX + 4]; CoreCtx c; Settings *st; Video *vid;
    const char *why;
    // The screen is whatever the fakes hold when the rig is made: its mask is what the application read (picture_env_read does the same on the board).
    Rig(const CoreDesc *d, FakeFs *shared = 0, int sys = VID_SYS_PAL50)
    {
        if (shared) fs = *shared;
        memset(&c, 0, sizeof(c));
        g_gw_row = 2;
        g_gw_ok = true;
        g_gw.clear();
        PictureEnv env;
        picture_env_read(&env, sys);
        why = picture_extend(d, &ext, items, &env);
        c.desc = &ext; c.io = &io; c.fs = &fs;
        st = new Settings(ext.settings, ext.nsettings, d->store, &fs, "/usb0/cores/x.cfg", 0);
        st->load();
        c.settings = st;
        vid = new Video(d->video, &px, &io);
        c.video = vid;
        c.menu_open = false;
    }
    int pic() const { return picture_index(&ext); }
};

// ---- S10 / T259 D12, T235 D4: the resolutions the screen names, the rate is the machine's ---------------------------------------------------
static void s10_lists()
{
    tv50();
    { Rig r(&nes_desc);
      CHECK_STR(list_of(r.ext).c_str(), LIST_TV);                                    // the resolutions the screen names, each once, no rate in the choice
      CHECK_EQ(r.ext.settings[r.pic()].nvalues, PIC_DEFAULT_ROWS + 3);
      PictureModes pm; picture_modes(&r.c, &pm);
      CHECK(pm.n == PIC_DEFAULT_ROWS + 3 && pm.ndefault == PIC_DEFAULT_ROWS && !pm.no_edid && !pm.fallback);
      CHECK_STR(page_rows(r.ext).c_str(), "576p|1280 x 720|1920 x 1080");            // the one row of 576p / 480p is 576p on a PAL machine
      char hz[20];
      picmodes_refresh_text(&pm, 3, hz, sizeof(hz));                                 // the rate of the row is the machine's: the table row of the PAL family
      CHECK(std::string(hz).rfind("50.", 0) == 0 && std::string(hz).find(" Hz") != std::string::npos);
      char info[160];
      picmodes_info(&pm, info, sizeof(info));
      CHECK_STR(info, "Your screen offers 3 modes. Nothing changes until you pick one. The rate follows the System Mode: PAL 50 Hz.");
    }
    // a 60 Hz machine: the screen names one 60 Hz row (1080p60); the list holds the resolutions of the machine's family
    { Rig r(&nes_desc, 0, VID_SYS_NTSC60);
      CHECK_STR(list_of(r.ext).c_str(), DEFAULTS "|1920 x 1080");
      g_gw_row = 8;                                                                      // the gateware runs 1080p60
      PictureModes pm; picture_modes(&r.c, &pm);
      char hz[20];
      picmodes_refresh_text(&pm, 2, hz, sizeof(hz));
      CHECK(std::string(hz).rfind("59.", 0) == 0 || std::string(hz).rfind("60.", 0) == 0);
    }
    // a screen that names 60 Hz modes only (the photo's screen): the list is its resolutions, the machine keeps its rate; the foot line says so
    tv60only();
    { Rig r(&nes_desc);
      CHECK_STR(list_of(r.ext).c_str(), LIST_TV);
      PictureModes pm; picture_modes(&r.c, &pm);
      char info[160];
      picmodes_info(&pm, info, sizeof(info));
      CHECK(strstr(info, "The rate follows the System Mode: PAL 50 Hz.") != 0);
      picture_start(&r.c, VID_SYS_PAL50, VID_HDMI_1080P);
      CHECK_EQ(g_gw.size(), 1u);                                                        // Default from Host takes the mode the screen names best
      CHECK(g_gw.size() == 1 && g_gw[0] == std::make_pair((int)VID_SYS_NTSC60, (int)VID_HDMI_1080P));
    }
    // a PC monitor: 1024 x 768 is the one resolution; Default from Host takes it (at 60 Hz) for a PAL machine, the foot line names it
    screen_pc();
    { Rig r(&nes_desc);
      CHECK_STR(list_of(r.ext).c_str(), DEFAULTS "|1024 x 768");
      picture_start(&r.c, VID_SYS_PAL50, VID_HDMI_1080P);
      CHECK(g_gw.size() == 1 && g_gw[0] == std::make_pair((int)VID_SYS_NTSC60, (int)VID_HDMI_1024x768));
      g_gw.clear();
      CHECK(r.st->set(r.pic(), PIC_DEFAULT_ROWS));                                       // "1024 x 768"
      regset_apply_setting(&r.c, r.pic());
      CHECK_EQ(g_gw.size(), 0u);                                                        // it is the mode that is up
      PictureModes pm; picture_modes(&r.c, &pm);
      char info[160];
      picmodes_info(&pm, info, sizeof(info));
      CHECK(strstr(info, "1024 x 768 runs at 60 Hz.") != 0);
    }
    // a television that also names the PC mode
    screen_tvpc();
    { Rig r(&nes_desc);
      CHECK_STR(list_of(r.ext).c_str(), LIST_TV "|1024 x 768");
      PictureModes pm; picture_modes(&r.c, &pm);
      char info[160];
      picmodes_info(&pm, info, sizeof(info));
      CHECK_STR(info, "The rate follows the System Mode: PAL 50 Hz. 1024 x 768 runs at 60 Hz.");
    }
    // nothing attached: the television rows
    g_attached = false;
    { Rig r(&nes_desc);
      CHECK_STR(list_of(r.ext).c_str(), LIST_TV);
      PictureModes pm; picture_modes(&r.c, &pm);
      CHECK(pm.no_edid);
      char info[160];
      picmodes_info(&pm, info, sizeof(info));
      CHECK(strstr(info, "did not name its modes") != 0);
    }
    // a corrupt EDID (checksum) is no EDID
    tv50();
    g_edid[127] ^= 0x55;
    { Rig r(&nes_desc);
      CHECK_STR(list_of(r.ext).c_str(), LIST_TV);
      PictureModes pm; picture_modes(&r.c, &pm);
      CHECK(pm.no_edid);
    }
    // T235 §5: a screen that names exactly the six television rows is not "no EDID"
    tv_six();
    { Rig r(&nes_desc);
      CHECK_STR(list_of(r.ext).c_str(), LIST_TV);
      PictureModes pm; picture_modes(&r.c, &pm);
      CHECK(!pm.no_edid);
      char info[160];
      picmodes_info(&pm, info, sizeof(info));
      CHECK(strstr(info, "did not name its modes") == 0 && strstr(info, "Your screen offers 3 modes.") != 0);
    }
    // a stored choice the screen does not name is no value of the list: the default is read (T235 D4)
    tv50();
    { Rig a(&nes_desc);
      CHECK(a.st->set(a.pic(), PIC_DEFAULT_ROWS + 2));                                   // 1920 x 1080
      CHECK(a.fs.text("/usb0/cores/x.cfg").find("Picture=" H1080) != std::string::npos);
      Rig b0(&nes_desc, &a.fs);
      CHECK_EQ(b0.st->value(b0.pic()), PIC_DEFAULT_ROWS + 2);                            // the screen names it: it is taken
      tv50_no1080();
      Rig b(&nes_desc, &a.fs);
      CHECK_EQ(b.st->value(b.pic()), 0);
    }
    // a .cfg of an older release: the plain resolution, and the one with its rate (T235), find the resolution; Picture=Auto reads Default from Host
    { Rig a(&nes_desc);
      a.fs.put_text("/usb0/cores/x.cfg", std::string("[") + nes_desc.store + "]\nPicture=1280 x 720 (50 Hz)\n");
      Rig b(&nes_desc, &a.fs);
      CHECK_STR(b.st->label(b.pic()), H720);
      a.fs.put_text("/usb0/cores/x.cfg", std::string("[") + nes_desc.store + "]\nPicture=Auto\n");
      Rig c(&nes_desc, &a.fs);
      CHECK_EQ(c.st->value(c.pic()), 0);
    }
}

// ---- S12: default and override -----------------------------------------------------------------------------------------------------------
static void s12_precedence()
{
    tv50();                                                                              // rows 0 1 2 8
    // the host's default is a mode the screen does not name: the best fitting one (1080p50), and not the core's wish for 720p
    { Rig r(&nes_desc);                                                                  // the NES alone would ask for 720p (ADR-0057)
      g_gw_row = 0;
      CHECK_EQ(picture_start(&r.c, VID_SYS_PAL50, VID_HDMI_1024x768), VID_HDMI_1080P);
      CHECK(g_gw.size() == 1 && g_gw[0] == std::make_pair((int)VID_SYS_PAL50, (int)VID_HDMI_1080P));
    }
}

// ---- T259 D34: the Console type is the machine's rate, the System Mode follows it (as the C128's and the SuperCPU's), also from the stored value at a start -------
static int last_sys() { return g_gw.empty() ? -1 : g_gw.back().first; }
static void s13_console()
{
    tv_six();                                                                            // the screen names 50 and 60 Hz modes
    Rig r(&nes_desc);
    picture_start(&r.c, VID_SYS_PAL50, VID_HDMI_1080P);
    g_gw.clear();
    CHECK_EQ(ops_set(&r.c, "nes.set_system", 0), 0);                                     // NTSC
    CHECK_EQ(last_sys(), (int)VID_SYS_NTSC60);
    CHECK_EQ(r.io.regs[NES_SYSTEM], 0);
    CHECK_EQ(ops_set(&r.c, "nes.set_system", 1), 0);                                     // PAL
    CHECK_EQ(last_sys(), (int)VID_SYS_PAL50);
    CHECK_EQ(ops_set(&r.c, "nes.set_system", 0), 0);
    CHECK_EQ(ops_set(&r.c, "nes.set_system", 2), 0);                                     // Dendy: 312 lines, 50 Hz
    CHECK_EQ(last_sys(), (int)VID_SYS_PAL50);
    CHECK_EQ(r.io.regs[NES_SYSTEM], 2);
    // the stored value at a start: every setting apply (all = true) runs the op
    r.st->set(0, 0);                                                                     // "Console type" is the first setting: NTSC
    ops_set(&r.c, "nes.set_system", 2);
    g_gw.clear();
    regset_apply(&r.c, true);
    CHECK_EQ(last_sys(), (int)VID_SYS_NTSC60);
}

int main()
{
    s13_console();
    s10_lists();
    s12_precedence();
    DONE("pictfollow");
}
