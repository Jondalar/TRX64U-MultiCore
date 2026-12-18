// A read-only walk over the FAT12/16 cluster chain of one file on a volume, to tell whether the file lies in ONE run
// of clusters and where (T115 D2). The volume is the flash drive: its sectors are linear from the drive's start, so a
// contiguous file is also contiguous in the SPI flash and the FPGA can load a bitstream from its first byte.
// Pure code: the bytes come through a read callback, so tests/hostapp/test_fatwalk.cc runs it over a fake image.
#ifndef HOST_FATWALK_H
#define HOST_FATWALK_H

#include <stdint.h>

typedef enum {
    FAT_OK = 0,
    FAT_ERR_IO,          // the read callback failed
    FAT_ERR_GEOMETRY,    // no FAT12/16 boot sector
    FAT_ERR_FRAGMENTED,  // the chain leaves the run of consecutive clusters
    FAT_ERR_SIZE,        // the chain is shorter or longer than the file's size needs
    FAT_ERR_CLUSTER      // a start cluster, a free or bad cluster in the chain, out of range
} fat_result_t;

const char *fat_result_str(fat_result_t r);

// Reads n bytes at byte offset `off` from the start of the volume.
typedef bool (*fat_read_t)(void *ctx, uint32_t off, void *buf, uint32_t n);

struct FatGeo {
    uint32_t bps, spc;        // bytes per sector, sectors per cluster
    uint32_t csize;           // bytes per cluster
    uint32_t fat_off;         // byte offset of the first FAT
    uint32_t data_off;        // byte offset of cluster 2
    uint32_t nclust;          // clusters in the data area (numbered 2 ... nclust + 1)
    int fatbits;              // 12 or 16
    uint32_t root_off;        // byte offset of the fixed root directory (FAT12/16)
    uint32_t root_ents;       // its entries
};

// Parses the boot sector at offset 0. FAT32 and exFAT are refused.
fat_result_t fat_geometry(fat_read_t rd, void *ctx, FatGeo *g);

// The file of `size` bytes whose first cluster is `first`: the chain must be first, first + 1, ... for exactly
// ceil(size / csize) clusters and then end. On FAT_OK *vol_off is the byte offset of its first byte from the start of
// the volume: data_off + (first - 2) * csize. The flash address is the drive's start address plus that (D2).
fat_result_t fat_contiguous(const FatGeo *g, fat_read_t rd, void *ctx, uint32_t first, uint32_t size, uint32_t *vol_off);

// The bytes a file of `size` bytes takes when it lies in one run of clusters: whole clusters.
uint32_t fat_run_bytes(const FatGeo *g, uint32_t size);

// The longest run of free clusters (FAT entry 0) in the data area, in clusters; *run gets it. A read-only walk of the FAT: the number a file that needs ONE
// run (f_expand) can use, not the sum of the free clusters.
fat_result_t fat_largest_free(const FatGeo *g, fat_read_t rd, void *ctx, uint32_t *run);

// The text for a start that is refused because the flash drive has no free run of `size` bytes in one piece (f_expand: FR_DENIED).
void fat_no_run_text(char *out, unsigned max, const FatGeo *g, uint32_t size);

// ---- T327: the whole drive in one read-only walk -----------------------------------------------------------------------------------------------
// Every directory and file of the volume (long names read), the owner of every cluster, the clusters the FAT marks used that no file or directory holds
// (lost), the free runs. Pure: the bytes come through the same read callback.
#define FAT_PATH_MAX 96

struct FatEnt {
    char path[FAT_PATH_MAX];  // "/legacy/fullcore.bit": from the volume's root, long names
    bool dir;
    bool ascii;               // false: the name has a character outside 0x20-0x7E (a compaction cannot write it back)
    bool one_run;             // a file: its chain is first, first + 1, ... for exactly the clusters its size needs
    uint32_t size;            // bytes (a folder: 0)
    uint32_t first;           // first cluster (0: an empty file)
    uint32_t clusters;        // clusters in the chain
};

struct FatScan {
    FatGeo g;
    uint32_t used, free_sum, largest_free, bad;   // clusters: used by a file or folder or lost, free (entry 0), the longest free run, marked bad
    uint32_t lost, lost_chains;                   // used by nothing, and the chains they form (a chain that runs into a file's clusters is not counted as freeable)
    uint32_t lost_freeable;                       // lost clusters in chains fat_free_lost can free (each ends in an end mark and touches no file)
    uint32_t crosslinked;                         // clusters claimed by two chains
    uint32_t chain_errors;                        // chains that leave the volume, loop or end in a free or bad cluster
    int n;                                        // entries filled
    bool overflow;                                // more entries than the caller's array holds (the numbers are still those of the whole FAT)
    uint8_t *owner;                               // per cluster 2 ... nclust + 1 (index c - 2): 0 free, 1 lost, 2 bad, 3 chain error, else entry index + 4 (capped at 255); malloc'd, fat_scan_free frees it
    uint32_t *lost_head;                          // first cluster of each freeable lost chain (lost_chains_freeable entries), malloc'd
    uint32_t nlost_head;
};

// Walks the volume. ent[0..cap). false only when the volume cannot be read or is no FAT12/16 (fat_result in *why).
fat_result_t fat_scan(fat_read_t rd, void *ctx, FatEnt *ent, int cap, FatScan *s);
void fat_scan_free(FatScan *s);
// The class of cluster c (2 ...): owner[] as above, mapped by the caller.

#endif
