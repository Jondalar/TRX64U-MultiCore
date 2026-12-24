// A FileSystem of nothing, for the native test of Partition (test_partspan.cc): partition.cc only creates one through the factory and calls init().
#ifndef PARTSTUB_FILE_SYSTEM_H
#define PARTSTUB_FILE_SYSTEM_H
#include "partition.h"
#include "factory.h"
class FileSystem
{
public:
    virtual ~FileSystem() {}
    virtual bool init(void) { return false; }
    static Factory<Partition *, FileSystem *>* getFileSystemFactory() {
        static Factory<Partition *, FileSystem *> file_system_factory;
        return &file_system_factory;
    }
};
#endif
