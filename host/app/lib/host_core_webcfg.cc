#include "host_core_webcfg.h"
#include "host_core_webcset.h"
#include "host_core_setov.h"
#include "host_core.h"
#include "host_core_cfgov.h"
#include "hostfs.h"
#include "corefolder.h"
#include "cor.h"
#include "cfw.h"
#include "cfgfile.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

#define CFG_FILE_MAX (48 * 1024)

namespace {
// The text of a file, with a 0 behind it and `extra` bytes of room; null when it is not there or too large (*len -1: not there, -2: too large).
char *read_text(const char *path, int *len, int extra)
{
    FoFs *fo = hostfs_fo();
    FoStat st;
    *len = -1;
    if (!fo->stat(path, &st) || st.dir) {
        return 0;
    }
    if (st.size > CFG_FILE_MAX) {
        *len = -2;
        return 0;
    }
    char *b = (char *)malloc((size_t)st.size + (size_t)extra + 1);
    void *h = b ? fo->open_read(path) : 0;
    if (!h) {
        free(b);
        return 0;
    }
    int n = 0, r;
    while ((r = fo->read(h, b + n, (uint32_t)(st.size - (uint32_t)n))) > 0 && (uint32_t)n < st.size) {
        n += r;
    }
    fo->close(h);
    if (r < 0) {
        free(b);
        return 0;
    }
    b[n] = 0;
    *len = n;
    return b;
}

// The file whole beside the old one, then in its place (FatFs cannot rename over a file: old -> .bak, new -> name, drop .bak): a write that fails midway leaves the old file as it was.
bool write_swap(const char *path, const char *text, int len)
{
    FoFs *fo = hostfs_fo();
    char tmp[300], bak[300];
    const int pl = (int)strlen(path);
    if (pl < 5 || pl >= (int)sizeof(tmp) || strcasecmp(path + pl - 4, ".cfg")) {
        return false;
    }
    snprintf(tmp, sizeof(tmp), "%s", path);
    snprintf(bak, sizeof(bak), "%s", path);
    memcpy(tmp + pl - 4, ".tmp", 5);
    memcpy(bak + pl - 4, ".bak", 5);
    void *h = fo->open_write(tmp);
    if (!h) {
        return false;
    }
    bool ok = len == 0 || fo->write(h, text, (uint32_t)len);
    ok = fo->close(h) && ok;
    if (!ok) {
        fo->remove(tmp);
        return false;
    }
    FoStat st;
    const bool had = fo->stat(path, &st);
    if (had) {
        fo->remove(bak);
        if (!fo->rename(path, bak)) {
            fo->remove(tmp);
            return false;
        }
    }
    if (!fo->rename(tmp, path)) {
        if (had) {
            fo->rename(bak, path);
        }
        fo->remove(tmp);
        return false;
    }
    if (had) {
        fo->remove(bak);
    }
    return true;
}

uint8_t *read_record(const char *cor_path, uint32_t *n)
{
    FileSource src(cor_path);
    if (!src.ok()) {
        return 0;
    }
    CorInfo ci;
    const cor_result_t r = cor_probe(src, ci);
    if ((r != COR_ERR_LARGE && r != COR_ERR_PARTIAL) || ci.size[COR_PART_DESC] == 0 || ci.size[COR_PART_DESC] > DESCREC_MAX_SIZE) {
        return 0;
    }
    uint8_t *rec = (uint8_t *)malloc(ci.size[COR_PART_DESC]);
    if (rec && !src.read(ci.off[COR_PART_DESC], rec, ci.size[COR_PART_DESC])) {
        free(rec);
        rec = 0;
    }
    *n = ci.size[COR_PART_DESC];
    return rec;
}

bool is_firmware(const char *cor_path) { return cfw_is_name(cor_path); }

// the file of a config of this core; legacy: a media set (<name>.mnt), no settings in it
bool target_file(const char *cor_path, const char *config, const ConfigList &l, char *out, int cap, bool *legacy)
{
    *legacy = false;
    if (!config[0]) {
        return corefolder_cfg(cor_path, out, cap);
    }
    const int at = configlist_find(&l, config);
    char dir[200];
    if (at < 0 || !config_core_dir(cor_path, dir, sizeof(dir))) {
        return false;
    }
    *legacy = l.legacy[at];
    return config_file_path(dir, config, *legacy, out, cap);
}

// Every boot menu entry of this core whose default is `from` takes `to` ("" clears it): the file of the config was renamed or deleted (the overlay's own follow_default, without its state).
void follow(const char *dir, const char *from, const char *to)
{
    const BootCfg &c = hc_cfg();
    for (int i = 0; i < c.n; i++) {
        char d[200];
        if (c.e[i].defcfg[0] && !strcmp(c.e[i].defcfg, from) && config_core_dir(c.e[i].path, d, sizeof(d)) && !strcmp(d, dir)) {
            hc_entry_defcfg(i, to);
        }
    }
    const int li = bootcfg_last_index(&c);
    char d[200];
    if (li >= 0 && config_core_dir(c.e[li].path, d, sizeof(d)) && !strcmp(d, dir)) {
        hc_last_follow(from, to);
    }
}

}

static int so_write(const char *cor, int entry, const char *key, const char *value, const char *config, const char **why)
{
    return hc_web_cfg_op(HWC_SET, cor, entry, key, value, config, why);
}

static bool open_settings(const char *cor_path, const char *title, int entry, const char *config, const char **why)
{
    *why = "";
    static ConfigList l;
    char dir[200];
    if (is_firmware(cor_path)) {
        *why = "A firmware file has no settings here.";
        return false;
    }
    if (!hc_cfgov_names(cor_path, &l, dir, sizeof(dir))) {
        *why = "This core file has no folder of its own.";
        return false;
    }
    uint32_t rn = 0;
    uint8_t *rec = read_record(cor_path, &rn);
    if (!rec) {
        *why = "This core file carries no description of its settings.";
        return false;
    }
    DescRecord *d = new DescRecord;
    char w[120];
    if (!d || descrec_parse(rec, rn, d, w, sizeof(w)) != 0) {
        delete d;
        free(rec);
        *why = "The description of this core could not be read.";
        return false;
    }
    char file[300];
    bool legacy = false;
    if (!target_file(cor_path, config, l, file, sizeof(file), &legacy)) {
        delete d;
        free(rec);
        *why = "That config is not there.";
        return false;
    }
    const char *ro = "";
    int n = -1;
    char *text = 0;
    if (legacy) {
        ro = "This config is a set of media only: it holds no settings.";
    } else {
        text = read_text(file, &n, 0);
        if (n == -2) {
            ro = "The settings file is too large to be edited here.";
        } else if (!text && n != -1) {
            ro = "The settings file could not be read.";
        }
    }
    const int ns = d->has_core && d->ncsettings > 0 ? d->ncsettings : 0;
    if (!ns) {
        free(text);
        delete d;
        free(rec);
        *why = "This core describes no settings.";
        return false;
    }
    const bool ok = hc_setov_start(rec, d, text, n >= 0 ? n : 0, ro, cor_path, title, entry, config, so_write, why);
    free(text);
    return ok;
}

// Where the settings were opened from: the config list of the core (its state at that moment), so that closing them returns to it, on the board and in the page.
static struct {
    bool valid, browse;
    int entry, cur;
    char path[200], title[96];
} g_back;

void hc_web_cfg_back(void)
{
    if (!g_back.valid) {
        return;
    }
    g_back.valid = false;
    if (hc_cfgov_open(g_back.path, g_back.title, g_back.entry, g_back.browse)) {
        for (int i = 0; i < g_back.cur; i++) {
            hc_cfgov_move(1);
        }
    }
}

int hc_web_cfg_op(int op, const char *cor_path, int entry, const char *a, const char *b, const char *c, const char **why)
{
    *why = "";
    if (op == HWC_EDIT) {                                                  // the page opens the settings overlay of the core (the config overlay closes: one overlay at a time)
        g_back.valid = false;
        if (hc_cfgov_is_open()) {
            const HcCfgOv &o = hc_cfgov();
            g_back.valid = true;
            g_back.browse = o.browse;
            g_back.entry = o.entry;
            g_back.cur = o.cur;
            snprintf(g_back.path, sizeof(g_back.path), "%s", o.path);
            snprintf(g_back.title, sizeof(g_back.title), "%s", o.title);
            hc_cfgov_close();
        }
        if (!open_settings(cor_path, a, entry, c, why)) {
            hc_web_cfg_back();
            return 404;
        }
        return 0;
    }
    if (op == HWC_EDITTEXT) {
        return hc_setov_text_commit(a, why);
    }
    static ConfigList l;
    char dir[200];
    if (is_firmware(cor_path) || !hc_cfgov_names(cor_path, &l, dir, sizeof(dir))) {
        *why = "This core file has no configs.";
        return 404;
    }
    if (op == HWC_SET) {
        char file[300];
        bool legacy;
        if (!target_file(cor_path, c, l, file, sizeof(file), &legacy)) {
            *why = "That config is not there.";
            return 404;
        }
        if (legacy) {
            *why = "This config is a set of media only: it holds no settings.";
            return 403;
        }
        uint32_t rn = 0;
        uint8_t *rec = read_record(cor_path, &rn);
        DescRecord *d = rec ? new DescRecord : 0;
        char w[120];
        if (!d || descrec_parse(rec, rn, d, w, sizeof(w)) != 0) {
            delete d;
            free(rec);
            *why = "The description of this core could not be read.";
            return 404;
        }
        int n = 0;
        char *text = read_text(file, &n, 256);
        int st = 0;
        if (!text && n == -1 && !c[0]) {                                 // the core has no saved settings yet: the first one makes the file
            text = (char *)calloc(1, 257);
            n = 0;
        }
        if (!text) {
            *why = n == -2 ? "The settings file is too large to be edited here." : n == -1 ? "That config is not there." : "The settings file could not be read.";
            st = n == -1 ? 404 : 500;
        } else {
            struct Sz { static int room(int len) { return len + 256; } };
            st = webcset_set(*d, text, &n, Sz::room(n), a, b, why);
            if (!st) {
                char fdir[300];
                snprintf(fdir, sizeof(fdir), "%s", file);
                char *sl = strrchr(fdir, '/');
                if (sl) {
                    *sl = 0;
                    hostfs_fo()->make_dir(fdir);
                }
                if (!write_swap(file, text, n)) {
                    *why = "The file could not be written (the medium is read only, full or removed).";
                    st = 500;
                }
            }
        }
        free(text);
        delete d;
        free(rec);
        return st;
    }
    if (op == HWC_AUTO) {
        if (entry < 0) {
            *why = "Add the core to the boot menu first; then it can have an auto config.";
            return 409;
        }
        if (a[0] && configlist_find(&l, a) < 0) {
            *why = "That config is not there.";
            return 404;
        }
        const int r = hc_entry_defcfg(entry, a);
        if (r == HCR_REFUSED) {
            *why = "That name cannot be the auto config.";
            return 403;
        }
        if (r == HCR_SAVE_FAILED) {
            *why = "The boot menu could not be written.";
            return 500;
        }
        return 0;
    }
    if (op == HWC_CREATE) {
        const char *bad = config_name_patch(a) ? "A config name cannot be @<file>.txp (a patch)." : config_name_why(a);
        if (bad[0]) {
            *why = bad;
            return 400;
        }
        if (configlist_find(&l, a) >= 0) {
            *why = "A config of that name exists.";
            return 409;
        }
        if (l.n >= CONFIGS_MAX || l.more) {
            *why = "A core has at most 64 configs. Delete one first.";
            return 409;
        }
        char from[300], to[300];
        bool legacy;
        if (!target_file(cor_path, b, l, from, sizeof(from), &legacy)) {
            *why = b[0] ? "The config to copy is not there." : "This core has no folder of its own.";
            return 404;
        }
        int n = 0;
        char *text = read_text(from, &n, 0);
        if (!text) {
            *why = n == -1 ? (b[0] ? "The config to copy is not there." : "This core has no saved settings yet. Run it once and change a setting, or save a config on its Home page.") : "The settings file could not be read.";
            return n == -1 ? 404 : 500;
        }
        char cdir[260];
        int st = 0;
        if (!config_dir_path(dir, false, cdir, sizeof(cdir)) || !config_file_path(dir, a, false, to, sizeof(to))) {
            st = 400;
            *why = "That name does not fit.";
        } else {
            hostfs_fo()->make_dir(cdir);
            if (!write_swap(to, text, n)) {
                st = 500;
                *why = "The config could not be written (the medium is read only, full or removed).";
            }
        }
        free(text);
        hc_cfgov_forget();
        return st;
    }
    const int k = configlist_find(&l, a);
    if (k < 0) {
        *why = "That config is not there.";
        return 404;
    }
    char from[300];
    config_file_path(dir, l.name[k], l.legacy[k], from, sizeof(from));
    FoFs *fo = hostfs_fo();
    if (op == HWC_RENAME) {
        const char *bad = config_name_patch(b) ? "A config name cannot be @<file>.txp (a patch)." : config_name_why(b);
        if (bad[0]) {
            *why = bad;
            return 400;
        }
        if (!strcmp(a, b)) {
            return 0;
        }
        const int clash = configlist_find(&l, b);
        if (clash >= 0 && strcasecmp(a, b)) {
            *why = "A config of that name exists.";
            return 409;
        }
        char to[300];
        config_file_path(dir, b, l.legacy[k], to, sizeof(to));
        if (!fo->rename(from, to)) {
            *why = "The file could not be renamed.";
            return 500;
        }
        char old[CONFIG_NAME_MAX + 1], lf[300];
        snprintf(old, sizeof(old), "%s", l.name[k]);
        if (!l.legacy[k] && config_file_path(dir, old, true, lf, sizeof(lf))) {
            fo->remove(lf);
        }
        follow(dir, old, b);
    } else if (op == HWC_DELETE) {
        char old[CONFIG_NAME_MAX + 1], lf[300];
        snprintf(old, sizeof(old), "%s", l.name[k]);
        if (!fo->remove(from)) {
            *why = "The file could not be deleted.";
            return 500;
        }
        if (!l.legacy[k] && config_file_path(dir, old, true, lf, sizeof(lf))) {
            fo->remove(lf);
        }
        follow(dir, old, "");
    }
    hc_cfgov_forget();
    return 0;
}
