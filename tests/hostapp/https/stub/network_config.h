// T239.4.2 Mac test: the NTP servers of the Network settings, as https_board.cc reads them.
#pragma once
#include <stdint.h>
#define CFG_NETWORK_NTP_EN   0x30
#define CFG_NETWORK_NTP_SRV1 0x32
#define CFG_NETWORK_NTP_SRV2 0x33
#define CFG_NETWORK_NTP_SRV3 0x34
class ConfigStore {
public:
    int ntp_en = 0;
    const char *srv[3] = { "pool.ntp.org", "europe.pool.ntp.org", "time.nist.gov" };
    int get_value(uint8_t id) { return id == CFG_NETWORK_NTP_EN ? ntp_en : 0; }
    const char *get_string(uint8_t id) { return srv[id - CFG_NETWORK_NTP_SRV1]; }
};
struct NetworkConfig {
    ConfigStore *cfg;
};
extern NetworkConfig networkConfig;
