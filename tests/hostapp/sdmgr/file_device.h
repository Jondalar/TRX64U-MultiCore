#ifndef SDMGR_FILE_DEVICE_H
#define SDMGR_FILE_DEVICE_H
#include <stdint.h>
#include "blockdev.h"
#define AM_DIR 0x10
#define AM_HID 0x02
struct FileInfo { uint8_t attrib; };
class FileDevice
{
public:
    BlockDevice *blk; const char *n; int attached, detached;
    FileInfo info;
    FileDevice(BlockDevice *b, const char *name, const char *) : blk(b), n(name), attached(0), detached(0) { info.attrib = AM_DIR; }
    FileInfo *get_file_info(void) { return &info; }
    const char *get_name(void) { return n; }
    void attach_disk(int) { attached++; }
    void detach_disk(void) { detached++; }
};
#endif
