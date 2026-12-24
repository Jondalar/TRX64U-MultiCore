#ifndef SDMGR_FILEMANAGER_H
#define SDMGR_FILEMANAGER_H
#include <vector>
class FileDevice;
enum eFileManagerEventType { eNodeUpdated, eNodeMediaRemoved };
class FileManager
{
public:
    std::vector<int> events; int invalidated;
    FileManager() : invalidated(0) {}
    static FileManager *getFileManager() { static FileManager fm; return &fm; }
    void add_root_entry(FileDevice *) {}
    void remove_root_entry(FileDevice *) {}
    void invalidate(FileDevice *) { invalidated++; }
    void sendEventToObservers(eFileManagerEventType e, const char *, const char * = "") { events.push_back((int)e); }
};
#endif
