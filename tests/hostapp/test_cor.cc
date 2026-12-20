// Host test of the boot app's .cor reader (coreapp/src/cor.cc): a partial core of 0.3.x is refused and names itself (T284 S3), a large core reads, its parts are hashed.
// tests/hostapp/run.sh builds the bundles (tools/cor_pack.py pack-large; the 0.3.x bundle is written by test_cor_pack.legacy_partial), compiles this natively and runs it.
#include "cor.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>
#include <vector>

struct MemSrc : CorSource {
    std::vector<uint8_t> d;
    uint32_t size() { return d.size(); }
    bool read(uint32_t off, void *b, uint32_t n) {
        if ((uint64_t)off + n > d.size()) return false;
        memcpy(b, d.data() + off, n);
        return true;
    }
};

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static bool load(MemSrc &s, const char *path)
{
    FILE *f = fopen(path, "rb");
    if (!f) { printf("cannot open %s\n", path); fails++; return false; }
    uint8_t b[4096]; size_t n;
    s.d.clear();
    while ((n = fread(b, 1, sizeof(b), f)) > 0) s.d.insert(s.d.end(), b, b + n);
    fclose(f);
    return true;
}

int main(int argc, char **argv)
{
    // argv[1] a partial core of 0.3.x, argv[2] a large core, argv[3] the application it was made with, argv[4] a large core with the short name "PET",
    // argv[5] a partial manifest that names nothing
    MemSrc p, s;
    CorInfo ci;
    if (argc < 6 || !load(p, argv[1]) || !load(s, argv[2])) return 1;

    // S3: the partial core is no core of this host. It is refused as COR_ERR_PARTIAL, and it names itself so the message can say which one it is
    memset(&ci, 0, sizeof(ci));
    CHECK(cor_probe(p, ci) == COR_ERR_PARTIAL);
    CHECK(!strcmp(ci.name, "VIC-20 \"test\"") && !strcmp(ci.version, "0.1"));
    CHECK(!ci.large);
    const char *m = cor_result_str(COR_ERR_PARTIAL);
    CHECK(strstr(m, "0.3.x") && strstr(m, "large"));
    CHECK(cor_probe(p, ci) != COR_OK);                         // nothing about a well formed partial core makes it startable
    MemSrc nn;
    if (load(nn, argv[5])) CHECK(cor_probe(nn, ci) == COR_ERR_FORMAT);
    MemSrc pt = p; pt.d.resize(pt.d.size() - 3);               // damaged: not a bundle, the refusal is a format error
    CHECK(cor_probe(pt, ci) == COR_ERR_FORMAT);

    // a large core reads: header, parts, hashes
    CHECK(cor_probe(s, ci) == COR_ERR_LARGE);
    CHECK(ci.large && !strcmp(ci.name, "Amiga 1200 \"test\"") && !strcmp(ci.version, "0.3.0"));
    CHECK(ci.app_load == 0x30000 && ci.app_entry == 0x30000 && ci.size[COR_PART_ICON] == 2048);
    CHECK(ci.size[COR_PART_PARTIAL] == 0 && ci.size[COR_PART_FULL] > 0);
    std::vector<uint8_t> bit(ci.size[COR_PART_FULL]);
    CHECK(cor_read_part(s, ci, COR_PART_FULL, bit.data(), 0, 0) == COR_OK);
    std::vector<uint8_t> app(ci.size[COR_PART_APP]);
    CHECK(cor_read_part(s, ci, COR_PART_APP, app.data(), 0, 0) == COR_OK);
    MemSrc a;
    load(a, argv[3]);
    CHECK(a.d == app);
    // damage the app part: hash refused, probe still fine
    MemSrc bad = s;
    bad.d[ci.off[COR_PART_APP] + 5] ^= 1;
    CHECK(cor_probe(bad, ci) == COR_ERR_LARGE);
    CHECK(cor_read_part(bad, ci, COR_PART_APP, app.data(), 0, 0) == COR_ERR_HASH);
    // truncated, wrong magic
    MemSrc t = s; t.d.resize(t.d.size() - 3);
    CHECK(cor_probe(t, ci) == COR_ERR_FORMAT);
    MemSrc mg = s; mg.d[0] = 'X';
    CHECK(cor_probe(mg, ci) == COR_ERR_FORMAT);
    // a large core with a contract or a host key is no large core
    {
        MemSrc nk = s;
        const char *k = "\"idcode\"";
        std::string all((const char *)nk.d.data(), nk.d.size());
        size_t at = all.find(k);
        CHECK(at != std::string::npos);
        nk.d[at + 2] = 'X';                    // "iXcode": the field is gone
        CHECK(cor_probe(nk, ci) == COR_ERR_FORMAT);
    }
    // T209 D15: the text tile's short name is optional: none in large.cor, "PET" in large_short.cor
    {
        CorInfo c0, c1;
        MemSrc sh;
        CHECK(cor_probe(s, c0) == COR_ERR_LARGE && c0.shortn[0] == 0);
        if (load(sh, argv[4])) {
            CHECK(cor_probe(sh, c1) == COR_ERR_LARGE && !strcmp(c1.shortn, "PET"));
        }
    }
    printf(fails ? "FAILED %d\n" : "test_cor: all ok\n", fails);
    return fails != 0;
}
