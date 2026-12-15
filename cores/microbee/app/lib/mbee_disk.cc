#include "mbee_disk.h"
#include "mbee_regs.h"
#include "engines.h"
#include <stdio.h>
#include <string.h>
#include <ctype.h>

namespace {

const uint16_t dirty_reg[2] = { MB_D0_DIRTY, MB_D1_DIRTY };
const uint16_t base_reg[2] = { MB_D0_BASE, MB_D1_BASE };
const uint16_t size_reg[2] = { MB_D0_SIZE, MB_D1_SIZE };
const int SLOT_TAPE = 2;                           // the mount slots: A, B, Tape

void wr32(CoreIo *io, uint16_t reg, uint32_t v)
{
    for (int k = 0; k < 4; k++) {
        io->wr(reg + k, (uint8_t)(v >> (8 * k)));
    }
}

void say(CoreCtx *c, const char *text)
{
    snprintf(c->notice, sizeof(c->notice), "%s", text);
    c->notice_pending = true;
}

char letter(int drive) { return (char)('A' + drive); }

bool ext_is(const char *path, const char *ext)
{
    size_t n = strlen(path), m = strlen(ext);
    if (n < m) {
        return false;
    }
    for (size_t i = 0; i < m; i++) {
        if (tolower((unsigned char)path[n - m + i]) != ext[i]) {
            return false;
        }
    }
    return true;
}

// The file, byte for byte, into the window at `at`, then 16 zero bytes (the core serves a line that starts inside the image whole). False when a read fails.
bool copy_in(CoreCtx *c, CoreFile *f, uint32_t size, uint32_t at, uint32_t room)
{
    static uint8_t chunk[32768];
    for (uint32_t o = 0; o < size; o += sizeof(chunk)) {
        uint32_t n = size - o < sizeof(chunk) ? size - o : (uint32_t)sizeof(chunk);
        if (!f->read(o, chunk, n)) {
            return false;
        }
        c->io->ddr_write(at + o, chunk, n);
    }
    if (size + 16 <= room) {
        memset(chunk, 0, 16);
        c->io->ddr_write(at + size, chunk, 16);
    }
    return true;
}

bool write_back(CoreCtx *c, MbeeDisk &disk, int drive)
{
    static uint8_t buf[MB_DIRTY_CHUNK];
    for (int n = 0; n < 64; n++) {
        if (!(disk.pending & (1ull << n))) {
            continue;
        }
        uint32_t off = (uint32_t)n * MB_DIRTY_CHUNK;
        if (off >= disk.size) {
            disk.pending &= ~(1ull << n);
            continue;
        }
        uint32_t len = disk.size - off < MB_DIRTY_CHUNK ? disk.size - off : MB_DIRTY_CHUNK;
        c->io->ddr_read(MB_W_DISK(drive) + off, buf, len);
        disk.unsynced = true;
        if (!disk.file->write(off, buf, len)) {
            return false;
        }
        disk.pending &= ~(1ull << n);
    }
    if (disk.file->sync()) {
        disk.unsynced = false;
        return true;
    }
    return false;
}

bool flush_drive(CoreCtx *c, MbeeDisk &disk, int drive)
{
    if (!disk.mounted || (!disk.pending && !disk.unsynced)) {
        return true;
    }
    MediaSaving saving(c, true);
    if (write_back(c, disk, drive)) {
        disk.err_told = false;
        return true;
    }
    if (!disk.err_told) {
        char t[120];
        snprintf(t, sizeof(t), "%c: could not be written to its file (medium read only or gone). The disk stays in memory.", letter(drive));
        say(c, t);
        disk.err_told = true;
    }
    return false;
}

void ctrl(CoreCtx *c, const MbeeMedia *s, uint8_t actions)
{
    c->io->wr(MB_DISK_CTRL, (uint8_t)(actions | (s->wp_bits << 4)));
}

}  // namespace

int mbd_mount(CoreCtx *c, MbeeMedia *s, int drive, const char *path, char *msg, int msglen)
{
    bool dsk = ext_is(path, ".dsk");
    if (!dsk && !ext_is(path, ".ss8") && !ext_is(path, ".ds8")) {
        snprintf(msg, msglen, "%s is not a disk image (.dsk, .ss8 or .ds8)", path);
        return 1;
    }
    CoreFile *f = c->fs->open(path, true);
    if (!f) {
        snprintf(msg, msglen, "cannot open %s", path);
        return 1;
    }
    uint64_t size = f->size();
    if (dsk) {
        uint8_t head[16] = { 0 };
        if (size < 256 || !f->read(0, head, sizeof(head))
            || (memcmp(head, "MV - CPC", 8) != 0 && memcmp(head, "EXTENDED CPC DSK", 16) != 0)) {
            c->fs->close(f);
            snprintf(msg, msglen, "%s is not a CPCEMU DSK file (a raw image wants the name .ss8 or .ds8)", path);
            return 1;
        }
    } else if (size < 512) {
        c->fs->close(f);
        snprintf(msg, msglen, "%s is too short for a disk image", path);
        return 1;
    }
    if (size > MB_DISK_MAX) {
        c->fs->close(f);
        snprintf(msg, msglen, "%s is larger than 1 MB", path);
        return 1;
    }
    MbeeDisk &d = s->d[drive];
    if (d.mounted) {
        mbd_poll(c, s, false);
    }
    if (d.mounted && !flush_drive(c, d, drive)) {
        c->fs->close(f);
        snprintf(msg, msglen, "%c: could not be written back to its file - the new disk is not mounted", letter(drive));
        return 1;
    }
    bool gone = d.mounted;
    if (d.mounted) {
        ctrl(c, s, MB_DISK_EJECT(drive));
        c->fs->close(d.file);
        memset(&d, 0, sizeof(d));
    }
    if (!copy_in(c, f, (uint32_t)size, MB_W_DISK(drive), MB_DISK_MAX)) {
        c->fs->close(f);
        snprintf(msg, msglen, "cannot read %s (the medium is gone?)", path);
        if (gone) {
            mount_notify(c, drive);
        }
        return 1;
    }
    for (int m = 0; m < 8; m++) {                  // marks of an earlier image are not this one's
        c->io->wr(dirty_reg[drive] + m, 0xFF);
    }
    wr32(c->io, base_reg[drive], 0x01000000u + MB_W_DISK(drive));
    wr32(c->io, size_reg[drive], (uint32_t)size);
    d.file = f;
    d.mounted = true;
    d.writable = f->writable();
    d.size = (uint32_t)size;
    d.pending = 0;
    d.err_told = false;
    const char *slash = strrchr(path, '/');
    fs_short_name(d.name, sizeof(d.name), slash ? slash + 1 : path);
    snprintf(d.path, sizeof(d.path), "%s", path);
    if (!d.writable) {
        s->wp_bits |= (uint8_t)(1 << drive);
    } else {
        s->wp_bits &= (uint8_t)~(1 << drive);
    }
    ctrl(c, s, MB_DISK_MOUNT(drive));
    printf("[mbee] %c: %s, %u bytes%s\n", letter(drive), d.name, (unsigned)d.size, (s->wp_bits >> drive) & 1 ? " (write protected)" : "");
    mount_notify(c, drive);
    return 0;
}

int mbd_eject(CoreCtx *c, MbeeMedia *s, int drive, char *msg, int msglen)
{
    MbeeDisk &d = s->d[drive];
    if (!d.mounted) {
        mount_notify(c, drive);
        return 0;
    }
    mbd_poll(c, s, false);
    if (!flush_drive(c, d, drive)) {
        snprintf(msg, msglen, "%c: could not be written back to its file (medium read only or gone) - not ejected", letter(drive));
        return 1;
    }
    ctrl(c, s, MB_DISK_EJECT(drive));
    wr32(c->io, size_reg[drive], 0);
    c->fs->close(d.file);
    memset(&d, 0, sizeof(d));
    mount_notify(c, drive);
    return 0;
}

void mbd_poll(CoreCtx *c, MbeeMedia *s, bool force)
{
    uint32_t now = c->io->now_ms();
    for (int drive = 0; drive < 2; drive++) {
        MbeeDisk &d = s->d[drive];
        if (!d.mounted) {
            continue;
        }
        for (int m = 0; m < 8; m++) {
            uint8_t b = c->io->rd(dirty_reg[drive] + m);
            if (!b) {
                continue;
            }
            c->io->wr(dirty_reg[drive] + m, b);
            if (d.writable) {
                if (!d.pending) {
                    d.first_ms = now;
                }
                d.pending |= (uint64_t)b << (8 * m);
                d.last_ms = now;
            }
        }
        if (!d.pending && !d.unsynced) {
            continue;
        }
        bool due = force || now - d.last_ms >= MBD_IDLE_MS || now - d.first_ms >= MBD_MAX_DIRTY_MS;
        if (due && (force || !d.err_told || now - d.try_ms >= 1000)) {
            d.try_ms = now;
            flush_drive(c, d, drive);
        }
    }
}

bool mbd_flush_all(CoreCtx *c, MbeeMedia *s, char *msg, int msglen)
{
    mbd_poll(c, s, true);
    bool all = true;
    for (int drive = 0; drive < 2; drive++) {
        const MbeeDisk &d = s->d[drive];
        if (d.mounted && (d.pending || d.unsynced)) {
            if (all && msg && msglen) {
                snprintf(msg, msglen, "%c: could not be written back to its file (medium read only or gone). It stays mounted.", letter(drive));
            }
            all = false;
        }
    }
    return all;
}

bool mbd_pending(CoreCtx *c, const MbeeMedia *s)
{
    for (int drive = 0; drive < 2; drive++) {
        const MbeeDisk &d = s->d[drive];
        if (!d.mounted || !d.writable) {
            continue;
        }
        if (d.pending || d.unsynced) {
            return true;
        }
        for (int m = 0; m < 8; m++) {
            if (c->io->rd(dirty_reg[drive] + m)) {
                return true;
            }
        }
    }
    return false;
}

const char *mbd_name(const MbeeMedia *s, int drive)
{
    return s->d[drive].mounted ? s->d[drive].name : 0;
}

// ---- the tape ------------------------------------------------------------------------------------------------------------
int mbt_insert(CoreCtx *c, MbeeMedia *s, const char *path, char *msg, int msglen)
{
    if (!ext_is(path, ".tap")) {
        snprintf(msg, msglen, "%s is not a Microbee tape (.tap)", path);
        return 1;
    }
    CoreFile *f = c->fs->open(path, false);
    if (!f) {
        snprintf(msg, msglen, "cannot open %s", path);
        return 1;
    }
    uint64_t size = f->size();
    if (size == 0 || size > MB_TAPE_MAX) {
        c->fs->close(f);
        snprintf(msg, msglen, "%s is empty or larger than 4 MB", path);
        return 1;
    }
    MbeeTape &t = s->tape;
    if (t.loaded) {
        ctrl(c, s, MB_TAPE_EJECT);
        memset(&t, 0, sizeof(t));
    }
    bool ok = copy_in(c, f, (uint32_t)size, MB_W_TAPE, MB_TAPE_MAX);
    c->fs->close(f);
    if (!ok) {
        snprintf(msg, msglen, "cannot read %s (the medium is gone?)", path);
        mount_notify(c, SLOT_TAPE);
        return 1;
    }
    wr32(c->io, MB_T_BASE, 0x01000000u + MB_W_TAPE);
    wr32(c->io, MB_T_SIZE, (uint32_t)size);
    ctrl(c, s, MB_TAPE_MOUNT);
    t.loaded = true;
    t.size = (uint32_t)size;
    const char *slash = strrchr(path, '/');
    fs_short_name(t.name, sizeof(t.name), slash ? slash + 1 : path);
    snprintf(t.path, sizeof(t.path), "%s", path);
    printf("[mbee] tape: %s, %u bytes\n", t.name, (unsigned)t.size);
    mount_notify(c, SLOT_TAPE);
    return 0;
}

void mbt_eject(CoreCtx *c, MbeeMedia *s)
{
    if (s->tape.loaded) {
        ctrl(c, s, MB_TAPE_EJECT);
        wr32(c->io, MB_T_SIZE, 0);
        memset(&s->tape, 0, sizeof(s->tape));
    }
    mount_notify(c, SLOT_TAPE);
}

void mbt_rewind(CoreCtx *c, MbeeMedia *)
{
    c->io->wr(MB_TAPE_CTRL, 1);
}

const char *mbt_name(const MbeeMedia *s)
{
    return s->tape.loaded ? s->tape.name : 0;
}
