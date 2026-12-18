// T239.4.2 D9: reg_open / reg_close on the board. For now the client compiled into the host application; registry.u2a replaces this file.
#include "regaccess.h"

namespace {
RegClient *g_rc;
}

RegClient *reg_open(char *why, int whylen)
{
    (void)why; (void)whylen;
    if (!g_rc) {
        g_rc = new RegClient(rc_board_env());
    }
    return g_rc;
}

void reg_close(void)
{
}
