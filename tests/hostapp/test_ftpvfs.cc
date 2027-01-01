// T367 S16: vfs.cc (the FTP server's calls to the FileManager) itself, with the real FileManager and a drive in memory, as the host links them and, with -DVENDOR_VFS, as vendor/gideon
// has them. A file without a sync of its own (one inside a D64) is no failed upload; an open that keeps the file never makes it empty; the host's: one writer per file.
#include "filemanager.h"
#include "cached_tree_node.h"
#include "vfs.h"
#include <map>
#include <string>
#include <thread>

static int fails = 0, checks = 0;
#define CHECK(c) do { checks++; if (!(c)) { fails++; printf("FAIL %s:%d: %s\n", __FILE__, __LINE__, #c); } } while (0)

static std::map<std::string, std::string> g_files;
static bool g_has_sync = true;
static FRESULT g_sync = FR_OK, g_dir = FR_OK;
static int g_break = -1;                // the folder breaks after so many entries (a damaged one)
static int g_hide;                      // so many folder reads do not show the files (a read error looks like that)

class PlainFile : public File {         // as the files inside a disk image: no sync, no truncate
protected:
    std::string *d; uint64_t pos;
public:
    PlainFile(FileSystem *fs, std::string *s) : File(fs), d(s), pos(0) { }
    FRESULT read(void *b, uint32_t n, uint32_t *t) { uint64_t k = pos < d->size() ? d->size() - pos : 0; if (k > n) k = n; memcpy(b, d->data() + pos, k); pos += k; *t = (uint32_t)k; return FR_OK; }
    FRESULT write(const void *b, uint32_t n, uint32_t *t) { if (d->size() < pos + n) d->resize(pos + n); memcpy(&(*d)[pos], b, n); pos += n; *t = n; return FR_OK; }
    FRESULT seek(uint64_t p) { pos = p; return FR_OK; }
    uint64_t get_size() { return d->size(); }
    FRESULT close() { delete this; return FR_OK; }
};
class SyncFile : public PlainFile {
public:
    SyncFile(FileSystem *fs, std::string *s) : PlainFile(fs, s) { }
    FRESULT sync() { return g_sync; }
    FRESULT truncate() { d->resize(pos); return FR_OK; }
};
class MemDir : public Directory {
    std::map<std::string, std::string>::iterator i;
    FileSystem *fs;
    bool hide;
    int left = g_break;
public:
    MemDir(FileSystem *f) : i(g_files.begin()), fs(f), hide(g_hide > 0) { if (hide) g_hide--; }
    FRESULT get_entry(FileInfo &info)
    {
        if (left == 0) return FR_DISK_ERR;
        left--;
        if (hide || i == g_files.end()) return FR_NO_FILE;
        snprintf(info.lfname, info.lfsize, "%s", i->first.c_str());
        info.size = i->second.size(); info.attrib = 0; info.fs = fs; info.extension[0] = 0;
        ++i;
        return FR_OK;
    }
};
class MemFs : public FileSystem {
public:
    MemFs() : FileSystem(0) { }
    bool is_writable() { return true; }
    FRESULT dir_open(const char *, Directory **d) { if (g_dir != FR_OK) return g_dir; *d = new MemDir(this); return FR_OK; }
    FRESULT file_open(const char *p, uint8_t flags, File **f)
    {
        std::string k = p[0] == '/' ? p + 1 : p;
        const bool there = g_files.count(k);
        if (there && (flags & FA_CREATE_NEW)) return FR_EXIST;
        if (!there && !(flags & (FA_CREATE_ANY | FA_OPEN_ALWAYS))) return FR_NO_FILE;
        if (flags & FA_CREATE_ALWAYS) g_files[k].clear();
        *f = g_has_sync ? new SyncFile(this, &g_files[k]) : new PlainFile(this, &g_files[k]);
        return FR_OK;
    }
    FRESULT file_delete(const char *p) { return g_files.erase(p[0] == '/' ? p + 1 : p) ? FR_OK : FR_NO_FILE; }
    FRESULT file_rename(const char *a, const char *b) { std::string x = a[0] == '/' ? a + 1 : a, y = b[0] == '/' ? b + 1 : b; g_files[y] = g_files[x]; g_files.erase(x); return FR_OK; }
};
class Node : public CachedTreeNode {
public:
    Node(const char *name, FileSystem *fs) : CachedTreeNode(NULL, name) { info.fs = fs; info.attrib = AM_DIR; info.name_format = NAME_FORMAT_DIRECT; }
    bool is_ready() { return true; }
    int probe() { return 1; }
};

int main()
{
    FileManager *fm = FileManager::getFileManager();
    MemFs fs;
    Node n("m", &fs);
    fm->add_root_entry(&n);
    vfs_t *v = vfs_openfs(), *w = vfs_openfs();
    CHECK(vfs_chdir(v, "/m") == 0 && vfs_chdir(w, "/m") == 0);

    char *p = vfs_fullpath(v, "a.bin"), *q = vfs_fullpath(v, "/m/../m/a.bin");
    CHECK(p && q && !strcmp(p, q) && !strncmp(p, "/m/a.bin", 8));
    free(p); free(q);

    // sync: the medium's answer; a file that has none of its own is no failure; one that went with its medium is
    g_files["f"] = "0123456789";
    vfs_file_t *f = vfs_open(v, "f", "r+b");
    CHECK(f && vfs_size(f) == 10 && vfs_sync(f) == 0);
    g_sync = FR_DISK_ERR;
    CHECK(f && vfs_sync(f) != 0);
    g_sync = FR_OK;
    if (f) { CHECK(vfs_seek(f, 4) == 0 && vfs_truncate(f) == 0); vfs_close(f); }
    CHECK(g_files["f"] == "0123");
    g_has_sync = false;
    f = vfs_open(v, "f", "ab");
    CHECK(f && vfs_size(f) == 4 && vfs_seek(f, 4) == 0 && vfs_write("xy", 2, 1, f) == 2 && vfs_sync(f) == 0 && vfs_truncate(f) != 0);
    CHECK(g_files["f"] == "0123xy");
    if (f) { ((File *)f->file)->invalidate(); CHECK(vfs_sync(f) != 0); vfs_close(f); }
    g_has_sync = true;

    // "ab" makes a missing file; a folder that cannot be read, or that does not show the file for once, does not empty it; "r+b" makes none
    f = vfs_open(v, "new", "ab");
    CHECK(f && g_files.count("new")); if (f) vfs_close(f);
    g_dir = FR_DISK_ERR;
    CHECK(!vfs_open(v, "f", "ab"));
    g_dir = FR_OK;
    g_hide = 2;
    CHECK(!vfs_open(v, "f", "ab"));
    g_hide = 0;
    CHECK(g_files["f"] == "0123xy");
    CHECK(!vfs_open(v, "none", "r+b") && !g_files.count("none"));

#ifndef VENDOR_VFS
    // one writer per file: exactly this path, whatever the case, whoever opened it; readers and other files are free
    File *x = 0;
    CHECK(fm->fopen("/m/f", FA_READ | FA_WRITE, &x) == FR_OK && x);
    CHECK(vfs_open_elsewhere(v, "F") == 1 && vfs_open_elsewhere(v, "/m/f") == 1 && vfs_open_elsewhere(v, "f2") == 0 && vfs_open_elsewhere(v, "new") == 0);
    CHECK(!vfs_open(v, "F", "wb") && !vfs_open(v, "f", "ab") && !vfs_open(v, "f", "r+b") && g_files["f"] == "0123xy");
    f = vfs_open(v, "f", "rb");
    CHECK(f); if (f) vfs_close(f);
    f = vfs_open(v, "f2", "wb");
    CHECK(f && !vfs_open(w, "f2", "ab"));
    if (f) vfs_close(f);
    // T360: nor is it deleted, renamed or opened by a second writer by its whole path; another file is, and it is again when the writer is done
    File *y = 0;
    CHECK(fm->is_open_for_writing("/m/F") && !fm->is_open_for_writing("/m/f2") && fm->fopen_sole("/m/f", FA_WRITE | FA_CREATE_ALWAYS, &y) == FR_LOCKED && !y);
    CHECK(fm->delete_file("/m/f") == FR_LOCKED && fm->rename("/m/f", "/m/g") == FR_LOCKED && fm->rename("/m/F", "/m/g") == FR_LOCKED && vfs_remove(v, "f") != 0 && g_files.count("f"));
    CHECK(fm->rename("/m/f2", "/m/g2") == FR_OK && fm->delete_file("/m/g2") == FR_OK && !g_files.count("g2") && !g_files.count("f2"));
    if (x) fm->fclose(x);
    CHECK(vfs_open_elsewhere(v, "f") == 0);
    CHECK(fm->rename("/m/f", "/m/g") == FR_OK && g_files.count("g") && fm->rename("/m/g", "/m/f") == FR_OK);
    CHECK(fm->fopen_sole("/m/f3", FA_WRITE | FA_CREATE_ALWAYS, &y) == FR_OK && y);
    if (y) fm->fclose(y);
    CHECK(fm->delete_file("/m/f3") == FR_OK && !g_files.count("f3"));
    f = vfs_open(v, "f", "wb");
    CHECK(f && g_files["f"].empty()); if (f) vfs_close(f);
    // T358 review: a listing knows when it is not the whole folder
    vfs_dir_t *d = vfs_opendir(v, "", e_vfs_files_only);
    CHECK(d && !d->cut); if (d) vfs_closedir(d);
    g_break = 1;
    d = vfs_opendir(v, "", e_vfs_files_only);
    CHECK(d && d->cut && vfs_readdir(d) && !vfs_readdir(d)); if (d) vfs_closedir(d);
    g_break = -1;
    // ... and what another task holds is refused, here and one folder up; the reads go on; it ends with the hold
    const char *held[] = { "/m/f" };
    std::thread t([&] { CHECK(fm->hold_paths(held, 1)); }); t.join();
    CHECK(vfs_open_elsewhere(v, "f") == 1 && vfs_open_elsewhere(v, "f2") == 0 && !vfs_open(v, "f", "wb") && !vfs_open(v, "f", "ab") && vfs_remove(v, "f") != 0 && vfs_rename(v, "f", "g") != 0);
    f = vfs_open(v, "f", "rb");
    CHECK(f); if (f) vfs_close(f);
    fm->hold_paths(0, 0);
    f = vfs_open(v, "f", "wb");
    CHECK(f && vfs_open_elsewhere(v, "f") == 1); if (f) vfs_close(f);
#endif
    // T415 S1: a hidden drive of the root (the card slot while it is empty) is in no listing, not over FTP and not in the web page's listing of all files; its path opens as before
    {
        Node h("h", &fs);
        h.get_file_info()->attrib = AM_DIR | AM_HID;
        fm->add_root_entry(&h);
        Path root;
        IndexedList<FileInfo *> listed(4, NULL);
        CHECK(fm->get_directory(&root, listed, NULL) == FR_OK && listed.get_elements() == 1 && !strcmp(listed[0]->lfname, "m"));
        for (int i = 0; i < listed.get_elements(); i++) delete listed[i];
#ifndef VENDOR_VFS
        std::string all;
        CHECK(fm->walk_directory(&root, [](void *o, FileInfo &i) { *(std::string *)o += i.lfname; *(std::string *)o += ' '; }, &all, true) == FR_OK);
        CHECK(all == "m ");
#endif
        CHECK(vfs_chdir(v, "/h") == 0);
        CHECK(vfs_chdir(v, "/m") == 0);
        fm->remove_root_entry(&h);
    }
    vfs_closefs(v); vfs_closefs(w);
    fm->remove_root_entry(&n);         // the FileManager deletes what is still in its root
    printf("test_ftpvfs: %d checks, %d failed\n", checks, fails);
    return fails ? 1 : 0;
}
