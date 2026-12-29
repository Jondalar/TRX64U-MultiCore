// T327 (the review's test gap): the part of Gideon's FileManager, File and FileFAT that host/app/lib/flashhealth_board.cc uses, over the bench's FatFS (the real ff.c on
// a RAM disk), so tests/hostapp/test_flashhealth.cc compiles the board half itself. "/Flash/x" is "0:/x". run_flashhealth.sh puts this folder first in the include path.
#ifndef FHBOARD_FILEMANAGER_H
#define FHBOARD_FILEMANAGER_H

#include "ff.h"
#include <stdint.h>
#include <string.h>
#include <strings.h>
#include <string>
#include <vector>

extern int fhb_removes;                 // delete_file calls
bool fhb_write_fault(void);             // the bench's fault injection: true = this write fails
extern uint8_t fh_bench_ddr2[];         // the DDR2 region of flashhealth_board.cc (FH_DDR2_BASE)

class File
{
public:
    std::string path;
    bool write_intent = false;
    virtual ~File() { }
    const char *get_path() { return path.c_str(); }
    virtual FRESULT read(void *buf, uint32_t n, uint32_t *got) = 0;
    virtual FRESULT write(const void *buf, uint32_t n, uint32_t *tr) = 0;
    virtual FRESULT sync(void) = 0;
};

class FileFAT : public File
{
    FIL fatfile;
public:
    FIL *getFIL(void) { return &fatfile; }
    FRESULT read(void *buf, uint32_t n, uint32_t *got) { UINT g = 0; FRESULT r = f_read(&fatfile, buf, n, &g); *got = g; return r; }
    FRESULT write(const void *buf, uint32_t n, uint32_t *tr)
    {
        if (fhb_write_fault()) {
            *tr = 0;
            return FR_DISK_ERR;
        }
        UINT t = 0;
        FRESULT r = f_write(&fatfile, buf, n, &t);
        *tr = t;
        return r;
    }
    FRESULT sync(void) { return f_sync(&fatfile); }
};

class FileManager
{
    std::vector<File *> open_files;
public:
    static std::string map(const char *p) { return std::string("0:") + (strncasecmp(p, "/Flash", 6) ? p : p + 6); }
    static FileManager *getFileManager() { static FileManager m; return &m; }
    // T327 D11: the refusals of the board's FileManager (setloc_secrets.h): a secret for every ordinary call, the access key for every ordinary change
    static bool ends(const char *p, const char *e) { size_t a = strlen(p), b = strlen(e); return a >= b && !strcasecmp(p + a - b, e); }
    static bool is_secret(const char *p) { return ends(p, "/trx/netdrives.pw") || ends(p, "/trx/tls.sessions"); }
    static bool is_guard(const char *p) { return ends(p, "/trx/ui.token") || ends(p, "/trx/ui.new"); }
    bool is_own_path(const char *p) { return is_secret(p) || is_guard(p); }
    FRESULT fopen(const char *p, uint8_t flags, File **out)
    {
        if (is_secret(p) || ((flags & ~FA_READ) && is_guard(p))) {
            *out = 0;
            return FR_DENIED;
        }
        return fopen_private(p, flags, out);
    }
    FRESULT fopen_private(const char *p, uint8_t flags, File **out)
    {
        FileFAT *f = new FileFAT;
        FRESULT r = f_open(f->getFIL(), map(p).c_str(), flags);
        if (r != FR_OK) {
            delete f;
            *out = 0;
            return r;
        }
        f->path = p;
        f->write_intent = (flags & FA_WRITE) != 0;
        open_files.push_back(f);
        *out = f;
        return FR_OK;
    }
    void fclose(File *f)
    {
        for (size_t i = 0; i < open_files.size(); i++) {
            if (open_files[i] == f) {
                open_files.erase(open_files.begin() + (long)i);
                break;
            }
        }
        f_close(static_cast<FileFAT *>(f)->getFIL());
        delete f;
    }
    FRESULT delete_file(const char *p) { return is_own_path(p) ? FR_DENIED : delete_private(p); }
    FRESULT delete_private(const char *p) { fhb_removes++; return f_unlink(map(p).c_str()); }
    FRESULT create_dir(const char *p) { return f_mkdir(map(p).c_str()); }
    int count_open_writes(const char *prefix)
    {
        int n = 0;
        for (File *f : open_files) {
            n += f->write_intent && !strncasecmp(f->get_path(), prefix, strlen(prefix));
        }
        return n;
    }
};

#endif
