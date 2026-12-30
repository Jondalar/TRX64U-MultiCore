// T324 S12: two tasks use two loaders at the same time: each reaches its own, before, during and after; a loader made inside a Use takes its place for that task only.
// Which loader a task reaches is read with a service function of the table (they carry no context): the core name of that loader's LibHost.
#include <atomic>
#include <string>
#include <thread>
#include <pthread.h>
#define private public                 // the service functions and the constructor's effects are read from outside
#include "libload.h"
#undef private
#include "ops.h"
#include "check.h"

struct Named : LibHost {
    const char *n;
    explicit Named(const char *name) : n(name) { }
    void *alloc(uint32_t s) override { return malloc(s); }
    void release(void *p) override { free(p); }
    uint32_t addr_of(const void *p) override { return (uint32_t)(uintptr_t)p; }
    void sync_code(void *, uint32_t) override { }
    bool has_capability(const char *) override { return false; }
    const char *core_name() override { return n; }
    int call_register(const Entry &, const LibApi *, LibRecord *) override { return 0; }
};
static void *self_id() { return (void *)pthread_self(); }
static void nothing() { }
static std::string reached() { return LibLoader::svc_core_name(); }

int main()
{
    static const LibLoader::Tasks tasks = { self_id, nothing, nothing };
    static OpRegistry ops;
    static Named hmain("app"), hb("drive"), hc("registry");
    LibLoader::set_tasks(&tasks);
    LibLoader main_ld(&hmain, &ops, 0);                     // made outside a Use: the default
    LibLoader drive_ld(&hb, &ops, 0);
    {
        LibLoader::Use u(&main_ld);                         // (the line above moved the default)
    }
    LibLoader app_ld(&hmain, &ops, 0);
    CHECK_STR(reached().c_str(), "app");

    std::atomic<int> step(0);
    std::atomic<int> wrong(0);
    auto wait = [&](int s) { while (step < s) { std::this_thread::yield(); } };
    std::thread a([&] {                                     // the network drive's task
        if (reached() != "app") { wrong++; }
        {
            LibLoader::Use u(&drive_ld);
            step = 1;
            wait(2);                                        // the other task is inside its own Use now
            if (reached() != "drive") { wrong++; }
            step = 3;
            wait(4);
        }
        if (reached() != "app") { wrong++; }
    });
    std::thread b([&] {                                     // the registry's: the loader is made inside a Use
        wait(1);
        {
            LibLoader::Use u(0);
            LibLoader reg_ld(&hc, &ops, 0);
            if (reached() != "registry") { wrong++; }
            step = 2;
            wait(3);
            if (reached() != "registry") { wrong++; }
        }
        if (reached() != "app") { wrong++; }
        step = 4;
    });
    for (int i = 0; i < 1000; i++) {                        // the UI task meanwhile
        if (reached() != "app") { wrong++; }
    }
    a.join();
    b.join();
    CHECK_EQ(wrong.load(), 0);
    CHECK_STR(reached().c_str(), "app");
    DONE("test_libuse");
}
