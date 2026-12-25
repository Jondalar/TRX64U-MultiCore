// T322: a random test of read() and write() of host-app/software/io/sd_card against the fake card of sdcard_fake.h and a reference copy of the card.
// Each call has a random length, buffer alignment and position, and in about four calls of ten one or two random faults of every kind the fake card has,
// at random places: a wrong CRC in a block read or written, no start token, an error token, a data response of a write error, a card that stays busy
// (a little, a lot, for good), CMD12 that is not answered, answered with an error bit or with more bytes than it should, a CMD13 error, write protect, a
// card that is taken out, a command damaged on the bus, a card that refuses CMD18 / CMD25 / CMD59, a card that is busy from before, a card that says
// anything on ACMD22, a CMD12 that is refused (a bit flipped on the cable, R1 0x04 or 0x08, once to three times: the card streams on), a card that dies when CMD12 is not
// answered (the driver gives it up, the start again - what the card manager does - brings it back), a card that does not take the CRC7 of the gateware. A restart of the
// board may leave the card in a multi-block read or write (the card then ignores everything but CMD12). After EVERY call:
//   - the fake card stored nothing outside the sectors of the call, the driver's own gate refused nothing, and not a byte of memory beside the buffer changed
//     (guards of 64 bytes on both sides);
//   - a write that said OK left every sector of the call as the caller wrote it; a write that said anything else left every sector of the call either as it
//     was or as written, and every other sector of the card as it was (the card equals the reference copy, but for the sectors of the call);
//   - a read that said OK delivered exactly the sectors of the reference copy;
//   - the driver never sent a command to a card that was in a transfer, but CMD12 (the fake card ignores those and counts them).
// Usage: test_sdrandom [calls [seed [log]]]; the driver's own printf goes to the log, the result lines to the terminal.
#include "sdcard_fake.h"
#define class struct   // the test reaches open_read of the driver
#include "sd_card.h"
#undef class
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <vector>

FakeData8 f_data; FakeData32 f_data32; FakeReg8 f_speed, f_ctrl, f_crc, f_switch;
FakeCard fc;
extern "C" void sd_crit_enter(void) {}
extern "C" void sd_crit_leave(void) {}

static FILE *R;
static int fails;
static char fdesc[512], slowest[512], pdesc[512];
#define FAILC(...) do { if (fails < 40) { fprintf(R, "FAIL call %d [%s] (the call before: [%s]): ", call_no, fdesc, pdesc); fprintf(R, __VA_ARGS__); fprintf(R, "\n"); } fails++; } while (0)

static uint64_t rng_s;
static uint32_t rnd(void) { rng_s = rng_s * 6364136223846793005ull + 1442695040888963407ull; return (uint32_t)(rng_s >> 33); }
static int rn(int n) { return (int)(rnd() % (unsigned)n); }                    // 0 .. n-1
static bool chance(int percent) { return rn(100) < percent; }

static const int SB = 512, GUARD = 64, WIN = 480, MAXLEN = 70, BASE = 4000;     // the sectors BASE .. BASE+WIN-1 of the card are the playground
alignas(4) static uint8_t store[GUARD + (MAXLEN + 1) * SB + 8 + GUARD];
static uint8_t ref[WIN][SB];
static unsigned bytes_ms(int ms) { return (unsigned)((unsigned long long)ms * 1000000ull / fc.byte_ns()); }

static void card_sector(int w, uint8_t *d) { fc.data_of(BASE + w, d); }

static void clear_faults(void)
{
    fc.refuse_cmd18 = fc.refuse_cmd25 = fc.refuse_acmd23 = fc.no_acmd22 = fc.stop_dead = fc.wp_mode = false;
    fc.crc_bad_sector = -1; fc.crc_bad_left = 0; fc.crc_bad_once.clear(); fc.stall_sector = -1; fc.stall_left = 0; fc.err_token_sector = -1; fc.wr_err_sector = -1; fc.wr_err_left = 0;
    fc.busy_forever_sector = -1; fc.remove_at_read = fc.remove_at_write = -1; fc.mosi_flip_sector = -1; fc.mosi_flip_left = 0; fc.status1 = fc.status2 = 0;
    fc.deaf = fc.die_on_stop = false; fc.stop_flip_left = 0; fc.stop_refuse_left = 0; fc.stop_refuse_r1 = 0x04; fc.cmd_flip_skip = 0;
    fc.stop_leak = 0; fc.stop_r1 = 0; fc.stop_tail = 0; fc.long_busy_sector = -1; fc.long_busy_bytes = 0; fc.cmd_flip_left = 0; fc.acmd22_override = -1;
    fc.nac = 0; fc.nac_next = 0; fc.wbusy = 2; fc.stop_busy = 2; fc.stuff = 0x5A;
}

int main(int argc, char **argv)
{
    int calls = argc > 1 ? atoi(argv[1]) : 100000;
    uint64_t seed = argc > 2 ? strtoull(argv[2], 0, 10) : 1;
    const char *logp = argc > 3 ? argv[3] : "/tmp/test_sdrandom.log";
    R = fdopen(dup(1), "w");
    fflush(stdout); freopen(logp, "w", stdout); setvbuf(stdout, 0, _IOLBF, 0);
    rng_s = seed * 0x9E3779B97F4A7C15ull + 12345;

    fc.reset_all(); f_ctrl.v = 0; f_ctrl.rd = 0x80; f_speed.v = 3;
    memset(&sd_stats, 0, sizeof sd_stats);
    for (int w = 0; w < WIN; w++) FakeCard::pattern(BASE + w, ref[w]);
    memset(store, 0xA5, sizeof store);
    uint8_t *const buf = store + GUARD;

    SdCard sd;
    int variant = 0;                                                            // 0 CRC on, 1 gateware without CRC7, 2 a card that refuses CMD59, 3 CRC switched off, 4 a card that does not take our CRC7
    long left_over = 0;
    auto start_card = [&](int v) {
        variant = v;
        bool keep = !fc.store.empty();
        if (keep) fc.power_cycle_keep_data(); else fc.reset_all();
        f_ctrl.v = 0; f_ctrl.rd = (rn(2) ? 0x80 : 0x00); f_speed.v = 3;
        if (v == 1) fc.hw_crc7 = false;
        if (v == 2) fc.refuse_cmd59 = true;
        if (v == 4) fc.reject_crc7 = true;
        sd.set_write_crc(v != 3);
#if SD_FAKE_ENGINE
        {                                                                       // the streaming block: which sample points work at 25 and at 12.5 MHz, a marginal one, a buffer it cannot reach
            static const uint8_t maps[] = { 0xF, 0xF, 0xF, 0xE, 0x7, 0x6, 0x4, 0x2, 0x0 };
            feng.ok25 = maps[rn(sizeof maps)]; feng.ok12 = chance(85) ? 0xF : (chance(50) ? 0xA : 0x2);   // (the default point, 1, works at 12.5 MHz on every card that works today)
            feng.flip_every = chance(80) ? 0 : (chance(50) ? 1500 : 20000); feng.flip_only25 = chance(80);
            feng.user_direct = chance(80);
        }
#endif
        if (keep && chance(50)) {                                               // the board was restarted in the middle of a transfer: the card is left in a multi-block read or write
            auto raw = [&](int cmd, uint32_t arg) { uint8_t b[6] = { (uint8_t)(0x40 | cmd), (uint8_t)(arg >> 24), (uint8_t)(arg >> 16), (uint8_t)(arg >> 8), (uint8_t)arg, 0 };
                                                    b[5] = FakeCard::crc7(b, 5); f_ctrl.v = 1; for (int i = 0; i < 6; i++) fake_spi_xfer(b[i]); };
            fc.inited = true;
            uint32_t at = (uint32_t)(BASE + rn(WIN - 8)); bool sdhc_arg = fc.sdhc;
            if (chance(50)) { raw(18, sdhc_arg ? at : at << 9); for (int i = rn(1200); i > 0; i--) fake_spi_xfer(0xFF); }
            else { raw(25, sdhc_arg ? at : at << 9); fake_spi_xfer(0xFF); if (chance(70)) { fake_spi_xfer(0xFC); for (int i = 0; i < 514; i++) fake_spi_xfer((uint8_t)rnd()); for (int i = 3 + rn(30); i > 0; i--) fake_spi_xfer(0xFF); }   // (the data response and the busy bytes of the block went by in the old session)
                     if (chance(30)) fc.inject_busy(rn(2000)); }
            f_ctrl.v = 0; f_ctrl.rd = 0; left_over++;
            for (int w = 0; w < WIN; w++) fc.data_of(BASE + w, ref[w]);          // (the block the card took before the restart is on the card, the reference follows)
        }
        fc.ignored_cmds = 0; size_t l0 = fc.log.size(); unsigned long long ns0 = fc.ns;
        struct Show { size_t l0; unsigned long long ns0; ~Show() { if (getenv("SDR_TRACE")) { fprintf(stderr, "start_card:"); for (size_t q = l0; q < fc.log.size() && q < l0 + 14; q++) fprintf(stderr, " %d", fc.log[q].first); fprintf(stderr, " (%zu cmds, %llu ms, ignored %u)\n", fc.log.size() - l0, (fc.ns - ns0) / 1000000, fc.ignored_cmds); } } } show = { l0, ns0 };
        if (sd.init() != 0) { fprintf(R, "init failed (variant %d)\n", v); exit(2); }
        if (fc.active_multi || fc.ignored_cmds) { fprintf(R, "init left the card in a transfer or sent it a command in one (variant %d, ignored %u)\n", v, fc.ignored_cmds); exit(2); }
    };
    start_card(0);

    long n_read = 0, n_write = 0, ok_read = 0, ok_write = 0, err_read = 0, err_write = 0, faulted = 0, partial = 0, resets = 0;
    long sectors_total = 0, dead_n = 0, stuck_n = 0; unsigned long long max_call_ms = 0;
    int call_no = 0;
    for (call_no = 1; call_no <= calls; call_no++) {
        if (call_no % 4000 == 0) start_card(rn(5));                              // the crc variants alternate; the data of the card stay
        bool wr = chance(50);
        int len = chance(70) ? 1 + rn(8) : chance(75) ? 9 + rn(24) : 33 + rn(MAXLEN - 32);
        int pos = rn(WIN - len + 1);
        int off = rn(4);                                                         // buffer alignment
        uint8_t *b = buf + off;

        // ---- the faults of this call
        clear_faults();
        memcpy(pdesc, fdesc, sizeof pdesc); fdesc[0] = 0; snprintf(fdesc, sizeof fdesc, "%s pos %d len %d off %d", wr ? "W" : "R", pos, len, off);
        int nf = chance(40) ? 1 + rn(2) : 0;
        for (int k = 0; k < nf; k++) {
            int s = BASE + pos + rn(len);
            int kind = rn(27);
            { size_t l = strlen(fdesc); snprintf(fdesc + l, sizeof fdesc - l, " f%d@%d", kind, s - BASE - pos); }
            switch (kind) {
            case 0: fc.crc_bad_sector = s; fc.crc_bad_left = chance(70) ? 1 : 1000; break;
            case 1: fc.stall_sector = s; fc.stall_left = chance(70) ? 1 : 100; break;
            case 2: fc.err_token_sector = s; break;
            case 3: fc.wr_err_sector = s; fc.wr_err_left = chance(70) ? 1 : -1; break;
            case 4: fc.busy_forever_sector = s; break;
            case 5: fc.long_busy_sector = s; fc.long_busy_bytes = (int)bytes_ms(chance(97) ? 1 + rn(900) : 1050 + rn(400)); break;
            case 6: fc.stop_dead = true; break;
            case 7: fc.status2 = (uint8_t)(1 << rn(8)); break;
            case 8: fc.status1 = (uint8_t)(1 << rn(7)); break;
            case 9: if (sd.write_crc_on()) { fc.mosi_flip_sector = s; fc.mosi_flip_left = chance(70) ? 1 : 1000; } break;
            case 10: fc.refuse_cmd18 = true; break;
            case 11: fc.refuse_cmd25 = true; break;
            case 12: fc.stop_busy = (int)bytes_ms(chance(97) ? rn(900) : 1050 + rn(400)); break;
            case 13: fc.stuff = (uint8_t)rn(256); break;
            case 14: { static const uint8_t bits[5] = { 0x01, 0x02, 0x10, 0x20, 0x40 }; fc.stop_r1 = bits[rn(5)]; } break;   // an R1 bit that is not "not carried out" (0x04, 0x08: kind 25)
            case 15: fc.stop_leak = 1 + rn(5); break;
            case 16: fc.stop_tail = 1 + rn(8); break;
            case 17: if (sd.write_crc_on()) fc.cmd_flip_left = 1 + rn(2); break;
            case 18: fc.nac = (int)bytes_ms(chance(80) ? rn(280) : 320 + rn(100)); fc.nac_next = chance(50) ? rn(60) : 0; break;
            case 19: fc.wp_mode = chance(50); break;
            case 20: if (!sd.open_read) fc.inject_busy((int)bytes_ms(chance(95) ? rn(900) : 1050 + rn(300))); break;
            case 21: fc.acmd22_override = chance(50) ? 0xFFFFFFFFll : rn(len + 3); break;
            case 22: if (chance(50)) { if (wr) fc.remove_at_write = s; else fc.remove_at_read = s; } break;
            case 23: fc.wbusy = chance(80) ? rn(200) : (int)bytes_ms(rn(300)); break;
            case 24: if (sd.write_crc_on()) fc.stop_flip_left = 1 + rn(3); break;
            case 25: fc.stop_refuse_left = 1 + rn(3); fc.stop_refuse_r1 = (!wr && chance(50)) ? 0x04 : 0x08;   // (a card that waits for a block of a write does not say "illegal command" to CMD12) break;
            case 26: if (chance(30)) { fc.stop_dead = true; fc.die_on_stop = true; } break;
            }
        }
        if ((fc.stall_left > 0 || fc.nac > 0 || fc.nac_next > 0) && fc.stop_refuse_r1 == 0x04) fc.stop_refuse_r1 = 0x08;   // (a card that is silent for a while but in its transfer does not answer CMD12 with "illegal command")
        if (nf) faulted++;

        // ---- the call
        unsigned fallbacks0 = sd_stats.fallbacks, rec0 = sd_stats.recoveries;
        unsigned long long t0 = fc.ns;
        uint8_t before[GUARD], after[GUARD];
        memcpy(before, b - GUARD, GUARD); memcpy(after, b + (size_t)len * SB, GUARD);
        uint8_t want[MAXLEN][SB];
        DRESULT r;
        fc.set_range(BASE + pos, len);
        memset(&sd_stats.range_errors, 0, sizeof sd_stats.range_errors);
        if (wr) {
            for (int i = 0; i < len; i++) for (int j = 0; j < SB; j++) want[i][j] = (uint8_t)(rnd() >> 7);
            memcpy(b, want, (size_t)len * SB);
            memcpy(before, b - GUARD, GUARD);                                    // (an alignment of 0 puts the first guard in front of the data, not into them)
            r = sd.write(b, BASE + pos, len);
            n_write++;
        } else {
            memset(b, 0x77, (size_t)len * SB);
            r = sd.read(b, BASE + pos, len);
            n_read++;
        }
        unsigned long long ms = (fc.ns - t0) / 1000000ull; if (ms > max_call_ms) { max_call_ms = ms; strncpy(slowest, fdesc, sizeof slowest - 1); }
        sectors_total += len;
        if (sd_stats.fallbacks != fallbacks0) partial++;
        if (sd_stats.recoveries != rec0) resets++;

        // ---- the checks that belong to every call
        if (fc.range_writes) FAILC("the card stored %u sector(s) outside %d + %d", fc.range_writes, pos, len);
        if (sd_stats.range_errors) FAILC("the driver's gate refused a command (%u)", sd_stats.range_errors);
        if (memcmp(before, b - GUARD, GUARD) || memcmp(after, b + (size_t)len * SB, GUARD)) FAILC("memory beside the buffer changed (%s, len %d, off %d)", wr ? "write" : "read", len, off);
        if (fc.busy_violations) {
            FAILC("%u command(s) or token(s) sent to a busy card (token/command byte %02x, fake state %u; the last commands:%s)", fc.busy_violations, fc.viol_tx, fc.viol_state, "");
            if (getenv("SDR_TRACE")) { for (size_t q = fc.viol_log_n > 12 ? fc.viol_log_n - 12 : 0; q < fc.viol_log_n + 2 && q < fc.log.size(); q++) fprintf(R, " %s%d@%u", q == fc.viol_log_n ? "|VIOL| " : "", fc.log[q].first, fc.log[q].second); fprintf(R, "\n"); }
            fc.busy_violations = 0;
        }
        if (fc.ss_violations) { FAILC("SSn let go during a multi-block transfer (%u)", fc.ss_violations); fc.ss_violations = 0; }
                if ((f_ctrl.v & 3) != 0) FAILC("SSn is held after the call");
        if (fc.ignored_cmds) {
            FAILC("%u command(s) sent to a card that was in a transfer", fc.ignored_cmds);
            if (getenv("SDR_TRACE")) { for (size_t q = fc.log.size() > 40 ? fc.log.size() - 40 : 0; q < fc.log.size(); q++) fprintf(R, " %d@%u", fc.log[q].first, fc.log[q].second); fprintf(R, "\n"); }
            fc.ignored_cmds = 0;
        }

        // ---- the card against the reference copy
        uint8_t d[SB];
        for (int w = 0; w < WIN; w++) {
            card_sector(w, d);
            bool inside = (w >= pos && w < pos + len);
            if (!inside) {
                if (memcmp(d, ref[w], SB)) FAILC("sector %d (outside the call %d + %d, %s) differs from the reference", w, pos, len, wr ? "write" : "read");
            } else if (wr) {
                const uint8_t *nw = want[w - pos];
                bool is_old = !memcmp(d, ref[w], SB), is_new = !memcmp(d, nw, SB);
                if (r == RES_OK && !is_new) FAILC("write said OK, sector %d of the call (%d + %d) is not what was written", w, pos, len);
                if (!is_old && !is_new) FAILC("sector %d of the call holds neither the old nor the new data", w);
                memcpy(ref[w], d, SB);                                           // the reference follows the card, only inside the call
            } else if (memcmp(d, ref[w], SB)) {
                FAILC("a read changed sector %d of the card", w);
            }
        }
        if (!wr && r == RES_OK) {
            for (int i = 0; i < len; i++) if (memcmp(b + SB * i, ref[pos + i], SB)) { FAILC("read said OK, sector %d of the call (%d + %d) is wrong", i, pos, len); break; }
        }
        if (wr) { if (r == RES_OK) ok_write++; else err_write++; } else { if (r == RES_OK) ok_read++; else err_read++; }
        if (fails > 40) break;

        // ---- what became of the card
        fc.any_range();
        if (sd.is_dead()) {                                                       // the driver gave the card up: the card manager starts it again (the card answers again)
            clear_faults(); fc.stop_dead = false; fc.out.clear(); fc.busy_forever_now = false; dead_n++;
            if (fc.removed) start_card(variant);   // (the engine clocks one byte past a fault: a card whose removal was due at the next sector is gone as well: put it in again)
            else if (sd.init() != 0 || sd.is_dead()) { FAILC("the start again of a card that was given up failed"); break; }
        }
        if (fc.stream && fc.active_multi) { fc.stream = false; fc.active_multi = false; fc.out.clear(); stuck_n++; }   // CMD12 refused again and again: the card was reset some time later
        fc.deaf = false; fc.die_on_stop = false;
        if (fc.busy_forever_now) { fc.busy_forever_now = false; fc.out.clear(); } // the card finished programming, some time later
        if (fc.removed) start_card(variant);                                       // inserted again
        clear_faults();
        if (!fc.removed && chance(30)) fc.out.clear();                            // a card that was left busy has long finished
    }

    fprintf(R, "%d calls (seed %llu): %ld reads (%ld ok, %ld reported an error), %ld writes (%ld ok, %ld reported an error), %ld sectors, %ld calls with faults, %ld that left the multi-block path, %ld card resets, longest call %llu ms of card time\n",
            call_no - 1 > calls ? calls : call_no - 1, (unsigned long long)seed, n_read, ok_read, err_read, n_write, ok_write, err_write, sectors_total, faulted, partial, resets, max_call_ms);
    fprintf(R, "the longest call: [%s]\n", slowest);
    fprintf(R, "%ld restarts that found the card in a transfer, %ld cards given up and started again, %ld calls that left a card streaming (CMD12 refused again and again), %u command retries\n", left_over, dead_n, stuck_n, (unsigned)sd_stats.cmd_retries);
    fprintf(R, "driver counters: %u commands, %u multi-block reads, %u multi-block writes, %u CRC errors, %u write errors, %u busy give-ups, %u stop errors, %u range errors\n",
            (unsigned)sd_stats.commands, (unsigned)sd_stats.multi_reads, (unsigned)sd_stats.multi_writes, (unsigned)sdio_crc_errors, (unsigned)sd_stats.write_errors, (unsigned)sd_stats.busy_giveups, (unsigned)sd_stats.stop_errors, (unsigned)sd_stats.range_errors);
#if SD_FAKE_ENGINE
    {
        fprintf(R, "streaming block: %u runs, %u blocks, %u of them through the bounce buffer, %u CRC faults, %u token / %u error-token / %u response / %u busy / %u gone / %u memory / %u stuck, %u step-downs, %u refused-fallbacks, %u collisions\n",
                (unsigned)sd_stats.eng_xfers, (unsigned)sd_stats.eng_blocks, (unsigned)sd_stats.eng_bounced, (unsigned)sd_stats.eng_fault[3], (unsigned)sd_stats.eng_fault[1], (unsigned)sd_stats.eng_fault[2],
                (unsigned)sd_stats.eng_fault[4], (unsigned)sd_stats.eng_fault[5], (unsigned)sd_stats.eng_fault[6], (unsigned)sd_stats.eng_fault[9], (unsigned)sd_stats.eng_fault[0], (unsigned)sd_stats.eng_stepdowns, (unsigned)sd_stats.eng_refused_fallbacks, (unsigned)sd_stats.eng_collisions);
        if (sd_stats.eng_xfers == 0 || sd_stats.eng_collisions) { fprintf(R, "FAIL the engine was not used, or the DATA register was touched while it ran\n"); fails++; }
    }
#endif
    fprintf(R, "register trace: %llu accesses, hash %016llx, capability reads %u, accesses to other new offsets %u\n", ftrace.n, (unsigned long long)ftrace.h, feng.cap_reads, feng.alias_hits);
    fprintf(R, "%d failed\n", fails);
    fflush(R);
    return fails != 0;
}
