// T356 S1: the one bar of a core's copy (legacy_bar.h) over the calls legacy_stage makes, in the order it makes them: the bitstream read from the SD card in chunks, the
// application read, the bitstream written, the application's slot written (not when it stays on the SD card). The value handed to the screen never falls, the first is 0, the
// last is 100, and the bytes it counts are the reads plus the writes. A .cor (an application on the flash drive), a .cfw (whose application is larger than its bitstream) and an
// own core whose application stays on the SD card.
#include "legacy_bar.h"
#include <stdio.h>
#include <vector>

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

struct Shape {
    const char *name;
    uint32_t bit_len, app_len, stage_len;
    bool app_sd;
};

// what legacy_stage does with a file of `len` bytes: reads of `chunk` bytes (sv_read: the sink gets done + n), writes of 64 KiB (fh_write_slot: done after each)
static void play(const LegacyBar &b, int phase, uint32_t len, uint32_t chunk, std::vector<int> &out)
{
    for (uint32_t done = 0; done < len;) {
        uint32_t n = len - done > chunk ? chunk : len - done;
        done += n;
        out.push_back(b.pct(phase, done));
    }
}

static void run(const Shape &s)
{
    LegacyBar b;
    b.plan(s.bit_len, s.app_len, s.app_sd ? 0 : s.stage_len);
    std::vector<int> v;
    v.push_back(b.pct(LB_READ_BIT, 0));                       // the report that brings the bar up
    play(b, LB_READ_BIT, s.bit_len, 32768, v);
    play(b, LB_READ_APP, s.app_len, 32768, v);
    v.push_back(b.pct(LB_WRITE_BIT, 0));                      // the report at the end of the reads (STEP_STAGE, 0 written)
    play(b, LB_WRITE_BIT, s.bit_len, 65536, v);
    if (!s.app_sd) {
        play(b, LB_WRITE_APP, s.stage_len, 65536, v);
    }
    v.push_back(100);                                         // STEP_STAGE, 100 after the files are written
    int back = 0, out_of_range = 0;
    for (size_t i = 1; i < v.size(); i++) {
        back += v[i] < v[i - 1];
    }
    for (int x : v) {
        out_of_range += x < 0 || x > 100;
    }
    printf("%s: %zu reports, first %d, last %d, %llu bytes counted (reads %llu)\n", s.name, v.size(), v.front(), v.back(), (unsigned long long)b.all,
           (unsigned long long)(b.base[LB_WRITE_BIT]));
    CHECK(v.front() == 0 && v.back() == 100);
    CHECK(back == 0 && out_of_range == 0);
    CHECK(b.pct(s.app_sd ? LB_WRITE_BIT : LB_WRITE_APP, s.app_sd ? s.bit_len : s.stage_len) == 100);    // the last file written is the whole bar
    CHECK(b.all == (uint64_t)s.bit_len + s.app_len + s.bit_len + (s.app_sd ? 0 : s.stage_len));        // each byte read and each byte written once
    CHECK(b.pct(LB_READ_APP, s.app_len) == b.pct(LB_WRITE_BIT, 0));                                     // the end of the reads is where the writes begin
    CHECK(b.pct(LB_WRITE_BIT, s.bit_len) <= b.pct(LB_WRITE_APP, 0) || s.app_sd);
}

int main()
{
    const Shape shapes[] = {
        { "cor, application on the flash drive", 1697841, 1310720, 1310720, false },
        { "cfw (vendor firmware)", 1697841, 3500000, 3500096, false },
        { "own core, application on the SD card", 1697841, 1310720, 1310720, true },
        { "small bitstream, large application", 200000, 3000001, 3000064, false },
    };
    for (const Shape &s : shapes) {
        run(s);
    }
    LegacyBar z;
    z.plan(0, 0, 0);
    CHECK(z.pct(LB_READ_BIT, 0) == 0);                        // nothing to count: 0, not a division by zero
    printf("legacy bar: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
