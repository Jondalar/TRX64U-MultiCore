#ifndef SDMGR_FILEMANAGER_H
#define SDMGR_FILEMANAGER_H
#include <vector>
class FileDevice;
enum eFileManagerEventType { eNodeUpdated, eNodeMediaRemoved };
class FileManager
{
public:
    std::vector<int> events; std::vector<bool> hidden_at_event; int invalidated;
    const unsigned char *attrib;   // T415: the attribute of the drive's entry, as a reader sees it when the event arrives
    FileManager() : invalidated(0), attrib(0) {}
    static FileManager *getFileManager() { static FileManager fm; return &fm; }
    void add_root_entry(FileDevice *) {}
    void remove_root_entry(FileDevice *) {}
    void invalidate(FileDevice *) { invalidated++; }
    void sendEventToObservers(eFileManagerEventType e, const char *, const char * = "") { events.push_back((int)e); hidden_at_event.push_back(attrib && (*attrib & 0x02)); }
};
#endif
