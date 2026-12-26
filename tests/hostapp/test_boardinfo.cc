// T53 8.1 D3, D4: boardinfo.cc - the texts of F8 tab 1's "Board" box (the part, the flash chip from its JEDEC ID, the two identifiers) and the report line (no identifier).
#include "boardinfo.h"
#include "flashregion.h"
#include <stdio.h>
#include <string.h>

static int checks, fails;
#define CHECK(c) do { checks++; if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

static BoardRaw raw(uint32_t type, uint8_t m, uint8_t ty, uint8_t cap)
{
    BoardRaw r;
    memset(&r, 0, sizeof(r));
    r.caps = type << FWR_TYPE_SHIFT;
    r.jedec_ok = true; r.jedec[0] = m; r.jedec[1] = ty; r.jedec[2] = cap;
    return r;
}

int main()
{
    BoardText t;
    // the part
    BoardRaw r = raw(2, 0xEF, 0x40, 0x18);
    boardinfo_text(r, &t);
    CHECK(!strcmp(t.fpga, "XC7A50T") && !strcmp(t.flash, "Winbond W25Q128, 16 MB"));
    r.caps = 3u << FWR_TYPE_SHIFT;
    boardinfo_text(r, &t);
    CHECK(!strcmp(t.fpga, "XC7A100T"));
    r.caps = 1u << FWR_TYPE_SHIFT;
    boardinfo_text(r, &t);
    CHECK(!strcmp(t.fpga, "unknown (type 1)"));
    // the other W25Q sizes (the codes tester() of w25q_flash.cc takes)
    static const struct { uint8_t cap; const char *txt; } w[] = { { 0x14, "Winbond W25Q80, 1 MB" }, { 0x15, "Winbond W25Q16, 2 MB" }, { 0x16, "Winbond W25Q32, 4 MB" }, { 0x17, "Winbond W25Q64, 8 MB" }, { 0x18, "Winbond W25Q128, 16 MB" } };
    for (auto &x : w) {
        BoardRaw q = raw(2, 0xEF, 0x40, x.cap);
        boardinfo_text(q, &t);
        CHECK(!strcmp(t.flash, x.txt));
    }
    // a chip that is not one of them: its hex ID
    BoardRaw q = raw(2, 0xEF, 0x70, 0x18);
    boardinfo_text(q, &t);
    CHECK(!strcmp(t.flash, "Winbond, ID 70 18, 16 MB"));
    q = raw(2, 0x7F, 0x12, 0x34);
    boardinfo_text(q, &t);
    CHECK(!strcmp(t.flash, "ID 7f 12 34"));
    q = raw(2, 0xC2, 0x20, 0x18);
    boardinfo_text(q, &t);
    CHECK(!strcmp(t.flash, "Macronix, ID 20 18, 16 MB"));
    q.jedec_ok = false;
    boardinfo_text(q, &t);
    CHECK(!strcmp(t.flash, "not available"));
    // the identifiers: the DNA is 57 bits = 15 digits, most significant first (bit 56 is bit 0 of the top byte); the flash ID is 8 bytes = 16 digits, the last byte first
    r = raw(2, 0xEF, 0x40, 0x18);
    boardinfo_text(r, &t);
    CHECK(!strcmp(t.fpga_id, "not available") && !strcmp(t.flash_id, "not available") && !t.fpga_id_ok && !t.flash_id_ok);   // an older host gateware, a flash that did not answer
    r.dna_ok = true;
    const uint8_t dn[8] = { 0xB7, 0xF0, 0xE1, 0x96, 0x3C, 0x5A, 0xA5, 0x01 };
    memcpy(r.dna, dn, 8);
    boardinfo_text(r, &t);
    CHECK(!strcmp(t.fpga_id, "1a55a3c96e1f0b7") && t.fpga_id_ok);
    r.dna[7] = 0xFF;                                      // bits 63:57 are 0 in the gateware; whatever came, the text is of 57 bits
    boardinfo_text(r, &t);
    CHECK(!strcmp(t.fpga_id, "1a55a3c96e1f0b7"));
    r.dna[7] = 0x00;
    boardinfo_text(r, &t);
    CHECK(!strcmp(t.fpga_id, "0a55a3c96e1f0b7"));
    r.serial_ok = true;
    const uint8_t sn[8] = { 0x5B, 0xC1, 0x9E, 0x77, 0x02, 0xD4, 0x6A, 0x31 };
    memcpy(r.serial, sn, 8);
    boardinfo_text(r, &t);
    CHECK(!strcmp(t.flash_id, "316ad402779ec15b") && t.flash_id_ok);
    // the report line: part, chip, the regions in use; neither identifier
    char line[256];
    r.caps = 3u << FWR_TYPE_SHIFT;
    boardinfo_report_line(r, line, sizeof(line));
    CHECK(!strcmp(line, "XC7A100T, flash Winbond W25Q128, 16 MB; bitstream 0x000000, recovery 0x380000, record 0x3bf000, application 0x3c0000 (1792 KB), drive 0x580000"));
    CHECK(!strstr(line, "1a55a3c96e1f0b7") && !strstr(line, "316ad402779ec15b"));
    r.caps = 2u << FWR_TYPE_SHIFT;
    boardinfo_report_line(r, line, sizeof(line));
    CHECK(!strcmp(line, "XC7A50T, flash Winbond W25Q128, 16 MB; bitstream 0x000000, recovery 0x1e0000, record 0x21f000, application 0x220000 (1920 KB), drive 0x400000"));
    r.caps = 0;
    boardinfo_report_line(r, line, sizeof(line));
    CHECK(!strcmp(line, "unknown (type 0), flash Winbond W25Q128, 16 MB; no supported part: nothing is written"));
    printf("%d checks, %d failed\n", checks, fails);
    return fails != 0;
}
