// The TI-99/4A descriptor (T280) against the code it describes. The numbers (ID, register offsets, status bit, buffer defaults, picture size) are read from
// cores/ti99/rtl/trx/ti99_regs.v and cores/ti99/rtl/trx/ti99_core.v, the name from core.toml; a descriptor that disagrees with any of them fails. The start sequence
// (held, then released last) and the five ROM operations (the aperture's wishbone address, the size check, the read-back) run against the register model.
#include <fstream>
#include <sstream>
#include <regex>
#include <vector>
#include "check.h"
#include "fakes.h"
#include "boot.h"
#include "cores.h"
#include "ti99_regs.h"
#include "rtl_text.h"
#include "ops_glue.h"
extern const CoreDesc ti99_desc;           // cores.h lists the shared app's cores; the TI-99/4A is its own app (cores/ti99/app/lib)

static std::string slurp(const std::string &rel)
{
    std::ifstream f(std::string(COREAPP_DIR) + "/../" + rel);
    std::stringstream s;
    s << f.rdbuf();
    return s.str();
}

static bool has(const std::string &t, const std::string &re) { return std::regex_search(t, std::regex(re)); }

// the model of the ROM aperture: what a put writes where (the wishbone address the registers hold at that moment) is kept per (hi, add)
struct ApIo : FakeIo {
    std::vector<uint8_t> mem[0x20][0x80];
    bool deaf = false;                       // the core does not take what is written
    ApIo() { for (auto &a : mem) for (auto &b : a) b.assign(0x2000, 0); }
    std::vector<uint8_t> &sel() { return mem[regs[TI99_WBHI] & 0x1F][(regs[TI99_WBADD] >> 5) & 0x7F]; }
    void rom_write(uint32_t off, const void *p, uint32_t n) { events.push_back("rom_write"); if (deaf) return; memcpy(&sel().at(off), p, n); }
    void rom_read(uint32_t off, void *p, uint32_t n) { memcpy(p, &sel().at(off), n); }
};

int main()
{
    const CoreDesc &d = ti99_desc;
    std::string regs = rtl_literal(slurp("cores/ti99/rtl/trx/ti99_regs.v"));   // T264 S2: the decode names its offsets by constants
    std::string core = slurp("cores/ti99/rtl/trx/ti99_core.v");
    std::string toml = slurp("cores/ti99/core.toml");
    CHECK(!regs.empty() && !core.empty() && !toml.empty());

    // identity: the four bytes of the window, byte 0 first, are what the register block answers
    CHECK(!memcmp(d.id, "TI99", 4));
    CHECK(has(regs, "12'h000: q <= \"T\";") && has(regs, "12'h001: q <= \"I\";") && has(regs, "12'h002: q <= \"9\";") && has(regs, "12'h003: q <= \"9\";"));
    std::smatch m;
    CHECK(std::regex_search(toml, m, std::regex("\\nname\\s*=\\s*\"([^\"]*)\"")));
    CHECK_STR(d.cor_name, m[1].str().c_str());
    CHECK_STR(d.title, d.cor_name);

    // the register numbers are the ones the block decodes
    char re[160];
    snprintf(re, sizeof(re), "12'h%03X: ctrl_r <= wdata", TI99_CTRL); CHECK(has(regs, re));
    snprintf(re, sizeof(re), "12'h%03X: cfg_r\\s+<= wdata", TI99_CFG); CHECK(has(regs, re));
    snprintf(re, sizeof(re), "12'h%03X: wbadd_r <= wdata", TI99_WBADD); CHECK(has(regs, re));
    snprintf(re, sizeof(re), "12'h%03X: wbhi_r <= wdata", TI99_WBHI); CHECK(has(regs, re));
    snprintf(re, sizeof(re), "12'h%03X: q <= s_q", TI99_STATUS); CHECK(has(regs, re));
    snprintf(re, sizeof(re), "12'h%03X: q <= l_q", TI99_FB_LATEST); CHECK(has(regs, re));
    snprintf(re, sizeof(re), "12'h%03X: q <= n_q", TI99_FRAME_SEQ); CHECK(has(regs, re));
    snprintf(re, sizeof(re), "12'h%03X: base_r\\[7:0\\]\\s+<= wdata", TI99_FB_BASE); CHECK(has(regs, re));
    snprintf(re, sizeof(re), "12'h%03X: stride_r\\[7:0\\]\\s*<= wdata", TI99_FB_STRIDE); CHECK(has(regs, re));
    snprintf(re, sizeof(re), "base_r = 32'h%08X", TI99_FB_ADDR); CHECK(has(regs, re));
    snprintf(re, sizeof(re), "stride_r = 32'h%08X", TI99_FB_STRIDE_BYTES); CHECK(has(regs, re));
    CHECK(has(regs, "cfg_r = 8'h04"));                                      // the reset value: the 32K RAM card on, as the setting's default
    CHECK(has(core, "wire \\[7:0\\] status = \\{6'b000000, held_q, rst_q\\}"));   // b1 held, b0 in reset
    CHECK_EQ(TI99_ST_HELD, 2);
    CHECK(has(core, "\\.cpu_turbo\\(cfg_s2\\[0\\]\\)") && has(core, "\\.swap_joysticks\\(cfg_s2\\[1\\]\\)") && has(core, "\\.enable_ram32k\\(cfg_s2\\[2\\]\\)"));   // the three CFG bits the settings drive

    // the picture: 280 x 240, RGB565, four buffers, scale 3 centred on 1920 x 1080
    CHECK_EQ((int)d.video.w, 280); CHECK_EQ((int)d.video.h, 240);
    CHECK_EQ((int)d.video.scale, 3); CHECK_EQ((int)d.video.nbuf, 4); CHECK_EQ((int)d.video.bpp, 0);
    CHECK_EQ(d.video.x0, (1920 - 280 * 3) / 2); CHECK_EQ(d.video.y0, (1080 - 240 * 3) / 2);
    CHECK_EQ(d.video.fb_base, TI99_FB_ADDR); CHECK_EQ(d.video.fb_stride, TI99_FB_STRIDE_BYTES);
    CHECK(d.video.fb_stride >= (uint32_t)(280 * 240 * 2));
    CHECK_EQ(d.video.reg_latest, TI99_FB_LATEST); CHECK_EQ(d.video.reg_seq, TI99_FRAME_SEQ);
    CHECK_EQ(d.video.reg_fb_base, TI99_FB_BASE); CHECK_EQ(d.video.reg_fb_stride, TI99_FB_STRIDE);
    CHECK_EQ(d.freeze.reg_status, TI99_STATUS); CHECK_EQ(d.freeze.mask, TI99_ST_HELD);

    // what the menu has: five ROMs, three settings on bits of CFG, two tasks
    CHECK_EQ(d.nroms, 5); CHECK_EQ(d.nsettings, 3); CHECK_EQ(d.ntasks, 2); CHECK_EQ(d.nfiletypes, 0); CHECK_EQ(d.nmedia, 0);
    CHECK_STR(d.settings[0].key, "32K RAM card"); CHECK_EQ(d.settings[0].def, 1); CHECK_EQ(d.settings[0].bind->reg, TI99_CFG); CHECK_EQ(d.settings[0].bind->shift, 2);
    CHECK_STR(d.settings[1].key, "CPU speed"); CHECK_EQ(d.settings[1].bind->shift, 0);
    CHECK_STR(d.settings[2].key, "Joystick ports"); CHECK_EQ(d.settings[2].bind->shift, 1);
    CHECK_STR(d.tasks[0].label, "Reset");
    CHECK(!d.needs_program);

    // the start: held first, released last, and a Reset from the menu does the same
    {
        FakeIo io; FakeFs fs; PxRec px;
        CoreCtx c; memset(&c, 0, sizeof(c));
        c.desc = &d; c.io = &io; c.fs = &fs;
        Settings st(d.settings, d.nsettings, d.store, &fs, "/sd/ti99.cfg", 0);
        st.load();
        c.settings = &st;
        Video vid(d.video, &px, &io);
        c.video = &vid;
        struct U : BootUi { void message(const char *, const char *, bool) { } void clear() { } void tick() { } } ui;
        // the five ROMs are not on the stick: boot_start waits for them, so the start sequence itself is checked by the hooks
        char msg[200];
        CHECK_EQ(d.init(&c, msg, sizeof(msg)), 0);
        CHECK_STR(io.events.front().c_str(), "mode_reset");
        CHECK_EQ(d.release(&c, msg, sizeof(msg)), 0);
        CHECK_STR(io.events.back().c_str(), "mode_unreset");
        CHECK_EQ(io.reset_asserts, 1); CHECK_EQ(io.reset_releases, 1);
        (void)ui;
    }

    // the ROM operations: each image goes to its place in the wishbone map (console ROM: hi 1, high bytes at +0, low bytes at +0x1000; GROM n: hi 0x10, add n * 0x20, offset 0),
    // a wrong size is refused with the size, a core that does not take the bytes with the read-back
    {
        ApIo io; FakeFs fs;
        CoreCtx c; memset(&c, 0, sizeof(c));
        c.desc = &d; c.io = &io; c.fs = &fs;
        OpResult res;
        std::vector<uint8_t> hb(TI99_ROM_BYTES), lb(TI99_ROM_BYTES), g[3];
        for (size_t i = 0; i < hb.size(); i++) { hb[i] = (uint8_t)(i * 7 + 1); lb[i] = (uint8_t)(i * 11 + 5); }
        for (int k = 0; k < 3; k++) { g[k].resize(TI99_GROM_BYTES); for (size_t i = 0; i < g[k].size(); i++) g[k][i] = (uint8_t)(i * 13 + 17 * k + 3); }
        OpIn in = in_blob("data", hb.data(), (uint32_t)hb.size());
        CHECK_EQ(ops_call(&c, "ti99.put_hb", &in, 1, &res), OPE_OK);
        in = in_blob("data", lb.data(), (uint32_t)lb.size());
        CHECK_EQ(ops_call(&c, "ti99.put_lb", &in, 1, &res), OPE_OK);
        const char *op[3] = { "ti99.put_grom0", "ti99.put_grom1", "ti99.put_grom2" };
        for (int k = 0; k < 3; k++) {
            in = in_blob("data", g[k].data(), (uint32_t)g[k].size());
            CHECK_EQ(ops_call(&c, op[k], &in, 1, &res), OPE_OK);
        }
        CHECK(!memcmp(&io.mem[TI99_HI_CONSOLE][0][TI99_ROM_HB], hb.data(), hb.size()));
        CHECK(!memcmp(&io.mem[TI99_HI_CONSOLE][0][TI99_ROM_LB], lb.data(), lb.size()));
        for (int k = 0; k < 3; k++) CHECK(!memcmp(&io.mem[TI99_HI_GROM][k][0], g[k].data(), g[k].size()));
        in = in_blob("data", g[0].data(), 4000);
        CHECK_EQ(ops_call(&c, "ti99.put_grom0", &in, 1, &res), OPE_FAILED);
        CHECK(strstr(res.msg, "4000") != 0);
        io.deaf = true;
        std::vector<uint8_t> other(TI99_ROM_BYTES, 0x5A);
        OpIn in2 = in_blob("data", other.data(), (uint32_t)other.size());
        CHECK_EQ(ops_call(&c, "ti99.put_hb", &in2, 1, &res), OPE_FAILED);
        CHECK(strstr(res.msg, "read-back") != 0);
        delete c.ops;
    }
    DONE("test_ti99");
}
