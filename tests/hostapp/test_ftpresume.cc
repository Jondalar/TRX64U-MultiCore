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
static bool g_sync_fail, g_close_fail, g_truncate_fail, g_seek_fail;
static int64_t g_written_total;

struct FH { FFile *f; uint64_t pos; bool wr; };

vfs_t *vfs_openfs() { vfs_t *v = new vfs_t; v->path = 0; v->open_file = 0; return v; }
void vfs_closefs(vfs_t *v) { delete v; }
vfs_file_t *vfs_open(vfs_t *fs, const char *name, const char *flags)
{
    if (fs->open_file) {
        return NULL;                    // the real one: one open file per session
    }
    std::string n = name;
    if (flags[0] == 'r' && !g_fs.count(n)) {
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
    h->wr = flags[0] != 'r';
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
int vfs_sync(vfs_file_t *) { return g_sync_fail ? -1 : 0; }
int vfs_truncate(vfs_file_t *file)
{
    FH *h = (FH *)file->file;
    if (g_truncate_fail) {
        return -1;
    }
    if (h->pos < h->f->data.size()) {
        h->f->data.resize(h->pos);
    }
    return 0;
}
vfs_dir_t *vfs_opendir(vfs_t *, const char *, into_mode_t) { return NULL; }
void vfs_closedir(vfs_dir_t *) { }
vfs_dirent_t *vfs_readdir(vfs_dir_t *) { return NULL; }
int vfs_stat_dirent(vfs_dirent_t *, vfs_stat_t *) { return -1; }
int vfs_stat(vfs_t *, const char *name, vfs_stat_t *st)
{
    auto it = g_fs.find(name);
    if (it == g_fs.end()) {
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
int vfs_rename(vfs_t *, const char *, const char *) { return -1; }
int vfs_mkdir(vfs_t *, const char *, int) { return -1; }
int vfs_rmdir(vfs_t *, const char *) { return -1; }
int vfs_remove(vfs_t *, const char *) { return -1; }

// ---- the fake sockets
struct Sock {
    bool control = false, open = true;
    Bytes in;
    size_t inpos = 0;
    size_t chunk = 1 << 30;             // bytes one recv gives at most
    bool break_after_in = false;        // when in is used up: an error (the client is gone) instead of the end of the data
    Bytes out;
    int64_t out_limit = -1;             // bytes send takes, then it fails; -1 = all
};
struct DataScript { Bytes in; size_t chunk; bool brk; int64_t out_limit; };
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
ssize_t recv(int fd, void *buf, size_t len, int)
{
    Sock *s = g_socks[fd];
    if (s->inpos >= s->in.size()) {
        if (s->break_after_in) {
            errno = EAGAIN;
            return -1;
        }
        return 0;
    }
    size_t k = s->in.size() - s->inpos;
    if (k > len) k = len;
    if (k > s->chunk) k = s->chunk;
    memcpy(buf, &s->in[s->inpos], k);
    s->inpos += k;
    return (ssize_t)k;
}
int setsockopt(int, int, int, const void *, socklen_t) { return 0; }
int getsockname(int, struct sockaddr *a, socklen_t *) { a->sa_data[2] = 10; a->sa_data[3] = 0; a->sa_data[4] = 0; a->sa_data[5] = 1; return 0; }
int shutdown(int, int) { return 0; }
int closesocket(int fd) { g_socks[fd]->open = false; return 0; }

// ---- running a session
static std::string g_replies;
static std::string run(const std::vector<std::string> &cmds, std::vector<DataScript> data)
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
    FTPDaemonThread *t = new FTPDaemonThread(fd, 0x0100000a, 1234);
    t->handle_connection();
    delete t;
    CHECK(g_open_files == 0, "a file was left open after the session");
    g_replies = std::string(c->out.begin(), c->out.end());
    return g_replies;
}
static DataScript up(const Bytes &b, bool brk = false, size_t chunk = 1500) { return DataScript{ b, chunk, brk, -1 }; }
static DataScript down(int64_t limit = -1) { return DataScript{ Bytes(), 1 << 30, false, limit }; }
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
    g_sync_fail = g_close_fail = g_truncate_fail = g_seek_fail = false;
    g_extended = false; g_seek_calls = 0; g_last_seek = 0;
}

int main()
{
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

    printf("%d checks, %d failed\n", g_checks, g_fail);
    printf(g_fail ? "FAIL test_ftpresume\n" : "PASS test_ftpresume\n");
    return g_fail ? 1 : 0;
}
