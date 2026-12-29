// T327: hostfs.cc's HostFo::open_slot forwards to fh_board_open_slot (flashhealth_board.cc, the board's flash drive). The media benches have no
// flash drive with slots: null is FoFs::open_slot's own default ("no slot here"), so the file is written the plain way.
#include <stdint.h>
class File;
File *fh_board_open_slot(const char *, uint32_t, uint32_t) { return 0; }
bool fh_board_cache_save(const char *, const void *, uint32_t, uint32_t) { return false; }
// T327 review 2: hostfs.cc takes the flash drive's lock (guardnote.h) for every write to /Flash; the media benches have no other task, so it is always free
bool fdrive_try(const char *) { return true; }
void fdrive_give(void) { }
const char *fdrive_holder(void) { return 0; }
// hostfs.cc's gate round host.cfg's write (hostfs_install_flash_gate): the media benches have no host.cfg
void hostcfg_set_write_gate(bool (*)(void), void (*)(void)) { }
// hostfs.cc (T352) asks the network drives why a copy or a write failed: the media benches have none
bool netdrive_why(const char *, bool, char *out, int) { out[0] = 0; return false; }
