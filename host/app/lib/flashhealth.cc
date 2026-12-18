// T327: the flash drive's health. See flashhealth.h.
#include "flashhealth.h"
#include "fileops.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>

static uint32_t crc_update(uint32_t crc, const void *p, uint32_t n)
{
    const uint8_t *b = (const uint8_t *)p;
    crc = ~crc;
    while (n--) {
        crc ^= *b++;
        for (int k = 0; k < 8; k++) {
            crc = (crc & 1) ? (crc >> 1) ^ 0xEDB88320u : crc >> 1;
        }
    }
    return ~crc;
}

// ---- the check ---------------------------------------------------------------------------------------------------------------------------------------
static const char *const slot_path[FH_SLOTS] = { FH_PATH_BIT, FH_PATH_APP, FH_PATH_REC };

static int find_ent(const FatEnt *e, int n, const char *path)
{
    for (int i = 0; i < n; i++) {
        if (!strcasecmp(e[i].path, path)) {
            return i;
        }
    }
    return -1;
}

bool fh_check(const FhIo &io, const FhConfig &cfg, const FhCoreApp *cores, int ncores, FhHealth *h)
{
    memset(h, 0, sizeof(*h));
    h->why = "";
    h->ent = (FatEnt *)calloc(FH_ENT_MAX, sizeof(FatEnt));
    if (!h->ent) {
        h->why = "no memory";
        return false;
    }
    fat_result_t r = fat_scan(io.rd, io.rctx, h->ent, FH_ENT_MAX, &h->scan);
    if (r != FAT_OK) {
        h->why = fat_result_str(r);
        free(h->ent);
        h->ent = 0;
        return false;
    }
    const FatScan &s = h->scan;
    h->ok = true;
    h->csize = s.g.csize;
    h->total = s.g.nclust;
    h->used = s.used;
    h->free_sum = s.free_sum;
    h->largest_free = s.largest_free;
    h->lost = s.lost;
    h->lost_freeable = s.lost_freeable;
    h->lost_chains = s.lost_chains;
    h->bad = s.bad;
    h->crosslinked = s.crosslinked;
    h->chain_errors = s.chain_errors;
    const uint32_t want[FH_SLOTS] = { cfg.bit_clusters, cfg.app_clusters, cfg.rec_clusters };
    int slot_idx[FH_SLOTS];
    bool all_ascii = true;
    for (int i = 0; i < s.n; i++) {
        h->ent[i].dir ? h->dirs++ : h->files++;
        all_ascii = all_ascii && h->ent[i].ascii;
    }
    h->slots_ok = true;
    for (int k = 0; k < FH_SLOTS; k++) {
        FhSlotState &t = h->slot[k];
        t.path = slot_path[k];
        t.want = want[k];
        int i = slot_idx[k] = find_ent(h->ent, s.n, slot_path[k]);
        if (i >= 0 && !h->ent[i].dir) {
            const FatEnt &e = h->ent[i];
            t.exists = true;
            t.one_run = e.one_run;
            t.first = e.first;
            t.clusters = e.clusters;
            t.size = e.size;
            t.small = e.clusters < t.want;
            h->slot_clusters += e.clusters;
        } else {
            slot_idx[k] = -1;
        }
        bool need_run = !t.exists || (k != FH_SLOT_REC && !t.one_run);
        if (need_run) {
            h->slots_ok = false;
            uint32_t n = t.exists ? t.clusters : t.want;
            if (n > h->need_run) {
                h->need_run = n;
            }
        }
    }
    h->needs_room = h->need_run > h->largest_free;
    for (int i = 0; i < s.n; i++) {
        bool is_slot = false;
        for (int k = 0; k < FH_SLOTS; k++) {
            is_slot = is_slot || slot_idx[k] == i;
        }
        if (!is_slot) {
            h->other_clusters += h->ent[i].clusters;
            if (!h->ent[i].dir && !h->ent[i].one_run) {
                h->fragmented = true;
            }
        }
    }
    if (h->largest_free < h->free_sum) {
        h->fragmented = true;
    }
    h->compactable = true;
    h->not_compactable = "";
    if (s.overflow) {
        h->compactable = false;
        h->not_compactable = "the drive holds more files than the check can list";
    } else if (!all_ascii) {
        h->compactable = false;
        h->not_compactable = "a file name has a character the rewrite cannot keep";
    } else if (s.crosslinked || s.chain_errors) {
        h->compactable = false;
        h->not_compactable = "the file system has errors (cross-linked or broken chains)";
    }
    for (int i = 0; i < ncores; i++) {
        if (cores[i].clusters > h->over_max) {
            h->over_max = cores[i].clusters;
        }
        if (cores[i].clusters > cfg.app_clusters && h->over_n < FH_OVER_MAX) {
            h->over[h->over_n++] = cores[i];
        }
    }
    uint8_t *map = (uint8_t *)calloc(s.g.nclust, 1);
    if (map) {
        for (uint32_t k = 0; k < s.g.nclust; k++) {
            uint8_t o = s.owner[k];
            uint8_t c = FH_C_FILE;
            if (o == 0) c = FH_C_FREE;
            else if (o == 1) c = FH_C_LOST;
            else if (o == 2) c = FH_C_BAD;
            else if (o >= 4 && o < 250) {
                int i = o - 4;
                c = h->ent[i].dir ? FH_C_DIR : FH_C_FILE;
                for (int q = 0; q < FH_SLOTS; q++) {
                    if (slot_idx[q] == i) c = (uint8_t)(FH_C_BIT + q);
                }
            }
            map[k] = c;
        }
        h->map = map;
    }
    return true;
}

void fh_release(FhHealth *h)
{
    fat_scan_free(&h->scan);
    free(h->ent);
    free((void *)h->map);
    h->ent = 0;
    h->map = 0;
}

void fh_summary(const FhHealth &h, char *out, int max)
{
    if (!h.ok) {
        snprintf(out, (size_t)max, "flash drive: cannot be read (%s)", h.why);
        return;
    }
    snprintf(out, (size_t)max, "flash drive: %u clusters of %u bytes, largest free run %u, free sum %u, lost %u, slots %s (bit %s%u, app %s%u, recovery %s%u)",
             (unsigned)h.total, (unsigned)h.csize, (unsigned)h.largest_free, (unsigned)h.free_sum, (unsigned)h.lost, h.slots_ok ? "ok" : "NOT ok",
             h.slot[0].exists ? (h.slot[0].one_run ? "" : "split ") : "missing ", (unsigned)h.slot[0].clusters,
             h.slot[1].exists ? (h.slot[1].one_run ? "" : "split ") : "missing ", (unsigned)h.slot[1].clusters,
             h.slot[2].exists ? (h.slot[2].one_run ? "" : "split ") : "missing ", (unsigned)h.slot[2].clusters);
}

void fh_problem(const FhHealth &h, char *out, int max)
{
    out[0] = 0;
    int n = 0;
    if (!h.ok) {
        snprintf(out, (size_t)max, "The flash drive cannot be read: %s.", h.why);
        return;
    }
    if (!h.slots_ok) {
        n += snprintf(out + n, (size_t)(max - n), "A slot is missing or split; it needs a free run of %u clusters, the largest is %u (%u free in all). ", (unsigned)h.need_run,
                      (unsigned)h.largest_free, (unsigned)h.free_sum);
    } else if (h.largest_free < h.free_sum) {
        n += snprintf(out + n, (size_t)(max - n), "The free space is split: the largest run is %u of %u free clusters. ", (unsigned)h.largest_free, (unsigned)h.free_sum);
    }
    if (h.lost && n < max) {
        n += snprintf(out + n, (size_t)(max - n), "%u clusters are held by no file. ", (unsigned)h.lost);
    }
    if (h.over_n && n < max) {
        n += snprintf(out + n, (size_t)(max - n), "%s needs %u clusters, the application slot is smaller: raise the value. ", h.over[0].name, (unsigned)h.over[0].clusters);
    }
}

// ---- the sinks -----------------------------------------------------------------------------------------------------------------------------------------
bool FhRamSink::begin_write() { len = 0; pos = 0; return true; }
bool FhRamSink::append(const void *buf, uint32_t n)
{
    if (len + n > cap) {
        return false;
    }
    memcpy(base + len, buf, n);
    len += n;
    return true;
}
bool FhRamSink::end_write() { return true; }
bool FhRamSink::begin_read() { pos = 0; return len > 0; }
int FhRamSink::read(void *buf, uint32_t n)
{
    uint64_t left = len - pos;
    uint32_t c = left < n ? (uint32_t)left : n;
    memcpy(buf, base + pos, c);
    pos += c;
    return (int)c;
}

namespace {
struct FileSink : FhSink {
    FoFs *fs;
    char path[96], name[24];
    void *h;
    FileSink(FoFs *f, const char *p, const char *m) : fs(f), h(0)
    {
        snprintf(path, sizeof(path), "%s", p);
        snprintf(name, sizeof(name), "%s", m);
    }
    const char *where() { return name; }
    uint64_t capacity()
    {
        uint64_t b = 0;
        return fs->free_bytes(path, &b) ? b : 0;
    }
    bool begin_write() { h = fs->open_write(path); return h != 0; }
    bool append(const void *buf, uint32_t n) { return h && fs->write(h, buf, n); }
    bool end_write() { bool ok = h && fs->close(h); h = 0; return ok; }
    bool begin_read() { h = fs->open_read(path); return h != 0; }
    int read(void *buf, uint32_t n) { return h ? fs->read(h, buf, n) : -1; }
    void end_read() { if (h) fs->close(h); h = 0; }
    void discard() { FoStat st; if (fs->stat(path, &st)) fs->remove(path); }
};
}

FhSink *fh_file_sink(FoFs *fs, const char *path, const char *medium_name) { return new FileSink(fs, path, medium_name); }

// ---- the container ---------------------------------------------------------------------------------------------------------------------------------
// record: { magic, type, plen, size, hcrc } (20 bytes, hcrc over the first 16), the path padded to 4, then for a file `size` bytes and the CRC-32 of them; type 3 ends the container
// (size = the records before it).
#define REC_MAGIC 0x31424846u        // "FHB1"
enum { RT_DIR = 1, RT_FILE = 2, RT_END = 3 };
struct RecHdr {
    uint32_t magic, type, plen, size, hcrc;
};

static bool put_hdr(FhSink &k, uint32_t type, const char *path, uint32_t size)
{
    RecHdr h;
    uint32_t plen = path ? (uint32_t)strlen(path) : 0;
    h.magic = REC_MAGIC;
    h.type = type;
    h.plen = plen;
    h.size = size;
    h.hcrc = crc_update(0, &h, 16);
    if (!k.append(&h, sizeof(h))) {
        return false;
    }
    if (plen) {
        uint8_t pad[4] = { 0, 0, 0, 0 };
        return k.append(path, plen) && k.append(pad, (4 - plen % 4) % 4);
    }
    return true;
}

static bool sink_read_all(FhSink &k, void *buf, uint32_t n)
{
    uint8_t *p = (uint8_t *)buf;
    while (n) {
        int g = k.read(p, n);
        if (g <= 0) {
            return false;
        }
        p += g;
        n -= (uint32_t)g;
    }
    return true;
}

static bool get_hdr(FhSink &k, RecHdr *h, char *path, uint32_t pmax)
{
    if (!sink_read_all(k, h, sizeof(*h)) || h->magic != REC_MAGIC || h->hcrc != crc_update(0, h, 16) || h->plen >= pmax) {
        return false;
    }
    uint32_t pad = (4 - h->plen % 4) % 4;
    if (h->plen && (!sink_read_all(k, path, h->plen))) {
        return false;
    }
    path[h->plen] = 0;
    uint8_t skip[4];
    return !pad || sink_read_all(k, skip, pad);
}

// Reads one file record's data through `fn` (may be null: only the CRC), checks the trailer.
typedef bool (*data_fn)(void *ctx, const uint8_t *buf, uint32_t n);
static bool get_data(FhSink &k, uint32_t size, uint8_t *buf, uint32_t bmax, data_fn fn, void *ctx)
{
    uint32_t crc = 0;
    for (uint32_t done = 0; done < size;) {
        uint32_t n = size - done < bmax ? size - done : bmax;
        if (!sink_read_all(k, buf, n)) {
            return false;
        }
        crc = crc_update(crc, buf, n);
        if (fn && !fn(ctx, buf, n)) {
            return false;
        }
        done += n;
    }
    uint32_t want;
    return sink_read_all(k, &want, 4) && want == crc;
}

#define IOBUF 8192u

// A container that is whole: every header and every file's CRC right, closed by its end record. Returns the number of records.
static bool verify_container(FhSink &k, uint32_t *records)
{
    uint8_t *buf = (uint8_t *)malloc(IOBUF);
    if (!buf) {
        return false;
    }
    char path[FAT_PATH_MAX + 8];
    RecHdr h;
    uint32_t n = 0;
    bool ok = false;
    while (get_hdr(k, &h, path, sizeof(path))) {
        if (h.type == RT_END) {
            ok = h.size == n;
            break;
        }
        if (h.type == RT_FILE && !get_data(k, h.size, buf, IOBUF, 0, 0)) {
            break;
        }
        if (h.type != RT_FILE && h.type != RT_DIR) {
            break;
        }
        n++;
    }
    free(buf);
    if (records) {
        *records = n;
    }
    return ok;
}

bool fh_backup_pending(FhSink &sink)
{
    if (!sink.begin_read()) {
        return false;
    }
    bool ok = verify_container(sink, 0);
    sink.end_read();
    return ok;
}

// ---- the operations ----------------------------------------------------------------------------------------------------------------------------------
static bool fs_copy_out(const FhIo &io, const char *path, uint32_t size, FhSink &k, uint8_t *buf)
{
    void *h = io.fs->open_read(path);
    if (!h && size) {
        return false;
    }
    uint32_t crc = 0;
    bool ok = true;
    for (uint32_t done = 0; ok && done < size;) {
        uint32_t n = size - done < IOBUF ? size - done : IOBUF;
        int g = io.fs->read(h, buf, n);
        if (g != (int)n) {
            ok = false;
            break;
        }
        crc = crc_update(crc, buf, n);
        ok = k.append(buf, n);
        done += n;
    }
    if (h) {
        io.fs->close(h);
    }
    return ok && k.append(&crc, 4);
}

static void rparam(FhResult *r)
{
    memset(r, 0, sizeof(*r));
    r->why = "";
}

static int prog_call(fh_progress_t p, void *c, int pct, const char *w) { return p ? p(c, pct, w) : 0; }

static bool is_slot_path(const char *path)
{
    for (int q = 0; q < FH_SLOTS; q++) {
        if (!strcasecmp(path, slot_path[q])) {
            return true;
        }
    }
    return false;
}

// The records go out in the order they are written back: folders, then the slots (bitstream, application, recovery copy), then every other file. *records: how many.
static bool backup_all(const FhIo &io, const FhHealth &h, FhSink &k, fh_progress_t prog, void *pctx, uint32_t *records, const char **why)
{
    uint8_t *buf = (uint8_t *)malloc(IOBUF);
    if (!buf) {
        *why = "no memory";
        return false;
    }
    const FatScan &s = h.scan;
    bool ok = k.begin_write();
    uint32_t n = 0;
    for (int i = 0; ok && i < s.n; i++) {
        if (h.ent[i].dir) {
            ok = put_hdr(k, RT_DIR, h.ent[i].path, 0);
            n++;
        }
    }
    int order[FH_ENT_MAX + FH_SLOTS], m = 0;
    for (int q = 0; q < FH_SLOTS; q++) {
        int i = find_ent(h.ent, s.n, slot_path[q]);
        if (i >= 0 && !h.ent[i].dir) {
            order[m++] = i;
        }
    }
    for (int i = 0; i < s.n; i++) {
        if (!h.ent[i].dir && !is_slot_path(h.ent[i].path)) {
            order[m++] = i;
        }
    }
    for (int j = 0; ok && j < m; j++) {
        const FatEnt &e = h.ent[order[j]];
        ok = put_hdr(k, RT_FILE, e.path, e.size) && fs_copy_out(io, e.path, e.size, k, buf);
        n++;
        if (ok && prog_call(prog, pctx, 40 * (j + 1) / (m + 1), "Backing up the flash drive")) {
            *why = "stopped";
            ok = false;
        }
    }
    ok = ok && put_hdr(k, RT_END, 0, n);
    ok = k.end_write() && ok;
    free(buf);
    *records = n;
    if (!ok && !*why[0] ) {
        *why = "the backup could not be written";
    }
    return ok;
}

struct WriteCtx {
    FhFs *fs;
    void *h;
};
static bool write_cb(void *ctx, const uint8_t *buf, uint32_t n)
{
    WriteCtx *w = (WriteCtx *)ctx;
    return w->fs->write(w->h, buf, n);
}

// Empties the drive: every file, then every folder deepest first. The volume's lost clusters stay (the caller freed them first when it could).
static bool wipe(const FhIo &io, const FhHealth &h)
{
    const FatScan &s = h.scan;
    bool ok = true;
    for (int i = 0; i < s.n; i++) {
        if (!h.ent[i].dir) {
            ok = io.fs->remove(h.ent[i].path) && ok;
        }
    }
    for (int i = s.n - 1; i >= 0; i--) {
        if (h.ent[i].dir) {
            ok = io.fs->remove(h.ent[i].path) && ok;
        }
    }
    return ok;
}

// Writes every record of the container back.
static bool apply_container(const FhIo &io, FhSink &k, uint32_t records, fh_progress_t prog, void *pctx, uint32_t *files, const char **why)
{
    uint8_t *buf = (uint8_t *)malloc(IOBUF);
    if (!buf) {
        *why = "no memory";
        return false;
    }
    char path[FAT_PATH_MAX + 8];
    RecHdr h;
    bool ok = true;
    uint32_t n = 0;
    io.fs->bottom();
    while (ok && get_hdr(k, &h, path, sizeof(path)) && h.type != RT_END) {
        if (h.type == RT_DIR) {
            ok = io.fs->mkdir(path);
            if (!ok) *why = "a folder cannot be made again";
        } else {
            bool no_run = false;
            void *f = io.fs->create(path, h.size, &no_run);
            if (!f) {
                *why = no_run ? "no free run for a file while writing it back" : "a file cannot be made again";
                ok = false;
                break;
            }
            WriteCtx w = { io.fs, f };
            bool got = get_data(k, h.size, buf, IOBUF, write_cb, &w);
            ok = io.fs->close(f) && got;
            if (!ok) *why = "a file cannot be written back (the backup stays)";
            if (files) (*files)++;
        }
        n++;
        if (ok && prog_call(prog, pctx, 40 + 60 * (int)n / (int)(records + 1), "Writing the files back")) {
            // a stop request is not honoured while the drive is emptied: the backup is the only copy
        }
    }
    free(buf);
    return ok;
}

static bool scan_ok_for_write(const FhHealth &h, const char **why)
{
    if (!h.ok) {
        *why = h.why;
        return false;
    }
    if (!h.compactable) {
        *why = h.not_compactable;
        return false;
    }
    return true;
}

bool fh_restore(const FhIo &io, FhSink &sink, fh_progress_t prog, void *pctx, FhResult *r)
{
    rparam(r);
    if (!sink.begin_read()) {
        r->why = "no backup";
        return false;
    }
    uint32_t recs = 0;
    bool whole = verify_container(sink, &recs);
    sink.end_read();
    if (!whole) {
        r->why = "no backup";
        return false;
    }
    FhConfig cfg = FH_DEFAULT_CONFIG;
    FhHealth h;
    fh_check(io, cfg, 0, 0, &h);
    if (!h.ok) {
        r->why = h.why;
        fh_release(&h);
        return false;
    }
    r->largest_before = h.largest_free;
    // a drive cut in the middle holds what was written back so far: it goes, the backup is the whole
    if (h.scan.overflow) {
        r->why = "the drive holds more files than the check can list";
        fh_release(&h);
        return false;
    }
    bool ok = wipe(io, h);
    fh_release(&h);
    if (!ok) {
        r->why = "the drive could not be emptied before the write-back";
        return false;
    }
    sink.begin_read();
    ok = apply_container(io, sink, recs, prog, pctx, &r->files, &r->why);
    sink.end_read();
    if (ok) {
        sink.discard();
        r->ok = true;
        r->restored = true;
        fh_check(io, cfg, 0, 0, &h);
        r->largest_after = h.largest_free;
        fh_release(&h);
    }
    return ok;
}

bool fh_free_lost(const FhIo &io, FhResult *r)
{
    rparam(r);
    FhConfig cfg = FH_DEFAULT_CONFIG;
    FhHealth h;
    fh_check(io, cfg, 0, 0, &h);
    if (!scan_ok_for_write(h, &r->why)) {
        fh_release(&h);
        return false;
    }
    r->largest_before = h.largest_free;
    bool ok = true;
    for (uint32_t i = 0; i < h.scan.nlost_head; i++) {
        ok = io.fs->free_chain(h.scan.lost_head[i]) && ok;
    }
    uint32_t n = h.scan.lost_freeable;
    fh_release(&h);
    fh_check(io, cfg, 0, 0, &h);
    r->freed = n;
    r->largest_after = h.largest_free;
    r->ok = ok && h.ok;
    if (!r->ok) {
        r->why = "a lost chain could not be freed";
    }
    fh_release(&h);
    return r->ok;
}

bool fh_compact(const FhIo &io, FhSink &sink, fh_progress_t prog, void *pctx, FhResult *r)
{
    rparam(r);
    FhConfig cfg = FH_DEFAULT_CONFIG;
    FhHealth h;
    fh_check(io, cfg, 0, 0, &h);
    if (!scan_ok_for_write(h, &r->why)) {
        fh_release(&h);
        return false;
    }
    r->largest_before = h.largest_free;
    if (h.lost_freeable && h.lost_freeable == h.lost) {     // the lost clusters first: nothing is rewritten around them
        for (uint32_t i = 0; i < h.scan.nlost_head; i++) {
            io.fs->free_chain(h.scan.lost_head[i]);
        }
        r->freed = h.lost_freeable;
        fh_release(&h);
        fh_check(io, cfg, 0, 0, &h);
        if (!scan_ok_for_write(h, &r->why)) {
            fh_release(&h);
            return false;
        }
    }
    bool tidy = h.largest_free == h.free_sum && !h.lost && !h.fragmented;
    for (int q = 0; q < FH_SLOTS; q++) {
        tidy = tidy && (!h.slot[q].exists || h.slot[q].one_run || q == FH_SLOT_REC);
    }
    if (tidy) {
        r->ok = true;
        r->largest_after = h.largest_free;
        fh_release(&h);
        return true;
    }
    uint64_t need = 0;
    for (int i = 0; i < h.scan.n; i++) {
        need += h.ent[i].size + 160;
    }
    uint64_t cap = sink.capacity();
    if (cap && cap < need) {
        r->why = "the backup place is too small for the files on the flash drive";
        fh_release(&h);
        return false;
    }
    uint32_t records = 0;
    bool ok = backup_all(io, h, sink, prog, pctx, &records, &r->why);
    if (!ok) {
        sink.discard();                                       // nothing was deleted yet
        fh_release(&h);
        return false;
    }
    // from here the backup is the only whole copy
    ok = wipe(io, h);
    fh_release(&h);
    if (ok) {
        sink.begin_read();
        ok = apply_container(io, sink, records, prog, pctx, &r->files, &r->why);
        sink.end_read();
    } else {
        r->why = "the drive could not be emptied (the backup stays)";
    }
    if (!ok) {
        return false;                                         // the backup stays: fh_restore completes it (the boot does)
    }
    sink.discard();
    r->compacted = true;
    fh_check(io, cfg, 0, 0, &h);
    r->largest_after = h.largest_free;
    r->ok = true;
    fh_release(&h);
    return true;
}

bool fh_delete_core_copy(const FhIo &io)
{
    io.fs->remove(FH_PATH_STAMP);                             // the stamp first: a stamp without its files is not believed, files without a stamp are written again
    io.fs->remove(FH_PATH_APP);
    io.fs->remove(FH_PATH_BIT);
    return true;
}

static bool make_slot(const FhIo &io, int q, uint32_t clusters, uint32_t csize, bool *no_run)
{
    io.fs->mkdir(q == FH_SLOT_REC ? "/trx" : "/legacy");
    void *f = io.fs->create(slot_path[q], clusters * csize, no_run);
    return f && io.fs->close(f);
}

bool fh_ensure(const FhIo &io, const FhConfig &cfg, FhSink *sink, fh_progress_t prog, void *pctx, FhResult *r)
{
    rparam(r);
    if (sink && fh_backup_pending(*sink)) {
        FhResult rr;
        if (!fh_restore(io, *sink, prog, pctx, &rr)) {
            *r = rr;
            return false;
        }
        r->restored = true;
        r->files = rr.files;
    }
    bool first = true;
    for (int attempt = 0; attempt < 4; attempt++) {
        FhHealth h;
        fh_check(io, cfg, 0, 0, &h);
        if (!h.ok) {
            r->why = h.why;
            fh_release(&h);
            return false;
        }
        if (first) {
            r->largest_before = h.largest_free;
            first = false;
        }
        r->largest_after = h.largest_free;
        bool want[FH_SLOTS];
        bool any = false;
        for (int q = 0; q < FH_SLOTS; q++) {
            const FhSlotState &t = h.slot[q];
            // missing; or (bitstream, application) split into pieces, or smaller than the setting and a run of the setting is free: made again
            want[q] = !t.exists || (q != FH_SLOT_REC && (!t.one_run || (t.small && h.largest_free >= t.want)));
            any = any || want[q];
        }
        if (!any) {
            r->ok = true;
            fh_release(&h);
            return true;
        }
        bool no_run = false, failed = false;
        for (int q = 0; q < FH_SLOTS; q++) {
            if (!want[q]) {
                continue;
            }
            if (h.slot[q].exists) {                              // made again: the old file goes (the copy in it is a cache; its stamp with it)
                if (q == FH_SLOT_BIT || q == FH_SLOT_APP) {
                    io.fs->remove(FH_PATH_STAMP);
                }
                io.fs->remove(slot_path[q]);
            }
            if (!make_slot(io, q, h.slot[q].want, h.csize, &no_run)) {
                failed = true;
                break;
            }
        }
        fh_release(&h);
        if (!failed) {
            continue;                                            // look again: the slots are checked as they stand
        }
        if (!no_run) {
            r->why = "a slot cannot be made";
            return false;
        }
        if (!r->deleted_copy) {                                  // D8 step 1
            fh_delete_core_copy(io);
            r->deleted_copy = true;
            continue;
        }
        if (sink && !r->compacted) {                             // D8 step 2
            FhResult cr;
            bool ok = fh_compact(io, *sink, prog, pctx, &cr);
            r->files += cr.files;
            r->compacted = cr.compacted;
            r->freed += cr.freed;
            if (!ok) {
                r->why = cr.why;
                return false;
            }
            if (!cr.compacted) {
                r->compacted = true;                              // it was tidy already: nothing more to try
            }
            continue;
        }
        r->why = sink ? "no room for the slots even after the drive was rewritten" : "no free run for the slots: rewrite the drive (F8, Flash Health) or delete files";
        return false;
    }
    r->why = "the slots could not be made";
    return false;
}

// ---- the start and the update write into the slots ----------------------------------------------------------------------------------------------
bool fh_write_slot(const FhIo &io, const char *path, uint32_t want_bytes, const uint8_t *data, uint32_t len, fh_wprogress_t prog, void *pctx, bool *no_run, const char **why)
{
    *no_run = false;
    *why = "";
    FatEnt *e = (FatEnt *)calloc(FH_ENT_MAX, sizeof(FatEnt));
    FatScan s;
    if (!e || fat_scan(io.rd, io.rctx, e, FH_ENT_MAX, &s) != FAT_OK) {
        free(e);
        *why = "cannot read the flash drive";
        return false;
    }
    int i = find_ent(e, s.n, path);
    bool inplace = i >= 0 && !e[i].dir && e[i].one_run && e[i].size >= len;
    fat_scan_free(&s);
    free(e);
    void *f;
    if (inplace) {
        f = io.fs->open_inplace(path);
    } else {
        io.fs->remove(path);
        char dir[FAT_PATH_MAX];
        snprintf(dir, sizeof(dir), "%s", path);
        char *sl = strrchr(dir, '/');
        if (sl && sl != dir) {
            *sl = 0;
            io.fs->mkdir(dir);
        }
        f = io.fs->create(path, len > want_bytes ? len : want_bytes, no_run);
    }
    if (!f) {
        *why = *no_run ? "no free run for the file" : "cannot create the file in the flash drive";
        return false;
    }
    bool ok = true;
    for (uint32_t done = 0; ok && done < len;) {
        uint32_t n = len - done > 65536 ? 65536 : len - done;
        ok = io.fs->write(f, data + done, n);
        done += n;
        if (prog && prog(pctx, ok ? done : 0, len)) {
            // a stop request is honoured after the write (T297 D6), as before
        }
    }
    ok = io.fs->close(f) && ok;
    if (!ok) {
        io.fs->remove(path);
        *why = "cannot write the flash file (flash drive full?)";
    }
    return ok;
}
