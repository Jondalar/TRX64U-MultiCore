// T304 (docs/specs/T304-gideon-settings-seesaw.md): the settings seesaw of the stock firmwares (host/app/lib/cfgseesaw.cc, the config sectors in flashfw.cc) against a
// flash with erase semantics (the 16 MiB chip, the config sectors at 0xFE8000) and a RAM disk; both lose their power at a chosen operation (S6). Every scenario starts
// cores the way the start sequence does: cs_switch with the core's path, whether it is a stock firmware, and D3's flag.
//   test_cfgseesaw
#include "cfgseesaw.h"
#include "flash.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include <map>

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
typedef std::vector<uint8_t> Bytes;

// ---- the power: every change of the flash or of the RAM disk is one operation; from the cut on, none has an effect --------------------------------------------------
struct Power {
    int64_t cut_at = -1, ops = 0;
    bool dead = false;
    bool tick()
    {
        if (dead) return false;
        if (cut_at >= 0 && ops >= cut_at) { dead = true; return false; }
        ops++;
        return true;
    }
    void on() { cut_at = -1; ops = 0; dead = false; }
} pw;

class FakeFlash : public Flash {
public:
    Bytes mem;
    int erases = 0, programs = 0, reads = 0;
    FakeFlash() : mem(0x1000000, 0xFF) { }
    const char *get_type_string(void) { return "Winbond W25Q128"; }
    int get_page_size(void) { return 256; }
    int get_sector_size(int) { return 4096; }
    int page_to_sector(int page) { return page / 16; }
    bool need_erase(void) { return true; }
    bool erase_sector(int s) { if (!pw.tick()) return false; erases++; memset(&mem[(size_t)s * 4096], 0xFF, 4096); return true; }
    bool read_page(int p, void *b) { reads++; memcpy(b, &mem[(size_t)p * 256], 256); return true; }
    bool write_page(int p, const void *b)
    {
        if (!pw.tick()) return false;
        programs++;
        const uint8_t *s = (const uint8_t *)b;
        for (int i = 0; i < 256; i++) mem[(size_t)p * 256 + i] &= s[i];
        return true;
    }
    Bytes store() const { return Bytes(mem.begin() + FW_CONFIG_ADDR, mem.begin() + FW_CONFIG_ADDR + CS_BYTES); }
    void put_store(const Bytes &v) { memcpy(&mem[FW_CONFIG_ADDR], v.data(), CS_BYTES); }
    void zero() { erases = programs = reads = 0; }
};

// A FAT-like RAM disk: a write that the cut stops leaves the bytes written so far; f_rename does not replace a file
struct RamFs : FoFs {
    struct H { std::string path; size_t pos; bool w; };
    std::map<std::string, Bytes> files;
    std::map<std::string, bool> dirs;
    int mutations = 0;
    bool stat(const char *path, FoStat *st)
    {
        if (files.count(path)) { st->dir = false; st->size = files[path].size(); return true; }
        if (dirs.count(path)) { st->dir = true; st->size = 0; return true; }
        return false;
    }
    int dir_entries(const char *) { return 0; }
    bool free_bytes(const char *, uint64_t *b) { *b = 1u << 30; return true; }
    bool same_volume(const char *, const char *) { return true; }
    void *open_read(const char *path)
    {
        if (!files.count(path)) return 0;
        H *h = new H; h->path = path; h->pos = 0; h->w = false; return h;
    }
    void *open_write(const char *path)
    {
        if (!pw.tick()) return 0;
        mutations++;
        files[path] = Bytes();
        H *h = new H; h->path = path; h->pos = 0; h->w = true; return h;
    }
    int read(void *hh, void *buf, uint32_t n)
    {
        H *h = (H *)hh;
        Bytes &b = files[h->path];
        size_t k = b.size() - h->pos < n ? b.size() - h->pos : n;
        memcpy(buf, b.data() + h->pos, k);
        h->pos += k;
        return (int)k;
    }
    bool write(void *hh, const void *buf, uint32_t n)
    {
        if (!pw.tick()) return false;
        mutations++;
        Bytes &b = files[((H *)hh)->path];
        b.insert(b.end(), (const uint8_t *)buf, (const uint8_t *)buf + n);
        return true;
    }
    bool close(void *hh) { delete (H *)hh; return true; }
    bool remove(const char *path) { if (!pw.tick()) return false; mutations++; return files.erase(path) > 0; }
    bool rename(const char *from, const char *to)
    {
        if (!pw.tick()) return false;
        mutations++;
        if (!files.count(from) || files.count(to)) return false;
        files[to] = files[from];
        files.erase(from);
        return true;
    }
    bool make_dir(const char *p) { if (!pw.tick()) return false; dirs[p] = true; return true; }
};

struct Board { FakeFlash f; RamFs fs; };

static const char *A = "/SD/cores/c64u-1.2.1.cor";            // stock firmwares (each a large .cor of origin backup or foreign)
static const char *B = "/SD/cores/u64-3.15.cor";
static const char *C = "/Usb0/fw/u64-4.0.cor";
static const char *V = "/SD/cores/vic20.cor";                 // a core that is no stock firmware

// Settings as a firmware leaves them: 16 sectors of pages, 8 blank (docs/c64u-flash-layout.md: "16 of 24 sectors"), different per seed
static Bytes pat(int seed)
{
    Bytes b(CS_BYTES, 0xFF);
    for (uint32_t i = 0; i < 16 * 4096; i++) {
        b[i] = (uint8_t)((i * (seed * 2 + 1) + seed * 37) >> 3);
    }
    return b;
}
static Bytes file_of(Board &b, const char *cor)
{
    char p[300];
    cs_file_path(cor, p, sizeof(p));
    return b.fs.files.count(p) ? b.fs.files[p] : Bytes();
}
static void put_file(Board &b, const char *cor, const Bytes &v)
{
    char p[300];
    cs_file_path(cor, p, sizeof(p));
    b.fs.files[p] = v;
}
static std::string rec(Board &b)
{
    char r[CS_PATH_MAX];
    cs_rec_load(&b.fs, r, sizeof(r));
    return r;
}
static bool sw(Board &b, const char *cor, bool gideon, bool defaults = false, CsReport *out = 0)
{
    static CsBuf buf;
    CsReport r;
    bool ok = cs_switch(&b.f, &b.fs, cor, gideon, defaults, &buf, &r);
    if (out) *out = r;
    return ok;
}
static Bytes loaded(Board &b, const char *cor)
{
    Bytes v(CS_BYTES);
    return cs_load(&b.fs, cor, v.data()) ? v : Bytes();
}

int main()
{
    // the place: the core folder of the .cor (T148), settings/flash_config.bin; a path corefolder_dir refuses has none
    {
        char p[300];
        CHECK(cs_file_path(A, p, sizeof(p)) && !strcmp(p, "/SD/cores/c64u-1.2.1/settings/flash_config.bin"));
        CHECK(!cs_file_path("/SD/stock.cfw", p, sizeof(p)) && !cs_file_path("/x.cor", p, sizeof(p)));
        CHECK(FW_CONFIG_ADDR == 0xFE8000u && CS_BYTES == 98304u);
    }

    // S1: 1.2.1 ran and changed a setting; the next start of any core (here one that is no stock firmware) saves the 24 sectors as 1.2.1's file first
    {
        Board b;
        CHECK(cs_rec_save(&b.fs, A));
        const Bytes s1 = pat(1);
        b.f.put_store(s1);
        b.f.zero();
        CsReport r;
        CHECK(sw(b, V, false, false, &r));
        CHECK(file_of(b, A) == s1 && file_of(b, A).size() == 98304);
        CHECK(r.saved && !r.save_same && r.untouched && b.f.erases == 0 && b.f.programs == 0);   // the store is read, not written
        CHECK(b.f.store() == s1);
        CHECK(rec(b).empty());                                    // saved: the next start saves nothing
        b.f.zero();
        int m = b.fs.mutations;
        CHECK(sw(b, V, false));                                   // ... and the start after it: no access (S5)
        CHECK(b.f.reads == 0 && b.fs.mutations == m);
        printf("PASS S1: the store 1.2.1 left is its settings file (98,304 bytes) at the next start; the sectors are only read\n");
    }

    // S2: 1.2.1 -> 3.15 (with a file of its own) -> 1.2.1: each finds its own settings, each switch saves the one that ran
    {
        Board b;
        const Bytes a0 = pat(10), b0 = pat(20);
        put_file(b, A, a0);
        put_file(b, B, b0);
        b.f.put_store(pat(99));                                   // what was there at the installation
        CsReport r;
        CHECK(sw(b, A, true, false, &r) && r.restored && rec(b) == A);
        CHECK(b.f.store() == a0);
        Bytes a1 = a0;                                            // 1.2.1 runs: a setting changes
        a1[100] ^= 0x5A;
        b.f.put_store(a1);
        CHECK(sw(b, B, true, false, &r) && r.saved && r.restored);
        CHECK(file_of(b, A) == a1);                               // first 1.2.1's store saved (S1) ...
        CHECK(b.f.store() == b0 && rec(b) == B);                  // ... then 3.15's file in the sectors
        Bytes b1 = b0;                                            // 3.15 runs: one of its settings changes
        b1[5000] ^= 0x33;
        b.f.put_store(b1);
        CHECK(sw(b, A, true, false, &r) && r.restored);
        CHECK(b.f.store() == a1 && file_of(b, B) == b1 && rec(b) == A);   // 1.2.1 shows the setting changed in S1 again
        // the same core again (a power-on with boot behaviour Auto): its store is saved, nothing is written into the sectors
        b.f.zero();
        a1[7] ^= 1;
        b.f.put_store(a1);
        CHECK(sw(b, A, true, false, &r) && r.untouched && file_of(b, A) == a1 && b.f.erases == 0 && b.f.programs == 0 && rec(b) == A);
        printf("PASS S2: 1.2.1 -> 3.15 -> 1.2.1: the last one's store saved first, the new one's file written into the sectors; each shows its own settings\n");
    }

    // S3: 4.0 starts for the first time (no file): nothing is written into the sectors, it reads what is there; the next start saves its store as its file
    {
        Board b;
        const Bytes b2 = pat(30);
        CHECK(cs_rec_save(&b.fs, B));
        b.f.put_store(b2);
        b.f.zero();
        CsReport r;
        CHECK(sw(b, C, true, false, &r) && r.untouched && !r.restored);
        CHECK(file_of(b, B) == b2 && b.f.store() == b2 && b.f.erases == 0 && b.f.programs == 0);
        CHECK(file_of(b, C).empty() && rec(b) == C);
        Bytes c1 = b2;                                            // 4.0 runs over 3.15's settings and changes them
        c1[300] ^= 0x0F;
        b.f.put_store(c1);
        CHECK(sw(b, V, false));
        CHECK(file_of(b, C) == c1 && file_of(b, B) == b2 && rec(b).empty());
        printf("PASS S3: a firmware without a file gets nothing written (no erase, no program); the next start saves its store as its file\n");
    }

    // S4: "Start with default settings": the last core's store saved (D1), the sectors erased instead of the restore, the core's own file stays (no file is deleted);
    // the next switch saves the defaults as its file
    {
        Board b;
        const Bytes a1 = pat(40), b0 = pat(41);
        put_file(b, B, b0);
        CHECK(cs_rec_save(&b.fs, A));
        b.f.put_store(a1);
        CsReport r;
        CHECK(sw(b, B, true, true, &r) && r.erased && !r.restored);
        CHECK(file_of(b, A) == a1);
        CHECK(b.f.store() == Bytes(CS_BYTES, 0xFF));
        CHECK(file_of(b, B) == b0 && rec(b) == B);
        const Bytes d = pat(42);                                  // the firmware writes its defaults
        b.f.put_store(d);
        CHECK(sw(b, A, true, false, &r) && r.restored);
        CHECK(file_of(b, B) == d && b.f.store() == a1);
        // the flag means nothing for a core that is no stock firmware
        CHECK(sw(b, V, false, true, &r) && !r.erased && b.f.store() == a1 && file_of(b, A) == a1);
        printf("PASS S4: default settings: the store of the core that ran last saved, the sectors erased, the core's file kept; the next switch saves the defaults\n");
    }

    // S5: neither the last core nor the new one is a stock firmware: no config sector is read or written, no file is written
    {
        Board b;
        b.f.put_store(pat(50));
        b.f.zero();
        CsReport r;
        CHECK(sw(b, V, false, false, &r) && r.untouched && !r.saved);
        CHECK(sw(b, "/SD/cores/c64.cor", false));
        CHECK(b.f.reads == 0 && b.f.erases == 0 && b.f.programs == 0 && b.fs.mutations == 0);
        printf("PASS S5: no stock firmware before or now: 0 flash reads, 0 erases, 0 programs, 0 file writes\n");
    }

    // S6: the power is cut at every operation of a switch 1.2.1 -> 3.15 (the save of 1.2.1's file, the record, the sectors, the record again). After each cut the
    // power comes back and the same start runs again: 1.2.1's file is the old one or the new one, whole, never a half or a mix of two cores; 3.15's file is untouched;
    // the second run leaves 3.15's settings in the store (written again from its file)
    {
        const Bytes a_old = pat(60), a_new = pat(61), b0 = pat(62);
        int cuts = 0;
        bool completed = false;
        for (int64_t k = 0; !completed && k < 2000; k++) {
            Board b;
            put_file(b, A, a_old);
            put_file(b, B, b0);
            CHECK(cs_rec_save(&b.fs, A));
            b.f.put_store(a_new);
            pw.cut_at = k;
            pw.ops = 0;
            pw.dead = false;
            bool ok = sw(b, B, true);
            completed = !pw.dead;
            pw.on();
            if (completed) {
                CHECK(ok);
            } else {
                cuts++;
            }
            Bytes la = loaded(b, A);
            bool whole = la == a_old || la == a_new;
            CHECK(whole);
            CHECK(file_of(b, B) == b0);
            if (!whole) {
                printf("  cut after %lld operations: 1.2.1's file %s\n", (long long)k, la.empty() ? "missing" : "is neither the old nor the new one");
            }
            CHECK(sw(b, B, true));                                // the next start
            la = loaded(b, A);
            CHECK(la == a_old || la == a_new);
            CHECK(b.f.store() == b0 && rec(b) == B && file_of(b, B) == b0);
        }
        CHECK(completed && cuts > 100);
        printf("PASS S6: %d power cuts in a switch: every time 1.2.1's file was whole (old or new) and the store was written again from 3.15's file at the next start\n", cuts);
    }
    // S6, the restore alone (no save before it): a cut while the sectors are written leaves no record, so the next start of another core saves nothing
    {
        const Bytes b0 = pat(70), mix0 = pat(71);
        int cuts = 0;
        for (int64_t k = 0; k < 400; k++) {
            Board b;
            put_file(b, B, b0);
            b.f.put_store(mix0);
            pw.cut_at = k;
            pw.ops = 0;
            pw.dead = false;
            sw(b, B, true);
            const bool cut = pw.dead;
            pw.on();
            if (!cut) {
                break;
            }
            cuts++;
            if (b.f.store() != b0) {
                CHECK(rec(b).empty());                            // a store that is not 3.15's whole file is nobody's
            }
            CHECK(sw(b, V, false));
            CHECK(file_of(b, B) == b0);
        }
        CHECK(cuts > 20);
        printf("PASS S6: %d cuts in the restore: a half-written store is nobody's (no record), the next start saves nothing over 3.15's file\n", cuts);
    }

    printf("%s: %d checks, %d failed\n", fails ? "FAIL" : "PASS", checks, fails);
    return fails ? 1 : 0;
}
