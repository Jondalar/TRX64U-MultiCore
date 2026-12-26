/*
 * T355: the stub of the packed host application (docs/specs/T355-packed-host-application.md, tools/hostpack.py).
 *
 * The boot ROM (host/bootrom/bootrom.c) copied this image to its load address, as it copies every image, and jumped to the first word. What follows the
 * stub is the host application as one LZ4 block. The stub
 *   1. unpacks it to its own address, with every length and offset checked (a damaged block ends in an error, never in a write outside the output),
 *   2. checks the Fletcher pair of the unpacked words (sum, sum of sums) against the descriptor (the stamp fields are left out, tools/hostpack.py),
 *   3. fills the instruction cache with lines of the stub (the core has no fence.i; the unpacked code was never fetched, but an earlier run's lines may be there),
 *   4. jumps to the application's own start address.
 * A failure never starts the application. The way back is the one the boot ROM takes when the application is not the host's own (bootrom.c guard_recover):
 * the recovery program from its slot below the application (flash 0x1E0000, or 0x3A0000 on a 100T board), with the same record, size limit and CRC-32 trailer.
 * Without a usable recovery program the stub waits for a JTAG image as the boot ROM does at its end.
 *
 * rv32i only: no multiplication, no division, no library. Everything is local to stub_main (no .data, no .bss), so the image needs no relocation and no clearing.
 * The timestamps of the boot ROM's millisecond timer go to DDR2 0xFF20.. (T355_BLK) for the host application's boot timing line.
 */
#include <stdint.h>

#define IO8(a)              (*(volatile uint8_t *)(a))
#define IO32(a)             (*(volatile uint32_t *)(a))
#define DDR32(a)            (*(volatile uint32_t *)(a))
#define ITU_BASE            0x10000000u
#define ITU_BUTTON_REG      IO8(ITU_BASE + 0x0A)
#define CAPABILITIES(n)     IO8(ITU_BASE + 0x0C + (n))
#define CAPAB_FPGA_TYPE     0x30000000u
#define UART_DATA           IO8(ITU_BASE + 0x10)
#define UART_FLAGS          IO8(ITU_BASE + 0x12)
#define UART_TX_FULL        0x10
#define ITU_MS_HI           IO8(ITU_BASE + 0x22)
#define ITU_MS_LO           IO8(ITU_BASE + 0x23)
#define SPI_FLASH_DATA      IO8(0x10060200)
#define SPI_FLASH_DATA_32   IO32(0x10060200)
#define SPI_FLASH_CTRL      IO8(0x10060208)
#define SPI_FORCE_SS        0x01
#define SPI_LEVEL_SS        0x02

/* what the boot ROM leaves in DDR2 (bootrom.c) */
#define BOOT_MAGIC_LOCATION DDR32(0x0000FFFC)
#define BOOT_MAGIC_JUMPADDR DDR32(0x0000FFF8)
#define BOOT_MAGIC_VALUE    0x1571BABEu
#define RES(n)              DDR32(0x0000FFC0 + 4 * (n))
#define GUARD(n)            DDR32(0x0000FF80 + 4 * (n))
enum { R_MAGIC, R_STATUS, R_SOURCE };
#define RES_VALID           0x54313552u
#define SRC_FLASH           1
enum { ST_GUARD = 9, ST_GUARD_STOP = 10 };
enum { G_MAGIC, G_VERDICT, G_REC_LEN, G_REC_CRC, G_LEN, G_CRC, G_IFACE, G_RECOVERY };
enum { V_CRC = 4 };
enum { RV_STARTED = 1, RV_EMPTY = 2, RV_INVALID = 3, RV_CRC = 4 };
#define GUARD_VALID         0x54323635u

/* the recovery slot, as the boot ROM reads it */
#define FLASH_APPL          0x220000u
#define FLASH_APPL_100T     0x3C0000u
#define RECOVERY_BELOW      0x40000u
#define RECORD_BELOW        0x1000u
/* The block the recovery program wrote when it started this image (guardimg.h): word 0 its magic, word 1 the medium the image came from. */
#define REC(n)              DDR32(0x0000FF60u + 4 * (n))
#define REC_MAGIC           0x31564352u         /* "RCV1", guardimg.h GUARDIMG_RECOVERY_MAGIC */
#define REC_REJECTED        0x58564352u         /* "RCVX", guardimg.h GUARDIMG_REJECTED_MAGIC */
#define MAX_REC_SIZE        (RECOVERY_BELOW - RECORD_BELOW - 12 - 4)
#define DDR_SIZE            0x04000000u

/* the timing block: the host application reads it once (hostapp.cc), the words are milliseconds of the ITU timer (16 bit, since the configuration) */
#define T355_BLK            0x0000FF20u
#define T355_MAGIC          0x35353354u         /* "T355" */
enum { T_MAGIC, T_ENTRY, T_UNPACKED, T_CHECKED, T_JUMP, T_IN, T_OUT, T_FLAGS };

#define HPK_MAGIC           0x314B5048u         /* "HPK1" */
#define HPK_SKIPS           8
#define HPK_ALGO            1
#define STACK_RESERVE       0x400u              /* tools/hostpack.py STUB_STACK: the stack grows down from the stub's first word */

struct desc {
    uint32_t magic, algo, out_addr, out_len, run, in_off, in_len, sum, sum2, nskip;
    uint32_t skip[HPK_SKIPS][2];                /* byte offset and length in the unpacked image */
};

/* the first word is the jump to the start, the descriptor follows (the packer fills it in), then the start: interrupts off as crt0 does, a stack of our own */
__asm__(".section .text.entry,\"ax\",@progbits\n"
        ".globl _start\n"
        "_start:\n"
        "    j stub_start\n"
        ".section .desc,\"a\",@progbits\n"
        ".globl hpk_desc\n"
        "hpk_desc:\n"
        "    .space 104\n"
        ".text\n"
        ".globl stub_start\n"
        "stub_start:\n"
        "    csrrci zero, mstatus, 8\n"
        "    csrw mie, zero\n"
        "    la sp, _start\n"
        "    call stub_main\n"
        "1:  j 1b\n");
extern const struct desc hpk_desc;
extern char _start[];

static void outbyte(int c)
{
    while (UART_FLAGS & UART_TX_FULL)
        ;
    UART_DATA = c;
}

static void my_puts(const char *s)
{
    while (*s)
        outbyte(*(s++));
}

static void hexword(uint32_t v)
{
    for (int i = 28; i >= 0; i -= 4)
        outbyte("0123456789ABCDEF"[(v >> i) & 15]);
}

static void decimal(uint32_t v)
{
    static const uint32_t pw[10] = { 1000000000u, 100000000u, 10000000u, 1000000u, 100000u, 10000u, 1000u, 100u, 10u, 1u };
    int started = 0;
    for (int i = 0; i < 10; i++) {
        int d = 0;
        while (v >= pw[i]) {
            v -= pw[i];
            d++;
        }
        if (d || started || i == 9) {
            outbyte('0' + d);
            started = 1;
        }
    }
}

static uint32_t ms_now(void)
{
    uint16_t a, b;
    do {
        a = ((uint16_t)ITU_MS_HI << 8) | ITU_MS_LO;
        b = ((uint16_t)ITU_MS_HI << 8) | ITU_MS_LO;
    } while (a != b);
    return a;
}

/* ---- LZ4 ---------------------------------------------------------------------------------------------------------------------------------------------- */

enum { E_OK = 0, E_DESC, E_IN, E_LIT, E_OFF, E_MATCH, E_SIZE, E_CHECK };

#define OVERSHOOT 16        /* tools/hostpack.py OVERSHOOT: the blind copies write up to 15 bytes past the output (the descriptor check keeps them below the stub's stack) and read up to 15 past the block */

static inline void copy8(uint8_t *d, const uint8_t *s)
{
    uint8_t a0 = s[0], a1 = s[1], a2 = s[2], a3 = s[3], a4 = s[4], a5 = s[5], a6 = s[6], a7 = s[7];
    d[0] = a0; d[1] = a1; d[2] = a2; d[3] = a3; d[4] = a4; d[5] = a5; d[6] = a6; d[7] = a7;
}

/* n bytes from s to d, in chunks of 8 (so up to 7 more are written): the ranges must be at least 8 bytes apart */
static inline void copy_blind(uint8_t *d, const uint8_t *s, uint32_t n)
{
    do {
        copy8(d, s);
        d += 8;
        s += 8;
        n -= 8;
    } while ((int32_t)n > 0);
}

/* a long run: the head in bytes up to a word of d, then words when s is word aligned alike (a literal run's source is anywhere, a match with an offset of a
   multiple of 4 always is), then the tail in bytes. At least 4 bytes apart. */
static void copy_long(uint8_t *d, const uint8_t *s, uint32_t n)
{
    if (!(((uintptr_t)d ^ (uintptr_t)s) & 3)) {
        while ((uintptr_t)d & 3) {
            *d++ = *s++;
            n--;
        }
        while (n >= 4) {
            *(uint32_t *)d = *(const uint32_t *)s;
            d += 4;
            s += 4;
            n -= 4;
        }
    }
    while (n--)
        *d++ = *s++;
}

/* One LZ4 block of in_len bytes into out[0, out_len): E_OK when it ends exactly there. Every offset of the block is looked at before it is used: the literal run and
   the match stay inside the block and the output, the offset inside what is already written. The blind copies of short runs overshoot by up to 15 bytes on both
   sides (OVERSHOOT): the bytes after the output are overwritten by what follows, or are not the application's yet. */
static int lz4_decode(const uint8_t *ip, uint32_t in_len, uint8_t *obase, uint32_t out_len)
{
    const uint8_t *iend = ip + in_len;
    uint8_t *op = obase;
    uint8_t *oend = obase + out_len;

    for (;;) {
        uint32_t lit, ml, off, s;
        uint32_t tok;
        if (ip >= iend)
            return E_IN;
        tok = *ip++;
        lit = tok >> 4;
        if (lit == 15) {
            do {
                if (ip >= iend)
                    return E_IN;
                s = *ip++;
                lit += s;
            } while (s == 255);
        }
        if (lit > (uint32_t)(iend - ip) || lit > (uint32_t)(oend - op))
            return E_LIT;
        if (lit) {
            if (lit <= 8)
                copy8(op, ip);
            else
                copy_long(op, ip, lit);
            op += lit;
            ip += lit;
        }
        if (ip == iend)
            break;
        if (iend - ip < 2)
            return E_IN;
        off = ip[0] | ((uint32_t)ip[1] << 8);
        ip += 2;
        if (off == 0 || off > (uint32_t)(op - obase))
            return E_OFF;
        ml = tok & 15;
        if (ml == 15) {
            do {
                if (ip >= iend)
                    return E_IN;
                s = *ip++;
                ml += s;
            } while (s == 255);
        }
        ml += 4;
        if (ml > (uint32_t)(oend - op))
            return E_MATCH;
        const uint8_t *m = op - off;
        if (off >= 8 && ml <= 32) {
            copy_blind(op, m, ml);
        } else if (off >= 4 && ml > 32) {
            copy_long(op, m, ml);
        } else {
            for (uint32_t k = 0; k < ml; k++)
                op[k] = m[k];
        }
        op += ml;
    }
    return op == oend ? E_OK : E_SIZE;
}

/* ---- the check pair ----------------------------------------------------------------------------------------------------------------------------------- */

static void fletcher(const uint32_t *p, uint32_t n, uint32_t *s1, uint32_t *s2)
{
    uint32_t a = *s1, b = *s2;
    while (n >= 4) {
        uint32_t w0 = p[0], w1 = p[1], w2 = p[2], w3 = p[3];
        a += w0; b += a;
        a += w1; b += a;
        a += w2; b += a;
        a += w3; b += a;
        p += 4;
        n -= 4;
    }
    while (n--) {
        a += *p++;
        b += a;
    }
    *s1 = a;
    *s2 = b;
}

static int check_out(const struct desc *d, const uint8_t *out)
{
    const uint32_t *w = (const uint32_t *)out;
    uint32_t nw = (d->out_len + 3) >> 2, at = 0, a = 0, b = 0;
    for (uint32_t k = 0; k < d->nskip; k++) {
        uint32_t ws = d->skip[k][0] >> 2, we = (d->skip[k][0] + d->skip[k][1] + 3) >> 2;
        if (ws < at || we > nw)
            return E_DESC;
        fletcher(w + at, ws - at, &a, &b);
        at = we;
    }
    fletcher(w + at, nw - at, &a, &b);
    return (a == d->sum && b == d->sum2) ? E_OK : E_CHECK;
}

/* ---- the instruction cache ---------------------------------------------------------------------------------------------------------------------------- */

/* The core has no fence.i, and the cache (8 KB, direct mapped, lines of 16 bytes, host/cache_cfg_pkg.vhd) is not told about stores. 2048 nops of the stub's own text, run once,
   put a line of the stub (tags of the stub's address, never those of the application's link range) into every line of the cache: no line of an earlier run's code stays at the
   application's addresses. The way the repository does it elsewhere (hostzip_board.cc host_icache_sweep): code that is in the image already, no instruction written first. */
extern void hpk_sweep(void);
__asm__(".section .text.sweep,\"ax\",@progbits\n"
        ".balign 16\n"
        ".globl hpk_sweep\n"
        "hpk_sweep:\n"
        ".rept 2048\n"
        "nop\n"
        ".endr\n"
        "ret\n"
        ".text\n");

/* ---- the way back: the recovery program (bootrom.c guard_recover) ------------------------------------------------------------------------------------- */

static void flash_read_at(uint32_t addr)
{
    SPI_FLASH_CTRL = SPI_FORCE_SS | SPI_LEVEL_SS;
    SPI_FLASH_CTRL = SPI_FORCE_SS;
    SPI_FLASH_DATA = 0x03;
    SPI_FLASH_DATA = (uint8_t)(addr >> 16);
    SPI_FLASH_DATA = (uint8_t)(addr >> 8);
    SPI_FLASH_DATA = (uint8_t)addr;
}

static uint32_t crc_word(uint32_t crc, uint32_t w)
{
    crc ^= w;
    for (int k = 0; k < 32; k++)
        crc = (crc & 1) ? (crc >> 1) ^ 0xEDB88320u : crc >> 1;
    return crc;
}

/* Loads the recovery program and starts it. Returns only when none is usable: 1 empty, 2 invalid, 3 CRC trailer, 4 would overwrite this stub. */
static int start_recovery(uint32_t stub_lo, uint32_t stub_hi)
{
    uint32_t caps = ((uint32_t)CAPABILITIES(0) << 24) | ((uint32_t)CAPABILITIES(1) << 16) | ((uint32_t)CAPABILITIES(2) << 8) | CAPABILITIES(3);
    uint32_t appl = ((caps & CAPAB_FPGA_TYPE) == CAPAB_FPGA_TYPE) ? FLASH_APPL_100T : FLASH_APPL;
    uint32_t dest, length, run, crc;
    volatile uint32_t *d;

    flash_read_at(appl - RECOVERY_BELOW);
    dest = SPI_FLASH_DATA_32;
    length = SPI_FLASH_DATA_32;
    run = SPI_FLASH_DATA_32;
    if (length == 0xFFFFFFFFu) {
        SPI_FLASH_CTRL = 0;
        return 1;
    }
    if (length == 0 || length > MAX_REC_SIZE || (dest & 3) || dest < 0x10000u || dest > DDR_SIZE - length || run < dest || run - dest >= length) {
        SPI_FLASH_CTRL = 0;
        return 2;
    }
    if (dest < stub_hi && dest + length > stub_lo) {
        SPI_FLASH_CTRL = 0;
        return 4;
    }
    crc = 0xFFFFFFFFu;
    crc = crc_word(crc_word(crc_word(crc, dest), length), run);
    d = (volatile uint32_t *)dest;
    for (int32_t left = (int32_t)length; left > 0; left -= 4) {
        uint32_t w = SPI_FLASH_DATA_32;
        *(d++) = w;
        crc = crc_word(crc, w);
    }
    crc = ~crc;
    if (SPI_FLASH_DATA_32 != crc) {
        SPI_FLASH_CTRL = 0;
        return 3;
    }
    SPI_FLASH_CTRL = 0;
    __asm__ volatile ("fence" ::: "memory");
    (void)*(volatile uint32_t *)(dest + ((length + 3) & ~3u) - 4);
    my_puts("Running\n");
    ((void (*)(void))run)();
    return 0;
}

static void fail(int code, uint32_t stub_lo, uint32_t stub_hi)
{
    int r;
    my_puts("TRX64 host: the packed application does not unpack, code ");
    hexword(code);
    outbyte('\n');
    if (REC(0) == REC_MAGIC)                    /* the recovery program had started this image: it goes on behind the medium it came from */
        REC(0) = REC_REJECTED;
    GUARD(G_MAGIC) = GUARD_VALID;               /* the boot ROM has written all of this; the same values, so the host application reads them whole after a repair */
    RES(R_MAGIC) = RES_VALID;
    RES(R_SOURCE) = SRC_FLASH;
    GUARD(G_VERDICT) = V_CRC;
    RES(R_STATUS) = ST_GUARD;
    GUARD(G_RECOVERY) = RV_STARTED;
    my_puts("Guard: starting the recovery program\n");
    r = start_recovery(stub_lo, stub_hi);
    GUARD(G_RECOVERY) = (r == 1) ? RV_EMPTY : (r == 3) ? RV_CRC : RV_INVALID;
    RES(R_STATUS) = ST_GUARD_STOP;
    my_puts("No usable recovery program.\nWaiting for JTAG image.\n");
    for (;;) {
        if (BOOT_MAGIC_LOCATION == BOOT_MAGIC_VALUE) {
            uint32_t a = BOOT_MAGIC_JUMPADDR;
            BOOT_MAGIC_LOCATION = 0;
            ((void (*)(void))a)();
        }
    }
}

void stub_main(void)
{
    const struct desc *d = &hpk_desc;
    volatile uint32_t *t = (volatile uint32_t *)T355_BLK;
    uint32_t stub_lo = (uint32_t)(uintptr_t)_start - STACK_RESERVE;
    uint32_t t_entry = ms_now(), t1, t2, t3;
    int e;

    t[T_MAGIC] = 0;
    t[T_ENTRY] = t_entry;
    uint32_t stub_hi = (uint32_t)(uintptr_t)_start + d->in_off + d->in_len;
    if (d->magic != HPK_MAGIC || d->algo != HPK_ALGO || d->nskip > HPK_SKIPS || (d->out_addr & 3) || d->out_addr < 0x30000u || d->out_len == 0 || d->in_len == 0 ||
        d->out_addr + d->out_len + OVERSHOOT > stub_lo || stub_hi < stub_lo || (d->run < d->out_addr) || d->run - d->out_addr >= d->out_len) {
        fail(E_DESC, stub_lo, stub_hi);
    }
    e = lz4_decode((const uint8_t *)_start + d->in_off, d->in_len, (uint8_t *)d->out_addr, d->out_len);
    t1 = ms_now();
    if (e == E_OK)
        e = check_out(d, (const uint8_t *)d->out_addr);
    t2 = ms_now();
    if (e != E_OK)
        fail(e, stub_lo, stub_hi);
    __asm__ volatile ("fence" ::: "memory");
    (void)*(volatile uint32_t *)(d->out_addr + ((d->out_len + 3) & ~3u) - 4);       /* the stores are done in DDR2 before the first fetch */
    hpk_sweep();
    t3 = ms_now();
    t[T_UNPACKED] = t1;
    t[T_CHECKED] = t2;
    t[T_JUMP] = t3;
    t[T_IN] = d->in_len;
    t[T_OUT] = d->out_len;
    t[T_FLAGS] = 1;
    t[T_MAGIC] = T355_MAGIC;
    my_puts("TRX64 host app unpacked: ms entry ");
    decimal(t_entry);
    my_puts(" unpack +");
    decimal(t1 - t_entry);
    my_puts(" check +");
    decimal(t2 - t1);
    my_puts(" cache +");
    decimal(t3 - t2);
    my_puts(", run ");
    hexword(d->run);
    outbyte('\n');
    ((void (*)(void))(uintptr_t)d->run)();
    for (;;)
        ;
}
