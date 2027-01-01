// T404 (#575): a USB stick comes back after a failed transfer. The REAL usb_scsi.cc against a stick made of code (usbfake/usbfake.h): a Bulk-Only device with sectors, that can lose a status,
// stall, deliver short, refuse a command and, like the standard says, stays out of step until a mass-storage reset AND both halts were cleared with the right endpoint addresses.
#include "usb_scsi.h"
#include "usb_hub.h"
#include <stdlib.h>
#include <deque>

static int fails, checks;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

uint32_t fake_ticks = 1000;
bool fake_busy;
bool fake_idle = true, fake_lock = true;
int blocks_made, blocks_freed, usbdevs;
static void (*during)();                   // runs once inside the next data phase of a read
static void (*on_tur)();                   // runs once when the next TEST UNIT READY is sent
std::vector<const char *> fm_calls;
FileDevice *FileDevice::last;

enum Fault { OK = 0, CBW_LOST, LOST_STATUS, SLOW_LOST_STATUS, STALL_IN, STALL_STATUS, SHORT_DATA, SHORT_OUT, BAD_SIG, PHASE, CALLED_SHORT, SENSE28, SENSE29, SENSE3A, BUS_BUSY };

struct Stick
{
    std::vector<uint8_t> disk;
    std::deque<int> faults;             // one per sector command, in order
    bool dead = false;                  // answers nothing at all
    bool halt_in = false, halt_out = false, need_reset = false;
    bool ua_after_reset = false, ua = false;
    int resets = 0, sector_cmds = 0, commands = 0, last_retries = 0, last_timeout = 0;
    std::vector<uint32_t> reset_at;     // ticks
    // the command in progress
    uint8_t cb[31];
    int phase = 0;                      // 0 command, 1 data, 2 status
    int fault = OK, asc = 0, sense = 0;
    bool enumerates = true;             // answers the enumeration after a port reset
    bool half = false;                  // ... but comes up without an interface
    int long_cbws = 0;                  // commands sent with more than the short timeout
    int tur_lost = 0, cap_refused = 0;  // the next TEST UNIT READYs lose their status, the next READ CAPACITYs are refused
    int maxlun = 0;                     // the answer to GET MAX LUN, -1: none
    uint32_t slow_inquiry = 0;          // ticks a silent stick's INQUIRY takes
    Stick() : disk(64 * 512) { for (size_t i = 0; i < disk.size(); i++) disk[i] = (uint8_t)(i * 7 + i / 512); }
    void wedge() { need_reset = true; phase = 0; }
    bool wedged() const { return dead || need_reset || halt_in || halt_out; }
} st;

static uint32_t be32(const uint8_t *p) { return LD_DWORD_BE(p); }

static UsbBase bus;
// ---- a hub with four ports; a port reset gives a reset change unless the port is mute ----
struct Port { bool connected = false, enabled = false, mute = false; int status_fail = 0; uint8_t change = 0; std::vector<uint32_t> resets; };
static struct Hub { Port port[4]; uint8_t *irq = 0; } hb;
static UsbDevice hubdev(&bus);
static std::vector<UsbDevice *> gone_queue;
static int devices;                      // devices alive below the hub

static int hub_exchange(const uint8_t *r, uint8_t *in)
{
    if (r[0] == 0xA0 && r[1] == 0x06) { memset(in, 0, 8); in[2] = 4; return 8; }      // hub descriptor: four ports
    if (r[0] == 0xA3) {
        Port &p = hb.port[r[4] - 1];
        if (p.status_fail) { p.status_fail--; return 0; }
        in[0] = (uint8_t)((p.connected ? 1 : 0) | (p.enabled ? 2 : 0)); in[1] = 0x04; in[2] = p.change; in[3] = 0;
        return 4;
    }
    if (r[0] == 0x23) {
        Port &p = hb.port[r[4] - 1];
        if (r[1] == 0x03 && r[2] == 0x04) { p.resets.push_back(fake_ticks); p.enabled = !p.mute; if (!p.mute) p.change |= 0x10; }
        if (r[1] == 0x01 && r[2] >= 16) p.change &= (uint8_t)~(1 << (r[2] - 16));
        if (r[1] == 0x01 && r[2] == 0x11) p.enabled = false;
    }
    return 4;
}
int UsbBase::allocate_input_pipe(struct t_pipe *p, void (*)(void *), void *) { hb.irq = (uint8_t *)p->buffer; return 1; }
void UsbBase::queueDeinstall(UsbDevice *d) { d->disable(); gone_queue.push_back(d); }
bool UsbBase::init_device(UsbDevice *) { fake_ticks += 20; return st.enumerates; }
bool UsbBase::install_device(UsbDevice *d, bool) { d->install(); devices++; return true; }
void UsbBase::deinstall_device(UsbDevice *d) { d->deinstall(); devices--; if (!d->leaked) { delete d->interfaces[0]; delete d; } }     // as usb_base.cc
void UsbDevice::install()
{
    interfaces[0] = new UsbInterface(this);
    num_interfaces = 1;
    if (parent && st.half) { num_interfaces = 0; return; }
    if (parent) { st.need_reset = st.halt_in = st.halt_out = false; st.phase = 0; }        // enumerated: the stick starts over
    driver = UsbScsiDriver::test_driver(interfaces[0]);
    driver->install(interfaces[0]);
}
void UsbDevice::deinstall() { if (!driver) return; driver->deinstall(interfaces[0]); if (!driver->is_leaked()) delete driver; driver = 0; }      // as usb_device.h
void UsbDevice::poll() { if (driver && !disabled) driver->poll(); }

int UsbBase::control_exchange(struct t_pipe *pipe, void *out, int, void *in, int)
{
    const uint8_t *r = (const uint8_t *)out;
    fake_ticks += 2;
    if (pipe->owner == &hubdev) return hub_exchange(r, (uint8_t *)in);
    if (r[0] == 0xA1) { if (st.maxlun < 0) return 0; ((uint8_t *)in)[0] = (uint8_t)st.maxlun; return 1; }
    if (st.dead) return 0;                              // as the real one: 0 also with no answer
    if (r[0] == 0x21 && r[1] == 0xFF) {
        st.resets++; st.reset_at.push_back(fake_ticks);
        st.need_reset = false; st.phase = 0;
        if (st.ua_after_reset) st.ua = true;
    } else if (r[0] == 0x02 && r[1] == 0x01) {
        if (r[4] == 0x81) st.halt_in = false;
        if (r[4] == 0x02) st.halt_out = false;
    }
    return 0;
}

int UsbBase::bulk_out(struct t_pipe *, void *buf, int len, int timeout, int retries)
{
    fake_ticks += 2;
    if (len == 31 && (timeout > 8000 || retries > 1)) st.long_cbws++;
    if (len == 31 && st.dead && ((uint8_t *)buf)[15] == 0x12) fake_ticks += st.slow_inquiry;
    if (st.wedged()) return 0;
    if (len == 31 && !memcmp(buf, "USBC", 4)) {
        memcpy(st.cb, buf, 31);
        const uint8_t op = st.cb[15];
        st.fault = OK; st.commands++;
        st.last_retries = retries; st.last_timeout = timeout;
        if (op == 0x28 || op == 0x2A) {
            st.sector_cmds++;
            if (!st.faults.empty()) { st.fault = st.faults.front(); st.faults.pop_front(); }
        }
        if (st.ua && (op == 0x28 || op == 0x2A || op == 0x00)) { st.fault = SENSE29; st.ua = false; }
        if (op == 0x00 && st.tur_lost) { st.tur_lost--; st.fault = LOST_STATUS; }
        if (op == 0x25 && st.cap_refused) { st.cap_refused--; st.fault = SENSE3A; }
        if (op == 0x00 && on_tur) { void (*f)() = on_tur; on_tur = 0; f(); }
        if (st.fault == BUS_BUSY) { st.fault = OK; return -9; }
        if (st.fault == CBW_LOST) { st.wedge(); return 0; }
        st.phase = be32(st.cb + 8) != 0 ? 1 : 2;
        return 31;
    }
    // data of a write
    const uint32_t lba = be32(st.cb + 17);
    if (st.fault == SHORT_OUT) { memcpy(&st.disk[lba * 512], buf, len / 2); st.wedge(); return len / 2; }    // half a sector is on the medium
    if (st.fault != SENSE28 && st.fault != SENSE29 && st.fault != SENSE3A) memcpy(&st.disk[lba * 512], buf, len);    // a refused command: taken and dropped
    st.phase = 2;
    return len;
}

int UsbBase::bulk_in(struct t_pipe *, void *buf, int len, int, int)
{
    fake_ticks += 2;
    if (st.halt_in) return -4;
    if (st.wedged()) return -1;
    uint8_t *b = (uint8_t *)buf;
    const uint8_t op = st.cb[15];
    if (st.phase == 1) {
        if (during && op == 0x28) {          // another task's turn; the command goes on after it
            void (*f)() = during; during = 0;
            uint8_t cb[31]; memcpy(cb, st.cb, 31); const int fault = st.fault;
            f();
            memcpy(st.cb, cb, 31); st.fault = fault; st.phase = 1;
        }
        if (st.fault == STALL_IN) { st.halt_in = true; st.wedge(); return -4; }
        memset(b, 0, len);
        if (op == 0x28 && st.fault != SENSE28 && st.fault != SENSE29 && st.fault != SENSE3A) {       // a refused command sends zeros
            const uint32_t lba = be32(st.cb + 17);
            memcpy(b, &st.disk[lba * 512], st.fault == SHORT_DATA ? len / 2 : len);
        } else if (op == 0x25) {
            ST_DWORD_BE(b, (uint32_t)st.disk.size() / 512 - 1); ST_DWORD_BE(b + 4, 512);
        } else if (op == 0x03) {
            b[2] = (uint8_t)st.sense; b[12] = (uint8_t)st.asc;
        }
        st.phase = 2;
        return st.fault == SHORT_DATA ? len / 2 : len;
    }
    if (st.phase != 2) return -1;
    if (st.fault == LOST_STATUS) { st.wedge(); return -1; }
    if (st.fault == SLOW_LOST_STATUS) { fake_ticks += pdMS_TO_TICKS(18000); st.wedge(); return -1; }
    if (st.fault == STALL_STATUS) { st.halt_in = true; st.wedge(); return -4; }
    st.phase = 0;
    memcpy(b, st.fault == BAD_SIG ? "XXXX" : "USBS", 4);
    memcpy(b + 4, st.cb + 4, 4);
    uint32_t residue = 0;
    b[12] = 0;
    if (st.fault == SHORT_DATA || st.fault == CALLED_SHORT) residue = st.fault == SHORT_DATA ? 256 : 512;
    if (st.fault == PHASE) { b[12] = 2; st.wedge(); }
    if (st.fault == SENSE28) { b[12] = 1; st.sense = 6; st.asc = 0x28; }
    if (st.fault == SENSE29) { b[12] = 1; st.sense = 6; st.asc = 0x29; }
    if (st.fault == SENSE3A) { b[12] = 1; st.sense = 2; st.asc = 0x3A; }
    memcpy(b + 8, &residue, 4);
    return 13;
}

// ---- the board around the driver ----
static UsbDevice dev(&bus);
static UsbInterface intf(&dev);
static UsbScsiDriver *drv;
static BlockDevice *blk;

static void pass(uint32_t ms) { for (uint32_t t = 0; t < ms; t += 10) { fake_ticks += 2; drv->poll(); } }

static void boot()
{
    st = Stick(); dev.disabled = false; dev.leaked = false; fake_busy = false; fake_idle = fake_lock = true; during = on_tur = 0; fm_calls.clear(); fake_ticks += 100000;
    drv = static_cast<UsbScsiDriver *>(UsbScsiDriver::test_driver(&intf));
    dev.driver = drv; dev.interfaces[0] = &intf;
    drv->install(&intf);
    blk = FileDevice::last->blk;
    pass(3000);
}

static uint8_t buf[512], pattern[512];
static bool read_ok(uint32_t s) { memset(buf, 0, 512); return blk->read(buf, s, 1) == RES_OK && !memcmp(buf, &st.disk[s * 512], 512); }
static DRESULT write_at(uint32_t s, int seed) { for (int i = 0; i < 512; i++) pattern[i] = (uint8_t)(i * 3 + seed); return blk->write(pattern, s, 1); }
static bool on_disk(uint32_t s) { return !memcmp(pattern, &st.disk[s * 512], 512); }

// S2, a persistence path: every way a write can fail once. Without the repeat (SCSI_TRIES=1, the control) every one of them has to refuse the write.
static void s2()
{
    static const int f[] = { CBW_LOST, SHORT_OUT, LOST_STATUS, STALL_STATUS, BAD_SIG, PHASE };
    for (unsigned i = 0; i < sizeof(f) / sizeof(f[0]); i++) {
        boot();
        st.faults.push_back(f[i]);
        CHECK(write_at(5, i) == RES_OK && on_disk(5));
        CHECK(blk->get_state() == e_device_ready && st.resets == 1);
        std::vector<uint8_t> before = st.disk;
        CHECK(read_ok(4) && read_ok(6) && st.disk == before);
    }
}

// ---- D9: the stick behind a hub ----
static UsbHubDriver *hubdrv;
static UsbInterface hubintf(&hubdev);
static const int P = 1;                 // the stick's port (0-based)

static void run(uint32_t ms)            // the poll task: the cleanup first, then the hub and what hangs on it; the interrupt pipe reports pending changes
{
    for (uint32_t t = 0; t < ms; t += 10) {
        fake_ticks += 2;
        for (UsbDevice *d : gone_queue) bus.deinstall_device(d);
        gone_queue.clear();
        uint8_t bits = 0;
        for (int i = 0; i < 4; i++) if (hb.port[i].change) bits |= (uint8_t)(1 << (i + 1));
        if (bits) hb.irq[0] = bits;
        hubdrv->poll();
    }
}
static void plug(int p) { hb.port[p].connected = true; hb.port[p].change |= 1; }
static void unplug(int p) { hb.port[p].connected = false; hb.port[p].enabled = false; hb.port[p].change |= 1; }
static UsbDevice *child() { return hubdrv->getChild(P); }

static void hub_boot()
{
    if (child()) { unplug(P); run(1000); }
    st = Stick(); fm_calls.clear(); fake_ticks += 100000;
    for (int i = 0; i < 4; i++) hb.port[i] = Port();
    plug(P);
    run(3000);
    blk = FileDevice::last->blk;
    hb.port[P].resets.clear();
}

static void drop_stick() { st.faults.assign(3, LOST_STATUS); CHECK(!read_ok(2)); st.dead = true; fm_calls.clear(); }

static int secs(uint32_t a, uint32_t b) { return (int)((b - a + 100) / 200); }

// ---- the review's findings, the driver alone ----
static int seen_cmds; static bool quiet; static int freed0;
static void review_tests()
{
    // 1: a poll while a read is inside: no TEST UNIT READY, nothing taken away, though the state says failed
    boot(); fm_calls.clear();
    during = [] { seen_cmds = st.commands; blk->set_state(e_device_failed); pass(5000); quiet = st.commands == seen_cmds && fm_calls.empty(); blk->set_state(e_device_ready); };
    CHECK(read_ok(3) && quiet);
    seen_cmds = st.commands; pass(2000);
    CHECK(st.commands > seen_cmds && fm_calls.empty());                      // afterwards: polled as before
    // ... a TEST UNIT READY that fails while a transfer began meanwhile decides nothing
    st.tur_lost = 1; on_tur = [] { drv->enter(0); }; pass(2000);
    CHECK(blk->get_state() == e_device_ready && fm_calls.empty() && st.resets == 0);
    drv->leave(0);
    // ... a volume that does not come free, or the manager's lock: the disk stays until it does
    for (int which = 0; which < 2; which++) {
        boot(); fm_calls.clear();
        (which ? fake_lock : fake_idle) = false;
        st.faults.assign(3, LOST_STATUS); CHECK(!read_ok(2)); st.dead = true;
        pass(5000);
        CHECK(fm_calls.empty() && FileDevice::last->attached);
        fake_lock = fake_idle = true;
        pass(1000);
        CHECK(fm_calls.size() == 3 && !strcmp(fm_calls[1], "release") && !FileDevice::last->attached);
    }
    // 2: taken away while a task is inside: nothing is freed, the transfer ends without another try
    boot(); freed0 = blocks_freed;
    during = [] { dev.disabled = true; dev.deinstall(); quiet = dev.leaked && blocks_freed == freed0; st.faults.clear(); st.dead = true; };
    seen_cmds = st.sector_cmds;
    CHECK(!read_ok(3) && quiet && st.sector_cmds == seen_cmds + 1 && st.resets == 0);
    CHECK(blk->read(buf, 3, 1) == RES_NOTRDY && blocks_freed == freed0);    // the driver and its block device still answer
    // ... with nobody inside everything goes; without the manager's lock nothing does
    boot(); freed0 = blocks_freed; dev.disabled = true; dev.deinstall();
    CHECK(!dev.leaked && blocks_freed == freed0 + 1);
    boot(); freed0 = blocks_freed; fake_lock = false; dev.disabled = true; dev.deinstall();
    CHECK(dev.leaked && blocks_freed == freed0);
    // 5: READ CAPACITY failed once: asked again, the disk comes
    boot(); st.faults.assign(3, LOST_STATUS); CHECK(!read_ok(2)); st.cap_refused = 1;
    pass(6000);
    CHECK(blk->get_state() == e_device_ready && FileDevice::last->attached);
    // 6: one failed TEST UNIT READY: one reset, one more try, the disk stays
    boot(); fm_calls.clear(); st.tur_lost = 1;
    pass(2000);
    CHECK(st.resets == 1 && blk->get_state() == e_device_ready && fm_calls.empty());
    // 8: no answer to GET MAX LUN, or a silly one: one LUN
    for (int m = 0; m < 2; m++) {
        boot(); st = Stick(); st.maxlun = m ? 200 : -1;
        const int made = blocks_made;
        drv = static_cast<UsbScsiDriver *>(UsbScsiDriver::test_driver(&intf)); drv->install(&intf);
        CHECK(blocks_made == made + 1);
    }
}

static void hub_tests()
{
    const int roots0 = FileManager::getFileManager()->roots;     // of the drivers of the tests above, which were never taken away
    hubdev.device_descr.device_class = 9;
    hubdrv = static_cast<UsbHubDriver *>(UsbHubDriver::test_driver(&hubintf));
    hubdrv->install(&hubintf);
    hubdev.interfaces[0] = &hubintf; hubdev.driver = hubdrv;          // the stick's driver finds its hub there, as device_reset() does

    hub_boot();
    CHECK(child() && blk->get_state() == e_device_ready && devices == 1 && read_ok(2));

    // silent through the tries at 2, 4 and 8 s: exactly one reset of its port
    drop_stick();
    uint32_t t0 = fake_ticks;
    run(13000);
    CHECK(hb.port[P].resets.empty());
    run(5000);
    CHECK(hb.port[P].resets.size() == 1 && secs(t0, hb.port[P].resets[0]) >= 14 && secs(t0, hb.port[P].resets[0]) <= 16);
    CHECK(devices == 1 && FileManager::getFileManager()->roots == roots0 + 1);                // the old one is gone, one new one
    CHECK(hb.port[0].resets.empty() && hb.port[2].resets.empty() && hb.port[3].resets.empty());

    // the wait survives the new driver: 16, then 30 s
    run(100000);
    CHECK(hb.port[P].resets.size() >= 4);
    {
        const std::vector<uint32_t> &r = hb.port[P].resets;
        static const int want[] = { 16, 30, 30 };
        for (int i = 0; i < 3 && i + 1 < (int)r.size(); i++) CHECK(secs(r[i], r[i + 1]) >= want[i] && secs(r[i], r[i + 1]) <= want[i] + 2);
    }
    CHECK(devices == 1 && FileManager::getFileManager()->roots == roots0 + 1);

    // it answers again: there, attached and readable
    st.dead = false;
    run(40000);
    blk = FileDevice::last->blk;
    CHECK(child() && blk->get_state() == e_device_ready && FileDevice::last->attached && read_ok(2));

    // healthy for a minute: the next failure starts at 2 s again
    run(70000);
    blk = FileDevice::last->blk;
    st.faults.assign(3, LOST_STATUS); CHECK(!read_ok(2)); hb.port[P].resets.clear();
    run(5000);
    CHECK(blk->get_state() == e_device_ready && hb.port[P].resets.empty());

    // the stick does not even enumerate: no driver is left to ask, the hub asks again by itself
    hub_boot();
    drop_stick(); st.enumerates = false;
    run(100000);
    CHECK(!child() && devices == 0 && FileManager::getFileManager()->roots == roots0 && hb.port[P].resets.size() >= 4);
    for (size_t i = 3; i < hb.port[P].resets.size(); i++) CHECK(secs(hb.port[P].resets[i - 1], hb.port[P].resets[i]) >= 30);
    st.enumerates = true; st.dead = false;
    run(32000);
    blk = FileDevice::last->blk;
    CHECK(child() && devices == 1 && blk->get_state() == e_device_ready && read_ok(2));

    // no reset change at all: the port is let go after 5 s and another device is not held up
    hub_boot();
    drop_stick(); hb.port[P].mute = true;
    run(17000);
    CHECK(hb.port[P].resets.size() == 1);
    plug(2);
    run(6000);
    CHECK(hb.port[2].resets.size() == 1);

    // not while another port is in reset
    hub_boot();
    drop_stick();
    run(10000);
    hb.port[2].mute = true; plug(2);                // its reset never ends
    run(10000);
    CHECK(hb.port[2].resets.size() == 1 && hb.port[P].resets.empty() && child());
    unplug(2);
    run(30000);
    CHECK(hb.port[P].resets.size() >= 1);

    // 4: enumerated anew while silent: every try is short, and an install of over a minute does not set the wait back to 2 s
    hub_boot();
    drop_stick();
    run(13000);
    st.long_cbws = 0;
    run(5000);
    CHECK(hb.port[P].resets.size() == 1 && st.long_cbws == 0);
    st.slow_inquiry = pdMS_TO_TICKS(65000);
    run(400000);
    CHECK(hb.port[P].resets.size() >= 4 && st.long_cbws == 0);
    {
        const std::vector<uint32_t> &r = hb.port[P].resets;
        if (r.size() >= 4) CHECK(secs(r[2], r[3]) >= 65 + 28);
    }
    st.slow_inquiry = 0; st.dead = false; st.long_cbws = 0;
    run(40000);
    blk = FileDevice::last->blk;
    CHECK(child() && blk->get_state() == e_device_ready && read_ok(2) && st.long_cbws > 0);   // it answers: the usual timeouts again

    // 7: a connection change during our own port reset: cleared, no second reset later
    hub_boot();
    drop_stick(); hb.port[P].mute = true;
    run(16000);
    CHECK(hb.port[P].resets.size() == 1);
    st.dead = false; hb.port[P].change |= 0x01;
    run(1000);
    CHECK(!(hb.port[P].change & 0x01));
    hb.port[P].enabled = true; hb.port[P].change |= 0x10;
    run(70000);
    CHECK(child() && hb.port[P].resets.size() == 1);

    // 9: it comes up without an interface: tried again like one that did not come
    hub_boot();
    drop_stick(); st.half = true;
    run(60000);
    CHECK(hb.port[P].resets.size() >= 2);

    // 10: the hub does not tell the port's status once: asked again later, not forgotten
    hub_boot();
    drop_stick();
    run(12000);
    hb.port[P].status_fail = 1;
    run(30000);
    CHECK(!hb.port[P].status_fail && hb.port[P].resets.size() >= 1);

    // 3: enumerations that fail, over and over: every device object is deleted again (the address slots are usb_base.cc's, not in this fake)
    hub_boot();
    drop_stick(); st.enumerates = false;
    run(20000);
    {
        const int alive = usbdevs;
        const size_t before = hb.port[P].resets.size();
        run(300000);
        CHECK(hb.port[P].resets.size() >= before + 8 && usbdevs == alive);
    }

    // pulled out while it waits: no more resets; put in again, it is a new stick
    hub_boot();
    drop_stick(); st.enumerates = false;
    run(20000);
    unplug(P);
    run(2000);
    hb.port[P].resets.clear();
    run(70000);
    CHECK(hb.port[P].resets.empty() && !child() && devices == 0);
    st.enumerates = true; st.dead = false;
    plug(P);
    run(3000);
    CHECK(child() && devices == 1);
}

int main(int argc, char **)
{
    boot();
    CHECK(blk->get_state() == e_device_ready && FileDevice::last->attached);
    if (argc > 1) { s2(); printf("test_usbrecover s2: %d checks, %d failed\n", checks, fails); return fails != 0; }

    // S1: a read fails once; the connection is reset, the read repeated, nothing else happens
    static const int f1[] = { CBW_LOST, LOST_STATUS, STALL_IN, STALL_STATUS, SHORT_DATA, BAD_SIG, PHASE };
    for (unsigned i = 0; i < sizeof(f1) / sizeof(f1[0]); i++) {
        boot();
        st.faults.push_back(f1[i]);
        CHECK(read_ok(3));
        CHECK(blk->get_state() == e_device_ready && st.resets == 1 && st.sector_cmds == 2);
        CHECK(!st.halt_in && !st.halt_out);                                 // the IN halt is cleared with 0x81
        CHECK(st.last_retries == 1 && st.last_timeout == 8000);             // the try after a reset is short
    }
    s2();
    review_tests();
    boot(); write_at(5, 0); st.faults.assign(1, LOST_STATUS); write_at(5, 0);

    // the report's counters
    char rep[160];
    CHECK(usb_stats_text(rep, sizeof(rep)) > 0 && strstr(rep, "resets of the connection") && strstr(rep, "sector 5"));

    // a write the stick only calls short (T376): the same again without a reset, and the third counts
    boot();
    st.faults.assign(3, CALLED_SHORT);
    CHECK(write_at(7, 1) == RES_OK && on_disk(7) && st.resets == 0 && st.sector_cmds == 3);

    // sense 0x29 after our own reset is repeated once; 0x28 and 0x3A never, and 0x29 without a reset of ours neither
    boot(); st.ua_after_reset = true; st.faults.push_back(LOST_STATUS);
    CHECK(read_ok(2) && st.sector_cmds == 3 && st.resets == 1);
    boot(); st.faults.push_back(LOST_STATUS); st.faults.push_back(SENSE28);
    CHECK(!read_ok(2) && st.sector_cmds == 2);
    boot(); st.faults.push_back(SENSE28);
    CHECK(!read_ok(2) && st.sector_cmds == 1 && st.resets == 0);
    boot(); st.faults.push_back(LOST_STATUS); st.faults.push_back(SENSE3A);
    CHECK(!read_ok(2) && st.sector_cmds == 2);
    boot(); st.faults.push_back(SENSE29);
    CHECK(!read_ok(2) && st.sector_cmds == 1);

    // no new try after 10 s
    boot(); st.faults.push_back(SLOW_LOST_STATUS);
    CHECK(!read_ok(2) && st.sector_cmds == 1 && st.resets == 0 && blk->get_state() == e_device_failed);

    // -9, the bus or the driver was busy: no reset, not failed
    boot(); st.faults.push_back(BUS_BUSY);
    CHECK(!read_ok(2) && st.resets == 0 && blk->get_state() == e_device_ready && read_ok(2));
    boot(); fake_busy = true;
    CHECK(!read_ok(2) && write_at(2, 1) != RES_OK && blk->get_state() == e_device_ready);
    pass(3000);
    CHECK(st.resets == 0 && blk->get_state() == e_device_ready && FileDevice::last->attached);
    fake_busy = false;
    CHECK(read_ok(2));

    // pulled out: one command, no reset, no repeat
    boot(); dev.disabled = true; st.dead = true;
    CHECK(!read_ok(2) && st.commands > 0 && st.resets == 0);
    {
        const int c = st.commands;
        pass(60000);
        CHECK(st.resets == 0 && st.commands == c);
    }

    // S3: the stick fails for longer: dropped (invalidate, then unmount, then detach), and back by itself when it answers
    boot(); fm_calls.clear();
    st.faults.assign(3, LOST_STATUS);
    CHECK(!read_ok(2) && st.sector_cmds == 3 && blk->get_state() == e_device_failed);
    st.dead = true;
    pass(1000);
    CHECK(fm_calls.size() == 3 && !strcmp(fm_calls[0], "invalidate") && !strcmp(fm_calls[1], "release") && !strcmp(fm_calls[2], "detach"));
    CHECK(!FileDevice::last->attached && blk->read(buf, 2, 1) == RES_NOTRDY);
    st.dead = false;
    pass(3000);
    CHECK(blk->get_state() == e_device_ready && FileDevice::last->attached && read_ok(2));

    // S5: broken for good: tried after 2, 4, 8, 16 and then every 30 s; a failure soon after a return waits long, after a quiet minute 2 s again
    boot();
    st.faults.assign(3, LOST_STATUS);
    CHECK(!read_ok(2));
    st.dead = true;
    {
        for (int i = 0; i < 20000; i++) { fake_ticks += 2; drv->poll(); }
        CHECK(blk->get_state() == e_device_failed && !FileDevice::last->attached);
    }
    // a stick that takes the reset but never passes TEST UNIT READY: its resets are the clock of the tries
    boot();
    st.faults.assign(3, LOST_STATUS);
    CHECK(!read_ok(2));
    {
        st.reset_at.clear();
        const uint32_t t0 = fake_ticks;
        for (int i = 0; i < 20000; i++) {       // 200 s
            st.tur_lost = 1000;                 // every TEST UNIT READY loses its status ...
            fake_ticks += 2; drv->poll();       // ... and the reset is taken (and counted)
        }
        CHECK(st.reset_at.size() >= 8);
        static const int want[] = { 2, 4, 8, 16, 30, 30, 30 };
        uint32_t prev = t0;
        for (int i = 0; i < 7 && i < (int)st.reset_at.size(); i++) {
            const int s = (int)((st.reset_at[i] - prev + 100) / 200);
            CHECK(s >= want[i] && s <= want[i] + 1);
            prev = st.reset_at[i];
        }
    }
    // it comes back, fails again within a minute: the wait stays long; fails after a quiet minute: 2 s again
    boot();
    {
        auto drop = [](void) { st.faults.assign(3, LOST_STATUS); CHECK(!read_ok(2)); st.reset_at.clear(); };
        auto back_after = [](void) { const uint32_t t0 = fake_ticks; pass(40000); return st.reset_at.empty() ? -1 : (int)((st.reset_at[0] - t0 + 100) / 200); };
        drop();
        int a = back_after();
        CHECK(a >= 2 && a <= 3 && blk->get_state() == e_device_ready);
        // back_after() let 40 s pass: less than a minute since the return
        drop();
        a = back_after();
        CHECK(a >= 4 && a <= 5 && blk->get_state() == e_device_ready);
        pass(70000);
        drop();
        a = back_after();
        CHECK(a >= 2 && a <= 3 && blk->get_state() == e_device_ready);
    }

    hub_tests();
    printf("test_usbrecover: %d checks, %d failed\n", checks, fails);
    return fails != 0;
}
