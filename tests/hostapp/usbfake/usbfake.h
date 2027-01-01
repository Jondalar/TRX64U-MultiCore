// T404: what the REAL usb_scsi.cc needs, faked: the RTOS, the USB host (UsbBase is where the test puts its stick) and the file manager. Included with -include, so the guards below keep
// the real usb_base.h and usb_device.h (which lie beside usb_scsi.cc) out; the other headers are the empty files in this folder.
#ifndef USBFAKE_H
#define USBFAKE_H
#define USB_BASE_H
#define USB_DEVICE_H
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <vector>

// ---- the RTOS: one thread, a clock that the fake USB transfers move ----
typedef uint32_t TickType_t;
typedef int *SemaphoreHandle_t;
extern uint32_t fake_ticks;              // 200 Hz
extern bool fake_busy;                   // the driver's mutex cannot be taken
#define portTICK_PERIOD_MS 5
#define pdMS_TO_TICKS(ms) ((TickType_t)((ms) / 5))
static inline SemaphoreHandle_t xSemaphoreCreateMutex() { static int m; return &m; }
static inline int xSemaphoreTake(SemaphoreHandle_t, int) { return fake_busy ? 0 : 1; }
static inline int xSemaphoreGive(SemaphoreHandle_t) { return 1; }
static inline void vTaskDelay(int t) { fake_ticks += t; }
static inline void wait_ms(int ms) { fake_ticks += ms / 5; }
static inline void vSemaphoreDelete(SemaphoreHandle_t) { }
static inline void cache_load(uint8_t *, int) { }
#define configASSERT(x)
#define taskENTER_CRITICAL()
#define taskEXIT_CRITICAL()
extern bool fake_idle;                   // no task is inside a volume
extern bool fake_lock;                   // the file manager's lock can be had
extern int blocks_made, blocks_freed, usbdevs;
static inline TickType_t xTaskGetTickCount() { return fake_ticks; }
static inline uint16_t getMsTimer() { return (uint16_t)(fake_ticks * 5); }
#define ITU_USB_BUSY 0
static inline void ioWrite8(int, int) { }
static inline void dump_hex_relative(const void *, int) { }
static inline void ST_DWORD_BE(uint8_t *p, uint32_t v) { p[0] = v >> 24; p[1] = v >> 16; p[2] = v >> 8; p[3] = v; }
static inline uint32_t LD_DWORD_BE(const uint8_t *p) { return ((uint32_t)p[0] << 24) | ((uint32_t)p[1] << 16) | (p[2] << 8) | p[3]; }

// ---- block device ----
typedef uint8_t DSTATUS;
typedef enum { RES_OK = 0, RES_ERROR, RES_WRPRT, RES_NOTRDY, RES_PARERR } DRESULT;
#define STA_NODISK 2
enum { CTRL_SYNC = 0, GET_SECTOR_COUNT, GET_SECTOR_SIZE };
typedef enum { e_device_unknown = 0, e_device_no_media, e_device_not_ready, e_device_ready, e_device_error, e_device_failed } t_device_state;
class BlockDevice
{
    t_device_state dev_state;
public:
    BlockDevice() : dev_state(e_device_unknown) { blocks_made++; }
    virtual ~BlockDevice() { blocks_freed++; }
    t_device_state get_state(void) { return dev_state; }
    void set_state(t_device_state s) { dev_state = s; }
    virtual DSTATUS init(void) { return 0; }
    virtual DSTATUS status(void) { return 0; }
    virtual DRESULT read(uint8_t *, uint32_t, int) { return RES_ERROR; }
    virtual DRESULT write(const uint8_t *, uint32_t, int) { return RES_ERROR; }
    virtual DRESULT ioctl(uint8_t, void *) { return RES_OK; }
};

// ---- file manager: only what the driver calls, written down in order ----
extern std::vector<const char *> fm_calls;
enum { eNodeMediaRemoved, eNodeUpdated };
struct FileDevice
{
    static FileDevice *last;
    BlockDevice *blk;
    bool attached;
    FileDevice(BlockDevice *b, const char *, const char *) : blk(b), attached(false) { last = this; }
    const char *get_name() { return "Usb0"; }
    bool wait_idle(int) { return fake_idle; }
    void attach_disk(int) { attached = true; fm_calls.push_back("attach"); }
    void release_volume() { fm_calls.push_back("release"); }
    void detach_disk() { attached = false; fm_calls.push_back("detach"); }
};
class FileManager
{
public:
    static FileManager *getFileManager() { static FileManager f; return &f; }
    int roots = 0;
    void add_root_entry(FileDevice *) { roots++; }
    bool try_lock(int) { return fake_lock; }
    void end_try_lock() { }
    void remove_root_entry(FileDevice *) { roots--; }
    void invalidate(FileDevice *) { fm_calls.push_back("invalidate"); }
    void sendEventToObservers(int, const char *, const char *) { }
};

// ---- USB ----
struct t_endpoint_descriptor { uint8_t endpoint_address; };
struct t_interface_descriptor { uint8_t interface_number, alternate_setting, interface_class, sub_class, protocol; };
struct t_device_descriptor { uint8_t device_class, protocol; };
struct t_device_configuration { uint8_t config_value; };
class UsbDevice;
struct t_pipe { uint16_t Command; uint16_t DevEP; char name[8]; uint16_t Interval, Length, MaxTrans; void *buffer; UsbDevice *owner; };

class UsbBase                       // the host: its members are the test's stick and hub
{
public:
    int control_exchange(struct t_pipe *pipe, void *out, int outlen, void *in, int inlen);
    void initialize_pipe(struct t_pipe *p, UsbDevice *, struct t_endpoint_descriptor *ep) { p->DevEP = (uint16_t)(0x100 | (ep->endpoint_address & 0x0F)); p->Command = 0; }   // as the real one: no direction bit
    int bulk_out(struct t_pipe *pipe, void *buf, int len, int timeout = 20000, int retries = 5);
    int bulk_in(struct t_pipe *pipe, void *buf, int len, int timeout = 20000, int retries = 5);
    int allocate_input_pipe(struct t_pipe *pipe, void (*)(void *), void *);
    void resume_input_pipe(int) { }
    void free_input_pipe(int) { }
    int getReceivedLength(int) { return 0; }
    void queueDeinstall(UsbDevice *d);
    bool init_device(UsbDevice *d);
    bool install_device(UsbDevice *d, bool);
    void deinstall_device(UsbDevice *d);
};
class UsbInterface;
class UsbDriver
{
public:
    UsbDriver(UsbInterface *) { }
    virtual ~UsbDriver() { }
    virtual void install(UsbInterface *) { }
    virtual void deinstall(UsbInterface *) { }
    virtual bool is_leaked(void) { return false; }                     // as usb_device.h
    virtual void poll(void) { }
    virtual void pipe_error(int) { }
    virtual void reset_port(int) { }
    virtual void disable(void) { }
    virtual void reenumerate_port(int, uint32_t) { }                    // as usb_device.h
    virtual uint32_t port_retry_wait(int, uint32_t *) { return 0; }
};
class UsbDevice
{
public:
    UsbBase *host;
    bool disabled, leaked;
    int num_interfaces;
    struct t_device_descriptor device_descr;
    struct t_pipe control_pipe;
    char manufacturer[32], product[32];
    UsbDevice *parent;
    int parent_port, current_address;
    UsbInterface *interfaces[1];
    UsbDriver *driver;              // of interfaces[0]
    UsbDevice(UsbBase *h, int = 2) : host(h), disabled(false), leaked(false), num_interfaces(0), parent(0), parent_port(0), current_address(1), driver(0) { device_descr.device_class = 0; device_descr.protocol = 1; control_pipe.owner = this; interfaces[0] = 0; strcpy(manufacturer, "Fake"); strcpy(product, "Stick"); usbdevs++; }
    ~UsbDevice() { usbdevs--; }
    void set_parent(UsbDevice *p, int port) { parent = p; parent_port = port; }
    bool init2() { return true; }
    void install();
    void deinstall();
    void poll();
    void disable() { disabled = true; }
    t_device_configuration *get_device_config() { static t_device_configuration c = { 1 }; return &c; }
    void set_configuration(uint8_t) { }
    void set_interface(uint8_t, uint8_t) { }
    char *get_pathname(char *d, int) { strcpy(d, "Usb0"); return d; }
    int unstall_pipe(uint8_t ep)        // usb_device.cc: CLEAR_FEATURE(ENDPOINT_HALT) with the address as given
    {
        uint8_t req[8] = { 0x02, 0x01, 0, 0, ep, 0, 0, 0 };
        return host->control_exchange(&control_pipe, req, 8, 0, 0);
    }
};
class UsbInterface
{
    UsbDevice *dev;
    t_interface_descriptor descr;
    t_endpoint_descriptor in, out;
public:
    UsbInterface(UsbDevice *d) : dev(d) { descr.interface_number = 0; descr.alternate_setting = 0; descr.interface_class = 8; descr.sub_class = 6; descr.protocol = 0x50; in.endpoint_address = 0x81; out.endpoint_address = 0x02; }
    static void *getUsbDriverFactory() { return 0; }
    UsbDevice *getParentDevice() { return dev; }
    UsbDriver *getDriver() { return dev->driver; }
    const t_interface_descriptor *getInterfaceDescriptor() { return &descr; }
    t_endpoint_descriptor *find_endpoint(uint8_t code) { return (code & 0x80) ? &in : &out; }
};
template <class A, class B> struct FactoryRegistrator { FactoryRegistrator(void *, B (*)(A)) { } };
#endif
