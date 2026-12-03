// T269 D8 (Alex, 2026-12-03): "USB Mouse" (Off / 1351), the C128's own row of the F5 Input tab. S9: the row is there once, in the input group, on by default, and applies
// mouse.mode; S10: a mouse report reaches POT_X1 / POT_Y1 and POT_MODE b0 while the row is on, port 1's buttons follow; S11: Off writes POT_MODE 0, releases a held button and
// keeps the reports away from the pot lines and the buttons; On brings them back. Happy path (the 1351 backend on the core's registers, the board's pacer replaced by a fake).
#include "check.h"
#include "fakes.h"
#include "cores.h"
#include "engines.h"
#include "mousesink.h"
#include "ops_glue.h"
#include "c128_regs.h"
extern const CoreDesc c128_desc;

struct Pots : MousePots {
    uint8_t joy = 0x1F;
    int pos_calls = 0;
    void position(int16_t, int16_t) { pos_calls++; }
    void buttons(uint8_t j) { joy = j; }
};

// the board's pacer, as a fake: the pot value is the position, a mouse is plugged
struct Lines : MousePotLines {
    bool lines(int16_t x, int16_t y, uint32_t, bool, uint8_t *px, uint8_t *py)
    {
        *px = (uint8_t)x;
        *py = (uint8_t)y;
        return true;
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
    const CoreDesc &d = c128_desc;
    int found = 0, at = -1;
    for (int i = 0; i < d.nsettings; i++) {
        if (!strcmp(d.settings[i].key, "USB Mouse")) { found++; at = i; }
    }
    CHECK_EQ(found, 1);                                                    // S9
    if (at >= 0) {
        const Setting &s = d.settings[at];
        CHECK_EQ(s.nvalues, 2);
        CHECK_STR(s.values[0], "Off");
        CHECK_EQ(s.def, 1);                                                // on: Q4, as Gideon's firmware while a mouse is plugged
        CHECK_STR(s.group, "input");
        CHECK_STR(s.apply, "mouse.mode");
    }
    CHECK(d.mouse && d.mouse->kind == MOUSE_POT1351 && d.mouse->reg_btn == C128_POT_MODE);

    FakeIo io; FakeFs fs; CoreCtx c; memset(&c, 0, sizeof(c));
    c.desc = &d; c.io = &io; c.fs = &fs;
    Pots pots; Lines lines;
    engines_of(&c);                                                        // configures the sink from the descriptor
    mouse_sink_reset();
    mouse_sink_set_pots(&pots);
    mouse_sink_set_lines(&lines);
    mouse_sink_set_enabled(1);

    io.log.clear();
    CHECK(mouse_sink_usb_report(5, -3, 1));                                // right 5, down 3 (Y subtracts), left button
    io.delay_ms(5);
    CHECK(mouse_sink_pace(&c));
    CHECK_EQ(last_write(io, C128_POT_X1), 5);                             // S10
    CHECK_EQ(last_write(io, C128_POT_Y1), 3);
    CHECK_EQ(last_write(io, C128_POT_MODE), 1);
    CHECK_EQ(pots.joy, 0x1F & ~0x10);                                      // the left button is port 1's fire (the host's joystick swap moves it to port 2)

    mouse_sink_set_enabled(0);                                             // S11
    CHECK_EQ(pots.joy, 0x1F);                                              // a held button is released
    io.log.clear();
    io.delay_ms(5);
    mouse_sink_pace(&c);
    CHECK_EQ(last_write(io, C128_POT_MODE), 0);
    CHECK(mouse_sink_usb_report(9, 9, 1));                                 // consumed (the driver's cursor keys never run), applied nowhere
    CHECK_EQ(pots.joy, 0x1F);
    io.delay_ms(5);
    mouse_sink_pace(&c);
    CHECK_EQ(last_write(io, C128_POT_X1), -1);
    CHECK_EQ(last_write(io, C128_POT_MODE), 0);

    mouse_sink_set_enabled(1);
    io.delay_ms(5);
    mouse_sink_pace(&c);
    CHECK_EQ(last_write(io, C128_POT_MODE), 1);
    mouse_sink_set_enabled(1);
    DONE("test_usbmouse");
}
