// T319: the host's core table - what the host asks of each .cor (CmCoreRead: its name, its ROM rows, the settings the host shares with the cores), read once and
// kept in RAM. It is a CmFs in front of the real one, so the parts that read the cores (F8 > Cores and ROMs and its ROM check, the setup wizard's System Mode
// and ROM steps) only get it in place of the real one. An entry is keyed by medium and file and keeps the size and date of the .cor it was read from:
//  - a listing of "/" through the table drops the entries of a medium that is gone; a listing of a medium's cores/ (every part lists before it reads) drops the
//    entries whose .cor is gone or whose size or date changed. A start of F8 > Setup lists the cores (wz_cores), so it checks the whole table;
//  - an action of the host on a .cor (coretouch.h) reads its entry again at once, or drops it when the file is gone; a folder drops every entry below it;
//  - the next part that asks for a dropped or new .cor reads it, once. Everything else is answered from RAM.
// The table fills at the first part that needs it, not at the start (spec T319 §5: a read at the start would make every start slower). The UI task only.
// RAM: the entries are part of the table (static, sizeof(CoreTable)); the ROM rows of an entry are packed into a block of the heap of their own size.
#ifndef HOST_CORETABLE_H
#define HOST_CORETABLE_H

#include <stdint.h>
#include "coremaint.h"

struct CtEntry {
    char medium[12];             // "SD"
    char file[56];               // "c128.cor", the name in <medium>/cores/
    uint32_t size, mtime;        // of the .cor that was read (CmCoreRead), 0 and 0: the reader did not say; the next listing's are taken
    bool used, named, roms, shared;
    char name[48];               // the manifest's name, "" when it has none
    char store[48];              // CmCoreRead::store
    CmShare share[CM_SHARE];
    uint8_t *rows;               // the ROM rows, packed (coretable.cc pack), malloc; null when there are none
    uint16_t rows_len;
};

class CoreTable : public CmFs {
public:
    explicit CoreTable(CmFs &in);     // the newest table is the one coretouch.h reaches
    ~CoreTable();
    int list(const char *dir, CmEntry *out, int max);
    bool core_name(const char *cor_path, char *name, int n);
    bool core_roms(const char *cor_path, CmRows *out);
    bool core_setting(const char *cor_path, const char *key, const char *value, char *store, int scap, char *def, int dcap);
    bool core_read(const char *cor_path, CmCoreRead *out);
    bool core_known(const char *cor_path);
    void touched(const char *path);   // coretouch.h
    int reads(void) const { return reads_; }       // .cor files read through the real CmFs since the table was made (core_read; a pass-through counts too)
    int entries(void) const;

private:
    CmFs &in_;
    CtEntry e_[CM_CORES];
    CtEntry spare_;                   // the answer of a read the full table cannot keep
    int reads_;
    CtEntry *find(const char *medium, const char *file);
    CtEntry *get(const char *cor_path, bool *keyed);
    CtEntry *store(const char *medium, const char *file, const CmCoreRead &r);
    void drop(CtEntry &e);
    void check(const char *medium, const CmEntry *out, int n);
    CoreTable(const CoreTable &);
    CoreTable &operator=(const CoreTable &);
};

// The host's table, over hostfs_cm(): made at the first call (no file is read then).
CmFs *host_cores(void);

#endif
