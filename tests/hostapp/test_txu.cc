// Host test of the MultiCore update (host/app/lib/txu.cc, flashfw.cc fw_write_parts; T152 S1-S4): the package reader, the checks before the
// first erase, the partial writes against a fake flash that counts every erase and program per region, the survey of the cores. Packages come from
// tests/hostapp/mktxutest.py (tools/txu_pack.py, the real writer). T239.4.2 D9: the member (registry.u2a) - read, ignored by the reader of 0.3.4, checked before
// the first erase, written to a RAM disk (txu_member_apply), and found again on a fake card when F5 finds the file missing (regfix.cc).
//   test_txu <dir of mktxutest.py>
#include "txu.h"
#include "regfix.h"
#include "regapp.h"
#include "netlib.h"
#include "cfw.h"
#include "flash.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>
#include <map>
#include "fw_part.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
typedef std::vector<uint8_t> Bytes;

static std::string dir;
static Bytes load(const std::string &name)
{
    Bytes b;
    FILE *f = fopen((dir + "/" + name).c_str(), "rb");
    if (!f) { printf("FAIL cannot read %s\n", name.c_str()); fails++; return b; }
    fseek(f, 0, SEEK_END);
    b.resize(ftell(f));
    fseek(f, 0, SEEK_SET);
    if (fread(b.data(), 1, b.size(), f) != b.size()) fails++;
    fclose(f);
    return b;
}

struct MemSrc : CorSource {
    Bytes b;
    MemSrc(const Bytes &x) : b(x) { }
    uint32_t size() { return (uint32_t)b.size(); }
    bool read(uint32_t off, void *buf, uint32_t len)
    {
        if ((uint64_t)off + len > b.size()) return false;
        memcpy(buf, &b[off], len);
        return true;
    }
};

static std::map<std::string, std::string> facts;
static void load_facts()
{
    FILE *f = fopen((dir + "/facts.txt").c_str(), "r");
    char k[64], v[128];
    while (f && fscanf(f, "%63s %127s", k, v) == 2) facts[k] = v;
    if (f) fclose(f);
}

// ---- a flash with the real semantics that counts every erase and program per region (bitstream slot, application slot, the rest) -------------------------
class FakeFlash : public Flash {
public:
    Bytes mem;
    int er_bit, er_app, er_rest, pr_bit, pr_app, pr_rest;
    FakeFlash() : mem(16 << 20, 0xFF) { clear_counts(); }
    void clear_counts() { er_bit = er_app = er_rest = pr_bit = pr_app = pr_rest = 0; }
    const char *get_type_string(void) { return "Winbond W25Q128"; }
    int get_page_size(void) { return 256; }
    int get_sector_size(int) { return 4096; }
    int page_to_sector(int page) { return page / 16; }
    bool need_erase(void) { return true; }
    bool erase_sector(int s)
    {
        uint32_t a = (uint32_t)s * 4096;
        if (a < FW_BIT_SLOT) er_bit++; else if (a < FW_APP_ADDR + FW_APP_SLOT) er_app++; else er_rest++;
        memset(&mem[a], 0xFF, 4096);
        return true;
    }
    bool read_page(int p, void *b) { memcpy(b, &mem[(size_t)p * 256], 256); return true; }
    bool write_page(int p, const void *b)
    {
        uint32_t a = (uint32_t)p * 256;
        if (a < FW_BIT_SLOT) pr_bit++; else if (a < FW_APP_ADDR + FW_APP_SLOT) pr_app++; else pr_rest++;
        const uint8_t *s = (const uint8_t *)b;
        for (int i = 0; i < 256; i++) mem[(size_t)p * 256 + i] &= s[i];
        return true;
    }
    void fill(uint32_t addr, const Bytes &v) { memcpy(&mem[addr], v.data(), v.size()); }
    Bytes slice(uint32_t addr, uint32_t n) const { return Bytes(mem.begin() + addr, mem.begin() + addr + n); }
};

static Bytes pattern(size_t n, uint8_t seed) { Bytes v(n); for (size_t i = 0; i < n; i++) v[i] = (uint8_t)(i * 13 + seed); return v; }

static uint8_t bit_stage[FWR_BIT_SLOT_FULL_MAX + 8192], app_stage[FWR_APP_SLOT_MAX + 8192];
static uint32_t KEY, KEY2;
static TxuRunning running() { TxuRunning r; r.iface_provided = TXU_IFACE_PROVIDED; r.iface_needed = TXU_IFACE_NEEDED; return r; }

struct Loaded {
    Bytes file;
    TxuInfo ci;
    txu_result_t r;
    TxuCheck chk;
    TxuStaged st;
    FwImage img;
    bool staged;
};
// the whole path of the host: probe, the compatibility check, the staging (the same order as hostui.cc)
static Loaded open_txu(const char *name)
{
    Loaded l;
    memset(&l.chk, 0, sizeof(l.chk));
    memset(&l.st, 0, sizeof(l.st));
    memset(&l.img, 0, sizeof(l.img));
    l.file = load(name);
    MemSrc s(l.file);
    l.r = txu_probe(s, &l.ci);
    l.staged = false;
    if (l.r != TXU_OK) return l;
    txu_check(l.ci, running(), &l.chk);
    if (!l.chk.ok) return l;
    l.staged = txu_stage(s, l.ci, bit_stage, app_stage, 0, 0, 0, &l.st, &l.img);
    return l;
}

static Bytes want_bit, want_bit2, want_app, want_app2;

// S4: a .cfw/.ue2 is not a .txu, and no vendor-shaped file passes as one
static void t_recognise()
{
    CHECK(txu_is_name("update.txu") && txu_is_name("UPDATE.TXU") && !txu_is_name("update.cfw") && !txu_is_name("update.ue2") && !txu_is_name("txu") && !txu_is_name(0));
    const char *notxu[] = { "not_txu.cfw", "not_txu.ue2" };
    for (unsigned i = 0; i < 2; i++) {
        TxuInfo ci;
        MemSrc s(load(notxu[i]));
        CHECK(txu_probe(s, &ci) == TXU_ERR_NOT_TXU);
    }
    Loaded l = open_txu("both.txu");
    CHECK(l.r == TXU_OK);
    CHECK(!strcmp(l.ci.origin, "trx") && !strcmp(l.ci.version, "main-1a2b3c4d") && !strcmp(l.ci.commit, "1a2b3c4d5e6f708"));
    CHECK(l.ci.nparts == 2 && l.ci.host() && l.ci.app());
    CHECK(l.ci.host_key == KEY);
    CHECK(l.ci.host()->addr == FW_BIT_ADDR && l.ci.app()->addr == FW_APP_ADDR);
    CHECK(l.ci.host()->size == want_bit.size() && l.ci.app()->size == want_app.size());
    l = open_txu("app_only.txu");
    CHECK(l.r == TXU_OK && l.ci.nparts == 1 && !l.ci.host() && l.ci.app() && l.ci.host_key == 0 && l.ci.iface_provided == 0);
    l = open_txu("host_only.txu");
    CHECK(l.r == TXU_OK && l.ci.nparts == 1 && l.ci.host() && !l.ci.app() && l.ci.iface_needed == 0);
    // the header's own refusals
    CHECK(open_txu("crc.txu").r == TXU_ERR_CRC);
    CHECK(open_txu("trailing.txu").r == TXU_ERR_FORMAT);
    CHECK(open_txu("foreign_origin.txu").r == TXU_ERR_ORIGIN);
    CHECK(open_txu("addr_bad.txu").r == TXU_ERR_FORMAT);
    Bytes cut = load("both.txu");
    for (size_t n : { (size_t)3, (size_t)40, (size_t)100, cut.size() - 1 }) {
        Bytes c(cut.begin(), cut.begin() + n);
        TxuInfo ci;
        MemSrc s(c);
        CHECK(txu_probe(s, &ci) != TXU_OK);
    }
}

// S3: refused before the first erase, with the reason; the same package with the interface field fixed passes
static void t_check()
{
    Loaded bad = open_txu("iface_bad.txu");
    CHECK(bad.r == TXU_OK && !bad.chk.ok && !bad.staged);
    CHECK(strstr(bad.chk.why, "needs host interface 2") && strstr(bad.chk.why, "running host provides 1"));
    Loaded good = open_txu("iface_fixed.txu");
    CHECK(good.r == TXU_OK && good.chk.ok && good.staged && good.st.ok);
    // a host that provides another interface than the app that stays needs
    Loaded h2 = open_txu("host_iface2.txu");
    CHECK(h2.r == TXU_OK && !h2.chk.ok && strstr(h2.chk.why, "provides host interface 2") && strstr(h2.chk.why, "app that stays needs 1"));
    // a package whose own two parts disagree
    Loaded mm = open_txu("both_iface_mismatch.txu");
    CHECK(mm.r == TXU_OK && !mm.chk.ok && strstr(mm.chk.why, "needs host interface 1") && strstr(mm.chk.why, "provides 2"));
    // both parts, matching: ok; the running host does not matter for the app when the package brings its own host
    CHECK(open_txu("both.txu").chk.ok);
    TxuRunning r = running();
    r.iface_provided = 7;
    Loaded b = open_txu("both.txu");
    TxuCheck c;
    txu_check(b.ci, r, &c);
    CHECK(c.ok);
    txu_check(open_txu("app_only.txu").ci, r, &c);
    CHECK(!c.ok);
}

// the check of every byte and of the host part (nothing is written; the image is not sealed on a failure)
static void t_stage()
{
    Loaded l = open_txu("both.txu");
    if (!l.staged) printf("stage said: %s\n", l.st.why);
    CHECK(l.staged && l.st.ok && l.img.sealed == FW_SEALED);
    CHECK(l.img.bit_len == want_bit.size() && l.img.app_len == want_app.size());
    CHECK(!memcmp(bit_stage, want_bit.data(), want_bit.size()) && !memcmp(app_stage, want_app.data(), want_app.size()));
    CHECK(l.st.host_axss == KEY && l.img.axss == KEY);
    l = open_txu("payload_app.txu");
    CHECK(l.r == TXU_OK && !l.staged && l.img.sealed != FW_SEALED && strstr(l.st.why, "app part"));
    l = open_txu("payload_host.txu");
    CHECK(l.r == TXU_OK && !l.staged && l.img.sealed != FW_SEALED && strstr(l.st.why, "host part"));
    l = open_txu("bitlen.txu");
    CHECK(l.r == TXU_OK && !l.staged && strstr(l.st.why, "header length"));
    l = open_txu("idcode100t.txu");
    CHECK(l.r == TXU_OK && !l.staged && strstr(l.st.why, "for this FPGA"));
    // T239.4.4 S7: the host part comes from the capability bits: no supported part (type 0, 1) refuses the host part and says so, a 100T host refuses a 50T bitstream
    static uint32_t caps;
    cfw_set_caps_source([]() -> uint32_t { return caps; });
    for (uint32_t type = 0; type < 4; type++) {
        if (type == 2) continue;
        caps = type << 28;
        l = open_txu("both.txu");
        if (type == 3) {                                                          // T53 8.4 P2: a 100T host sees at the probe that the package (application at 0x220000) is made for the other part
            CHECK(l.r == TXU_ERR_PART && !l.staged && l.img.sealed != FW_SEALED && strstr(txu_result_str(l.r), "other FPGA"));
            continue;
        }
        CHECK(l.r == TXU_OK && !l.staged && l.img.sealed != FW_SEALED);
        CHECK(strstr(l.st.why, "not a supported part"));
    }
    caps = 2u << 28;
    l = open_txu("both.txu");
    CHECK(l.staged && l.st.ok && l.img.sealed == FW_SEALED);
    // T53 8.4 P2: a package made for the 100T (application at 0x3C0000): the 50T host refuses it at the probe, the 100T host stages and seals it, a 50T package is the other way round
    l = open_txu("part100t.txu");
    CHECK(l.r == TXU_ERR_PART && !l.staged && l.img.sealed != FW_SEALED);
    caps = 3u << 28;
    l = open_txu("part100t.txu");
    CHECK(l.r == TXU_OK && l.staged && l.st.ok && l.img.sealed == FW_SEALED && l.st.host_axss != 0);
    caps = 2u << 28;
    test_use_part_50t();
    l = open_txu("keymismatch.txu");
    CHECK(l.r == TXU_OK && !l.staged && strstr(l.st.why, "host key"));
    l = open_txu("badrecord.txu");
    CHECK(l.r == TXU_OK && !l.staged && l.img.sealed != FW_SEALED);
    // the abort is polled
    {
        Loaded a;
        a.file = load("both.txu");
        MemSrc s(a.file);
        txu_probe(s, &a.ci);
        TxuStaged st;
        FwImage img;
        bool (*ab)(void *) = [](void *) { return true; };
        CHECK(!txu_stage(s, a.ci, bit_stage, app_stage, 0, 0, ab, &st, &img) && !strcmp(st.why, "cancelled") && img.sealed != FW_SEALED);
    }
}

// S1: an app-only update writes the app region and nothing else; the bitstream reads back equal to before
static void t_app_only()
{
    FakeFlash fl;
    Bytes old_bit = pattern(want_bit.size(), 5), old_app = pattern(want_app2.size() + 12, 9);
    fl.fill(FW_BIT_ADDR, old_bit);
    fl.fill(FW_APP_ADDR, old_app);
    Bytes before = fl.slice(0, FW_BIT_SLOT);
    Loaded l = open_txu("app_only.txu");
    CHECK(l.staged);
    CHECK(!fw_flash_equals_app(&fl, l.img));
    FwWriteResult wr;
    CHECK(fw_write_parts(&fl, l.img, FW_PART_APP, 0, 0, &wr));
    CHECK(wr.ok && wr.started);
    CHECK(fl.er_bit == 0 && fl.pr_bit == 0 && fl.er_rest == 0 && fl.pr_rest == 0);          // nothing outside the app region
    CHECK(fl.er_app > 0 && fl.pr_app > 0);
    CHECK(fl.slice(0, FW_BIT_SLOT) == before);                                                 // the bitstream slot is byte for byte what it was
    CHECK(fl.slice(FW_APP_ADDR, want_app.size()) == want_app);
    CHECK(fw_flash_equals_app(&fl, l.img));
    // writing it again: equal already, the caller skips it (the layer reports equal)
    CHECK(fw_flash_equals_app(&fl, l.img));
    // the write of a part the image does not hold is refused before any erase
    fl.clear_counts();
    CHECK(!fw_write_parts(&fl, l.img, FW_PART_BIT, 0, 0, &wr) && !wr.started && fl.er_bit == 0 && fl.er_app == 0 && fl.er_rest == 0);
    CHECK(!fw_write_parts(&fl, l.img, FW_PART_BIT | FW_PART_APP, 0, 0, &wr) && !wr.started && fl.er_app == 0);
    CHECK(!fw_write(&fl, l.img, 0, 0, &wr) && !wr.started && fl.er_app == 0);                // fw_write is for both regions
    CHECK(!fw_write_parts(&fl, l.img, 0, 0, 0, &wr) && !wr.started);
}

// a host-only update writes the bitstream slot and leaves the application alone
static void t_host_only()
{
    FakeFlash fl;
    Bytes old_bit = pattern(want_bit.size() + 40000, 5), old_app = pattern(want_app.size() + 12, 9);
    fl.fill(FW_BIT_ADDR, old_bit);
    fl.fill(FW_APP_ADDR, old_app);
    Bytes app_before = fl.slice(FW_APP_ADDR, FW_APP_SLOT);
    Loaded l = open_txu("host_only.txu");
    CHECK(l.staged);
    CHECK(!fw_flash_equals_bit(&fl, l.img));
    FwWriteResult wr;
    CHECK(fw_write_parts(&fl, l.img, FW_PART_BIT, 0, 0, &wr));
    CHECK(fl.er_app == 0 && fl.pr_app == 0 && fl.er_rest == 0 && fl.pr_rest == 0);
    CHECK(fl.er_bit > 0 && fl.pr_bit > 0);
    CHECK(fl.slice(FW_APP_ADDR, FW_APP_SLOT) == app_before);
    CHECK(fl.slice(0, want_bit.size()) == want_bit);
    for (uint32_t a = want_bit.size(); a < FW_BIT_SLOT; a += 4096) { CHECK(fl.mem[a] == 0xFF); }      // the rest of the slot is blank again
    CHECK(fw_flash_equals_bit(&fl, l.img));
}

// both parts, and the skip of a part the flash holds already
static void t_both_and_skip()
{
    FakeFlash fl;
    fl.fill(FW_BIT_ADDR, pattern(want_bit.size(), 5));
    fl.fill(FW_APP_ADDR, pattern(want_app.size() + 12, 9));
    Loaded l = open_txu("both.txu");
    CHECK(l.staged);
    FwWriteResult wr;
    CHECK(fw_write_parts(&fl, l.img, FW_PART_BIT | FW_PART_APP, 0, 0, &wr));
    CHECK(fl.slice(0, want_bit.size()) == want_bit && fl.slice(FW_APP_ADDR, want_app.size()) == want_app);
    CHECK(fl.er_rest == 0 && fl.pr_rest == 0);
    CHECK(fw_flash_equals(&fl, l.img));
    // the flash holds the bitstream already, the app differs: only the app is written (the decision hostui.cc takes from fw_flash_equals_bit/app)
    FakeFlash f2;
    f2.fill(FW_BIT_ADDR, want_bit);
    f2.fill(FW_APP_ADDR, pattern(want_app.size(), 3));
    CHECK(fw_flash_equals_bit(&f2, l.img) && !fw_flash_equals_app(&f2, l.img) && !fw_flash_equals(&f2, l.img));
    uint32_t parts = (fw_flash_equals_bit(&f2, l.img) ? 0 : FW_PART_BIT) | (fw_flash_equals_app(&f2, l.img) ? 0 : FW_PART_APP);
    CHECK(parts == FW_PART_APP);
    CHECK(fw_write_parts(&f2, l.img, parts, 0, 0, &wr));
    CHECK(f2.er_bit == 0 && f2.pr_bit == 0 && f2.er_app > 0);
    // and when both are equal nothing is left to write
    CHECK(fw_flash_equals(&f2, l.img));
}

// the write refuses to start with an unsealed image
static void t_unsealed()
{
    FakeFlash fl;
    FwImage img;
    memset(&img, 0, sizeof(img));
    img.bit = bit_stage; img.bit_len = 100; img.app = app_stage; img.app_len = 100;
    FwWriteResult wr;
    CHECK(!fw_write_parts(&fl, img, FW_PART_BIT | FW_PART_APP, 0, 0, &wr) && !wr.started);
    CHECK(fl.er_bit == 0 && fl.er_app == 0);
    const char *why = "";
    FwImage s;
    CHECK(!fw_image_seal_parts(&s, true, 0, 0, 0, 0, 0, &why) && s.sealed != FW_SEALED);
    CHECK(!fw_image_seal_parts(&s, false, bit_stage, 100, 0, 0, 0, &why) && s.sealed != FW_SEALED);
}

// S2: the survey of the cores on the media
static void t_survey()
{
    TxuSurvey s;
    memset(&s, 0, sizeof(s));
    // T284: 3 partial cores of 0.3.x and 2 large cores; no core is bound to a host key any more
    for (int i = 0; i < 3; i++) txu_survey_add(&s, COR_ERR_PARTIAL);
    for (int i = 0; i < 2; i++) txu_survey_add(&s, COR_ERR_LARGE);
    CHECK(s.partial == 3 && s.large == 2);
    // a damaged file is nobody's
    txu_survey_add(&s, COR_ERR_FORMAT);
    txu_survey_add(&s, COR_ERR_HASH);
    CHECK(s.partial == 3 && s.large == 2);
}

// ---- T239.4.2 D9: the member ---------------------------------------------------------------------------------------------------------------------------
static uint32_t le32(const uint8_t *p) { return p[0] | ((uint32_t)p[1] << 8) | ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24); }

// The reader of every released host, 0.3.4 included: host/app/lib/txu.cc txu_probe of the tag v0.3.4, word for word (the old parsing rule).
static txu_result_t probe_034(CorSource &src, TxuInfo *ci)
{
    memset(ci, 0, sizeof(*ci));
    ci->file_size = src.size();
    if (ci->file_size < 4) {
        return TXU_ERR_NOT_TXU;
    }
    uint8_t h[TXU_HDR_FIXED + 2 * TXU_PART_BYTES + 4];
    uint32_t n = ci->file_size < sizeof(h) ? ci->file_size : (uint32_t)sizeof(h);
    if (!src.read(0, h, n)) {
        return TXU_ERR_IO;
    }
    if (memcmp(h, "TXU1", 4)) {
        return TXU_ERR_NOT_TXU;
    }
    if (n < TXU_HDR_FIXED) {
        return TXU_ERR_FORMAT;
    }
    uint32_t hdr_len = le32(h + 4), flags = le32(h + 8), np = le32(h + 24);
    if (np < 1 || np > 2 || hdr_len != TXU_HDR_FIXED + TXU_PART_BYTES * np || n < hdr_len || flags != 0) {
        return TXU_ERR_FORMAT;
    }
    if (fw_crc32(h, hdr_len - 4) != le32(h + hdr_len - 4)) {
        return TXU_ERR_CRC;
    }
    memcpy(ci->origin, h + 28, 8);
    memcpy(ci->version, h + 36, 24);
    memcpy(ci->commit, h + 60, 16);
    ci->origin[8] = ci->version[24] = ci->commit[16] = 0;
    if (strcmp(ci->origin, "trx")) {
        return TXU_ERR_ORIGIN;
    }
    ci->host_key = le32(h + 12);
    ci->iface_provided = le32(h + 16);
    ci->iface_needed = le32(h + 20);
    ci->nparts = (int)np;
    uint32_t end = hdr_len;
    for (uint32_t i = 0; i < np; i++) {
        const uint8_t *p = h + (TXU_HDR_FIXED - 4) + i * TXU_PART_BYTES;
        TxuPart &t = ci->part[i];
        t.kind = le32(p);
        t.off = le32(p + 4);
        t.size = le32(p + 8);
        t.addr = le32(p + 12);
        memcpy(t.sha, p + 16, 32);
        uint32_t slot = t.kind == TXU_KIND_HOST ? FW_BIT_SLOT : FW_APP_SLOT;
        uint32_t addr = t.kind == TXU_KIND_HOST ? FW_BIT_ADDR : FW_APP_ADDR;
        if ((t.kind != TXU_KIND_HOST && t.kind != TXU_KIND_APP) || t.addr != addr || t.size == 0 || t.size > slot || (t.off & 3) || t.off < end ||
            t.off > ci->file_size || ci->file_size - t.off < t.size) {
            return TXU_ERR_FORMAT;
        }
        for (uint32_t k = 0; k < i; k++) {
            if (ci->part[k].kind == t.kind) {
                return TXU_ERR_FORMAT;                        // a kind twice
            }
        }
        end = t.off + t.size;
    }
    if (end != ci->file_size) {
        return TXU_ERR_FORMAT;                                // bytes behind the last part
    }
    const TxuPart *hp = ci->host(), *ap = ci->app();
    if (hp && (ci->host_key == 0 || ci->iface_provided == 0)) {
        return TXU_ERR_FORMAT;
    }
    if (!hp && (ci->host_key != 0 || ci->iface_provided != 0)) {
        return TXU_ERR_FORMAT;
    }
    if ((ap != 0) != (ci->iface_needed != 0)) {
        return TXU_ERR_FORMAT;
    }
    return TXU_OK;
}

// A RAM disk with the calls the member's write makes. flip: a medium that does not keep what it is given (one bit of what goes to `flip_path`).
struct RamFs : FoFs {
    struct H { std::string path; size_t pos; };
    std::map<std::string, Bytes> files;
    std::map<std::string, bool> dirs;
    uint64_t capacity;
    std::string flip_path;
    RamFs() : capacity(4u << 20) { }
    uint64_t used() const { uint64_t u = 0; for (auto &f : files) u += f.second.size(); return u; }
    bool stat(const char *path, FoStat *st)
    {
        if (files.count(path)) { st->dir = false; st->size = files[path].size(); return true; }
        if (dirs.count(path)) { st->dir = true; st->size = 0; return true; }
        return false;
    }
    int dir_entries(const char *) { return 0; }
    bool free_bytes(const char *, uint64_t *b) { *b = capacity - used(); return true; }
    bool same_volume(const char *, const char *) { return true; }
    void *open_read(const char *path) { if (!files.count(path)) return 0; return new H{ path, 0 }; }
    void *open_write(const char *path) { files[path] = Bytes(); return new H{ path, 0 }; }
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
        H *h = (H *)hh;
        if (used() + n > capacity) return false;
        Bytes &b = files[h->path];
        b.insert(b.end(), (const uint8_t *)buf, (const uint8_t *)buf + n);
        if (h->path == flip_path && b.size() > 3000 && b.size() - n <= 3000) b[3000] ^= 0x10;
        return true;
    }
    bool close(void *hh) { delete (H *)hh; return true; }
    bool remove(const char *path) { return files.erase(path) > 0; }
    bool rename(const char *from, const char *to)
    {
        if (!files.count(from) || files.count(to)) return false;
        files[to] = files[from];
        files.erase(from);
        return true;
    }
    bool make_dir(const char *path) { dirs[path] = true; return true; }
};

static Bytes want_reg;
static std::vector<std::string> logged;
static void log_to(void *, const char *line) { logged.push_back(line); }

// a .txu with the member is read and staged; one without still is; the reader of 0.3.4 passes over the member and finds the parts where they are
static void t_member_read()
{
    int f0 = fails;
    Loaded l = open_txu("member.txu");
    CHECK(l.r == TXU_OK && l.ci.has_member && !strcmp(l.ci.member.name, TXU_MEMBER_REGISTRY) && l.ci.member.size == want_reg.size());
    CHECK(Bytes(l.file.begin() + l.ci.member.off, l.file.begin() + l.ci.member.off + l.ci.member.size) == want_reg);
    CHECK(l.staged && l.st.ok && l.img.sealed == FW_SEALED);
    CHECK(!memcmp(bit_stage, want_bit.data(), want_bit.size()) && !memcmp(app_stage, want_app.data(), want_app.size()));
    Loaded b = open_txu("both.txu");
    CHECK(b.r == TXU_OK && !b.ci.has_member && b.staged);
    TxuInfo old;
    MemSrc s(l.file);
    CHECK(probe_034(s, &old) == TXU_OK);
    CHECK(old.nparts == 2 && old.part[0].off == l.ci.part[0].off && old.part[1].off == l.ci.part[1].off && old.part[0].off > TXU_HDR_FIXED + 2 * TXU_PART_BYTES);
    TxuStaged st;
    FwImage img;
    CHECK(txu_stage(s, old, bit_stage, app_stage, 0, 0, 0, &st, &img) && st.ok && img.sealed == FW_SEALED);   // what 0.3.4 then writes: these parts
    CHECK(!memcmp(app_stage, want_app.data(), want_app.size()));
    if (fails == f0) printf("member read PASS: member.txu carries registry.u2a (%u bytes) and stages; both.txu without one stages; the reader of 0.3.4 takes member.txu, parts at %u and %u\n",
                       (unsigned)l.ci.member.size, (unsigned)old.part[0].off, (unsigned)old.part[1].off);
}

// the member's bytes are checked before the first erase: a flipped bit refuses the package
static void t_member_stage()
{
    int f0 = fails;
    Loaded l = open_txu("member_bad_sha.txu");
    CHECK(l.r == TXU_OK && l.ci.has_member && !l.staged && l.img.sealed != FW_SEALED && strstr(l.st.why, "does not match its SHA-256"));
    if (fails == f0) printf("member stage PASS: a flipped bit of the member refuses the package before the first erase (%s)\n", l.st.why);
}

// the update's step after the parts: written, read back, renamed; the same file again is nothing to do; a medium that does not keep the bytes ends with nothing
// under the name and no temporary file (the negative control of the write's SHA-256 check)
static void t_member_write()
{
    int f0 = fails;
    Loaded l = open_txu("member.txu");
    MemSrc s(l.file);
    RamFs fs;
    char line[124];
    CHECK(txu_member_apply(&fs, s, l.ci, line, sizeof(line), log_to, 0) == 1 && strstr(line, "written"));
    CHECK(fs.files.count(REGAPP_FILE) && fs.files[REGAPP_FILE] == want_reg && !fs.files.count(TXU_MEMBER_DIR "/registry.new"));
    CHECK(txu_member_apply(&fs, s, l.ci, line, sizeof(line), log_to, 0) == 0 && !line[0]);
    Loaded b = open_txu("both.txu");
    MemSrc bs(b.file);
    CHECK(txu_member_apply(&fs, bs, b.ci, line, sizeof(line), log_to, 0) == 0);                // no member: nothing to do
    CHECK(txu_member_apply(0, s, l.ci, line, sizeof(line), log_to, 0) == 0);                    // no file layer (a bench): nothing to do
    if (fails == f0) printf("member write PASS: " REGAPP_FILE " written (%u bytes) and read back, the same again is nothing to do\n", (unsigned)want_reg.size());
    f0 = fails;
    RamFs bad;
    bad.flip_path = TXU_MEMBER_DIR "/registry.new";
    CHECK(txu_member_apply(&bad, s, l.ci, line, sizeof(line), log_to, 0) == -1 && strstr(line, "read back"));
    CHECK(!bad.files.count(REGAPP_FILE) && !bad.files.count(TXU_MEMBER_DIR "/registry.new"));
    if (fails == f0) printf("member write control PASS: a medium that does not keep the bytes - nothing under the name, no temporary file (%s)\n", line);
    // an old file and no room beside it: the old one goes first (it is another host's)
    f0 = fails;
    RamFs full;
    full.files[REGAPP_FILE] = Bytes(want_reg.size(), 0x55);
    full.capacity = want_reg.size() + 65536 + want_reg.size() / 2;                                      // room for the new file and the slack, not beside the old one
    CHECK(txu_member_apply(&full, s, l.ci, line, sizeof(line), log_to, 0) == 1 && full.files[REGAPP_FILE] == want_reg);
    if (fails == f0) printf("member room PASS: the old file goes first when the drive has no room for both\n");
}

// F5's self-repair on a fake card: /SD/txu holds the update of another host version and member.txu; the flash drive is not looked at
struct FakeCard : RegFixEnv {
    std::map<std::string, std::vector<HostDirEntry>> dirs;
    std::map<std::string, std::string> files;               // path -> file of mktxutest.py
    RamFs ram;
    const char *version;
    int opened;
    FakeCard() : version("main-1a2b3c4d"), opened(0) { }
    void add(const std::string &d, const char *name, bool dir)
    {
        HostDirEntry e;
        memset(&e, 0, sizeof(e));
        snprintf(e.name, sizeof(e.name), "%s", name);
        e.dir = dir;
        dirs[d].push_back(e);
    }
    int list(const char *d, HostDirEntry *out, int max)       // folders first, as hostfs_list
    {
        if (!dirs.count(d)) return -1;
        int n = 0;
        for (int pass = 0; pass < 2; pass++)
            for (auto &e : dirs[d]) if (e.dir == (pass == 0) && n < max) out[n++] = e;
        return n;
    }
    int txu_files(const char *d, HostDirEntry *out, int max)  // as hostfs_list_files(d, out, max, ".txu")
    {
        if (!dirs.count(d)) return -1;
        int n = 0;
        for (auto &e : dirs[d]) if (!e.dir && txu_is_name(e.name) && n < max) out[n++] = e;
        return n;
    }
    CorSource *open(const char *path)
    {
        if (!files.count(path)) return 0;
        opened++;
        return new MemSrc(load(files[path]));
    }
    FoFs &fs() { return ram; }
    const char *host_version() { return version; }
    void log(const char *line) { logged.push_back(line); }
};

static void t_regfix()
{
    int f0 = fails;
    FakeCard c;
    c.add("/", "SD", true);
    c.add("/", "Flash", true);
    c.add("/SD/txu", "trx64host_update_old.txu", false);
    c.add("/SD/txu", "trx64host_update_new.txu", false);
    c.add("/Flash", "trx64host_update_flash.txu", false);
    c.files["/SD/txu/trx64host_update_old.txu"] = "member_other_version.txu";
    c.files["/SD/txu/trx64host_update_new.txu"] = "member.txu";
    c.files["/Flash/trx64host_update_flash.txu"] = "member.txu";
    CHECK(regfix_run(c));
    CHECK(c.ram.files.count(REGAPP_FILE) && c.ram.files[REGAPP_FILE] == want_reg);
    CHECK(c.opened == 2);                                                                            // the other version's, then the right one; never the flash drive's
    if (fails == f0) printf("regfix PASS: /SD/txu: the .txu of main-99999999 passed over, member.txu's registry app written to " REGAPP_FILE "\n");
    f0 = fails;
    FakeCard o;
    o.add("/", "SD", true);
    o.add("/", "Usb0", true);
    o.add("/SD", "trx64host_update_old.txu", false);
    o.add("/Usb0/txu", "reghost2.txu", false);
    o.files["/SD/trx64host_update_old.txu"] = "member_other_version.txu";
    o.files["/Usb0/txu/reghost2.txu"] = "member_reghost2.txu";
    CHECK(!regfix_run(o) && o.ram.files.empty() && o.opened == 2);
    o.version = "";                                                                                  // a host that knows no version of its own matches nothing
    o.files["/SD/trx64host_update_old.txu"] = "member.txu";
    CHECK(!regfix_run(o) && o.ram.files.empty());
    if (fails == f0) printf("regfix other version PASS: the update of another host version and an app that needs reghost 2 are passed over, nothing written\n");
    f0 = fails;
    FakeCard r;                                                                                      // review A3: a root of 70 folders, the .txu after them
    r.add("/", "SD", true);
    for (int i = 0; i < 70; i++) { char nm[16]; snprintf(nm, sizeof(nm), "games%02d", i); r.add("/SD", nm, true); }
    r.add("/SD", "readme.txt", false);
    r.add("/SD", "trx64host_update.txu", false);
    r.files["/SD/trx64host_update.txu"] = "member.txu";
    CHECK(regfix_run(r) && r.ram.files.count(REGAPP_FILE) && r.ram.files[REGAPP_FILE] == want_reg && r.opened == 1);
    if (fails == f0) printf("regfix root PASS: a medium's root of 70 folders: its .txu is found and its registry app written to " REGAPP_FILE "\n");
}

// T352 D1: the second member, the library of the network drives: read, staged, checked before the first erase, written beside the registry app, found again on a card
static Bytes want_ndl;
static void t_member2()
{
    int f0 = fails;
    Loaded l = open_txu("member2.txu");
    CHECK(l.r == TXU_OK && l.ci.has_member && l.ci.has_member2 && !strcmp(l.ci.member.name, TXU_MEMBER_REGISTRY) && !strcmp(l.ci.member2.name, TXU_MEMBER_NETDRIVES));
    CHECK(Bytes(l.file.begin() + l.ci.member2.off, l.file.begin() + l.ci.member2.off + l.ci.member2.size) == want_ndl);
    CHECK(l.staged && l.st.ok && l.img.sealed == FW_SEALED);
    TxuInfo old;
    MemSrc s(l.file);
    CHECK(probe_034(s, &old) == TXU_OK && old.nparts == 2 && old.part[0].off == l.ci.part[0].off);              // the reader of 0.3.4 passes over both members
    // the rule of the hosts 0.3.5 to 0.3.7 (their member_probe): between the header and the first part exactly one member and its padding (2026-12-24: a package with two there was refused
    // by every released host, so nobody could have updated)
    {
        const uint32_t hdr = le32(l.file.data() + 4), first = old.part[0].off, size = le32(l.file.data() + hdr + 8), off = hdr + TXU_MEMBER_HDR;
        CHECK(!memcmp(l.file.data() + hdr, TXU_MEMBER_MAGIC, 4) && first - off - size == ((0u - size) & 3u));
    }
    Loaded b = open_txu("member2_bad_sha.txu");
    CHECK(b.r == TXU_OK && b.ci.has_member2 && !b.staged && b.img.sealed != FW_SEALED && strstr(b.st.why, "does not match its SHA-256"));
    RamFs fs;
    char line[124];
    logged.clear();
    CHECK(txu_member_apply(&fs, s, l.ci, line, sizeof(line), log_to, 0) == 1);
    CHECK(fs.files[REGAPP_FILE] == want_reg && fs.files[NDAPP_FILE] == want_ndl && logged.size() == 2);
    logged.clear();
    CHECK(txu_member_apply(&fs, s, l.ci, line, sizeof(line), log_to, 0) == 0 && !line[0]);                  // both there already: nothing to do
    {   // T383: with a known MultiCore folder both go to its cores/apps; the flash keeps a copy of the library only (cores of an older SDK), and the .txu in the folder's txu repairs into it
        setloc_set_pointer(SETM_SD, true, 0x1234, "/MultiCore");
        snprintf(setloc_global().root, sizeof(setloc_global().root), "%s", "/SD");
        setloc_set_state(SETS_THERE);
        RamFs f3;
        const char *R = "/SD/MultiCore/cores/apps/registry.u2a", *N = "/SD/MultiCore/cores/apps/netdrives.u2a";
        CHECK(txu_member_apply(&f3, s, l.ci, line, sizeof(line), log_to, 0) == 1 && f3.files[R] == want_reg && f3.files[N] == want_ndl);
        CHECK(!f3.files.count(REGAPP_FILE) && f3.files[NDAPP_FILE] == want_ndl && f3.files.size() == 3);
        CHECK(txu_member_apply(&f3, s, l.ci, line, sizeof(line), log_to, 0) == 0 && !line[0]);
        RamFs f4;
        f4.flip_path = "/SD/MultiCore/cores/apps/registry.new";      // the card does not keep it: the flash takes it, and it is found there
        CHECK(txu_member_apply(&f4, s, l.ci, line, sizeof(line), log_to, 0) == 1 && !f4.files.count(R) && f4.files[REGAPP_FILE] == want_reg);
        setloc_set_pointer(SETM_FLASH, false, 0);
    }
    RamFs bad;
    bad.flip_path = TXU_MEMBER_DIR "/netdrives.new";                                                           // a medium that does not keep the second member's bytes
    CHECK(txu_member_apply(&bad, s, l.ci, line, sizeof(line), log_to, 0) == -1 && strstr(line, "network drive library") && !bad.files.count(NDAPP_FILE) && bad.files.count(REGAPP_FILE));
    if (fails == f0) printf("member2 PASS: member2.txu carries registry.u2a and netdrives.u2a, both staged and checked, both written and read back, the reader of 0.3.4 passes over both\n");
    f0 = fails;
    // the repair: a card whose .txu carries the library; the update of another host version, an app of another major and a .txu with the registry app only are passed over
    FakeCard c;
    c.add("/", "SD", true);
    c.add("/SD/txu", "a_other.txu", false);
    c.add("/SD/txu", "b_major2.txu", false);
    c.add("/SD/txu", "c_registry_only.txu", false);
    c.add("/SD/txu", "d_good.txu", false);
    c.files["/SD/txu/a_other.txu"] = "member2_other_version.txu";
    c.files["/SD/txu/b_major2.txu"] = "member2_major2.txu";
    c.files["/SD/txu/c_registry_only.txu"] = "member.txu";
    c.files["/SD/txu/d_good.txu"] = "member2.txu";
    CHECK(regfix_run_netdrives(c) && c.ram.files.size() == 1 && c.ram.files[NDAPP_FILE] == want_ndl && c.opened == 4);
    CHECK(!c.ram.files.count(REGAPP_FILE));                                                                   // F5's file is F5's
    FakeCard r;
    r.add("/", "SD", true);
    r.add("/SD/txu", "good.txu", false);
    r.files["/SD/txu/good.txu"] = "member2.txu";
    CHECK(regfix_run(r) && r.ram.files.size() == 1 && r.ram.files[REGAPP_FILE] == want_reg);                  // and the registry's repair does not write the library
    if (fails == f0) printf("member2 regfix PASS: the library is written to " NDAPP_FILE " from the one .txu that carries a matching one (others of another version, another major, none: passed over)\n");
}

int main(int argc, char **argv)
{
    test_use_part_50t();                  // T53 F4: no part until a test names it
    if (argc < 2) { printf("usage: test_txu <dir>\n"); return 2; }
    dir = argv[1];
    load_facts();
    KEY = (uint32_t)strtoul(facts["key"].c_str(), 0, 16);
    KEY2 = (uint32_t)strtoul(facts["key2"].c_str(), 0, 16);
    want_bit = load("bit.bin");
    want_bit2 = load("bit2.bin");
    want_app = load("app.bin");
    want_app2 = load("app2.bin");
    t_recognise();
    t_check();
    t_stage();
    t_app_only();
    t_host_only();
    t_both_and_skip();
    t_unsealed();
    t_survey();
    want_reg = load("registry.bin");
    t_member_read();
    t_member_stage();
    t_member_write();
    t_regfix();
    want_ndl = load("netdrives.bin");
    t_member2();
    printf("%s (%d failed)\n", fails ? "test_txu FAILED" : "test_txu ok", fails);
    return fails ? 1 : 0;
}
