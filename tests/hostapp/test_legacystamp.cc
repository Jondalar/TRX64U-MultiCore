// Host test of the legacy stamp (legacyhave.cc: legacy_stamp_text, lh_stamp_build, lh_stamp_parse) and of the order of the staging (legacy.cc needs the board, so the
// order is read from its source, as the stamp removal is in run.sh).
// T297: the version prefix is 4 ("cor4", "cor4o", "cfw4"): every stamp written before has no application line and is never equal to what a start wants, so the next start copies.
#include "legacyhave.h"
#include "cor.h"
#include <stdio.h>
#include <string.h>
#include <string>
#include <fstream>
#include <sstream>
static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)
static size_t at(const std::string &s, const char *needle, size_t from = 0) { return s.find(needle, from); }
int main(int argc, char **argv)
{
    CfwInfo ci; memset(&ci, 0, sizeof(ci));
    char t[256];
    ci.from_cor = true; snprintf(ci.id, sizeof(ci.id), "amiga"); ci.bit_len = 1234; snprintf(ci.bit_sha, sizeof(ci.bit_sha), "abcd"); snprintf(ci.app_sha, sizeof(ci.app_sha), "a1");
    ci.cor_origin = COR_ORIGIN_TRX;                          // an own core: its bytes are not patched
    CHECK(legacy_stamp_text(ci, 0, t, sizeof(t)) > 0 && !strcmp(t, "cor4o|amiga|1234|abcd|a1\n"));
    ci.cor_origin = COR_ORIGIN_FOREIGN;                      // T290 S4: a vendor firmware's copy is patched, so its stamp differs from the unpatched copy's
    CHECK(legacy_stamp_text(ci, 0, t, sizeof(t)) > 0 && !strcmp(t, "cor4|amiga|1234|abcd|a1\n"));
    {   // B1: the same bitstream with another application (a promote restamps the application) is another identity
        char t2[256];
        snprintf(ci.app_sha, sizeof(ci.app_sha), "a2");
        CHECK(legacy_stamp_text(ci, 0, t2, sizeof(t2)) > 0 && strcmp(t, t2) != 0 && !strcmp(t2, "cor4|amiga|1234|abcd|a2\n"));
        snprintf(ci.app_sha, sizeof(ci.app_sha), "a1");
    }
    ci.cor_origin = COR_ORIGIN_BACKUP;
    CHECK(legacy_stamp_text(ci, 0, t, sizeof(t)) > 0 && !strcmp(t, "cor4|amiga|1234|abcd|a1\n"));
    // a patch's application is part of what the flash holds
    CHECK(legacy_stamp_text(ci, 0, t, sizeof(t), "ff00") > 0 && !strcmp(t, "cor4|amiga|1234|abcd|a1\npatch|ff00\n"));
    CHECK(legacy_stamp_text(ci, 0, t, 10) == -1);
    ci.cor_origin = COR_ORIGIN_TRX;
    // the stamp files of the older versions, byte for byte as they were written, are not what a start wants
    legacy_stamp_text(ci, 0, t, sizeof(t));
    const char *old_cor[] = { "cor|amiga|1234|abcd\n", "cor2|amiga|1234|abcd\n", "cor3|amiga|1234|abcd\n" };
    for (int i = 0; i < 3; i++) {
        CHECK(strncmp(t, old_cor[i], strlen(old_cor[i])) != 0);
    }
    ci.from_cor = false; ci.file_size = 10; ci.bit_off = 20; ci.bit_len = 30;
    CHECK(legacy_stamp_text(ci, 7, t, sizeof(t)) > 0 && !strcmp(t, "cfw4|10|7|20|30\n"));
    CHECK(strncmp(t, "cfw3|10|7|20|30\n", 16) != 0 && strncmp(t, "cfw|10|7|20|30\n", 15) != 0);

    // the stamp file: identity, the bitstream CRC, the application's CRC and length
    char s[400];
    const char *id = "cor4o|amiga|1234|abcd|a1\n";
    int n = lh_stamp_build(id, 0x1A2B3C4D, 0xDEADBEEF, 1298176, s, sizeof(s));
    CHECK(n > 0 && !strcmp(s, "cor4o|amiga|1234|abcd|a1\ncrc 1a2b3c4d\napp crc deadbeef len 1298176\n"));
    uint32_t bc = 0, ac = 0, al = 0;
    CHECK(lh_stamp_parse(s, (uint32_t)n, id, &bc, &ac, &al) && bc == 0x1A2B3C4D && ac == 0xDEADBEEF && al == 1298176);
    CHECK(!lh_stamp_parse(s, (uint32_t)n, "cor4o|amiga|1235|abcd|a1\n", &bc, &ac, &al));             // another core
    CHECK(!lh_stamp_parse(s, (uint32_t)n - 1, id, &bc, &ac, &al));                                  // cut short
    std::string longer = std::string(s) + "x";
    CHECK(!lh_stamp_parse(longer.c_str(), (uint32_t)longer.size(), id, &bc, &ac, &al));            // something after the application line
    const char *old3 = "cor4o|amiga|1234|abcd|a1\ncrc 1a2b3c4d\n";                                       // a stamp without the application line (the T135 shape)
    CHECK(!lh_stamp_parse(old3, (uint32_t)strlen(old3), id, &bc, &ac, &al));
    std::string bad = s;
    bad[bad.find("deadbeef")] = 'g';
    CHECK(!lh_stamp_parse(bad.c_str(), (uint32_t)bad.size(), id, &bc, &ac, &al));
    CHECK(lh_stamp_parse(s, (uint32_t)n, id, 0, 0, 0));
    CHECK(lh_crc32(0, (const uint8_t *)"123456789", 9) == 0xCBF43926u);                              // the standard check value
    CHECK(lh_crc32(lh_crc32(0, (const uint8_t *)"1234", 4), (const uint8_t *)"56789", 5) == 0xCBF43926u);

    // S1: the order in legacy_stage, read from the code: the SD read of the bitstream (with the manifest's SHA-256 as the check) comes before the header patch, the patch before the
    // CRC of the stamp; there is one read of each part (no reread); the core's data are not read before the flash decision (legacy_flash_have) of the trusted start.
    if (argc > 2) {
        std::ifstream f(argv[1]);
        std::stringstream ss;
        ss << f.rdbuf();
        std::string src = ss.str();
        size_t st = at(src, "bool legacy_stage(const char *path");
        size_t en = at(src, "bool legacy_restage_app(");
        CHECK(st != std::string::npos && en != std::string::npos);
        std::string stage = src.substr(st, en - st);
        size_t have = at(stage, "legacy_flash_have(fv, geo, ident"), rd = at(stage, "sv_read(src, jb)"), patch = at(stage, "patched(ci, bit);"), crc = at(stage, "lh_crc32(0, bit");
        CHECK(have != std::string::npos && rd != std::string::npos && patch != std::string::npos && crc != std::string::npos);
        CHECK(have < rd && rd < patch && patch < crc);
        CHECK(at(stage, "ci.from_cor ? ci.bit_sha : NULL, !ci.from_cor") != std::string::npos);        // the .cor read carries its SHA-256, the .cfw its two reads
        CHECK(at(stage, "sv_read(src, jb)", rd + 1) == std::string::npos);                              // one read of the bitstream
        CHECK(at(stage, "reread") == std::string::npos);
        CHECK(at(stage, "stamp_write(") > at(stage, "write_file(") && at(stage, "stamp_write(") > at(stage, "parts[2]"));   // the stamp after both files
        size_t fa = at(src, "bool legacy_fast_arm("), fc = at(src, "void legacy_fast_clear(");
        CHECK(fa != std::string::npos && fc > fa && src.substr(fa, fc - fa).find("cfw_vendor") == std::string::npos);        // D8: no vendor gate in the arm
        std::ifstream hf(argv[2]);
        std::stringstream hs;
        hs << hf.rdbuf();
        std::string hc = hs.str();
        CHECK(hc.find("cfw_vendor(plan.info)") == std::string::npos);                                    // ... nor in the start sequence
    }
    printf("%d checks, %d failed\n", checks, fails);
    return fails != 0;
}
