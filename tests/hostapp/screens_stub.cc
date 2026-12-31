// T324 D7: the host's native builds that draw (the render bench, the host simulator) link the base's menu for an application's screens. Here is what that menu names
// and these builds do not have: ops_glue.cc's two calls (its file brings the engines with it) and the board's video ports.
#include <stdio.h>
#include <stdint.h>
#include "ctx.h"
#include "ops_glue.h"
#include "diag.h"

int ops_call_direct(CoreCtx *c, const char *name, const OpIn *in, int nin, OpResult *r) { return ops_call(c, name, in, nin, r); }
int ops_run_bound(CoreCtx *c, const char *op, const OpBind *bind, int nbind, const char *file, OpResult *r, int32_t ask, const char *ask_text)
{
    OpIn in[OP_ARGS_MAX];
    const int n = nbind < OP_ARGS_MAX ? nbind : OP_ARGS_MAX;
    for (int i = 0; i < n; i++) {
        switch (bind[i].kind) {
        case BIND_FILE: in[i] = in_str(bind[i].arg, file); break;
        case BIND_INT: in[i] = in_int(bind[i].arg, bind[i].i); break;
        case BIND_ASK: in[i] = in_int(bind[i].arg, ask); break;
        case BIND_TEXT: in[i] = in_str(bind[i].arg, ask_text ? ask_text : ""); break;
        default: in[i] = in_str(bind[i].arg, bind[i].s); break;
        }
    }
    return ops_call(c, op, in, n, r);
}
bool video_gateware_av(void) { return false; }
int video_gateware_row(void) { return 0; }
void video_set_av_menu(bool) { }
void video_set_av_layer(bool) { }
bool video_edid_sig(uint32_t *) { return false; }
void diag_help_areas(const char *, const char *) { }
const char *diag_text(int, int *n) { *n = 0; return ""; }
void ops_ask_list(CoreCtx *, const char *, int, const char *, const char *) { }
int ops_set(CoreCtx *c, const char *op, int value)
{
    OpResult r;
    OpIn in = in_int("value", value);
    return ops_call(c, op, &in, 1, &r);
}
bool video_gateware_present(void) { return false; }
bool video_apply_gateware(int, int) { return false; }
bool video_gateware_vic_scale(void) { return false; }
bool video_set_scale_gateware(int) { return false; }
bool video_gateware_vic_smooth(void) { return false; }
bool video_set_smooth_gateware(int) { return false; }
bool video_gateware_follow(void) { return false; }
bool video_set_follow_gateware(int) { return false; }
bool video_set_av_gateware(int) { return false; }
bool video_gateware_av_colour(void) { return false; }
bool video_set_av_colour_gateware(int) { return false; }
const char *ops_state(CoreCtx *c, const char *name) { return ops_of(c)->state(c, name, 0); }
#include "libtab.h"
const LibBlock *const g_libblk[1] = { 0 };               // the generated table of the board's blocks: none here
const unsigned g_libblk_n = 0;
#ifdef SCREENS_STUB_NO_RIG                               // test_hostapps.cc, test_hostzip.cc: no rig that answers the board's mode calls
#include "videomode.h"
void video_apply(int, int) { }
bool video_read_edid(uint8_t *, int, int *) { return false; }
#endif
