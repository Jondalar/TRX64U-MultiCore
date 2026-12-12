// T297: is a large core in the flash drive already? Pure code (no board, no SD card): the stamp text and the decision over what the flash holds,
// benched natively (tests/hostapp/test_legacystamp.cc, test_legacyhave.cc). legacy.cc supplies the flash through LhIo.
#ifndef HOST_LEGACYHAVE_H
#define HOST_LEGACYHAVE_H

#include <stdint.h>
#include "cfw.h"

// Standard CRC-32 (reflected 0xEDB88320): c is the running value (0 at the start).
uint32_t lh_crc32(uint32_t c, const uint8_t *p, uint32_t n);

// The identity text a staged core gets (what the stamp's first line(s) say): "cor4|<core id>|<bitstream length>|<its SHA-256>|<application SHA-256>\n" for a large .cor (vendor firmware's
// patched copy; "cor4o" for our own), "cfw4|<file size>|<mtime>|<bitstream offset>|<length>\n" for a .cfw. patch_sha (a .txp's application SHA-256, 64 hex digits)
// adds the line "patch|<sha>\n": the application in the flash is the patch's. Returns the length or -1.
int legacy_stamp_text(const CfwInfo &ci, uint32_t file_mtime, char *out, int max, const char *patch_sha = 0);

// The stamp file: identity, then "crc XXXXXXXX\n" (bitstream CRC-32) and "app crc XXXXXXXX len N\n" (the staged application's CRC-32 and length).
int lh_stamp_build(const char *ident, uint32_t bit_crc, uint32_t app_crc, uint32_t app_len, char *out, int max);
// true when text[0..n) is exactly that file for `ident`.
bool lh_stamp_parse(const char *text, uint32_t n, const char *ident, uint32_t *bit_crc, uint32_t *app_crc, uint32_t *app_len);

struct LhIo {
    void *ctx;
    bool (*stamp_read)(void *ctx, char *buf, uint32_t max, uint32_t *n);               // the stamp file's bytes; false: no stamp
    bool (*file_info)(void *ctx, int which, uint32_t *size, uint32_t *first);          // which 0 = bitstream file, 1 = application file; false: missing
    int (*contiguous)(void *ctx, uint32_t first, uint32_t size, uint32_t *flash_addr); // 0: one run, *flash_addr set; 1: not one run; -1: read error
    void (*flash_read)(void *ctx, uint32_t addr, void *buf, uint32_t n);
    int (*progress)(void *ctx, int pct);                                              // 0..100 over the whole decision; non-zero: stop
};

enum LhResult { LH_HAVE, LH_NO_STAMP, LH_STAMP_OTHER, LH_NO_BIT, LH_NO_APP, LH_BIT_RUN, LH_APP_RUN, LH_BIT_CRC, LH_APP_CRC, LH_IO, LH_ABORT };
const char *lh_result_str(LhResult r);

struct LhFound {
    uint32_t bit_addr, app_addr;      // flash addresses of the two files (LH_HAVE)
    uint32_t bit_crc, app_crc;        // what the files hold (read back), as far as the decision got
};

// "In flash": the stamp names this identity, the two files have the lengths bit_len and stage_len, each in one run of clusters, and each read back from the flash has
// the CRC-32 the stamp records. Anything else is a result that says what is missing; the caller copies then.
LhResult lh_decide(const LhIo &io, const char *ident, uint32_t bit_len, uint32_t stage_len, LhFound *out);

#endif
