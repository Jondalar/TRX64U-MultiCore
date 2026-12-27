// T101 S10, T284 S3: what the boot menu reads per entry at start. The files come from tests/hostapp/run.sh (a partial core of 0.3.x written by test_cor_pack.legacy_partial,
// a large core of cor_pack.py pack-large); the file system is a stub that counts every stat, open, list and every byte read, so "the start reads no part" is a number.
#include "startcheck.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vector>

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

typedef std::vector<uint8_t> Bytes;

static Bytes slurp(const char *p)
{
    Bytes b;
    FILE *f = fopen(p, "rb");
    if (!f) { printf("cannot open %s\n", p); exit(2); }
    uint8_t t[65536];
    size_t n;
    while ((n = fread(t, 1, sizeof(t), f)) > 0) b.insert(b.end(), t, t + n);
    fclose(f);
    return b;
}

struct Counts { int stats, opens, lists; uint32_t bytes; };
static Counts cnt;
static bool unread;         // every read fails

class MemSource : public CorSource {
    const Bytes &b;
public:
    explicit MemSource(const Bytes &x) : b(x) { }
    uint32_t size() { return (uint32_t)b.size(); }
    bool read(uint32_t off, void *buf, uint32_t len)
    {
        if (unread || off > b.size() || len > b.size() - off) return false;
        memcpy(buf, b.data() + off, len);
        cnt.bytes += len;
        return true;
    }
};

struct File { Bytes data; uint32_t mtime; bool present; };
static File files[3];       // 0 a partial core of 0.3.x, 1 a large core, 2 a file that is no package
static const char *names[3] = { "/Usb0/partial.cor", "/Usb0/large.cor", "/Usb0/junk.cor" };

class StubFs : public StartFs {
    int find(const char *p) { for (int i = 0; i < 3; i++) if (!strcmp(p, names[i]) && files[i].present) return i; return -1; }
public:
    bool stat(const char *p, FileStat *st)
    {
        cnt.stats++;
        int i = find(p);
        if (i < 0) return false;
        st->size = (uint32_t)files[i].data.size();
        st->mtime = files[i].mtime;
        return true;
    }
    CorSource *open(const char *p)
    {
        cnt.opens++;
        int i = find(p);
        return i < 0 ? 0 : new MemSource(files[i].data);
    }
    int list(const char *) { cnt.lists++; return 0; }
};

static void entry_for(BootEntry &e, int i)
{
    memset(&e, 0, sizeof(e));
    snprintf(e.path, sizeof(e.path), "%s", names[i]);
    snprintf(e.name, sizeof(e.name), "core %d", i);
}

int main(int argc, char **argv)
{
    if (argc < 3) { printf("usage: partial.cor large.cor\n"); return 2; }
    files[0] = { slurp(argv[1]), 0x58C12345u, true };
    files[1] = { slurp(argv[2]), 0x58C12346u, true };
    files[2] = { Bytes(300, 0x5A), 0x58C12347u, true };
    StubFs fs;
    uint32_t fsize = (uint32_t)files[0].data.size();
    CorInfo ci;
    FileStat st;
    BootEntry e;

    // S3: a partial core of 0.3.x is refused at the start of the menu: the header names it, no part is read, nothing is listed or searched
    entry_for(e, 0);
    e.mtime = 0x58C12345u; e.size = fsize;                                       // an entry that stored its check, as 0.3.x did: it is refused all the same
    memset(&cnt, 0, sizeof(cnt));
    CHECK(startcheck_entry(e, fs, ci, st) == EC_PARTIAL);
    CHECK(cnt.stats == 1 && cnt.opens == 1 && cnt.lists == 0);
    CHECK(cnt.bytes > 0 && cnt.bytes <= 20 + COR_MANIFEST_MAX + 8 * 4);          // header, manifest, record headers - no part
    CHECK(!strcmp(ci.name, "VIC-20 \"test\"") && !strcmp(ci.version, "0.1"));   // it says which core it is
    printf("bytes read: start %u (file %u)\n", (unsigned)cnt.bytes, (unsigned)fsize);
    CHECK(st.size == fsize && st.mtime == 0x58C12345u);

    // an entry without a stored check (an older boot.cfg) is refused the same way; a full menu of them costs no listing and no part
    {
        BootEntry old = e;
        old.mtime = 0; old.size = 0;
        CHECK(startcheck_entry(old, fs, ci, st) == EC_PARTIAL);
        memset(&cnt, 0, sizeof(cnt));
        for (int i = 0; i < BOOT_MAX; i++) CHECK(startcheck_entry(e, fs, ci, st) == EC_PARTIAL);
        CHECK(cnt.lists == 0 && cnt.stats == BOOT_MAX && cnt.bytes <= (uint32_t)BOOT_MAX * (20 + COR_MANIFEST_MAX + 32));
    }

    // a missing file, a file that is no package, a large core (it goes the firmware way), a file that cannot be read
    {
        BootEntry m = e;
        snprintf(m.path, sizeof(m.path), "/Usb0/nothing.cor");
        memset(&cnt, 0, sizeof(cnt));
        CHECK(startcheck_entry(m, fs, ci, st) == EC_MISSING && cnt.opens == 0 && cnt.bytes == 0);
        BootEntry j = e;
        snprintf(j.path, sizeof(j.path), "%s", names[2]);
        CHECK(startcheck_entry(j, fs, ci, st) == EC_BAD);
        BootEntry l = e;
        snprintf(l.path, sizeof(l.path), "%s", names[1]);
        memset(&cnt, 0, sizeof(cnt));
        CHECK(startcheck_entry(l, fs, ci, st) == EC_LARGE && cnt.stats == 1 && cnt.opens == 1);
        unread = true;
        CHECK(startcheck_entry(l, fs, ci, st) == EC_UNREAD);
        unread = false;
    }

    // a firmware image or a large core: only the directory entry, no open
    {
        BootEntry f;
        memset(&f, 0, sizeof(f));
        snprintf(f.path, sizeof(f.path), "%s", names[1]);
        memset(&cnt, 0, sizeof(cnt));
        CHECK(startcheck_firmware(f, fs, st) == EC_UNCHECKED);
        CHECK(startcheck_migrate(f, fs) && f.size == files[1].data.size() && f.mtime == 0x58C12346u && f.hdr == 0 && cnt.bytes == 0);
        CHECK(startcheck_firmware(f, fs, st) == EC_OK && cnt.opens == 0 && cnt.bytes == 0 && cnt.lists == 0);
        files[1].mtime++;
        CHECK(startcheck_firmware(f, fs, st) == EC_CHANGED);
        files[1].mtime--;
        BootEntry gone = f;
        snprintf(gone.path, sizeof(gone.path), "/Usb0/nothing.cor");
        CHECK(startcheck_firmware(gone, fs, st) == EC_MISSING && !startcheck_migrate(gone, fs));
    }
    printf(fails ? "test_startcheck: %d FAILED\n" : "test_startcheck: ok\n", fails);
    return fails != 0;
}
