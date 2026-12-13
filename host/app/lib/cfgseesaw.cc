#include "cfgseesaw.h"
#include "corefolder.h"
#include <stdio.h>
#include <string.h>
#include <strings.h>

bool cs_dir(const char *cor_path, char *out, int cap)
{
    char d[CS_PATH_MAX + 32];
    if (!corefolder_dir(cor_path, d, (int)sizeof(d))) {
        return false;
    }
    return snprintf(out, (size_t)cap, "%s/" CS_SUB, d) < cap;
}

static bool in_dir(const char *cor_path, const char *name, char *out, int cap)
{
    char d[CS_PATH_MAX + 48];
    return cs_dir(cor_path, d, (int)sizeof(d)) && snprintf(out, (size_t)cap, "%s/%s", d, name) < cap;
}

bool cs_file_path(const char *cor_path, char *out, int cap) { return in_dir(cor_path, CS_FILE, out, cap); }

// Exactly CS_BYTES of `path` into buf; false for anything else (missing, shorter, longer, unreadable).
static bool load_exact(FoFs *fs, const char *path, uint8_t *buf)
{
    FoStat st;
    if (!fs->stat(path, &st) || st.dir || st.size != CS_BYTES) {
        return false;
    }
    void *h = fs->open_read(path);
    if (!h) {
        return false;
    }
    uint32_t got = 0;
    int n = 1;
    while (got < CS_BYTES && (n = fs->read(h, buf + got, CS_BYTES - got)) > 0) {
        got += (uint32_t)n;
    }
    fs->close(h);
    return got == CS_BYTES && n >= 0;
}

bool cs_load(FoFs *fs, const char *cor_path, uint8_t *buf)
{
    char f[CS_PATH_MAX + 64], t[CS_PATH_MAX + 64];
    if (!cs_file_path(cor_path, f, (int)sizeof(f)) || !in_dir(cor_path, CS_TMP, t, (int)sizeof(t))) {
        return false;
    }
    FoStat st;
    if (!fs->stat(f, &st) && load_exact(fs, t, buf)) {
        fs->rename(t, f);                                    // S6: the cut came after the old file was removed: the whole new one takes the name now
        return true;                                         // (a rename that fails is done by the next save; the bytes are the file's either way)
    }
    return load_exact(fs, f, buf);
}

bool cs_save(FoFs *fs, const char *cor_path, const uint8_t *buf)
{
    char d[CS_PATH_MAX + 32], f[CS_PATH_MAX + 64], t[CS_PATH_MAX + 64];
    char cd[CS_PATH_MAX + 32];
    if (!cs_dir(cor_path, d, (int)sizeof(d)) || !cs_file_path(cor_path, f, (int)sizeof(f)) || !in_dir(cor_path, CS_TMP, t, (int)sizeof(t))
        || !corefolder_dir(cor_path, cd, (int)sizeof(cd))) {
        return false;
    }
    fs->make_dir(cd);                                        // the core folder may not exist yet (a stock .cor gets one at its first start, T148): what exists stays
    if (!fs->make_dir(d)) {
        return false;
    }
    fs->remove(t);                                           // a half CS_TMP of an earlier cut
    void *h = fs->open_write(t);
    if (!h) {
        return false;
    }
    bool ok = true;
    for (uint32_t off = 0; ok && off < CS_BYTES; off += 4096) {
        ok = fs->write(h, buf + off, CS_BYTES - off < 4096 ? CS_BYTES - off : 4096);
    }
    ok = fs->close(h) && ok;
    // read back before it gets the name: a medium that did not keep what it was given must not replace a good file
    static uint8_t back[4096];
    void *r = ok ? fs->open_read(t) : 0;
    ok = r != 0;
    for (uint32_t off = 0; ok && off < CS_BYTES; off += sizeof(back)) {
        const uint32_t want = CS_BYTES - off < sizeof(back) ? CS_BYTES - off : (uint32_t)sizeof(back);
        uint32_t got = 0;
        int n = 1;
        while (got < want && (n = fs->read(r, back + got, want - got)) > 0) {
            got += (uint32_t)n;
        }
        ok = got == want && !memcmp(back, buf + off, want);
    }
    if (r) {
        fs->close(r);
    }
    if (!ok) {
        fs->remove(t);
        return false;
    }
    FoStat st;
    if (fs->stat(f, &st) && !fs->remove(f)) {                // f_rename does not replace a file: the old one goes first, the new one is whole beside it
        fs->remove(t);
        return false;
    }
    return fs->rename(t, f);                                 // a cut before this: cs_load finds the whole CS_TMP and gives it the name
}

void cs_rec_load(FoFs *fs, char *path, int cap)
{
    path[0] = 0;
    char t[CS_PATH_MAX + 16];
    FoStat st;
    if (!fs->stat(CS_REC_PATH, &st) || st.dir || st.size < 10 || st.size >= sizeof(t)) {
        return;
    }
    void *h = fs->open_read(CS_REC_PATH);
    if (!h) {
        return;
    }
    int got = 0, n = 1;
    while (got < (int)st.size && (n = fs->read(h, t + got, (uint32_t)st.size - (uint32_t)got)) > 0) {
        got += n;
    }
    fs->close(h);
    if (got != (int)st.size) {
        return;
    }
    t[got] = 0;
    // "last=<path>\n" and nothing else: a record a cut left short (no line end) or one that names no .cor is no record (it saves nothing)
    const int l = got - 6;
    if (strncmp(t, "last=", 5) || t[got - 1] != '\n' || memchr(t + 5, '\n', (size_t)l) || l < 5 || strncasecmp(t + 5 + l - 4, ".cor", 4) || l >= cap) {
        return;
    }
    memcpy(path, t + 5, (size_t)l);
    path[l] = 0;
}

bool cs_rec_save(FoFs *fs, const char *path)
{
    FoStat st;
    if (fs->stat(CS_REC_PATH, &st) && !fs->remove(CS_REC_PATH)) {
        return false;
    }
    if (!path[0]) {
        return true;
    }
    char t[CS_PATH_MAX + 16];
    const int n = snprintf(t, sizeof(t), "last=%s\n", path);
    if (n <= 0 || n >= (int)sizeof(t)) {
        return false;
    }
    fs->make_dir(CS_REC_DIR);
    void *h = fs->open_write(CS_REC_PATH);
    if (!h) {
        return false;
    }
    bool ok = fs->write(h, t, (uint32_t)n);
    ok = fs->close(h) && ok;
    if (!ok) {
        fs->remove(CS_REC_PATH);                             // a half record is none
    }
    return ok;
}

bool cs_switch(Flash *fl, FoFs *fs, const char *cor_path, bool gideon, bool defaults, CsBuf *buf, CsReport *r)
{
    memset(r, 0, sizeof(*r));
    r->why = "";
    defaults = defaults && gideon;
    char rec[CS_PATH_MAX];
    cs_rec_load(fs, rec, (int)sizeof(rec));
    snprintf(r->last, sizeof(r->last), "%s", rec);
    if (!rec[0] && !gideon) {
        r->untouched = true;                                 // S5: neither the last core nor this one is a stock firmware: no config sector is read or written
        return true;
    }

    // D1: the store the last stock firmware left behind becomes its settings file (it may have changed them while it ran)
    bool have_store = false;
    if (rec[0]) {
        have_store = fw_read_config(fl, buf->store);
        if (have_store && cs_load(fs, rec, buf->file) && !memcmp(buf->file, buf->store, CS_BYTES)) {
            r->saved = r->save_same = true;                  // its file holds it already: nothing written
        } else if (have_store && cs_save(fs, rec, buf->store)) {
            r->saved = true;
        } else {
            r->save_failed = true;                           // its file stays as it was (its last session's changes are lost when a stock firmware starts now)
        }
    }

    if (!gideon) {
        // The store is the last firmware's and stays so: once it is saved the record goes (the next start saves nothing); unsaved, the record stays and the next start
        // tries again (nothing but a stock firmware writes the store)
        r->untouched = true;
        if (r->saved) {
            r->rec_failed = !cs_rec_save(fs, "");           // a record that stays saves the same store again at the next start: no harm, the start goes on
        }
        return true;
    }

    // What the store must hold for this core: erased (D3), its file, or what is there (D2: no file; or this core again: the store is its own already)
    const uint8_t *img = 0;
    bool write = false;
    if (defaults) {
        write = true;
    } else if (strcmp(rec, cor_path) && cs_load(fs, cor_path, buf->file)) {
        img = buf->file;
        write = true;
    }
    if (write) {
        if (!have_store) {
            have_store = fw_read_config(fl, buf->store);
        }
        if (have_store) {
            bool same = true;                                // the store holds it already (a stock firmware after a core that is none: often its own settings)
            for (uint32_t i = 0; same && i < CS_BYTES; i++) {
                same = buf->store[i] == (img ? img[i] : 0xFF);
            }
            write = !same;
        }
    }
    if (write) {
        // S6: a cut while the sectors are written leaves a mix of two cores' settings: no record may then name a core, or the next start would save the mix as its file
        if (rec[0] && !cs_rec_save(fs, "")) {
            r->why = "the record of the stock firmware that ran last could not be removed";
            return false;
        }
        rec[0] = 0;
        FwWriteResult wr;
        const bool ok = fw_write_config(fl, img, &wr);
        r->erases = wr.erases;
        r->programs = wr.programs;
        if (!ok) {
            r->why = wr.why && wr.why[0] ? wr.why : "the settings could not be written into the flash";
            return false;
        }
    }
    r->restored = img != 0;
    r->erased = defaults;
    r->untouched = !img && !defaults;
    if (strcmp(rec, cor_path)) {
        r->rec_failed = !cs_rec_save(fs, cor_path);        // no record: the next start saves nothing (this session's changes stay out of the file), no file is harmed
    }
    return true;
}
