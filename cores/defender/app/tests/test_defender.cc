// T282: the Defender's descriptor against the code it describes. The numbers (ID, register offsets, status bit, buffer defaults, picture size) are read from
// cores/defender/rtl/trx/def_regs.vhd and layer2_defender.v, the name from core.toml; a descriptor that disagrees with any of them fails. The start sequence (held, then released
// last) and the ROM image's put_rom (the size check, the chunked write through WBADD, the read-back with the CMOS nibble) run against the register model.
#include <fstream>
#include <sstream>
#include <regex>
#include <map>
#include "check.h"
#include "fakes.h"
#include "boot.h"
#include "cores.h"
#include "defender_regs.h"
#include "pad.h"
#include "ops_glue.h"
extern const CoreDesc defender_desc;           // cores.h lists the shared app's cores; Defender is its own app (cores/defender/app/lib)

static std::string slurp(const std::string &rel)
{
    std::ifstream f(std::string(COREAPP_DIR) + "/../" + rel);
    std::stringstream s;
    s << f.rdbuf();
    return s.str();
}

static bool hasl(const std::string &t, const char *s) { return t.find(s) != std::string::npos; }
static bool has(const std::string &t, const std::string &re) { return std::regex_search(t, std::regex(re)); }

int main()
{
    const CoreDesc &d = defender_desc;
    std::string regs = slurp("cores/defender/rtl/trx/def_regs.vhd");
    std::string toml = slurp("cores/defender/core.toml");
    std::string pixw = slurp("cores/defender/rtl/trx/def_pixw.vhd");
    CHECK(!regs.empty() && !toml.empty() && !pixw.empty());

    // identity: the four bytes of the window, byte 0 first, are what the register block answers at 000-003 ("DEFN" = 0x4E464544)
    CHECK(!memcmp(d.id, "DEFN", 4));
    CHECK(hasl(regs, "id := x\"4E464544\""));
    std::smatch m;
    CHECK(std::regex_search(toml, m, std::regex("\\nname\\s*=\\s*\"([^\"]*)\"")));
    CHECK_STR(d.cor_name, m[1].str().c_str());
    CHECK_STR(d.title, d.cor_name);

    // the register numbers are the ones the block decodes
    // the decode names its offsets by the constants of its generated block (T264 S2, 16#NNN#): the test reads them and compares with the app's offsets
    std::map<std::string, unsigned> r;
    const std::regex cre("constant (R_[A-Z0-9_]+) : integer := 16#([0-9A-Fa-f]+)#;");
    for (std::sregex_iterator it(regs.begin(), regs.end(), cre), e; it != e; ++it) r[(*it)[1].str()] = (unsigned)std::stoul((*it)[2].str(), 0, 16);
    CHECK_EQ(r["R_DEF_MACHINE_CTRL"], (unsigned)DEF_CTRL); CHECK_EQ(r["R_DEF_MACHINE_CFG"], (unsigned)DEF_CFG); CHECK_EQ(r["R_DEF_MACHINE_WBADD"], (unsigned)DEF_WBADD);
    CHECK_EQ(r["R_DEF_MACHINE_STATUS"], (unsigned)DEF_STATUS); CHECK_EQ(r["R_DEF_PADS_PAD1"], (unsigned)DEF_PAD1); CHECK_EQ(r["R_DEF_PADS_PAD2"], (unsigned)DEF_PAD2);
    CHECK_EQ(r["R_DEF_VIDEO_FB_LATEST"], (unsigned)DEF_FB_LATEST); CHECK_EQ(r["R_DEF_VIDEO_FRAME_SEQ"], (unsigned)DEF_FRAME_SEQ);
    CHECK_EQ(r["R_DEF_VIDEO_FB_BASE"], (unsigned)DEF_FB_BASE); CHECK_EQ(r["R_DEF_VIDEO_FB_STRIDE"], (unsigned)DEF_FB_STRIDE);
    // and what each one does in the decode
    CHECK(hasl(regs, "when R_DEF_MACHINE_CTRL => ctrl_r <= wdata")); CHECK(hasl(regs, "when R_DEF_MACHINE_CFG => cfg_r <= wdata")); CHECK(hasl(regs, "when R_DEF_MACHINE_WBADD => wba_r <= wdata"));
    CHECK(hasl(regs, "when R_DEF_MACHINE_STATUS => q <= s_q")); CHECK(hasl(regs, "when R_DEF_PADS_PAD1 => pad1_r(7 downto 0) <= wdata")); CHECK(hasl(regs, "when R_DEF_PADS_PAD2 => pad2_r(7 downto 0) <= wdata"));
    CHECK(hasl(regs, "when R_DEF_VIDEO_FB_LATEST => q <= l_q")); CHECK(hasl(regs, "when R_DEF_VIDEO_FRAME_SEQ => q <= n_q"));
    CHECK(hasl(regs, "when R_DEF_VIDEO_FB_BASE => base_r(7 downto 0) <= wdata")); CHECK(hasl(regs, "when R_DEF_VIDEO_FB_STRIDE => stride_r(7 downto 0) <= wdata"));
    char re[160];
    snprintf(re, sizeof(re), "base_r   : std_logic_vector(31 downto 0) := x\"%08X\"", DEF_FB_ADDR); CHECK(hasl(regs, re));
    snprintf(re, sizeof(re), "stride_r : std_logic_vector(31 downto 0) := x\"%08X\"", DEF_FB_STRIDE_BYTES); CHECK(hasl(regs, re));
    CHECK_EQ(DEF_CTRL_HOLD, 1);
    CHECK_EQ(DEF_ST_HELD, 2);

    // the picture: 304 wide, 240 high, four buffers, scale 3 centred on 1920 x 1080
    CHECK(hasl(pixw, "COLS     : integer := 304")); CHECK(hasl(pixw, "LINES    : integer := 240"));
    CHECK_EQ((int)d.video.w, 304); CHECK_EQ((int)d.video.h, 240);
    CHECK_EQ((int)d.video.scale, 3); CHECK_EQ((int)d.video.nbuf, 4);
    CHECK_EQ(d.video.x0, (1920 - 304 * 3) / 2); CHECK_EQ(d.video.y0, (1080 - 240 * 3) / 2);
    CHECK_EQ(d.video.fb_base, DEF_FB_ADDR); CHECK_EQ(d.video.fb_stride, DEF_FB_STRIDE_BYTES);
    CHECK(d.video.fb_stride >= (uint32_t)(304 * 240 * 2));
    CHECK_EQ(d.video.reg_latest, DEF_FB_LATEST); CHECK_EQ(d.video.reg_seq, DEF_FRAME_SEQ);
    CHECK_EQ(d.video.reg_fb_base, DEF_FB_BASE); CHECK_EQ(d.video.reg_fb_stride, DEF_FB_STRIDE);
    CHECK_EQ(d.freeze.reg_status, DEF_STATUS); CHECK_EQ(d.freeze.mask, DEF_ST_HELD);

    // what the menu has: one ROM, three settings, four tasks, no file type, no medium, no program to choose
    CHECK_EQ(d.nroms, 1); CHECK_EQ(d.nsettings, 3); CHECK_EQ(d.ntasks, 4); CHECK_EQ(d.nfiletypes, 0); CHECK_EQ(d.nmedia, 0);
    CHECK_STR(d.roms[0].names[0], "defender.rom"); CHECK_EQ((int)d.roms[0].sizes[0], (int)DEF_ROM_BYTES); CHECK(d.roms[0].required);
    CHECK(!d.needs_program);
    CHECK(d.pad && d.pad->nbuttons == 12 && d.pad->reg[0] == DEF_PAD1 && d.pad->reg[1] == DEF_PAD2);

    // the hooks: init holds the machine in reset (CTRL b0, then the host's mode reset), release lets it go (CTRL back to 0, last). The boot path itself (it waits for the ROM file) is the shared tests'
    FakeIo io; FakeFs fs;
    CoreCtx c; memset(&c, 0, sizeof(c));
    c.desc = &d; c.io = &io; c.fs = &fs;
    char msg[200];
    CHECK_EQ(d.init(&c, msg, sizeof(msg)), 0);
    CHECK_EQ(io.regs[DEF_CTRL], DEF_CTRL_HOLD);
    CHECK_STR(io.events.back().c_str(), "mode_reset");
    CHECK_EQ(d.release(&c, msg, sizeof(msg)), 0);
    CHECK_EQ(io.regs[DEF_CTRL], 0);
    CHECK_STR(io.events.back().c_str(), "mode_unreset");

    // the ROM image: a file of another size is refused with a message; the right size is written in chunks of 8 KB through WBADD (0, 0x20, 0x40, 0x60, 0x80) and read back, WBADD back at 0
    OpRegistry reg;
    d.register_ops(reg);
    io.rom[0].assign(DEF_CHUNK, 0);
    std::vector<uint8_t> img(DEF_ROM_BYTES);
    for (uint32_t i = 0; i < DEF_ROM_BYTES; i++) img[i] = (uint8_t)(i * 7 + (i >> 8));
    OpResult res; memset(&res, 0, sizeof(res));
    OpIn bad = in_blob("data", img.data(), DEF_ROM_BYTES - 1);
    CHECK(reg.call(&c, "defender.put_rom", &bad, 1, &res) != OPE_OK);
    CHECK(strstr(res.msg, "36864") != 0);
    io.log.clear();
    OpIn good = in_blob("data", img.data(), DEF_ROM_BYTES);
    CHECK_EQ(reg.call(&c, "defender.put_rom", &good, 1, &res), OPE_OK);
    int nw = 0; uint8_t last_wbadd = 0xFF;
    for (auto &w : io.log) if (w.reg == DEF_WBADD) { CHECK_EQ(w.v, (uint8_t)(nw < 5 ? nw * 0x20 : 0)); nw++; last_wbadd = w.v; }
    CHECK_EQ(nw, 6); CHECK_EQ(last_wbadd, 0);
    CHECK(!memcmp(io.rom[0].data(), img.data() + 4 * DEF_CHUNK, 0x1000));   // the last piece (4 KB) is what the aperture holds now
    DONE("test_defender");
}
