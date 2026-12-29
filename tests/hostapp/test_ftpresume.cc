// T367: the FTP server resumes an interrupted transfer. ftpd.cc itself (the copy given by -I, host-app's or vendor/gideon's) runs against a fake file system
// (the vfs_* calls) and fake sockets: one session is a script of control commands, every PASV takes the next data script (what the client sends, and where the
// connection breaks) and the server's answers and the file contents are compared byte by byte.
// -DVENDOR_VFS: the build of vendor/gideon (vfs_close without a result); the close check of T352 F4 is then not run.
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <stdint.h>
#include <string>
#include <vector>
#include <map>
#include <deque>
#include <functional>
#include <mutex>
#include <thread>
#include <atomic>
#include <unistd.h>
#include "ftpd.h"
#include "network_config.h"
#include "rtc.h"
#include "init_function.h"

NetworkConfig networkConfig;
Rtc rtc;
InitFunction::InitFunction(const char *, initFunction_t, void *, void *, int) { }
InitFunction::~InitFunction() { }
const char *getProductString() { return "test"; }

extern "C" int _my_vnprintf(void (*putc)(char c, void **param), void **param, size_t maxlen, const char *fmt, va_list ap)
{
    char tmp[700];
    int n = vsnprintf(tmp, sizeof(tmp), fmt, ap);
    for (int i = 0; i < n && (size_t)i < maxlen; i++) {
        putc(tmp[i], param);
    }
    return n;
}

static int g_fail = 0, g_checks = 0;
#define CHECK(c, ...) do { g_checks++; if (!(c)) { g_fail++; printf("FAIL %s:%d: ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

typedef std::vector<uint8_t> Bytes;

// ---- the fake file system
struct FFile { Bytes data; uint64_t virt = 0; bool is_virtual = false; };
static std::map<std::string, FFile> g_fs;
static int g_open_files;
static bool g_extended;                 // a seek that went beyond the end of a file opened for writing (FatFs makes the file longer then)
static uint64_t g_last_seek;
static int g_seek_calls;
// faults
static int64_t g_write_fail_after;      // bytes taken, then vfs_write returns -1; -1 = never
static int64_t g_medium_room;           // bytes the medium takes over all, then vfs_write returns a short count; -1 = unlimited
static bool g_sync_fail, g_close_fail, g_truncate_fail, g_seek_fail, g_stat_fail, g_open_fail;
static std::string g_ops;               // t: truncate, s: sync, w: write, in the order they came
static std::string g_folder;            // a folder of this name is there: it cannot be opened as a file
static std::string g_elsewhere;         // the host's copy: a file something else on the machine has open for writing
static int64_t g_written_total;

struct FH { FFile *f; uint64_t pos; bool wr; };

// two sessions at once: the critical sections are a lock, and time runs 50 times faster
static std::recursive_mutex g_crit;
void ftp_test_critical(bool enter) { if (enter) g_crit.lock(); else g_crit.unlock(); }
void vTaskDelay(TickType_t ms) { usleep(ms * 20); }

vfs_t *vfs_openfs() { vfs_t *v = new vfs_t; v->path = 0; v->open_file = 0; return v; }
void vfs_closefs(vfs_t *v) { delete v; }
vfs_file_t *vfs_open(vfs_t *fs, const char *name, const char *flags)
{
    if (fs->open_file) {
        return NULL;                    // the real one: one open file per session
    }
    std::string n = name;
    if (g_open_fail || n == g_folder || (flags[0] == 'r' && !g_fs.count(n))) {
        return NULL;
    }
    if (flags[0] == 'w') {
        g_fs[n] = FFile();
    } else if (flags[0] == 'a' && !g_fs.count(n)) {
        g_fs[n] = FFile();
    }
    FH *h = new FH;
    h->f = &g_fs[n];
    h->pos = 0;
    h->wr = flags[0] != 'r' || flags[1] == '+';
    vfs_file_t *f = new vfs_file_t;
    f->file = h;
    f->parent_fs = fs;
    f->eof = 0;
    fs->open_file = f;
    g_open_files++;
    return f;
}
#ifdef VENDOR_VFS
void
#else
int
#endif
vfs_close(vfs_file_t *file)
{
    file->parent_fs->open_file = NULL;
    delete (FH *)file->file;
    delete file;
    g_open_files--;
#ifndef VENDOR_VFS
    return g_close_fail ? -1 : 0;
#endif
}
int vfs_read(void *buffer, int chunks, int chunk_len, vfs_file_t *file)
{
    FH *h = (FH *)file->file;
    uint64_t len = (uint64_t)chunks * chunk_len;
    uint64_t size = h->f->is_virtual ? h->f->virt : h->f->data.size();
    if (h->pos >= size) {
        file->eof = 1;
        return 0;
    }
    uint64_t k = size - h->pos < len ? size - h->pos : len;
    if (h->f->is_virtual) {
        memset(buffer, 0, k);
    } else {
        memcpy(buffer, &h->f->data[h->pos], k);
    }
    h->pos += k;
    return (int)k;
}
int vfs_write(const void *buffer, int chunks, int chunk_len, vfs_file_t *file)
{
    FH *h = (FH *)file->file;
    int64_t len = (int64_t)chunks * chunk_len;
    g_ops += 'w';
    if (g_write_fail_after >= 0 && g_written_total + len > g_write_fail_after) {
        int64_t ok = g_write_fail_after - g_written_total;
        if (ok > 0) {
            if (h->pos + ok > h->f->data.size()) h->f->data.resize(h->pos + ok);
            memcpy(&h->f->data[h->pos], buffer, ok);
            h->pos += ok;
            g_written_total += ok;
        }
        return -1;
    }
    if (g_medium_room >= 0 && g_written_total + len > g_medium_room) {
        int64_t ok = g_medium_room - g_written_total;
        if (ok > 0) {
            if (h->pos + ok > h->f->data.size()) h->f->data.resize(h->pos + ok);
            memcpy(&h->f->data[h->pos], buffer, ok);
            h->pos += ok;
            g_written_total += ok;
        }
        return (int)ok;                 // FatFs on a full volume: no error, fewer bytes
    }
    if (h->pos + len > h->f->data.size()) h->f->data.resize(h->pos + len);
    memcpy(&h->f->data[h->pos], buffer, len);
    h->pos += len;
    g_written_total += len;
    return (int)len;
}
int vfs_eof(vfs_file_t *file) { return file->eof; }
int vfs_seek(vfs_file_t *file, uint64_t pos)
{
    FH *h = (FH *)file->file;
    g_seek_calls++;
    g_last_seek = pos;
    if (g_seek_fail) {
        return -1;
    }
    uint64_t size = h->f->is_virtual ? h->f->virt : h->f->data.size();
    if (pos > size) {
        if (h->wr) {
            g_extended = true;
            h->f->data.resize(pos);
        } else {
            pos = size;
        }
    }
    h->pos = pos;
    file->eof = 0;
    return 0;
}
int vfs_sync(vfs_file_t *) { g_ops += 's'; return g_sync_fail ? -1 : 0; }
uint64_t vfs_size(vfs_file_t *file) { FH *h = (FH *)file->file; return h->f->is_virtual ? h->f->virt : h->f->data.size(); }
char *vfs_fullpath(vfs_t *, const char *name) { return strdup((std::string("/") + name).c_str()); }
#ifndef VENDOR_VFS
int vfs_open_elsewhere(vfs_t *, const char *name) { return !g_elsewhere.empty() && g_elsewhere == name; }
#endif
int vfs_truncate(vfs_file_t *file)
{
    FH *h = (FH *)file->file;
    g_ops += 't';
    if (g_truncate_fail) {
        return -1;
    }
    if (h->pos < h->f->data.size()) {
        h->f->data.resize(h->pos);
    }
    return 0;
}
static int g_list;                      // a LIST: 0 no folder, 1 an empty one, 2 one that could not be read to its end
vfs_dir_t *vfs_opendir(vfs_t *, const char *, into_mode_t)
{
    if (!g_list) return NULL;
    vfs_dir_t *d = new vfs_dir_t();
#ifndef VENDOR_VFS
    d->cut = g_list == 2;
#endif
    return d;
}
void vfs_closedir(vfs_dir_t *d) { delete d; }
vfs_dirent_t *vfs_readdir(vfs_dir_t *) { return NULL; }
int vfs_stat_dirent(vfs_dirent_t *, vfs_stat_t *) { return -1; }
int vfs_stat(vfs_t *, const char *name, vfs_stat_t *st)
{
    if (!g_stat_fail && !g_folder.empty() && g_folder == name) {
        memset(st, 0, sizeof(*st));
        st->st_mode = 1;
        snprintf(st->name, sizeof(st->name), "%s", name);
        return 0;
    }
    auto it = g_fs.find(name);
    if (g_stat_fail || it == g_fs.end()) {
        return -1;
    }
    memset(st, 0, sizeof(*st));
    st->st_size = it->second.is_virtual ? it->second.virt : it->second.data.size();
    st->st_mode = 2;
    st->year = 2026; st->month = 12; st->day = 26;
    snprintf(st->name, sizeof(st->name), "%s", name);
    return 0;
}
int vfs_chdir(vfs_t *, const char *) { return 0; }
char *vfs_getcwd(vfs_t *, void *, int) { return strdup("/"); }
int vfs_rename(vfs_t *, const char *a, const char *b) { if (!g_fs.count(a) || g_fs.count(b)) return -1; g_fs[b] = g_fs[a]; g_fs.erase(a); return 0; }
int vfs_mkdir(vfs_t *, const char *, int) { return -1; }
int vfs_rmdir(vfs_t *, const char *) { return -1; }
int vfs_remove(vfs_t *, const char *name) { return g_fs.erase(name) ? 0 : -1; }

// ---- the fake sockets
struct Sock {
    bool control = false, open = true;
    Bytes in;
    size_t inpos = 0;
    size_t chunk = 1 << 30;             // bytes one recv gives at most
    bool break_after_in = false;        // when in is used up: an error (the client is gone) instead of the end of the data
    Bytes out;
    int64_t out_limit = -1;             // bytes send takes, then it fails; -1 = all
    std::function<void()> hook;         // runs once, before the bytes from hook_at on are given
    size_t hook_at = 0;
    bool stall = false;                 // break_after_in in real (fast) time: the client is gone and says nothing
    int slow_ms = 0;                    // before every piece of the data
    std::atomic<int> polls{0};          // how often a stalled recv timed out
};
struct DataScript { Bytes in; size_t chunk; bool brk; int64_t out_limit; std::function<void()> hook; size_t hook_at; bool stall; int slow_ms; };
static bool g_control_gone;             // the client closed its control connection behind its last command
static std::vector<Sock *> g_socks;
static std::deque<DataScript> g_scripts;
static std::vector<Sock *> g_data;      // the data connections of the run, in order

int socket(int, int, int) { Sock *s = new Sock; g_socks.push_back(s); return (int)g_socks.size() - 1; }
int bind(int, const struct sockaddr *, socklen_t) { return 0; }
int listen(int, int) { return 0; }
int accept(int, struct sockaddr *, socklen_t *)
{
    if (g_scripts.empty()) {
        errno = EAGAIN;
        return -1;
    }
    DataScript d = g_scripts.front();
    g_scripts.pop_front();
    Sock *s = new Sock;
    s->in = d.in; s->chunk = d.chunk; s->break_after_in = d.brk; s->out_limit = d.out_limit;
    s->hook = d.hook; s->hook_at = d.hook_at; s->stall = d.stall; s->slow_ms = d.slow_ms;
    g_socks.push_back(s);
    g_data.push_back(s);
    return (int)g_socks.size() - 1;
}
int connect(int, const struct sockaddr *, socklen_t) { return -1; }
ssize_t send(int fd, const void *buf, size_t len, int)
{
    Sock *s = g_socks[fd];
    if (s->out_limit >= 0 && (int64_t)(s->out.size() + len) > s->out_limit) {
        size_t ok = s->out_limit > (int64_t)s->out.size() ? s->out_limit - s->out.size() : 0;
        s->out.insert(s->out.end(), (const uint8_t *)buf, (const uint8_t *)buf + ok);
        return ok ? (ssize_t)ok : -1;
    }
    s->out.insert(s->out.end(), (const uint8_t *)buf, (const uint8_t *)buf + len);
    return (ssize_t)len;
}
ssize_t recv(int fd, void *buf, size_t len, int flags)
{
    Sock *s = g_socks[fd];
    if (s->hook && s->inpos >= s->hook_at) {
        std::function<void()> h = s->hook;
        s->hook = nullptr;
        h();
    }
    if (s->inpos >= s->in.size()) {
        if (s->control && (flags & MSG_PEEK) && !g_control_gone) {
            errno = EAGAIN;
            return -1;
        }
        if (s->stall) {
            s->polls++;
            vTaskDelay(500);
        }
        if (s->break_after_in) {
            errno = EAGAIN;
            return -1;
        }
        return 0;
    }
    size_t k = s->in.size() - s->inpos;
    if (k > len) k = len;
    if (k > s->chunk) k = s->chunk;
    if (s->slow_ms) {
        vTaskDelay(s->slow_ms);
    }
    memcpy(buf, &s->in[s->inpos], k);
    if (!(flags & MSG_PEEK)) {
        s->inpos += k;
    }
    return (ssize_t)k;
}
int setsockopt(int, int, int, const void *, socklen_t) { return 0; }
int getsockname(int, struct sockaddr *a, socklen_t *) { a->sa_data[2] = 10; a->sa_data[3] = 0; a->sa_data[4] = 0; a->sa_data[5] = 1; return 0; }
int shutdown(int, int) { return 0; }
int closesocket(int fd) { g_socks[fd]->open = false; return 0; }

// ---- running a session
static const uint32_t IP_A = 0x0100000a, IP_B = 0x0200000a;
// open_files: how many files other sessions hold when this one ends (-1: not looked at)
static std::string run(const std::vector<std::string> &cmds, std::vector<DataScript> data, uint32_t ip = IP_A, int open_files = 0)
{
    Sock *c = new Sock;
    c->control = true;
    for (const std::string &l : cmds) {
        c->in.insert(c->in.end(), l.begin(), l.end());
        c->in.push_back('\r');
        c->in.push_back('\n');
    }
    g_socks.push_back(c);
    int fd = (int)g_socks.size() - 1;
    g_scripts.clear();
    g_data.clear();
    for (const DataScript &d : data) g_scripts.push_back(d);
    FTPDaemonThread *t = new FTPDaemonThread(fd, ip, 1234);
    t->handle_connection();
    delete t;
    CHECK(open_files < 0 || g_open_files == open_files, "a file was left open after the session");
    return std::string(c->out.begin(), c->out.end());
}
static DataScript up(const Bytes &b, bool brk = false, size_t chunk = 1500) { return DataScript{ b, chunk, brk, -1, nullptr, 0, false, 0 }; }
static DataScript down(int64_t limit = -1) { return DataScript{ Bytes(), 1 << 30, false, limit, nullptr, 0, false, 0 }; }
static bool has(const std::string &s, const char *x) { return s.find(x) != std::string::npos; }
static std::vector<std::string> lines_of(const std::string &s)
{
    std::vector<std::string> v;
    size_t p = 0;
    while (p < s.size()) {
        size_t e = s.find("\r\n", p);
        if (e == std::string::npos) break;
        v.push_back(s.substr(p, e - p));
        p = e + 2;
    }
    return v;
}
// the answer to the n-th command after the login (the 220 greeting and USER, PASS take three lines); PASV answers one 227 line
static std::string last_line(const std::string &s) { std::vector<std::string> v = lines_of(s); return v.empty() ? "" : v.back(); }
static const std::vector<std::string> LOGIN = { "USER a", "PASS b" };
static std::vector<std::string> sess(std::vector<std::string> c) { std::vector<std::string> v = LOGIN; v.insert(v.end(), c.begin(), c.end()); return v; }
static Bytes pattern(size_t n, int seed)
{
    Bytes b(n);
    for (size_t i = 0; i < n; i++) b[i] = (uint8_t)((i * 131 + seed * 17 + (i >> 8) * 7) & 0xFF);
    return b;
}
static Bytes sub(const Bytes &b, size_t from, size_t to) { return Bytes(b.begin() + from, b.begin() + to); }
static void reset()
{
    g_fs.clear();
    g_write_fail_after = -1; g_medium_room = -1; g_written_total = 0;
    g_sync_fail = g_close_fail = g_truncate_fail = g_seek_fail = g_stat_fail = g_open_fail = g_control_gone = false;
    g_ops.clear(); g_elsewhere.clear(); g_data.clear();
    g_extended = false; g_seek_calls = 0; g_last_seek = 0;
}

int main()
{
    g_socks.reserve(100000);                    // two sessions run at once below: the list does not move
    ConfigStore store;
    networkConfig.cfg = &store;
    const size_t BUF = FTPD_DATA_BUFFER_SIZE;
    const size_t L = 3 * BUF + 1234;           // 25810 bytes: three full buffers and a rest
    const Bytes payload = pattern(L, 1);

    // FEAT: REST STREAM and SIZE offered
    {
        reset();
        std::string r = run(sess({ "FEAT" }), {});
        CHECK(has(r, "\r\n REST STREAM\r\n"), "FEAT lacks REST STREAM: %s", r.c_str());
        CHECK(has(r, "\r\n SIZE\r\n"), "FEAT lacks SIZE");
        CHECK(has(r, "\r\n MLSD\r\n REST STREAM\r\n SIZE\r\n211 End"), "FEAT changed beyond the two lines");
    }

    // S1: an upload breaks off at p, SIZE says p, REST p + STOR delivers the rest, the file equals the payload
    {
        size_t pos[] = { 0, 1, BUF - 1, BUF, BUF + 1, 2 * BUF, L - BUF, L - 1 };
        for (size_t p : pos) {
            reset();
            std::string r = run(sess({ "PASV", "STOR f" }), { up(sub(payload, 0, p), true) });
            CHECK(has(last_line(r).c_str(), "426"), "p=%zu: a broken upload is answered %s", p, last_line(r).c_str());
            if (p == 0) {
                CHECK(!g_fs.count("f"), "p=0: nothing arrived, no file");
            } else {
                CHECK(g_fs.count("f") && g_fs["f"].data.size() == p, "p=%zu: the part that arrived stays (size %zu)", p, g_fs.count("f") ? g_fs["f"].data.size() : 0);
                CHECK(g_fs["f"].data == sub(payload, 0, p), "p=%zu: the part differs", p);
            }
            std::vector<std::string> c = { "SIZE f" };
            r = run(sess(c), {});
            std::string want = p ? "213 " + std::to_string(p) : "550 Requested action not taken.";
            CHECK(last_line(r) == want, "p=%zu: SIZE says %s", p, last_line(r).c_str());
            r = run(sess({ "PASV", "REST " + std::to_string(p), "STOR f" }), { up(sub(payload, p, L)) });
            CHECK(has(r, ("350 Restarting at " + std::to_string(p) + ".").c_str()), "p=%zu: REST answer: %s", p, r.c_str());
            CHECK(last_line(r).compare(0, 3, "226") == 0, "p=%zu: resume answered %s", p, last_line(r).c_str());
            CHECK(g_fs["f"].data == payload, "p=%zu: the resumed file differs from the payload (size %zu)", p, g_fs["f"].data.size());
            CHECK(!g_extended, "p=%zu: the file was made longer by a seek", p);
        }
    }

    // S2: a download breaks off at p, REST p + RETR delivers the rest; REST at the size gives an empty 226
    {
        size_t pos[] = { 0, 1, BUF - 1, BUF, BUF + 1, 2 * BUF, L - BUF, L - 1, L };
        for (size_t p : pos) {
            reset();
            g_fs["f"].data = payload;
            std::string r = run(sess({ "PASV", "RETR f" }), { down(p) });
            Bytes first = g_data[0]->out;
            if (p < L) {
                CHECK(has(last_line(r).c_str(), "426"), "p=%zu: a broken download is answered %s", p, last_line(r).c_str());
            }
            CHECK(first.size() == p && first == sub(payload, 0, p), "p=%zu: the part the client got differs", p);
            r = run(sess({ "PASV", "REST " + std::to_string(p), "RETR f" }), { down() });
            CHECK(last_line(r).compare(0, 3, "226") == 0, "p=%zu: resumed download answered %s", p, last_line(r).c_str());
            CHECK(has(r, ("(" + std::to_string(L - p) + " bytes)").c_str()), "p=%zu: 150 names the bytes still to come: %s", p, r.c_str());
            Bytes all = first;
            all.insert(all.end(), g_data[0]->out.begin(), g_data[0]->out.end());
            CHECK(all == payload, "p=%zu: first part + resumed part differ from the file (%zu bytes)", p, all.size());
            CHECK(g_fs["f"].data == payload, "p=%zu: the download changed the file", p);
        }
    }

    // S3: a position beyond the size is refused, nothing changes and no data connection is used
    {
        reset();
        g_fs["f"].data = payload;
        std::string r = run(sess({ "PASV", "REST " + std::to_string(L + 1), "STOR f" }), { up(Bytes(10, 7)) });
        CHECK(last_line(r).compare(0, 3, "554") == 0 && has(r, "the file has"), "STOR beyond the size: %s", last_line(r).c_str());
        CHECK(g_fs["f"].data == payload, "STOR beyond the size changed the file");
        CHECK(g_scripts.size() == 1, "STOR beyond the size took the data connection");
        r = run(sess({ "PASV", "REST " + std::to_string(L + 1), "RETR f" }), { down() });
        CHECK(last_line(r).compare(0, 3, "554") == 0, "RETR beyond the size: %s", last_line(r).c_str());
        CHECK(g_scripts.size() == 1, "RETR beyond the size took the data connection");
        r = run(sess({ "PASV", "REST 5", "STOR missing" }), { up(Bytes(10, 7)) });
        CHECK(last_line(r).compare(0, 3, "554") == 0 && has(r, "no such file"), "STOR with REST on a missing file: %s", last_line(r).c_str());
        CHECK(!g_fs.count("missing"), "STOR with REST on a missing file made the file");
        r = run(sess({ "PASV", "REST 5", "RETR missing" }), { down() });
        CHECK(last_line(r).compare(0, 3, "550") == 0, "RETR missing: %s", last_line(r).c_str());
        // at the size exactly: allowed, the upload continues at the end
        r = run(sess({ "PASV", "REST " + std::to_string(L), "STOR f" }), { up(Bytes(5, 9)) });
        CHECK(last_line(r).compare(0, 3, "226") == 0 && g_fs["f"].data.size() == L + 5, "STOR at the size: %s size %zu", last_line(r).c_str(), g_fs["f"].data.size());
    }

    // REST: syntax
    {
        reset();
        const char *bad[] = { "REST", "REST abc", "REST -1", "REST 1x", "REST 18446744073709551616", "REST 99999999999999999999" };
        for (const char *b : bad) {
            std::string r = run(sess({ b }), {});
            CHECK(last_line(r).compare(0, 3, "501") == 0, "'%s' answered %s", b, last_line(r).c_str());
        }
        std::string r = run(sess({ "REST 18446744073709551615" }), {});
        CHECK(last_line(r).compare(0, 3, "350") == 0 && has(r, "18446744073709551615"), "largest position: %s", last_line(r).c_str());
        r = run({ "REST 5", "USER a", "PASS b" }, {});
        CHECK(has(r, "530"), "REST before the login: %s", r.c_str());
    }

    // S4: REST holds for the next command only
    {
        reset();
        g_fs["f"].data = pattern(100, 3);
        Bytes nw = pattern(30, 4);
        std::string r = run(sess({ "REST 40", "NOOP", "PASV", "STOR f" }), { up(nw) });
        CHECK(g_fs["f"].data == nw, "REST, NOOP, STOR: the file was not made new (size %zu)", g_fs["f"].data.size());
        reset();
        g_fs["f"].data = pattern(100, 3);
        r = run(sess({ "PASV", "REST 40", "STOR f", "PASV", "STOR f" }), { up(nw), up(nw) });
        CHECK(g_fs["f"].data == nw, "the second STOR after one REST continued at 40 (size %zu)", g_fs["f"].data.size());
        reset();
        g_fs["f"].data = payload;
        r = run(sess({ "PASV", "REST 40", "RETR f", "PASV", "RETR f" }), { down(), down() });
        CHECK(g_data[0]->out == sub(payload, 40, L) && g_data[1]->out == payload, "REST held for a second RETR: %zu / %zu bytes", g_data[0]->out.size(), g_data[1]->out.size());
        reset();
        g_fs["f"].data = payload;
        r = run(sess({ "REST 40", "PASV", "RETR f" }), { down() });
        CHECK(g_data[0]->out == sub(payload, 40, L), "REST, PASV, RETR: REST was lost over PASV");
        r = run(sess({ "REST 40", "TYPE I", "PASV", "TYPE I", "RETR f" }), { down() });
        CHECK(g_data[0]->out == sub(payload, 40, L), "REST, TYPE, PASV, TYPE, RETR: REST was lost");
        r = run(sess({ "REST 40", "PASV", "NOOP", "RETR f" }), { down() });
        CHECK(g_data[0]->out == payload, "REST, PASV, NOOP, RETR: NOOP did not cancel REST");
        r = run(sess({ "REST 40", "REST 50", "PASV", "RETR f" }), { down() });
        CHECK(g_data[0]->out == sub(payload, 50, L), "REST, REST, PASV, RETR: the last REST counts");
        r = run(sess({ "REST 40", "PASV", "SIZE f", "RETR f" }), { down() });
        CHECK(g_data[0]->out == payload, "REST, PASV, SIZE, RETR: SIZE did not cancel REST");
        g_fs["g"].data = pattern(100, 3);
        r = run(sess({ "REST 40", "PASV", "STOR g" }), { up(pattern(10, 8)) });
        CHECK(g_fs["g"].data.size() == 50, "REST, PASV, STOR: size %zu (50 wanted)", g_fs["g"].data.size());
        r = run(sess({ "PASV", "REST 40", "REST 50", "RETR f" }), { down() });
        CHECK(g_data[0]->out == sub(payload, 50, L), "REST 40, REST 50, RETR: the last REST counts, got %zu bytes", g_data[0]->out.size());
    }

    // S5: APPE on a missing and an existing file
    {
        reset();
        Bytes a = pattern(5000, 5), b = pattern(7000, 6);
        std::string r = run(sess({ "PASV", "APPE n" }), { up(a) });
        CHECK(last_line(r).compare(0, 3, "226") == 0 && g_fs["n"].data == a, "APPE on a missing file: %s size %zu", last_line(r).c_str(), g_fs["n"].data.size());
        r = run(sess({ "PASV", "APPE n" }), { up(b) });
        Bytes ab = a;
        ab.insert(ab.end(), b.begin(), b.end());
        CHECK(last_line(r).compare(0, 3, "226") == 0 && g_fs["n"].data == ab, "APPE on an existing file: size %zu", g_fs["n"].data.size());
        r = run(sess({ "PASV", "APPE n" }), { up(Bytes()) });
        CHECK(last_line(r).compare(0, 3, "226") == 0 && g_fs["n"].data == ab, "APPE of no bytes changed the file");
        r = run(sess({ "PASV", "APPE n" }), { up(sub(b, 0, 100), true) });
        ab.insert(ab.end(), b.begin(), b.begin() + 100);
        CHECK(has(last_line(r).c_str(), "426") && g_fs["n"].data == ab, "APPE broken: part stays, size %zu", g_fs["n"].data.size());
        r = run(sess({ "PASV", "REST 3", "APPE n" }), { up(a) });
        CHECK(last_line(r).compare(0, 3, "503") == 0 && g_fs["n"].data == ab, "APPE after REST: %s", last_line(r).c_str());
        r = run({ "APPE n", "USER a", "PASV" }, {});
        CHECK(has(r, "530"), "APPE before the login");
    }

    // S6: STOR after REST n keeps the first n bytes, receives, and cuts the longer old tail
    {
        reset();
        g_fs["f"].data = pattern(100, 3);
        Bytes old = g_fs["f"].data, nw = pattern(10, 8);
        std::string r = run(sess({ "PASV", "REST 40", "STOR f" }), { up(nw) });
        Bytes want = sub(old, 0, 40);
        want.insert(want.end(), nw.begin(), nw.end());
        CHECK(last_line(r).compare(0, 3, "226") == 0 && g_fs["f"].data == want, "REST 40 STOR 10 bytes: size %zu (50 wanted)", g_fs["f"].data.size());
        reset();
        g_fs["f"].data = old;
        r = run(sess({ "PASV", "REST 40", "STOR f" }), { up(nw, true) });
        CHECK(has(last_line(r).c_str(), "426") && g_fs["f"].data == want, "REST 40 STOR broken after 10 bytes: size %zu (50 wanted)", g_fs["f"].data.size());
        reset();
        g_fs["f"].data = old;
        r = run(sess({ "PASV", "REST 40", "STOR f" }), { up(Bytes()) });
        CHECK(last_line(r).compare(0, 3, "226") == 0 && g_fs["f"].data == sub(old, 0, 40), "REST 40 STOR of no bytes: size %zu (40 wanted)", g_fs["f"].data.size());
        reset();
        g_fs["f"].data = old;
        r = run(sess({ "PASV", "REST 0", "STOR f" }), { up(nw) });
        CHECK(g_fs["f"].data == nw, "REST 0 STOR is a plain STOR");
        reset();
        g_fs["f"].data = old;
        r = run(sess({ "PASV", "STOR f" }), { up(nw) });
        CHECK(g_fs["f"].data == nw, "plain STOR makes the file new");
        r = run(sess({ "PASV", "STOR e" }), { up(Bytes()) });
        CHECK(last_line(r).compare(0, 3, "226") == 0 && g_fs.count("e") && g_fs["e"].data.empty(), "STOR of no bytes makes an empty file");
        r = run(sess({ "PASV", "STOR f" }), { up(Bytes()) });
        CHECK(g_fs["f"].data.empty(), "STOR of no bytes empties an old file");
        reset();
        g_fs["f"].data = old;
        r = run(sess({ "PASV", "STOR f" }), { up(Bytes(), true) });
        CHECK(has(last_line(r).c_str(), "426") && g_fs["f"].data == old, "a plain STOR that broke before the first byte leaves the old file");
    }

    // S7: failures are answered as errors
    {
        reset();
        Bytes data = pattern(20000, 2);
        g_write_fail_after = 9000;
        std::string r = run(sess({ "PASV", "STOR f" }), { up(data) });
        CHECK(last_line(r).compare(0, 3, "452") == 0, "a failed write answered %s", last_line(r).c_str());
        CHECK(g_fs["f"].data.size() == 9000 && g_fs["f"].data == sub(data, 0, 9000), "the part before the failed write stays (%zu)", g_fs["f"].data.size());
        reset();
        g_medium_room = 12345;
        r = run(sess({ "PASV", "STOR f" }), { up(data) });
        CHECK(last_line(r).compare(0, 3, "452") == 0, "a full medium answered %s", last_line(r).c_str());
        CHECK(g_fs["f"].data.size() == 12345, "a full medium: size %zu", g_fs["f"].data.size());
        reset();
        g_medium_room = 100;
        g_fs["f"].data = pattern(300, 1);
        r = run(sess({ "PASV", "REST 100", "STOR f" }), { up(data) });
        CHECK(last_line(r).compare(0, 3, "452") == 0, "a full medium on a resumed upload answered %s", last_line(r).c_str());
        reset();
        g_sync_fail = true;
        r = run(sess({ "PASV", "STOR f" }), { up(data) });
        CHECK(last_line(r).compare(0, 3, "452") == 0, "a failed sync answered %s", last_line(r).c_str());
        reset();
        g_sync_fail = true;
        r = run(sess({ "PASV", "STOR f" }), { up(Bytes(), true) });
        CHECK(has(last_line(r).c_str(), "426"), "a broken upload with a failed sync is still the 426 of the break");
#ifndef VENDOR_VFS
        reset();
        g_close_fail = true;
        r = run(sess({ "PASV", "STOR f" }), { up(data) });
        CHECK(last_line(r).compare(0, 3, "452") == 0, "a failed close answered %s", last_line(r).c_str());
#endif
        reset();
        g_fs["f"].data = pattern(300, 1);
        g_truncate_fail = true;
        r = run(sess({ "PASV", "REST 100", "STOR f" }), { up(data) });
        CHECK(last_line(r).compare(0, 3, "452") == 0 && g_fs["f"].data.size() == 300, "a failed truncate: %s size %zu (the file untouched)", last_line(r).c_str(), g_fs["f"].data.size());
        reset();
        g_fs["f"].data = payload;
        g_seek_fail = true;
        r = run(sess({ "PASV", "REST 100", "RETR f" }), { down() });
        CHECK(last_line(r).compare(0, 3, "550") == 0 && g_data.empty() && g_scripts.size() == 1, "a failed seek on RETR: %s", last_line(r).c_str());
        g_seek_fail = false;
        r = run(sess({ "PASV", "RETR f" }), { down() });
        CHECK(g_data[0]->out == payload, "the file opens again after a failed seek (the first session closed it)");
    }

    // SIZE and positions beyond 2 GiB and 4 GiB (the file system's own 64 bit sizes): the numbers go through without a 32 bit cut
    {
        reset();
        g_fs["b2"].is_virtual = true; g_fs["b2"].virt = 2147483649ull;
        g_fs["b5"].is_virtual = true; g_fs["b5"].virt = 5000000000ull;
        std::string r = run(sess({ "SIZE b2" }), {});
        CHECK(last_line(r) == "213 2147483649", "SIZE of 2 GiB + 1: %s", last_line(r).c_str());
        r = run(sess({ "SIZE b5" }), {});
        CHECK(last_line(r) == "213 5000000000", "SIZE of 5000000000: %s", last_line(r).c_str());
        r = run(sess({ "PASV", "REST 4294967296", "RETR b5" }), { down(0) });     // the connection breaks at once: no 700 MB in RAM
        CHECK(g_last_seek == 4294967296ull, "RETR seeks to %llu", (unsigned long long)g_last_seek);
        CHECK(has(r, "(705032704 bytes)"), "150 of a big resume: %s", r.c_str());
        r = run(sess({ "PASV", "REST 5000000001", "RETR b5" }), { down() });
        CHECK(last_line(r).compare(0, 3, "554") == 0, "REST beyond 5000000000: %s", last_line(r).c_str());
    }

    // ---- the review of 2026-12-26 (T367 §5, F1-F9)
    auto code = [](const std::string &r) { return last_line(r).substr(0, 3); };
    auto cat = [](Bytes a, const Bytes &b) { a.insert(a.end(), b.begin(), b.end()); return a; };

    // S12 (F1): APPE never empties a file: not when the file system cannot say whether it is there, not when it cannot open it; it continues at the size the opened file has
    {
        const Bytes old = pattern(5000, 5), nw = pattern(700, 6), other = pattern(300, 7);
        reset();
        g_fs["f"].data = old;
        g_stat_fail = true;
        std::string r = run(sess({ "PASV", "APPE f" }), { up(nw) });
        CHECK(code(r) == "226" && g_fs["f"].data == cat(old, nw), "APPE with a failing stat: %s size %zu", last_line(r).c_str(), g_fs["f"].data.size());
        reset();
        g_fs["f"].data = old;
        g_open_fail = true;
        r = run(sess({ "PASV", "APPE f" }), { up(nw) });
        CHECK(code(r) == "452" && g_fs["f"].data == old, "APPE with a failing open: %s size %zu", last_line(r).c_str(), g_fs["f"].data.size());
        reset();
        g_folder = "update_1.2.1";                     // #540: the core's folder has the name of the upload
        r = run(sess({ "PASV", "STOR update_1.2.1" }), { up(nw) });
        CHECK(last_line(r).compare(0, 32, "553 update_1.2.1 is a folder: a ") == 0 && !g_fs.count("update_1.2.1"), "STOR onto a folder: %s", last_line(r).c_str());
        g_folder.clear();
        reset();
        g_fs["f"].data = old;
        DataScript d = up(nw);
        d.hook = [&] { g_fs["f"].data = cat(g_fs["f"].data, other); };
        r = run(sess({ "PASV", "APPE f" }), { d });
        CHECK(code(r) == "226" && g_fs["f"].data == cat(cat(old, other), nw), "APPE after the file grew: size %zu", g_fs["f"].data.size());
    }

    // S13 (F2): one writer per file. Another client is refused at once, whatever it wants of the file; the upload that runs is whole
    {
        reset();
        g_fs["g"].data = pattern(10, 1);
        DataScript d = up(payload);
        d.hook_at = 9000;
        d.hook = [&] {
            std::string r = run(sess({ "PASV", "STOR F" }), { up(pattern(50, 9)) }, IP_B, 1);
            CHECK(code(r) == "450" && g_scripts.size() == 1, "a second STOR (other case) of an open upload: %s", last_line(r).c_str());
            r = run(sess({ "PASV", "REST 3", "STOR f" }), { up(pattern(50, 9)) }, IP_B, 1);
            CHECK(code(r) == "450", "REST and STOR of an open upload: %s", last_line(r).c_str());
            r = run(sess({ "PASV", "APPE f" }), { up(pattern(50, 9)) }, IP_B, 1);
            CHECK(code(r) == "450", "APPE of an open upload: %s", last_line(r).c_str());
            r = run(sess({ "DELE f" }), {}, IP_B, 1);
            CHECK(code(r) == "450" && g_fs.count("f"), "DELE of an open upload: %s", last_line(r).c_str());
            r = run(sess({ "RNFR f" }), {}, IP_B, 1);
            CHECK(code(r) == "450", "RNFR of an open upload: %s", last_line(r).c_str());
            r = run(sess({ "RNFR g", "RNTO f" }), {}, IP_B, 1);
            CHECK(code(r) == "450" && g_fs.count("g"), "RNTO onto an open upload: %s", last_line(r).c_str());
            r = run(sess({ "SIZE f" }), {}, IP_B, 1);
            CHECK(code(r) == "450", "SIZE of an open upload: %s", last_line(r).c_str());
            r = run(sess({ "PASV", "STOR h" }), { up(pattern(50, 9)) }, IP_B, 1);
            CHECK(code(r) == "226" && g_fs["h"].data == pattern(50, 9), "another file is not refused: %s", last_line(r).c_str());
        };
        std::string r = run(sess({ "PASV", "STOR f" }), { d });
        CHECK(code(r) == "226" && g_fs["f"].data == payload, "the upload under the refused ones: %s size %zu", last_line(r).c_str(), g_fs["f"].data.size());
        r = run(sess({ "RNFR f", "RNTO f2", "DELE g" }), {}, IP_B);
        CHECK(code(r) == "250" && g_fs["f2"].data == payload && !g_fs.count("g") && !g_fs.count("f"), "rename and delete after the upload: %s", last_line(r).c_str());
        r = run(sess({ "PASV", "STOR f2" }), { up(pattern(50, 9)) }, IP_B);
        CHECK(code(r) == "226", "the claim is gone with the upload: %s", last_line(r).c_str());
    }
    // the client that comes back: its dead upload ends early, SIZE and the resume wait for that and the file is whole. A living upload is not ended.
    for (int by_appe = 0; by_appe < 2; by_appe++) {
        reset();
        const size_t p = 9000;
        DataScript d = up(sub(payload, 0, p), true);
        d.stall = true;
        std::string ra;
        std::thread a([&] { ra = run(sess({ "PASV", "STOR f" }), { d }, IP_A, -1); });
        while (g_data.empty() || !g_data[0]->polls) usleep(200);
        Sock *dead = g_data[0];
        std::string r = run(sess({ "SIZE f" }), {}, IP_A, -1);
        CHECK(last_line(r) == "213 9000", "SIZE of the client that came back: %s", last_line(r).c_str());
        r = run(sess(by_appe ? std::vector<std::string>{ "PASV", "APPE f" } : std::vector<std::string>{ "REST 9000", "PASV", "STOR f" }), { up(sub(payload, p, L)) }, IP_A, -1);
        a.join();
        CHECK(code(r) == "226" && g_fs["f"].data == payload, "the resume after the reconnect: %s size %zu", last_line(r).c_str(), g_fs["f"].data.size());
        CHECK(code(ra) == "426" && dead->polls < 10, "the dead upload: %s after %d timeouts of 0.5 s (10 without the reconnect)", last_line(ra).c_str(), (int)dead->polls);
    }
    {
        reset();
        DataScript d = up(payload, false, 100);                    // 259 pieces, one every 200 ms
        d.slow_ms = 200;
        std::string ra;
        std::atomic<bool> done{false};
        std::thread a([&] { ra = run(sess({ "PASV", "STOR f" }), { d }, IP_A, -1); done = true; });
        while (g_data.empty() || g_data[0]->inpos < 500) usleep(200);
        std::string r = run(sess({ "PASV", "STOR f" }), { up(pattern(50, 9)) }, IP_A, -1);
        CHECK(code(r) == "450" && !done, "a second upload of the same client beside a living one: %s", last_line(r).c_str());
        a.join();
        CHECK(code(ra) == "226" && g_fs["f"].data == payload, "the living upload: %s size %zu", last_line(ra).c_str(), g_fs["f"].data.size());
    }
#ifndef VENDOR_VFS
    {
        reset();
        g_fs["f"].data = payload;
        g_elsewhere = "f";
        std::string r = run(sess({ "PASV", "STOR f", "DELE f", "SIZE f" }), { up(pattern(50, 9)) });
        std::vector<std::string> v = lines_of(r);
        CHECK(v.size() >= 3 && v[v.size() - 3].substr(0, 3) == "450" && v[v.size() - 2].substr(0, 3) == "450" && code(r) == "213" && g_fs["f"].data == payload,
              "a file something else on the machine writes: %s", r.c_str());
    }
#endif

    // S14 (F5): a command the server does not know leaves REST in force
    {
        reset();
        g_fs["f"].data = payload;
        std::string r = run(sess({ "REST 40", "EPSV", "PASV", "RETR f" }), { down() });
        CHECK(has(r, "502") && g_data[0]->out == sub(payload, 40, L), "REST, EPSV (502), PASV, RETR: %zu bytes", g_data[0]->out.size());
    }

    // S15 (F6): the client is gone before its first byte (both connections closed): nothing is emptied and nothing made
    {
        for (const char *rest : { "NOOP", "REST 40" }) {
            reset();
            g_fs["f"].data = payload;
            g_control_gone = true;
            std::string r = run(sess({ "PASV", rest, "STOR f" }), { up(Bytes()) });
            CHECK(code(r) == "426" && g_fs["f"].data == payload, "%s, STOR of a client that is gone: %s size %zu", rest, last_line(r).c_str(), g_fs["f"].data.size());
            r = run(sess({ "PASV", "STOR n" }), { up(Bytes()) });
            CHECK(code(r) == "426" && !g_fs.count("n"), "a new file of a client that is gone: %s", last_line(r).c_str());
        }
    }

    // S17 (F8, F9): the cut reaches the medium before the first new byte; the position is compared with the file as it is when it is opened
    {
        reset();
        g_fs["f"].data = pattern(300, 1);
        std::string r = run(sess({ "PASV", "REST 100", "STOR f" }), { up(pattern(50, 9)) });
        CHECK(code(r) == "226" && g_ops == "tsws", "truncate, sync, write, sync: '%s'", g_ops.c_str());
        reset();
        g_fs["f"].data = pattern(300, 1);
        g_sync_fail = true;
        r = run(sess({ "PASV", "REST 100", "STOR f" }), { up(pattern(50, 9)) });
        CHECK(code(r) == "452" && g_ops == "ts", "a failed sync after the cut: %s, '%s'", last_line(r).c_str(), g_ops.c_str());
        reset();
        g_fs["f"].data = pattern(300, 1);
        DataScript d = up(pattern(50, 9));
        d.hook = [&] { g_fs["f"].data.resize(60); };
        r = run(sess({ "PASV", "REST 100", "STOR f" }), { d });
        CHECK(code(r) == "452" && !g_extended && g_fs["f"].data == sub(pattern(300, 1), 0, 60), "the file became shorter than REST: %s size %zu", last_line(r).c_str(), g_fs["f"].data.size());
        reset();
        g_fs["f"].data = pattern(300, 1);
        d.hook = [&] { g_fs.erase("f"); };
        r = run(sess({ "PASV", "REST 100", "STOR f" }), { d });
        CHECK(code(r) == "452" && !g_fs.count("f"), "the file went away after REST: %s", last_line(r).c_str());
    }

#ifndef VENDOR_VFS
    // T358 review: a folder that could not be read to its end is no complete listing; a folder the board holds for itself is refused with 450, not with a guess
    {
        reset();
        g_list = 1;
        std::string r = run(sess({ "PASV", "LIST" }), { down() });
        CHECK(code(r) == "226", "a whole folder: %s", last_line(r).c_str());
        g_list = 2;
        for (const char *c : { "LIST", "NLST", "MLSD" }) {
            r = run(sess({ "PASV", c }), { down() });
            CHECK(code(r) == "451", "%s of a folder read in part: %s", c, last_line(r).c_str());
        }
        g_list = 0;
        g_elsewhere = "cores";
        r = run(sess({ "MKD cores" }), {});
        CHECK(code(r) == "450", "MKD of a folder that is moved: %s", last_line(r).c_str());
    }
#endif

    printf("%d checks, %d failed\n", g_checks, g_fail);
    printf(g_fail ? "FAIL test_ftpresume\n" : "PASS test_ftpresume\n");
    return g_fail ? 1 : 0;
}
