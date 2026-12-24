// The critical sections of sd_card.cc for the multi-block test (T322): the shim takes the real itu.h and counts the SPI bytes clocked inside
// each ENTER_SAFE_SECTION / LEAVE_SAFE_SECTION pair, so the test can see that a transfer of many sectors does not hold the interrupts for its length.
#ifndef SDCRIT_ITU_H
#define SDCRIT_ITU_H
#include "../../../host-app/software/system/itu.h"
#undef ENTER_SAFE_SECTION
#undef LEAVE_SAFE_SECTION
void sd_crit_enter(void);
void sd_crit_leave(void);
#define ENTER_SAFE_SECTION sd_crit_enter();
#define LEAVE_SAFE_SECTION sd_crit_leave();
#endif
