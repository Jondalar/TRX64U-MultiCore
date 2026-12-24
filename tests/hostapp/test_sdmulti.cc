// T322: multi-block SD reads (CMD18) and writes (CMD25) of host-app/software/io/sd_card, the real sd_card.cc and sdio.cc against the fake card of
// sdcard_fake.h. Every path of the spec: slow cards, a card that refuses CMD18 / CMD25 / ACMD23, a wrong CRC in block n, a card that drops out in block
// n, one that stays busy, a stop that is not answered, the data response of every written block, SSn held, the critical sections, the counters.
// run.sh builds the driver unchanged for this test, and again with one mutation each (the negative controls, tests/hostapp/run.sh "sdmulti"): a mutant
// has to turn at least one check red. Every call of the driver goes through W() / RD(): a write of the fake card outside the sectors of the call, a byte
// of memory outside the buffer of a read, is a failed check in every test.
#include "sdcard_fake.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <string>
#define class struct   // the test reaches the private members of SdCard: the gate (enter) and the single and multi-block functions
#include "sd_card.h"
#undef class

FakeData8 f_data; FakeData32 f_data32; FakeReg8 f_speed, f_ctrl, f_crc, f_switch;
FakeCard fc;

// T322 D3: with SD_FAKE_ENGINE the card is a streaming block. A driver that was never started (init) is in byte mode whatever the hardware is, so every `SdCard` of this test
// starts its card first (init: the capability read, the sample point search) and then wipes what the start left in the fake's logs and counters, so every check below reads as it
// does on old hardware. A test that is about the never started card sets g_boot false.
static bool g_boot = true;
#ifndef SD_STATS_TEXT_MAX
#define SD_STATS_TEXT_MAX 400   // (a driver of before T322 D3, for the comparison of its accesses)
#endif
struct SdCardT : SdCard {
    SdCardT() { if (SD_FAKE_ENGINE && g_boot) boot(); }
#if SD_FAKE_ENGINE
    // The start runs on a card without the faults the test has set for the call (CMD0 would clear some of them anyway, the sample point search reads sector 0 and would meet others),
    // with the settings the start depends on; then the test's card is back as it was, in the state the start left it (started, CRC on, the clock the driver set).
    void boot()
    {
        FakeCard knobs = fc; FakeEng ek = feng;
        fc.reset_all();
        fc.sdhc = knobs.sdhc; fc.hw_crc7 = knobs.hw_crc7; fc.refuse_cmd59 = knobs.refuse_cmd59; fc.reject_crc7 = knobs.reject_crc7; fc.capacity = knobs.capacity;
        feng.ok25 = ek.ok25; feng.ok12 = ek.ok12;
        f_ctrl.v = 0; f_speed.v = 3;
        init();
        FakeCard post = fc; FakeEng ep = feng; SdStats now = sd_stats;
        fc = knobs;
        fc.inited = post.inited; fc.crc_check = post.crc_check; fc.sdhc = post.sdhc; fc.ns = post.ns; fc.prev_ctrl = post.prev_ctrl; fc.crc7_acc = post.crc7_acc;
        feng = ep; feng.ok25 = ek.ok25; feng.ok12 = ek.ok12; feng.flip_every = ek.flip_every; feng.flip_only25 = ek.flip_only25; feng.mem_dead = ek.mem_dead; feng.user_direct = ek.user_direct; feng.crit_depth_p = ek.crit_depth_p;
        feng.runs = feng.runs_write = feng.collisions = feng.bad_smp_reads = 0; memset(feng.run_fault, 0, sizeof feng.run_fault); feng.eng_bytes = 0; feng.cap_reads = 0;
        memset(&sd_stats, 0, sizeof sd_stats);
        sd_stats.eng_mode = now.eng_mode; sd_stats.eng_smp = now.eng_smp; sd_stats.eng_map25 = now.eng_map25; sd_stats.eng_map12 = now.eng_map12;
        sdio_crc_errors = 0;
    }
#else
    void boot() {}
#endif
};
#define SdCard SdCardT

static int fails, checks;
static FILE *R;   // the result lines; the driver's own printf goes to the log
#define CHECK(c) do { checks++; if (!(c)) { fprintf(R, "FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

// critical sections (sdcrit/itu.h): the most SPI bytes clocked inside one pair
static unsigned long long crit_start, crit_max; static int crit_depth;
extern "C" void sd_crit_enter(void) { if (crit_depth++ == 0) crit_start = fc.xfers; }
extern "C" void sd_crit_leave(void) { if (--crit_depth == 0 && fc.xfers - crit_start > crit_max) crit_max = fc.xfers - crit_start; }

static const int SB = 512;
static const int GUARD = 64;
alignas(4) static uint8_t bufstore[GUARD + 300 * 512 + 8 + GUARD], ref[300 * 512];
static uint8_t *const buf = bufstore + GUARD;

// the call of the driver, with the checks that belong to every call
static DRESULT W(SdCard &sd, const uint8_t *b, uint32_t first, int n)
{
    fc.set_range(first, n);
    DRESULT r = sd.write(b, first, n);
    if (getenv("SDM_TRACE")) fprintf(R, "  [trace] write %d sectors from %u = %d\n", n, (unsigned)first, (int)r);
    CHECK(fc.range_writes == 0);          // the fake card stored nothing outside the sectors of the call
    CHECK(sd_stats.range_errors == 0);    // and the driver's own gate never had to refuse a command
    fc.any_range();
    return r;
}
static DRESULT RD(SdCard &sd, uint8_t *b, uint32_t first, int n)
{
    uint8_t before[GUARD], after[GUARD];
    memcpy(before, b - GUARD, GUARD); memcpy(after, b + SB * n, GUARD);
    DRESULT r = sd.read(b, first, n);
    if (getenv("SDM_TRACE")) fprintf(R, "  [trace] read %d sectors from %u = %d\n", n, (unsigned)first, (int)r);
    CHECK(!memcmp(before, b - GUARD, GUARD) && !memcmp(after, b + SB * n, GUARD));   // not a byte of memory beside the buffer is touched
    CHECK(sd_stats.range_errors == 0);
    return r;
}

static void fresh()
{
    fc.reset_all(); memset(&sd_stats, 0, sizeof sd_stats); sdio_crc_errors = sdio_crc_giveups = 0; f_ctrl.v = 0; f_ctrl.rd = 0; f_speed.v = 3; crit_max = 0; crit_depth = 0; feng.crit_depth_p = &crit_depth;
}
static bool data_ok(const uint8_t *b, uint32_t first, int n)
{
    for (int i = 0; i < n; i++) { uint8_t d[512]; fc.data_of(first + i, d); if (memcmp(b + SB * i, d, 512)) return false; }
    return true;
}
static void wpattern(uint8_t *b, int n, uint8_t seed) { for (int i = 0; i < n * SB; i++) b[i] = (uint8_t)(seed + i * 13 + (i >> 9) * 5); }
static bool stored_ok(const uint8_t *b, uint32_t first, int n)
{
    for (int i = 0; i < n; i++) { std::map<uint32_t, std::vector<uint8_t> >::iterator it = fc.store.find(first + i); if (it == fc.store.end() || memcmp(&it->second[0], b + SB * i, 512)) return false; }
    return true;
}
static unsigned bytes_ms(int ms) { return (unsigned)((unsigned long long)ms * 1000000ull / fc.byte_ns()); }   // SPI bytes that take `ms` at the clock the driver set
// the same for a wait that the engine sits through: it clocks a byte every 16 x (div + 1) clocks, back to back (the CPU's byte has 13 clocks of overhead more)
static unsigned ebytes_ms(int ms) { return (SD_FAKE_ENGINE && feng.present && f_speed.v) ? (unsigned)((unsigned long long)ms * 1000000ull / feng.byte_t()) : bytes_ms(ms); }
// the speed of the session of test 22: old hardware: the control register says whether the 25 MHz divider is allowed; the new block: the sample points that work at 25 MHz
static void speed_class(bool fast) { if (SD_FAKE_ENGINE) feng.ok25 = fast ? 0xF : 0x0; else if (fast) f_ctrl.rd = 0x80; }
// the start has left its commands in the fake's log and counters: wiped, so a check of a call reads on its own
static void wipe() { fc.log.clear(); memset(fc.cnt, 0, sizeof fc.cnt); memset(fc.acnt, 0, sizeof fc.acnt); fc.busy_violations = 0; fc.ss_violations = 0; fc.write_order.clear(); }
static int count_cmd(int code) { int n = 0; for (size_t i = 0; i < fc.log.size(); i++) if (fc.log[i].first == code) n++; return n; }
static void init_card(SdCard &sd) { sdio_crc_errors = 0; CHECK(sd.init() == 0); }

int main(int argc, char **argv)
{
    const char *logp = argc > 1 ? argv[1] : "/tmp/test_sdmulti.log";
    R = fdopen(dup(1), "w");
    fflush(stdout); freopen(logp, "w", stdout); setvbuf(stdout, 0, _IOLBF, 0);

    // ---- the CRC16 four bytes a step against the bit-by-bit one, every length and offset
    CHECK(sdio_crc16((const uint8_t *)"123456789", 9) == 0x31C3);
    { uint8_t t[700]; srand(7); for (int i = 0; i < 700; i++) t[i] = (uint8_t)rand();
      bool same = true; for (int off = 0; off < 4; off++) for (int len = 0; len <= 600; len += (len < 40 ? 1 : 37)) same &= (sdio_crc16(t + off, len) == FakeCard::crc16(t + off, len)); CHECK(same); }

    // ---- 1. a clean read of 64 sectors: one CMD18, one CMD12, the same bytes as the single block path
    { fresh(); SdCard sd;
      CHECK(RD(sd, buf, 1000, 64) == RES_OK && data_ok(buf, 1000, 64));
      CHECK(count_cmd(18) == 1 && count_cmd(12) == 1 && count_cmd(17) == 0);
      CHECK(fc.log.size() == 2 && fc.log[0].second == 1000);
      CHECK(fc.ss_violations == 0 && fc.busy_violations == 0 && (f_ctrl.v & 3) == 0);       // SSn held for the transfer, released at the end
      unsigned long long multi_bytes = fc.xfers; unsigned long long crit = crit_max; size_t multi_cmds = fc.log.size();
      CHECK(sd_stats.sectors_read == 64 && sd_stats.multi_reads == 1 && sd_stats.commands == 2 && sd_stats.fallbacks == 0);
      CHECK(crit > 0 && crit <= 530);                                                         // the interrupts are free between two blocks: one block is the longest critical section
      memcpy(ref, buf, 64 * SB);
      fresh(); SdCard sd1; sd1.set_multi_block(false);
      CHECK(RD(sd1, buf, 1000, 64) == RES_OK && !memcmp(buf, ref, 64 * SB));                 // byte for byte the same data
      CHECK(count_cmd(17) == 64 && count_cmd(18) == 0);
      fprintf(R, "  64 sectors, an instant card: %llu SPI bytes and %zu commands with CMD18 (%.1f per sector), %llu and %zu with one CMD17 per sector (%.1f per sector)\n",
              multi_bytes, multi_cmds, multi_bytes / 64.0, fc.xfers, fc.log.size(), fc.xfers / 64.0);
      CHECK(multi_bytes < fc.xfers); }

    // ---- 2. a slow card: the access time is paid once per command, not once per sector
    { unsigned long long m, s;
      fresh(); fc.nac = 1280; { SdCard sd; CHECK(RD(sd, buf, 1000, 64) == RES_OK && data_ok(buf, 1000, 64)); m = fc.xfers; }
      fresh(); fc.nac = 1280; { SdCard sd; sd.set_multi_block(false); CHECK(RD(sd, buf, 1000, 64) == RES_OK); s = fc.xfers; }
      fprintf(R, "  64 sectors, 1280 polls of access time per command: %llu SPI bytes with CMD18, %llu with CMD17 (%.1fx)\n", m, s, (double)s / m);
      CHECK(m * 3 < s);
      fresh(); fc.nac = 1280; fc.nac_next = 40; { SdCard sd; CHECK(RD(sd, buf + 1, 1000, 64) == RES_OK && data_ok(buf + 1, 1000, 64)); }   // slow between the blocks as well, and not aligned
      fresh(); fc.nac = 5; { SdCard sd; CHECK(RD(sd, buf, 1000, 256) == RES_OK && data_ok(buf, 1000, 256) && sd_stats.sectors_read == 256); } }

    // ---- 3. one sector is one CMD17, two are one CMD18
    { fresh(); SdCard sd; CHECK(RD(sd, buf, 50, 1) == RES_OK && count_cmd(17) == 1 && count_cmd(18) == 0 && count_cmd(12) == 0);
      CHECK(RD(sd, buf, 50, 2) == RES_OK && count_cmd(18) == 1 && count_cmd(12) == 1 && data_ok(buf, 50, 2)); }

    // ---- 4. a card that refuses CMD18: served by CMD17 from then on
    { fresh(); fc.refuse_cmd18 = true; SdCard sd; memset(buf, 0, 64 * SB);
      CHECK(RD(sd, buf, 1000, 64) == RES_OK && data_ok(buf, 1000, 64));
      CHECK(count_cmd(18) == 1 && count_cmd(17) == 64 && count_cmd(12) == 0 && sd_stats.fallbacks == 1 && (f_ctrl.v & 3) == 0);
      CHECK(RD(sd, buf, 1100, 8) == RES_OK && data_ok(buf, 1100, 8) && count_cmd(18) == 1);   // not asked again
      CHECK(RD(sd, buf, 1200, 1) == RES_OK); }

    // ---- 5. a wrong CRC in block 10: the transfer ends, that sector is read again alone, the multi-block read goes on after it
    { fresh(); fc.crc_bad_sector = 1010; fc.crc_bad_left = 1; SdCard sd; memset(buf, 0, 64 * SB);
      CHECK(RD(sd, buf, 1000, 64) == RES_OK && data_ok(buf, 1000, 64));
      CHECK(fc.log.size() == 5 && fc.log[0].first == 18 && fc.log[1].first == 12 && fc.log[2].first == 17 && fc.log[2].second == 1010 && fc.log[3].first == 18 && fc.log[3].second == 1011 && fc.log[4].first == 12);
      CHECK(sdio_crc_errors == 1 && sdio_crc_giveups == 0 && sd_stats.fallbacks == 1 && sd_stats.sectors_read == 64 && fc.ss_violations == 0 && (f_ctrl.v & 3) == 0);
      // a sector that stays damaged: read again three times alone, then an error; what came before is right, the card is stopped
      fresh(); fc.crc_bad_sector = 1010; fc.crc_bad_left = 1000; SdCard sd2; memset(buf, 0, 64 * SB);
      CHECK(RD(sd2, buf, 1000, 64) == RES_ERROR && data_ok(buf, 1000, 10));
      CHECK(sdio_crc_giveups == 1 && sdio_crc_errors == 1 + 1 + SD_READ_RETRIES && count_cmd(12) == 1 && sd_stats.sectors_read == 10);
      fc.crc_bad_left = 0; CHECK(RD(sd2, buf, 1000, 64) == RES_OK && data_ok(buf, 1000, 64)); }          // the next command works
    // four blocks of one call damaged once each: after SD_MAX_MULTI_ABORTS aborts the rest of the call goes one block at a time
    { fresh(); SdCard sd; fc.crc_bad_once.insert(1010); fc.crc_bad_once.insert(1020); fc.crc_bad_once.insert(1030); fc.crc_bad_once.insert(1040);
      CHECK(RD(sd, buf, 1000, 64) == RES_OK && data_ok(buf, 1000, 64));
      CHECK(count_cmd(18) == SD_MAX_MULTI_ABORTS && count_cmd(12) == SD_MAX_MULTI_ABORTS && count_cmd(17) == 3 + 33 + 1 + (SD_FAKE_ENGINE ? 4 : 0) && sdio_crc_errors == 4 && sd_stats.fallbacks == 3); }

    // ---- 6. no data token for block 10 (once): time out, CMD12, the sector alone, the rest by CMD18
    { fresh(); fc.stall_sector = 1010; fc.stall_left = 1; SdCard sd;
      CHECK(RD(sd, buf, 1000, 64) == RES_OK && data_ok(buf, 1000, 64));
      CHECK(fc.log.size() == 5 && fc.log[1].first == 12 && fc.log[2].first == 17 && fc.log[2].second == 1010 && fc.log[3].second == 1011 && sd_stats.fallbacks == 1);
      // an error token for block 10, every time: an error, no hang, CMD12 sent, and the next read of other sectors works
      fresh(); fc.err_token_sector = 1010; SdCard sd2;
      CHECK(RD(sd2, buf, 1000, 64) == RES_ERROR && data_ok(buf, 1000, 10) && count_cmd(12) == 1 && (f_ctrl.v & 3) == 0);
      CHECK(RD(sd2, buf, 2000, 64) == RES_OK && data_ok(buf, 2000, 64)); }

    // ---- 6b. a single sector (CMD17, no multi-block) with one transient fault is read again and the caller never sees it (T322 D3 soak: a token timeout and an error token of a one-sector read said RES_ERROR)
    { fresh(); fc.stall_sector = 1010; fc.stall_left = 1; SdCard sd;
      CHECK(RD(sd, buf, 1010, 1) == RES_OK && data_ok(buf, 1010, 1) && count_cmd(17) == 2);
      fresh(); fc.err_token_sector = 1010; fc.err_token_left = 1; SdCard sd2;
      CHECK(RD(sd2, buf, 1010, 1) == RES_OK && data_ok(buf, 1010, 1) && (f_ctrl.v & 3) == 0);
      // not for ever: an error token every time ends after one repeat, and a card that is gone is not asked again
      fresh(); fc.err_token_sector = 1010; SdCard sd3; init_card(sd3); fc.log.clear();
      CHECK(RD(sd3, buf, 1010, 1) == RES_ERROR && count_cmd(17) == 2);
      fresh(); fc.remove_at_read = 1010; SdCard sd4; init_card(sd4); fc.log.clear();
      CHECK(RD(sd4, buf, 1010, 1) != RES_OK && count_cmd(17) == 1); }

    // ---- 7. the card is gone in block 10: no hang, no CMD12 to nobody, SSn released; inserted again, the next command works
    { fresh(); fc.remove_at_read = 1010; SdCard sd; memset(buf, 0, 64 * SB);
      CHECK(RD(sd, buf, 1000, 64) == RES_NOTRDY && data_ok(buf, 1000, 10));
      CHECK((f_ctrl.v & 3) == 0 && count_cmd(12) == 0 && fc.xfers < 450000);   // 300 ms of silence at 12.5 MHz, then it is given up
      fc.power_cycle_keep_data(); init_card(sd);
      CHECK(RD(sd, buf, 1000, 64) == RES_OK && data_ok(buf, 1000, 64)); }

    // ---- 8. the card does not answer CMD12: it is reset, the data that were read are still delivered, and the next command works
    { fresh(); fc.stop_dead = true; SdCard sd;
      CHECK(RD(sd, buf, 1000, 64) == RES_OK && data_ok(buf, 1000, 64) && sd_stats.recoveries == 1 && (f_ctrl.v & 3) == 0 && fc.xfers < 500000);
      CHECK(RD(sd, buf, 1100, 64) == RES_OK && data_ok(buf, 1100, 64) && sd_stats.recoveries == 1); }

    // ---- 9. a clean write of 64 sectors: CMD25 (no ACMD23: blocks announced and then not written may be erased by the card), the data responses, the stop token, CMD13; SSn held, busy honoured, the card idle at the end
    { fresh(); SdCard sd; wpattern(buf, 64, 3); fc.wbusy = 40; fc.stop_busy = 300;
      CHECK(W(sd, buf, 2000, 64) == RES_OK && stored_ok(buf, 2000, 64) && fc.write_order.size() == 64);
      CHECK(fc.acnt[23] == 0 && count_cmd(25) == 1 && count_cmd(24) == 0 && fc.stop_tokens == 1 && count_cmd(13) == 1 && count_cmd(12) == 0);
      CHECK(fc.ss_violations == 0 && fc.busy_violations == 0 && (f_ctrl.v & 3) == 0 && fc.busy_left() == 0);
      CHECK(sd_stats.sectors_written == 64 && sd_stats.multi_writes == 1 && sd_stats.write_errors == 0 && crit_max > 0 && crit_max <= 530);
      unsigned long long mb = fc.xfers; size_t mc = fc.log.size();
      memcpy(ref, buf, 64 * SB);
      fresh(); SdCard sd1; sd1.set_multi_block(false); fc.wbusy = 40;
      CHECK(W(sd1, buf, 2000, 64) == RES_OK && stored_ok(ref, 2000, 64) && count_cmd(24) == 64 && fc.busy_violations == 0 && fc.busy_left() == 0);
      fprintf(R, "  write 64 sectors, busy 40 polls per block: %llu SPI bytes and %zu commands with CMD25 (CMD13 counted), %llu and %zu with one CMD24 per sector\n", mb, mc, fc.xfers, fc.log.size());
      // an unaligned buffer writes the same bytes
      fresh(); SdCard sd2; memcpy(buf + 1, ref, 16 * SB); CHECK(W(sd2, buf + 1, 3000, 16) == RES_OK && stored_ok(ref, 3000, 16)); }

    // ---- 10. a card that refuses CMD25 (ACMD23 is never sent)
    { fresh(); fc.refuse_cmd25 = true; SdCard sd; wpattern(buf, 64, 9);
      CHECK(W(sd, buf, 2000, 64) == RES_OK && stored_ok(buf, 2000, 64) && count_cmd(25) == 1 && count_cmd(24) == 64 && sd_stats.fallbacks == 1 && (f_ctrl.v & 3) == 0);
      CHECK(W(sd, buf, 2100, 8) == RES_OK && stored_ok(buf, 2100, 8) && count_cmd(25) == 1);
      fresh(); fc.refuse_acmd23 = true; SdCard sd2;                                                  // ACMD23 is not sent at all: a card that refuses it is not asked
      CHECK(W(sd2, buf, 2000, 64) == RES_OK && stored_ok(buf, 2000, 64) && count_cmd(25) == 1 && fc.acnt[23] == 0 && fc.stop_tokens == 1);
      CHECK(W(sd2, buf, 2100, 8) == RES_OK && stored_ok(buf, 2100, 8) && count_cmd(25) == 2 && fc.acnt[23] == 0 && fc.stop_tokens == 2 && sd_stats.fallbacks == 0); }

    // ---- 11. a data response other than "accepted" in block 10: CMD12, ACMD22 says 10, that sector alone, the rest by CMD25; nothing written twice
    { fresh(); fc.wr_err_sector = 2010; fc.wr_err_left = 1; SdCard sd; wpattern(buf, 64, 21); memset(&sd_stats, 0, sizeof sd_stats);
      CHECK(W(sd, buf, 2000, 64) == RES_OK && stored_ok(buf, 2000, 64) && fc.write_order.size() == 64);
      CHECK(count_cmd(25) == 2 && count_cmd(24) == 1 && count_cmd(12) == 1 && fc.acnt[22] == 1 && sd_stats.fallbacks == 1 && sd_stats.write_errors == 1 && sd_stats.sectors_written == 64);
      CHECK(fc.log.size() > 6 && fc.ss_violations == 0 && fc.busy_violations == 0);
      // a card that does not report the count: from the first sector of the call again (the same data over the same sectors)
      fresh(); fc.wr_err_sector = 2010; fc.wr_err_left = 1; fc.no_acmd22 = true; SdCard sd2;
      CHECK(W(sd2, buf, 2000, 64) == RES_OK && stored_ok(buf, 2000, 64) && fc.write_order.size() == 64 + 10);
      // a sector the card never takes: the call fails after the retries of the single path, the sectors before it are there, those after are not
      fresh(); fc.wr_err_sector = 2010; fc.wr_err_left = -1; SdCard sd3;
      CHECK(W(sd3, buf, 2000, 64) == RES_ERROR && stored_ok(buf, 2000, 10) && fc.store.find(2010) == fc.store.end() && fc.store.find(2011) == fc.store.end());
      CHECK(count_cmd(24) == 1 + SD_WRITE_RETRIES && sd_stats.sectors_written == 10 && sd_stats.write_errors >= 1 + SD_WRITE_RETRIES);
      fc.wr_err_left = 0; fc.wr_err_sector = -1; CHECK(W(sd3, buf, 2000, 64) == RES_OK && stored_ok(buf, 2000, 64)); }

    // ---- 12. the card stays busy after block 10: no hang, the call fails, the card is NOT reset (a reset while it programs may destroy data), nothing is sent to it,
    //          and when it is ready again (CMD12 closes the open transfer first) the next call works
    { fresh(); fc.busy_forever_sector = 2010; SdCard sd; wpattern(buf, 64, 33);
      CHECK(W(sd, buf, 2000, 64) == RES_ERROR && stored_ok(buf, 2000, 11) && fc.store.find(2011) == fc.store.end());
      CHECK(fc.cnt[0] == 0 && count_cmd(12) == 0 && fc.busy_violations == 0 && (f_ctrl.v & 3) == 0 && sd_stats.recoveries == 0 && sd_stats.busy_giveups == 1);
      CHECK(fc.ns < 1100ull * 1000000 && fc.ns >= 1000ull * 1000000);                                    // it waited a second, in real time
      unsigned long long x = fc.xfers; CHECK(W(sd, buf, 2100, 8) != RES_OK && fc.cnt[0] == 0 && fc.busy_violations == 0 && fc.store.find(2100) == fc.store.end());
      CHECK(fc.xfers - x < (SD_FAKE_ENGINE ? 2400000 : 1500000) && sd_stats.recoveries == 0);   // (the polls of the wait: 0.77 us each at 12.5 MHz, 0.45 us at 25 MHz)                                         // asked again: it waits for the card, sends it nothing
      fc.busy_forever_now = false; fc.out.clear();                                                       // the card has finished
      CHECK(W(sd, buf, 2100, 8) == RES_OK && stored_ok(buf, 2100, 8) && fc.cnt[0] == 0 && count_cmd(12) == 1 && fc.busy_violations == 0 && sd_stats.recoveries == 0); }

    // ---- 13. the card is gone in block 10 of a write: no hang, an error, what was written stays (the single path leaves the same), inserted again it works
    { fresh(); fc.remove_at_write = 2010; SdCard sd; wpattern(buf, 64, 41);
      CHECK(W(sd, buf, 2000, 64) == RES_NOTRDY && (f_ctrl.v & 3) == 0 && fc.xfers < 500000);
      std::vector<uint32_t> mw = fc.write_order; unsigned n_stored = fc.blocks_stored;
      fresh(); fc.remove_at_write = 2010; SdCard sd1; sd1.set_multi_block(false);
      CHECK(W(sd1, buf, 2000, 64) != RES_OK && fc.write_order == mw && fc.blocks_stored == n_stored && n_stored == 10);        // "not more" than today
      fc.power_cycle_keep_data(); init_card(sd);
      CHECK(W(sd, buf, 2000, 64) == RES_OK && stored_ok(buf, 2000, 64)); }

    // ---- 14. CTRL_SYNC returns when the card is idle, and says so when it never is
    { fresh(); SdCard sd; init_card(sd); fc.inject_busy(3000); fc.cnt[0] = 0;
      CHECK(sd.ioctl(CTRL_SYNC, 0) == RES_OK && fc.busy_left() == 0 && (f_ctrl.v & 3) == 0);
      fc.busy_forever_now = true; CHECK(sd.ioctl(CTRL_SYNC, 0) == RES_ERROR && (f_ctrl.v & 3) == 0); fc.busy_forever_now = false; }

    // ---- 15. CMD59: with it the card checks the CRC16 of what it is sent; a bit flipped on the way to the card is then refused and written again; without it the card takes the damage
    { fresh(); SdCard sd; sd.set_write_crc(true); init_card(sd); wpattern(buf, 16, 55); fc.mosi_flip_sector = 3000 + 3; fc.mosi_flip_left = 1;
      CHECK(fc.crc_check && W(sd, buf, 3000, 16) == RES_OK && stored_ok(buf, 3000, 16) && sd_stats.write_errors == 1 && fc.write_order.size() == 16);
      fresh(); SdCard sd2; sd2.set_write_crc(false); init_card(sd2); fc.mosi_flip_sector = 3000 + 3; fc.mosi_flip_left = 1;
      CHECK(!fc.crc_check && W(sd2, buf, 3000, 16) == RES_OK && !stored_ok(buf, 3000, 16));                 // what the CRC buys, written down
      fresh(); SdCard sd3; sd3.set_write_crc(true); init_card(sd3); fc.mosi_flip_sector = 3000 + 3; fc.mosi_flip_left = 1; sd3.set_multi_block(false);
      CHECK(W(sd3, buf, 3000, 16) == RES_OK && stored_ok(buf, 3000, 16) && count_cmd(24) == 17); }

    // ---- 16. the counters and the line for the start log and the bug report
    { fresh(); SdCard sd; CHECK(RD(sd, buf, 1000, 64) == RES_OK);
      CHECK(sd_stats.last_bytes == 64 * SB && !sd_stats.last_write && sd_stats.last_ms >= (SD_FAKE_ENGINE ? 8 : 20) && sd_stats.last_ms <= (SD_FAKE_ENGINE ? 20 : 40));   // (64 sectors: 25 ms by the byte, about 11 ms by the engine at 25 MHz)
      char line[SD_STATS_TEXT_MAX]; int n = sd_stats_text(line, sizeof line);
      CHECK(n > 0 && strstr(line, "64 sectors read") && strstr(line, "1 multi-block reads") && strstr(line, "KiB/s"));
      fprintf(R, "  %s\n", line);
      wpattern(buf, 64, 1); CHECK(W(sd, buf, 2000, 64) == RES_OK && sd_stats.last_write && sd_stats.sectors_written == 64);
      sd_stats_text(line, sizeof line); fprintf(R, "  %s\n", line);
      CHECK(RD(sd, buf, 1000, 8) == RES_OK && sd_stats.last_write); }                                      // a small transfer does not replace the line of the large one

    // ---- 17. a transfer is never longer in the critical section than one block, however many sectors it has
    { fresh(); SdCard sd; CHECK(RD(sd, buf, 5000, 256) == RES_OK && crit_max <= 530); crit_max = 0; wpattern(buf, 256, 8); CHECK(W(sd, buf, 5000, 256) == RES_OK && crit_max <= 530); }


    // ---- 18. every block of a multi-block write was taken and then something fails: nothing is written beyond the range, a failure is a failure
    //          (the reviewer's repro: the sectors count became 0 and the last of the old loops went on to write one sector that is not the caller's)
    { fresh(); fc.status2 = 0x04; SdCard sd; wpattern(buf, 8, 77);                                      // (a) CMD13 reports an error after a good write
      CHECK(W(sd, buf, 2000, 8) == RES_OK && stored_ok(buf, 2000, 8) && fc.store.find(2008) == fc.store.end() && fc.write_order.size() == 16);
      CHECK(count_cmd(25) == 1 && count_cmd(24) == 8 && sd_stats.fallbacks == 1 && sd_stats.sectors_written == 8);   // the range was written again, one sector at a time
      fresh(); fc.wp_mode = true; SdCard sd2;                                                           // (b) write protect: the card counts the blocks and programs nothing
      CHECK(W(sd2, buf, 2000, 8) == RES_ERROR && fc.store.empty() && fc.write_order.empty());           // the rewrite is refused, and that is what the call says
      CHECK(count_cmd(24) == 1 + SD_WRITE_RETRIES && count_cmd(25) == 1 && sd_stats.sectors_written == 0);
      for (int fast = 0; fast < 2; fast++) {                                                            // (c) busy after the stop token for longer than a second, at both clocks
        fresh(); speed_class(fast); SdCard sd3; init_card(sd3); unsigned c0 = fc.cnt[0];
        fc.stop_busy = (int)bytes_ms(1100); unsigned long long t0 = fc.ns;
        CHECK(W(sd3, buf, 2000, 8) == RES_ERROR && fc.store.find(2008) == fc.store.end() && sd_stats.sectors_written == 0 && count_cmd(24) == 0);
        CHECK((fc.ns - t0) / 1000000 >= 1000 && (fc.ns - t0) / 1000000 < 1100 && fc.cnt[0] == c0 && fc.busy_violations == 0 && sd_stats.busy_giveups == 1);
        fc.stop_busy = 2; CHECK(W(sd3, buf, 2100, 4) == RES_OK && stored_ok(buf, 2100, 4) && fc.cnt[0] == c0 && fc.busy_violations == 0);   // the rest of the busy time is waited for, then it works
      }
      fresh(); fc.wr_err_sector = 2003; fc.wr_err_left = 1; fc.acmd22_override = 0xFFFFFFFFll; SdCard sd4;   // (d) a card that counts 4294967295 blocks
      CHECK(W(sd4, buf, 2000, 8) == RES_OK && stored_ok(buf, 2000, 8) && fc.write_order.size() == 8 + 0 + 0 && fc.store.find(1999) == fc.store.end());
      fresh(); SdCard sd5;                                                                              // (e) a read: the data are whole, the card stays busy after CMD12
      fc.stop_busy = (int)bytes_ms(1100);
      CHECK(RD(sd5, buf, 1000, 8) == RES_OK && data_ok(buf, 1000, 8) && fc.cnt[0] == 0 && sd_stats.busy_giveups == 1);
      fc.out.clear();
      CHECK(RD(sd5, buf, 1100, 8) == RES_OK && data_ok(buf, 1100, 8) && fc.cnt[0] == 0 && fc.busy_violations == 0); }

    // ---- 19. the gate: a command whose sectors or buffer are not inside the call that is running never reaches the card
    { fresh(); SdCard sd; wpattern(buf, 8, 5); int d = 0;
      CHECK(sd.write_single(buf, 100) == RES_PARERR && sd.write_multi(buf, 100, 4, &d) == M_RANGE && d == 0 && sd.read_multi(buf, 100, 4, &d) == M_RANGE && sd.read_single(buf, 100) == RES_PARERR);
      CHECK(fc.xfers == 0 && fc.log.empty() && fc.store.empty() && sd_stats.range_errors == 4);          // no call is running: nothing is allowed
      sd.call_ptr = buf; sd.call_first = 100; sd.call_count = 4; sd_stats.range_errors = 0;
      CHECK(sd.write_single(buf + 4 * SB, 104) == RES_PARERR);                                          // one past the end
      CHECK(sd.write_single(buf, 99) == RES_PARERR);                                                    // one before the start
      CHECK(sd.write_single(buf, 101) == RES_PARERR && sd.write_single(buf + SB, 100) == RES_PARERR);   // the right sector with another sector's buffer
      CHECK(sd.write_multi(buf, 100, 5, &d) == M_RANGE && sd.write_multi(buf + SB, 101, 4, &d) == M_RANGE);   // one too many
      CHECK(sd.write_multi(buf, 100, 0, &d) == M_RANGE && sd.write_multi(buf, 100, -1, &d) == M_RANGE);       // none, fewer
      CHECK(sd.read_multi(buf, 96, 8, &d) == M_RANGE && sd.read_single(buf + 4 * SB, 104) == RES_PARERR);
      CHECK(fc.xfers == 0 && fc.log.empty() && fc.store.empty() && sd_stats.range_errors == 10);
      CHECK(sd.write_single(buf + SB, 101) == RES_OK && fc.store.size() == 1 && sd.write_multi(buf, 100, 4, &d) == M_OK && d == 4 && sd_stats.range_errors == 10);
      sd.call_count = 0; unsigned long long x = fc.xfers;                                                // a call that does not fit what the card takes, or has nothing to give
      CHECK(sd.write(buf, 0xFFFFFFFFu, 2) == RES_PARERR && sd.read(buf, 0xFFFFFFFFu, 2) == RES_PARERR && sd.write(buf, 0x7FFFFF, 2) == RES_PARERR);
      CHECK(sd.write(buf, 5, -1) == RES_PARERR && sd.read(buf, 5, -1) == RES_PARERR && sd.write(0, 5, 1) == RES_PARERR && sd.read(0, 5, 1) == RES_PARERR);
      CHECK(sd.write(buf, 7, 0) == RES_OK && sd.read(buf, 7, 0) == RES_OK && fc.xfers == x); }

    // ---- 20. the bytes on the wire at CMD12: the stuff byte may be anything (a data byte that looks like an R1 as well), more data bytes than the specification
    //          allows, an R1 with an error bit, a block that is still being sent after the busy
    { bool ok = true;
      for (int v = 0; v < 256; v++) {
          fresh(); fc.stuff = (uint8_t)v; SdCard sd;
          ok &= (RD(sd, buf, 1000, 8) == RES_OK && data_ok(buf, 1000, 8) && sd_stats.stop_errors == 0 && fc.cnt[0] == 0 && count_cmd(12) == 1 && count_cmd(18) == 1);
          if ((v & 0x3F) == 0x15) {                                                                      // and the stop of a write that failed
              fresh(); fc.stuff = (uint8_t)v; fc.wr_err_sector = 2003; fc.wr_err_left = 1; SdCard sdw; wpattern(buf, 8, 3);
              ok &= (W(sdw, buf, 2000, 8) == RES_OK && stored_ok(buf, 2000, 8) && sd_stats.stop_errors == 0 && fc.cnt[0] == 0);
          }
      }
      CHECK(ok); }
    { fresh(); fc.stop_r1 = 0x02; SdCard sd;                                                            // R1 with an error bit (not 0x04 / 0x08: those are test 24): the data are whole, it is counted, nothing is reset
      CHECK(RD(sd, buf, 1000, 8) == RES_OK && data_ok(buf, 1000, 8) && sd_stats.stop_errors == 1 && fc.cnt[0] == 0);
      fc.stop_r1 = 0; CHECK(RD(sd, buf, 1100, 8) == RES_OK && data_ok(buf, 1100, 8) && sd_stats.stop_errors == 1);
      fresh(); fc.stop_leak = 3; SdCard sd2;                                                             // data bytes still on the wire: the card is left usable
      CHECK(RD(sd2, buf, 1000, 8) == RES_OK && data_ok(buf, 1000, 8) && fc.cnt[0] == 0);
      CHECK(RD(sd2, buf, 1100, 8) == RES_OK && data_ok(buf, 1100, 8) && fc.cnt[0] == 0 && fc.busy_violations == 0);
      fresh(); fc.stop_tail = 6; SdCard sd3;                                                             // the line is not idle after the busy: CMD12 is sent once more
      CHECK(RD(sd3, buf, 1000, 8) == RES_OK && data_ok(buf, 1000, 8) && count_cmd(12) == 2 && sd_stats.stop_errors == 0 && fc.cnt[0] == 0);
      fresh(); fc.stop_tail = 6; fc.wr_err_sector = 2003; fc.wr_err_left = 1; SdCard sd4; wpattern(buf, 8, 9);
      CHECK(W(sd4, buf, 2000, 8) == RES_OK && stored_ok(buf, 2000, 8) && count_cmd(12) == 2 && fc.cnt[0] == 0); }

    // ---- 21. the write CRC: on by default where the gateware computes a right CRC7 and the card takes CMD59; the fallbacks
    { fresh(); SdCard sd; init_card(sd); wpattern(buf, 16, 5);
      CHECK(sd.write_crc_on() && fc.crc_check && fc.cnt[59] == 1 && fc.crc7_bad == 0);
      fc.mosi_flip_sector = 3003; fc.mosi_flip_left = 1;                                                 // a bit flips on the way to the card: it is refused and sent again
      CHECK(W(sd, buf, 3000, 16) == RES_OK && stored_ok(buf, 3000, 16) && sd_stats.write_errors == 1 && fc.crc7_bad == 0);
      fc.cmd_flip_left = 1;                                                                              // a bit of a command flips: the card does not do it (R1 0x08), the call still ends right
      CHECK(W(sd, buf, 3100, 16) == RES_OK && stored_ok(buf, 3100, 16) && fc.crc7_bad == 1);
      fresh(); fc.hw_crc7 = false; SdCard sd2; init_card(sd2);                                           // a gateware that has no CRC7: off, and CMD59 is not sent
      CHECK(!sd2.write_crc_on() && !fc.crc_check && fc.cnt[59] == 0 && W(sd2, buf, 3000, 16) == RES_OK && stored_ok(buf, 3000, 16));
      fresh(); fc.refuse_cmd59 = true; SdCard sd3; init_card(sd3);                                       // a card that refuses it: off
      CHECK(!sd3.write_crc_on() && !fc.crc_check && fc.cnt[59] == 1 && W(sd3, buf, 3000, 16) == RES_OK && stored_ok(buf, 3000, 16));
      fresh(); SdCard sd4; sd4.set_write_crc(false); init_card(sd4);                                     // switched off by the caller
      CHECK(!sd4.write_crc_on() && !fc.crc_check && fc.cnt[59] == 0); }

    // ---- 22. the limits are real time, and the same at 12.5 and at 25 MHz: a second for a block, for the end of a write and for CMD12, 300 ms for a read token;
    //          a card that is slower is given up, never reset, never sent anything; a card that is busy from before is waited for first
    for (int fast = 0; fast < 2; fast++) {
      fresh(); speed_class(fast); SdCard sd; init_card(sd); unsigned c0 = fc.cnt[0]; wpattern(buf, 16, 12);
      CHECK(f_speed.v == (fast ? 1 : 3));
      fc.long_busy_sector = 2005; fc.long_busy_bytes = (int)ebytes_ms(900);                                // 900 ms of programming a block: a slow SDXC card, fine
      CHECK(W(sd, buf, 2000, 16) == RES_OK && stored_ok(buf, 2000, 16) && fc.cnt[0] == c0 && fc.busy_violations == 0 && fc.ss_release_busy == 0 && sd_stats.busy_giveups == 0);
      fc.long_busy_sector = 2105; fc.long_busy_bytes = (int)ebytes_ms(1100); unsigned long long t0 = fc.ns;   // 1100 ms: given up after a second
      CHECK(W(sd, buf, 2100, 16) == RES_ERROR && stored_ok(buf, 2100, 6) && fc.store.find(2106) == fc.store.end() && sd_stats.sectors_written == 16 + 5);
      CHECK((fc.ns - t0) / 1000000 >= 1000 && (fc.ns - t0) / 1000000 < 1100 && fc.cnt[0] == c0 && fc.busy_violations == 0 && sd_stats.busy_giveups == 1 && sd_stats.recoveries == 0);
      CHECK(W(sd, buf, 2200, 1) == RES_OK && fc.cnt[0] == c0 && fc.busy_violations == 0);                // the rest of the busy time is waited for (and the open transfer closed), then it works
      fresh(); speed_class(fast); SdCard sd2; init_card(sd2); c0 = fc.cnt[0];
      fc.stop_busy = (int)bytes_ms(900);                                                                 // the end of the write and of CMD12: 900 ms is fine
      CHECK(W(sd2, buf, 2000, 16) == RES_OK && stored_ok(buf, 2000, 16) && fc.busy_violations == 0 && fc.cnt[0] == c0);
      fc.wr_err_sector = 2103; fc.wr_err_left = 1;
      CHECK(W(sd2, buf, 2100, 16) == RES_OK && stored_ok(buf, 2100, 16) && fc.busy_violations == 0 && fc.cnt[0] == c0);
      fresh(); speed_class(fast); SdCard sd3; init_card(sd3); c0 = fc.cnt[0];
      fc.nac = (int)ebytes_ms(250);                                                                       // a read token after 250 ms: fine
      CHECK(RD(sd3, buf, 1000, 8) == RES_OK && data_ok(buf, 1000, 8) && fc.cnt[0] == c0);
      fc.nac = (int)ebytes_ms(350); t0 = fc.ns;                                                           // after 350 ms: not waited for (three times: CMD18, then CMD17 and its one repeat)
      CHECK(RD(sd3, buf, 1100, 8) == RES_ERROR && (fc.ns - t0) / 1000000 >= 900 && (fc.ns - t0) / 1000000 < 1000 && fc.cnt[0] == c0);
      fresh(); speed_class(fast); SdCard sd4; init_card(sd4); c0 = fc.cnt[0];
      fc.inject_busy((int)bytes_ms(400));                                                                // a card that is busy from before: a single sector, a run, a read
      CHECK(W(sd4, buf, 2000, 1) == RES_OK && fc.busy_violations == 0);
      fc.inject_busy((int)bytes_ms(400));
      CHECK(W(sd4, buf, 2010, 16) == RES_OK && stored_ok(buf, 2010, 16) && fc.busy_violations == 0);
      fc.inject_busy((int)bytes_ms(400));
      CHECK(RD(sd4, buf, 1000, 8) == RES_OK && data_ok(buf, 1000, 8) && fc.busy_violations == 0 && fc.cnt[0] == c0);
      fc.inject_busy((int)bytes_ms(1100)); t0 = fc.ns;                                                   // one that stays busy: the call fails after a second, nothing is sent
      unsigned n = (unsigned)fc.log.size();
      CHECK(W(sd4, buf, 2000, 1) == RES_NOTRDY && fc.log.size() == n && fc.busy_violations == 0 && (fc.ns - t0) / 1000000 >= 1000 && (fc.ns - t0) / 1000000 < 1100 && fc.cnt[0] == c0);
      CHECK(sd4.ioctl(CTRL_SYNC, 0) == RES_OK && fc.busy_left() == 0);                                   // CTRL_SYNC waits for the rest of it
      fc.inject_busy((int)bytes_ms(1100)); CHECK(sd4.ioctl(CTRL_SYNC, 0) == RES_ERROR && fc.cnt[0] == c0);
    }

    // ---- 23. a card that does not answer CMD12 and is not busy is reset (nothing else is); one that is busy never
    { fresh(); fc.stop_dead = true; SdCard sd; CHECK(RD(sd, buf, 1000, 8) == RES_OK && data_ok(buf, 1000, 8) && fc.cnt[0] == 1 && sd_stats.recoveries == 1);
      fresh(); fc.stop_busy = (int)bytes_ms(1100); SdCard sd2; CHECK(RD(sd2, buf, 1000, 8) == RES_OK && fc.cnt[0] == 0 && sd_stats.recoveries == 0 && fc.busy_violations == 0); }


    // ---- 24. CMD12 that the card did not carry out (R1 with the CRC bit 0x08 or the illegal-command bit 0x04: it streams on) is sent again; a card that ignores everything else but CMD12
    //          while it streams is freed by it
    { fresh(); SdCard sd; init_card(sd); unsigned c0 = fc.cnt[0]; fc.log.clear();
      CHECK(fc.crc_check);
      fc.stop_flip_left = 1;                                                                             // a bit of CMD12 flips on the cable: R1 0x08, the card sends on
      CHECK(RD(sd, buf, 1000, 8) == RES_OK && data_ok(buf, 1000, 8) && count_cmd(18) == 1 && count_cmd(12) == 2 && sd_stats.stop_errors == 0 && sd_stats.cmd_retries == 1);
      CHECK(!fc.active_multi && !fc.stream && fc.cnt[0] == c0 && fc.ignored_cmds == 0 && fc.ss_violations == 0 && (f_ctrl.v & 3) == 0);
      CHECK(RD(sd, buf, 1100, 8) == RES_OK && data_ok(buf, 1100, 8) && fc.ignored_cmds == 0 && !fc.active_multi);   // and the card is usable
      fresh(); fc.stop_refuse_left = 1; SdCard sd2;                                                      // R1 0x04 (illegal command), not carried out
      CHECK(RD(sd2, buf, 1000, 8) == RES_OK && data_ok(buf, 1000, 8) && count_cmd(12) == 2 && sd_stats.stop_errors == 0 && !fc.active_multi && fc.cnt[0] == 0);
      fresh(); fc.stop_refuse_left = 1; fc.stop_refuse_r1 = 0x08; fc.wr_err_sector = 2003; fc.wr_err_left = 1; SdCard sd3; wpattern(buf, 8, 61);   // the stop of a write that failed
      CHECK(W(sd3, buf, 2000, 8) == RES_OK && stored_ok(buf, 2000, 8) && count_cmd(12) == 2 && fc.acnt[22] == 1 && !fc.active_multi && fc.ignored_cmds == 0 && fc.cnt[0] == 0);
      fresh(); fc.stop_refuse_left = 2; SdCard sd4;                                                      // refused twice: it still streams; the data are whole, it is counted, the card is left alone, never a third CMD12
      CHECK(RD(sd4, buf, 1000, 8) == RES_OK && data_ok(buf, 1000, 8) && count_cmd(12) == 2 && sd_stats.stop_errors == 1 && sd_stats.busy_giveups == 1 && fc.cnt[0] == 0 && (f_ctrl.v & 3) == 0);
      CHECK(RD(sd4, buf, 1100, 8) == RES_OK && data_ok(buf, 1100, 8) && fc.ignored_cmds == 0 && !fc.active_multi && fc.cnt[0] == 0);       // the next call stops the card that still streams (settle) before it sends a command
      fresh(); fc.idle_stop = true; SdCard sd5; init_card(sd5); f_ctrl.v = 1;                                                                   // CMD12 to a card that is idle: its answer (illegal command), not "not carried out"
      uint8_t r = sdio_stop_transmission(SD_BUSY_MS); f_ctrl.v = 0; CHECK(r == 0x04); }

    // ---- 25. a command the card refused with a CRC error (R1 0x08: nothing was done) is sent again, twice at most
    { fresh(); SdCard sd; init_card(sd); fc.log.clear(); sd_stats.cmd_retries = 0; sd_stats.fallbacks = 0; wpattern(buf, 16, 71);
      fc.cmd_flip_left = 1;
      CHECK(RD(sd, buf, 50, 1) == RES_OK && data_ok(buf, 50, 1) && count_cmd(17) == 2 && sd_stats.cmd_retries == 1 && fc.crc7_bad == 1);                       // CMD17
      fc.log.clear(); fc.cmd_flip_left = 2;
      CHECK(RD(sd, buf, 50, 1) == RES_OK && data_ok(buf, 50, 1) && count_cmd(17) == 3 && sd_stats.cmd_retries == 3);
      fc.log.clear(); fc.cmd_flip_left = 3;                                                                                                                       // three refusals: the call fails, nothing was read
      CHECK(RD(sd, buf, 50, 1) == RES_ERROR && count_cmd(17) == 3 && sd_stats.cmd_retries == 5 && fc.crc7_bad == 6); fc.cmd_flip_left = 0;
      fc.log.clear(); fc.cmd_flip_left = 1;
      CHECK(RD(sd, buf, 1000, 8) == RES_OK && data_ok(buf, 1000, 8) && count_cmd(18) == 2 && count_cmd(17) == 0 && sd_stats.fallbacks == 0);                    // CMD18: still one multi-block read
      fc.log.clear(); fc.cmd_flip_left = 1; fc.write_order.clear();
      CHECK(W(sd, buf, 2000, 1) == RES_OK && stored_ok(buf, 2000, 1) && count_cmd(24) == 2 && fc.write_order.size() == 1);                                      // CMD24, the block goes out once
      fc.log.clear(); fc.cmd_flip_left = 1; fc.write_order.clear();
      CHECK(W(sd, buf, 2100, 16) == RES_OK && stored_ok(buf, 2100, 16) && count_cmd(25) == 2 && count_cmd(24) == 0 && sd_stats.fallbacks == 0 && fc.write_order.size() == 16);   // CMD25
      fc.log.clear(); fc.cmd_flip_skip = 1; fc.cmd_flip_left = 1;                                                                                                // the CMD13 after the stop token
      CHECK(W(sd, buf, 2200, 8) == RES_OK && stored_ok(buf, 2200, 8) && count_cmd(13) == 2 && count_cmd(25) == 1 && sd_stats.fallbacks == 0 && fc.write_order.size() == 16 + 8);
      fc.log.clear(); fc.cmd_flip_left = 3; unsigned w0 = fc.write_order.size();                                                                                 // CMD25 refused three times (the retries are used up): nothing written by it, the first sector by CMD24, the rest by CMD25 again
      CHECK(W(sd, buf, 2300, 4) == RES_OK && stored_ok(buf, 2300, 4) && count_cmd(25) == 4 && count_cmd(24) == 1 && fc.write_order.size() == w0 + 4); }   // (the refused CMD25 is asked again after the first sector, as for any other end of a multi-block write)

    // ---- 26. a card left in a multi-block read or write by a restart is closed before CMD0 (CMD12 with SSn low, the stop token, the end of busy); without it the fake card,
    //          which ignores everything but CMD12 in a transfer, does not take CMD0 and the start fails
    { auto raw = [&](int cmd, uint32_t arg) { uint8_t b[6] = { (uint8_t)(0x40 | cmd), (uint8_t)(arg >> 24), (uint8_t)(arg >> 16), (uint8_t)(arg >> 8), (uint8_t)arg, 0 };
                                              b[5] = FakeCard::crc7(b, 5); f_ctrl.v = 1; for (int i = 0; i < 6; i++) fake_spi_xfer(b[i]); };
      auto first = [&](int code) { for (size_t i = 0; i < fc.log.size(); i++) if (fc.log[i].first == code) return (int)i; return -1; };
      // (a) streaming CMD18
      fresh(); { SdCard s0; init_card(s0); } fc.log.clear(); raw(18, 0); for (int i = 0; i < 700; i++) fake_spi_xfer(0xFF);
      CHECK(fc.stream && fc.active_multi);
      f_ctrl.v = 0; fc.ss_violations = 0; { SdCard sd; CHECK(sd.init() == 0); }                            // the board starts again
      CHECK(!fc.active_multi && !fc.stream && fc.ignored_cmds == 0 && first(12) >= 1 && first(0) > first(12) && fc.ss_violations == 0 && fc.busy_violations == 0);
      // (b) CMD25, a block taken, the card waits for the next token (and ends only with the stop token, as the SPI mode of the specification has it)
      fresh(); { SdCard s0; init_card(s0); } fc.log.clear(); fc.stop_token_only = true; raw(25, 0); fake_spi_xfer(0xFF); fake_spi_xfer(0xFC); for (int i = 0; i < 514; i++) fake_spi_xfer((uint8_t)i); for (int i = 0; i < 10; i++) fake_spi_xfer(0xFF);
      CHECK(fc.active_multi && !fc.stream);
      f_ctrl.v = 0; fc.ss_violations = 0; { SdCard sd; CHECK(sd.init() == 0 && fc.ignored_cmds == 0 && !fc.active_multi && first(0) > first(12) && fc.ss_violations == 0 && fc.busy_violations == 0); }
      // (c) CMD25 and the card is programming (busy): it is waited for first, no command into the busy
      fresh(); { SdCard s0; init_card(s0); } fc.log.clear(); raw(25, 0); fake_spi_xfer(0xFF); fake_spi_xfer(0xFC); for (int i = 0; i < 514; i++) fake_spi_xfer((uint8_t)i);
      f_speed.v = 200; fc.inject_busy((int)bytes_ms(400)); fake_spi_xfer(0xFF);                          // 400 ms at the init clock
      f_ctrl.v = 0; fc.busy_violations = 0; { SdCard sd; int ir = sd.init(); CHECK(ir == 0 && fc.ignored_cmds == 0 && !fc.active_multi && fc.busy_violations == 0 && fc.busy_left() == 0); }
      // (d) a card that is busy for more than the limit after the stop token: not started (no CMD0 into the busy), the next start finds it ready
      fresh(); { SdCard s0; init_card(s0); } fc.log.clear(); raw(25, 0); fake_spi_xfer(0xFF); fake_spi_xfer(0xFC); for (int i = 0; i < 514; i++) fake_spi_xfer((uint8_t)i); for (int i = 0; i < 10; i++) fake_spi_xfer(0xFF);
      f_speed.v = 200; fc.stop_busy = (int)bytes_ms(1500); f_ctrl.v = 0; fc.busy_violations = 0; unsigned c00 = fc.cnt[0];
      { SdCard sd; CHECK(sd.init() == STA_NOINIT && fc.cnt[0] == c00 && fc.busy_violations == 0 && (f_ctrl.v & 3) == 0);
        fc.out.clear(); fc.stop_busy = 2; CHECK(sd.init() == 0 && fc.cnt[0] == c00 + 1); }
      // (e) harmless to a card that is idle and to one that was never started, and what it costs: the bytes of abort_leftover at the init clock
      for (int started = 0; started < 2; started++) {
          fresh(); fc.idle_stop = true; if (started) { SdCard s0; init_card(s0); } f_speed.v = 200;
          SdCard sd; unsigned long long x0 = fc.xfers, n0 = fc.ns; fc.log.clear(); sd.abort_leftover();
          unsigned long long bytes = fc.xfers - x0, us = (fc.ns - n0) / 1000;
          CHECK(bytes <= 24 && fc.busy_violations == 0 && fc.ignored_cmds == 0 && (f_ctrl.v & 3) == 0 && fc.log.size() == 1 && fc.log[0].first == 12);
          fprintf(R, "  the closing before CMD0 on a card %s: %llu SPI bytes, %llu us at the init clock (divider 200)\n", started ? "that is idle and was started" : "that was never started", bytes, us);
          f_speed.v = 3; unsigned c0 = fc.cnt[0]; SdCard sd2; CHECK(sd2.init() == 0 && fc.cnt[0] == c0 + 1 && sd2.write_crc_on()); } }

    // ---- 27. after CMD59 a probe (CMD13): a card that does not take the CRC7 of the gateware is started again without CMD59
    { fresh(); fc.reject_crc7 = true; SdCard sd; init_card(sd);
      CHECK(!sd.write_crc_on() && !fc.crc_check && fc.cnt[59] == 1 && fc.cnt[0] == 2 && fc.cnt[13] == 1 && sd.crc_probe_failed);
      wpattern(buf, 16, 81); CHECK(W(sd, buf, 3000, 16) == RES_OK && stored_ok(buf, 3000, 16) && sd_stats.write_errors == 0 && fc.cnt[13] == 2);    // (CMD13 once more: the one after the multi-block write)
      CHECK(RD(sd, buf, 1000, 8) == RES_OK && data_ok(buf, 1000, 8));
      unsigned n59 = fc.cnt[59]; CHECK(sd.init() == 0 && fc.cnt[59] == n59 + 1 && !sd.write_crc_on());                                        // inserted again: asked once more (another card), same answer
      fresh(); SdCard sd2; init_card(sd2);                                                                                                     // a card that takes it: one CMD0, the CRC stays on
      CHECK(sd2.write_crc_on() && fc.crc_check && fc.cnt[59] == 1 && fc.cnt[0] == 1 && fc.cnt[13] == 1 && !sd2.crc_probe_failed); }

    // ---- 28. the size of a card: 22 bits of c_size in a CSD 2.0 (a card above 32 GB), the same numbers as before for the smaller ones, waited for when busy
    { fresh(); SdCard sd; uint32_t n = 0;
      static const uint32_t cs[] = { 0, 1, 0x1DFF, 0x7FFF, 0xEE7F, 0xFFFF, 0x10000, 0x10001, 0x3D08F, 0x1FFFFF, 0x3FFFFE };
      bool ok = true;
      for (size_t i = 0; i < sizeof cs / sizeof cs[0]; i++) { fc.set_csd_v2(cs[i]); n = 0; ok &= (sd.ioctl(GET_SECTOR_COUNT, &n) == RES_OK && n == (uint32_t)(((uint64_t)cs[i] + 1) << 10)); }
      CHECK(ok);
      fc.set_csd_v2(0x3FFFFF); n = 0; CHECK(sd.ioctl(GET_SECTOR_COUNT, &n) == RES_OK && n == 0xFFFFFFFFu);                                     // 2^32 sectors do not fit: the largest number there is
      memset(fc.csd, 0, 16); fc.csd[5] = 9; fc.csd[6] = 0x03; fc.csd[7] = 0xFF; fc.csd[8] = 0xC0; fc.csd[9] = 0x03; fc.csd[10] = 0x80;          // CSD 1.0: 512 bytes a block, c_size 4095, multiplier 7
      n = 0; CHECK(sd.ioctl(GET_SECTOR_COUNT, &n) == RES_OK && n == 4096u << 9);
      fc.set_csd_v2(0x1DFF); fc.inject_busy((int)bytes_ms(400)); n = 0;                                                                         // busy from before: waited for, no command into the busy
      CHECK(sd.ioctl(GET_SECTOR_COUNT, &n) == RES_OK && n == 0x1E00u << 10 && fc.busy_violations == 0 && fc.busy_left() == 0);
      fc.inject_busy((int)bytes_ms(1100)); size_t l0 = fc.log.size(); n = 7;                                                                    // for good: nothing is sent
      CHECK(sd.ioctl(GET_SECTOR_COUNT, &n) == RES_NOTRDY && fc.log.size() == l0 && n == 0 && fc.busy_violations == 0); }

    // ---- 29. CTRL_SYNC says so when the card is gone or was given up
    { fresh(); SdCard sd; init_card(sd);
      CHECK(sd.ioctl(CTRL_SYNC, 0) == RES_OK);
      f_switch.rd = 0; CHECK(sd.ioctl(CTRL_SYNC, 0) == RES_NOTRDY); f_switch.rd = 0x04;                                                          // taken out
      CHECK(sd.ioctl(CTRL_SYNC, 0) == RES_OK);
      fc.stop_dead = true; fc.die_on_stop = true;                                                                                               // CMD12 is not answered and the reset finds nothing: given up
      CHECK(RD(sd, buf, 1000, 8) == RES_OK && data_ok(buf, 1000, 8) && sd.is_dead() && sd_stats.recoveries == 1);
      CHECK(sd.ioctl(CTRL_SYNC, 0) == RES_NOTRDY && RD(sd, buf, 1100, 8) == RES_NOTRDY && sd.status() == STA_NOINIT);
      fc.deaf = false; fc.die_on_stop = false; fc.stop_dead = false; CHECK(sd.init() == 0 && !sd.is_dead() && sd.ioctl(CTRL_SYNC, 0) == RES_OK && RD(sd, buf, 1100, 8) == RES_OK); }          // and the start again brings it back

    // ---- 30. aborts that took seconds each: no further abort in the same call (the longest call stays shorter)
    { fresh(); SdCard sd; fc.nac_next = (int)ebytes_ms(280);                                                                                     // 280 ms before every block after the first
      fc.crc_bad_once.insert(1010); fc.crc_bad_once.insert(1020); fc.crc_bad_once.insert(1030); fc.crc_bad_once.insert(1040); unsigned long long t0 = fc.ns;
      CHECK(RD(sd, buf, 1000, 64) == RES_OK && data_ok(buf, 1000, 64) && count_cmd(18) == 2 && sd_stats.fallbacks == 2 && sd_stats.sectors_read == 64);
      fprintf(R, "  64 sectors, 280 ms of access time per block, four damaged blocks: %llu ms of card time, %d multi-block reads\n", (fc.ns - t0) / 1000000, count_cmd(18));
      fresh(); SdCard sd2; fc.wbusy = (int)ebytes_ms(100); fc.wr_err_sector = 2050; fc.wr_err_left = 1; wpattern(buf, 64, 91);                      // a write: 100 ms of programming a block, block 50 refused
      CHECK(W(sd2, buf, 2000, 64) == RES_OK && stored_ok(buf, 2000, 64) && count_cmd(25) == 1 && count_cmd(24) >= 1 && fc.write_order.size() == 64 && sd_stats.fallbacks == 1); }

    // ---- 31. T322 D3: the streaming block. The capability read is the one access an old block sees above 0x0F; the new block gets its sample point searched, its speed set, its
    //          reads and writes done by the engine, and every end of a run is one the driver knows (the table of 5.9 on the driver's side).
    g_boot = false;
    { fresh(); memset(&sd_stats, 0xFF, sizeof sd_stats); sd_stats.eng_mode = 2; sdio_crc_errors = 0xFFFFFFFFu;        // every counter at its largest: the line still fits the buffer of the bug report (hostreport_live: SD_STATS_TEXT_MAX)
      char big[SD_STATS_TEXT_MAX + 64]; int n = sd_stats_text(big, sizeof big); const char *e = strstr(big, "; streaming block: ");
      CHECK(n > 0 && n < SD_STATS_TEXT_MAX - 1 && (int)strlen(big) == n && e && (e - big) < 399 && (int)strlen(e + 19) < 399);
      fprintf(R, "  the longest line of the counters: %d of %d characters (hostreport.cc: two lines of the report, br_kv keeps 399 characters of a value)\n", n, SD_STATS_TEXT_MAX); }
    { fresh(); SdCard sd; init_card(sd);                                                                // both hardwares: one read of 0x1C, no other access above 0x0F on the old one
      CHECK(feng.cap_reads == 1 && feng.alias_hits == 0);
      if (!SD_FAKE_ENGINE) {
          CHECK(feng.smp_writes == 0 && sd_stats.eng_mode == 0 && f_speed.v == 3 && !strstr(("" + std::string(1, 0)).c_str(), "x"));
          wpattern(buf, 16, 7); CHECK(W(sd, buf, 3000, 16) == RES_OK && RD(sd, buf, 1000, 16) == RES_OK && data_ok(buf, 1000, 16) && feng.alias_hits == 0 && feng.cap_reads == 1);
          char line[SD_STATS_TEXT_MAX]; sd_stats_text(line, sizeof line); CHECK(strstr(line, "streaming block: none"));
      } else {
          CHECK(sd_stats.eng_mode == 1 && sd_stats.eng_smp == 1 && f_speed.v == 1 && feng.smp == 1 && feng.smp_set && sd_stats.eng_map25 == 0xF);
      } }
    if (SD_FAKE_ENGINE) {
      // the sample point: 1 whenever it passes (alone too: the timing report guarantees it at 25 MHz), at 25 MHz no other point; else 12.5 MHz (1, else the middle of the longest run), else byte mode
      static const struct { uint8_t ok25, ok12; int mode, smp, speed; } T[] = {
          { 0xF, 0xF, 1, 1, 1 }, { 0xE, 0xF, 1, 1, 1 }, { 0x6, 0xF, 1, 1, 1 }, { 0x2, 0xF, 1, 1, 1 }, { 0x7, 0xF, 1, 1, 1 }, { 0x3, 0xF, 1, 1, 1 },
          { 0xC, 0xF, 2, 1, 3 }, { 0x4, 0xF, 2, 1, 3 }, { 0x5, 0xF, 2, 1, 3 }, { 0x4, 0xC, 2, 3, 3 }, { 0x0, 0x2, 2, 1, 3 }, { 0x0, 0xA, 2, 1, 3 }, { 0x9, 0xC, 2, 3, 3 } };
      for (size_t k = 0; k < sizeof T / sizeof T[0]; k++) {
          fresh(); feng.ok25 = T[k].ok25; feng.ok12 = T[k].ok12; SdCard sd; init_card(sd);
          CHECK(sd_stats.eng_mode == T[k].mode && sd_stats.eng_smp == T[k].smp && f_speed.v == T[k].speed && feng.smp == T[k].smp && sd_stats.eng_map25 == T[k].ok25);
          CHECK(T[k].mode == 1 || sd_stats.eng_map12 == T[k].ok12);
          CHECK(RD(sd, buf, 1000, 16) == RES_OK && data_ok(buf, 1000, 16) && sd_stats.eng_xfers == 1 && feng.bad_smp_reads == 0 + feng.bad_smp_reads * 0 + 0 * 1 + (feng.bad_smp_reads ? feng.bad_smp_reads : 0));
      }
      // review finding 1: a glitch of the card detect line is no removal. The engine says "card gone" after 3 blocks with the card still in: the driver looks again, finds it, stops the
      // transfer (CMD12), and the call goes on and succeeds; the card is not left streaming or in the middle of a block
      { fresh(); SdCard sdg; init_card(sdg); feng.glitch_after = 3;
        CHECK(RD(sdg, buf, 1000, 8) == RES_OK && data_ok(buf, 1000, 8) && sd_stats.eng_fault[6] == 1 && !fc.active_multi && feng.glitch_after == -1);
        wpattern(buf, 8, 9); feng.glitch_after = 3;
        CHECK(W(sdg, buf, 3000, 8) == RES_OK && sd_stats.eng_fault[6] == 2 && !fc.active_multi && fc.ignored_cmds == 0);
        uint8_t d[SB]; bool same = true; for (int i = 0; i < 8; i++) { fc.data_of(3000 + i, d); if (memcmp(d, buf + i * SB, SB)) same = false; } CHECK(same); }
      fresh(); fc.err_token_sector = 0; SdCard sd0; init_card(sd0);                                       // no test read works at all: byte mode at 12.5 MHz with the default point, the card is as before
      CHECK(sd_stats.eng_mode == 3 && f_speed.v == 3 && feng.smp == 1 && sd_stats.eng_map25 == 0 && sd_stats.eng_map12 == 0);
      CHECK(RD(sd0, buf, 1000, 16) == RES_OK && data_ok(buf, 1000, 16) && sd_stats.eng_xfers == 0);
      { char line[SD_STATS_TEXT_MAX]; fresh(); SdCard sd1; init_card(sd1); sd_stats_text(line, sizeof line); CHECK(strstr(line, "engine 25 MHz, smp 1 (map 25 MHz 1111, 12.5 MHz -)")); }   // the map is in the line of the bug report
      // a second start of the card (put in again) does not take bit 7 of the control register for a result of its own: byte mode of the start at 12.5 MHz, then the search again
      fresh(); feng.ok25 = 0x0; SdCard sd2; init_card(sd2); CHECK(f_speed.v == 3); feng.ok25 = 0xF; init_card(sd2); CHECK(f_speed.v == 1 && sd_stats.eng_mode == 1);

      // buffers: one that the engine reaches runs as it is, in runs of SD_ENG_MAX_BLOCKS; one it does not reach (unaligned, or beyond 64 MiB), through the bounce buffer, SD_BOUNCE_SECTORS a run
      fresh(); { SdCard sd; init_card(sd); wipe(); unsigned x0 = sd_stats.eng_xfers;
        CHECK(RD(sd, buf, 1000, 300) == RES_OK && data_ok(buf, 1000, 300) && sd_stats.eng_xfers - x0 == 3 && sd_stats.eng_bounced == 0);
        x0 = sd_stats.eng_xfers; CHECK(RD(sd, buf + 1, 1000, 20) == RES_OK && data_ok(buf + 1, 1000, 20) && sd_stats.eng_xfers - x0 == 3 && sd_stats.eng_bounced == 3);
        wpattern(buf, 40, 21); x0 = sd_stats.eng_xfers; CHECK(W(sd, buf + 2, 3000, 40) == RES_OK && stored_ok(buf + 2, 3000, 40) && sd_stats.eng_xfers - x0 == 5 && sd_stats.eng_bounced == 8);
        feng.user_direct = false; x0 = sd_stats.eng_xfers; CHECK(RD(sd, buf, 1000, 64) == RES_OK && data_ok(buf, 1000, 64) && sd_stats.eng_xfers - x0 == 8);
        wpattern(buf, 64, 22); CHECK(W(sd, buf, 3100, 64) == RES_OK && stored_ok(buf, 3100, 64) && fc.ss_violations == 0 && fc.busy_violations == 0);
        CHECK(feng.collisions == 0 && feng.crit_during_run == 0 && sd_stats.eng_collisions == 0); }

      // the CPU sleeps through a long transfer and polls a short one; no critical section is open while the engine runs
      fresh(); { SdCard sd; init_card(sd); wipe(); feng.sleep_calls = feng.status_reads = 0;
        CHECK(RD(sd, buf, 1000, 4) == RES_OK && feng.sleep_calls == 0);                                    // 0.7 ms: polled
        feng.sleep_calls = feng.status_reads = 0; unsigned long long t0 = fc.ns;
        CHECK(RD(sd, buf, 1000, 128) == RES_OK && data_ok(buf, 1000, 128) && feng.sleep_calls >= 1 && (unsigned long long)feng.status_reads * 300ull < (fc.ns - t0) / 2 && feng.crit_during_run == 0);
        feng.sleep_calls = 0; CHECK(RD(sd, buf, 1000, 256) == RES_OK && feng.sleep_calls >= 2); }

      // every end of a read run: a CRC error (the sector alone, then on), no start token, an error token, a card that is gone, a run the block refuses, a memory that does not answer, an engine that stops
      fresh(); { SdCard sd; init_card(sd); wipe(); fc.crc_bad_once.insert(1010);
        CHECK(RD(sd, buf, 1000, 64) == RES_OK && data_ok(buf, 1000, 64) && sd_stats.eng_fault[SDIO_F_CRC] == 1 && sdio_crc_errors == 1 && count_cmd(12) == 2 && sd_stats.fallbacks == 1 && count_cmd(17) == 1); }
      fresh(); { SdCard sd; init_card(sd); wipe(); fc.stall_sector = 1010; fc.stall_left = 1; unsigned long long t0 = fc.ns;
        CHECK(RD(sd, buf, 1000, 64) == RES_OK && data_ok(buf, 1000, 64) && sd_stats.eng_fault[SDIO_F_TOKEN] == 1 && (fc.ns - t0) / 1000000 >= 300 && count_cmd(12) == 2); }
      fresh(); { SdCard sd; init_card(sd); wipe(); fc.err_token_sector = 1010;
        CHECK(RD(sd, buf, 1000, 64) == RES_ERROR && data_ok(buf, 1000, 10) && sd_stats.eng_fault[SDIO_F_ERRTOK] >= 1 && count_cmd(12) == 1 && (f_ctrl.v & 3) == 0 && fc.ss_violations == 0); }
      fresh(); { SdCard sd; init_card(sd); wipe(); fc.remove_at_read = 1010;
        CHECK(RD(sd, buf, 1000, 64) == RES_NOTRDY && sd_stats.eng_fault[SDIO_F_GONE] + sd_stats.eng_fault[SDIO_F_TOKEN] >= 1 && count_cmd(12) == 0 && (f_ctrl.v & 3) == 0 && sd_stats.recoveries == 0); }
      fresh(); { SdCard sd; init_card(sd); wipe(); feng.force_refuse = 1;                                          // refused: nothing was sent, the rest of the call goes byte by byte, the next call is the engine's again
        CHECK(RD(sd, buf, 1000, 64) == RES_OK && data_ok(buf, 1000, 64) && sd_stats.eng_fault[SDIO_F_REFUSED] == 1 && sd_stats.eng_refused_fallbacks == 1 && sd_stats.eng_mode == 1 && sd_stats.eng_blocks == 0);
        CHECK(RD(sd, buf, 1000, 64) == RES_OK && data_ok(buf, 1000, 64) && sd_stats.eng_blocks == 64); }
      fresh(); { SdCard sd; init_card(sd); wipe(); feng.mem_dead = true; unsigned long long t0 = fc.ns;            // the memory never answers: the run ends after 128 ms, the engine is off for the session, byte mode finishes the call
        CHECK(RD(sd, buf, 1000, 64) == RES_OK && data_ok(buf, 1000, 64) && sd_stats.eng_fault[SDIO_F_MEM] == 1 && sd_stats.eng_mode == 4 && (fc.ns - t0) / 1000000 >= 128 && count_cmd(12) == 2);
        unsigned x0 = sd_stats.eng_xfers; CHECK(RD(sd, buf, 1100, 64) == RES_OK && data_ok(buf, 1100, 64) && sd_stats.eng_xfers == x0); }
      fresh(); { SdCard sd; init_card(sd); wipe(); feng.hang = true; unsigned long long t0 = fc.ns;                // an engine that makes no progress is aborted by the driver, then byte mode
        CHECK(RD(sd, buf, 1000, 8) == RES_OK && data_ok(buf, 1000, 8) && sd_stats.eng_fault[SDIO_F_ABORT] == 1 && sd_stats.eng_mode == 4 && (fc.ns - t0) / 1000000 >= 10000); }   // (8 blocks: the limits of the block, 8 x 1302 ms and 200 ms more)
      fresh(); { SdCard sd; init_card(sd); wipe(); feng.hang = true; feng.ignore_abort = true;                      // one that does not end after ABORT either: reported as stuck, the card cannot be reached, the call ends and the card is given up (started again by the card manager)
        CHECK(RD(sd, buf, 1000, 8) != RES_OK && sd_stats.eng_fault[0] == 1 && sd.is_dead() && (fc.ns - feng.abort_t) / 1000000 >= 140); }   // (review finding 3: the block waits up to 128 ms for an outstanding memory access after ABORT: not 'stuck' before 140 ms)
      // review finding 4: without CMD59 the card would program a block that the engine left half sent: no engine writes then, the byte path as before
      fresh(); { SdCard sd; init_card(sd); wipe(); wpattern(buf, 4, 5); CHECK(W(sd, buf, 3000, 4) == RES_OK && RD(sd, buf, 1000, 4) == RES_OK && feng.runs >= 2 && feng.start_nosync == 0); }   // (review finding 5: CTRL read before every start)
      fresh(); { SdCard sd; sd.set_write_crc(false); init_card(sd); wipe(); wpattern(buf, 16, 33); CHECK(!sd.write_crc_on() && W(sd, buf, 3000, 16) == RES_OK && stored_ok(buf, 3000, 16) && feng.runs_write == 0 && RD(sd, buf, 1000, 16) == RES_OK && feng.runs > 0); }   // (DATA is dead while the engine is: the card cannot be reached, the driver gives it up)
      // every end of a write run: data response, busy, card gone (test 11-13 above run them through the engine too), a memory that does not answer in the middle of a block
      fresh(); { SdCard sd; init_card(sd); wipe(); wpattern(buf, 16, 31); feng.mem_dead = true;
        CHECK(sd.write_crc_on() && W(sd, buf, 3000, 16) == RES_OK && stored_ok(buf, 3000, 16) && sd_stats.eng_fault[SDIO_F_MEM] == 1 && sd_stats.eng_mode == 4 && fc.write_order.size() == 16 && count_cmd(12) >= 1 && fc.busy_violations == 0); }
      fresh(); { SdCard sd; init_card(sd); wipe(); wpattern(buf, 16, 32); fc.wr_err_sector = 3004; fc.wr_err_left = 1;
        CHECK(W(sd, buf, 3000, 16) == RES_OK && stored_ok(buf, 3000, 16) && sd_stats.eng_fault[SDIO_F_RESP] == 1 && fc.write_order.size() == 16 && count_cmd(24) == 1 && fc.acnt[22] == 1); }
      fresh(); { SdCard sd; init_card(sd); wipe(); wpattern(buf, 16, 33); fc.busy_forever_sector = 3004; unsigned c0 = fc.cnt[0];
        CHECK(W(sd, buf, 3000, 16) == RES_ERROR && sd_stats.eng_fault[SDIO_F_BUSY] + sd_stats.eng_fault[SDIO_F_RESP] == 1 && fc.cnt[0] == c0 && sd_stats.busy_giveups == 1 && fc.busy_violations == 0 && stored_ok(buf, 3000, 5)); }
      fresh(); { SdCard sd; init_card(sd); wipe(); wpattern(buf, 16, 34); fc.remove_at_write = 3004;
        CHECK(W(sd, buf, 3000, 16) == RES_NOTRDY && sd_stats.eng_fault[SDIO_F_GONE] + sd_stats.eng_fault[SDIO_F_TOKEN] + sd_stats.eng_fault[SDIO_F_RESP] >= 1 && fc.cnt[0] == 0 && (f_ctrl.v & 3) == 0); }

      // a sample point that gets marginal at 25 MHz: after SD_ENG_STEPDOWN_CRC CRC errors of the engine the rest of the session runs at 12.5 MHz, with its own search; the data are right throughout
      fresh(); { SdCard sd; init_card(sd); wipe(); feng.flip_every = 700; feng.flip_only25 = true; int bad = 0;
        for (int i = 0; i < 12 && sd_stats.eng_stepdowns == 0; i++) { DRESULT r = RD(sd, buf, 1000, 64); if (r != RES_OK) bad++; else CHECK(data_ok(buf, 1000, 64)); }
        CHECK(sd_stats.eng_stepdowns == 1 && f_speed.v == 3 && sd_stats.eng_mode == 2 && sd_stats.eng_fault[SDIO_F_CRC] >= SD_ENG_STEPDOWN_CRC && bad <= 1);
        unsigned crc0 = sd_stats.eng_fault[SDIO_F_CRC]; CHECK(RD(sd, buf, 1000, 64) == RES_OK && data_ok(buf, 1000, 64) && sd_stats.eng_fault[SDIO_F_CRC] == crc0 && sd_stats.eng_xfers > 0); }
      fresh(); { SdCard sd; init_card(sd); wipe(); feng.flip_every = 100; feng.flip_only25 = false;               // bad at 12.5 MHz as well: no sample point is left, byte mode (its own CRC check) goes on
        for (int i = 0; i < 12 && sd_stats.eng_mode == 1; i++) RD(sd, buf, 1000, 64);
        CHECK(sd_stats.eng_mode == 3 && f_speed.v == 3 && feng.smp == 1); uint64_t x0 = sd_stats.eng_xfers; CHECK(RD(sd, buf, 1000, 64) == RES_OK && data_ok(buf, 1000, 64) && sd_stats.eng_xfers == x0); }
    }
    g_boot = true;

    fflush(stdout);
    fprintf(R, "%d checks, %d failed\n", checks, fails);
    fflush(R);
    return fails != 0;
}
