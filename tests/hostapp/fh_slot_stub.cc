// T327: hostfs.cc's HostFo::open_slot forwards to fh_board_open_slot (flashhealth_board.cc, the board's flash drive). The media benches have no
// flash drive with slots: null is FoFs::open_slot's own default ("no slot here"), so the file is written the plain way.
#include <stdint.h>
class File;
File *fh_board_open_slot(const char *, uint32_t, uint32_t) { return 0; }
