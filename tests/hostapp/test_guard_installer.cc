// T265 D14: what the installer (update_trx.cc, write_guard) left in a flash against the host's own writers. test_guard.cc's flash model and RAM disk are reused; its main() is renamed away.
//   test_guard_installer <flash image the installer left> <application the package carries> <recovery slot image the package carries>
// 1. the recovery slot (0x1E0000-0x21EFFF) and the record sector (0x21F000-0x21FFFF) equal, byte for byte, what fw_write_recovery and fw_write_record write on a blank flash for that application;
// 2. the host's first start (guard_provision) finds recovery program and record current: it writes neither, erases nothing, and writes only the copy.
#define main guard_test_main_unused
#include "test_guard.cc"
#include "fw_part.h"
#undef main

static Bytes readf(const char *p)
{
    Bytes b;
    FILE *f = fopen(p, "rb");
    if (!f) { printf("FAIL cannot read %s\n", p); exit(2); }
    uint8_t buf[65536];
    size_t n;
    while ((n = fread(buf, 1, sizeof(buf), f)) > 0) b.insert(b.end(), buf, buf + n);
    fclose(f);
    return b;
}

int main(int argc, char **argv)
{
    test_use_part_50t();                  // T53 F4: no part until a test names it
    if (argc != 4) { printf("usage: test_guard_installer <flash> <app> <recovery>\n"); return 2; }
    Bytes flash = readf(argv[1]), app = readf(argv[2]), rec = readf(argv[3]);
    if (flash.size() < FLASH_SIZE) { printf("FAIL flash image too short\n"); return 2; }

    Board ref, got;
    memcpy(&got.f.mem[0], flash.data(), FLASH_SIZE);
    memcpy(&ref.f.mem[FW_APP_ADDR], app.data(), app.size());
    uint32_t len = (uint32_t)app.size(), crc = fw_crc32(app.data(), len);
    FwWriteResult r;
    CHECK(fw_write_recovery(&ref.f, rec.data(), (uint32_t)rec.size(), &r));
    CHECK(fw_write_record(&ref.f, len, crc, &r));
    CHECK(got.f.slice(FW_RECOVERY_ADDR, FW_RECOVERY_SLOT) == ref.f.slice(FW_RECOVERY_ADDR, FW_RECOVERY_SLOT));
    CHECK(got.f.slice(FW_RECORD_ADDR, 4096) == ref.f.slice(FW_RECORD_ADDR, 4096));
    CHECK(got.f.slice(FW_APP_ADDR, len) == app);
    FwGuardRecord fr;
    CHECK(fw_read_record(&got.f, &fr) && fr.len == len && fr.crc == crc);
    CHECK(fw_recovery_equals(&got.f, rec.data(), (uint32_t)rec.size()));

    guard_install_fs(&got.fs);
    GuardEnv env;
    memset(&env, 0, sizeof(env));
    env.fl = &got.f; env.rec_img = rec.data(); env.rec_len = (uint32_t)rec.size();
    GuardInfo gi;
    memset(&gi, 0, sizeof(gi));
    gi.start = GS_FLASH; gi.verdict = GV_MATCH; gi.rec_len = len; gi.rec_crc = crc; gi.flash_len = len; gi.flash_crc = crc;
    got.f.erases = got.f.programs = 0;
    GuardProv o;
    CHECK(guard_provision(env, gi, &o));
    CHECK(o.app_ok && o.rec_checked && !o.rec_written && !o.rec_failed && !o.record_written && !o.record_failed);
    CHECK(o.copy_written && !o.copy_failed);
    CHECK(got.f.erases == 0 && got.f.programs == 0);
    if (fails) { printf("test_guard_installer: %d FAIL\n", fails); return 1; }
    printf("PASS test_guard_installer: slot and record equal the host's writers, the first start rewrites neither and writes the copy (%u bytes app, %u bytes recovery)\n", len, (unsigned)rec.size());
    return 0;
}
