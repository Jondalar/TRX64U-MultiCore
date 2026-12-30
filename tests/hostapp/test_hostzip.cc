// T324 S3: Unzip in the host's File Browser, through the same functions the board runs (hostapps.cc over the loader, index and application host of coreapp/src). What is real: RETURN on a
// .zip, the three actions of apps/unzip/app.toml, unzip.u2a (a fixture image made by the real packer, tests/coreapp/gen_unzip.py) and the code of apps/unzip and apps/miniz (the Mac
// build of the sources runs where the board jumps into the image). What is not: RISC-V instructions, the FileManager (a map of byte vectors).
//
//   test_hostzip FIXDIR      (FIXDIR: unzip.u2a, t.zip, manifest.txt and files/ - run_hostzip.sh makes them)
#include <atomic>
#include <chrono>
#include <fstream>
#include <map>
#include <sstream>
#include <thread>
#include "check.h"
#include "fakes.h"
#include "hostos.h"
#include "hostapps.h"
#include "hostops.h"
#include "host_core_rows.h"
#include "keyboard.h"

extern "C" int app_main(const LibApi *api, AppCtx *ctx);               // apps/unzip/glue.cc, compiled for the Mac

typedef std::vector<uint8_t> Bytes;
static Bytes slurp(const std::string &p)
{
    std::ifstream f(p.c_str(), std::ios::binary);
    std::stringstream s;
    s << f.rdbuf();
    std::string t = s.str();
    return Bytes(t.begin(), t.end());
}
static std::string lowered(std::string s) { for (size_t i = 0; i < s.size(); i++) s[i] = (char)tolower((unsigned char)s[i]); return s; }

// the loader's host: runs the Mac build of the application where the board would call the image's app_main
struct Host : LibHost {
    std::vector<void *> live;
    ~Host() { for (size_t i = 0; i < live.size(); i++) free(live[i]); }
    void *alloc(uint32_t n) override { void *p = malloc(n); live.push_back(p); return p; }
    void release(void *p) override
    {
        for (size_t i = 0; i < live.size(); i++) { if (live[i] == p) { live.erase(live.begin() + i); free(p); return; } }
    }
    uint32_t addr_of(const void *p) override { return (uint32_t)(uintptr_t)p; }
    void sync_code(void *, uint32_t) override { }
    bool has_capability(const char *) override { return false; }
    const char *core_name() override { return "host"; }
    int call_register(const Entry &, const LibApi *, LibRecord *) override { return 0; }
    int call_main(const Entry &, const LibApi *api, AppCtx *ctx) override { return app_main(api, ctx); }
};

struct ClockIo : FakeIo {
    uint32_t now_ms() override
    {
        using namespace std::chrono;
        return (uint32_t)duration_cast<milliseconds>(steady_clock::now().time_since_epoch()).count();
    }
};
static std::string g_note;
static int g_ended;
static void env_note(const char *t, bool) { g_note = t; }
static void env_ended(const char *) { g_ended++; }
static void env_action(const char *, int) { }

static std::string g_seen;                                   // every page that was up
// runs the application to its end: the pages' questions get the keys of `keys`, one per question
static bool run(const char *keys)
{
    std::string last;
    const int ended = g_ended;
    for (int i = 0; i < 5000; i++) {
        hostapps_service(true);
        HcPage pg;
        if (hostapps_page(&pg)) {
            std::string s = pg.title;
            for (int k = 0; k < HC_PAGE_LINES; k++) { if (pg.line[k][0]) { s += "|"; s += pg.line[k]; } }
            if (pg.bar < 0 && s != last) {
                last = s;
                g_seen += s + "\n";
                hostapps_key(*keys ? (*keys == '\r' ? KEY_RETURN : *keys) : KEY_RETURN);
                if (*keys) { keys++; }
            }
        }
        if (g_ended != ended && !hostapps_apphost()->busy()) { return true; }
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
    }
    return false;
}

int main(int argc, char **argv)
{
    setvbuf(stdout, 0, _IONBF, 0);
    CHECK(argc == 2);
    std::string dir = argv[1];
    Bytes u1 = slurp(dir + "/unzip.u2a"), zip = slurp(dir + "/t.zip");
    CHECK(u1.size() > 100 && zip.size() > 100);
    std::vector<std::string> names;
    {
        std::ifstream m((dir + "/manifest.txt").c_str());
        std::string l;
        while (std::getline(m, l)) { if (!l.empty()) names.push_back(l); }
    }
    CHECK(names.size() >= 5);
    FakeFs fs;
    fs.put("/sd/cores/apps/unzip.u2a", u1);
    fs.put("/sd/games/t.zip", zip);
    Host host;
    HostOs os;
    ClockIo io;
    static SvcNet net;
    static OpRegistry ops;
    hostops_ctx()->ops = &ops;
    HostAppsEnv env = { &fs, &host, &os, &io, &net, 0, 0, env_note, env_ended, env_action, 0 };
    hostapps_init(env);

    char labels[120];
    hc_file_labels("/sd/games/t.zip", labels, sizeof(labels));
    CHECK_STR(labels, "Unzip to folder / Unzip here / Extract one file");

    // "Unzip to folder": the first of the three
    CHECK(hostapps_browse("/sd/games/t.zip"));
    CHECK(run("\r"));
    CHECK(g_seen.find("Unzip to folder") != std::string::npos && g_seen.find("Extracted ") != std::string::npos);
    int ok_files = 0;
    for (size_t i = 0; i < names.size(); i++) {
        Bytes want = slurp(dir + "/files/" + names[i]);
        std::string path = "/sd/games/t/" + names[i];
        if (path.size() >= 256) { CHECK(fs.files.find(lowered(path)) == fs.files.end()); continue; }
        std::map<std::string, Bytes>::iterator f = fs.files.find(lowered(path));
        CHECK(f != fs.files.end());
        if (f != fs.files.end()) { CHECK(f->second == want); ok_files++; }
    }
    CHECK(ok_files >= 4);
    CHECK(fs.files.find("/sd/games/t.zip") != fs.files.end());       // the zip stays
    CHECK_EQ(fs.open_files, 0);
    const size_t live = host.live.size();

    // "Unzip here": the second (the choice moves with DOWN)
    CHECK(hostapps_browse("/sd/games/t.zip"));
    CHECK(hostapps_key(KEY_DOWN));
    CHECK(run("\r"));
    CHECK(fs.files.find(lowered("/sd/games/" + names[0])) != fs.files.end());
    CHECK_EQ(host.live.size(), live);                                // the application came and went, nothing stays in the heap

    hostapps_reset();
    os.join_all();
    DONE("test_hostzip");
}
