// T360 (review): a core's settings file is read and replaced without being lost (host/app/lib/cfgswap.h): a failed read is no empty file, and a power cut at every step of a replace leaves
// the old or the new text for the next read.
#include "cfgswap.h"
#include "web_ramfs.h"

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static const char F[] = "/SD/cores/x/x.cfg", TMP[] = "/SD/cores/x/x.tmp", BAK[] = "/SD/cores/x/x.bak";
static Bytes b(const char *s) { return Bytes(s, s + strlen(s)); }

// The RAM disk that loses its power: after `left` changes (an opened file for writing, a write, a rename, a remove) nothing more happens.
struct CutFs : RamFs {
    std::string part;                                // this folder is read in part only: its count is no answer
    int dir_entries(const char *p) override { return part == p ? -1 : RamFs::dir_entries(p); }
    int left = 1 << 30;
    bool dead() { return left <= 0 || (left--, false); }
    void *open_write(const char *p) override { return dead() ? 0 : RamFs::open_write(p); }
    bool write(void *h, const void *d, uint32_t n) override { return !dead() && RamFs::write(h, d, n); }
    bool rename(const char *x, const char *y) override { return !dead() && RamFs::rename(x, y); }
    bool remove(const char *p) override { return !dead() && RamFs::remove(p); }
};
static void base(CutFs &fs) { fs.dirs = { "/SD", "/SD/cores", "/SD/cores/x" }; }
static std::string text(RamFs &fs, int *len)
{
    char *t = cfgswap_read(&fs, F, len, 0, 1000);
    std::string s = t ? t : "";
    free(t);
    return s;
}

int main(void)
{
    int n;
    {
        CutFs fs;
        base(fs);
        CHECK(text(fs, &n) == "" && n == CFGSWAP_ABSENT);                 // no file in a folder that can be read
        fs.dirs = { "/SD", "/SD/cores" };
        text(fs, &n); CHECK(n == CFGSWAP_ABSENT);                         // no folder of the core yet
        fs.dirs.clear();
        text(fs, &n); CHECK(n == CFGSWAP_BAD);                            // the medium does not answer: not "not there"
        base(fs);
        fs.part = "/SD/cores/x";
        text(fs, &n); CHECK(n == CFGSWAP_BAD);                            // T358 review: the folder is there and could not be read to its end: the file may be behind the damaged entry
        fs.part = "";
        fs.files[F] = b("[x]\na=1\n");
        CHECK(text(fs, &n) == "[x]\na=1\n" && n == 8);
        fs.fail_open_read = true;
        text(fs, &n); CHECK(n == CFGSWAP_BAD);
        fs.fail_open_read = false;
        fs.fail_read_after = 3;
        text(fs, &n); CHECK(n == CFGSWAP_BAD);                            // half a file is no file
        fs.short_read_after = 3; fs.fail_read_after = -1;
        text(fs, &n); CHECK(n == CFGSWAP_BAD);
        fs.short_read_after = -1;
        fs.files[F] = Bytes(1001, 'x');
        text(fs, &n); CHECK(n == CFGSWAP_LARGE);
    }
    // the power goes after k changes of a replace; the next read has the old or the new text, whole, and leaves nothing beside the file
    int olds = 0, news = 0;
    for (int k = 0; k < 8; k++) {
        CutFs fs;
        base(fs);
        fs.files[F] = b("old");
        fs.left = k;
        cfgswap_write(&fs, F, "new text", 8);
        fs.left = 1 << 30;
        const std::string t = text(fs, &n);
        CHECK(t == "old" || t == "new text");
        olds += t == "old"; news += t == "new text";
        CHECK(cfgswap_write(&fs, F, "third", 5) && text(fs, &n) == "third" && !fs.files.count(BAK) && !fs.files.count(TMP));   // and the next save goes through
    }
    CHECK(olds > 0 && news > 0);
    {
        CutFs fs;                                                           // a first save that was cut leaves a .tmp that may be half: it is not taken
        base(fs);
        fs.files[TMP] = b("ha");
        text(fs, &n); CHECK(n == CFGSWAP_ABSENT);
        fs.files.clear();
        fs.files[BAK] = b("old");                                           // only the old one is left
        CHECK(text(fs, &n) == "old" && !fs.files.count(BAK));
        CHECK(!cfgswap_write(&fs, "/SD/cores/x/x.txt", "a", 1));            // not a settings file
        fs.fail_rename_of = TMP;
        CHECK(!cfgswap_write(&fs, F, "new", 3) && text(fs, &n) == "old");   // the new one cannot take the name: the old one is back
    }
    {
        // "New config": a name is free only when the folder says so
        CutFs fs;
        base(fs);
        CHECK(cfgswap_free(&fs, F) == 1);
        fs.part = "/SD/cores/x";
        CHECK(cfgswap_free(&fs, F) == -1);                                  // the folder could not be read to its end
        fs.part = "";
        fs.files[F] = b("mine");
        CHECK(cfgswap_free(&fs, F) == 0);
        fs.files.clear();
        fs.files[BAK] = b("old");
        fs.files[TMP] = b("mine");
        CHECK(cfgswap_free(&fs, F) == 0 && text(fs, &n) == "mine");         // a replace that was cut: the config is there
    }
    {
        // the token file (hostapi_board.cc): looked for every two seconds, removed by "Remove all web access"
        CutFs fs;
        base(fs);
        CHECK(cfgswap_absent_quick(&fs, F) && cfgswap_remove(&fs, F) == 0);  // the folder is there and has none
        fs.files[F] = b("t");
        CHECK(!cfgswap_absent_quick(&fs, F));
        fs.left = 0;
        CHECK(cfgswap_remove(&fs, F) == -1 && fs.files.count(F));           // write protected, or busy
        fs.left = 1 << 30;
        CHECK(cfgswap_remove(&fs, F) == 1 && !fs.files.count(F));
        fs.dirs = { "/SD", "/SD/cores" };
        CHECK(cfgswap_absent_quick(&fs, F) && cfgswap_remove(&fs, F) == 0);  // no folder yet, the medium answers
        fs.dirs.clear();
        CHECK(!cfgswap_absent_quick(&fs, F) && cfgswap_remove(&fs, F) == -1);   // the medium is out: that is not "no file"
    }
    printf("test_cfgswap: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
