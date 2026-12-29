// T378 S3: one .cor read by one host's sources (rom_sums_readers.py compiles this file against the released tags and against this tree): what cor_probe says, the check of every record
// against the manifest, and the ROM rows of record 6, one line each, so that the outputs of two files or two readers can be compared as text.
#include "coremaint.h"
#include "cor.h"
#if __has_include("romsum.h")
#include "romsum.h"
#endif
#include <stdio.h>
#include <string.h>
#include <string>
#include <vector>

struct File : CorSource {
    std::vector<uint8_t> d;
    uint32_t size() { return (uint32_t)d.size(); }
    bool read(uint32_t off, void *buf, uint32_t len) { if (off > d.size() || len > d.size() - off) return false; memcpy(buf, d.data() + off, len); return true; }
};

int main(int argc, char **argv)
{
    File f;
    CorInfo ci;
    const char *why = "";
    static CmRows rows;
    FILE *h = argc == 2 ? fopen(argv[1], "rb") : 0;
    if (!h) return 2;
    for (int c; (c = fgetc(h)) != EOF; ) f.d.push_back((uint8_t)c);
    fclose(h);
    const int r = cor_probe(f, ci);
    printf("probe %s\nname %s\n", r == COR_ERR_LARGE ? "a large core" : cor_result_str((cor_result_t)r), ci.name);
    const bool ok = cor_large_verify(f, ci, &why);
    printf("records %s\n", ok ? "whole" : why);
    if (!ci.size[COR_PART_DESC] || !cm_rows_from_record(f.d.data() + ci.off[COR_PART_DESC], ci.size[COR_PART_DESC], &rows)) { printf("no ROM rows\n"); return 0; }
    for (int i = 0; i < rows.n; i++) {
        const CmReq &q = rows.req[i];
        printf("rom %s: %s, %u %u %u, flags %d, set %d\n", q.role, q.names, (unsigned)q.sizes[0], (unsigned)q.sizes[1], (unsigned)q.sizes[2], q.flags & 15, q.set);          // bits 4 and up of a set (the version wanted) came with 0.4.0
    }
#ifdef COREAPP_ROMSUM_H
    static RomSum s[ROMSUM_MAX];
    const int n = ci.size[COR_PART_SUMS] ? romsum_parse(f.d.data() + ci.off[COR_PART_SUMS], ci.size[COR_PART_SUMS], s, ROMSUM_MAX) : 0;
    for (int i = 0; i < n; i++) printf("sum of rom %d: %02x%02x.. %s\n", s[i].rom, s[i].sha1[0], s[i].sha1[1], s[i].label);
#endif
    return 0;
}
