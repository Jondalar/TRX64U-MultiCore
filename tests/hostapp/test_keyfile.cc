// T360 D17: the access key's file (host/app/lib/keyfile.h): a failure or a power cut at any step of a new key leaves the old or the new key, whole, for the next look; never none.
#include "keyfile.h"
#include "web_ramfs.h"

// uicore's rule for what a key is (uic_svc.cc has it with the whole service): here only a made-up text of 40 characters is one
int uic_key_len(const char *b, int n) { return n >= 40 && !memcmp(b, "trx_", 4) ? 40 : 0; }

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static const char F[] = "/SD/trx/ui.token", N[] = "/SD/trx/ui.new";
static const std::string OLD = "trx_MadeUpKeyForTheTestsNotARealOne01234\n", NEW = "trx_MadeUpKeyForTheTestsNotARealOne56789\n";
static Bytes b(const std::string &s) { return Bytes(s.begin(), s.end()); }

struct CutFs : RamFs {                               // the power goes after `left` changes
    int left = 1 << 30;
    bool fail_remove = false;
    bool dead() { return left <= 0 || (left--, false); }
    void *open_write(const char *p) override { return dead() ? 0 : RamFs::open_write(p); }
    bool write(void *h, const void *d, uint32_t n) override { return !dead() && RamFs::write(h, d, n); }
    bool rename(const char *x, const char *y) override { return !dead() && RamFs::rename(x, y); }
    bool remove(const char *p) override { return !fail_remove && !dead() && RamFs::remove(p); }
};
static void base(CutFs &fs, bool old) { fs.dirs = { "/SD", "/SD/trx" }; if (old) fs.files[F] = b(OLD); }
static bool save(CutFs &fs) { return keyfile_save(&fs, F, N, NEW.c_str(), (int)NEW.size()); }
static int load(CutFs &fs, std::string *s, bool ready = true)
{
    char t[80];
    const int n = keyfile_load(&fs, F, N, t, sizeof(t), ready);
    s->assign(t, n > 0 ? n : 0);
    return n;
}

int main(void)
{
    std::string s;
    int olds = 0, news = 0;
    for (int k = 0; k < 7; k++) {
        CutFs fs;
        base(fs, true);
        fs.left = k;
        const bool ok = save(fs);
        fs.left = 1 << 30;
        load(fs, &s);
        CHECK(s == OLD || s == NEW);
        CHECK(ok == (s == NEW));                     // what the board said is what the next start finds
        olds += s == OLD; news += s == NEW;
        CHECK(fs.files[F] == b(s));                  // and the swap was finished by the load
        CHECK(save(fs) && load(fs, &s) > 0 && s == NEW && !fs.files.count(N) && fs.open_handles == 0);
    }
    CHECK(olds > 0 && news > 0);
    // a medium that is full, that loses the last block, or that removes nothing: the old key is still in the file, nothing lies beside it
    for (int w = 0; w < 3; w++) {
        CutFs fs;
        base(fs, true);
        if (w == 0) fs.fail_write_after = 10;
        if (w == 1) fs.fail_close = true;
        if (w == 2) fs.fail_remove = true;
        CHECK(!save(fs) && fs.files[F] == b(OLD));
        fs.fail_close = false;
        CHECK(load(fs, &s) > 0 && s == OLD && (w == 2 || !fs.files.count(N)));
    }
    {   // the first key; a rename that never works: the key is taken from where it is
        CutFs fs;
        base(fs, false);
        fs.fail_rename = true;
        CHECK(save(fs) && load(fs, &s) > 0 && s == NEW && load(fs, &s) > 0 && s == NEW);
        fs.fail_rename = false;
        fs.files[F] = b("not a key");                // an unusable file in the way
        CHECK(load(fs, &s) > 0 && s == NEW && fs.files[F] == b(NEW));
    }
    {   // no key, and "not readable now"
        CutFs fs;
        base(fs, false);
        CHECK(load(fs, &s) == -1 && load(fs, &s, false) == UIC_FILE_BAD);
        fs.files[N] = b("trx_half");
        CHECK(load(fs, &s) == -1);                   // half a new key is none
        fs.files[F] = b(OLD);
        fs.fail_open_read = true;
        CHECK(load(fs, &s) == UIC_FILE_BAD);
        fs.fail_open_read = false;
        fs.dirs.clear(); fs.files.clear();
        CHECK(load(fs, &s) == UIC_FILE_BAD);
    }
    printf("keyfile: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
