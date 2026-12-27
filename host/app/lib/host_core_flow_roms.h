// T373 (#516): F8, Cores and ROMs, "Import ROMs from a folder", as one job: the folder is searched, a list says which core gets what and what is still missing, RETURN copies,
// the result is the same list. The sorting is romimport.cc's. No LVGL, no FreeRTOS.
#ifndef HOST_HOSTCORE_FLOW_ROMS_H
#define HOST_HOSTCORE_FLOW_ROMS_H

#include "host_core_flow_fileops.h"

#define HC_ROMS_DROP "trx64-rom-drop"    // the folder on a medium the web page puts dropped files into; it goes when the import ends
#define HC_ROMS_MARK "trx64-rom-drop.id" // the file in it that says this host made the folder; a folder without it (a person's) is neither used nor emptied
#define HC_ROMS_MARK_TEXT "TRX64 MultiCore made this folder for ROM files sent by the web page. It is emptied and deleted after the import.\n"

class HcJob;
// `cm`: the cores (coretable.h host_cores()); `folder`: what is searched; `drop`: the folder was filled by the page and is removed at the end.
HcJob *hc_roms_job(const HcFoEnv &e, CmFs &cm, const char *folder, bool drop);

// The page's side: makes <medium>/trx64-rom-drop, empty but for its mark. `medium` is the root of a volume, no folder. False with the reason: no such medium, the flash, not writable, a folder of that name that is not ours.
bool hc_roms_drop_root(const char *path);                       // "/SD", "/USB0", "/SD/Part2": the root of a volume that is there, and nothing else
bool hc_roms_drop_ours(FoFs &fs, const char *folder);          // it is there and has the mark
bool hc_roms_drop_open(FoFs &fs, CmFs &cm, const char *medium, char *folder, int cap, const char **why);

#endif
