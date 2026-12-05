// T271 S1, S5-S7 (the reader): the .txp read side of host-app (txp.cc) against files made by tools/txp_pack.py and by tests/hostapp/mktxptest.py:
// the good file, the same manifest in another key order, every refusal the format section names, the application's SHA-256, which bitstreams a patch fits,
// and the ESP32 comparison (D2). No negative control: not a flash or persistence operation (T174 D5.4).
//   test_txp <dir of mktxptest.py> [real .txp]
#include "txp.h"
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

static int g_fail = 0, g_pass = 0;
#define CHECK(c) do { if (c) { g_pass++; } else { g_fail++; printf("  FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

struct MemSrc : CorSource {
    std::vector<uint8_t> b;
    int reads = 0;
    uint32_t size() override { return (uint32_t)b.size(); }
    bool read(uint32_t off, void *buf, uint32_t len) override
    {
        reads++;
        if ((uint64_t)off + len > b.size()) return false;
        memcpy(buf, b.data() + off, len);
        return true;
    }
};

static bool load(const std::string &path, MemSrc &m)
{
    FILE *f = fopen(path.c_str(), "rb");
    if (!f) return false;
    uint8_t buf[65536];
    size_t n;
    m.b.clear();
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) m.b.insert(m.b.end(), buf, buf + n);
    fclose(f);
    return true;
}

static txp_result_t probe(const std::string &dir, const char *name, TxpInfo *ti)
{
    MemSrc m;
    if (!load(dir + "/" + name, m)) { printf("  cannot read %s/%s\n", dir.c_str(), name); g_fail++; return TXP_ERR_IO; }
    return txp_probe(m, *ti);
}

int main(int argc, char **argv)
{
    if (argc < 2) { fprintf(stderr, "usage: test_txp DIR [REAL.txp]\n"); return 2; }
    std::string d = argv[1];
    static TxpInfo ti;
    std::vector<std::string> bits;
    {
        FILE *f = fopen((d + "/bits.txt").c_str(), "r");
        char l[100];
        while (f && fgets(l, sizeof(l), f)) { l[strcspn(l, "\n")] = 0; bits.push_back(l); }
        if (f) fclose(f);
    }
    CHECK(bits.size() == 3);

    // S1 (reader): the good file
    CHECK(probe(d, "good.txp", &ti) == TXP_OK);
    CHECK(!strcmp(ti.name, "prkl") && !strcmp(ti.version, "1.2.1s2p19") && !strcmp(ti.author, "jusii"));
    CHECK(!strcmp(ti.base_product, "C64 Ultimate") && !strcmp(ti.base_version, "1.2.1") && !strcmp(ti.esp_version, "1.14") && !strcmp(ti.esp_tested, "1.14"));
    CHECK(ti.nbits == 2 && ti.bits[0].idcode == 0x0362C093 && ti.bits[1].idcode == 0x03631093 && !strcmp(ti.bits[0].sha, bits[0].c_str()) && !strcmp(ti.bits[1].sha, bits[1].c_str()));
    CHECK(ti.app_size == 0x12345 && strlen(ti.app_sha) == 64 && !strcmp(ti.app_commit, "7a056bf3"));
    MemSrc g;
    CHECK(load(d + "/good.txp", g) && ti.app_off + ti.app_size == g.size());
    CHECK(txp_verify_app(g, ti) == TXP_OK);

    // the header and manifest are read, the application is not (a menu draw must not hash 1.3 MB)
    { MemSrc m; load(d + "/good.txp", m); TxpInfo t2; txp_probe(m, t2); CHECK(m.reads <= 6); }

    // any valid JSON, keys in any order, with white space (the packer writes them sorted and compact; the host does not check that)
    CHECK(probe(d, "unsorted.txp", &ti) == TXP_OK && !strcmp(ti.name, "prkl") && ti.nbits == 2 && ti.app_size == 0x12345);

    // the refusals, each with its reason
    CHECK(probe(d, "bad_magic.txp", &ti) == TXP_ERR_MAGIC);
    CHECK(probe(d, "bad_nobits.txp", &ti) == TXP_ERR_NO_BITS && probe(d, "bad_nobits_key.txp", &ti) == TXP_ERR_NO_BITS);
    CHECK(probe(d, "bad_appsize.txp", &ti) == TXP_ERR_SIZE);
    CHECK(probe(d, "bad_load.txp", &ti) == TXP_ERR_LOAD && probe(d, "bad_entry.txp", &ti) == TXP_ERR_LOAD);
    CHECK(probe(d, "bad_format.txp", &ti) == TXP_ERR_FORMAT);
    CHECK(probe(d, "bad_esp.txp", &ti) == TXP_ERR_ESP);
    CHECK(probe(d, "bad_name.txp", &ti) == TXP_ERR_MANIFEST && probe(d, "bad_idcode.txp", &ti) == TXP_ERR_MANIFEST);
    CHECK(probe(d, "nonascii.txp", &ti) == TXP_ERR_MANIFEST);                       // text is printable ASCII
    CHECK(probe(d, "bad_dup_key.txp", &ti) == TXP_ERR_MANIFEST);
    CHECK(probe(d, "bad_trunc.txp", &ti) == TXP_ERR_LENGTH);
    CHECK(probe(d, "bad_extra_record.txp", &ti) == TXP_ERR_LENGTH || probe(d, "bad_extra_record.txp", &ti) == TXP_ERR_RECORDS);
    CHECK(probe(d, "bad_order.txp", &ti) == TXP_ERR_RECORDS);
    CHECK(strcmp(txp_result_str(TXP_ERR_NO_BITS), txp_result_str(TXP_ERR_SIZE)) != 0);

    // S7 (reader): an application byte that changed after the file was registered: the header is fine, the SHA-256 is not
    MemSrc bad;
    CHECK(load(d + "/bad_app_sha.txp", bad) && txp_probe(bad, ti) == TXP_OK && txp_verify_app(bad, ti) == TXP_ERR_HASH);
    CHECK(!strcmp(txp_result_str(TXP_ERR_HASH), "SHA-256 mismatch: the patch file is damaged"));

    // S2/S5: which bitstreams a patch fits (by the SHA-256 alone; the IDCODE is information)
    CHECK(probe(d, "good.txp", &ti) == TXP_OK);
    CHECK(txp_fits(ti, bits[0].c_str()) && txp_fits(ti, bits[1].c_str()) && !txp_fits(ti, bits[2].c_str()));
    CHECK(!txp_fits(ti, "") && !txp_fits(ti, 0) && !txp_fits(ti, "abc"));
    CHECK(probe(d, "fits130.txp", &ti) == TXP_OK && txp_fits(ti, bits[2].c_str()) && !txp_fits(ti, bits[0].c_str()) && !strcmp(ti.base_version, "1.3.0"));

    // S6: the ESP32 rule of D2 (the same or newer starts, older or not read asks); 1.30 is newer than 1.14 (the minor is a number)
    uint16_t a, b;
    CHECK(txp_ver_parse("1.14", &a, &b) && a == 1 && b == 14 && txp_ver_parse("V1.30", &a, &b) && a == 1 && b == 30);
    CHECK(!txp_ver_parse("1", &a, &b) && !txp_ver_parse("1.", &a, &b) && !txp_ver_parse("1.2.3", &a, &b) && !txp_ver_parse("x", &a, &b) && !txp_ver_parse("", &a, &b));
    CHECK(probe(d, "good.txp", &ti) == TXP_OK);                                      // needs 1.14
    CHECK(txp_esp_check(ti, true, 1, 14) == TXP_ESP_OK && txp_esp_check(ti, true, 1, 30) == TXP_ESP_OK && txp_esp_check(ti, true, 2, 0) == TXP_ESP_OK);
    CHECK(txp_esp_check(ti, true, 1, 13) == TXP_ESP_OLDER && txp_esp_check(ti, true, 1, 9) == TXP_ESP_OLDER && txp_esp_check(ti, true, 0, 99) == TXP_ESP_OLDER);
    CHECK(txp_esp_check(ti, false, 0, 0) == TXP_ESP_UNKNOWN);

    // the file an outside author built (never in the repository): accepted by the same reader
    if (argc > 2) {
        MemSrc r;
        CHECK(load(argv[2], r) && txp_probe(r, ti) == TXP_OK && txp_verify_app(r, ti) == TXP_OK);
        printf("real file: %s %s, %d bits, app %u bytes\n", ti.name, ti.version, ti.nbits, (unsigned)ti.app_size);
    }
    printf("test_txp: %d checks, %d failed\n", g_pass + g_fail, g_fail);
    return g_fail != 0;
}
