// T239.6 D10: the network settings of the Wi-Fi page are stored (the store's write goes to the flash): only the host's Wi-Fi flows call this, so it is the host's library and not the base's (wifinet.cc keeps the
// reads and the connection). The store is the one wifinet.cc reads (wifi_net_cfg_get).
#include "wifinet.h"
#include "config.h"
#include "network_interface.h"

bool wifi_net_cfg_set(const WifiNetCfg *c)
{
    ConfigStore *s = ConfigManager::getConfigManager()->find_store((uint32_t)0x57494649);
    if (!s) {
        return false;
    }
    s->set_value(CFG_NET_DHCP_EN, c->dhcp ? 1 : 0);
    s->set_string(CFG_NET_IP, c->ip);
    s->set_string(CFG_NET_NETMASK, c->netmask);
    s->set_string(CFG_NET_GATEWAY, c->gateway);
    s->set_string(CFG_NET_DNS, c->dns);
    s->write();
    s->effectuate();
    return true;
}
