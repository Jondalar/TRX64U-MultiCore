// T305 (docs/specs/T305-power-cycle-power-off-menu.md): Power cycle and Power off of every core app, on the made-up core TEST with a hotkey map.
// S1 F8 System > Actions has the two rows after the ways back; RETURN asks "<action>?", RETURN runs the operation once (media first, then the ESP32 command
// without waiting: 0x13 power cycle, 0x0F power off), ESC returns to the row. S3 both are rows of the Hotkeys page with no key in a fresh map; a learned key
// (T207, pressed) raises the same question when the menu opens. S5 ESC or any other key at the question runs nothing.
#include <string>
#include <strings.h>
#include "check.h"
#include "fakes.h"
#include "test_core.h"
#include "menuctl.h"
#include "hotkeys.h"
#include "power.h"
#include "settings.h"
#include "keyboard.h"

enum { CTRL = 58, KF = 21, KO = 38, KR = 17, KPLUS = 40, KMINUS = 43, KP = 41 };

static int g_sent;
static uint8_t g_cmd;
static int g_timeout = -99;
static int fake_rpc(uint8_t cmd, const uint8_t *, int nargs, uint8_t *, int, int timeout_ms)
{
    g_sent++;
    g_cmd = cmd;
    g_timeout = timeout_ms;
    return nargs == 0 ? 0 : -2;
}

static const HkSpec g_spec = { { CTRL, HK_NONE, { HK_RESTORE, KPLUS, KMINUS, KR, HK_NONE, KP, HK_NONE } }, 0, 0, 0 };

struct MHost : MenuHost {
    void info(int, char *o, int) { o[0] = 0; }
    bool return_to_host(char *m, int n) { snprintf(m, n, "no"); return false; }
};

struct Rig {
    FakeIo io; FakeFs fs; CoreCtx c; Settings *st; CoreDesc d; Setting store[SETTINGS_MAX];
    Rig()
    {
        memset(&c, 0, sizeof(c));
        d = testcore::desc;
        d.hotkeys = &g_spec;
        CHECK(!hk_extend(&d, &d, store));
        c.desc = &d; c.io = &io; c.fs = &fs; c.started = true;
        st = new Settings(d.settings, d.nsettings, d.store, &fs, "/sd/cores/power.cfg", 0);
        st->load();
        c.settings = st;
        hk_apply(&c);
    }
};

int main()
{
    power_attach(fake_rpc);
    Rig g;
    MHost host;
    MenuCtl *m = new MenuCtl(&g.c, &host);
    m->open();
    auto text = [&](int i, int which) { char l[200], r[100], sb[200]; bool act; m->row(i, l, 200, r, 100, &act, sb, 200); return std::string(which == 0 ? l : which == 1 ? r : sb); };
    auto seek = [&](const char *label) { for (int n = 0; n < 30; n++) m->key(KEY_UP); for (int n = 0; n < 60 && text(m->selected(), 0) != label; n++) m->key(KEY_DOWN); CHECK_STR(text(m->selected(), 0).c_str(), label); };

    // ---- S1: the rows of F8 System > Actions, in order: Restart core, Return to host menu, Power cycle, Power off, then Network
    int fa = -1, ft = -1;
    for (int a = 0; a < m->tree().nareas; a++) {
        if (!strcmp(m->tree().a[a].key, "F8")) {
            fa = a;
            ft = 0;
        }
    }
    CHECK(fa >= 0);
    {
        const MenuTab &tb = m->tree().a[fa].tabs[ft];
        int at = -1;
        for (int i = 0; i < tb.count; i++) {
            if (m->tree().e[tb.first + i].kind == EK_POWER_CYCLE) at = i;
        }
        CHECK(at >= 3);
        CHECK_EQ(m->tree().e[tb.first].kind, EK_HEADING);
        CHECK_STR(m->tree().e[tb.first].label, "Actions");
        CHECK_EQ(m->tree().e[tb.first + at - 2].kind, EK_RESTART_CORE);
        CHECK_EQ(m->tree().e[tb.first + at - 1].kind, EK_RETURN_HOST);
        CHECK_STR(m->tree().e[tb.first + at].label, "Power cycle");
        CHECK_EQ(m->tree().e[tb.first + at + 1].kind, EK_POWER_OFF);
        CHECK_STR(m->tree().e[tb.first + at + 1].label, "Power off");
        CHECK_EQ(m->tree().e[tb.first + at + 2].kind, EK_HEADING);
        CHECK_STR(m->tree().e[tb.first + at + 2].label, "Network");
    }
    m->key(KEY_F8);
    CHECK_EQ(m->area(), fa);
    seek("Power cycle");
    CHECK_STR(text(m->selected(), 1).c_str(), "");                               // R5: the name only, no value, no second line
    CHECK_STR(text(m->selected(), 2).c_str(), "");
    // RETURN asks; ESC returns to the row and runs nothing (S5)
    m->key(KEY_RETURN);
    CHECK(m->entering());
    CHECK_STR(text(m->selected(), 0).c_str(), "Power cycle?");
    CHECK_STR(text(m->selected(), 1).c_str(), "RETURN yes   <- no");
    m->key(KEY_ESCAPE);
    CHECK(!m->entering());
    CHECK_EQ(g_sent, 0);
    CHECK_STR(text(m->selected(), 0).c_str(), "Power cycle");
    // S5: any other key at the question runs nothing (the question stays until RETURN or ESC; an F key leaves it)
    m->key(KEY_RETURN);
    m->key('x'); m->key(KEY_DOWN); m->key(KEY_LEFT); m->key(' ');
    CHECK_EQ(g_sent, 0);
    CHECK_STR(text(m->selected(), 0).c_str(), "Power cycle?");
    m->key(KEY_F1);
    CHECK(!m->entering());
    CHECK_EQ(g_sent, 0);
    // RETURN, RETURN: the operation once, the reboot command, no answer waited for
    m->key(KEY_F8);
    seek("Power cycle");
    m->key(KEY_RETURN);
    m->key(KEY_RETURN);
    CHECK_EQ(g_sent, 1);
    CHECK_EQ(g_cmd, POWER_ESP_REBOOT);
    CHECK_EQ(g_timeout, 0);
    CHECK(!m->status_bad() && std::string(m->status()).find("Power cycle sent") != std::string::npos);
    // Power off: the same question, the power-off command
    seek("Power off");
    m->key(KEY_RETURN);
    CHECK_STR(text(m->selected(), 0).c_str(), "Power off?");
    m->key(KEY_ESCAPE);
    CHECK_EQ(g_sent, 1);
    m->key(KEY_RETURN);
    m->key(KEY_RETURN);
    CHECK_EQ(g_sent, 2);
    CHECK_EQ(g_cmd, POWER_ESP_OFF);
    CHECK_EQ(g_timeout, 0);
    CHECK(std::string(m->status()).find("Power off sent") != std::string::npos);

    // ---- S3: a fresh map has no key for them; the Hotkeys page lists both with Off
    CHECK_EQ(hk_current().nsys, HK_NSYS);
    CHECK_EQ(hk_current().sys[HKS_POWER_CYCLE], HK_NONE);
    CHECK_EQ(hk_current().sys[HKS_POWER_OFF], HK_NONE);
    const int ic = g.st->find("Hotkey power cycle"), io = g.st->find("Hotkey power off");
    CHECK(ic >= 0 && io >= 0);
    CHECK_EQ(g.st->value(ic), 0);
    CHECK_EQ(g.st->value(io), 0);
    int pa = -1, pp = -1;
    for (int a = 0; a < m->tree().nareas && pa < 0; a++)
        for (int t = 0; t < m->tree().a[a].ntabs; t++) {
            const MenuTab &tb = m->tree().a[a].tabs[t];
            if (tb.page && tb.count > 0 && m->tree().e[tb.first].kind == EK_SETTING && !strcasecmp(g.d.settings[m->tree().e[tb.first].index].key, HK_KEY_MOD)) { pa = a; pp = tb.parent; break; }
        }
    CHECK(pa >= 0 && pp >= 0);
    static const int fkeys[8] = { KEY_F1, KEY_F2, KEY_F3, KEY_F4, KEY_F5, KEY_F6, KEY_F7, KEY_F8 };
    m->key(fkeys[m->tree().a[pa].key[1] - '1']); m->key('0' + m->tree().a[pa].tabs[pp].n);
    seek("Hotkeys"); m->key(KEY_RETURN);
    CHECK_STR(text(0, 0).c_str(), "Modifier");
    seek("Power cycle");
    CHECK_STR(text(m->selected(), 1).c_str(), "Off");
    seek("Power off");
    CHECK_STR(text(m->selected(), 1).c_str(), "Off");
    // learned by pressing (T207): F for Power cycle, O for Power off, kept in the .cfg
    auto press = [&](int k) { g.io.key(k, true); g.io.delay_ms(20); m->pump(true); };
    auto release = [&](int k) { g.io.key(k, false); g.io.delay_ms(20); m->pump(true); };
    seek("Power cycle"); m->key(KEY_RETURN); CHECK(m->learning()); press(KF); release(KF);
    CHECK(!m->learning());
    seek("Power off"); m->key(KEY_RETURN); CHECK(m->learning()); press(KO); release(KO);
    CHECK_EQ(hk_current().sys[HKS_POWER_CYCLE], KF);
    CHECK_EQ(hk_current().sys[HKS_POWER_OFF], KO);
    CHECK(g.fs.text("/sd/cores/power.cfg").find("Hotkey power cycle=F") != std::string::npos);
    CHECK(g.fs.text("/sd/cores/power.cfg").find("Hotkey power off=O") != std::string::npos);
    // a key another hotkey has is refused, naming it (T207 D2)
    seek("Power off"); m->key(KEY_RETURN); press(KR); release(KR);
    CHECK_EQ(hk_current().sys[HKS_POWER_OFF], KO);
    CHECK(m->status_bad() && std::string(m->status()).find("Reset") != std::string::npos);
    // the core runs, the menu is closed: CTRL + F fires the action, nothing runs, the menu is asked to open with the question
    m->leave();
    HkLoop lp;
    auto fire = [&](int k) {
        uint32_t f = 0;
        g.io.key(CTRL, true); g.io.key(k, true);
        for (int i = 0; i < 5; i++) { g.io.delay_ms(10); f |= lp.poll(&g.c); }
        g.io.key(k, false); g.io.key(CTRL, false);
        for (int i = 0; i < 3; i++) { g.io.delay_ms(10); lp.poll(&g.c); }
        return f;
    };
    uint32_t f = fire(KF);
    CHECK_EQ(f, 1u << (HK_SYS_BIT + HKS_POWER_CYCLE));
    char line[64];
    CHECK(lp.perform(&g.c, f, line, sizeof(line)));
    CHECK_EQ(g.c.want_ask, EK_POWER_CYCLE);
    CHECK_EQ(g_sent, 2);
    m->open();                                                                      // the loop opens the menu (run.cc): F8 System, the row selected, its question up
    CHECK_EQ(g.c.want_ask, 0);
    CHECK_EQ(m->area(), fa);
    CHECK(m->entering());
    CHECK_STR(text(m->selected(), 0).c_str(), "Power cycle?");
    m->key('x');                                                                    // S5
    CHECK_EQ(g_sent, 2);
    m->key(KEY_ESCAPE);
    CHECK_EQ(g_sent, 2);
    CHECK_STR(text(m->selected(), 0).c_str(), "Power cycle");
    m->leave();
    f = fire(KO);
    CHECK_EQ(f, 1u << (HK_SYS_BIT + HKS_POWER_OFF));
    CHECK(lp.perform(&g.c, f, line, sizeof(line)));
    m->open();
    CHECK_STR(text(m->selected(), 0).c_str(), "Power off?");
    m->key(KEY_RETURN);
    CHECK_EQ(g_sent, 3);
    CHECK_EQ(g_cmd, POWER_ESP_OFF);
    // the keys are hidden from the core while the modifier is held, as every hotkey's (the host's mask registers)
    {
        uint8_t r[11];
        hk_regs(hk_current(), r);
        uint64_t mk = 0;
        for (int i = 0; i < 8; i++) mk |= (uint64_t)r[2 + i] << (8 * i);
        CHECK(((mk >> KF) & 1) && ((mk >> KO) & 1));
    }
    DONE("test_power");
}
