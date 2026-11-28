// T257 D6: the C128's register list is data in its record (cores/c128/app/desc.toml [[report_reg]], section 9). The board makes the descriptor from the record, so the list of the
// record is the one the bug report reads: R0-R37, the VDC's status and its selected register, page E, one byte each, in order - and nothing else of the window.
// (test_descgen.cc holds the compiled-in list equal to it.)
//
//   test_c128_report APP_DIR      the directory of gen_bundle.py's app/ (index_app_c128.txt, <id>.bin)
#include <string>
#include <vector>
#include <map>
#include <fstream>
#include <sstream>
#include "check.h"
#include "cores.h"
#include "fakes.h"
#include "desc_check.h"
#include "descrec.h"
#include "corereport.h"

extern const CoreDesc c128_desc;
const CoreDesc *const core_table[] = { &c128_desc, 0 };

typedef std::vector<uint8_t> Bytes;

// the 64 KiB register window of the core: a read goes to the byte the offset names, every offset read is kept
struct WinIo : FakeIo {
    std::map<uint32_t, uint8_t> win;
    std::vector<uint32_t> seen;
    uint8_t rd(uint32_t reg) { seen.push_back(reg); auto it = win.find(reg); return it == win.end() ? 0 : it->second; }
};

static Bytes slurp(const std::string &p)
{
    std::ifstream f(p.c_str(), std::ios::binary);
    std::stringstream s;
    s << f.rdbuf();
    std::string t = s.str();
    return Bytes(t.begin(), t.end());
}

static bool has(const std::string &s, const char *part) { return s.find(part) != std::string::npos; }

static char g_out[200000];

int main(int argc, char **argv)
{
    CHECK(argc == 2);
    const std::string dir = argv[1];
    std::ifstream idx((dir + "/index_app_c128.txt").c_str());
    std::string line;
    CHECK(std::getline(idx, line) && line.find(' ') != std::string::npos);
    const std::string id = line.substr(0, line.find(' '));
    Bytes rec = slurp(dir + "/" + id + ".bin");
    CHECK(rec.size() > DESCREC_HEADER_V6);

    uint8_t *exact = new uint8_t[rec.size()];                       // the record in a buffer of exactly its size, kept: the names point into it
    memcpy(exact, rec.data(), rec.size());
    DescRecord *d = new DescRecord;
    char why[240];
    CHECK_EQ(descrec_parse(exact, (uint32_t)rec.size(), d, why, sizeof(why)), 0);
    CHECK(d->has_core && d->sec != 0);
    CHECK_EQ(d->sec->nreport_regs, 40);
    for (int i = 0; i < 40; i++) {
        CHECK(d->sec->report_regs[i].reg == 0xE100 + i && d->sec->report_regs[i].bytes == 1);
    }
    CHECK_STR(d->sec->report_regs[0].name, "VDC R0 horizontal total");
    CHECK_STR(d->sec->report_regs[4].name, "VDC R4 vertical total");
    CHECK_STR(d->sec->report_regs[39].name, "VDC selected register");

    // the descriptor as the board makes it from the record: the record's list, not the C table's; with no list of the code behind it, the report still has all 40
    DescCode hooks;
    memset(&hooks, 0, sizeof(hooks));
    hooks.init = c128_desc.init; hooks.release = c128_desc.release; hooks.warm_reset = c128_desc.warm_reset; hooks.cold_start = c128_desc.cold_start;
    hooks.media_flush = c128_desc.media_flush; hooks.media_pending = c128_desc.media_pending; hooks.register_ops = c128_desc.register_ops;
    hooks.rom_key = c128_desc.rom_key; hooks.mount_slots = c128_desc.mount_slots;
    for (int i = 0; i < c128_desc.nroms && i < ROMS_MAX; i++) {
        hooks.rom_check[i] = c128_desc.roms[i].check;
    }
    if (c128_desc.rawkeys) {
        hooks.rawkeys_held = c128_desc.rawkeys->held;
    }
    CoreDesc cd;
    CHECK_EQ(descrec_core(d, &hooks, &cd, why, sizeof(why)), 0);
    CHECK(cd.report_regs == d->sec->report_regs && cd.nreport_regs == 40);
    CHECK(!desc_check(&cd));

    WinIo io;
    for (int i = 0; i < 40; i++) {
        io.win[0xE100 + i] = (uint8_t)(0x80 + i);
    }
    io.win[0xE000] = 0x77;                                          // a byte of the window that no entry names
    CoreCtx c;
    memset(&c, 0, sizeof(c));
    FakeFs fs;
    c.desc = &cd; c.io = &io; c.fs = &fs;
    std::string t(g_out, core_report_build(&c, 0, false, "", 0, g_out, sizeof(g_out)));
    CHECK(has(t, "VDC R4 vertical total") && has(t, "$E104 = $84"));
    CHECK(has(t, "VDC R25 horizontal smooth scroll, mode") && has(t, "$E119 = $99"));
    CHECK(has(t, "VDC status") && has(t, "$E126 = $A6"));
    CHECK(has(t, "VDC selected register") && has(t, "$E127 = $A7"));
    CHECK(!has(t, "This core declares no register list"));
    int named = 0;
    for (uint32_t o : io.seen) {
        named += o >= 0xE100 && o < 0xE128;
        CHECK(o != 0xE000);                                         // nothing but the 40 bytes of the list is read from page E
    }
    CHECK(named == 40);
    delete c.ops;
    DONE("c128_report");
}
