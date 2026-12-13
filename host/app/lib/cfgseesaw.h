// T304 (docs/specs/T304-gideon-settings-seesaw.md): every stock firmware keeps its settings in the one config store of the flash (flashfw.h FW_CONFIG_ADDR, 24 sectors).
// The host keeps a copy per core, one start behind (D1): at every core start it saves the store as the settings file of the stock firmware that started last, then
// writes the new core's file into the store when the new core is a stock firmware that has one (D2: one without a file reads the store as it is; D3: the start with
// default settings erases the store instead).
// A stock firmware is a large .cor whose manifest says origin foreign or backup, started by the legacy start (legacy.cc); the caller decides it (cfw_vendor), no core
// is named here (T192 D24). Its file is "<core folder>/settings/flash_config.bin" (T148/T240 core folder, corefolder.h).
// The record of the stock firmware that started last is a file of its own, CS_REC_PATH: boot.state's last= names menu entries only (bootcfg_set_last), and a stock .cor
// started from the File Browser must move this record too, or the next start would save its store as the wrong core's file.
// Pure code over the Ultimate application's Flash class and a FoFs (the board: get_flash(), hostfs_fo(); tests/hostapp/test_cfgseesaw.cc: models that lose their power).
#ifndef HOST_CFGSEESAW_H
#define HOST_CFGSEESAW_H

#include <stdint.h>
#include "fileops.h"
#include "flashfw.h"

class Flash;

#define CS_BYTES      FW_CONFIG_LEN
#define CS_SUB        "settings"
#define CS_FILE       "flash_config.bin"
#define CS_TMP        "flash_config.tmp"            // the new file is written here, read back, and only then takes the name (S6)
#define CS_REC_DIR    "/Flash/trx"
#define CS_REC_PATH   CS_REC_DIR "/seesaw.state"    // "last=<path of the .cor>\n": the stock firmware that started last; absent = none
#define CS_PATH_MAX   200

// "<core folder>/settings" and the file in it for a .cor; false for a path corefolder_dir refuses (no .cor, no folder below the medium, too long).
bool cs_dir(const char *cor_path, char *out, int cap);
bool cs_file_path(const char *cor_path, char *out, int cap);

// The core's settings file into buf (CS_BYTES). A file that is not exactly CS_BYTES long is no file. A whole CS_TMP beside a missing file is the save a power cut
// stopped between the remove and the rename (S6): it takes the name first. false: the core has no settings file.
bool cs_load(FoFs *fs, const char *cor_path, uint8_t *buf);
// Writes buf as the core's settings file: the folders are made, CS_TMP is written and read back, the old file is removed, CS_TMP takes the name. A cut at any
// point leaves the old file whole or the new one whole (S6). false: the old file, if any, is as it was.
bool cs_save(FoFs *fs, const char *cor_path, const uint8_t *buf);

// The record: the .cor path of the stock firmware that started last ("" = none, also for a record that does not parse). cs_rec_save removes the record first, then
// writes the new one when path is not "" (a cut in between leaves none, which saves nothing at the next start). false: the record could not be removed or written.
void cs_rec_load(FoFs *fs, char *path, int cap);
bool cs_rec_save(FoFs *fs, const char *path);

struct CsBuf {
    uint8_t store[CS_BYTES];                    // the config sectors as read
    uint8_t file[CS_BYTES];                     // a settings file
};

struct CsReport {
    char last[CS_PATH_MAX];                     // the stock firmware that started last ("" = none)
    bool saved;                                 // its store was saved (or its file held it already)
    bool save_same;                             // ... its file held it already: nothing was written
    bool save_failed;                           // the store could not be read or the file not written: its file is as it was (the start goes on)
    bool restored;                              // the new core's file is in the store now
    bool erased;                                // D3: the store was erased
    bool untouched;                             // the store was left as it was (not a stock firmware, D2, or the same core again)
    bool rec_failed;                            // the record could not be changed; the start goes on (cs_switch says when that is safe)
    uint32_t erases, programs;                  // what the store write did (both 0: no sector written)
    const char *why;                            // a refusal: the start must not go on
};

// The seesaw for the start of `cor_path`. gideon: it is a stock firmware (the legacy start of a .cor of origin foreign or backup). defaults (D3, only with gideon): the
// store is erased instead of written from the file. Order (S6): the save of the last core's store; the record removed before the first sector is written; the
// sectors; the record names the new core last. false (r->why): the record could not be removed before the sectors were to be written, or the sectors could not
// be written: the caller starts nothing, because the store may now hold what a record would save as the wrong core's settings, or a mix. A record that cannot be
// written after the sectors leaves none (r->rec_failed): the start goes on. buf: CS_BYTES twice, the caller's (the board's is static).
bool cs_switch(Flash *fl, FoFs *fs, const char *cor_path, bool gideon, bool defaults, CsBuf *buf, CsReport *r);

// The board (cfgseesaw_board.cc): cs_switch over get_flash() and hostfs_fo() with a static CsBuf, the console line with the times. Plugged into the start sequence
// as HcPlatform::seesaw (host_core.h). true: the start goes on; false: *why says why it must not.
bool cs_board_switch(const char *cor_path, bool gideon, bool defaults, const char **why);

#endif
