// T317 P1 (#232): the application's side of the Amiga 1200 measurement core's IDE trace (cores/amiga1200/app/lib/amiga1200_trc.cc) on the A1200's record.
// PageIo is the gateware's register page 2 as cores/amiga1200/rtl/amiga_trc.v decodes it (ID, status, the ring's head, the latched microsecond counter, the
// event registers) on top of the Amiga model; the records it pushes are packed as the RTL packs them. The service runs through the real operations
// (amiga.poll, amiga.trace_save), the image through a CoreFs that calls the FastSeek table before each access as fm_fs.cc does. The file the lib writes is
// checked field by field, then read by the decoder cores/amiga1200/tools/a1200trc.py.
#include "check.h"
#include "amiga_model.h"
#include "engines.h"
#include "ops_glue.h"
#include "fastseek_api.h"
#include <deque>
#include <vector>
#include <stdlib.h>
#include <unistd.h>

// ---- the gateware's page 2 ------------------------------------------------------------------------------------------------------------------------
struct PageIo : AmigaIo {
    struct Rec { uint8_t b[9]; };
    std::deque<Rec> ring;
    uint8_t arg[4] = { 0, 0, 0, 0 };
    uint32_t latched = 0;
    bool lost = false;                         // the ring's lost flag: set by the test, cleared by the write to 2005
    uint64_t post_us = 0;
    // 72 bits: type [71:66], time in microseconds [65:34], payload [33:0], byte 0 = bits 71:64
    void push(uint32_t ty, uint64_t pl)
    {
        uint32_t t = (uint32_t)us;
        Rec r;
        r.b[0] = (uint8_t)(ty << 2 | t >> 30);
        r.b[1] = (uint8_t)(t >> 22);
        r.b[2] = (uint8_t)(t >> 14);
        r.b[3] = (uint8_t)(t >> 6);
        r.b[4] = (uint8_t)((t & 0x3F) << 2 | (pl >> 32 & 3));
        r.b[5] = (uint8_t)(pl >> 24);
        r.b[6] = (uint8_t)(pl >> 16);
        r.b[7] = (uint8_t)(pl >> 8);
        r.b[8] = (uint8_t)pl;
        ring.push_back(r);
    }
    // amiga_sdc posts a request: the mailbox (status with the tag in b7:4, the LBA) and the POST record {tag 4, write, drive 2, lba 27}
    void post_req(int unit, bool write, uint32_t lba, uint8_t tag)
    {
        post(unit, write, lba);
        regs[AM_MBOX_STATUS] |= (uint8_t)(tag << 4);
        post_us = us;
        push(5, (uint64_t)tag << 30 | (uint64_t)write << 29 | (uint64_t)unit << 27 | (lba & 0x7FFFFFF));
    }
    uint8_t rd(uint32_t reg)
    {
        if (reg >= 0x2000 && reg < 0x3000) {
            if (reg < 0x2004) {
                return (uint8_t)"T232"[reg - 0x2000];
            }
            if (reg == 0x2004) {
                return (uint8_t)((ring.empty() ? 0 : 1) | (lost ? 2 : 0));
            }
            if (reg >= 0x2010 && reg <= 0x2018) {
                uint8_t v = ring.empty() ? 0 : ring.front().b[reg - 0x2010];
                if (reg == 0x2018 && !ring.empty()) {
                    ring.pop_front();
                }
                return v;
            }
            if (reg >= 0x2020 && reg <= 0x2023) {
                if (reg == 0x2020) {
                    latched = (uint32_t)us;
                }
                return (uint8_t)(latched >> (8 * (reg - 0x2020)));
            }
            return 0;
        }
        return AmigaIo::rd(reg);
    }
    void wr(uint32_t reg, uint8_t v)
    {
        if (reg >= 0x2000 && reg < 0x3000) {
            if (reg == 0x2005) {
                lost = false;
            } else if (reg >= 0x2030 && reg <= 0x2033) {
                arg[reg - 0x2030] = v;
            } else if (reg == 0x2034) {
                push(32 + (v & 31), (uint32_t)arg[0] | (uint32_t)arg[1] << 8 | (uint32_t)arg[2] << 16 | (uint32_t)arg[3] << 24);
            }
            return;
        }
        AmigaIo::wr(reg, v);
        if (reg == AM_MBOX_DONE) {                 // the DONE as it reaches sys_clk: {tag 4, microseconds since the POST 30}
            push(6, (uint64_t)(v >> 4) << 30 | ((us - post_us) & 0x3FFFFFFF));
        }
    }
};

// ---- the FastSeek table: the map is built (60 ms) at the first access that does not continue the one before ----------------------------------------
static PageIo *g_io;
static uint32_t g_live;
static uint64_t g_end;
static int g_state;
static void *fk_make(void) { return &g_state; }
static void fk_access(void *, FIL *, uint64_t off, uint32_t len, bool, const char *)
{
    if (off != g_end && !g_live) {
        g_live = 1;
        g_io->advance(60000);
    }
    g_end = off + len;
}
static void fk_destroy(void *) { }
static uint32_t fk_live(void) { return g_live; }
static const FastSeekApi g_fake = { sizeof(FastSeekApi), fk_make, fk_access, fk_destroy, fk_live, fk_live };
static const FastSeekApi *g_set;
const FastSeekApi *fastseek_table(void) { return &g_fake; }
void fm_fs_set_fastseek(const FastSeekApi *api) { g_set = api; }
static const char TAIL[] = "[test] the console's tail\n";
int diag_log_tail(char *out, int max)
{
    int n = (int)sizeof(TAIL) - 1 < max ? (int)sizeof(TAIL) - 1 : max;
    memcpy(out, TAIL, (size_t)n);
    return n;
}

// the image's files through the table that is set, as fm_fs.cc's FmFile calls it before each read or write
struct SeekFile : CoreFile {
    CoreFile *in;
    void *st;
    std::string name;
    SeekFile(CoreFile *f, const char *p) : in(f), st(g_set ? g_set->make() : 0), name(p) { }
    ~SeekFile() { if (g_set && st) g_set->destroy(st); }
    uint64_t size() { return in->size(); }
    bool writable() { return in->writable(); }
    bool read(uint64_t off, void *buf, uint32_t len) { if (g_set) g_set->access(st, 0, off, len, false, name.c_str()); return in->read(off, buf, len); }
    bool write(uint64_t off, const void *buf, uint32_t len) { if (g_set) g_set->access(st, 0, off, len, true, name.c_str()); return in->write(off, buf, len); }
    bool sync() { return in->sync(); }
};
struct SeekFs : CoreFs {
    FakeFs *in;
    bool lose_on_save = false;                     // S6: the gateware ring overflows while the next file is written
    bool tell_free = false;                        // S7: the medium tells its free space (FakeFs cannot)
    uint64_t free_b = 0;
    explicit SeekFs(FakeFs *f) : in(f) { }
    int list(const char *d, FsEntry *o, int m) { return in->list(d, o, m); }
    bool stat(const char *p, uint64_t *s, bool *d) { return in->stat(p, s, d); }
    int load(const char *p, void *b, uint32_t m) { return in->load(p, b, m); }
    bool save(const char *p, const void *b, uint32_t n) { if (lose_on_save) { g_io->lost = true; lose_on_save = false; } return in->save(p, b, n); }
    bool free_bytes(const char *, uint64_t *o) { if (tell_free) *o = free_b; return tell_free; }
    bool remove(const char *p) { return in->remove(p); }
    bool mkdir(const char *p) { return in->mkdir(p); }
    CoreFile *open(const char *p, bool rw) { CoreFile *f = in->open(p, rw); return f ? new SeekFile(f, p) : 0; }
    void close(CoreFile *f) { SeekFile *s = (SeekFile *)f; in->close(s->in); delete s; }
};

// ---- the reference: the bench's ck_words (cores/amiga1200/sim/sdc/tb_sdc.sv), written again here ----------------------------------------------------
static uint32_t ref_ck(const uint8_t *s, bool swap)
{
    uint32_t ck = 0;
    for (int k = 0; k < 256; k++) {
        uint32_t w = swap ? ((uint32_t)s[2 * k + 1] << 8 | s[2 * k]) : ((uint32_t)s[2 * k] << 8 | s[2 * k + 1]);
        ck = (((ck << 1) & 0x7FFFFF) | (ck >> 22)) + w;
        ck &= 0x7FFFFF;
    }
    return ck;
}

struct FRec { uint32_t ty, t, seq; uint64_t pl; };
struct TrcFile { bool ok; uint32_t hsize, nrec, reason, us, flags, nfirst; std::vector<FRec> recs; std::string text; };

static uint32_t le32(const uint8_t *p) { return (uint32_t)p[0] | (uint32_t)p[1] << 8 | (uint32_t)p[2] << 16 | (uint32_t)p[3] << 24; }

static TrcFile parse(const std::vector<uint8_t> &d)
{
    TrcFile f = TrcFile();
    f.ok = d.size() >= 32 && !memcmp(d.data(), "A12TRC\x01\x00", 8);
    if (!f.ok) {
        return f;
    }
    f.hsize = le32(&d[8]); f.nrec = le32(&d[12]); f.reason = le32(&d[16]); f.us = le32(&d[20]); f.flags = le32(&d[24]); f.nfirst = le32(&d[28]);
    size_t off = f.hsize;
    for (uint32_t i = 0; i < f.nrec && off + 16 <= d.size(); i++, off += 16) {
        const uint8_t *b = &d[off];
        FRec r;
        r.ty = b[0] >> 2;
        r.t = (uint32_t)(b[0] & 3) << 30 | (uint32_t)b[1] << 22 | (uint32_t)b[2] << 14 | (uint32_t)b[3] << 6 | b[4] >> 2;
        r.pl = (uint64_t)(b[4] & 3) << 32 | (uint64_t)b[5] << 24 | (uint64_t)b[6] << 16 | (uint64_t)b[7] << 8 | b[8];
        f.ok = f.ok && !b[9] && !b[10] && !b[11];
        r.seq = le32(b + 12);
        f.recs.push_back(r);
    }
    f.text.assign(d.begin() + (long)off, d.end());
    return f;
}

static int count_ty(const TrcFile &f, uint32_t ty)
{
    int n = 0;
    for (const FRec &r : f.recs) n += r.ty == ty;
    return n;
}

// the decoder on the file's bytes: its output, and its exit code in *rc
static std::string decode(const std::vector<uint8_t> &d, const char *opts, int *rc)
{
    char path[] = "/tmp/a12trc_unit_XXXXXX";
    int fd = mkstemp(path);
    if (fd < 0) { *rc = -1; return ""; }
    CHECK_EQ(write(fd, d.data(), d.size()), (long long)d.size());
    close(fd);
    std::string cmd = std::string("python3 -I '") + COREAPP_DIR + "/../cores/amiga1200/tools/a1200trc.py' " + opts + " '" + path + "' 2>&1";
    FILE *p = popen(cmd.c_str(), "r");
    std::string out;
    char buf[4096];
    size_t n;
    while (p && (n = fread(buf, 1, sizeof(buf), p)) > 0) out.append(buf, n);
    *rc = p ? pclose(p) : -1;
    unlink(path);
    return out;
}

static bool has(const std::string &s, const char *what)
{
    bool y = s.find(what) != std::string::npos;
    if (!y) printf("missing \"%s\" in:\n%s\n", what, s.c_str());
    return y;
}

static void poll(CoreCtx *c)
{
    OpResult pr;
    CHECK_EQ(ops_call(c, "amiga.poll", 0, 0, &pr), 0);
}

static std::vector<uint8_t> sector_of(FakeFs &fs, uint32_t lba)
{
    std::vector<uint8_t> &img = fs.files["/usb0/hd/a.hdf"];
    return std::vector<uint8_t>(img.begin() + (long)lba * 512, img.begin() + (long)lba * 512 + 512);
}

int main()
{
    FakeFs fs;
    std::vector<uint8_t> img(512 * 64);
    for (size_t i = 0; i < img.size(); i++) img[i] = (uint8_t)(i * 7 + i / 512 * 13 + 1);
    fs.put("/usb0/hd/a.hdf", img);
    char msg[200];

    // ---- a bitstream without the trace: nothing is installed, the task says so
    {
        AmigaRig r(&fs);
        CHECK_EQ(r.c.desc->init(&r.c, msg, sizeof(msg)), 0);
        CHECK(r.c.io == &r.io);                                          // no wrapper
        CHECK(g_set == 0);                                               // no FastSeek wrapper
        OpResult res;
        CHECK(ops_call(&r.c, "amiga.trace_save", 0, 0, &res) != 0);
        CHECK(has(res.msg, "no IDE trace"));
    }

    AmigaRig r(&fs);
    PageIo io;
    g_io = &io;
    r.c.io = &io;
    SeekFs sfs(&fs);
    r.c.fs = &sfs;
    io.advance(1000);

    // ---- S1: the trace is there: the wrappers go in, START; the mount, the reset, three reads (the third out of order: the link map is built in it), the task
    CHECK_EQ(r.c.desc->init(&r.c, msg, sizeof(msg)), 0);
    CHECK(r.c.io != &io);                                                // the CoreIo wrapper
    CHECK(g_set != 0 && g_set != &g_fake);                               // the FastSeek wrapper
    CHECK_EQ(r.c.desc->release(&r.c, msg, sizeof(msg)), 0);
    io.advance(1000);
    io.push(7, (1u << 7) | (1u << 2));                                   // MACH: Minimig reset, CPU reset out
    io.advance(2000);
    io.push(7, 0);
    poll(&r.c);
    CHECK_EQ(sec_mount(&r.c, 0, "/usb0/hd/a.hdf", msg, sizeof(msg)), 0);
    io.advance(500000);
    io.push(9, (uint64_t)0 << 32 | 64);                                  // MNT: HD0, 64 sectors
    io.push(1, (uint64_t)1 << 33 | (uint64_t)(0x1C >> 1) << 16 | 0x50);   // ACC: a status read
    const uint32_t lbas[3] = { 0, 1, 40 };
    for (int k = 0; k < 3; k++) {
        io.advance(1000);
        io.post_req(0, false, lbas[k], (uint8_t)(k + 1));
        poll(&r.c);
        CHECK(!io.pending());                                            // served
        io.advance(500);
        std::vector<uint8_t> s = sector_of(fs, lbas[k]);
        io.push(3, (uint64_t)1 << 33 | (uint64_t)256 << 23 | ref_ck(s.data(), false));   // DSUM: the Amiga reads 256 words, byte 2i high
    }
    poll(&r.c);
    OpResult res;
    CHECK_EQ(ops_call(&r.c, "amiga.trace_save", 0, 0, &res), 0);
    CHECK(has(res.msg, "/usb0/hd/a1200trc-000.trc"));
    CHECK(r.c.notice_pending && has(r.c.notice, "a1200trc-000.trc"));
    CHECK(fs.files.count("/usb0/hd/a1200trc-000.trc"));
    std::vector<uint8_t> d0 = fs.files["/usb0/hd/a1200trc-000.trc"];
    TrcFile f = parse(d0);
    CHECK(f.ok);
    CHECK_EQ(f.hsize, 32);
    CHECK_EQ(f.reason, 3);
    CHECK_EQ(f.flags, 0);
    CHECK_EQ(f.nfirst, f.nrec);                                          // a short boot: all of it is in the kept part
    CHECK_EQ(f.recs.size(), f.nrec);
    CHECK(f.text == TAIL);
    // the kept part starts at the reset; the sequence numbers count every record the app took since START
    CHECK(!f.recs.empty() && f.recs[0].ty == 7 && (f.recs[0].pl & ((1u << 7) | (1u << 2))));
    for (size_t i = 1; i < f.recs.size(); i++) CHECK_EQ(f.recs[i].seq, f.recs[i - 1].seq + 1);
    CHECK_EQ(f.recs[0].seq, 3);                                          // START, CTRL hold (am_init) and CTRL 0 (am_release) came before the reset
    int imb = -1, ime = -1;
    for (size_t i = 0; i < f.recs.size(); i++) {
        if (f.recs[i].ty == 32 + 6 && imb < 0) imb = (int)i;
        if (f.recs[i].ty == 32 + 7 && imb >= 0 && ime < 0) ime = (int)i;     // the mount clears the unit first (present 0): the announce's comes after the size
    }
    CHECK(imb > 0 && ime > imb);                                         // MOUNT_BEGIN (HD0), then MOUNT_END (HD0, present)
    CHECK(imb > 0 && f.recs[(size_t)imb].pl == 0);
    CHECK(ime > 0 && f.recs[(size_t)ime].pl == 0x100);
    CHECK_EQ(count_ty(f, 32 + 1), 3);                                    // SVC
    CHECK_EQ(count_ty(f, 32 + 9), 1);                                    // LINKMAP
    // each request: SVC, LBA, (LINKMAP, SLOW), STAGED_BE, STAGED_LE, DONE (the gateware's), DONE_WR, in this order, with these arguments
    int k = 0;
    for (size_t i = 0; i < f.recs.size(); i++) {
        if (f.recs[i].ty != 32 + 1) continue;
        CHECK(k < 3);
        if (k >= 3) break;
        std::vector<uint8_t> s = sector_of(fs, lbas[k]);
        uint8_t st = (uint8_t)(1 | (k + 1) << 4);
        std::vector<uint32_t> want_ty = { 33, 34 };
        std::vector<uint32_t> want_arg = { st, lbas[k] };
        if (k == 2) { want_ty.push_back(41); want_arg.push_back(60000); want_ty.push_back(42); want_arg.push_back(60000); }
        want_ty.push_back(35); want_arg.push_back(ref_ck(s.data(), false));
        want_ty.push_back(36); want_arg.push_back(ref_ck(s.data(), true));
        want_ty.push_back(6); want_arg.push_back(0);
        want_ty.push_back(37); want_arg.push_back(lbas[k] << 8 | (uint32_t)(k + 1) << 4);
        for (size_t j = 0; j < want_ty.size(); j++) {
            CHECK(i + j < f.recs.size());
            if (i + j >= f.recs.size()) break;
            const FRec &x = f.recs[i + j];
            CHECK_EQ(x.ty, want_ty[j]);
            if (x.ty == 6) CHECK_EQ(x.pl >> 30, (uint64_t)(k + 1));
            else CHECK_EQ((uint32_t)x.pl, want_arg[j]);
        }
        k++;
    }
    CHECK_EQ(k, 3);
    int rc = 0;
    std::string out = decode(d0, "--verdicts", &rc);
    CHECK_EQ(rc, 0);
    CHECK(has(out, "reason R3 Save IDE trace"));
    CHECK(has(out, "H1 SUPPORTED: the link map build (LINKMAP 60000 us, SLOW 60000 us) ran inside the first out-of-order read HD0 lba 40"));
    CHECK(has(out, "H2 NOT SUPPORTED: no late DONE in the trace (1 resets, 0 of them with a request open)"));

    // ---- S2: R1 (a POST the application never sees, 5 s) and R2 (15 s without a Gayle record after the reset), each once
    io.advance(1000);
    io.push(5, (uint64_t)4 << 30 | 7);                                   // POST tag 4 lba 7, the mailbox shows nothing
    for (int i = 0; i < 52; i++) { io.advance(100000); poll(&r.c); }
    CHECK(fs.files.count("/usb0/hd/a1200trc-001.trc"));
    CHECK(!fs.files.count("/usb0/hd/a1200trc-002.trc"));
    TrcFile f1 = parse(fs.files["/usb0/hd/a1200trc-001.trc"]);
    CHECK(f1.ok && f1.reason == 1 && f1.nrec > f.nrec);
    CHECK(count_ty(f1, 32 + 11) >= 4);                                   // ALIVE every second
    for (int i = 0; i < 100; i++) { io.advance(100000); poll(&r.c); }
    CHECK(fs.files.count("/usb0/hd/a1200trc-002.trc"));
    CHECK(!fs.files.count("/usb0/hd/a1200trc-003.trc"));
    TrcFile f2 = parse(fs.files["/usb0/hd/a1200trc-002.trc"]);
    CHECK(f2.ok && f2.reason == 2);
    CHECK_EQ(count_ty(f2, 32 + 12), 2);                                  // FILE: the R3 write of S1 and the R1 write (a file holds the events before its own)

    // ---- S3: more records than the buffer holds: the first quarter from the reset stays, the rest is the newest, oldest first
    for (int i = 0; i < 70000; i++) {
        io.advance(10);
        io.push(10, (uint64_t)(i & 0xFFFF) << 16);                       // HEART
        if (i % 1000 == 999) poll(&r.c);
    }
    io.lost = true;                                                      // an overflow of the gateware ring: the next file says so, once
    CHECK_EQ(ops_call(&r.c, "amiga.trace_save", 0, 0, &res), 0);
    CHECK(!io.lost);
    TrcFile f3 = parse(fs.files["/usb0/hd/a1200trc-003.trc"]);
    CHECK(f3.ok && f3.reason == 3 && f3.flags == 1);
    CHECK_EQ(f3.nrec, 65536);
    CHECK_EQ(f3.nfirst, 16384);
    CHECK(f3.recs.size() == 65536 && f3.recs[0].ty == 7);
    if (f3.recs.size() == 65536) {
        for (uint32_t i = 1; i < 65536; i++) {
            if (i != 16384) CHECK_EQ(f3.recs[i].seq, f3.recs[i - 1].seq + 1);
        }
        CHECK(f3.recs[16384].seq > f3.recs[16383].seq + 1);              // the records between the parts were not kept
    }

    // ---- S4: R4: a reset in a boot that has a file writes nothing; the next reset after a boot of 2 s without one writes that boot
    io.advance(1000);
    io.lost = true;                                                      // an overflow before the reset: not the next boot's
    io.push(7, 1u << 3);                                                 // keyboard reset
    io.advance(1000);
    io.push(7, 0);
    poll(&r.c);
    CHECK(!io.lost);
    CHECK(!fs.files.count("/usb0/hd/a1200trc-004.trc"));
    for (int i = 0; i < 25; i++) { io.advance(100000); poll(&r.c); }
    io.push(1, (uint64_t)1 << 33 | (uint64_t)(0x1C >> 1) << 16 | 0x50);
    io.advance(1000);
    io.push(7, 1u << 6);                                                 // sys_rst
    poll(&r.c);
    CHECK(fs.files.count("/usb0/hd/a1200trc-004.trc"));
    std::vector<uint8_t> d4 = fs.files["/usb0/hd/a1200trc-004.trc"];
    TrcFile f4 = parse(d4);
    CHECK(f4.ok && f4.reason == 4 && f4.nrec == f4.nfirst && f4.nrec > 2 && f4.flags == 0);
    CHECK(!f4.recs.empty() && f4.recs[0].ty == 7 && f4.recs[0].pl == (1u << 3));   // the boot from the keyboard reset
    CHECK(!f4.recs.empty() && f4.recs.back().ty != 7);                   // the sys_rst record starts the next boot
    out = decode(d4, "", &rc);
    CHECK_EQ(rc, 0);
    CHECK(has(out, "reason R4 reset"));
    CHECK(has(out, "MACH"));
    CHECK(has(out, "ALIVE"));

    // ---- S5: R1 follows the POST's tag: the late DONE of an earlier request (tag 4) does not close the open POST (tag 5); 5 s without DONE(5): R1
    io.advance(1000);
    io.push(7, 0);                                                       // the sys_rst of S4 ends
    io.push(1, (uint64_t)1 << 33 | (uint64_t)(0x1C >> 1) << 16 | 0x50);   // ACC
    io.push(5, (uint64_t)5 << 30 | 9);                                   // POST tag 5 lba 9, the mailbox shows nothing
    io.advance(200);
    io.push(6, (uint64_t)4 << 30 | 300000);                              // DONE tag 4: late, an earlier request's
    for (int i = 0; i < 52; i++) { io.advance(100000); poll(&r.c); }
    CHECK(fs.files.count("/usb0/hd/a1200trc-005.trc"));
    CHECK(!fs.files.count("/usb0/hd/a1200trc-006.trc"));
    TrcFile f5 = parse(fs.files["/usb0/hd/a1200trc-005.trc"]);
    CHECK(f5.ok && f5.reason == 1);

    // ---- S6: what the ring loses while the R4 file is written (1-2 s without a drain) belongs to the next boot: the reset after the file does not
    // clear the flag, the next boot's file says so
    io.advance(1000);
    io.push(7, 1u << 3);                                                 // a reset in a boot that has a file (005): nothing is written
    io.advance(1000);
    io.push(7, 0);
    for (int i = 0; i < 25; i++) { io.advance(100000); poll(&r.c); }     // a boot of 2.5 s without a file
    CHECK(!fs.files.count("/usb0/hd/a1200trc-006.trc"));
    sfs.lose_on_save = true;
    io.push(7, 1u << 3);
    poll(&r.c);
    CHECK(fs.files.count("/usb0/hd/a1200trc-006.trc"));
    CHECK(io.lost);                                                      // not cleared by the reset that followed the file
    TrcFile f6 = parse(fs.files["/usb0/hd/a1200trc-006.trc"]);
    CHECK(f6.ok && f6.reason == 4 && f6.flags == 0);
    io.advance(1000);
    io.push(7, 0);
    io.advance(1000);
    CHECK_EQ(ops_call(&r.c, "amiga.trace_save", 0, 0, &res), 0);
    CHECK(fs.files.count("/usb0/hd/a1200trc-007.trc"));
    TrcFile f7 = parse(fs.files["/usb0/hd/a1200trc-007.trc"]);
    CHECK(f7.ok && f7.reason == 3 && f7.flags == 1);                     // the new boot's file: its first records were lost
    CHECK(!io.lost);

    // ---- S7: R1, R2 and R4 write at most 20 files in a run (5 so far: 001, 002, 004, 005, 006); Save IDE trace is not counted; nothing is written
    // when less than 64 MiB would stay free
    for (int n = 0; n < 17; n++) {                                       // the first reset ends the boot of 007 (nothing), 15 write 008-022, the last is refused
        for (int i = 0; i < 21; i++) { io.advance(100000); poll(&r.c); } // a boot of 2.1 s without a file
        io.push(7, 1u << 3);
        io.advance(1000);
        io.push(7, 0);
        poll(&r.c);
    }
    CHECK(fs.files.count("/usb0/hd/a1200trc-008.trc"));
    CHECK(fs.files.count("/usb0/hd/a1200trc-022.trc"));
    CHECK(!fs.files.count("/usb0/hd/a1200trc-023.trc"));
    CHECK(r.c.notice_pending && has(r.c.notice, "20 automatic files saved, no more"));
    CHECK_EQ(ops_call(&r.c, "amiga.trace_save", 0, 0, &res), 0);
    CHECK(fs.files.count("/usb0/hd/a1200trc-023.trc"));
    sfs.tell_free = true;
    sfs.free_b = (64ull << 20) + 4096;                                   // HD0's medium and the SD card: less than the file plus 64 MiB
    CHECK(ops_call(&r.c, "amiga.trace_save", 0, 0, &res) != 0);
    CHECK(has(res.msg, "not saved, less than 64 MiB would stay free"));
    int sd = 0;
    for (auto &e : fs.files) sd += e.first.find("a1200trc-024") != std::string::npos || e.first.rfind("/sd/debug/", 0) == 0;   // FakeFs keys are lower case
    CHECK_EQ(sd, 0);
    sfs.free_b = 100ull << 20;
    CHECK_EQ(ops_call(&r.c, "amiga.trace_save", 0, 0, &res), 0);
    CHECK(fs.files.count("/usb0/hd/a1200trc-024.trc"));

    DONE("a12trc");
}
