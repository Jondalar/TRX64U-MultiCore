// T351: the installer's page functions (vendor/gideon update_u2p/trxpages.cc) drawn on the Mac in seconds, with made-up data and the longest names. Fails when a page draws outside its columns.
//   c++ -std=gnu++11 -Ivendor/gideon/software/application/update_u2p tests/updater/pages_dump.cc vendor/gideon/software/application/update_u2p/trxpages.cc -o /tmp/pages_dump
//   /tmp/pages_dump > /tmp/pages.txt && python3 tools/installer_screen.py --render /tmp/pages.txt /tmp/pages.png
// The pages with real data are the emulator's (tests/updater/emu_t351.sh).
#include "trxpages.h"
#include <stdio.h>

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
            if (y >= PG_TOP && code[y][x] != ' ' && (x < 2 || x > 37)) {
                fprintf(stderr, "FAIL: %s: row %d column %d is not empty\n", name, y, x);
                fails++;
            }
        }
        printf("\n");
    }
}

int main()
{
    pg_init(cell, "Installer 0.4.0");
    pg_frame();
    const char *t1[] = { "Use CRSR key", "to select where", "MultiCore lives", "SanDisk Ultra X" }, *a1[] = { "/SD         3.2 GB", "/USB0/Part1 7.9 GB", "/USB1        58 GB" };
    pg_step(1, 9); pg_bar(1, 35); pg_question("Install Medium", t1, 4, a1, 3, 1); page("medium, long names");
    const char *a2[] = { "/SD    3.2 GB", "/USB0  7.9 GB", "/USB1   58 GB", "/USB2  512 MB", "/USB3  1.0 GB", "/USB4  2.0 GB", "/USB5  4.0 GB" };
    pg_question("Install Medium", t1, 4, a2, 7, 6); page("medium, seven of them");
    pg_step(5, 9); pg_bar(5, 35);
    pg_head(PG_WHITE, "Ready to install");
    pg_row(1, PG_GREY, "/USB0/Part1: backup, 128 cores");
    pg_row(2, PG_GREY, "Power on: Old firmware"); pg_right(2, PG_GREY, "+ settings"); pg_row(3, PG_GREY, "Keep your old update file at hand.");
    pg_row(4, PG_YELLOW, "Writes the flash. The warranty of"); pg_row(5, PG_YELLOW, "Gideon and Commodore ends.");
    const char *a3[] = { "Cancel", "Install" };
    pg_pair(0, 20, a3, 2, 0); page("summary");
    pg_step(8, 9); pg_head(PG_WHITE, "Writing the flash"); pg_row(2, PG_YELLOW, "DO NOT SWITCH OFF!"); pg_row(4, PG_GREY, "Application"); pg_row(5, PG_CYAN, "212 / 410");
    for (int i = 0; i < 8; i++) { pg_bar(200 + i, 280); }
    pg_bar(100, 280);                                       // never back
    page("bar at 207 of 280");
    if (code[16][3 + 25] != PG_TIP_A + 7) { fprintf(stderr, "FAIL: the bar is not at 207 pixels\n"); fails++; }
    const char *t2[] = { "Where MultiCore", "keeps its own settings.", "The old firmware's settings are not", "touched. The backup has them too." }, *a4[] = { "Flash (built in)", "MultiCore folder" };
    pg_question("Settings", t2, 4, a4, 2, 1); page("settings, a partition");
    // a failed flash step over an installed MultiCore whose application is still in the memory (flash_failed, ours): no emulator run gets here
    const char *a5[] = { "Start it now", "Try again" };
    pg_head(PG_YELLOW, "Flash NOT complete: application"); pg_row(1, PG_YELLOW, "Do not switch off! MultiCore starts"); pg_row(2, PG_GREY, "from memory. Run this file again");
    pg_row(3, PG_GREY, "then, or the backup"); pg_row(4, PG_GREY, "TRXBK_20261227_000.CFW."); pg_pair(5, PG_X, a5, 2, 0); page("flash failed over MultiCore");
    pg_step(9, 9); pg_bar(1, 1); pg_head(PG_WHITE, "Installed"); page("full");
    fprintf(stderr, "pages_dump: %d FAIL\n", fails);
    return fails != 0;
}
