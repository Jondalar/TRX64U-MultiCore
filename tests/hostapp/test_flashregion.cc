// T53 8.4 P2 (S7, the host's part of S6): the flash regions of the running FPGA part (host/app/lib/flashregion.h) and the writers of flashfw.cc over them, against a 16 MiB flash
// that logs every erase and program. For the 50T and the 100T: the table; a host update (bitstream + application), the guard's record, the recovery program and the fast-start
// record touch only their own regions and read back; on the 100T nothing inside 0x000000-0x37FFFF is touched except by the bitstream, and nothing at the 50T addresses behind it;
// a part that is neither (capability type 0, 1) writes nowhere. The last line is the SHA-256 of the whole 50T flash after the same writes: tests/hostapp/run_flashregion.sh
// builds this file against the sources before the change too and compares the line.
//   test_flashregion
#include "flashfw.h"
#include "flash.h"
#include "sha256.h"
#include <stdio.h>
#include <string.h>
#include <vector>

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
typedef std::vector<uint8_t> Bytes;

struct Op { char kind; uint32_t addr; };
class LogFlash : public Flash {
public:
    Bytes mem;
    std::vector<Op> log;
    LogFlash() : mem(0x1000000, 0xFF) { }
    const char *get_type_string(void) { return "Winbond W25Q128"; }
    int get_page_size(void) { return 256; }
    int get_sector_size(int) { return 4096; }
    int page_to_sector(int page) { return page / 16; }
    bool need_erase(void) { return true; }
    bool erase_sector(int s) { log.push_back({ 'E', (uint32_t)s * 4096 }); memset(&mem[(size_t)s * 4096], 0xFF, 4096); return true; }
    bool read_page(int p, void *b) { memcpy(b, &mem[(size_t)p * 256], 256); return true; }
    bool write_page(int p, const void *b)
    {
        log.push_back({ 'P', (uint32_t)p * 256 });
        const uint8_t *s = (const uint8_t *)b;
        for (int i = 0; i < 256; i++) mem[(size_t)p * 256 + i] &= s[i];
        return true;
    }
    // true when every logged operation lies in [a, b) of one of the given ranges
    bool only_in(std::initializer_list<std::pair<uint32_t, uint32_t> > r) const
    {
        for (const Op &o : log) {
            bool in = false;
            for (const auto &x : r) in = in || (o.addr >= x.first && o.addr < x.second);
            if (!in) return false;
        }
        return true;
    }
};

static uint32_t g_caps;
static uint32_t caps_of(uint32_t type) { return (type << 28) | 0x04E40226u; }
static void part(uint32_t type) { g_caps = caps_of(type); fw_caps_source_ref() = []() -> uint32_t { return g_caps; }; }

static Bytes pat(size_t n, uint8_t seed) { Bytes b(n); for (size_t i = 0; i < n; i++) b[i] = (uint8_t)(i * 7 + seed + (i >> 8)); return b; }
// a bitstream-like image (the walk is not asked: axss 0) and an application record {dest, length, run} + data
static Bytes app_of(uint32_t len, uint8_t seed)
{
    Bytes a = pat(12 + len, seed);
    uint32_t v[3] = { 0x30000, len, 0x30000 };
    memcpy(a.data(), v, 12);
    return a;
}

struct Exp { uint32_t type, bit_slot, bit_full, rec, record, app, app_slot, drive; };
static const Exp E50 = { 2, 0x1E0000, 0x220000, 0x1E0000, 0x21F000, 0x220000, 0x1E0000, 0x400000 };
static const Exp E100 = { 3, 0x380000, 0x3C0000, 0x380000, 0x3BF000, 0x3C0000, 0x1C0000, 0x580000 };

static void table(const Exp &e)
{
    part(e.type);
    CHECK(fw_reg().type == e.type && FW_BIT_SLOT == e.bit_slot && FW_BIT_SLOT_FULL == e.bit_full && FW_RECOVERY_ADDR == e.rec && FW_RECORD_ADDR == e.record);
    CHECK(FW_APP_ADDR == e.app && FW_APP_SLOT == e.app_slot && FSR_FLASH_MIN == e.drive && FSR_SECTOR == e.record && FSR_ADDR == e.record + 0x800 && FW_RECOVERY_SLOT == 0x3F000u);
    CHECK(FW_RECOVERY_ADDR + FW_RECOVERY_SLOT == FW_RECORD_ADDR && FW_RECORD_ADDR + FW_SECTOR == FW_APP_ADDR && FW_APP_ADDR + FW_APP_SLOT == FSR_FLASH_MIN);
    CHECK(FW_BIT_SLOT == FW_RECOVERY_ADDR && FW_BIT_SLOT_FULL == FW_APP_ADDR);
    CHECK(FW_BIT_SLOT_FULL <= FWR_BIT_SLOT_FULL_MAX && FW_APP_SLOT <= FWR_APP_SLOT_MAX);
}

// returns the sha256 of the whole flash after the writes (hex)
static void writes(const Exp &e, char hex[65])
{
    part(e.type);
    LogFlash fl;
    FwWriteResult r;
    const char *why = "";
    // a host update: the bitstream larger than the whole 50T slot only where the part's slot takes it
    Bytes bit = pat(e.bit_slot == 0x380000 ? 0x2A0000 : 0x1A0000, 1);
    Bytes app = app_of(0x150000, 2);
    FwImage img;
    CHECK(fw_image_seal_parts(&img, true, bit.data(), (uint32_t)bit.size(), app.data(), (uint32_t)app.size(), 0, &why));
    CHECK(fw_write_parts(&fl, img, FW_PART_BIT | FW_PART_APP, 0, 0, &r) && r.ok);
    CHECK(!memcmp(&fl.mem[0], bit.data(), bit.size()) && !memcmp(&fl.mem[e.app], app.data(), app.size()));
    CHECK(fl.only_in({ { 0, e.bit_slot }, { e.app, e.app + e.app_slot } }));              // the bitstream slot and the application slot; the recovery slot and the record are not touched
    for (uint32_t a = e.bit_slot; a < e.app; a++) { if (fl.mem[a] != 0xFF) { CHECK(false); break; } }
    // the guard's record, the recovery program, the fast-start record: each in its own place
    fl.log.clear();
    CHECK(fw_write_record(&fl, 0x1234, 0x5678, &r) && r.ok);
    CHECK(fl.only_in({ { e.record, e.record + 0x1000 } }));
    FwGuardRecord g;
    CHECK(fw_read_record(&fl, &g) && g.len == 0x1234 && g.crc == 0x5678);
    fl.log.clear();
    Bytes rec = app_of(0x20000, 3);
    CHECK(fw_write_recovery(&fl, rec.data(), (uint32_t)rec.size(), &r) && r.ok);
    CHECK(fl.only_in({ { e.rec, e.rec + 0x3F000 } }) && !memcmp(&fl.mem[e.rec], rec.data(), rec.size()));
    CHECK(fw_recovery_equals(&fl, rec.data(), (uint32_t)rec.size()));
    fl.log.clear();
    Bytes fs(FSR_HDR + 64, 0x5A);
    uint32_t magic = FSR_MAGIC;
    memcpy(fs.data(), &magic, 4);
    CHECK(fw_write_faststart(&fl, fs.data(), (uint32_t)fs.size(), &r) && r.ok);
    CHECK(fl.only_in({ { e.record, e.record + 0x1000 } }) && !memcmp(&fl.mem[e.record + 0x800], fs.data(), fs.size()));
    CHECK(fw_read_record(&fl, &g) && g.len == 0x1234);                                      // the guard's record in the first half survived
    // the application as the flash holds it
    uint32_t len = 0, crc = 0;
    CHECK(fw_flash_app_crc(&fl, &len, &crc) && len == app.size());
    // the limits of the part
    Bytes big = pat(e.bit_slot + 4, 4), bigapp = app_of(e.app_slot - 12 + 4, 5), okapp = app_of(e.app_slot - 12, 6);
    CHECK(!fw_image_seal_parts(&img, true, big.data(), (uint32_t)big.size(), 0, 0, 0, &why) && img.sealed != FW_SEALED);
    CHECK(fw_image_seal(&img, true, big.data(), e.bit_full + 4 <= big.size() ? (uint32_t)big.size() : e.bit_full + 4, app.data(), (uint32_t)app.size(), 0, &why) == false);
    CHECK(!fw_image_seal_parts(&img, true, 0, 0, bigapp.data(), (uint32_t)bigapp.size(), 0, &why) && img.sealed != FW_SEALED);
    CHECK(fw_image_seal_parts(&img, true, 0, 0, okapp.data(), (uint32_t)okapp.size(), 0, &why) && img.sealed == FW_SEALED);
    Bytes full = pat(e.bit_full, 7);
    CHECK(fw_image_seal(&img, true, full.data(), (uint32_t)full.size(), app.data(), (uint32_t)app.size(), 0, &why) && img.sealed == FW_SEALED);   // a whole stock firmware may take the recovery slot
    sha256_t s;
    uint8_t d[32];
    sha256_init(&s);
    sha256_update(&s, fl.mem.data(), fl.mem.size());
    sha256_final(&s, d);
    sha256_hex(d, hex);
}

static void unknown(uint32_t type)
{
    part(type);
    LogFlash fl;
    FwWriteResult r;
    const char *why = "";
    CHECK(fw_reg().type == 0 && FW_APP_SLOT == 0 && FW_BIT_SLOT == 0 && FW_RECORD_ADDR == 0);
    Bytes bit = pat(0x1000, 1), app = app_of(0x1000, 2);
    FwImage img;
    CHECK(!fw_image_seal_parts(&img, true, bit.data(), (uint32_t)bit.size(), app.data(), (uint32_t)app.size(), 0, &why) && img.sealed != FW_SEALED && why && *why);
    CHECK(!fw_image_seal(&img, true, bit.data(), (uint32_t)bit.size(), app.data(), (uint32_t)app.size(), 0, &why) && img.sealed != FW_SEALED);
    CHECK(!fw_write_record(&fl, 1, 2, &r) && !r.ok);
    CHECK(!fw_write_recovery(&fl, app.data(), (uint32_t)app.size(), &r) && !r.ok);
    Bytes fs(FSR_HDR + 64, 0x5A);
    CHECK(!fw_write_faststart(&fl, fs.data(), (uint32_t)fs.size(), &r) && !r.ok);
    CHECK(!fw_clear_faststart(&fl, &r) && !r.ok);
    Bytes cfg(FW_CONFIG_LEN, 0x11);
    CHECK(!fw_write_config(&fl, cfg.data(), &r) && !r.ok);
    FwImage forged;
    memset(&forged, 0, sizeof(forged));
    forged.sealed = FW_SEALED; forged.bit = bit.data(); forged.bit_len = 0x1000; forged.app = app.data(); forged.app_len = (uint32_t)app.size();
    CHECK(!fw_write_parts(&fl, forged, FW_PART_BIT | FW_PART_APP, 0, 0, &r) && !r.ok);        // even an image that claims to be sealed writes nothing
    CHECK(fl.log.empty());
}

int main()
{
    table(E50);
    table(E100);
    // the other parts' types and the word's other bits
    CHECK(fw_regions_for_caps(caps_of(0)) == 0 && fw_regions_for_caps(caps_of(1))->app_addr == 0x290100u && fw_regions_for_caps(0x34E40226u)->type == 3 && fw_regions_for_caps(0x24E40226u)->type == 2);
    char h50[65], h100[65];
    writes(E50, h50);
    writes(E100, h100);
    unknown(0);
    // the part decides, never a constant: the same call on the 50T after the 100T works as before
    part(2);
    CHECK(FW_APP_ADDR == 0x220000u);
    printf("test_flashregion: %d checks, %d failed\n", checks, fails);
    printf("flash50 sha256 %s\n", h50);
    printf("flash100 sha256 %s\n", h100);
    return fails ? 1 : 0;
}
