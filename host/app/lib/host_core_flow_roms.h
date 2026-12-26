// T373 (#516): F8, Cores and ROMs, "Import ROMs from a folder", as one job: the folder is searched, a list says which core gets what and what is still missing, RETURN copies,
// the result is the same list. The sorting is romimport.cc's. No LVGL, no FreeRTOS.
#ifndef HOST_HOSTCORE_FLOW_ROMS_H
#define HOST_HOSTCORE_FLOW_ROMS_H

#include "host_core_flow_fileops.h"

#define HC_ROMS_DROP "rom-import"        // the folder on a medium the web page puts dropped files into; it goes when the import ends

class HcJob;
// `cm`: the cores (coretable.h host_cores()); `folder`: what is searched; `drop`: the folder was filled by the page and is removed at the end.
HcJob *hc_roms_job(const HcFoEnv &e, CmFs &cm, const char *folder, bool drop);

// The page's side: makes <medium>/rom-import, empty. False with the reason: no such medium, the flash, not writable.
bool hc_roms_drop_open(FoFs &fs, CmFs &cm, const char *medium, char *folder, int cap, const char **why);

#endif
