#!/usr/bin/env bash
# T53 8.3 F2: the range the status registers of a W25Q128 protect, worked out by w25q_protected() of vendor/gideon update_trx.cc (the lines between its BEGIN and END marks are compiled
# here, they use nothing of the board). The table is the datasheet's 7.1.8 (CMP = 0) and 7.1.9 (CMP = 1) for WPS = 0; the same values the emulator's model (ue2-core flash.rs) gives.
#   tests/updater/test_w25q_protected.sh
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SRC="$ROOT/vendor/gideon/software/application/update_u2p/update_trx.cc"
T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT
{ echo '#include <stdint.h>'; echo '#include <stdio.h>'; sed -n '/^\/\/ BEGIN w25q_protected/,/^\/\/ END w25q_protected/p' "$SRC"
cat <<'C'
static int bad;
static void want(uint8_t sr1, uint8_t sr2, uint32_t f, uint32_t t)
{
    uint32_t a = 9, b = 9;
    w25q_protected(sr1, sr2, &a, &b);
    if (a == b) { a = b = 0; }                       // an empty range: the position does not matter
    if (a != f || b != t) { bad++; printf("FAIL sr1 %02X sr2 %02X: %06X-%06X, wanted %06X-%06X\n", sr1, sr2, a, b, f, t); }
}
int main()
{
    want(0x00, 0x00, 0, 0);                          // nothing
    want(0x34, 0x00, 0, 0x400000);                   // TB, BP 101: the lock host/app/lib/flashlock.h sets
    want(0x24, 0x00, 0, 0x40000);                    // TB, BP 001: 256 KB at the bottom
    want(0x04, 0x00, 0xFC0000, 0x1000000);           // BP 001 at the top
    want(0x18, 0x00, 0x800000, 0x1000000);           // BP 110: 8 MB at the top
    want(0x38, 0x00, 0, 0x800000);                   // TB, BP 110
    want(0x1C, 0x00, 0, 0x1000000);                  // BP 111: all
    want(0x3C, 0x00, 0, 0x1000000);
    want(0x44, 0x00, 0xFFF000, 0x1000000);           // SEC, BP 001: the top 4 KB
    want(0x68, 0x00, 0, 0x2000);                     // SEC, TB, BP 010: the bottom 8 KB
    want(0x54, 0x00, 0xFF8000, 0x1000000);           // SEC, BP 101: the top 32 KB
    want(0x00, 0x40, 0, 0x1000000);                  // CMP with nothing protected: everything
    want(0x34, 0x40, 0x400000, 0x1000000);           // CMP: the complement of 0-3FFFFF
    want(0x04, 0x40, 0, 0xFC0000);                   // CMP: the complement of the top 256 KB
    want(0x1C, 0x40, 0, 0);                          // CMP with all: nothing
    want(0x80, 0x00, 0, 0);                          // SRP alone protects no range
    want(0x02, 0x01, 0, 0);                          // WEL and SRL are no range
    printf("%s: %d range checks\n", bad ? "FAIL" : "PASS", 17);
    return bad != 0;
}
C
} > "$T/t.cc"
c++ -std=gnu++14 -Wall -o "$T/t" "$T/t.cc"
"$T/t"
