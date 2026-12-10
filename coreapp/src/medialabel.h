// The name a media slot shows. A name with {Setting key} in it takes that setting's current value text ("Drive {Drive Bus ID}" shows "Drive 8"); a name
// without braces, a brace without its closing one, a key no setting has and a text setting stay as written (T292 D1). The slot's internal name
// (MountSlots::names, the state and REST keys) is never this one.
#ifndef COREAPP_MEDIALABEL_H
#define COREAPP_MEDIALABEL_H
#include <stdio.h>
#include <string.h>
#include "ctx.h"
#include "settings.h"

static inline void media_label(const CoreCtx *c, const MediaSlot &m, char *out, size_t n)
{
    size_t o = 0;
    for (const char *p = m.name ? m.name : ""; *p && o + 1 < n;) {
        const char *close = *p == '{' ? strchr(p, '}') : 0;
        int i = -1;
        if (close && c && c->settings && close - p - 1 < 63) {
            char key[64];
            memcpy(key, p + 1, (size_t)(close - p - 1));
            key[close - p - 1] = 0;
            i = c->settings->find(key);
        }
        if (i < 0 || c->settings->item(i).kind) {
            out[o++] = *p++;
            continue;
        }
        o += (size_t)snprintf(out + o, n - o, "%s", c->settings->label(i));
        if (o >= n) {
            o = n - 1;
        }
        p = close + 1;
    }
    out[o] = 0;
}

#endif
