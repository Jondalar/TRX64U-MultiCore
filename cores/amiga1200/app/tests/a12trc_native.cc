// The native builds of the Amiga 1200's app (cores/amiga1200/app/tests/units.sh, A12): weak stand-ins of the base symbols amiga1200_trc.cc reaches by a weak
// reference (diag.cc, fm_fs.cc and the fast seek library are not in these builds, and Mach-O links no weak reference that nothing defines). test_a12trc.cc
// defines its own.
#include "fastseek_api.h"

__attribute__((weak)) int diag_log_tail(char *, int) { return 0; }
__attribute__((weak)) const FastSeekApi *fastseek_table(void) { return 0; }
__attribute__((weak)) void fm_fs_set_fastseek(const FastSeekApi *) { }
