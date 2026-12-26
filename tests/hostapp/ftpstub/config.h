#pragma once
#include <stdint.h>
#define CFG_NETWORK_FTP_SERVICE 1
#define CFG_NETWORK_PASSWORD 2
class ConfigurableObject;
class ConfigStore {
public:
    const char *password = "";
    int get_value(uint8_t) { return 1; }
    const char *get_string(uint8_t) { return password; }
    void addObject(ConfigurableObject *) { }
};
class ConfigurableObject {
public:
    ConfigStore *cfg = 0;
    virtual ~ConfigurableObject() { }
    virtual void effectuate_settings(void) { }
};
