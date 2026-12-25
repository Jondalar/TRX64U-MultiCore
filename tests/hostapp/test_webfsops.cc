// T360 B/2: the page's file operations (host/app/lib/webfsops.cc) over a RAM disk: new folder, rename, delete (file, empty folder, refused), copy and move with the
// existing-target answer, the room check, the cancel, and the host's own files that no operation touches.
#include "webfsops.h"
#include "webfile.h"
#include "web_ramfs.h"
#include <stdio.h>

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static RamFs *g_fs;
static bool is_priv(const char *p) { return strcasestr(p, "/priv/") != 0; }
static Bytes pat(size_t n, int seed) { Bytes b(n); for (size_t i = 0; i < n; i++) b[i] = (uint8_t)((i * 13 + seed) & 0xFF); return b; }

static void setup()
{
    delete g_fs;
    g_fs = new RamFs;
    g_fs->dirs = { "/SD", "/SD/games", "/SD/empty", "/USB1", "/Flash", "/Flash/trx" };
    static WebFileEnv env;
    env = { g_fs, is_priv, 0, 0 };
    webfile_set_env(&env);
}

static int cancel_after = -1;
static int prog(void *, int, uint64_t done, uint64_t) { return cancel_after >= 0 && (int64_t)done > cancel_after; }

int main()
{
    const char *why = "";
    char np[260], what[100];
    uint8_t buf[4096];
    setup();
    // mkdir
    CHECK(webfs_mkdir(*g_fs, "/SD/new", &why) == 0 && g_fs->dirs.count("/SD/new"));
    CHECK(webfs_mkdir(*g_fs, "/SD/new", &why) == 409);
    CHECK(webfs_mkdir(*g_fs, "/SD/nope/sub", &why) == 404);
    CHECK(webfs_mkdir(*g_fs, "/SD/a:b", &why) == 400 && webfs_mkdir(*g_fs, "/SD/../x", &why) == 400 && webfs_mkdir(*g_fs, "/SD", &why) == 400 && webfs_mkdir(*g_fs, "/SD/x.part", &why) == 400);
    g_fs->files["/SD/file"] = pat(3, 1);
    CHECK(webfs_mkdir(*g_fs, "/SD/file", &why) == 409);
    // rename
    g_fs->files["/SD/games/a.d64"] = pat(100, 1);
    g_fs->files["/SD/games/b.d64"] = pat(50, 2);
    CHECK(webfs_rename(*g_fs, "/SD/games/a.d64", "c.d64", np, sizeof(np), &why) == 0 && !strcmp(np, "/SD/games/c.d64") && g_fs->files.count("/SD/games/c.d64") && !g_fs->files.count("/SD/games/a.d64"));
    CHECK(webfs_rename(*g_fs, "/SD/games/c.d64", "b.d64", np, sizeof(np), &why) == 409 && g_fs->files["/SD/games/b.d64"].size() == 50);
    CHECK(webfs_rename(*g_fs, "/SD/games/c.d64", "x/y", np, sizeof(np), &why) == 400 && webfs_rename(*g_fs, "/SD/games/c.d64", "..", np, sizeof(np), &why) == 400);
    CHECK(webfs_rename(*g_fs, "/SD/games/c.d64", "z.part", np, sizeof(np), &why) == 400);
    CHECK(webfs_rename(*g_fs, "/SD/games/gone.d64", "q.d64", np, sizeof(np), &why) == 404);
    CHECK(webfs_rename(*g_fs, "/SD/games/c.d64", "C.d64", np, sizeof(np), &why) == 0);      // only the case changes
    g_fs->files["/Flash/boot.cfg"] = pat(10, 3);
    g_fs->files["/Flash/trx/ui.token"] = pat(10, 3);
    CHECK(webfs_rename(*g_fs, "/Flash/boot.cfg", "x.cfg", np, sizeof(np), &why) == 403 && g_fs->files.count("/Flash/boot.cfg"));
    CHECK(webfs_rename(*g_fs, "/Flash/trx/ui.token", "x.cfg", np, sizeof(np), &why) == 403);
    // delete
    CHECK(webfs_delete_check(*g_fs, "/SD/games/b.d64", what, sizeof(what), &why) == 0 && !strcmp(what, "the file b.d64"));
    CHECK(webfs_delete(*g_fs, "/SD/games/b.d64", &why) == 0 && !g_fs->files.count("/SD/games/b.d64"));
    CHECK(webfs_delete(*g_fs, "/SD/games/b.d64", &why) == 404);
    CHECK(webfs_delete_check(*g_fs, "/SD/games", what, sizeof(what), &why) == 409);          // not empty
    CHECK(webfs_delete(*g_fs, "/SD/empty", &why) == 0 && !g_fs->dirs.count("/SD/empty"));
    CHECK(webfs_delete(*g_fs, "/Flash/boot.cfg", &why) == 403 && g_fs->files.count("/Flash/boot.cfg"));
    CHECK(webfs_delete(*g_fs, "/Flash/MENU.CFG", &why) == 403);
    CHECK(webfs_delete(*g_fs, "/Flash/trx/ui.token", &why) == 403 && g_fs->files.count("/Flash/trx/ui.token"));
    CHECK(webfs_delete(*g_fs, "/SD/../Flash/boot.cfg", &why) == 400);
    // copy and move
    Bytes big = pat(300000, 5);
    g_fs->files["/SD/games/big.cor"] = big;
    FoPlan plan;
    CHECK(webfs_plan(*g_fs, false, "/SD/games/big.cor", "/USB1", &plan, &why) == 0);
    CHECK(webfs_run(*g_fs, false, plan, false, buf, sizeof(buf), prog, 0, &why) == 0 && g_fs->files["/USB1/big.cor"] == big && g_fs->files.count("/SD/games/big.cor") && g_fs->parts() == 0);
    CHECK(webfs_plan(*g_fs, false, "/SD/games/big.cor", "/USB1", &plan, &why) == 409);       // exists: the page asks
    g_fs->files["/USB1/big.cor"] = pat(10, 9);
    CHECK(webfs_plan(*g_fs, false, "/SD/games/big.cor", "/USB1", &plan, &why) == 409);
    CHECK(webfs_run(*g_fs, false, plan, true, buf, sizeof(buf), prog, 0, &why) == 0 && g_fs->files["/USB1/big.cor"] == big);      // replaced after it was complete
    CHECK(webfs_plan(*g_fs, true, "/SD/games/big.cor", "/SD/new", &plan, &why) == 0);
    CHECK(webfs_run(*g_fs, true, plan, false, buf, sizeof(buf), prog, 0, &why) == 0 && !g_fs->files.count("/SD/games/big.cor") && g_fs->files["/SD/new/big.cor"] == big);   // rename on one volume
    CHECK(webfs_plan(*g_fs, true, "/SD/new/big.cor", "/SD/new", &plan, &why) == 400);       // onto itself
    CHECK(webfs_plan(*g_fs, true, "/SD/new/none", "/SD/new", &plan, &why) == 404);
    CHECK(webfs_plan(*g_fs, false, "/SD/new/big.cor", "/SD/nofolder", &plan, &why) == 400 || webfs_plan(*g_fs, false, "/SD/new/big.cor", "/SD/nofolder", &plan, &why) == 404);
    CHECK(webfs_plan(*g_fs, false, "/SD/new", "/USB1", &plan, &why) == 400);                // a folder is no file
    CHECK(webfs_plan(*g_fs, false, "/SD/new/big.cor", "/Flash/trx", &plan, &why) == 0);     // allowed (the layer decides about /Flash room)
    g_fs->files["/Flash/menu.cfg"] = pat(4, 1);
    CHECK(webfs_plan(*g_fs, false, "/SD/new/big.cor", "/Flash", &plan, &why) == 0);
    g_fs->files["/SD/new/menu.cfg"] = pat(4, 2);
    CHECK(webfs_plan(*g_fs, false, "/SD/new/menu.cfg", "/Flash", &plan, &why) == 403 && g_fs->files["/Flash/menu.cfg"] == pat(4, 1));      // not overwritten
    // copy across volumes: a cut by cancel leaves no target and no part; the source stays
    g_fs->files["/SD/new/big2.cor"] = big;
    CHECK(webfs_plan(*g_fs, true, "/SD/new/big2.cor", "/USB1", &plan, &why) == 0);
    cancel_after = 100000;
    CHECK(webfs_run(*g_fs, true, plan, false, buf, sizeof(buf), prog, 0, &why) == 423 && g_fs->files.count("/SD/new/big2.cor") && !g_fs->files.count("/USB1/big2.cor") && g_fs->parts() == 0);
    cancel_after = -1;
    CHECK(webfs_run(*g_fs, true, plan, false, buf, sizeof(buf), prog, 0, &why) == 0 && !g_fs->files.count("/SD/new/big2.cor") && g_fs->files["/USB1/big2.cor"] == big);
    // no room: refused before a byte
    g_fs->cap = g_fs->used() + 1000;
    CHECK(webfs_plan(*g_fs, false, "/USB1/big2.cor", "/SD/new", &plan, &why) == 507 && g_fs->parts() == 0);
    // a write that fails in the middle: no target, no part
    g_fs->cap = 1u << 24;
    g_fs->fail_write_after = 150000;
    CHECK(webfs_plan(*g_fs, false, "/USB1/big2.cor", "/SD/games", &plan, &why) == 0);
    int st = webfs_run(*g_fs, false, plan, false, buf, sizeof(buf), prog, 0, &why);
    CHECK(st != 0 && !g_fs->files.count("/SD/games/big2.cor") && g_fs->parts() == 0 && g_fs->files.count("/USB1/big2.cor"));
    printf("webfsops: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
