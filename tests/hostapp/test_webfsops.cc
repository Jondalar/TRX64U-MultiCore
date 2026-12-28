// T360 B/2: the page's file operations (host/app/lib/webfsops.cc) over a RAM disk: new folder and rename, and the host's own files that no operation touches.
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

int main()
{
    const char *why = "";
    char np[260];
    setup();
    // mkdir
    CHECK(webfs_mkdir(*g_fs, "/SD/new", &why) == 0 && g_fs->dirs.count("/SD/new"));
    CHECK(webfs_mkdir(*g_fs, "/SD/new", &why) == 409);
    CHECK(webfs_mkdir(*g_fs, "/SD/nope/sub", &why) == 404);
    CHECK(webfs_mkdir(*g_fs, "/SD/a:b", &why) == 400 && webfs_mkdir(*g_fs, "/SD/../x", &why) == 400 && webfs_mkdir(*g_fs, "/SD", &why) == 400 && webfs_mkdir(*g_fs, "/SD/x.trxup", &why) == 400 && webfs_mkdir(*g_fs, "/Flash/trx/menu.new", &why) == 403);
    g_fs->files["/SD/file"] = pat(3, 1);
    CHECK(webfs_mkdir(*g_fs, "/SD/file", &why) == 409);
    // rename
    g_fs->files["/SD/games/a.d64"] = pat(100, 1);
    g_fs->files["/SD/games/b.d64"] = pat(50, 2);
    CHECK(webfs_rename(*g_fs, "/SD/games/a.d64", "c.d64", np, sizeof(np), &why) == 0 && !strcmp(np, "/SD/games/c.d64") && g_fs->files.count("/SD/games/c.d64") && !g_fs->files.count("/SD/games/a.d64"));
    CHECK(webfs_rename(*g_fs, "/SD/games/c.d64", "b.d64", np, sizeof(np), &why) == 409 && g_fs->files["/SD/games/b.d64"].size() == 50);
    CHECK(webfs_rename(*g_fs, "/SD/games/c.d64", "x/y", np, sizeof(np), &why) == 400 && webfs_rename(*g_fs, "/SD/games/c.d64", "..", np, sizeof(np), &why) == 400);
    CHECK(webfs_rename(*g_fs, "/SD/games/c.d64", "z.trxold", np, sizeof(np), &why) == 400);
    CHECK(webfs_rename(*g_fs, "/SD/games/gone.d64", "q.d64", np, sizeof(np), &why) == 404);
    CHECK(webfs_rename(*g_fs, "/SD/games/c.d64", "C.d64", np, sizeof(np), &why) == 0);      // only the case changes
    g_fs->files["/Flash/boot.cfg"] = pat(10, 3);
    g_fs->files["/Flash/trx/ui.token"] = pat(10, 3);
    CHECK(webfs_rename(*g_fs, "/Flash/boot.cfg", "x.cfg", np, sizeof(np), &why) == 403 && g_fs->files.count("/Flash/boot.cfg"));
    CHECK(webfs_rename(*g_fs, "/Flash/trx/ui.token", "x.cfg", np, sizeof(np), &why) == 403);
    g_fs->dirs.insert("/SD/trx"); g_fs->files["/SD/trx/ui.token"] = pat(10, 3); g_fs->files["/SD/trx/a.txt"] = pat(10, 3);      // T360 D17: another board's key on a card, outside this board's settings
    CHECK(webfs_rename(*g_fs, "/SD/trx/ui.token", "x.cfg", np, sizeof(np), &why) == 403 && webfs_rename(*g_fs, "/SD/trx/a.txt", "ui.token", np, sizeof(np), &why) == 403);
    // review 6: neither as the source nor as the target, nor the folder they lie in; a left-over of an upload may go
    g_fs->files["/Flash/trx/menu.cfg"] = pat(10, 3); g_fs->files["/Flash/trx/hostrecovery.app"] = pat(10, 3); g_fs->files["/Flash/trx/mine.txt"] = pat(10, 3);
    CHECK(webfs_rename(*g_fs, "/Flash/trx/menu.cfg", "x.cfg", np, sizeof(np), &why) == 403 && webfs_rename(*g_fs, "/Flash/trx/hostrecovery.app", "x.app", np, sizeof(np), &why) == 403);
    CHECK(webfs_rename(*g_fs, "/Flash/trx/mine.txt", "menu.new", np, sizeof(np), &why) == 403 && webfs_rename(*g_fs, "/Flash/trx", "old", np, sizeof(np), &why) == 403);
    CHECK(webfs_rename(*g_fs, "/Flash/trx/mine.txt", "yours.txt", np, sizeof(np), &why) == 0);
    g_fs->files["/SD/games/u.d64.trxup"] = pat(10, 3);
    CHECK(webfs_rename(*g_fs, "/SD/games/u.d64.trxup", "u.d64", np, sizeof(np), &why) == 0 && g_fs->files.count("/SD/games/u.d64"));
    printf("webfsops: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
