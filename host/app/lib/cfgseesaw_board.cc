// T304: the settings seesaw on the board (cfgseesaw.h): the flash the host runs on and the FileManager's files.
#include "cfgseesaw.h"
#include "coreboot.h"
#include "guardnote.h"
#include "hostfs.h"
#include "flash.h"
#include <stdio.h>

bool cs_board_switch(const char *cor_path, bool gideon, bool defaults, const char **why)
{
    static CsBuf buf;
    static char reason[160];
    *why = "";
    Flash *fl = get_flash();
    if (!fl) {
        if (!gideon) {
            return true;                                         // nothing of the store is needed for this start
        }
        *why = "no flash: the firmware's settings cannot be put in place";
        return false;
    }
    guard_wait_idle();                                           // the flash has one big writer at a time (the recovery copy after an update)
    const uint32_t t0 = core_cycles();
    CsReport r;
    const bool ok = cs_switch(fl, hostfs_fo(), cor_path, gideon, defaults, &buf, &r);
    const uint32_t ms = (core_cycles() - t0) / CORE_CYC_PER_MS;
    if (!r.untouched || r.saved || r.save_failed || !ok) {
        printf("[host] settings seesaw: last %s%s; %s %s: %s, %u erases, %u pages, %u ms%s\n", r.last[0] ? r.last : "(none)",
               r.save_failed ? " NOT saved" : r.save_same ? " saved (file unchanged)" : r.saved ? " saved" : "", gideon ? "stock firmware" : "core", cor_path,
               !ok ? "refused" : r.erased ? "defaults (store erased)" : r.restored ? "its settings restored" : "store as it is", (unsigned)r.erases, (unsigned)r.programs,
               (unsigned)ms, r.rec_failed ? "; the record could not be written" : "");
    }
    if (!ok) {
        snprintf(reason, sizeof(reason), "the firmware's settings could not be put in place (%s); nothing was started", r.why);
        *why = reason;
    }
    return ok;
}
