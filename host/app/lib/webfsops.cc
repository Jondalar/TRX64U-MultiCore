#include "webfsops.h"
#include "webfile.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>

#define BOOTCFG "/Flash/boot.cfg"
#define MENUCFG "/Flash/menu.cfg"
#define MENUNEW "/Flash/menu.new"

static bool host_own(const char *p) { return !strcasecmp(p, BOOTCFG) || !strcasecmp(p, MENUCFG) || !strcasecmp(p, MENUNEW); }

static int map(FoResult r, const char **why)
{
    *why = fo_text(r);
    switch (r) {
    case FO_OK: *why = ""; return 0;
    case FO_EXISTS: return 409;
    case FO_ERR_NOSRC: return 404;
    case FO_ERR_NOTFILE: case FO_ERR_NOTDIR: case FO_ERR_SAME: return 400;
    case FO_ERR_DIR_NOTEMPTY: return 409;
    case FO_ERR_NOROOM: return 507;
    case FO_CANCELLED: return 423;
    default: return 500;
    }
}

int webfs_mkdir(FoFs &fs, const char *path, const char **why)
{
    char p[220];
    int st = webfile_check(path, p, sizeof(p), why);
    if (st) {
        return st;
    }
    FoStat s;
    if (fs.stat(p, &s)) {
        *why = s.dir ? "A folder of that name is there." : "A file of that name is there.";
        return 409;
    }
    char parent[220];
    snprintf(parent, sizeof(parent), "%s", p);
    *strrchr(parent, '/') = 0;
    if (!fs.stat(parent, &s) || !s.dir) {
        *why = "That folder is not there.";
        return 404;
    }
    if (!fs.make_dir(p)) {
        *why = fs.refuse_why() ? fs.refuse_why() : "The drive did not make the folder.";
        return 500;
    }
    *why = "";
    return 0;
}

int webfs_rename(FoFs &fs, const char *path, const char *name, char *newpath, int cap, const char **why)
{
    char p[220], q[300];
    int st = webfile_check(path, p, sizeof(p), why);
    if (st) {
        return st;
    }
    if (host_own(p)) {
        *why = "That file is the boot menu itself and is not renamed here.";
        return 403;
    }
    if (!webfile_name_ok(name)) {
        *why = "A name holds a character the drives cannot keep.";
        return 400;
    }
    snprintf(q, sizeof(q), "%s", p);
    *strrchr(q, '/') = 0;
    snprintf(newpath, (size_t)cap, "%s/%s", q, name);
    char n[220];
    if (strlen(newpath) > 200 || (st = webfile_check(newpath, n, sizeof(n), why)) != 0) {
        *why = st ? *why : "The name is too long.";
        return st ? st : 400;
    }
    FoStat s;
    if (!fs.stat(p, &s)) {
        *why = "That is not there any more.";
        return 404;
    }
    if (fs.stat(n, &s) && strcasecmp(p, n)) {
        *why = "Something of that name is there.";
        return 409;
    }
    if (!fs.rename(p, n)) {
        *why = fs.refuse_why() ? fs.refuse_why() : "The drive did not rename it.";
        return 500;
    }
    snprintf(newpath, (size_t)cap, "%s", n);
    *why = "";
    return 0;
}

int webfs_delete_check(FoFs &fs, const char *path, char *what, int cap, const char **why)
{
    char p[220];
    int st = webfile_check(path, p, sizeof(p), why);
    if (st) {
        return st;
    }
    if (host_own(p)) {
        *why = "That file is the boot menu itself and is not deleted here.";
        return 403;
    }
    FoStat s;
    if (!fs.stat(p, &s)) {
        *why = "That is not there any more.";
        return 404;
    }
    if (s.dir && fs.dir_entries(p) != 0) {
        *why = "The folder is not empty: only empty folders are deleted.";
        return 409;
    }
    snprintf(what, (size_t)cap, "%s %s", s.dir ? "the folder" : "the file", strrchr(p, '/') + 1);
    *why = "";
    return 0;
}

int webfs_delete(FoFs &fs, const char *path, const char **why)
{
    char what[120], p[220];
    int st = webfs_delete_check(fs, path, what, sizeof(what), why);
    if (st) {
        return st;
    }
    webfile_check(path, p, sizeof(p), why);
    return map(fo_delete(fs, p), why);
}

int webfs_plan(FoFs &fs, bool move, const char *src, const char *dstdir, FoPlan *plan, const char **why)
{
    char s[220], d[220];
    int st = webfile_check(src, s, sizeof(s), why);
    if (st) {
        return st;
    }
    if (move && host_own(s)) {
        *why = "That file is the boot menu itself and is not moved here.";
        return 403;
    }
    char probe[260];
    snprintf(probe, sizeof(probe), "%s/x", dstdir);                   // the target folder follows the same rules as a file in it
    if ((st = webfile_check(probe, d, sizeof(d), why)) != 0) {
        return st;
    }
    *strrchr(d, '/') = 0;
    FoResult r = fo_plan(fs, s, d, move, plan);
    if (r == FO_OK || r == FO_EXISTS) {
        if (host_own(plan->dst)) {
            *why = "That file is the boot menu itself and is not overwritten here.";
            return 403;
        }
    }
    if (r == FO_OK) {
        *why = "";
        return 0;
    }
    if (r == FO_EXISTS) {
        *why = "A file of that name is there.";
        return 409;
    }
    return map(r, why);
}

int webfs_run(FoFs &fs, bool move, const FoPlan &plan, bool replace, uint8_t *buf, uint32_t buflen, FoProgress cb, void *ctx, const char **why)
{
    return map(move ? fo_move(fs, plan, replace, buf, buflen, cb, ctx) : fo_copy(fs, plan, replace, buf, buflen, cb, ctx), why);
}
