// A RAM disk behind FoFs for the tests of the page's file transfer and file operations (T360 B).
#ifndef TEST_WEB_RAMFS_H
#define TEST_WEB_RAMFS_H
#include "fileops.h"
#include <string.h>
#include <strings.h>
#include <map>
#include <set>
#include <string>
#include <vector>

typedef std::vector<uint8_t> Bytes;

struct RamFs : FoFs {
    struct H { std::string path; size_t pos; };
    std::map<std::string, Bytes> files;
    std::set<std::string> dirs;
    uint64_t cap = 1u << 24;
    int64_t fail_write_after = -1;
    bool fail_rename = false, fail_close = false, fail_open_read = false;
    int64_t fail_read_after = -1, short_read_after = -1;      // a read that gets here fails, or finds the end of the file too early
    std::set<std::string> written;       // open for writing somewhere else on the machine: as the file manager, no second writer, no rename, no remove
    std::string fail_rename_of;          // the rename of this one path fails
    int renames = 0, open_handles = 0, opens = 0;
    uint64_t used() { uint64_t u = 0; for (auto &f : files) u += f.second.size(); return u; }
    bool stat(const char *p, FoStat *st)
    {
        if (files.count(p)) { st->dir = false; st->size = files[p].size(); return true; }
        if (dirs.count(p)) { st->dir = true; st->size = 0; return true; }
        return false;
    }
    int dir_entries(const char *p)
    {
        if (!dirs.count(p)) return -1;
        std::string pre = std::string(p) + "/";
        int n = 0;
        for (auto &f : files) if (!f.first.compare(0, pre.size(), pre)) n++;
        for (auto &d : dirs) if (!d.compare(0, pre.size(), pre)) n++;
        return n;
    }
    bool free_bytes(const char *, uint64_t *b) { *b = cap - used(); return true; }
    bool same_volume(const char *a, const char *b)
    {
        const char *ea = strchr(a + 1, '/'), *eb = strchr(b + 1, '/');
        size_t la = ea ? (size_t)(ea - a) : strlen(a), lb = eb ? (size_t)(eb - b) : strlen(b);
        return la == lb && !strncasecmp(a, b, la);
    }
    void *open_read(const char *p) { if (fail_open_read || !files.count(p)) return 0; open_handles++; return new H{ p, 0 }; }
    void *open_write(const char *p) { if (written.count(p)) return 0; opens++; files[p] = Bytes(); open_handles++; return new H{ p, 0 }; }
    int read(void *hh, void *buf, uint32_t n)
    {
        H *h = (H *)hh; Bytes &b = files[h->path];
        if (fail_read_after >= 0 && (int64_t)h->pos >= fail_read_after) return -1;
        if (short_read_after >= 0 && (int64_t)h->pos >= short_read_after) return 0;
        const int64_t lim = fail_read_after >= 0 ? fail_read_after : short_read_after;
        if (lim >= 0 && (int64_t)(h->pos + n) > lim) n = (uint32_t)(lim - (int64_t)h->pos);
        size_t k = b.size() - h->pos < n ? b.size() - h->pos : n;
        memcpy(buf, b.data() + h->pos, k); h->pos += k; return (int)k;
    }
    bool write(void *hh, const void *buf, uint32_t n)
    {
        H *h = (H *)hh;
        if (fail_write_after >= 0 && (int64_t)(files[h->path].size() + n) > fail_write_after) return false;
        if (used() + n > cap) return false;
        Bytes &b = files[h->path]; b.insert(b.end(), (const uint8_t *)buf, (const uint8_t *)buf + n); return true;
    }
    bool close(void *hh) { delete (H *)hh; open_handles--; return !fail_close; }
    bool remove(const char *p) { if (written.count(p)) return false; return files.erase(p) > 0 || dirs.erase(p) > 0; }
    bool rename(const char *a, const char *b) { if (fail_rename || fail_rename_of == a || written.count(a) || !files.count(a) || files.count(b)) return false; files[b] = files[a]; files.erase(a); renames++; return true; }
    bool make_dir(const char *p) { if (files.count(p) || dirs.count(p)) return false; dirs.insert(p); return true; }
    int parts() { int n = 0; for (auto &f : files) if (f.first.size() > 6 && (!f.first.compare(f.first.size() - 6, 6, ".trxup") || !f.first.compare(f.first.size() - 7, 7, ".trxold"))) n++; return n; }
};


#endif
