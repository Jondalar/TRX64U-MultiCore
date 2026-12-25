// T360 B/2: the page's file operations on the boot app's UI task: new folder, rename, delete, copy and move, over FoFs (fileops.h) - pure, so a test runs every rule on a RAM disk.
// The rules of delete, copy and move are fileops.cc's (the File Browser's); this adds what the page needs around them: the page's path rules (webfile.h), the host's own files
// (boot.cfg, menu.cfg) that are never deleted, renamed or overwritten, and one answer per operation: 0, or the status with a sentence for the person (`*why`).
#ifndef HOST_WEBFSOPS_H
#define HOST_WEBFSOPS_H

#include "fileops.h"

// 0 done. 400 not a name or path the page may use, 403 the host's own file, 404 not there, 409 something of that name is there, 423 busy, 507 no room, 500 the drive refused.
int webfs_mkdir(FoFs &fs, const char *path, const char **why);
int webfs_rename(FoFs &fs, const char *path, const char *name, char *newpath, int cap, const char **why);       // within its folder
// Before the question: the path is a file or an empty folder, and not the host's own. *what is a sentence naming it ("the file x.d64").
int webfs_delete_check(FoFs &fs, const char *path, char *what, int cap, const char **why);
int webfs_delete(FoFs &fs, const char *path, const char **why);
// A copy or a move: the plan (fo_plan) with the page's rules; 0 ready to run, 409 the target exists (the page asks, then runs with replace), 507 no room.
int webfs_plan(FoFs &fs, bool move, const char *src, const char *dstdir, FoPlan *plan, const char **why);
int webfs_run(FoFs &fs, bool move, const FoPlan &plan, bool replace, uint8_t *buf, uint32_t buflen, FoProgress cb, void *ctx, const char **why);

#endif
