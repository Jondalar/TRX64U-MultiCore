// T389 W3: the operations config.* for the benches that have the config overlay without the register (hostops.cc): the same function runs, with the register's code for its answer.
#include "hostkeys.h"
#include "host_core.h"
#include "host_core_cfgov.h"
#include "host_core_webcfg.h"
#include <stdio.h>
#include <string.h>

static int run(const char *op, const char *path, int entry, char *msg, int n, const char *b, const char *c)
{
    const char *why = "";
    int r;
    if (!strcmp(op, "config.take")) {
        r = hc_cfgov_take_paths_run(b, path, &why) ? OPE_OK : OPE_FAILED;
    } else {
        const int what = !strcmp(op, "config.default") ? HWC_AUTO : !strcmp(op, "config.rename") ? HWC_RENAME : HWC_DELETE;
        const int st = hc_config_change(what, path, entry, b ? b : "", c ? c : "", &why);
        r = !st ? OPE_OK : st == 400 ? OPE_ARG : st == 404 ? OPE_NOT_FOUND : st >= 500 ? OPE_IO : OPE_FAILED;
    }
    if (msg) {
        snprintf(msg, (size_t)n, "%s", why);
    }
    return r;
}
int hostops_board(const char *op, char *msg, int n, const char *a, const char *b, const char *c, const char *) { return run(op, a, hc_in_menu(a), msg, n, b, c); }
int hostops_board_entry(const char *op, int i, char *msg, int n, const char *b, const char *c, const char *) { return run(op, hc_cfg().e[i].path, i, msg, n, b, c); }
