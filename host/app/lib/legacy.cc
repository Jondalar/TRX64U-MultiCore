#include "legacy.h"
#include "handover.h"
#include "fatwalk.h"
#include "hostfs.h"
#include "guardnote.h"
#include "sha256.h"
#include "srcverify.h"
#include "txp.h"
#include "bitpatch.h"
#include "faststart.h"
#include "flashfw.h"
#include "espreboot.h"
#include "FreeRTOS.h"
#include "task.h"
#include "itu.h"
#include "u2p.h"
#include "u64.h"
#include "iomap.h"
#include "usb_base.h"
#include "trx_lv_port.h"
#include "filemanager.h"
#include "flash.h"
#include "filesystem_fat.h"
#include "i2c_drv.h"
#include <stdio.h>
#include <string.h>

extern "C" bool rtc_time_valid(void);
extern "C" void get_current_time(int &wd, int &year, int &month, int &day, int &hour, int &min, int &sec);
#include <stdlib.h>

#define HOST_RMII_RX_ENABLE (*(volatile uint8_t *)(RMII_BASE + 0x08))   // rmii_interface.h RMII_RX_ENABLE, as in coreboot.cc
#define HOST_WIFI_FLOWCTRL  (*(volatile uint8_t *)(WIFI_UART_BASE + 0x03))   // dma_uart.h flowctrl; bit 7 = soft_reset (uart_dma.vhd c_uart_flowctrl)

#define LEGACY_PATH      LEGACY_DIR "/" LEGACY_FILE
#define LEGACY_STAMP_PATH LEGACY_DIR "/" LEGACY_STAMP
#define LEGACY_APP_PATH  LEGACY_DIR "/" LEGACY_APP_FILE
#define LEGACY_CHUNK     32768u
#define TRAMP_SEQ_OFFSET 0x200u         // the ICAP bytes wait in DDR2 this far behind the trampoline code

static_assert(CFW_APP_MAX == STAGE_APP_MAX, "the parser and the staging area agree on the largest application");
static_assert(CFW_BIT_MAX <= STAGE_PART_MAX, "a .bit fits where the partial bitstreams are staged");
static_assert(CFW_APP_ADDR >= APP_LOAD_MIN, "the firmware's application lands above the boot ROM's scratch");

extern "C" void tb_legacy_start(void);
extern "C" void tb_legacy_end(void);

static uint8_t chunk[LEGACY_CHUNK] __attribute__((aligned(8)));

struct FlashVol {
    Flash *fl;
    uint32_t start;              // the flash drive's first byte in the SPI flash
};

static bool flash_rd(void *ctx, uint32_t off, void *buf, uint32_t n)
{
    FlashVol *v = (FlashVol *)ctx;
    v->fl->read_linear_addr((int)(v->start + off), (int)n, buf);
    return true;
}

// 1: the user asked to stop
static int report(core_progress_t cb, void *ctx, int step, int pct)
{
    return cb ? cb(step, pct, NULL, ctx) : 0;
}

enum Scratch { SC_OK, SC_MISSING, SC_FRAGMENTED, SC_CHAIN, SC_DIFFERS, SC_ERROR };

// Is the scratch file in the flash drive the bitstream, in one run of clusters? Sets *faddr when it is.
static Scratch check_file(FlashVol &fv, const FatGeo &geo, const char *name, const uint8_t *bit, uint32_t len, uint32_t *faddr, const char **why,
                          core_progress_t cb, void *ctx)
{
    FileManager *fm = FileManager :: getFileManager();
    File *f = NULL;
    if (fm->fopen(LEGACY_DIR, name, FA_READ, &f) != FR_OK || !f) {
        return SC_MISSING;
    }
    uint32_t size = f->get_size32(), first = f->get_inode();
    fm->fclose(f);
    if (size != len) {
        return SC_MISSING;                                       // another bitstream (or a damaged file): to be replaced
    }
    uint32_t vol_off = 0;
    fat_result_t r = fat_contiguous(&geo, flash_rd, &fv, first, size, &vol_off);
    if (r == FAT_ERR_IO) {
        *why = fat_result_str(r);
        return SC_ERROR;
    }
    if (r != FAT_OK) {
        printf("[host] legacy: the flash file is not one run of clusters (%s)\n", fat_result_str(r));
        return r == FAT_ERR_FRAGMENTED ? SC_FRAGMENTED : SC_CHAIN;
    }
    uint32_t addr = fv.start + vol_off;
    for (uint32_t done = 0; done < len;) {
        uint32_t n = len - done > 4096 ? 4096 : len - done;
        fv.fl->read_linear_addr((int)(addr + done), (int)n, chunk);
        if (memcmp(chunk, bit + done, n)) {
            printf("[host] legacy: the flash file differs from the bitstream at +0x%x\n", (unsigned)(done));
            return SC_DIFFERS;
        }
        done += n;
        if ((done & 0x3FFFF) == 0 || done == len) {
            report(cb, ctx, STEP_ICAP, (int)((uint64_t)done * 100 / len));
        }
    }
    *faddr = addr;
    return SC_OK;
}

static Scratch check_scratch(FlashVol &fv, const FatGeo &geo, const uint8_t *bit, uint32_t len, uint32_t *faddr, const char **why,
                             core_progress_t cb, void *ctx)
{
    return check_file(fv, geo, LEGACY_FILE, bit, len, faddr, why, cb, ctx);
}

// Replaces the scratch file with the bitstream: deleted first (its clusters are free again), then ONE run of clusters is reserved for it
// (f_expand, opt 1: FatFS' own cluster-by-cluster allocation does not lay a 2 MB file out in one run, even on an almost empty drive),
// then it is written over the reserved clusters.
static void stamp_remove(void);
// T290 review S1: the fast-start record points at the bitstream copy and the application file; it is cleared before the first flash write of a stage
// (a power cut in between must not leave a record over changed files). Cleared once per stage, only when something is about to be written.
static bool g_fast_dropped;
static void fast_drop(void)
{
    if (!g_fast_dropped) {
        g_fast_dropped = true;
        legacy_fast_clear();
    }
}
static bool write_file(const FatGeo &geo, const char *name, const char *path, bool drop_stamp, const uint8_t *bit, uint32_t len, const char **why, core_progress_t cb, void *ctx)
{
    static char no_run[192];
    FileManager *fm = FileManager :: getFileManager();
    fast_drop();
    fm->create_dir(LEGACY_DIR);                                  // exists: not an error
    if (drop_stamp) {
        stamp_remove();                                          // T135 D10: a half-written file must not keep a stamp that names it complete
    }
    fm->delete_file(path);
    File *f = NULL;
    if (fm->fopen(LEGACY_DIR, name, FA_WRITE | FA_CREATE_ALWAYS, &f) != FR_OK || !f) {
        *why = "cannot create the file in the flash drive";
        return false;
    }
    // the flash drive is a FAT volume (fat_geometry accepted it), so this File is a FileFAT; there is no RTTI to ask
    FRESULT er = f_expand(static_cast<FileFAT *>(f)->getFIL(), len, 1);
    if (er != FR_OK) {
        fm->fclose(f);
        fm->delete_file(path);
        if (er == FR_DENIED) {
            fat_no_run_text(no_run, sizeof(no_run), &geo, len);
        } else {
            snprintf(no_run, sizeof(no_run), "cannot reserve the flash file (FatFS error %d)", (int)er);
        }
        *why = no_run;
        printf("[host] legacy: %s\n", no_run);
        return false;
    }
    bool ok = true;
    for (uint32_t done = 0; ok && done < len;) {
        uint32_t n = len - done > 65536 ? 65536 : len - done, tr = 0;
        ok = f->write(bit + done, n, &tr) == FR_OK && tr == n;
        done += n;
        report(cb, ctx, STEP_DECOUPLE, (int)((uint64_t)(ok ? done : 0) * 100 / len));   // a stop request is honoured after the write
    }
    fm->fclose(f);
    if (!ok) {
        fm->delete_file(path);
        *why = "cannot write the flash file (flash drive full?)";
        return false;
    }
    return true;
}


static bool write_scratch(const FatGeo &geo, const uint8_t *bit, uint32_t len, const char **why, core_progress_t cb, void *ctx)
{
    return write_file(geo, LEGACY_FILE, LEGACY_PATH, true, bit, len, why, cb, ctx);
}

int legacy_stamp_text(const CfwInfo &ci, uint32_t file_mtime, char *out, int max)
{
    int n;
    if (ci.from_cor) {
        // T290: a vendor firmware's copy is patched (cor3); an unpatched cor2 copy of one is written again, an own core's cor2 stays
        n = snprintf(out, max, "%s|%s|%u|%s\n", cfw_vendor(ci) ? "cor3" : "cor2", ci.id, (unsigned)ci.bit_len, ci.bit_sha);
    } else {
        n = snprintf(out, max, "cfw3|%u|%u|%u|%u\n", (unsigned)ci.file_size, (unsigned)file_mtime, (unsigned)ci.bit_off, (unsigned)ci.bit_len);
    }
    return (n < 0 || n >= max) ? -1 : n;
}

// T115 D10 guard (Alex, 2026-10-28): the stamp also carries the CRC-32 of the flash file as it was written, and a start that trusts the
// stamp reads the file once and checks it (board 2026-10-28: the file differed at +0x97000 from its bitstream, and a start that trusted
// the stamp would have jumped into it). Standard CRC-32 (reflected 0xEDB88320), table built at the first call.
static uint32_t crc32_update(uint32_t c, const uint8_t *p, uint32_t n)
{
    static uint32_t table[256];
    if (!table[1]) {
        for (uint32_t i = 0; i < 256; i++) {
            uint32_t v = i;
            for (int k = 0; k < 8; k++) {
                v = (v & 1) ? (v >> 1) ^ 0xEDB88320u : v >> 1;
            }
            table[i] = v;
        }
    }
    c = ~c;
    while (n--) {
        c = table[(c ^ *p++) & 0xFF] ^ (c >> 8);
    }
    return ~c;
}

// T135 D10: the stamp file holds exactly `want`, then "crc XXXXXXXX\n" (T115 D10 guard); *crc gets the value.
static bool stamp_matches(const char *want, uint32_t *crc)
{
    FileManager *fm = FileManager :: getFileManager();
    File *f = NULL;
    if (fm->fopen(LEGACY_DIR, LEGACY_STAMP, FA_READ, &f) != FR_OK || !f) {
        return false;
    }
    char got[256];
    uint32_t tr = 0;
    uint32_t len = (uint32_t)strlen(want), all = len + 13;
    bool ok = f->get_size32() == all && all < sizeof(got) && f->read(got, all, &tr) == FR_OK && tr == all && !memcmp(got, want, len) &&
              !memcmp(got + len, "crc ", 4) && got[all - 1] == '\n';
    fm->fclose(f);
    if (ok && crc) {
        got[all - 1] = 0;
        *crc = (uint32_t)strtoul(got + len + 4, NULL, 16);
    }
    return ok;
}

static void stamp_remove(void)
{
    fast_drop();
    FileManager :: getFileManager()->delete_file(LEGACY_STAMP_PATH);
}

static bool stamp_write(const char *text, uint32_t crc)
{
    FileManager *fm = FileManager :: getFileManager();
    stamp_remove();
    File *f = NULL;
    if (fm->fopen(LEGACY_DIR, LEGACY_STAMP, FA_WRITE | FA_CREATE_ALWAYS, &f) != FR_OK || !f) {
        return false;
    }
    char line[300];
    int n = snprintf(line, sizeof(line), "%scrc %08x\n", text, (unsigned)crc);
    uint32_t tr = 0, len = (n > 0 && n < (int)sizeof(line)) ? (uint32_t)n : 0;
    bool ok = len && f->write(line, len, &tr) == FR_OK && tr == len;
    fm->fclose(f);
    if (!ok) {
        stamp_remove();
    }
    return ok;
}

// Progress and staging for sv_read: the share of the VERIFY bar a part takes, and (the application) the staging under the map.
struct StageCtx {
    core_progress_t cb;
    void *ctx;
    int base, span;
    uint32_t total;
    const CfwInfo *ci;           // set for the application: every chunk is padded to 128 bytes and permuted into the staging area
};

static int stage_sink(void *vc, uint32_t done, uint8_t *buf, uint32_t n)
{
    StageCtx *c = (StageCtx *)vc;
    if (c->ci) {
        uint32_t padded = (n + 127) & ~127u;
        memset(buf + n, 0, padded - n);                          // the last 128-byte block is whole, its tail zero
        cfw_stage_copy(c->ci->map, (void *)STAGE_APP_ADDR, done, buf, padded);
    }
    return report(c->cb, c->ctx, STEP_VERIFY, c->base + (int)((uint64_t)(done + n) * c->span / c->total));
}

static const char *sv_why(sv_result_t r, bool cor, bool app)
{
    if (r == SV_STOPPED) {
        return CORE_ABORTED;
    }
    if (r == SV_READ) {
        return "cannot read the firmware file";
    }
    if (cor) {
        return app ? "application: SHA-256 mismatch on every read: the package is damaged or the medium is unreliable"
                   : "bitstream: SHA-256 mismatch on every read: the package is damaged or the medium is unreliable";
    }
    return "bitstream: two reads of the file differ every time: the medium is unreliable";
}

// T290 D3: the copy of a stock firmware's bitstream in the flash drive gets dual SPI and the faster configuration clock, and its CRC made right
// (bitpatch.h); the bytes in RAM are patched in place, so the compare, the write, the stamp's CRC and the fast-start record all see the patched
// file. The vendor file is not touched, and what is checked against the manifest's SHA-256 is the unpatched read (patching comes after it).
// Only a vendor firmware (cfw_vendor: a .cfw, or a .cor converted from or backed up as one): our own large cores keep their bytes.
static uint8_t *patched(const CfwInfo &ci, uint8_t *bit)
{
    if (cfw_vendor(ci)) {
        bp_result_t r = bitpatch_fast(bit, ci.bit_len);
        if (r != BP_ALREADY) {
            printf("[host] legacy: bitstream header for the faster configuration: %s\n", bitpatch_result_str(r));
        }
    }
    return bit;
}

bool legacy_stage(const char *path, LegacyPlan *p, const char **why, core_progress_t cb, void *ctx, bool verify, bool direct, const char *patch)
{
    guard_wait_idle();                               // T265: the flash drive has one big writer at a time (the recovery copy is written in the background after an update)
    g_fast_dropped = false;
    memset(p, 0, sizeof(*p));
    uint32_t t0 = core_cycles();
    if (!core_icap_present()) {
        *why = "no ICAP loader in this bitstream (ID byte is not 0x7A)";
        return false;
    }
    if ((uint32_t)((uintptr_t)tb_legacy_end - (uintptr_t)tb_legacy_start) > TRAMP_SEQ_OFFSET) {
        *why = "internal error: the hand-over code is larger than its slot";
        return false;
    }
    if (report(cb, ctx, STEP_VERIFY, 0)) {
        *why = CORE_ABORTED;
        return false;
    }
    FileSource src(path);
    if (!src.ok()) {
        *why = "cannot open the firmware file";
        return false;
    }
    cfw_result_t r = cfw_probe(src, CFW_IDCODE_XC7A50T, p->info);
    if (r != CFW_OK) {
        *why = cfw_result_str(r);
        return false;
    }
    const CfwInfo &ci = p->info;
    printf("[host] legacy: %s%s: bitstream +0x%x len 0x%x, application +0x%x len 0x%x, map %s\n", ci.name, ci.from_cor ? " (.cor)" : "", (unsigned)ci.bit_off,
           (unsigned)ci.bit_len, (unsigned)ci.app_off, (unsigned)ci.app_len, ci.map == CFW_MAP_IDENTITY ? "identity" : "gideon_bl4");

    // a large .cor: the bitstream is checked against the manifest while it is read (never on a direct start, T135 D10)
    bool hash = verify && ci.from_cor && !direct;

    // the flash drive and, on a direct start, whether the scratch file already holds this very bitstream (its stamp, and the length recorded)
    Flash *fl = get_flash();
    t_flash_address fa;
    if (!fl) {
        *why = "no flash";
        return false;
    }
    memset(&fa, 0, sizeof(fa));
    fl->get_image_addresses(FLASH_ID_FLASHDRIVE, &fa);
    if (fa.id != FLASH_ID_FLASHDRIVE) {
        *why = "no flash drive";
        return false;
    }
    FlashVol fv = { fl, (uint32_t)fa.start };
    FatGeo geo;
    fat_result_t fr = fat_geometry(flash_rd, &fv, &geo);
    if (fr != FAT_OK) {
        *why = fat_result_str(fr);
        return false;
    }
    uint32_t fmtime = 0;
    if (!ci.from_cor) {
        uint32_t fsz;
        if (!hostfs_stat(path, &fsz, &fmtime)) {
            fmtime = 0;
        }
    }
    char stamp[256];
    bool have_stamp = legacy_stamp_text(ci, fmtime, stamp, sizeof(stamp)) > 0;
    uint32_t faddr = 0;
    bool scratch_ready = false;                                  // the file is complete and named by its stamp: nothing is read or written
    uint32_t want_crc = 0;
    if (direct && have_stamp && stamp_matches(stamp, &want_crc)) {
        FileManager *fm = FileManager :: getFileManager();
        File *f = NULL;
        if (fm->fopen(LEGACY_DIR, LEGACY_FILE, FA_READ, &f) == FR_OK && f) {
            uint32_t size = f->get_size32(), first = f->get_inode();
            fm->fclose(f);
            uint32_t vol_off = 0;
            if (size == ci.bit_len && fat_contiguous(&geo, flash_rd, &fv, first, size, &vol_off) == FAT_OK) {
                faddr = fv.start + vol_off;
                // the guard: the file read back once against the CRC its stamp recorded
                uint32_t t1 = core_cycles(), c = 0;
                bool rd = true;
                for (uint32_t done = 0; rd && done < size;) {
                    uint32_t n = size - done > LEGACY_CHUNK ? LEGACY_CHUNK : size - done;
                    fl->read_linear_addr((int)(faddr + done), (int)n, chunk);
                    c = crc32_update(c, chunk, n);
                    done += n;
                    if (report(cb, ctx, STEP_VERIFY, (int)((uint64_t)done * 40 / size))) {
                        *why = CORE_ABORTED;
                        return false;
                    }
                }
                if (c == want_crc) {
                    scratch_ready = true;
                    printf("[host] legacy: scratch file complete (stamp present, %u bytes, CRC %08x checked in %u ms), no flash write\n", (unsigned)size,
                           (unsigned)c, (unsigned)((core_cycles() - t1) / CORE_CYC_PER_MS));
                } else {
                    printf("[host] legacy: the scratch file is damaged (CRC %08x, the stamp says %08x): copying the bitstream again\n", (unsigned)c,
                           (unsigned)want_crc);
                    stamp_remove();
                }
            }
        }
        if (!scratch_ready) {
            printf("[host] legacy: the stamp is there but the scratch file is not complete: copying the bitstream\n");
            stamp_remove();
        }
    } else if (direct) {
        printf("[host] legacy: no stamp for this bitstream: copying it to the scratch file\n");
        stamp_remove();                                          // an old-format or foreign stamp never stays behind, whatever the copy does next
    }

    // the bitstream into RAM (it is compared with the flash file and, when it differs, written from here). A menu start of a .cor checks it
    // against the manifest here; otherwise it is checked before it is written (below), so the trusted fast path stays a plain read.
    uint8_t *bit = (uint8_t *)STAGE_PART_ADDR;
    bool bit_checked = false;
    bool bit_patched = false;                                    // T290 D3: the copy in RAM has its header patched (a fresh read of the file un-patches it)
    auto prep_bit = [&]() -> const uint8_t * {
        if (!bit_patched) {
            patched(ci, bit);
            bit_patched = cfw_vendor(ci);                        // only a patch that ran un-does itself on a fresh read
        }
        return bit;
    };
    if (!scratch_ready) {
        StageCtx sc_bit = { cb, ctx, 0, 40, ci.bit_len, NULL };
        SvJob jb = { ci.bit_off, ci.bit_len, bit, chunk, sizeof(chunk), hash ? ci.bit_sha : NULL, false, stage_sink, &sc_bit, 3, 1, "bitstream", path };
        sv_result_t sr = sv_read(src, jb);
        if (sr != SV_OK) {
            *why = sv_why(sr, ci.from_cor, false);
            return false;
        }
        bit_checked = hash;
    }
    // the application, permuted into the staging area under the map (D3). A .cor has its SHA-256 in the manifest: checked on every start,
    // the trusted one too (a wrong bit in the application is as fatal as one in the bitstream). A .cfw carries no hash.
    // T271: a patch (a .txp) brings the application: its bytes and SHA-256 are the patch's, the address map is the entry's (the bitstream decides it); the entry's own
    // application is not read. The patch's header, manifest and sizes are checked again here, from the file as it is now.
    TxpInfo pti;
    struct PatchSrc {
        FileSource *s;
        ~PatchSrc() { delete s; }
    } psrc = { patch ? new FileSource(patch) : 0 };
    if (patch) {
        if (!psrc.s->ok()) {
            *why = "cannot open the patch file";
            return false;
        }
        txp_result_t tr = txp_probe(*psrc.s, pti);
        if (tr != TXP_OK) {
            *why = txp_result_str(tr);
            return false;
        }
    }
    const uint32_t app_len = patch ? pti.app_size : ci.app_len;
    p->stage_len = (app_len + 127) & ~127u;
    {
        uint32_t t1 = core_cycles();
        StageCtx sc_app = { cb, ctx, 40, 60, app_len, &ci };
        SvJob ja = { patch ? pti.app_off : ci.app_data, app_len, NULL, chunk, sizeof(chunk), patch ? pti.app_sha : (ci.from_cor ? ci.app_sha : NULL), false, stage_sink, &sc_app, 3, 1, "application", patch ? patch : path };
        sv_result_t sr = sv_read(patch ? (CorSource &)*psrc.s : (CorSource &)src, ja);
        if (sr != SV_OK) {
            *why = sv_why(sr, true, true);
            return false;
        }
        if (patch || ci.from_cor) {
            printf("[host] legacy: application read and checked against its SHA-256 in %u ms\n", (unsigned)((core_cycles() - t1) / CORE_CYC_PER_MS));
        }
    }
    printf("[host] legacy: staged in %u ms\n", (unsigned)((core_cycles() - t0) / CORE_CYC_PER_MS));
    report(cb, ctx, STEP_VERIFY, 100);

    // the scratch file in the flash drive (D2)
    if (report(cb, ctx, STEP_DECOUPLE, 0)) {
        *why = CORE_ABORTED;
        return false;
    }
    if (!scratch_ready) {
        Scratch sc = check_scratch(fv, geo, prep_bit(), ci.bit_len, &faddr, why, cb, ctx);
        if (sc == SC_ERROR) {
            return false;
        }
        if (sc != SC_OK) {
            // missing, another bitstream, damaged, or not one run of clusters: a fresh file replaces it. What is written is the copy in RAM, so
            // it is proven first (a read error of the medium must never reach the flash): a .cor against the manifest's SHA-256, a .cfw (no
            // hash) by reading it twice.
            if (!bit_checked) {
                bool reread = false;
                if (bit_patched) {
                    reread = true;                           // T290: the patched copy cannot match the manifest; read it again, checked
                } else if (ci.from_cor) {
                    sha256_t hb;
                    uint8_t d[32];
                    char hx[65];
                    sha256_init(&hb);
                    sha256_update(&hb, bit, ci.bit_len);
                    sha256_final(&hb, d);
                    sha256_hex(d, hx);
                    if (memcmp(hx, ci.bit_sha, 64)) {
                        printf("[host] legacy: the bitstream read from %s differed from its SHA-256 (try 1), read again\n", path);
                        reread = true;
                    }
                } else {
                    reread = true;
                }
                if (reread) {
                    StageCtx sc_bit = { cb, ctx, 0, 40, ci.bit_len, NULL };
                    SvJob jb = { ci.bit_off, ci.bit_len, bit, chunk, sizeof(chunk), ci.from_cor ? ci.bit_sha : NULL, !ci.from_cor, stage_sink, &sc_bit, 3, ci.from_cor ? 2 : 1, "bitstream", path };
                    sv_result_t sr = sv_read(src, jb);
                    if (sr != SV_OK) {
                        *why = sv_why(sr, ci.from_cor, false);
                        return false;                            // nothing was written
                    }
                    bit_patched = false;
                }
                bit_checked = true;
                if (reread) {
                    sc = check_scratch(fv, geo, prep_bit(), ci.bit_len, &faddr, why, cb, ctx);   // the corrected copy may be what the flash holds
                    if (sc == SC_ERROR) {
                        return false;
                    }
                }
            }
        }
        if (sc != SC_OK) {
            uint32_t t1 = core_cycles();
            if (!write_scratch(geo, bit, ci.bit_len, why, cb, ctx)) {
                return false;
            }
            printf("[host] legacy: flash file written in %u ms\n", (unsigned)((core_cycles() - t1) / CORE_CYC_PER_MS));
            sc = check_scratch(fv, geo, prep_bit(), ci.bit_len, &faddr, why, cb, ctx);
            if (sc != SC_OK) {
                FileManager :: getFileManager()->delete_file(LEGACY_PATH);       // a file that cannot be started from is not left behind
                if (sc == SC_FRAGMENTED || sc == SC_CHAIN) {
                    *why = "flash drive fragmented: the bitstream does not lie in one run of clusters. Free space on the flash drive";
                } else if (sc == SC_DIFFERS) {
                    *why = "the flash file differs from the bitstream after writing";
                } else if (sc == SC_MISSING) {
                    *why = "the flash file is missing after writing";
                }
                return false;
            }
        }
        // the stamp is the last write: the file is there, complete and (menu start: verified, direct start: copied just now) the bitstream
        uint32_t crc = crc32_update(0, bit, ci.bit_len);           // the bitstream in RAM is what the flash file now holds (compared or written)
        uint32_t got_crc = 0;
        if (have_stamp && !(stamp_matches(stamp, &got_crc) && got_crc == crc)) {
            if (stamp_write(stamp, crc)) {
                printf("[host] legacy: stamp written\n");
            } else {
                printf("[host] legacy: the stamp could not be written (the next direct start copies again)\n");
            }
        }
    }
    report(cb, ctx, STEP_DECOUPLE, 100);
    report(cb, ctx, STEP_ICAP, 100);
    p->flash_addr = faddr;
    // T112 Q1: the application of a large .cor learns the path it was started from (ROMs and .cfg beside it); a .cfw leaves a wiped page.
    // Whether DDR2 keeps it across the IPROG is board step S2 (not measured yet); a lost page falls back to the flash layout.
    // The page is written under the application's map.
    static uint32_t page[CFW_HANDOVER_BYTES / 4];
    int now[6], wd;
    bool timed = rtc_time_valid();                 // T191 S9: the large core's application has no SNTP either
    if (timed) {
        get_current_time(wd, now[0], now[1], now[2], now[3], now[4], now[5]);
    }
    cfw_handover_page(ci, path, (uint8_t *)page, timed && !cfw_vendor(ci) ? now : 0);   // T290 N2: no time in a vendor firmware's page: a record with the time would differ at every start
    memcpy((void *)HANDOVER_ADDR, page, CFW_HANDOVER_BYTES);
    printf("[host] legacy: flash file at 0x%x, %u ms in all\n", (unsigned)faddr, (unsigned)((core_cycles() - t0) / CORE_CYC_PER_MS));
    return true;
}

// The two clock synthesizers (CDCE913, 0xC8 on the 1V8 and the HDMI bus) to the PLL bytes the firmware's boot ROM writes itself
// (bootloader_u64ii.c init_ext_pll: init_ntsc to the video PLL, init_hdmi_60 to the other one; the video PLL sits on the HDMI bus on
// board rev 0x15, on the 1V8 bus otherwise) - T115 section 3, D8. Our gateware (cdce_i2c.v) runs the video PLL with both output
// dividers at 1; when the boot ROM moves them from 1 to 3, Gideon's 09/10 bitstream comes up with its border one phi cycle right of
// the character grid in about 6 of 7 starts, with the boot ROM's bytes already in place in every start (board, 2026-10-25). The
// application reaches the synthesizers only with CDCE open (app_i2c.v, +8 b1; any scan_enable write clears it): set here, after
// the lock, as the last I2C use before the hand-over.
static const uint8_t init_ntsc[8] = { 0x57, 0x00, 0x03, 0x03, 0x02, 0xD0, 0x22, 0x08 };
static const uint8_t init_hdmi_60[8] = { 0x57, 0x00, 0x01, 0x01, 0x55, 0xF7, 0x82, 0x89 };

// The two writes of legacy_clocks as data: the I2C channel register value and the 8 bytes of each (T290: the fast-start record carries them to the boot ROM).
static void legacy_clock_plan(uint8_t chan[2], uint8_t bytes[2][8])
{
    bool rev15 = (U2PIO_BOARDREV >> 3) == 0x15;
    chan[0] = (uint8_t)(rev15 ? I2C_CHANNEL_HDMI : I2C_CHANNEL_1V8);
    chan[1] = (uint8_t)(rev15 ? I2C_CHANNEL_1V8 : I2C_CHANNEL_HDMI);
    memcpy(bytes[0], init_ntsc, 8);
    memcpy(bytes[1], init_hdmi_60, 8);
}

static void legacy_clocks(void)
{
    volatile uint8_t *scan_reg = (volatile uint8_t *)(U64II_HW_I2C_BASE + 8);   // b0 scan_enable, b1 CDCE open
    uint8_t chan[2], bytes[2][8];
    legacy_clock_plan(chan, bytes);
    i2c->i2c_lock("legacy_clocks");   // the scanner is off (T242 D6, legacy_jump): the lock and the unlock write nothing to +8
    *scan_reg = 0x02;                 // CDCE open, scan_enable 0; it stays so up to the IPROG
    i2c->set_channel(chan[0]);
    int e1 = i2c->i2c_write_block(0xC8, 0x14, bytes[0], 8);
    i2c->set_channel(chan[1]);
    int e2 = i2c->i2c_write_block(0xC8, 0x14, bytes[1], 8);
    i2c->i2c_unlock();
    printf("[host] legacy: clock synthesizers on the boot ROM's PLL bytes (%d, %d)\n", e1, e2);
    vTaskDelay(pdMS_TO_TICKS(20));
}

void legacy_jump(const LegacyPlan *p)
{
    uint32_t code = (uint32_t)((uintptr_t)tb_legacy_end - (uintptr_t)tb_legacy_start);
    printf("[host] legacy handover: %u bytes to 0x%08x, WBSTAR 0x%08x\n", (unsigned)p->stage_len, (unsigned)CFW_APP_ADDR, (unsigned)p->flash_addr);
    uint8_t seq[CFW_IPROG_LEN];
    cfw_iprog_seq(p->flash_addr, seq);

    // T242 D6 (from PR #112): the P7 scanner off. The first command of legacy_clocks() parks it between two transactions
    // (host/app_i2c.v) and it stays parked, so no scanner transaction runs on the I2C bus when the IPROG starts the firmware or
    // the large core (both come here); and the unlock no longer writes +8, so CDCE open stays set as legacy_clocks() left it.
    i2c->enable_scan(false, false);

    legacy_clocks();

    // what core_jump does: pixel layer off, nothing writing into the old memory, no interrupts
    trx_lv_yield_layer();
    HOST_RMII_RX_ENABLE = 0;                         // received frames would land in the heap
    ioWrite8(ITU_IRQ_GLOBAL, 0);
    portDISABLE_INTERRUPTS();
    HOST_WIFI_FLOWCTRL = HOST_WIFI_FLOWCTRL | 0x80;  // ESP32 frames too: soft_reset drops the armed address (uart_dma.vhd rx_addr_valid, rx_dma flush); the module runs on

    // the boot magic: the firmware's boot ROM jumps to the application instead of loading its own from flash. Both words map
    // to themselves under either address map (bits 6:3 of 0xFFF8-0xFFFF are all one).
    volatile uint32_t *jump = (volatile uint32_t *)CFW_BOOT_JUMP_ADDR;
    volatile uint32_t *magic = (volatile uint32_t *)CFW_BOOT_MAGIC_ADDR;
    *jump = CFW_APP_ADDR;
    *magic = CFW_BOOT_MAGIC;
    __asm__ volatile ("fence" ::: "memory");
    (void)*magic;

    memcpy((void *)TRAMPOLINE_ADDR, (const void *)tb_legacy_start, code);
    memcpy((void *)(TRAMPOLINE_ADDR + TRAMP_SEQ_OFFSET), seq, sizeof(seq));
    __asm__ volatile ("fence" ::: "memory");
    (void)*(volatile uint32_t *)(TRAMPOLINE_ADDR + code - 4);                 // posted stores are done
    (void)*(volatile uint32_t *)(TRAMPOLINE_ADDR + TRAMP_SEQ_OFFSET + sizeof(seq) - 4);
    (void)*(volatile uint32_t *)(STAGE_APP_ADDR + p->stage_len - 4);
    ((void (*)(uint32_t, uint32_t, uint32_t, uint32_t, uint32_t))TRAMPOLINE_ADDR)(CFW_APP_ADDR, STAGE_APP_ADDR, p->stage_len,
                                                                                  TRAMPOLINE_ADDR + TRAMP_SEQ_OFFSET, sizeof(seq));
    for (;;) {
    }
}

// ---- T290: the fast start -----------------------------------------------------------------------------------------------------------------
// The staged application (STAGE_APP_ADDR, p.stage_len bytes: padded and permuted under the address map, so the boot ROM copies it to 0x30000 as it is) as a
// second file beside the bitstream copy, one run of clusters; and the record (faststart_rec.h) that tells the boot ROM where both lie. Called after legacy_stage
// and before the flash is locked. A file that is already there and equal is not written.
bool legacy_fast_arm(const LegacyPlan &p, int kind, const char **why, core_progress_t cb, void *ctx)
{
    *why = "";
    if (p.stage_len == 0 || p.stage_len > FSR_APP_MAX || p.flash_addr == 0 || !cfw_vendor(p.info)) {
        *why = "nothing a fast start can use is staged";
        return false;
    }
    Flash *fl = get_flash();
    t_flash_address fa;
    if (!fl) {
        *why = "no flash";
        return false;
    }
    memset(&fa, 0, sizeof(fa));
    fl->get_image_addresses(FLASH_ID_FLASHDRIVE, &fa);
    if (fa.id != FLASH_ID_FLASHDRIVE) {
        *why = "no flash drive";
        return false;
    }
    FlashVol fv = { fl, (uint32_t)fa.start };
    FatGeo geo;
    fat_result_t fr = fat_geometry(flash_rd, &fv, &geo);
    if (fr != FAT_OK) {
        *why = fat_result_str(fr);
        return false;
    }
    guard_wait_idle();
    const uint8_t *img = (const uint8_t *)STAGE_APP_ADDR;
    uint32_t aaddr = 0;
    uint32_t t0 = core_cycles();
    Scratch sc = check_file(fv, geo, LEGACY_APP_FILE, img, p.stage_len, &aaddr, why, cb, ctx);
    if (sc == SC_ERROR) {
        return false;
    }
    if (sc != SC_OK) {
        if (!write_file(geo, LEGACY_APP_FILE, LEGACY_APP_PATH, false, img, p.stage_len, why, cb, ctx)) {
            return false;
        }
        sc = check_file(fv, geo, LEGACY_APP_FILE, img, p.stage_len, &aaddr, why, cb, ctx);
        if (sc != SC_OK) {
            FileManager :: getFileManager()->delete_file(LEGACY_APP_PATH);        // a file the boot ROM cannot copy from is not left behind
            *why = sc == SC_FRAGMENTED || sc == SC_CHAIN ? "flash drive fragmented: the application file does not lie in one run of clusters"
                                                           : "the application file differs from the staged application after writing";
            return false;
        }
        printf("[host] fast start: application file written and checked in %u ms\n", (unsigned)((core_cycles() - t0) / CORE_CYC_PER_MS));
    }
    // the hand-over page as legacy_stage left it in DDR2: its non-zero prefix goes into the record (the rest of the 4 KiB is zero by definition)
    const uint8_t *page = (const uint8_t *)HANDOVER_ADDR;
    uint32_t hl = CFW_HANDOVER_BYTES;
    while (hl && page[hl - 1] == 0) {
        hl--;
    }
    hl = (hl + 127) & ~127u;
    if (hl > FSR_HAND_MAX) {
        *why = "the hand-over page is larger than the record holds";
        return false;
    }
    static FastStart f;
    memset(&f, 0, sizeof(f));
    f.kind = (uint8_t)kind;
    f.clocks = true;
    f.bit_addr = p.flash_addr;
    f.bit_len = p.info.bit_len;
    f.app_addr = aaddr;
    f.app_len = p.stage_len;
    f.app_dest = CFW_APP_ADDR;
    f.hand_len = hl;
    memcpy(f.hand, page, hl);
    legacy_clock_plan(f.clk_chan, f.clk);
    static uint8_t rec[FSR_MAX];
    uint32_t n = faststart_encode(f, rec, sizeof(rec));
    if (!n) {
        *why = "the fast-start record breaks a range rule";
        return false;
    }
    FwWriteResult res;
    if (!fw_write_faststart(fl, rec, n, &res)) {
        *why = res.why;
        return false;
    }
    printf("[host] fast start: %s record written (bitstream 0x%x, application 0x%x + 0x%x, hand-over %u bytes, %u erase)\n", kind == FSR_PERSISTENT ? "persistent" : "one-shot",
           (unsigned)f.bit_addr, (unsigned)f.app_addr, (unsigned)f.app_len, (unsigned)hl, (unsigned)res.erases);
    return true;
}

void legacy_fast_clear(void)
{
    Flash *fl = get_flash();
    if (!fl) {
        return;
    }
    guard_wait_idle();                                           // the flash has one big writer at a time (the recovery copy is written in the background after an update)
    FwWriteResult res;
    if (!fw_clear_faststart(fl, &res)) {
        printf("[host] fast start: the record could not be cleared: %s\n", res.why);
    } else if (res.erases) {
        printf("[host] fast start: record cleared\n");
    }
}

// The boot ROM's marker of a fast start (host/bootrom/bootrom.c FS_MARK0 / FS_MARK1, DDR2 0xFF40 / 0xFF44): after a fast start that fell back to this host, or one the
// boot ROM gave up after it had written that form ahead of the used word (the used word did not program, or the clock bytes timed out), it holds FS_MARK0 = 0 and
// FS_MARK1 = ~"FTST"; nothing else in the host application, its loader or the guard blocks (0xFF60-0xFFFF) addresses 0xFF40-0xFF47. A record that cannot be read
// counts as no unused one-shot; the console says so.
#define FSR_MARK_VALUE 0x54535446u
bool legacy_fast_failed(void)
{
    volatile uint32_t *m = (volatile uint32_t *)0x0000FF40u;
    bool bit_failed = m[0] == 0 && m[1] == ~FSR_MARK_VALUE;
    if (bit_failed) {
        m[1] = 0;
    }
    bool rec_failed = false;
    Flash *fl = get_flash();
    static uint8_t rec[FSR_MAX];
    if (fl && fw_read_faststart(fl, rec, sizeof(rec))) {
        rec_failed = faststart_oneshot_pending(rec, sizeof(rec));
    } else {
        printf("[host] fast start: the record could not be read (%s)\n", fl ? "flash read failed" : "no flash");
    }
    printf("[host] fast start: record unused %d, marker %d\n", rec_failed, bit_failed);
    return bit_failed || rec_failed;
}

// A start of a stock firmware (menu or direct, D7/D9): the one-shot record, then the ESP32 power cycle, so the firmware is configured within a power-on's time and finds the keyboard board
// (T290 P5). Returns only when it did not happen (the record is cleared again): the caller goes on with legacy_jump.
bool legacy_fast_oneshot(const LegacyPlan &p, const char **why, core_progress_t cb, void *ctx)
{
    if (!legacy_fast_arm(p, FSR_ONESHOT, why, cb, ctx)) {
        return false;
    }
    if (!esp_power_cycle(why)) {
        legacy_fast_clear();
        return false;
    }
    printf("[host] fast start: power cycle requested\n");
    for (int i = 0; i < 50; i++) {
        vTaskDelay(pdMS_TO_TICKS(100));                          // the power goes within moments
    }
    printf("[host] fast start: the power did not go within 5 s, starting from here\n");   // T290 S5: no endless wait on a dead ESP32
    legacy_fast_clear();
    *why = "the power cycle did not happen";
    return false;
}
