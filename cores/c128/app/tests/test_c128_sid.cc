// T308 (c128): the reDIP block's rows (SID model, SID 2, SID 2 model, the two filter curves with their base and offset rows, CIA model): one write per choice into page E, block sid;
// the presets' pairs equal resid8_filter.h's; 6581 Custom takes the two rows' values; the SID 2 bit mapping (D5); each SID's model bit (D8); the .cfg round trip and the start's writes (S5).
#include "check.h"
#include "fakes.h"
#include "cores.h"
#include "ops_glue.h"
#include "regset.h"
#include "c128_regs.h"
#include "resid8_filter.h"
extern const CoreDesc c128_desc;

struct T {
    FakeIo io; FakeFs fs; PxRec px;
    CoreCtx c;
    Settings *st;
    Video *vid;
    T(const CoreDesc &d)
    {
        memset(&c, 0, sizeof(c));
        c.desc = &d; c.io = &io; c.fs = &fs;
        st = new Settings(d.settings, d.nsettings, d.store, &fs, "/sd/cores/c128.cfg", 0);
        st->load();
        c.settings = st;
        vid = new Video(d.video, &px, &io);
        c.video = vid;
    }
    // the row's value is set (the value shown: for a range row base + index), applied through its operation
    void put(const char *key, int value)
    {
        int i = st->find(key);
        CHECK(i >= 0);
        st->set(i, value - st->item(i).base);
        regset_apply_setting(&c, i);
    }
    int reg(uint32_t r) { return io.rd(r); }
    int base(int n) { uint32_t r = n == 1 ? C128_SID_F1_BASE : C128_SID_F2_BASE; return reg(r) | (reg(r + 1) << 8); }
    int offset(int n)
    {
        uint32_t r = n == 1 ? C128_SID_F1_OFFSET : C128_SID_F2_OFFSET;
        int v = reg(r) | ((reg(r + 1) & 7) << 8);
        return v >= 1024 ? v - 2048 : v;
    }
};

static int count_writes(FakeIo &io, uint32_t reg)
{
    int n = 0;
    for (auto &w : io.log) n += w.reg == reg;
    return n;
}

int main()
{
    const CoreDesc &d = c128_desc;
    T t(d);
    // the rows are there, live, in the audio group (CIA model without one), with trx64u's choices
    const char *keys[] = { "SID model", "SID 2", "SID 2 model", "SID 1 Filter Curve", "SID 1 6581 Base", "SID 1 6581 Offset", "SID 2 Filter Curve", "SID 2 6581 Base", "SID 2 6581 Offset", "CIA model" };
    for (const char *k : keys) {
        int i = t.st->find(k);
        CHECK(i >= 0);
        if (i < 0) continue;
        CHECK_EQ(t.st->item(i).when, WHEN_LIVE);
        CHECK(!strcmp(k, "CIA model") ? t.st->item(i).group == 0 : (t.st->item(i).group && !strcmp(t.st->item(i).group, "audio")));
    }
    // D8: SID 2's model, next to the row SID 2, with the choices of SID model
    {
        int i = t.st->find("SID 2 model");
        CHECK(i >= 0);
        if (i >= 0) {
            CHECK_STR(t.st->item(i).label, "reDIP:SID 2 model");
            CHECK_EQ(t.st->item(i).nvalues, 2);
            CHECK_STR(t.st->item(i).values[0], "6581");
            CHECK_STR(t.st->item(i).values[1], "8580");
            CHECK_EQ(i, t.st->find("SID 2") + 1);
        }
    }
    CHECK_EQ(t.st->item(t.st->find("SID 1 Filter Curve")).nvalues, 7);
    CHECK_STR(t.st->item(t.st->find("SID 1 Filter Curve")).values[6], "6581 Custom");
    CHECK_EQ(t.st->item(t.st->find("SID 1 6581 Base")).nvalues, 512);
    CHECK_EQ(t.st->item(t.st->find("SID 1 6581 Offset")).nvalues, 2048);
    CHECK_EQ(t.st->item(t.st->find("SID 1 6581 Offset")).base, -1024);

    // model and CIA: one write per choice
    t.put("SID model", 1); CHECK_EQ(t.reg(C128_SID_MODEL), 1);
    t.put("SID model", 0); CHECK_EQ(t.reg(C128_SID_MODEL), 0);
    // D8: SID 2's model is b1 of the same register; each row keeps the other SID's bit (the register is written as a whole byte)
    t.put("SID 2 model", 1); CHECK_EQ(t.reg(C128_SID_MODEL), 2);       // SID 2 8580, SID 1 stays 6581
    t.put("SID model", 1);   CHECK_EQ(t.reg(C128_SID_MODEL), 3);       // SID 1 8580, SID 2 stays 8580
    t.put("SID 2 model", 0); CHECK_EQ(t.reg(C128_SID_MODEL), 1);       // SID 2 6581, SID 1 stays 8580
    t.put("SID model", 0);   CHECK_EQ(t.reg(C128_SID_MODEL), 0);
    t.put("CIA model", 0); CHECK_EQ(t.reg(C128_SID_CIA), 0);
    t.put("CIA model", 1); CHECK_EQ(t.reg(C128_SID_CIA), 1);
    // SID 2 (D5): Off 0, Stereo dual+pan 3, Stereo (mono until used) dual+pan+auto 7, Stereo (hard) dual only 1
    const int want_sid2[4] = { 0, 3, 7, 1 };
    for (int v = 0; v < 4; v++) { t.put("SID 2", v); CHECK_EQ(t.reg(C128_SID_SID2), want_sid2[v]); }

    // the presets: the pair of resid8_filter.h, for both SIDs; "Chip model" and "Follin" are the reset pair
    for (int n = 1; n <= 2; n++) {
        char k[40]; snprintf(k, sizeof(k), "SID %d Filter Curve", n);
        for (int v = 0; v < 6; v++) {
            size_t before = t.io.log.size();
            t.put(k, v);
            CHECK_EQ(t.base(n), resid8_presets[v].base);
            CHECK_EQ(t.offset(n), resid8_presets[v].offset);
            CHECK(t.io.log.size() > before);
        }
    }
    // Custom takes the two rows' values; the rows alone change nothing while a preset is chosen... they write the preset's pair back
    t.put("SID 1 Filter Curve", 6);
    t.put("SID 1 6581 Base", 300);
    t.put("SID 1 6581 Offset", -500);
    CHECK_EQ(t.base(1), 300); CHECK_EQ(t.offset(1), -500);
    t.put("SID 1 6581 Base", 511); t.put("SID 1 6581 Offset", 1023);
    CHECK_EQ(t.base(1), 511); CHECK_EQ(t.offset(1), 1023);
    t.put("SID 1 6581 Base", 0); t.put("SID 1 6581 Offset", -1024);
    CHECK_EQ(t.base(1), 0); CHECK_EQ(t.offset(1), -1024);
    t.put("SID 2 Filter Curve", 6);
    t.put("SID 2 6581 Base", 123); t.put("SID 2 6581 Offset", 77);
    CHECK_EQ(t.base(2), 123); CHECK_EQ(t.offset(2), 77);
    CHECK_EQ(t.base(1), 0);                                              // SID 1 is not touched by SID 2's rows
    t.put("SID 2 Filter Curve", 2);                                      // a preset wins over the rows
    CHECK_EQ(t.base(2), resid8_presets[2].base); CHECK_EQ(t.offset(2), resid8_presets[2].offset);

    // defaults: Chip model, base 245, offset -780, SID 2 stereo (mono until used), CIA 8521, 6581
    {
        T f(d);
        CHECK_EQ(f.st->value(f.st->find("SID 1 Filter Curve")), 0);
        CHECK_EQ(f.st->value(f.st->find("SID 1 6581 Base")), 245);
        CHECK_EQ(f.st->value(f.st->find("SID 1 6581 Offset")) + f.st->item(f.st->find("SID 1 6581 Offset")).base, -780);   // value() is the index
        CHECK_EQ(f.st->value(f.st->find("SID 2")), 2);
        CHECK_EQ(f.st->value(f.st->find("CIA model")), 1);
        CHECK_EQ(f.st->value(f.st->find("SID model")), 0);
        CHECK_EQ(f.st->value(f.st->find("SID 2 model")), 0);           // D8: 6581
    }

    // S5: the .cfg keeps the rows, a new session reads them back and the start's regset_apply writes them
    t.put("SID model", 1); t.put("SID 2 model", 1); t.put("SID 2", 1); t.put("CIA model", 0);
    t.put("SID 1 Filter Curve", 6); t.put("SID 1 6581 Base", 321); t.put("SID 1 6581 Offset", -222);
    t.put("SID 2 Filter Curve", 3);
    CHECK(t.fs.text("/sd/cores/c128.cfg").find("SID model=8580") != std::string::npos);
    CHECK(t.fs.text("/sd/cores/c128.cfg").find("SID 2 Filter Curve=6581 Average") != std::string::npos);
    CHECK(t.fs.text("/sd/cores/c128.cfg").find("SID 2 model=8580") != std::string::npos);
    Settings st2(d.settings, d.nsettings, d.store, &t.fs, "/sd/cores/c128.cfg", 0);
    st2.load();
    CHECK_EQ(st2.value(st2.find("SID 1 6581 Offset")) - 1024, -222);   // the index; the row's base is -1024
    CoreCtx c2 = t.c; c2.settings = &st2;
    FakeIo io2; c2.io = &io2;
    regset_apply(&c2, true);
    CHECK_EQ(st2.value(st2.find("SID 2 model")), 1);
    CHECK_EQ(io2.rd(C128_SID_MODEL), 3);                               // both 8580 (D8: b1 SID 2)
    CHECK_EQ(io2.rd(C128_SID_SID2), 3);
    CHECK_EQ(io2.rd(C128_SID_CIA), 0);
    CHECK_EQ(io2.rd(C128_SID_F1_BASE) | (io2.rd(C128_SID_F1_BASE + 1) << 8), 321);
    CHECK_EQ((io2.rd(C128_SID_F1_OFFSET) | (io2.rd(C128_SID_F1_OFFSET + 1) << 8)) - 2048, -222);   // -222 as 11 bit two's complement is 1826
    CHECK_EQ(io2.rd(C128_SID_F2_BASE) | (io2.rd(C128_SID_F2_BASE + 1) << 8), resid8_presets[3].base);
    CHECK(count_writes(io2, C128_SID_F1_BASE) >= 1);
    // D8: a new session with SID 1 back on 6581 starts with SID 2 alone on 8580
    t.put("SID model", 0);
    Settings st3(d.settings, d.nsettings, d.store, &t.fs, "/sd/cores/c128.cfg", 0);
    st3.load();
    CoreCtx c3 = t.c; c3.settings = &st3;
    FakeIo io3; c3.io = &io3;
    regset_apply(&c3, true);
    CHECK_EQ(io3.rd(C128_SID_MODEL), 2);
    DONE("test_c128_sid");
}
