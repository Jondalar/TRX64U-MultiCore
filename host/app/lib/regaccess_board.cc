// T239.4.2 D9: reg_open / reg_close on the board. registry.u2a comes from the flash drive (REGAPP_FILE) through regload.cc, placed in the FreeRTOS heap by the
// board's LibHost (hostzip_board.cc); what only the host has goes to the app as RegHost (regapp.h), the export "reghost" of the library install.
#include "regaccess.h"
#include "regload.h"
#include "hostzip_board.h"
#include "appindex.h"
#include "fm_fs.h"
#include "trng.h"
#include <stdio.h>

namespace {

int h_vsnprintf(char *buf, size_t n, const char *fmt, va_list ap)
{
    return vsnprintf(buf, n, fmt, ap);
}

const RegHost g_host = { sizeof(RegHost), https_port, trng_ok, trng_read, h_vsnprintf, regload_attach };

RegLoad *g_rig;                  // made on the first open and kept, as the File Browser keeps its zip loader

}  // namespace

const void *reghost_table(void)
{
    return &g_host;
}

RegClient *reg_open(char *why, int whylen)
{
    if (!g_rig) {
        LibLoader::Use keep(0);  // the loader made here does not take the zip loader's place
        g_rig = new RegLoad(hostzip_libhost());
    }
    if (g_rig->live()) {
        return g_rig->open(0, rc_board_env(), why, whylen);
    }
    CoreFs *fs = fm_fs();
    CoreFile *f = fs ? fs->open(REGAPP_FILE, false) : 0;
    if (!f) {
        return g_rig->open(0, rc_board_env(), why, whylen);
    }
    CoreFileSource src(f);
    RegClient *rc = g_rig->open(&src, rc_board_env(), why, whylen);
    fs->close(f);
    return rc;
}

void reg_close(void)
{
    if (g_rig) {
        g_rig->close();
    }
}
