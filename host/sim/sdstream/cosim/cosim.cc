// T322 D3 co-simulation, the C++ side. The real driver (host-app/software/io/sd_card/{sdio,sd_card}.cc, compiled with cosim_regs.h force-included, nothing else changed)
// runs in a thread of the simulator process (nvc loads this library). tb_cosim.vhd asks, with cs_next(), what the driver does next: a register access, a wait, a card
// setting; the thread is stopped meanwhile, so the simulation is the only clock. The memory the engine reads and writes (cs_mem_*) and the sectors of the card
// (cs_st_*) are arrays here: the driver's buffers lie in that memory, what the engine writes is what the caller reads.
// Not modelled: the CPU's timing between two register accesses (`think` clocks, a parameter), its data cache (the buffers are plain memory), interrupts and tasks.
#include "cosim_regs.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <unistd.h>
#include <sys/mman.h>
#include <vector>
#include <algorithm>
#define class struct   // the scenarios look at the driver's private state (is the card dead ...)
#include "sd_card.h"
#undef class

extern "C" const void *sd_bounce_ptr(void);
extern "C" void sd_crit_enter(void) {}
extern "C" void sd_crit_leave(void) {}

// ------------------------------------------------------------------------------------------------------------------------------------------------------------
// the handoff between the simulator (cs_next / cs_done, called by tb_cosim.vhd) and the driver thread (call)
static pthread_mutex_t mu = PTHREAD_MUTEX_INITIALIZER;
static pthread_cond_t cv = PTHREAD_COND_INITIALIZER;
static int hs = 0;                       // 0 the driver runs, 1 a request waits for the simulator, 2 the answer waits for the driver
static int rq_op, rq_arg[4], rsp_v;
static uint64_t clocks = 0;               // clocks of the simulation, summed from the 30-bit counter that tb_cosim passes
static uint32_t last_cyc = 0;
static bool thr_started = false;
static pthread_t thr;
static int P_MSCLK = 100000, P_THINK = 12, P_SEED = 1, P_CT = 0;

static void *driver_main(void *);

__attribute__((constructor)) static void read_params(void)
{
    const char *e;
    if ((e = getenv("COSIM_MSCLK"))) P_MSCLK = atoi(e);
    if ((e = getenv("COSIM_THINK"))) P_THINK = atoi(e);
    if ((e = getenv("COSIM_SEED"))) P_SEED = atoi(e);
    if ((e = getenv("COSIM_CARDTRACE"))) P_CT = atoi(e);
    extern uint8_t *arena; extern uint8_t *bounce_p; extern size_t bounce_len;
    arena = (uint8_t *)mmap(0, 66u << 20, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANON, -1, 0);   // (the masters of the bus touch memory from the first clock)
    bounce_p = (uint8_t *)sd_bounce_ptr(); bounce_len = SD_BOUNCE_SECTORS * SD_SECTOR_SIZE;
}
extern "C" int cs_param(int i)
{
    switch (i) { case 0: return P_MSCLK; case 1: return P_THINK; case 3: return P_SEED; case 4: return P_CT; default: return 0; }
}
extern "C" int cs_next(void)
{
    if (!thr_started) {
        thr_started = true;
        pthread_attr_t at; pthread_attr_init(&at); pthread_attr_setstacksize(&at, 256u << 20);
        pthread_create(&thr, &at, driver_main, 0);
    }
    pthread_mutex_lock(&mu);
    while (hs != 1) pthread_cond_wait(&cv, &mu);
    int op = rq_op;
    pthread_mutex_unlock(&mu);
    return op;
}
extern "C" int cs_arg(int i) { return rq_arg[i]; }
extern "C" void cs_done(int res, int cyc)
{
    pthread_mutex_lock(&mu);
    clocks += (uint32_t)(((uint32_t)cyc - last_cyc) & 0x3FFFFFFFu);
    last_cyc = (uint32_t)cyc;
    rsp_v = res; hs = 2;
    pthread_cond_broadcast(&cv);
    pthread_mutex_unlock(&mu);
}
static int call(int op, int a0 = 0, int a1 = 0, int a2 = 0)
{
    pthread_mutex_lock(&mu);
    rq_op = op; rq_arg[0] = a0; rq_arg[1] = a1; rq_arg[2] = a2; hs = 1;
    pthread_cond_broadcast(&cv);
    while (hs != 2) pthread_cond_wait(&cv, &mu);
    hs = 0;
    int r = rsp_v;
    pthread_mutex_unlock(&mu);
    return r;
}
enum { OP_RD = 1, OP_WR, OP_WAIT, OP_SET, OP_GET, OP_FINISH, OP_RESET };
// card and bench parameters (tb_cosim.vhd, operation 4) and counters (operation 5)
enum { S_NCR, S_NAC, S_NACN, S_DLY, S_BUSY, S_KIND, S_SEC, S_TIMES, S_SEQ, S_STUFF, S_RMSEC, S_REMOVED, S_DET, S_PAD, S_FREEZE, S_FRZAT, S_FRZLEN };
enum { G_WROK, G_RMHIT, G_VSS, G_VCMD, G_VBUSY, G_SCKBAD, G_USB, G_ACT, G_INXFER, G_MEMACC };
static void sset(int i, int v) { call(OP_SET, i, v); }
static int  sget(int i) { return call(OP_GET, i); }

static uint64_t now_ms() { return clocks / (uint64_t)P_MSCLK; }
extern "C" uint16_t cosim_timer_ms(void) { return (uint16_t)now_ms(); }
extern "C" uint32_t cosim_clock_ms(void) { return (uint32_t)now_ms(); }
static void sim_wait(uint64_t n) { while (n > 0) { int c = n > 100000000ull ? 100000000 : (int)n; call(OP_WAIT, c); n -= (uint64_t)c; } }
extern "C" void cosim_sleep_ms(unsigned ms) { sim_wait((uint64_t)ms * (uint64_t)P_MSCLK); }

// ------------------------------------------------------------------------------------------------------------------------------------------------------------
// the memory of the memory bus (64 MiB DDR2 window; the driver's static bounce buffer is mapped at BOUNCE_BASE) and the sectors of the card
static const size_t MEMSZ = 64u << 20, ARENA_SZ = 66u << 20;
static const uint32_t BOUNCE_BASE = 0x03E00000u;
uint8_t *arena;
static const int NSEC = 8192;
static uint8_t card[NSEC][512], ref[NSEC][512];
uint8_t *bounce_p; size_t bounce_len;
static int cur_tag = 0;
static uint32_t win_lo, win_hi; static bool win_act = false;
static unsigned eng_oob = 0, contract_viol = 0;
static char cv_first[200];

static uint8_t *mem_ptr(uint32_t a)
{
    if (a >= BOUNCE_BASE && a < BOUNCE_BASE + bounce_len) return bounce_p + (a - BOUNCE_BASE);
    return arena + (a & (MEMSZ - 1));
}
extern "C" int cs_mem_get(int w) { uint32_t v; memcpy(&v, mem_ptr((uint32_t)w << 2), 4); return (int)v; }
extern "C" void cs_mem_put(int w, int d, int be)
{
    uint32_t a = (uint32_t)w << 2;
    uint8_t *p = mem_ptr(a);
    uint32_t v = (uint32_t)d;
    if (cur_tag == 0x18) {                                               // the SD engine: only inside the run the driver started
        if (!win_act || a < win_lo || a >= win_hi) eng_oob++;
    }
    for (int i = 0; i < 4; i++) if (be & (1 << i)) p[i] = (uint8_t)(v >> (8 * i));
}
extern "C" void cs_log(int kind, int a, int b) { (void)b; if (kind == 1) cur_tag = a; }
extern "C" int cs_st_get(int sec, int off) { return card[sec % NSEC][off]; }
extern "C" void cs_st_put(int sec, int off, int v) { card[sec % NSEC][off] = (uint8_t)v; }

extern "C" int cosim_dma_addr(const void *p, int len, uint32_t *a)
{
    const uint8_t *q = (const uint8_t *)p;
    if (len <= 0) return 0;
    uint64_t u;
    if (q >= bounce_p && q + len <= bounce_p + bounce_len) u = BOUNCE_BASE + (uint64_t)(q - bounce_p);
    else if (q >= arena && q < arena + ARENA_SZ) u = (uint64_t)(q - arena);
    else return 0;                                                       // not in the DDR2 window at all
    if ((u & 3) || u >= 0x04000000u || (uint64_t)len > 0x04000000u - u) return 0;   // the same rule as sdio_dma_addr on the board
    *a = (uint32_t)u;
    return 1;
}

// ------------------------------------------------------------------------------------------------------------------------------------------------------------
// the register layer: every access goes to the bus converter; it also watches the driver against the contract (spec 5.9): while the engine is active (as far as the
// driver has seen: STATUS bit 0 read as 1 since the start) the driver writes none of DATA, SPEED, CTRL, SMP (the block drops them and sets STATUS bit 3), and the
// engine writes memory only inside the run the driver started
static uint32_t eng_addr; static unsigned eng_blocks;
static uint64_t n_acc = 0;
static void contract(unsigned off, bool wr)
{
    if (!win_act) return;
    bool locked = off < 0x0C || off == 0x14;          // DATA (any alias), SPEED, CTRL (read: DATA only collides), SMP
    if (!wr && !(off < 4)) locked = false;
    if (locked) { if (!contract_viol) snprintf(cv_first, sizeof cv_first, "%s of offset 0x%02x while the engine was active", wr ? "write" : "read", off); contract_viol++; }
}
static long trace_n = -1; static FILE *R;
static void tr(char k, unsigned off, unsigned v) { if (trace_n < 0) { const char *e = getenv("COSIM_TRACE"); trace_n = e ? atol(e) : 0; } if (trace_n > 0 && (long)n_acc <= trace_n) fprintf(R, "T %llu %c %02x %02x clk %llu\n", (unsigned long long)n_acc, k, off, v, (unsigned long long)clocks); }
extern "C" uint8_t cosim_rd8(unsigned off)
{
    contract(off, false);
    n_acc++;
    uint8_t v = (uint8_t)call(OP_RD, (int)off, 1);
    tr('r', off, v);
    if (off == 0x10 && !(v & 1)) win_act = false;
    return v;
}
extern "C" void cosim_wr8(unsigned off, uint8_t v)
{
    contract(off, true);
    n_acc++;
    switch (off) {
    case 0x18: eng_blocks = (eng_blocks & 0xFF00) | v; break;
    case 0x19: eng_blocks = (eng_blocks & 0x00FF) | ((unsigned)v << 8); break;
    case 0x20: eng_addr = (eng_addr & ~0xFFu) | v; break;
    case 0x21: eng_addr = (eng_addr & ~0xFF00u) | ((uint32_t)v << 8); break;
    case 0x22: eng_addr = (eng_addr & ~0xFF0000u) | ((uint32_t)v << 16); break;
    case 0x23: eng_addr = (eng_addr & 0x00FFFFFFu) | ((uint32_t)v << 24); break;
    case 0x10:
        if ((v & 1) && !(v & 4) && !win_act) { win_lo = eng_addr; win_hi = eng_addr + 512u * eng_blocks; win_act = true; }
        break;
    }
    tr('w', off, v);
    call(OP_WR, (int)off, 1, v);
}
extern "C" uint32_t cosim_rd32(unsigned off) { contract(off, false); n_acc++; return (uint32_t)call(OP_RD, (int)off, 4); }
extern "C" void cosim_wr32(unsigned off, uint32_t v) { contract(off, true); n_acc++; call(OP_WR, (int)off, 4, (int)v); }

// ------------------------------------------------------------------------------------------------------------------------------------------------------------
// the test
static int fails = 0;
static char ctx[400];
#define FAILX(...) do { if (fails < 80) { fprintf(R, "FAIL [%s] ", ctx); fprintf(R, __VA_ARGS__); fprintf(R, "\n"); } fails++; } while (0)
static uint64_t rng_s = 88172645463325252ull;
static uint32_t rnd(void) { rng_s ^= rng_s << 13; rng_s ^= rng_s >> 7; rng_s ^= rng_s << 17; return (uint32_t)(rng_s >> 11); }
static int rn(int n) { return (int)(rnd() % (unsigned)n); }
static bool chance(int pct) { return rn(100) < pct; }
static uint32_t hash32(uint32_t x) { x ^= x >> 16; x *= 0x7feb352dU; x ^= x >> 15; x *= 0x846ca68bU; x ^= x >> 16; return x; }

static const int ABUF_OFF = 0x405A34,   // (every byte of the address is different from the others and from zero: a control that swaps two bytes of ADDR must see it)
                  GUARD = 4096, REGION = 0x40000;   // the caller's buffers in the arena
alignas(4) static uint8_t heapbuf[GUARD + REGION + GUARD];                 // a buffer outside the DDR window
static uint8_t canary(size_t i) { return (uint8_t)(0xA5 ^ (i * 31)); }

static void card_default(void)
{
    sset(S_NCR, 1); sset(S_NAC, 1); sset(S_NACN, 0); sset(S_BUSY, 3); sset(S_STUFF, 0xFF); sset(S_KIND, 0); sset(S_TIMES, 1); sset(S_SEC, 0xFFFFFF);
    sset(S_RMSEC, 0xFFFFFF); sset(S_REMOVED, 0); sset(S_DET, 0); sset(S_FREEZE, 0); sset(S_FRZAT, 0x7FFFFFFF);
}
static void card_fill(void)
{
    for (int s = 0; s < NSEC; s++) for (int o = 0; o < 512; o += 4) { uint32_t h = hash32((uint32_t)s * 128u + (uint32_t)o / 4 + 0x1234567u); memcpy(&card[s][o], &h, 4); }
    memcpy(ref, card, sizeof card);
}
struct Cnt { int ss, cmd, busy, sck, usb, rm; unsigned oob, cviol; };
static Cnt cnt_now(void) { Cnt c; c.ss = sget(G_VSS); c.cmd = sget(G_VCMD); c.busy = sget(G_VBUSY); c.sck = sget(G_SCKBAD); c.usb = sget(G_USB); c.rm = sget(G_RMHIT); c.oob = eng_oob; c.cviol = contract_viol; return c; }

static unsigned long long n_calls, n_sectors, n_ok, n_err;

// what the driver said and what is where afterwards. `expect_ok`: the fault is one the driver is meant to recover from (a transient one): the call must say OK.
struct Spec { bool wr; int sec, n, bufk; bool expect_ok; };
static DRESULT do_call(SdCard &sd, const Spec &sp, const char *what)
{
    snprintf(ctx, sizeof ctx, "%s %s sec %d n %d buf %d", what, sp.wr ? "W" : "R", sp.sec, sp.n, sp.bufk);
    size_t len = (size_t)sp.n * 512;
    uint8_t *region = sp.bufk == 4 ? heapbuf : arena + ABUF_OFF - GUARD;          // the guards lie around the buffer; bufk 0-3: arena at that offset, 4: not in the DDR window
    uint8_t *b = region + GUARD + (sp.bufk == 4 ? 0 : sp.bufk);
    for (size_t i = 0; i < GUARD; i++) { region[i] = canary(i); b[len + i] = canary(len + i); }
    static std::vector<uint8_t> want; want.resize(len);
    if (sp.wr) { for (size_t i = 0; i < len; i += 4) { uint32_t h = rnd(); memcpy(&want[i], &h, 4); } memcpy(b, want.data(), len); }
    else memset(b, 0x77, len);
    Cnt c0 = cnt_now();
    DRESULT r = sp.wr ? sd.write(b, (uint32_t)sp.sec, sp.n) : sd.read(b, (uint32_t)sp.sec, sp.n);
    n_calls++; n_sectors += sp.n; if (r == RES_OK) n_ok++; else n_err++;
    Cnt c1 = cnt_now();
    if (c1.ss != c0.ss) FAILX("SSn raised inside a multi-block transfer (%d times)", c1.ss - c0.ss);
    if (c1.cmd != c0.cmd) FAILX("a command (not CMD12) sent to a card inside a transfer (%d times)", c1.cmd - c0.cmd);
    if (c1.busy != c0.busy) FAILX("a token or command sent to a busy card (%d times)", c1.busy - c0.busy);
    if (c1.sck != c0.sck) FAILX("SCK stood still inside a byte while the engine ran (%d)", c1.sck - c0.sck);
    if (c1.usb != c0.usb) FAILX("the SD engine's answers were taken by the USB block (%d)", c1.usb - c0.usb);
    if (c1.oob != c0.oob) FAILX("the engine wrote %u words outside the run the driver started", c1.oob - c0.oob);
    if (c1.cviol != c0.cviol) FAILX("the driver broke the register contract: %s (%u times)", cv_first, c1.cviol - c0.cviol);
    for (size_t i = 0; i < GUARD; i++) {
        if (region[i] != canary(i)) { FAILX("the byte %zu before the buffer changed", i); break; }
        if (b[len + i] != canary(len + i)) { FAILX("the byte %zu after the buffer changed", i); break; }
    }
    if (sp.expect_ok && r != RES_OK) FAILX("the call said %d, a transient fault must be recovered from", (int)r);
    // the card against the reference
    for (int s = 0; s < NSEC; s++) {
        bool inside = s >= sp.sec && s < sp.sec + sp.n;
        if (!inside) { if (memcmp(card[s], ref[s], 512)) { FAILX("sector %d outside the call changed", s); memcpy(ref[s], card[s], 512); } }
        else if (sp.wr) {
            const uint8_t *nw = &want[(size_t)(s - sp.sec) * 512];
            bool is_new = !memcmp(card[s], nw, 512), is_old = !memcmp(card[s], ref[s], 512);
            if (r == RES_OK && !is_new) FAILX("write said OK, sector %d is not what was written", s);
            if (!is_new && !is_old) FAILX("sector %d holds neither the old nor the new data", s);
            memcpy(ref[s], card[s], 512);
        } else if (memcmp(card[s], ref[s], 512)) { FAILX("a read changed sector %d", s); memcpy(ref[s], card[s], 512); }
    }
    if (!sp.wr && r == RES_OK) {
        for (int i = 0; i < sp.n; i++) if (memcmp(b + (size_t)i * 512, ref[sp.sec + i], 512)) { FAILX("read said OK, sector %d of the call is wrong", i); break; }
    }
    return r;
}

static void sim_status(const char *tag)
{
    fprintf(R, "  %-30s sim %.3f s (%llu clocks), %llu register accesses, %llu calls, %llu sectors\n", tag, (double)clocks / 1e8, (unsigned long long)clocks, (unsigned long long)n_acc, n_calls, n_sectors);
    fflush(R);
}
static const char *mode_name(int m) { static const char *n[] = { "no block", "engine 25 MHz", "engine 12.5 MHz", "byte mode (no sample point)", "engine off after a fault" }; return n[m < 5 ? m : 0]; }
static void show_stats(const char *tag)
{
    fprintf(R, "  %-30s mode %d (%s), smp %d, map25 %x, map12 %x | %u runs, %u blocks, %u bounced, collisions %u, faults:", tag, sd_stats.eng_mode, mode_name(sd_stats.eng_mode), sd_stats.eng_smp, sd_stats.eng_map25, sd_stats.eng_map12,
            sd_stats.eng_xfers, sd_stats.eng_blocks, sd_stats.eng_bounced, sd_stats.eng_collisions);
    for (int i = 0; i < 10; i++) if (sd_stats.eng_fault[i]) fprintf(R, " [%d]=%u", i, sd_stats.eng_fault[i]);
    fprintf(R, " | %u step-downs, %u refused\n", sd_stats.eng_stepdowns, sd_stats.eng_refused_fallbacks);
    fflush(R);
}

static void set_delay(int dly, int pad) { sset(S_DLY, dly); sset(S_PAD, pad); }   // in units of 100 ps
static bool start_card(SdCard &sd, const char *what)
{
    snprintf(ctx, sizeof ctx, "init %s", what);
    Cnt c0 = cnt_now();
    int rc = sd.init();
    Cnt c1 = cnt_now();
    if (rc != 0) { FAILX("init failed (%d)", rc); return false; }
    if (c1.ss != c0.ss || c1.cmd != c0.cmd || c1.busy != c0.busy) FAILX("protocol violation in init (ss %d cmd %d busy %d)", c1.ss - c0.ss, c1.cmd - c0.cmd, c1.busy - c0.busy);
    if (c1.cviol != c0.cviol) FAILX("contract: %s", cv_first);
    return true;
}
// the card manager's work after a call: a card that was given up, taken out or left busy is started again
static int rm_seen = 0;
static void restore(SdCard &sd, const char *what)
{
    int rm = sget(G_RMHIT);
    sset(S_KIND, 0); sset(S_RMSEC, 0xFFFFFF); sset(S_SEQ, 0);
    if (rm != rm_seen) { rm_seen = rm; sset(S_REMOVED, 0); sset(S_DET, 0); sim_wait(2000); start_card(sd, what); }
    else if (sd.is_dead()) start_card(sd, what);
}

// ---- A: the sample point search of cards with an output delay of 0 / 7 / 14 ns and more, with pad delays
struct Cfg { int dly, pad; };      // 100 ps units
static void run_sweep(std::vector<Cfg> &one_point, std::vector<Cfg> &none_point)
{
    fprintf(R, "A: sample point search (a new driver object, init, then a 16-sector read, for every delay)\n");
    for (int pad : { 0, 50 })
        for (int dly : { 0, 70, 140, 200, 260, 320, 380, 440, 500, 600, 700, 800 }) {
            set_delay(dly, pad);
            SdCard sd; memset(&sd_stats, 0, sizeof sd_stats);
            char t[80]; snprintf(t, sizeof t, "dly %.1f pad %.1f ns", dly / 10.0, pad / 10.0);
            if (!start_card(sd, t)) continue;
            show_stats(t);
            int bits = __builtin_popcount(sd_stats.eng_map25 & 15);
            if (sd_stats.eng_mode == 1 && bits == 1) one_point.push_back({ dly, pad });
            if (sd_stats.eng_mode == 3) none_point.push_back({ dly, pad });
            Spec sp = { false, 100, 16, 0, false };
            DRESULT r = do_call(sd, sp, t);
            if (sd_stats.eng_mode != 3 && r != RES_OK) FAILX("the read after the search failed (%d)", (int)r);
            if (sd_stats.eng_mode == 3 && r != RES_OK) fprintf(R, "  (%s: byte mode, the read said %d)\n", t, (int)r);
            sim_status(t);
        }
}

// ---- B: sizes
static void run_sizes(SdCard &sd, const char *tag, bool full)
{
    static const int ns_full[] = { 1, 2, 3, 127, 128, 129, 256, 300 }, ns_short[] = { 1, 3, 129 };
    std::vector<int> nl(full ? ns_full : ns_short, full ? ns_full + 8 : ns_short + 3);
    for (int wr = 0; wr < 2; wr++) for (int n : nl) for (int bufk : { 0, 1, 2, 4 }) for (int where = 0; where < 2; where++) {
        int sec = where == 0 ? 17 + rn(400) : NSEC - n;
        if (n > 3 && bufk != 0 && where == 1) continue;            // (the large counts at the end of the card are done with the aligned buffer only: the run stays short)
        Spec sp = { wr != 0, sec, n, bufk, false };
        DRESULT r = do_call(sd, sp, tag);
        if (r != RES_OK) FAILX("a call without a fault said %d", (int)r);
    }
    for (int i = 0; i < 6; i++) { Spec sp = { true, i == 5 ? NSEC - 1 : 20 + rn(300), 1, i % 5 == 4 ? 4 : i % 4, false }; if (do_call(sd, sp, tag) != RES_OK) FAILX("single write failed"); }
    sim_status(tag);
}

// ---- C: every fault once in each direction at a random sector of the call
enum { K_CRC = 1, K_ERRTOK, K_NOTOK, K_RESP0B, K_RESP0D, K_BUSY, K_REMOVE, K_NKIND };
static const char *kind_name[] = { "", "CRC", "error token", "token timeout", "data response 0x0B", "data response 0x0D", "busy too long", "removal" };
static void apply_fault(int kind, int sec, int times)
{
    if (kind == K_REMOVE) { sset(S_RMSEC, sec); return; }
    sset(S_KIND, kind); sset(S_SEC, sec); sset(S_TIMES, times); sset(S_SEQ, 0);
}
static void run_faults(SdCard &sd, const char *tag, int n_per)
{
    static const int ns[] = { 1, 5, 40, 129, 300 };
    for (int wr = 0; wr < 2; wr++) {
        for (int kind = 1; kind <= 7; kind++) {
            if (kind <= 3 && wr) continue;                          // read faults
            if (kind >= 4 && kind <= 6 && !wr) continue;            // write faults
            for (int k = 0; k < n_per; k++) {
                int n = ns[rn(5)];
                if (kind == K_REMOVE && n < 2) n = 2;
                int sec = 200 + rn(NSEC - 400 - n), at = sec + rn(n);
                bool transient = kind != K_BUSY && kind != K_REMOVE;
                apply_fault(kind, at, 1);
                char t[160]; snprintf(t, sizeof t, "%s %s fault at %d of %d", tag, kind_name[kind], at - sec, n);
                Spec sp = { wr != 0, sec, n, rn(3) == 0 ? 4 : rn(2), transient };
                DRESULT r = do_call(sd, sp, t);
                if (kind == K_BUSY && r == RES_OK) FAILX("a card that stays busy for good: the write said OK");
                if (kind == K_REMOVE && r == RES_OK) FAILX("the card was taken out in the middle of the call and the call said OK");
                restore(sd, t);
                Spec chk = { false, sec, std::min(n, 8), 0, false };    // the next call on the restored card must work
                DRESULT r2 = do_call(sd, chk, "after the fault");
                if (r2 != RES_OK) FAILX("the call after the fault said %d", (int)r2);
            }
        }
    }
    sim_status(tag);
}

// ---- the random soak (like tests/hostapp/test_sdrandom.cc, at the pins)
static void run_soak(SdCard &sd, int calls, const char *tag)
{
    for (int i = 1; i <= calls; i++) {
        bool wr = chance(50);
        int len = chance(60) ? 1 + rn(8) : chance(70) ? 9 + rn(40) : 50 + rn(260);
        int sec = chance(10) ? NSEC - len : 100 + rn(NSEC - 200 - len);
        int bufk = rn(6); if (bufk >= 4) bufk = (bufk == 5) ? 4 : rn(4);
        char t[200]; snprintf(t, sizeof t, "%s #%d", tag, i);
        int kind = 0; bool transient = false;
        if (chance(35)) {
            kind = 1 + rn(7);
            if (wr && kind <= 3) kind += 3;
            if (!wr && kind >= 4 && kind <= 6) kind -= 3;
            int at = sec + rn(len);
            transient = kind != K_BUSY && kind != K_REMOVE;
            apply_fault(kind, at, 1);
            size_t l = strlen(t); snprintf(t + l, sizeof t - l, " %s@%d", kind_name[kind], at - sec);
        }
        Spec sp = { wr, sec, len, bufk, transient };
        DRESULT r = do_call(sd, sp, t);
        if (kind == K_REMOVE && r == RES_OK) FAILX("removal in the call and the call said OK");
        restore(sd, t);
        if (fails > 60) break;
    }
    sim_status(tag);
}

// ---- F: fault 9, the memory is silent. A short silence (30 ms) only delays the run; a long one (200 ms, more than the 128 ms the block waits) ends the run with fault 9: the call is
// finished in byte mode (a transient fault: OK), the engine is off for the session, the next call works and so does a new init.
static void run_memsilent(SdCard &sd, const char *tag)
{
    for (int wr = 0; wr < 2; wr++) for (int n : { 1, 40, 129 }) for (int len_ms : { 30, 200 }) {
        if (!sd.is_dead() && sd_stats.eng_mode != 1) { char t[100]; snprintf(t, sizeof t, "%s again", tag); start_card(sd, t); }
        sset(S_FRZAT, sget(G_MEMACC) + 20 + rn(200)); sset(S_FRZLEN, len_ms * P_MSCLK);
        unsigned f9 = sd_stats.eng_fault[9];
        char t[160]; snprintf(t, sizeof t, "%s %s n %d silent %d ms", tag, wr ? "write" : "read", n, len_ms);
        Spec sp = { wr != 0, 300 + rn(2000), n, n == 1 ? 4 : rn(2), true };
        do_call(sd, sp, t);
        sset(S_FRZAT, 0x7FFFFFFF); sim_wait((uint64_t)len_ms * P_MSCLK + 1000);
        if (len_ms == 30 && (sd_stats.eng_fault[9] != f9 || sd_stats.eng_mode != 1)) FAILX("a silence of 30 ms must not end the run (fault 9 %u -> %u, mode %d)", f9, sd_stats.eng_fault[9], sd_stats.eng_mode);
        if (len_ms == 200 && n > 1 && sd_stats.eng_fault[9] == f9) FAILX("a silence of 200 ms did not end the run with fault 9 (the silence may have fallen outside the run)");
        Spec chk = { false, 400, 4, 0, false };
        if (do_call(sd, chk, "after the silence") != RES_OK) FAILX("the call after the silence said not OK");
    }
    sim_status(tag);
}

// ---- R: no reset of the RTL between two starts of the driver. The first driver's engine is left running in the middle of a read (or a write) the way an application that is replaced
// leaves it (nothing quiesced it); a second driver object starts from there: init must stop the engine and the card's transfer, then everything works. Then the block gets its reset pulse and a third start works.
static void run_left_running(const char *tag)
{
    for (int wr = 0; wr < 2; wr++) {
        char t[120]; snprintf(t, sizeof t, "%s %s left running", tag, wr ? "write" : "read");
        SdCard sd1; memset(&sd_stats, 0, sizeof sd_stats);
        if (!start_card(sd1, t)) return;
        uint32_t place = 777;
        snprintf(ctx, sizeof ctx, "%s", t);
        sdio_hold_ss(true);
        uint8_t r1 = sd1.command(wr ? CMDMULTIWRITE : CMDMULTIREAD, (uint16_t)(place >> 16), (uint16_t)place);
        if (r1 != 0) { FAILX("raw command said %02x", r1); sdio_hold_ss(false); continue; }
        if (wr) { SDIO_DATA = 0xFF; }
        uint32_t a = 0x00500000;
        for (int i = 0; i < 4; i++) SDIO_REG8(SDIO_E_ADDR + i) = (uint8_t)(a >> (8 * i));
        SDIO_REG8(SDIO_E_BLOCKS) = 40; SDIO_REG8(SDIO_E_BLOCKS + 1) = 0;
        SDIO_REG8(SDIO_E_TOKEN_MS) = 100; SDIO_REG8(SDIO_E_TOKEN_MS + 1) = 0;
        SDIO_REG8(SDIO_E_BUSY_MS) = 250; SDIO_REG8(SDIO_E_BUSY_MS + 1) = 0;
        SDIO_REG8(SDIO_E_CMD) = wr ? (SDIO_E_START | SDIO_E_WRITE) : SDIO_E_START;
        sim_wait(3 * P_MSCLK);                                              // a few blocks are through (a block is 0.2 ms at 25 MHz)
        if (!sget(G_ACT)) FAILX("the engine of the first driver is not running (the scenario left nothing behind)");
        // (the first driver object is gone: no destructor stops anything; the RTL is not reset)
        memcpy(ref, card, sizeof card);                                     // a write that was cut may have programmed sectors: the reference follows
        SdCard sd2;
        {   // (the card is still in the first driver's transfer: closing it needs SSn to go up, so the counters of "inside a transfer" are looked at, not failed on; what has to hold is the result)
            Cnt c0 = cnt_now(); int rc = sd2.init(); Cnt c1 = cnt_now();
            fprintf(R, "  %s: second init rc %d (SSn up %d, commands in a transfer %d, to a busy card %d)\n", t, rc, c1.ss - c0.ss, c1.cmd - c0.cmd, c1.busy - c0.busy);
            if (rc != 0) { FAILX("the second init failed (%d)", rc); return; }
            if (c1.busy != c0.busy) FAILX("a command or token sent to a busy card in the second init");
            if (c1.cviol != c0.cviol) FAILX("contract: %s", cv_first);
        }
        if (sget(G_ACT)) FAILX("the engine was still active after the second init");
        memcpy(ref, card, sizeof card);
        Spec rd = { false, 900, 16, 0, false }; if (do_call(sd2, rd, t) != RES_OK) FAILX("a read after the second start failed");
        Spec w = { true, 1000, 5, 1, false };   if (do_call(sd2, w, t) != RES_OK) FAILX("a write after the second start failed");
        show_stats(t);
    }
    call(OP_RESET);                                                          // the reset pulse of the block, then a third start
    SdCard sd3; memset(&sd_stats, 0, sizeof sd_stats);
    if (start_card(sd3, "after the reset pulse")) { Spec rd = { false, 1200, 33, 2, false }; if (do_call(sd3, rd, "R3") != RES_OK) FAILX("a read after the reset pulse failed"); Spec w = { true, 1300, 33, 0, false }; if (do_call(sd3, w, "R3") != RES_OK) FAILX("a write after the reset pulse failed"); }
    sim_status(tag);
}


static void *driver_main(void *)
{
    R = fdopen(dup(2), "w");
    const char *e;
    const char *scen = (e = getenv("COSIM_SCEN")) ? e : "ABCFHR";
    long calls = (e = getenv("COSIM_CALLS")) ? atol(e) : 200;
    if ((e = getenv("COSIM_SEED"))) rng_s ^= (uint64_t)atoll(e) * 0x9E3779B97F4A7C15ull;
    card_fill(); card_default();
    sim_wait(100);
    fprintf(R, "COSIM: ms = %d clocks, think %d clocks, scenarios %s\n", P_MSCLK, P_THINK, scen);
    memset(&sd_stats, 0, sizeof sd_stats);
    std::vector<Cfg> one, none;
    if (strchr(scen, 'S')) { set_delay(getenv("COSIM_SDLY") ? atoi(getenv("COSIM_SDLY")) : 70, 0); SdCard sd; if (start_card(sd, "S")) { for (int wr = 0; wr < 2; wr++) for (int n : { 1, 129 }) { Spec sp = { wr != 0, n == 1 ? NSEC - 1 : 300, n, n == 1 ? 1 : 0, false }; if (do_call(sd, sp, "S") != RES_OK) FAILX("S: the call said not OK"); } Spec sp = { false, 400, 3, 0, false }; do_call(sd, sp, "S"); show_stats("S"); unsigned ef = 0; for (int i = 0; i < 10; i++) ef += sd_stats.eng_fault[i]; if (ef || sd_stats.eng_stepdowns || sd_stats.eng_xfers < 4) FAILX("S: a clean run must not fault the engine (%u faults, %u step-downs, %u runs)", ef, sd_stats.eng_stepdowns, sd_stats.eng_xfers); } }
    if (strchr(scen, 'Z')) { set_delay(getenv("COSIM_ZDLY") ? atoi(getenv("COSIM_ZDLY")) : 70, 0); SdCard sd; start_card(sd, "Z"); show_stats("Z"); if (getenv("COSIM_ZDLY")) { Spec sp = { false, 100, 16, 0, false }; do_call(sd, sp, "Z"); Spec w1 = { true, 50, 1, 0, false }; do_call(sd, w1, "Z"); show_stats("Z"); } SdCard sd2; start_card(sd2, "Z2"); show_stats("Z2"); }
    if (strchr(scen, 'A')) run_sweep(one, none);
    if (strchr(scen, 'R')) { set_delay(70, 0); run_left_running("R"); }
    if (strpbrk(scen, "BCFH")) {
        for (int dly : { 0, 70, 140 }) for (int pad : { 0, 50 }) {
            if (!strchr(scen, 'B') && !(dly == 70 && pad == 0)) continue;
            set_delay(dly, pad);
            char t[80]; snprintf(t, sizeof t, "dly %.1f pad %.1f", dly / 10.0, pad / 10.0);
            SdCard sd; memset(&sd_stats, 0, sizeof sd_stats);
            if (!start_card(sd, t)) continue;
            show_stats(t);
            if (strchr(scen, 'B')) { run_sizes(sd, t, dly == 70 && pad == 0); show_stats(t); }
            if (strchr(scen, 'C') && dly == 70 && pad == 0) { run_faults(sd, "C", 2); show_stats(t); }
            if (strchr(scen, 'F') && dly == 70 && pad == 0) { run_memsilent(sd, "F"); show_stats(t); }
            if (strchr(scen, 'H') && dly == 70 && pad == 0) { run_soak(sd, (int)calls, "H soak"); show_stats(t); }
        }
    }
    fprintf(R, "COSIM RESULT: %s (%d failures; %llu calls, %llu sectors, %llu ok, %llu errors reported)\n", fails ? "FAIL" : "PASS", fails, n_calls, n_sectors, n_ok, n_err);
    fflush(R);
    call(OP_FINISH);
    _exit(fails ? 1 : 0);
    return 0;
}
