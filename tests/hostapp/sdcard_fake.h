// A fake SD card in SPI mode for the native tests of host-app/software/io/sd_card (T322). Include it in ONE translation unit that also defines
// FakeData8 f_data; FakeData32 f_data32; FakeReg8 f_speed, f_ctrl, f_crc, f_switch (sdio_fake.h) and calls fake_spi_xfer through the driver.
//
// What it models, byte by byte (the card answers the byte it is sent the next time; the first byte after a command is R1, NCR 1):
//   CMD0 (reset, clears every stall), CMD8, CMD55, ACMD41, CMD58 (the start of the card, so SdCard::init works), CMD12 (stuff byte, R1, busy),
//   CMD13 (R2), CMD17 / CMD18 (streaming: the next block is made when the last one was clocked out, with `nac` / `nac_next` bytes of 0xFF
//   before its token), CMD24 / CMD25 (token 0xFE / 0xFC, 512 bytes, CRC16, data response, busy of `wbusy` bytes; stop token 0xFD), CMD59,
//   ACMD22 (blocks written well), ACMD23 (the driver does not send it any more; the fake still takes it so a test can count it).
//   The gateware's CRC7 (SDIO_CRC: the CRC byte of the bytes sent since it was cleared, or 0x00 when hw_crc7 is false) and, after CMD59, the check of
//   the CRC7 of every command; a byte clocked while SSn is forced high (SDIO_CTRL bits 1:0 = 3) reaches no card.
//   A clock: the time of the card is the bytes clocked, at the divider the driver wrote to SDIO_SPEED (SCK = 100 MHz / (2 (div + 1)), 13 cycles of overhead).
//   Data are what sector_data() says until a sector is written; a written sector holds what the card was sent.
// What it catches in the driver (counted, a test asserts them zero):
//   ss_violations   a byte clocked during CMD18 / CMD25 while SSn was not held low (SDIO_CTRL force bit set, level bit clear)
//   busy_violations a command or a data token sent while the card still held DO low (busy)
// Faults, set by the test before the transfer: refuse_cmd18 / refuse_cmd25 / refuse_acmd23 (R1 0x05, illegal command), no_acmd22,
//   crc_bad_sector / crc_bad_left (a data byte flips on the wire n times), stall_sector / stall_left (no start token n times),
//   err_token_sector (error token 0x01 instead of 0xFE), wr_err_sector / wr_err_left (data response 0x0D n times; 0 = every time),
//   busy_forever_sector (busy without end until CMD0), stop_dead (CMD12 is not answered until CMD0), remove_at_read / remove_at_write
//   (the card is gone when this sector is clocked: every byte 0xFF, card detect low), status2 (CMD13 second byte), mosi_flip_sector
//   (a byte of this block flips on its way to the card, n times, so the CRC16 the card checks does not match), status1 / status2 (CMD13 R1 and its
//   second byte), stuff (the byte after CMD12), stop_leak (more data bytes after it, before R1), stop_r1, stop_busy (bytes of busy after CMD12 and after
//   the stop token), stop_tail (a data-like tail after the busy), long_busy_sector / long_busy_bytes (busy after the data response of this block),
//   cmd_flip_left (a bit of the next command flips on its way, the CRC7 does not match; cmd_flip_skip commands go by first), hw_crc7 (the gateware's CRC7), refuse_cmd59.
// T322 review 2: a card in a multi-block read or write (active_multi) ignores every command but CMD12 (ignored_cmds counts them: a driver that sends one is wrong, and a
//   card that is left like that by a restart is only freed by CMD12 / the stop token); stop_flip_left (a bit of the next CMD12 flips: R1 0x08, the card goes on),
//   stop_refuse_left / stop_refuse_r1 (CMD12 answered with this R1 and not carried out, n times), reject_crc7 (after CMD59 the card does not take the CRC7 the gateware
//   makes: every command but CMD0 gets R1 0x08), deaf (the card answers nothing, CMD0 included), stop_token_only (a card in a multi-block write ignores CMD12 and ends only with the stop token), die_on_stop (a CMD12 that is not answered, stop_dead, also kills the card), idle_stop (CMD12 outside a transfer: R1 0x04 from a started card,
//   nothing from one that was not started, no busy: what a real card does), CMD9 / CMD10 (csd[] / cid[]: set_csd_v2()).
// What it counts besides: range_writes (a sector stored outside [wr_lo, wr_hi), set by the test for the call it makes), ss_release_busy (SSn let go
//   while the card was busy).
#ifndef SDCARD_FAKE_H
#define SDCARD_FAKE_H
#include "sdio_fake.h"
#include <deque>
#include <map>
#include <vector>
#include <set>
#include <string.h>

struct FakeEng;
extern FakeEng feng;
static void fake_eng_install();
void fake_eng_reset();                 // the streaming block back to its state after power on (SD_FAKE_ENGINE: 0 an old block, 1 the new one)
#ifndef SD_FAKE_ENGINE
#define SD_FAKE_ENGINE 0
#endif
struct FakeCard {
    struct QB { uint8_t b; bool busy; unsigned rep; };   // byte, is it busy (DO low), how many times
    std::deque<QB> out;
    uint8_t cmd[6]; int cmd_n;
    int state;                             // 0 idle/command, 1 waiting for a token, 2 collecting a block
    uint8_t blk[514]; int blk_n;
    bool app;                              // CMD55 seen
    bool sdhc;
    bool inited;
    bool crc_check;                        // CMD59 on
    bool stream; bool multi_w; uint32_t cur; bool first_blk;
    bool wr_error;                         // after a bad data response of a multi-block write the card ignores blocks until CMD12
    bool active_multi;                     // between the R1 of CMD18 / CMD25 and the end of CMD12 / the stop token
    bool removed;
    unsigned long long xfers, ns;
    unsigned cnt[64], acnt[64];            // commands (the code after CMD55 counts in acnt)
    unsigned long long viol_at; uint8_t viol_tx; long long silence; unsigned long long eng_byte_ns;   // silence: ns of a card that says nothing, counted in 770 ns per byte of the CPU (12.5 MHz) and the real byte time of the engine
    size_t viol_log_n = 0; unsigned viol_state = 0; unsigned stop_tokens, ss_violations, busy_violations, blocks_stored, multi_blocks_ok;
    uint32_t last_write_start; bool stream_single;
    std::map<uint32_t, std::vector<uint8_t> > store;
    std::vector<uint32_t> write_order;     // every sector the card stored, in order
    std::vector<std::pair<int, uint32_t> > log;  // every command: code (+100 after CMD55) and the sector it names (the argument for the others)
    uint32_t acmd23_arg;
    unsigned range_writes, ss_release_busy, crc7_bad; uint32_t wr_lo, wr_hi;
    uint8_t crc7_acc; bool hw_crc7, refuse_cmd59; uint8_t prev_ctrl;
    // parameters
    int nac, nac_next, wbusy, stop_busy;
    uint8_t stuff;
    bool refuse_cmd18, refuse_cmd25, refuse_acmd23, no_acmd22, stop_dead, busy_forever_now;
    int crc_bad_sector; int crc_bad_left;
    std::set<int> crc_bad_once;            // sectors whose next transmission is damaged, once each
    int stall_sector; int stall_left;
    int err_token_sector, err_token_left;   // err_token_left: n times, 0 = every time
    int wr_err_sector; int wr_err_left;      // wr_err_left < 0: every time
    int busy_forever_sector;
    int remove_at_read, remove_at_write;
    int mosi_flip_sector; int mosi_flip_left;
    uint8_t status1, status2;
    int stop_leak; uint8_t stop_r1; int stop_tail;
    int long_busy_sector; int long_busy_bytes;
    int cmd_flip_left, cmd_flip_skip, stop_flip_left, stop_refuse_left; uint8_t stop_refuse_r1;
    bool reject_crc7, deaf, idle_stop, die_on_stop, stop_token_only; unsigned ignored_cmds;
    uint8_t csd[16], cid[16];
    long long acmd22_override;             // >= 0: ACMD22 says this many blocks (a card may say anything)
    bool wp_mode;                          // write protect: a block of a multi-block write is accepted and counted but not programmed, CMD13 says so; a single block is refused (0x0D)
    int capacity;

    FakeCard() { reset_all(); }
    void install_hooks();                  // SDIO_CRC and SDIO_CTRL are modelled (defined below, after `fc`)
    void set_csd_v2(uint32_t c_size)       // a CSD 2.0: the 22 bits of c_size in bytes 7..9
    {
        memset(csd, 0, 16); csd[0] = 0x40; csd[7] = (uint8_t)((c_size >> 16) & 0x3F); csd[8] = (uint8_t)(c_size >> 8); csd[9] = (uint8_t)c_size;
    }
    void set_range(uint32_t first, int n) { wr_lo = first; wr_hi = first + (uint32_t)n; range_writes = 0; }
    void any_range() { wr_lo = 0; wr_hi = 0xFFFFFFFFu; }
    static uint8_t crc7(const uint8_t *p, int n)
    {
        uint8_t c = 0;
        for (int i = 0; i < n; i++) for (int b = 7; b >= 0; b--) { uint8_t in = (p[i] >> b) & 1, top = (c >> 6) & 1; c = (uint8_t)((c << 1) & 0x7F); if (in ^ top) c ^= 0x09; }
        return (uint8_t)((c << 1) | 1);
    }
    uint64_t byte_ns() const { return (uint64_t)(16u * ((unsigned)f_speed.v + 1u) + 13u) * 10u; }
    void reset_all()
    {
        out.clear(); cmd_n = 0; state = 0; blk_n = 0; app = false; sdhc = false; inited = false; crc_check = false; stream = false; multi_w = false;
        cur = 0; first_blk = true; wr_error = false; active_multi = false; removed = false; xfers = ns = 0; memset(cnt, 0, sizeof cnt); memset(acnt, 0, sizeof acnt);
        viol_at = 0; viol_tx = 0; silence = 0; eng_byte_ns = 0; stop_tokens = ss_violations = busy_violations = blocks_stored = multi_blocks_ok = 0; last_write_start = 0; stream_single = false;
        store.clear(); write_order.clear(); log.clear(); acmd23_arg = 0;
        nac = 0; nac_next = 0; wbusy = 2; stop_busy = 2; stuff = 0x5A;
        refuse_cmd18 = refuse_cmd25 = refuse_acmd23 = no_acmd22 = stop_dead = busy_forever_now = false;
        crc_bad_once.clear(); crc_bad_sector = -1; crc_bad_left = 0; stall_sector = -1; stall_left = 0; err_token_sector = -1; err_token_left = 0; wr_err_sector = -1; wr_err_left = 0;
        busy_forever_sector = -1; remove_at_read = remove_at_write = -1; mosi_flip_sector = -1; mosi_flip_left = 0; status1 = status2 = 0; capacity = 1 << 20;
        stop_leak = 0; stop_r1 = 0; stop_tail = 0; long_busy_sector = -1; long_busy_bytes = 0; cmd_flip_left = 0; acmd22_override = -1; wp_mode = false;
        cmd_flip_skip = 0; stop_flip_left = 0; stop_refuse_left = 0; stop_refuse_r1 = 0x04; reject_crc7 = deaf = idle_stop = die_on_stop = stop_token_only = false; ignored_cmds = 0;
        set_csd_v2(0x1DFF); for (int i = 0; i < 16; i++) cid[i] = (uint8_t)(0x10 + i);
        range_writes = ss_release_busy = crc7_bad = 0; wr_lo = 0; wr_hi = 0xFFFFFFFFu; crc7_acc = 0; hw_crc7 = true; refuse_cmd59 = false; prev_ctrl = 0;
        f_switch.rd = 0x04;                // card present (SDIO_SWITCH >> 2, bit 0)
        install_hooks();
        fake_eng_reset();
    }
    void power_cycle_keep_data()           // the card is inserted again: same data, no state
    {
        std::map<uint32_t, std::vector<uint8_t> > keep = store; std::vector<uint32_t> ko = write_order;
        unsigned long long x = xfers, n = ns; unsigned c[64], a[64]; memcpy(c, cnt, sizeof c); memcpy(a, acnt, sizeof a);
        bool h = sdhc;
        reset_all(); store = keep; write_order = ko; xfers = x; ns = n; memcpy(cnt, c, sizeof c); memcpy(acnt, a, sizeof a); sdhc = h;
    }
    void inject_busy(int n) { push_busy((unsigned)n); }
    unsigned busy_left() const { unsigned n = 0; for (size_t i = 0; i < out.size(); i++) if (out[i].busy) n += out[i].rep; return busy_forever_now ? 1000000 : n; }
    bool busy_now() const { return busy_forever_now || (!out.empty() && out.front().busy); }

    static uint16_t crc16_step(uint16_t c, uint8_t b)
    {
        c ^= (uint16_t)(b << 8);
        for (int i = 0; i < 8; i++) c = (c & 0x8000) ? (uint16_t)((c << 1) ^ 0x1021) : (uint16_t)(c << 1);
        return c;
    }
    static uint16_t crc16(const uint8_t *p, int n)
    {
        static uint16_t tab[256]; static bool have = false;
        if (!have) { for (int i = 0; i < 256; i++) { uint16_t c = (uint16_t)(i << 8); for (int b = 0; b < 8; b++) c = (c & 0x8000) ? (uint16_t)((c << 1) ^ 0x1021) : (uint16_t)(c << 1); tab[i] = c; } have = true; }
        uint16_t c = 0;
        for (int i = 0; i < n; i++) c = (uint16_t)((c << 8) ^ tab[(c >> 8) ^ p[i]]);
        return c;
    }
    static void pattern(uint32_t s, uint8_t *d) { for (int i = 0; i < 512; i++) d[i] = (uint8_t)(s * 37 + i * 7 + (i >> 8)); }
    void data_of(uint32_t s, uint8_t *d) const
    {
        std::map<uint32_t, std::vector<uint8_t> >::const_iterator it = store.find(s);
        if (it != store.end()) memcpy(d, &it->second[0], 512); else pattern(s, d);
    }
    uint32_t sector_of(uint32_t arg) const { return sdhc ? arg : (arg >> 9); }

    void push(uint8_t b, bool busy = false) { QB q = { b, busy, 1 }; out.push_back(q); }
    void push_busy(unsigned n) { if (n) { QB q = { 0x00, true, n }; out.push_back(q); } }

    void make_read_block()                 // the next block of a read, when the card has to clock it out
    {
        uint32_t s = cur++;
        if ((int)s == remove_at_read) { removed = true; f_switch.rd = 0; return; }
        int gap = first_blk ? nac : nac_next; first_blk = false;
        for (int i = 0; i < gap; i++) push(0xFF);
        if ((int)s == stall_sector && stall_left > 0) { stall_left--; silence = 400000ll * 770; cur--; return; }   // no token: the card is silent until the host gives up (CMD12)
        if ((int)s == err_token_sector) { if (err_token_left > 0 && --err_token_left == 0) err_token_sector = -1; push(0x01); return; }
        uint8_t d[512]; data_of(s, d);
        uint16_t c = crc16(d, 512);
        bool bad = ((int)s == crc_bad_sector && crc_bad_left > 0);
        if (bad) crc_bad_left--;
        if (crc_bad_once.erase((int)s)) bad = true;
        push(0xFE);
        for (int i = 0; i < 512; i++) push((bad && i == 100) ? (uint8_t)(d[i] ^ 0x80) : d[i]);
        push((uint8_t)(c >> 8)); push((uint8_t)c);
    }

    void block_received()                  // 512 bytes and CRC are in blk[]
    {
        uint32_t s = cur++;
        if ((int)s == remove_at_write) { removed = true; f_switch.rd = 0; return; }
        uint16_t rx = (uint16_t)((blk[512] << 8) | blk[513]);
        uint8_t resp = 0x05;
        if (crc_check && crc16(blk, 512) != rx) resp = 0x0B;
        else if ((int)s == wr_err_sector && (wr_err_left < 0 || (wr_err_left > 0 && wr_err_left--))) resp = 0x0D;
        if (wp_mode) { if (multi_w) multi_blocks_ok++; else resp = 0x0D; }
        if (resp == 0x05 && !wp_mode) {
            if (s < wr_lo || s >= wr_hi) range_writes++;
            store[s] = std::vector<uint8_t>(blk, blk + 512); write_order.push_back(s); blocks_stored++;
            if (multi_w) multi_blocks_ok++;
        } else if (multi_w && resp != 0x05) wr_error = true;
        push(resp);
        if ((int)s == busy_forever_sector) { busy_forever_now = true; busy_forever_sector = -1; }   // once: a reset cures it
        push_busy((unsigned)wbusy);
        if ((int)s == long_busy_sector) push_busy((unsigned)long_busy_bytes);
        if (!multi_w) { state = 0; active_multi = false; }
        else state = 1;
    }

    void command()                         // a whole command frame is in cmd[]
    {
        uint32_t arg = ((uint32_t)cmd[1] << 24) | ((uint32_t)cmd[2] << 16) | ((uint32_t)cmd[3] << 8) | cmd[4];
        unsigned c = cmd[0] & 0x3F;
        bool was_app = app; app = false;
        (was_app ? acnt : cnt)[c]++;
        log.push_back(std::make_pair((int)(c + (was_app ? 100 : 0)), (c == 17 || c == 18 || c == 24 || c == 25) ? sector_of(arg) : arg));
        if (was_app && c == 23) acmd23_arg = arg;
        if (deaf) { out.clear(); return; }
        if (active_multi && c == 12 && stop_token_only && multi_w) return;                          // (CMD12 is not what ends a multi-block write of this card)
        if (active_multi && c != 12 && !(stop_dead && c == 0)) { ignored_cmds++; return; }   // (a card whose CMD12 is not answered is the one a reset frees)   // in a multi-block transfer the card takes CMD12 and nothing else
        out.clear(); busy_forever_now = busy_forever_now && c != 0; silence = 0;
        if ((crc_check || ((c == 0 || c == 8) && hw_crc7)) && cmd[5] != crc7(cmd, 5)) { crc7_bad++; if (c == 12 && active_multi) push(stuff); push(0x08); return; }   // (a streaming card: the byte in its pipeline, then R1)
        if (crc_check && reject_crc7 && c != 0) { crc7_bad++; push(0x08); return; }   // CRC7 wrong: the command is not done
        if (c == 0) {                      // reset: the card is idle, nothing stalls any more
            stream = false; active_multi = false; wr_error = false; state = 0; stop_dead = false; busy_forever_now = false; inited = false; crc_check = false;
            push(0x01); return;
        }
        if (was_app) {
            if (c == 41) { inited = true; push(0x00); }
            else if (c == 23) { push(refuse_acmd23 ? 0x05 : 0x00); }
            else if (c == 22) {
                if (no_acmd22) { push(0x05); return; }
                push(0x00); push(0xFE);
                uint32_t nb = acmd22_override >= 0 ? (uint32_t)acmd22_override : multi_blocks_ok;
                uint8_t d[4] = { (uint8_t)(nb >> 24), (uint8_t)(nb >> 16), (uint8_t)(nb >> 8), (uint8_t)nb };
                for (int i = 0; i < 4; i++) push(d[i]);
                uint16_t cc = crc16(d, 4); push((uint8_t)(cc >> 8)); push((uint8_t)cc);
            } else push(0x04);
            return;
        }
        switch (c) {
        case 8:  push(0x01); push(0x00); push(0x00); push(0x01); push(0xAA); break;
        case 55: app = true; push(inited ? 0x00 : 0x01); break;
        case 58: push(0x00); push(sdhc ? 0xC0 : 0x80); push(0); push(0); push(0); break;
        case 59: if (refuse_cmd59) { push(0x04); break; } crc_check = (arg & 1); push(0x00); break;
        case 13: push(status1); push(status2 | (wp_mode ? 0x20 : 0)); break;
        case 9: case 10:
            push(0x00); push(0xFE);
            for (int i = 0; i < 16; i++) push(c == 9 ? csd[i] : cid[i]);
            { uint16_t cc = crc16(c == 9 ? csd : cid, 16); push((uint8_t)(cc >> 8)); push((uint8_t)cc); }
            break;
        case 12:
            if (stop_dead) { stream = false; if (die_on_stop) deaf = true; return; }   // die_on_stop: and the card is dead for good (a reset gets no answer either)
            if (stop_refuse_left > 0) { stop_refuse_left--; push(stuff); push((stop_refuse_r1 == 0x04 && !stream) ? 0x08 : stop_refuse_r1); break; }   // (only a card that streams says "illegal command" and sends on; one that waits for a block says CRC)   // not carried out: the card still streams
            if (idle_stop && !active_multi) { if (inited) { push(stuff); push(0x04); } return; }
            stream = false; active_multi = false; state = 0;
            push(stuff);
            for (int i = 0; i < stop_leak; i++) push((uint8_t)(0x13 + 7 * i) & 0x7F);   // data bytes still on the wire (bit 7 clear: they look like an R1)
            push(stop_r1);
            push_busy((unsigned)stop_busy);
            if (stop_tail > 0) { push(0xFF); push(0xFE); for (int i = 0; i < stop_tail; i++) push((uint8_t)(0x21 + i)); stop_tail = 0; }   // a block still being sent after the busy, once
            break;
        case 17: case 18:
            if (c == 18 && refuse_cmd18) { push(0x05); break; }
            push(0x00); stream = true; stream_single = (c == 17); cur = sector_of(arg); first_blk = true; active_multi = (c == 18);
            break;
        case 24: case 25:
            if (c == 25 && refuse_cmd25) { push(0x05); break; }
            push(0x00); state = 1; cur = sector_of(arg); multi_w = (c == 25); active_multi = multi_w; wr_error = false;
            if (multi_w) { last_write_start = cur; multi_blocks_ok = 0; }
            break;
        default: push(0x04); break;
        }
    }

    uint8_t xfer(uint8_t tx)
    {
        xfers++; ns += byte_ns();
        // the gateware's CRC7 sees every byte it clocks, selected card or not (spi.vhd update_crc on the bits it sends)
        { uint8_t c = crc7_acc; for (int b = 7; b >= 0; b--) { uint8_t in = (tx >> b) & 1, top = (c >> 6) & 1; c = (uint8_t)((c << 1) & 0x7F); if (in ^ top) c ^= 0x09; } crc7_acc = c; }
        if ((f_ctrl.v & 3) == 3) return 0xFF;     // SSn forced high: the card is not selected, it sees clocks and nothing else
        if (removed) return 0xFF;
        if (active_multi && !stop_dead && (f_ctrl.v & 3) != 1) ss_violations++;   // (a card that does not answer CMD12 is reset, with SSn as it is)
        if (stream && out.empty() && silence > 0) silence -= eng_byte_ns ? (long long)eng_byte_ns : 770;
        else if (stream && out.empty()) {
            make_read_block();
            if (stream_single) stream = false;   // CMD17: one block only
        }
        uint8_t rx = 0xFF; bool busy_b = false;
        if (busy_forever_now) { rx = 0x00; busy_b = true; }
        else if (!out.empty()) { busy_b = out.front().busy; rx = out.front().b; if (--out.front().rep == 0) out.pop_front(); }
        if (removed) return 0xFF;
        // what the card makes of tx
        if (state == 2) {
            if (mosi_flip_left > 0 && (int)cur == mosi_flip_sector && blk_n == 100) { tx ^= 0x80; mosi_flip_left--; }
            blk[blk_n++] = tx;
            if (blk_n == 514) block_received();
            return rx;
        }
        if (cmd_n == 0) {
            if (state == 1) {
                bool tok = multi_w ? (tx == 0xFC) : (tx == 0xFE);
                if (tok || tx == 0xFD) {
                    if (busy_b) { busy_violations++; viol_at = xfers; viol_tx = tx; viol_log_n = log.size(); viol_state = (busy_forever_now ? 1 : 0) | (out.empty() ? 0 : 2) | (deaf ? 4 : 0) | (stop_dead ? 8 : 0); }
                    if (tx == 0xFD && multi_w) {                  // stop tran: a stuff byte, then busy until the last block is programmed
                        stop_tokens++; state = 0; active_multi = false; out.clear();
                        push(0xFF); push_busy((unsigned)stop_busy);
                    } else if (tok && !wr_error) { state = 2; blk_n = 0; }
                    return rx;
                }
            }
            if ((tx & 0xC0) != 0x40) return rx;
            if (busy_b) { busy_violations++; viol_at = xfers; viol_tx = tx; viol_log_n = log.size(); viol_state = (busy_forever_now ? 1 : 0) | (out.empty() ? 0 : 2) | (deaf ? 4 : 0) | (stop_dead ? 8 : 0); }   // a command while busy: the card would not take it
        }
        if (cmd_n == 3 && cmd_flip_left > 0) { if (cmd_flip_skip > 0) cmd_flip_skip--; else { tx ^= 0x01; cmd_flip_left--; } }
        if (cmd_n == 3 && stop_flip_left > 0 && (cmd[0] & 0x3F) == 12) { tx ^= 0x01; stop_flip_left--; }     // a bit of the argument flips on the bus: the CRC7 does not match
        cmd[cmd_n++] = tx;
        if (cmd_n == 6) { cmd_n = 0; command(); }
        return rx;
    }
};

extern FakeCard fc;

// ---- T322 D3: the streaming block, as host/sd_stream.vhd does it (docs/specs/T322-sd-usb-throughput.md 5.9) --------------------------------------------------------------
// One model, two hardwares (SD_FAKE_ENGINE): 0 is an OLD block (Gideon's, T149's): every offset above 0x0F aliases the old register that address bits 3:2 select (0x1C reads the
// CRC7 register: the capability test), a write there changes that register, and `alias_hits` counts every access except the read of 0x1C - the driver must make none.
// 1 is the new block. The engine is modelled per byte against the clock of the fake card: it clocks one byte every 16 x (div + 1) clocks of 10 ns through the same card model the
// driver's byte mode uses, so every fault of the card (wrong CRC, no token, error token, data response, busy, removal, ...) reaches it. What it does with the bytes follows
// sd_stream.vhd: read: look for 0xFE (TOKEN_MS of real time per block), 512 bytes and the CRC16 over data and CRC bytes (residue 0), a block counts as good at its CRC bytes, it stops
// right after the CRC bytes of the last block or of the failed one; write: one 0xFF gap, then per block 0xFC, 512 bytes from memory, CRC16, the data response (& 0x1F must be 5),
// the busy wait (BUSY_MS) until 0xFF, GOOD counts a block when its busy ends; the first fault wins, ABORT ends it at the next byte, and after a fault at most one more byte is
// clocked. The words of a read reach memory when the run ends (complete words only, the failed block's too); a write reads memory live, byte by byte.
// The sample point: a point that is not in ok25 (div 1) / ok12 (div 2, 3) makes every byte the CPU or the engine reads garbage. flip_every: every n-th byte the engine reads in a
// block has one bit flipped (a marginal sample point), at 25 MHz only when flip_only25.
// The CPU's reads of the registers cost 300 ns of fake time each, a write 100 ns; sleeping (vTaskDelay in the driver) is sd_fake_sleep_ms, which lets the engine run.
struct FakeEng {
    struct Win { uint8_t *p; uint32_t len; uint32_t base; };
    bool present;
    uint8_t smp; bool smp_set; uint32_t addr; uint16_t blocks, tok_ms, bsy_ms;
    bool act, done, fflag, collide; uint8_t fault, errval; uint16_t good;
    uint8_t ok25, ok12; int flip_every; bool flip_only25; bool mem_dead; bool user_direct;
    unsigned ctrl_reads = 0, ctrl_reads_prev = 0, start_nosync = 0; unsigned long long abort_t = 0; int glitch_after = -1; int force_refuse; bool hang, ignore_abort; const int *crit_depth_p; unsigned crit_during_run, sleep_calls, status_reads; unsigned long long sleep_ms_total;   // refuse the next n runs; a run that makes no progress (and ignores ABORT); the test's critical section depth
    unsigned alias_hits, cap_reads, runs, runs_write, collisions, bad_smp_reads, smp_writes; unsigned run_fault[16];
    unsigned long long eng_bytes, last_run_ns;
    bool dir_w, stopping, abort_req; uint16_t tot; uint64_t et, t_start, tmo_t0; int extra;
    int rx_st; int rx_i; uint16_t crc; std::vector<uint8_t> pend;
    int tx_ph; int tx_i; uint16_t tcrc; unsigned flip_ctr; uint32_t lcg; uint64_t stall_t0;
    std::vector<Win> wins; uint32_t next_base; const uint8_t *bounce;

    FakeEng() { reset(false); }
    void reset(bool new_block)
    {
        present = new_block; smp = 1; smp_set = false; addr = 0; blocks = 0; tok_ms = 300; bsy_ms = 1000;
        act = done = fflag = collide = false; fault = 0; errval = 0; good = 0;
        ok25 = ok12 = 0xF; flip_every = 0; flip_only25 = false; mem_dead = false; user_direct = true;
        glitch_after = -1; force_refuse = 0; hang = ignore_abort = false; crit_depth_p = 0; crit_during_run = sleep_calls = status_reads = 0; sleep_ms_total = 0;
        alias_hits = cap_reads = runs = runs_write = collisions = bad_smp_reads = smp_writes = 0; memset(run_fault, 0, sizeof run_fault); eng_bytes = last_run_ns = 0;
        dir_w = stopping = abort_req = false; tot = 0; et = t_start = tmo_t0 = 0; extra = 0; rx_st = rx_i = 0; crc = 0; pend.clear();
        tx_ph = tx_i = 0; tcrc = 0; stall_t0 = 0; flip_ctr = 0; lcg = 12345; wins.clear(); next_base = 0x00100000;
    }
    uint32_t rnd() { lcg = lcg * 1664525u + 1013904223u; return lcg >> 8; }
    unsigned div() const { return f_speed.v; }
    uint64_t byte_t() const { return (uint64_t)160 * ((unsigned)f_speed.v + 1u); }          // ns per byte, back to back
    bool smp_ok() const
    {
        unsigned d = div();
        if (!smp_set) return true;                                                           // the default point; an old driver never writes it
        if (d == 1) return (ok25 >> smp) & 1;
        if (d >= 2 && d <= 3) return (ok12 >> smp) & 1;
        return true;
    }
    bool detect() const { return (f_switch.rd & 4) != 0; }
    uint8_t status() const { return (uint8_t)((fault << 4) | (collide ? 8 : 0) | (fflag ? 4 : 0) | (done ? 2 : 0) | (act ? 1 : 0)); }

    // memory: the CPU's address of a window is the engine's address (the driver passes (uint32_t)buffer); the test's own buffers and the driver's bounce buffer are mapped on first use
    uint8_t *mem(uint32_t a, uint32_t n)
    {
        for (size_t i = 0; i < wins.size(); i++) if (a >= wins[i].base && (uint64_t)a + n <= (uint64_t)wins[i].base + wins[i].len) return wins[i].p + (a - wins[i].base);
        return 0;
    }
    bool dma_addr(const void *p, int len, uint32_t *a)
    {
        uintptr_t u = (uintptr_t)p;
        if ((u & 3) || len <= 0) return false;
        bool is_bounce = bounce && u >= (uintptr_t)bounce && u + (uintptr_t)len <= (uintptr_t)bounce + 4096;
        if (!is_bounce && !user_direct) return false;                                         // the buffer lies beyond 64 MiB
        for (size_t i = 0; i < wins.size(); i++)
            if (u >= (uintptr_t)wins[i].p && u + (uintptr_t)len <= (uintptr_t)wins[i].p + wins[i].len) { *a = wins[i].base + (uint32_t)(u - (uintptr_t)wins[i].p); return true; }
        if (wins.size() > 300) { wins.clear(); next_base = 0x00100000; }                      // (a run in flight keeps its own mapping: it is looked up again below at the same pointer)
        Win w; w.p = (uint8_t *)p; w.len = (uint32_t)(len > 0x20000 ? len : 0x20000); w.base = next_base; next_base += w.len + 0x1000;
        if (is_bounce) { w.p = (uint8_t *)bounce; w.len = 4096; }
        wins.push_back(w); *a = w.base + (uint32_t)(u - (uintptr_t)w.p); return true;
    }

    uint8_t garbled(uint8_t rx) { return smp_ok() ? rx : (uint8_t)rnd(); }
    uint8_t clock_byte(uint8_t tx)                                                           // one byte of the engine through the card; the time of the byte is the engine's (et)
    {
        unsigned long long x = fc.xfers, n = fc.ns; fc.eng_byte_ns = byte_t(); uint8_t rx = fc.xfer(tx); fc.eng_byte_ns = 0; fc.xfers = x; fc.ns = n; eng_bytes++;
        return rx;
    }
    static uint64_t ticks_between(uint64_t a, uint64_t b) { return b / 1000000ull - a / 1000000ull; }   // the 1 kHz tick of the block

    void finish_run()
    {
        if (!dir_w) {                                                                         // the words of a read reach memory
            size_t words = pend.size() / 4;
            uint8_t *m = words ? mem(addr, (uint32_t)words * 4) : 0;
            if (m) memcpy(m, &pend[0], words * 4);
        }
        act = false; done = true; stopping = false; last_run_ns = et - t_start; runs++; if (dir_w) runs_write++;
        if (fault < 16) run_fault[fault]++;
        fflag = fault != 0;
    }
    void set_fault(uint8_t f, uint8_t v, int extra_bytes = 1)
    {
        if (stopping) return;
        fault = f; errval = v; stopping = true; extra = extra_bytes;
    }
    void start(bool w)
    {
        if (ctrl_reads == ctrl_reads_prev) start_nosync++;   // review finding 5: a read of CTRL (it waits for the byte on the wire) between two starts
        ctrl_reads_prev = ctrl_reads;
        done = false; fflag = false; collide = false; fault = 0; errval = 0; good = 0; stopping = false; abort_req = false; pend.clear(); extra = 0;
        dir_w = w; tot = blocks; stall_t0 = 0; t_start = et = fc.ns; tmo_t0 = fc.ns; rx_st = 0; rx_i = 0; tx_ph = 0; tx_i = 0; crc = 0;
        bool force = (f_ctrl.v & 3) == 1;
        if (force_refuse > 0 || blocks == 0 || (addr & 3) || f_speed.v == 0 || !force || (addr >> 26) || (uint64_t)addr + 512ull * blocks > 0x4000000ull) { if (force_refuse > 0) force_refuse--; fault = 8; fflag = true; done = true; run_fault[8]++; runs++; return; }
        if (!detect()) { fault = 6; fflag = true; done = true; run_fault[6]++; runs++; return; }
        act = true;
    }
    void step()
    {
        if (!detect()) set_fault(6, 0);
        if (glitch_after >= 0 && good == (uint16_t)glitch_after && !stopping) { glitch_after = -1; set_fault(6, 0); }   // a glitch of the card detect line: fault 6 with the card still in
        if (abort_req) { abort_req = false; set_fault(7, 0); }
        if (mem_dead && !stopping) {                                                         // a memory that never answers: a read fills the FIFO (16 words) and then waits, a write cannot start its first block's data; 128 ms of waiting is fault 9
            bool waiting = dir_w ? (tx_ph == 2) : (rx_st == 1 && pend.size() >= 64) || (rx_st == 2);
            if (waiting) { if (!stall_t0) stall_t0 = et + 1; if (ticks_between(stall_t0, et) >= 128) set_fault(9, 0, 0); else { et += 200000; return; } }
        }
        if (stopping) {
            if (extra > 0) { extra--; clock_byte(0xFF); et += byte_t(); return; }
            finish_run(); return;
        }
        if (!dir_w) step_read(); else step_write();
        et += byte_t();
    }
    void step_read()
    {
        if (rx_st == 0 && ticks_between(tmo_t0, et) > tok_ms) { set_fault(1, 0); return; }
        uint8_t rx = clock_byte(0xFF);
        if (!smp_ok()) bad_smp_reads++;
        rx = garbled(rx);
        if (rx_st != 0 && flip_every && (!flip_only25 || div() == 1) && ++flip_ctr % (unsigned)flip_every == 0) rx ^= 0x08;   // a marginal sample: a bit of a data byte is wrong
        switch (rx_st) {
        case 0:
            if (rx == 0xFE) { rx_st = 1; rx_i = 0; crc = 0; }
            else if (rx != 0xFF) set_fault(2, rx);
            break;
        case 1:
            crc = FakeCard::crc16_step(crc, rx); pend.push_back(rx);
            if (++rx_i == 512) { rx_st = 2; rx_i = 0; }
            break;
        case 2:
            crc = FakeCard::crc16_step(crc, rx);
            if (++rx_i == 2) {
                if (crc == 0) {
                    good++;
                    if (good == tot) { stopping = true; extra = 0; }
                    else { rx_st = 0; tmo_t0 = et + byte_t(); }
                } else set_fault(3, rx, 0);
            }
            break;
        }
    }
    // tx_ph: 0 the gap byte (first block), 1 token, 2 data, 3 CRC high, 4 CRC low, 5 the byte that returns the data response, 6 busy until 0xFF, 7 one 0xFF before the next token
    void step_write()
    {
        uint8_t tx = 0xFF;
        switch (tx_ph) {
        case 1: tx = 0xFC; tcrc = 0; tx_i = 0; break;
        case 2: { uint8_t *m = mem(addr + (uint32_t)good * 512u + (uint32_t)tx_i, 1); tx = m ? *m : 0xEE; tcrc = FakeCard::crc16_step(tcrc, tx); break; }
        case 3: tx = (uint8_t)(tcrc >> 8); break;
        case 4: tx = (uint8_t)tcrc; break;
        default: break;
        }
        uint8_t rx = clock_byte(tx);
        if (!smp_ok()) bad_smp_reads++;
        rx = garbled(rx);
        switch (tx_ph) {
        case 0: tx_ph = 1; break;
        case 1: tx_ph = 2; break;
        case 2: if (++tx_i == 512) tx_ph = 3; break;
        case 3: tx_ph = 4; break;
        case 4: tx_ph = 5; break;
        case 5:
            if ((rx & 0x1F) == 0x05) { tx_ph = 6; tmo_t0 = et + byte_t(); }
            else set_fault(4, rx & 0x1F);
            break;
        case 6:
            if (rx == 0xFF) {
                good++;
                if (good == tot) set_fault_done();
                else tx_ph = 7;
            } else if (ticks_between(tmo_t0, et) > bsy_ms) set_fault(5, 0);
            break;
        case 7: tx_ph = 1; break;
        }
    }
    void set_fault_done() { stopping = true; extra = 1; }                                    // all blocks good: one byte is still in flight
    // ---- the registers
    void advance(uint64_t dt)
    {
        uint64_t target = fc.ns + dt;
        if (act && hang && abort_req && !ignore_abort) { abort_req = false; set_fault(7, 0, 0); finish_run(); }
        while (act && !hang && et <= target) step();
        fc.ns = target;
    }
};
FakeEng feng;
// What the driver does to the registers of the SPI block, in order: every data byte (what it sent, what it got), every write of SPEED / CTRL / CRC and every read of CRC. Hashed (FNV-1a) with a
// count, and the hash is printed every 1000 calls of sdrandom, so two drivers can be compared on the same test (T322 D3: old hardware must see the accesses of the driver before the change,
// the one read of 0x1C aside, which is counted on its own and is not in the hash).
struct FakeTrace {
    unsigned long long n; uint64_t h;
    FakeTrace() : n(0), h(1469598103934665603ull) {}
    void add(char kind, unsigned a, unsigned b) { uint8_t e[3] = { (uint8_t)kind, (uint8_t)a, (uint8_t)b }; for (int i = 0; i < 3; i++) { h ^= e[i]; h *= 1099511628211ull; } n++; }
};
FakeTrace ftrace;
void fake_eng_reset() { feng.reset(SD_FAKE_ENGINE != 0); feng.bounce = 0; }
bool sd_test_lock_busy;                // the lock of the card is held by another task (SD_LOCK_BUSY of sd_card.cc, tests/hostapp/sdfake_clock.h)
extern "C" const void *sd_bounce_ptr(void) __attribute__((weak));   // (a driver of before T322 D3 has none: the comparison of its accesses)
uint8_t fake_spi_xfer(uint8_t tx)
{
    if (feng.act) { feng.collide = true; feng.collisions++; return 0xFF; }   // the DATA register while the engine runs: acknowledged, not sent, bit 3 of STATUS
    uint8_t rx = fc.xfer(tx);
    if (feng.present) rx = feng.garbled(rx);
    ftrace.add('D', tx, rx);
    return rx;
}
extern "C" uint32_t sd_fake_ms(void) { return (uint32_t)(fc.ns / 1000000ull); }
extern "C" uint16_t sd_fake_timer_ms(void) { return (uint16_t)(fc.ns / 1000000ull); }
static void fake_crc_wr(uint8_t v) { ftrace.add('R', v, 0); fc.crc7_acc = 0; }
static uint8_t fake_crc_rd(void) { uint8_t v = fc.hw_crc7 ? (uint8_t)((fc.crc7_acc << 1) | 1) : 0x00; ftrace.add('r', v, 0); return v; }
// T322 D3 contract (spec 5.9): a write to SPEED, CTRL or SMP while the engine is active is acknowledged and DROPPED, and sets STATUS bit 3 (collide)
static bool fake_locked_write(void) { if (feng.present && feng.act) { feng.collide = true; feng.collisions++; return true; } return false; }
static void fake_ctrl_wr(uint8_t v)
{
    if (fake_locked_write()) { f_ctrl.v = f_ctrl.old; return; }
    if ((fc.prev_ctrl & 3) == 1 && (v & 3) != 1 && fc.busy_now()) fc.ss_release_busy++;   // SSn let go while the card holds DO low
    fc.prev_ctrl = v; ftrace.add('C', v, 0);
}
static void fake_speed_wr(uint8_t v) { if (fake_locked_write()) { f_speed.v = f_speed.old; return; } ftrace.add('S', v, 0); }
static uint8_t fake_ctrl_rd(void) { feng.ctrl_reads++; return feng.present ? (uint8_t)((feng.smp_set ? 0x80 : 0) | (f_ctrl.v & 3)) : f_ctrl.rd; }   // the new block: bit 7 reads 1 once the sample point was written
static uint8_t fake_speed_rd(void) { return f_speed.v; }
inline void FakeCard::install_hooks() { f_crc.wr = fake_crc_wr; f_crc.rdf = fake_crc_rd; f_ctrl.wr = fake_ctrl_wr; f_ctrl.rdf = fake_ctrl_rd; f_speed.rdf = fake_speed_rd; f_speed.wr = fake_speed_wr; fake_eng_install(); }
extern "C" void sd_fake_sleep_ms(unsigned ms) { feng.sleep_calls++; feng.sleep_ms_total += ms; if (feng.act && feng.crit_depth_p && *feng.crit_depth_p) feng.crit_during_run++; if (feng.present) feng.advance((uint64_t)ms * 1000000ull); else fc.ns += (uint64_t)ms * 1000000ull; }

static void fake_eng_wr(unsigned off, uint8_t v)
{
    if (!feng.present) {                                                                  // an old block: the offset is an alias of an old register, and the write changes it
        feng.alias_hits++;
        switch (off & 0xC) { case 0x0: f_data = v; break; case 0x4: f_speed = v; break; case 0x8: f_ctrl = v; break; default: f_crc = v; break; }
        return;
    }
    feng.advance(100);
    switch (off) {
    case 0x10:
        if (v & 4) { if (feng.act) { feng.abort_req = true; feng.abort_t = fc.ns; } }
        else if ((v & 1) && !feng.act) feng.start((v & 2) != 0);
        break;
    case 0x14: if (fake_locked_write()) break; feng.smp = v & 3; feng.smp_set = true; feng.smp_writes++; break;
    case 0x18: feng.blocks = (uint16_t)((feng.blocks & 0xFF00) | v); break;
    case 0x19: feng.blocks = (uint16_t)((feng.blocks & 0x00FF) | (v << 8)); break;
    case 0x20: case 0x21: case 0x22: case 0x23:
        if (!feng.act) { unsigned sh = (off - 0x20) * 8; feng.addr = (feng.addr & ~(0xFFu << sh)) | ((uint32_t)v << sh); }
        break;
    case 0x24: feng.tok_ms = (uint16_t)((feng.tok_ms & 0xFF00) | v); break;
    case 0x25: feng.tok_ms = (uint16_t)((feng.tok_ms & 0x00FF) | (v << 8)); break;
    case 0x26: feng.bsy_ms = (uint16_t)((feng.bsy_ms & 0xFF00) | v); break;
    case 0x27: feng.bsy_ms = (uint16_t)((feng.bsy_ms & 0x00FF) | (v << 8)); break;
    default: break;
    }
}
static uint8_t fake_eng_rd(unsigned off)
{
    if (!feng.present) {
        if (off == 0x1C) { feng.cap_reads++; return fc.hw_crc7 ? (uint8_t)((fc.crc7_acc << 1) | 1) : 0x00; }   // (not in the trace: the one access the new driver adds on old hardware)
        feng.alias_hits++;
        switch (off & 0xC) { case 0x0: return (uint8_t)f_data; case 0x4: return f_speed.v; case 0x8: return (uint8_t)f_ctrl; default: return fake_crc_rd(); }
    }
    feng.advance(300);
    switch (off) {
    case 0x10: feng.status_reads++; if (feng.act && feng.crit_depth_p && *feng.crit_depth_p) feng.crit_during_run++; return feng.status();
    case 0x11: return feng.errval;
    case 0x14: return feng.smp;
    case 0x18: return (uint8_t)feng.blocks;
    case 0x19: return (uint8_t)(feng.blocks >> 8);
    case 0x1A: return (uint8_t)feng.good;
    case 0x1B: return (uint8_t)(feng.good >> 8);
    case 0x1C: feng.cap_reads++; return 0xA6;
    case 0x1D: return 0x01;
    case 0x1E: return 0x07;
    case 0x1F: return 0x04;
    case 0x20: case 0x21: case 0x22: case 0x23: return (uint8_t)(feng.addr >> ((off - 0x20) * 8));
    case 0x24: return (uint8_t)feng.tok_ms;
    case 0x25: return (uint8_t)(feng.tok_ms >> 8);
    case 0x26: return (uint8_t)feng.bsy_ms;
    case 0x27: return (uint8_t)(feng.bsy_ms >> 8);
    default: return 0;
    }
}
static bool fake_dma_cb(const void *p, int len, uint32_t *a) { if (!feng.bounce && sd_bounce_ptr) feng.bounce = (const uint8_t *)sd_bounce_ptr(); return feng.dma_addr(p, len, a); }
// installs the hooks of the driver's registers (the tests call it once at the start)
static void fake_eng_install()
{
    FakeHooks<0>::eng_wr = fake_eng_wr; FakeHooks<0>::eng_rd = fake_eng_rd; FakeHooks<0>::sleep_ms = sd_fake_sleep_ms; FakeHooks<0>::dma_addr = fake_dma_cb;
}
#endif
