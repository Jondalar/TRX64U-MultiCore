// T351: the installer's page functions (vendor/gideon update_u2p/trxpages.cc) drawn on the Mac in seconds, with made-up data and the longest names. Fails when a text of the
// body leaves its columns or a line of trxtexts.h is longer than a row (the unit installer_pages of tests/hostapp/run.sh).
//   c++ -std=gnu++11 -Ivendor/gideon/software/application/update_u2p tests/updater/pages_dump.cc vendor/gideon/software/application/update_u2p/trxpages.cc -o /tmp/pages_dump
//   /tmp/pages_dump > /tmp/pages.txt && python3 tools/installer_screen.py --render /tmp/pages.txt /tmp/pages.png --cols 3
// The pages with real data are the emulator's (tests/updater/emu_t351.sh).
#include "trxpages.h"
#include "trxtexts.h"
#include <stdio.h>
#include <string.h>

static uint8_t code[25][40], color[25][40];
static int fails;
static void cell(int x, int y, uint8_t c, uint8_t col)
{
    if (x < 0 || x >= 40 || y < 0 || y >= 25) {
        fprintf(stderr, "FAIL: cell %d,%d is outside the screen\n", x, y);
        fails++;
        return;
    }
    code[y][x] = c;
    color[y][x] = col;
}
static void page(const char *name)
{
    printf("\f%s\n", name);
    for (int y = 0; y < 25; y++) {
        for (int x = 0; x < 40; x++) {
            printf("%02x%x", code[y][x], color[y][x]);
            const bool blank = code[y][x] == ' ' || code[y][x] == PG_FULL;
            if (y >= PG_TOP && !blank && (x < 2 || x > 38)) {
                fprintf(stderr, "FAIL: %s: row %d column %d is not empty\n", name, y, x);
                fails++;
            }
        }
        printf("\n");
    }
}

static void fits(const char *const *t, int n)
{
    for (int i = 0; i < n; i++) {
        if (strlen(t[i]) > PG_W) {
            fprintf(stderr, "FAIL: longer than a row: %s\n", t[i]);
            fails++;
        }
    }
}

static void texts(const char *const *t, int n, int row)
{
    for (int i = 0; i < n; i++) {
        pg_text(row + i, PG_GREY, t[i]);
    }
}

int main()
{
    fits(TX_MEDIUM_NEW, 6); fits(TX_POWER, 6); fits(TX_FROM_MEM_OLD, 4); fits(TX_FROM_MEM_MC, 3);
    pg_init(cell, "MultiCore 0.4.0");
    pg_frame();

    pg_step(1, 9); pg_bar(1, 35); pg_head(PG_WHITE, TX_H_MEDIUM);
    pg_answer(0, "SD card", "/SD", "3.2 GB free", false); pg_answer(1, "SanDisk Ultra", "/USB0", "7.9 GB free", true); pg_answer(2, "Kingston DT", "/USB1", "58 GB free", false);
    texts(TX_MEDIUM_NEW, 6, 4); pg_foot(TX_FOOT_BACK, NULL); page("1 where to install");


    pg_step(2, 9); pg_bar(2, 35); pg_head(PG_WHITE, TX_H_FOLDER);
    pg_answer(0, "MultiCore", NULL, TX_FO_NEW, true); pg_answer(1, TX_FO_OTHER, NULL, "", false); pg_answer(2, "C64 Stuff", NULL, "", false);
    pg_answer(3, "Demos", NULL, "", false); pg_answer(4, "Games", NULL, "", false); pg_answer(5, "Music", NULL, "", false);
    char pos[24]; snprintf(pos, sizeof(pos), TX_FO_POS, 1, 6, 12);
    pg_text(7, PG_GREY, TX_FO_1); pg_text(8, PG_GREY, TX_FO_2); pg_text(9, PG_GREY, pos); pg_foot(TX_FOOT_BACK, NULL); page("2 folder");

    pg_step(2, 9); pg_head(PG_WHITE, TX_H_FOLDER_NEW);
    pg_text(0, PG_GREEN, "/Ultimate_"); pg_text(3, PG_GREY, TX_FO_NAME_1); pg_text(4, PG_GREY, TX_FO_NAME_2); pg_text(6, PG_YELLOW, TX_FO_BAD);
    pg_foot(TX_FOOT_NAME, NULL); page("2 new folder");
    pg_text(6, PG_YELLOW, TX_FO_NO); page("2 new folder, a name that cannot be used");

    pg_step(3, 9); pg_bar(3, 35); pg_head(PG_WHITE, TX_H_POWER);
    pg_answer(0, TX_POWER_OLD, NULL, "Commodore 1.2.1", true); pg_answer(1, TX_POWER_MENU, NULL, "MultiCore 0.4.0", false);
    texts(TX_POWER, 6, 3); pg_foot(TX_FOOT_BACK, NULL); page("3 power-on");

    pg_step(4, 9); pg_bar(4, 35); pg_head(PG_WHITE, TX_H_CORES);
    pg_answer(0, TX_YES_ALL, NULL, "22 cores, 77 MB", true); pg_answer(1, TX_NO, NULL, TX_GET_LATER, false);
    pg_text(3, PG_GREY, TX_FOUND); pg_text(4, PG_WHITE, "C128, C264, VIC-20, PET, Amiga,"); pg_text(5, PG_WHITE, "Amiga 1200, Atari 800, 15 more");
    pg_text(7, PG_GREY, "Not copied, for another FPGA: 2"); pg_text(9, PG_GREY, TX_F5_1); pg_text(10, PG_GREY, TX_F5_2); pg_foot(TX_FOOT_BACK, NULL); page("4 cores");

    pg_step(5, 9); pg_bar(5, 35); pg_head(PG_WHITE, TX_H_READY);
    pg_field(0, TX_MEDIUM, "SanDisk Ultra (/USB0)"); pg_field(1, TX_FOLDER_L, "MultiCore"); pg_field(2, TX_POWERON, "Commodore 1.2.1"); pg_field(3, TX_CORES, "22 cores, 77 MB");
    pg_field(4, TX_BACKUP, TX_BACKUP_ALL); pg_field(5, TX_BOARD, "XC7A100T"); pg_text(6, PG_GREY, TX_KEEP_FILE); pg_text(8, PG_YELLOW, TX_WARRANTY_1); pg_text(9, PG_YELLOW, TX_WARRANTY_2);
    static const char *const ans[2] = { TX_CANCEL, TX_INSTALL };
    pg_buttons(11, ans, 0); pg_foot(TX_FOOT_BACK, NULL); page("5 ready");

    pg_step(6, 9); pg_bar(14, 35); pg_head(PG_WHITE, TX_H_SAVING);
    pg_item(0, PG_NOW, TX_I_BACKUP, "2.1 / 4.2 MB"); pg_item(1, PG_WAIT, TX_I_COPY, "22 files"); pg_item(2, PG_WAIT, TX_I_FLASH, "4.4 MB");
    pg_text(4, PG_GREY, "To /USB0/MultiCore/cores:"); pg_text(5, PG_WHITE, "commodore-121.cor"); pg_text(7, PG_GREY, TX_COR_1); pg_text(8, PG_GREY, TX_COR_2); pg_text(9, PG_GREY, TX_COR_3);
    pg_foot(TX_FOOT_CANCEL, NULL); page("6 saving");

    pg_step(7, 9); pg_bar(20, 35); pg_head(PG_WHITE, TX_H_COPYING);
    pg_item(0, PG_DONE, TX_I_BACKUP, TX_CHECKED); pg_item(1, PG_NOW, TX_I_COPY, "9 / 22"); pg_item(2, PG_WAIT, TX_I_FLASH, "4.4 MB");
    pg_text(4, PG_WHITE, "Now: Commodore 128"); pg_text(5, PG_GREY, "c128.cor, 3.6 MB"); pg_text(7, PG_GREY, TX_READ_BACK_1); pg_text(8, PG_GREY, TX_READ_BACK_2);
    pg_foot(TX_FOOT_CANCEL, NULL); page("7 copying");

    pg_step(8, 9);
    for (int i = 0; i < 8; i++) { pg_bar(200 + i, 280); }
    pg_bar(100, 280);                                       // never back
    pg_head(PG_WHITE, TX_H_WRITING);
    pg_item(0, PG_DONE, TX_I_BACKUP, TX_CHECKED); pg_item(1, PG_DONE, TX_I_COPY, "22 / 22"); pg_item(2, PG_NOW, TX_I_FLASH, "212 / 410"); pg_text(4, PG_YELLOW, TX_DO_NOT_OFF);
    pg_part(6, PG_DONE, TX_P_APP, TX_VERIFIED); pg_part(7, PG_NOW, TX_P_BIT, TX_WRITING); pg_part(8, PG_WAIT, TX_P_REC, TX_WAITING); pg_text(10, PG_GREY, TX_PARTS); page("8 writing");
    if (code[10][3 + 25] != PG_TIP + 7) { fprintf(stderr, "FAIL: the bar is not at 207 pixels\n"); fails++; }

    pg_step(9, 9); pg_bar(1, 1); pg_head(PG_WHITE, TX_H_INSTALLED);
    pg_item(0, PG_DONE, TX_I_BACKUP, TX_CHECKED); pg_item(1, PG_DONE, TX_I_COPY, "22 / 22"); pg_item(2, PG_DONE, TX_I_FLASH, TX_VERIFIED);
    pg_text(4, PG_GREY, TX_REBOOTS); pg_text(6, PG_GREY, "It starts Commodore 1.2.1."); pg_text(7, PG_WHITE, TX_HOLD); pg_text(10, PG_GREY, TX_WAY_BACK);
    pg_text(11, PG_GREY, "Rebooting in 5 s."); page("9 installed");
    pg_rainbow(0); pg_tick(900); page("9 installed, the rainbow");

    // the pages that have no drawing
    pg_bar_reset(); pg_frame(); pg_step(0, 0); pg_head(PG_WHITE, TX_H_WAIT); pg_item(0, PG_DONE, TX_CHECK_FILE, TX_CHECKED); pg_item(1, PG_NOW, TX_READ_FLASH, ""); pg_item(2, PG_WAIT, TX_LOOKING, "");
    pg_text(4, PG_GREY, TX_WAIT_1); pg_text(5, PG_GREY, TX_WAIT_2); page("one moment");
    pg_step(6, 9); pg_head(PG_YELLOW, TX_H_REFUSED); pg_answer(0, TX_BACK, NULL, NULL, true); pg_text(2, PG_GREY, "The backup could not be written."); pg_text(3, PG_GREY, "Not enough room: TRXBK_0000.BIN");
    pg_text(4, PG_GREY, "Try another card or stick."); pg_text(6, PG_WHITE, TX_AS_IT_WAS); pg_foot(TX_FOOT_ONE, "XC7A50T"); page("refused");
    pg_step(8, 9); pg_head(PG_YELLOW, TX_H_FAILED); pg_answer(0, TX_START_NOW, NULL, NULL, true); pg_answer(1, TX_TRY_AGAIN, NULL, NULL, false);
    pg_text(3, PG_WHITE, "The application was not written."); pg_text(5, PG_YELLOW, TX_KEEP_ON); texts(TX_FROM_MEM_OLD, 4, 6); pg_foot(TX_FOOT, "XC7A50T"); page("flash failed");
    pg_step(0, 0); pg_head(PG_WHITE, TX_H_START_OLD); pg_text(2, PG_YELLOW, TX_KEEP_ON); page("start from memory");
    pg_step(5, 9); pg_head(PG_WHITE, TX_H_READY_UPD); pg_field(0, TX_PACKAGE, "MultiCore 0.4.1"); pg_field(1, TX_STAYS, TX_STAYS_WHAT); pg_field(2, TX_BACKUP, "made first, on /SD");
    pg_text(8, PG_YELLOW, TX_WARRANTY_1); pg_text(9, PG_YELLOW, TX_WARRANTY_2); static const char *const u[2] = { TX_CANCEL, TX_UPDATE }; pg_buttons(11, u, 1); pg_foot(TX_FOOT, "XC7A50T"); page("update");
    pg_head(PG_WHITE, TX_H_READY_REST); pg_field(0, TX_PACKAGE, "TRXBK_20261228_000 and a long tail"); pg_text(2, PG_WHITE, TX_REST_BOTH); pg_field(4, TX_BACKUP, "made first, on /USB0/Part1");
    pg_text(8, PG_YELLOW, TX_WRITES); static const char *const r[2] = { TX_CANCEL, TX_RESTORE }; pg_buttons(11, r, 0); pg_foot(TX_FOOT, "XC7A50T"); page("restore");
    pg_step(1, 9); pg_head(PG_WHITE, TX_H_MEDIUM);
    pg_answer(0, "A very long medium name", "/USB0/Part1", "7.9 GB", true); pg_answer(1, "SanDisk Ultra X", "/USB1/Part12", "1.9 TB", false); page("medium, long names");
    pg_answer(0, "Yes, all of them", NULL, "128 cores, 1.2 GB", true); page("cores, many");
    fprintf(stderr, "pages_dump: %d FAIL\n", fails);
    return fails != 0;
}
