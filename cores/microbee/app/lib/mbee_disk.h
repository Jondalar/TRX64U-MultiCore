// The Microbee's two floppy drives and its tape. A disk image (CPCEMU .dsk standard or extended, raw ss80 .ss8, raw ds80 .ds8) is copied as it is
// into a slot of the core's DDR2 window; the core's FDCs (wd1793 x 2, through mbee_blk.v) read and write it there, and the application writes what
// they changed back into the file. The core keeps one dirty bit per 16 KB chunk of an image (D0_DIRTY / D1_DIRTY, write-1-to-clear); the poll takes
// the bits (clearing them in the core first, so a write that lands during the copy sets its bit again), and a drive's chunks go to its file when the
// writes have stopped for a second or the drive has been dirty for five. Eject, mount over a mounted drive and reset flush first. A .tap tape is
// copied into its slot and played by the core (microbee_tape: LOAD in BASIC starts it). Written for this project (TREX), after
// cores/cpc/app/lib/cpc_disk.cc. Pure: CoreIo and CoreFs only.
#ifndef COREAPP_MBEE_DISK_H
#define COREAPP_MBEE_DISK_H

#include "ctx.h"

#define MBD_IDLE_MS 1000
#define MBD_MAX_DIRTY_MS 5000

struct MbeeDisk {
    CoreFile *file;
    bool mounted, writable, err_told, unsynced;
    uint32_t size;
    uint64_t pending;
    uint32_t first_ms, last_ms, try_ms;
    char name[56];
    char path[FS_PATH_MAX];
};

struct MbeeTape {
    bool loaded;
    uint32_t size;
    char name[56];
    char path[FS_PATH_MAX];
};

struct MbeeMedia {
    MbeeDisk d[2];
    uint8_t wp_bits;              // b0/b1: the protect bits given to the core (DISK_CTRL b4/b5)
    MbeeTape tape;
};

int mbd_mount(CoreCtx *c, MbeeMedia *s, int drive, const char *path, char *msg, int msglen);
int mbd_eject(CoreCtx *c, MbeeMedia *s, int drive, char *msg, int msglen);
void mbd_poll(CoreCtx *c, MbeeMedia *s, bool force);
bool mbd_flush_all(CoreCtx *c, MbeeMedia *s, char *msg = 0, int msglen = 0);
bool mbd_pending(CoreCtx *c, const MbeeMedia *s);
const char *mbd_name(const MbeeMedia *s, int drive);

int mbt_insert(CoreCtx *c, MbeeMedia *s, const char *path, char *msg, int msglen);
void mbt_eject(CoreCtx *c, MbeeMedia *s);
void mbt_rewind(CoreCtx *c, MbeeMedia *s);
const char *mbt_name(const MbeeMedia *s);

#endif
