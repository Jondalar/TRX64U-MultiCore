// T358 D9, D14, D16 (#423): where MultiCore lies (the folder with cores/ and trx/) and where its settings lie, changed: copied to another medium, renamed on the same one, or only named. One rule
// for every way: the new place is complete and read back before the pointer in the flash (setloc.h) names it, and the old place is touched after that only. A cut at any point leaves the
// old place or the new one, whole. What a cut leaves half done is written in a small file in the flash (MC_JOURNAL); mc_resume finishes it at the next start, before any settings file is read
// again. No LVGL, no FreeRTOS: the file system is FoFs, the pointer goes through SetIo.
#ifndef HOST_MCMOVE_H
#define HOST_MCMOVE_H

#include "bootcfg.h"
#include "fileops.h"
#include "hostfs.h"
#include "setloc.h"

#define MC_JOURNAL  "settings.move"            // in SETLOC_FLASH_TRX, beside the pointer
#define MC_COPYING  "cores.new"                // the cores folder of a copy until it is complete: no search finds it by this name
#define MC_FOLDER   "/MultiCore"               // D12: the one folder of a new layout

typedef int (*McPageFn)(const char *path, const char *after, bool after_dir, HostPageEntry *out, int n, int *total);      // hostfs_page

struct McEnv {
    FoFs *fs;
    McPageFn page;
    SetIo *io;                                 // the pointer and the journal in the flash (read, write, remove, rename)
    int (*volumes)(SetVolume *v, int max);
    void (*wait_ms)(uint32_t ms);              // null: mc_resume looks for its media once
    uint8_t *buf;
    uint32_t buf_size;
    bool (*tick)(void *ctx, const char *what, uint64_t done, uint64_t total);      // true: stop (asked only while stopping changes nothing)
    void *ctx;
};

struct McPlace {
    char vol[SETLOC_VOL_MAX];                  // "SD", "USB0", "SD/Part2"
    char folder[SETLOC_FOLDER_MAX];            // "" = the root of the volume
    uint32_t serial, mib;
};

enum McWhat { MCW_ALL = 1, MCW_TO_FOLDER, MCW_TO_FLASH, MCW_USE };       // everything to `to`; the settings into the MultiCore folder; the settings into the flash; `to` is named, nothing moves but the settings

struct McPlan {
    int what;
    McPlace from, to;
    bool settings_in_mc;                       // now
    bool settings_after;                       // ... and afterwards
    bool rename;                               // the same volume: the cores folder gets its new place by a rename
    uint64_t bytes, room, room_need;
    int files;
    bool again;                                // the same move was cut just before the pointer: its copy is there and is written over
    bool switched;                             // after mc_run: the pointer names the new place (also when mc_run says false: the next start finishes the rest)
    int kept;                                  // files of the old place that were not deleted (mc_delete_old)
    char err[124];                             // why not, in words
};

// Where MultiCore lies now: the pointer's medium, else every volume that holds a cores folder. Returns how many. 0 with a pointer: its medium is not there.
int mc_places(const McEnv &e, McPlace *out, int max);
bool mc_volume(const McEnv &e, const char *path, McPlace *out);          // the volume of a path; folder = the rest of it
void mc_path(const McPlace &p, const char *sub, char *out, int n);       // "/SD/MultiCore/cores"
bool mc_old_layout(const McEnv &e, const McPlace &p);                    // cores or trx lie in the root of the volume

// Checks everything a person can be told before a byte is written: false with pl->err.
bool mc_plan(const McEnv &e, int what, const McPlace &from, const McPlace &to, McPlan *pl);
// Does it. False: pl->err, and the old place counts as before (or, after the pointer was written, the next start finishes: err says it).
bool mc_run(const McEnv &e, McPlan *pl);
// The old place goes: only files whose copy is at the new one. After mc_run.
void mc_delete_old(const McEnv &e, McPlan *pl);
// At the start of the host: 0 nothing to do, 1 finished (the pointer is read again by the caller), 2 a copy was cut before the pointer (the old place counts), -1 it could not be finished now.
int mc_resume(const McEnv &e);

// The text with every path below `from` moved below `to` ("/SD/cores" -> "/USB0/MultiCore/cores"); the new length, -1 when it does not fit. *hits: how many.
int mc_text(const char *in, int n, const char *from, const char *to, char *out, int cap, int *hits);

#endif
