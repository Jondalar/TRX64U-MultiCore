#ifndef SDMGR_FILE_DEVICE_H
#define SDMGR_FILE_DEVICE_H
#include "blockdev.h"
class FileDevice
{
public:
    BlockDevice *blk; const char *n; int attached, detached;
    FileDevice(BlockDevice *b, const char *name, const char *) : blk(b), n(name), attached(0), detached(0) {}
    const char *get_name(void) { return n; }
    void attach_disk(int) { attached++; }
    void detach_disk(void) { detached++; }
};
#endif
