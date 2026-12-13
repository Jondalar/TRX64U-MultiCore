// T304: the settings seesaw on the board (cfgseesaw.h): the flash the host runs on and the FileManager's files.
#include "cfgseesaw.h"
#include "coreboot.h"
#include "directboot.h"
#include "guardnote.h"
#include "hostfs.h"
#include "startfile.h"
#include "flash.h"
#include "FreeRTOS.h"
#include "task.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>

// The record's firmware file may lie on a medium that is not mounted yet at power-on (a USB stick takes seconds; directboot_look waits only for the medium of the
// core it starts). It is waited for the way directboot_look waits for that one: until it is there, or its medium has been listed for DB_GRACE_MS without it, or
// DB_MEDIUM_WAIT_MS ran out - counted from the power-on, so a start from the menu later does not wait for a medium that was taken out.
static uint32_t up_ms(void) { return xTaskGetTickCount() * portTICK_PERIOD_MS; }
static uint32_t env_now(void *) { return up_ms(); }
static void env_sleep(void *, uint32_t ms) { vTaskDelay(pdMS_TO_TICKS(ms)); }
static DbDefault env_look(void *ctx)
{
    FoStat st;
    return hostfs_fo()->stat((const char *)ctx, &st) ? DD_OK : DD_MISSING;
}
static bool env_root(void *ctx)
{
    const char *p = (const char *)ctx;
    if (*p == '/') {
        p++;
    }
    size_t l = 0;
    while (p[l] && p[l] != '/') {
        l++;
    }
    HostDirEntry r[16];
    const int n = hostfs_list("/", r, 16, false);
    for (int i = 0; i < n; i++) {
        if (strlen(r[i].name) == l && !strncasecmp(r[i].name, p, l)) {
            return true;
        }
    }
    return false;
}
static bool env_key(void *) { return false; }                    // nothing stops the start any more
static void env_waiting(void *, bool) { }                        // the start panel says CS_SAY already

bool cs_board_switch(const char *cor_path, bool gideon, bool defaults, int (*say)(int step, int pct, const char *msg, void *ctx), void *ctx, const char **why)
{
    static CsBuf buf;
    static char reason[160];
    static char rec[CS_PATH_MAX];
    *why = "";
    FoFs *fs = hostfs_fo();
    cs_rec_load(fs, rec, (int)sizeof(rec));
    if (!rec[0] && !gideon) {
        return true;                                             // S5: no stock firmware before or now: one read of the small record, nothing else
    }
    if (say) {
        say(STEP_JUMP, 0, CS_SAY, ctx);                          // UX review: the panel says what the start waits for (its answer is no stop: nothing stops it here)
    }
    Flash *fl = get_flash();
    if (!fl) {
        if (!gideon) {
            return true;                                         // nothing of the store is needed for this start
        }
        *why = "no flash: the firmware's settings cannot be put in place";
        return false;
    }
    guard_wait_idle();                                           // the flash has one big writer at a time (the recovery copy after an update)
    uint32_t waited = 0;
    if (rec[0] && strncasecmp(rec, "/Flash", 6)) {               // a removable medium (directboot_look's rule)
        const uint32_t up = up_ms();
        DbEnv env = { env_now, env_sleep, env_look, env_root, env_key, env_waiting, rec };
        directboot_look(env, true, up < DB_MEDIUM_WAIT_MS ? DB_MEDIUM_WAIT_MS - up : 0, DB_GRACE_MS);
        waited = up_ms() - up;
    }
    const uint32_t t0 = core_cycles();
    CsReport r;
    const bool ok = cs_switch(fl, fs, cor_path, gideon, defaults, &buf, &r);
    const uint32_t ms = (core_cycles() - t0) / CORE_CYC_PER_MS;
    if (r.gone) {
        printf("[host] settings seesaw: %s is not there (deleted, moved or its medium missing; waited %u ms): its last session was not saved\n", r.last, (unsigned)waited);
        startrec_event("settings seesaw: %s is not there (deleted, moved or its medium missing; waited %u ms): its last session was not saved", r.last, (unsigned)waited);
    }
    if (!r.untouched || r.saved || r.save_failed || !ok) {
        char line[200];
        snprintf(line, sizeof(line), "settings seesaw: last %s%s; %s %s: %s, %u erases, %u pages, %u ms%s", r.last[0] ? r.last : "(none)",
                 r.save_failed ? " NOT saved" : r.save_same ? " saved (file unchanged)" : r.saved ? " saved" : "", gideon ? "stock firmware" : "core", cor_path,
                 !ok ? "refused" : r.erased ? "defaults (store erased)" : r.restored ? "its settings restored" : "store as it is", (unsigned)r.erases, (unsigned)r.programs,
                 (unsigned)ms, r.rec_failed ? "; the record could not be written" : "");
        printf("[host] %s (medium wait %u ms)\n", line, (unsigned)waited);
        startrec_event("%s", line);                              // the start log carries the time for the board step (a large core's start writes it before the power cycle)
    }
    if (!ok) {
        snprintf(reason, sizeof(reason), "the firmware's settings could not be put in place (%s); nothing was started", r.why);
        *why = reason;
    }
    return ok;
}
