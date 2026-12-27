// T373 (#516): the ROM files of one folder and its subfolders, sorted to the installed cores: what each core takes, what it still misses, and the copy into <core>/roms/.
// What a core needs comes from its .cor (coremaint.h CmRows). A file is taken by its name and size, a Kickstart by its size and the version in its first bytes, as the Amiga
// cores take it. Nothing that is there is overwritten; the originals stay. Pure code over CmFs, FoFs and a page reader: tests/hostapp/test_romimport.cc runs it on a RAM disk.
#ifndef HOST_ROMIMPORT_H
#define HOST_ROMIMPORT_H

#include "coremaint.h"
#include "hostfs.h"

struct HostPageEntry;
typedef int (*RiPage)(const char *path, const char *after, bool after_dir, HostPageEntry *out, int n, int *total);      // hostfs_page

#define RI_FILES 256         // files that some core takes
#define RI_COPIES 512
#define RI_DEPTH 8           // folders below the one that was picked
#define RI_SET_MAX 8         // files of a ROM set a core reads (romsetspec.h ROMSET_MAX)

struct RiFile {
    char path[CM_PATH];
    uint8_t name_at;         // the file name inside path
    bool head, hashed;       // a Kickstart's version is in ver / rev; the SHA-256 was read
    uint16_t ver, rev;
    uint32_t size;
    uint8_t sha[32];
    const char *name(void) const { return path + name_at; }
};

struct RiCopy {
    short file, core;
    bool done;
    char as[48];             // the name it gets
    const char *why;         // after the copy: null = copied and checked, else what went wrong
};

struct RiCore {
    char label[56];          // "SD vic20": the medium and the .cor without its extension
    char dir[CM_PATH];       // the core's folder "/SD/cores/vic20"
    bool known;              // it states its ROM needs
    int need, have, after;   // ROM files it must have, there now, there after the copy
    int ncopy;
    char missing[CM_MISS];   // what is still missing after it (cm_miss_text's form)
    char unsure[56];         // a name the folder holds more than once with different contents, "" none
    CmRows *rows;
};

struct RiPlan {
    char root[CM_PATH];
    int ncores, nfiles, ncopies, seen;
    bool full;               // more files or copies than the plan holds
    bool unread;             // a folder could not be read
    RiCore core[CM_CORES];
    RiFile file[RI_FILES];
    RiCopy copy[RI_COPIES];
    RiPlan() : ncores(0), nfiles(0), ncopies(0), seen(0), full(false), unread(false) { root[0] = 0; }
    ~RiPlan();
    RiPlan(const RiPlan &) = delete;
    RiPlan &operator=(const RiPlan &) = delete;
};

typedef bool (*RiTick)(void *ctx, const char *what, int files);       // called per folder and per core; true stops

// 1. the installed cores and their needs. 2. the files of `root`. 3. which core gets what. Each false when `tick` stopped it (or no memory for the rows).
bool ri_cores(CmFs &list, RiPlan *p, RiTick tick, void *ctx);
bool ri_walk(RiPage page, FoFs &fs, const char *root, RiPlan *p, RiTick tick, void *ctx);
bool ri_sort(CmFs &list, FoFs &fs, RiPlan *p, RiTick tick, void *ctx);
// One copy: makes <core>/ and <core>/roms/ when they are not there, copies and reads back (fileops.cc). The result is in the entry's `why`; false: the person stopped it.
bool ri_copy(FoFs &fs, RiPlan *p, int i, uint8_t *buf, uint32_t cap, FoProgress cb, void *ctx);

#endif
