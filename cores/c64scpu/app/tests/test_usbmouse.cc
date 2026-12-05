// T269 D8, D10 (Alex, 2026-12-03): "USB Mouse" (1351 Port 1 / 1351 Port 2 / Off), the C64SCPU's row (the same as the C128's, R4) of the F5 Input tab, independent of "Joystick ports". S9: the row is there once,
// in the input group, three values, default Port 1, applies mouse.mode; S10: a mouse report reaches POT_X1 / POT_Y1 and POT_MODE (b0 on, b1 port 2, b2 left button, b3 right button)
// while the row is on, and the host's joystick 1 gets nothing; S11: Port 2 sets b1; S12: Off writes POT_MODE 0, drops a held button and keeps the reports away from the pot lines
// and the POT_MODE buttons; Port 1 / Port 2 bring them back. Happy path (the 1351 backend on the core's registers, the board's pacer replaced by a fake).
#include "check.h"
#include "fakes.h"
#include "cores.h"
#include "engines.h"
#include "mousesink.h"
#include "ops_glue.h"
#include "c64scpu_regs.h"
extern const CoreDesc c64scpu_desc;

struct Pots : MousePots {
    uint8_t joy = 0x1F;
    int pos_calls = 0;
    int btn_calls = 0;
    void position(int16_t, int16_t) { pos_calls++; }
    void buttons(uint8_t j) { joy = j; btn_calls++; }
};

// the board's pacer, as a fake: the pot value is the position, a mouse is plugged
struct Lines : MousePotLines {
    bool plugged = true;
    bool lines(int16_t x, int16_t y, uint32_t, bool, uint8_t *px, uint8_t *py)
    {
        *px = (uint8_t)x;
        *py = (uint8_t)y;
        return plugged;
    }
};

static int last_write(FakeIo &io, uint32_t reg)
{
    int v = -1;
    for (auto &w : io.log) if (w.reg == reg) v = w.v;
    return v;
}

int main()
{
    const CoreDesc &d = c64scpu_desc;
    int found = 0, at = -1;
    for (int i = 0; i < d.nsettings; i++) {
        if (!strcmp(d.settings[i].key, "USB Mouse")) { found++; at = i; }
    }
    CHECK_EQ(found, 1);                                                    // S9
    if (at >= 0) {
        const Setting &s = d.settings[at];
        CHECK_EQ(s.nvalues, 3);
        CHECK_STR(s.values[0], "1351 Port 1");
        CHECK_STR(s.values[1], "1351 Port 2");
        CHECK_STR(s.values[2], "Off");
        CHECK_EQ(s.def, 0);                                                // on, port 1: Q4, as Gideon's firmware while a mouse is plugged
        CHECK_STR(s.group, "input");
        CHECK_STR(s.apply, "mouse.mode");
    }
    CHECK(d.mouse && d.mouse->kind == MOUSE_POT1351 && d.mouse->reg_btn == SCPU_POT_MODE);

    // T269 D11 (Alex via the #146 tester, 2026-12-05): the core's own "Mouse Sensitivity" (operation mouse.sens), default 1; applying the default writes sensitivity 1 to config key 0x5D
    int sf = 0, sat = -1;
    for (int i = 0; i < d.nsettings; i++) {
        if (!strcmp(d.settings[i].key, "Mouse Sensitivity")) { sf++; sat = i; }
    }
    CHECK_EQ(sf, 1);
    if (sat >= 0) {
        const Setting &s = d.settings[sat];
        CHECK_EQ(s.nvalues, 16);
        CHECK_EQ(s.base, 1);
        CHECK_EQ(s.def, 0);
        CHECK_STR(s.values[s.def], "1");
        CHECK_STR(s.group, "input");
        CHECK_STR(s.apply, "mouse.sens");
    }

    FakeIo io; FakeFs fs; CoreCtx c; memset(&c, 0, sizeof(c));
    c.desc = &d; c.io = &io; c.fs = &fs;
    Pots pots; Lines lines;
    engines_of(&c);                                                        // configures the sink from the descriptor
    mouse_sink_reset();
    mouse_sink_set_pots(&pots);
    mouse_sink_set_lines(&lines);
    mouse_sink_set_enabled(0);                                             // Port 1

    io.log.clear();
    CHECK(mouse_sink_usb_report(5, -3, 1));                                // right 5, down 3 (Y subtracts), left button
    io.delay_ms(5);
    CHECK(mouse_sink_pace(&c));
    CHECK_EQ(last_write(io, SCPU_POT_X1), 5);                             // S10
    CHECK_EQ(last_write(io, SCPU_POT_Y1), 3);
    CHECK_EQ(last_write(io, SCPU_POT_MODE), 1 | 4);                        // on, port 1, left
    CHECK_EQ(pots.btn_calls, 0);                                           // the host's joystick 1 gets nothing

    CHECK(mouse_sink_usb_report(0, 0, 3));                                 // left and right
    io.delay_ms(5);
    mouse_sink_pace(&c);
    CHECK_EQ(last_write(io, SCPU_POT_MODE), 1 | 4 | 8);
    CHECK(mouse_sink_usb_report(0, 0, 0));
    io.delay_ms(5);
    mouse_sink_pace(&c);
    CHECK_EQ(last_write(io, SCPU_POT_MODE), 1);

    mouse_sink_set_enabled(1);                                             // S11: Port 2
    CHECK(mouse_sink_usb_report(0, 0, 2));                                 // right
    io.delay_ms(5);
    mouse_sink_pace(&c);
    CHECK_EQ(last_write(io, SCPU_POT_MODE), 1 | 2 | 8);

    mouse_sink_set_enabled(2);                                             // S12: Off
    io.log.clear();
    io.delay_ms(5);
    mouse_sink_pace(&c);
    CHECK_EQ(last_write(io, SCPU_POT_MODE), 0);                            // the held button is gone with it
    CHECK(mouse_sink_usb_report(9, 9, 1));                                 // consumed (the driver's cursor keys never run), applied nowhere
    io.delay_ms(5);
    mouse_sink_pace(&c);
    CHECK_EQ(last_write(io, SCPU_POT_X1), -1);
    CHECK_EQ(last_write(io, SCPU_POT_MODE), 0);
    CHECK_EQ(pots.btn_calls, 0);

    CHECK(mouse_sink_usb_report(0, 0, 1));                                 // a button held, then the mouse is unplugged and plugged again with no report between
    mouse_sink_set_enabled(0);
    lines.plugged = false;
    io.delay_ms(5);
    mouse_sink_pace(&c);
    CHECK_EQ(last_write(io, SCPU_POT_MODE), 0);
    lines.plugged = true;
    io.delay_ms(5);
    mouse_sink_pace(&c);
    CHECK_EQ(last_write(io, SCPU_POT_MODE), 1);                            // back on, no button held
    if (sat >= 0) {                                                        // the default through the operation (what regset_apply_setting does: value + base)
        mouse_sink_set_sensitivity(8);
        CHECK_EQ(ops_set(&c, d.settings[sat].apply, d.settings[sat].def + d.settings[sat].base), 0);
        int v = -1;
        CHECK(mouse_sink_scaling(0x5D, &v));
        CHECK_EQ(v, 1);
    }
    DONE("test_usbmouse");
}
