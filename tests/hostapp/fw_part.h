// T53 F4: the host has no flash part until its capability source is set (flashregion.h): a test that writes or reads the flash regions names its part first.
#ifndef TESTS_HOSTAPP_FW_PART_H
#define TESTS_HOSTAPP_FW_PART_H

#include "flashregion.h"

// The part every test of the 50T line runs on (type 2); a test of the 100T sets its own source (test_flashregion.cc, test_txu.cc, test_corlarge.cc).
inline void test_use_part_50t(void)
{
    fw_caps_source_ref() = []() -> uint32_t { return FWR_TYPE_50T << FWR_TYPE_SHIFT; };
}

#endif
