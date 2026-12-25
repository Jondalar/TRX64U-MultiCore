// T360 E: the page's named configs and the settings editor of a core, on the UI task (hostdomain.h HostWebModel). The configs are the files of host_core_cfgov.h
// (<core folder>/configs/<name>.cfg); the settings are the rows of the core's own description record (host_core_webcset.h). Generic: nothing names a core.
#ifndef HOST_HOSTCORE_WEBCFG_H
#define HOST_HOSTCORE_WEBCFG_H

enum { HWC_CREATE = 1, HWC_RENAME, HWC_DELETE, HWC_AUTO, HWC_SET };
enum { HWK_CONFIGS = 1, HWK_CSET = 2 };

// The reads: HWK_CONFIGS {the names, the auto config, the limit, whether the core has saved settings}; HWK_CSET {the settings of `arg` (a config name, "" the saved settings of the core)
// from row `from` on}. The JSON length, -1 when it does not fit; *status 200 or an error.
int hc_web_cfg_read(int kind, const char *cor_path, const char *arg, int from, char *out, int cap, int *status);

// The changes (the answer is a status: 0 done, else 400 a bad value, 403 refused, 404 gone, 409 clash or limit, 413 no room, 500 not written; *why says why):
// HWC_CREATE a = new name, b = the config to copy ("" the saved settings of the core); HWC_RENAME a = name, b = new name; HWC_DELETE a = name (the page asked first); HWC_AUTO a = name
// ("" none; the entry at `entry` of the boot menu); HWC_SET a = key, b = value, c = the config ("" the saved settings).
int hc_web_cfg_op(int op, const char *cor_path, int entry, const char *a, const char *b, const char *c, const char **why);

#endif
