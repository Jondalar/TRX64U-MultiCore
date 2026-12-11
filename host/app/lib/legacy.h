// Starting a full firmware from a .cfw (T115 D2-D4): the host checks the image, keeps the bitstream of the FPGA it runs on in ONE
// scratch file of the flash drive, stages the application in DDR2 under the right address map, and hands over with an
// ICAP IPROG whose WBSTAR is the file's flash address. Nothing returns: a power cycle loads the host again (D6).
// The parsing (cfw.h) and the cluster walk (fatwalk.h) are pure and benched; this file is the board half.
#ifndef HOST_LEGACY_H
#define HOST_LEGACY_H

#include <stdint.h>
#include "coreboot.h"          // core_progress_t, the STEP_* numbers
#include "cfw.h"

#define LEGACY_DIR   "/Flash/legacy"
#define LEGACY_FILE  "fullcore.bit"
#define LEGACY_APP_FILE "fullcore.app"      // T290: the staged application beside the bitstream copy, one run of clusters (the boot ROM copies it from the flash)
#define LEGACY_STAMP "fullcore.stm"        // T135 D10: what the scratch file holds (a line of text), written last, after the bitstream

struct LegacyPlan {
    CfwInfo info;
    uint32_t flash_addr;       // where the scratch file starts in the SPI flash
    uint32_t stage_len;        // the staged application, rounded up to 128 bytes
};

// Reads and checks the .cfw, stages the application in DDR2, brings the scratch file in the flash drive up to date (written
// only when it differs from the bitstream) and checks it again on every start: one run of clusters, bytes equal. The
// steps, as for core_progress_t: STEP_VERIFY the image, STEP_DECOUPLE the flash write, STEP_ICAP the flash file check.
// On failure *why says what is wrong and nothing has been handed over.
// path is a .cfw or a large .cor (T115 section 7; cfw_probe reads both, the start is the same). verify: for a large .cor, the SHA-256 of the
// bitstream and of the application is computed while they are read and compared with the manifest (a start of an entry that was added
// earlier passes false: the full check ran when it was added); a .cfw has no hashes.
// direct (T135 D10, a direct start): nothing is verified (verify is ignored), and when the stamp beside the scratch file names this very bitstream and the
// file has the recorded length, the bitstream is not read, not compared and not written: the only check is that the file is complete. Without a
// matching stamp the bitstream is brought into the file as above and the stamp written after it.
// patch (T271): the path of a registered .txp; its application is staged instead of the entry's own (the entry still brings the bitstream and the address map). Nothing is
// written to the flash's application slot either way.
bool legacy_stage(const char *path, LegacyPlan *p, const char **why, core_progress_t cb, void *ctx, bool verify = false, bool direct = false, const char *patch = 0);

// The stamp text a bitstream gets (pure; tests/hostapp): "cor2|<core id>|<bitstream length>|<its SHA-256 from the manifest>" for a large .cor,
// "cfw3|<file size>|<mtime>|<bitstream offset>|<length>" for a .cfw (no hashes in a .cfw). file_mtime is the directory entry's.
int legacy_stamp_text(const CfwInfo &ci, uint32_t file_mtime, char *out, int max);

// T290 (docs/specs/done/T290-stock-fast-start.md): a firmware started from the power-on instead of from this running host, by the boot ROM.
// legacy_fast_arm writes the staged application as the second file beside the bitstream copy (not written again when equal) and the fast-start record
// (kind FSR_ONESHOT: the next power-on only; D9: the host arms no FSR_PERSISTENT any more). Only for a stock firmware (cfw_vendor): false for our own large .cor.
// Call it after legacy_stage, before the flash is locked. false: *why says why; the start can go on as before (legacy_jump).
bool legacy_fast_arm(const LegacyPlan &p, int kind, const char **why, core_progress_t cb, void *ctx);
// Removes the record (nothing is erased when there is none).
void legacy_fast_clear(void);

// T290 D9: true when a fast start failed at this boot: an unused one-shot record is still in the flash (the boot ROM refused it), or the boot ROM's DDR2 marker says the
// bitstream copy did not come up and the FPGA fell back to this host, or the boot ROM stopped after it began to mark the one-shot used. The marker is cleared by the
// call; the record is not (the caller clears it with legacy_fast_clear).
bool legacy_fast_failed(void);
// A start of a stock firmware (menu or direct, D7/D9): arms a one-shot and asks the ESP32 for the power cycle. Does not return when the request went out; false (record cleared) when it did not.
bool legacy_fast_oneshot(const LegacyPlan &p, const char **why, core_progress_t cb, void *ctx);

// Hands over: interrupts and network off, boot magic, trampoline, copy of the application to 0x30000, IPROG. Does not return.
void legacy_jump(const LegacyPlan *p) __attribute__((noreturn));

#endif
