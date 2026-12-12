// T294 D6, D7: the board side of hostsetup.h - the store [Setup] of /Flash/trx/host.cfg (the T163 store, as [Video] in hostvideo_board.cc) and the host's
// choice items by their labels, through the ConfigManager.
#include "hostsetup.h"
#include "config.h"
#include "hostcfg.h"
#include "init_function.h"
#include <stdio.h>
#include <strings.h>

#define CFG_SETUP_WIZARD 0x01

static const char *wizard_items[] = { "Not shown", "Shown" };

static struct t_cfg_definition setup_config[] = {
    { CFG_SETUP_WIZARD, CFG_TYPE_ENUM, "Wizard", "%s", wizard_items, 0, 1, 0 },
    { CFG_TYPE_END,     CFG_TYPE_END,  "",       "",   NULL,         0, 0, 0 }
};

class HostSetupConfig : ConfigurableObject {
public:
    void init()
    {
        cfg = ConfigManager :: getConfigManager()->register_store(0x48535402, "Setup", setup_config, this);
        cfg->set_effectuated();
    }
    // D9: only a host.cfg that was not there at this boot (a new installation; an update keeps the file); an unreadable one: no mark could be written, no wizard
    bool due() { return cfg && hostcfg_available() && hostcfg_is_new() && cfg->get_value(CFG_SETUP_WIZARD) == 0; }
    bool mark()
    {
        if (!cfg) {
            return false;
        }
        cfg->set_value(CFG_SETUP_WIZARD, 1);
        bool ok = hostcfg_save(cfg);              // the backend's save with its answer (ConfigStore::write gives none); the board always has the host.cfg backend
        if (ok) {
            cfg->set_need_flash_write(false);
        }
        return ok;
    }
};

static HostSetupConfig hostSetupConfig;
InitFunction init_hostsetupcfg("Host setup state", [](void *, void *) { hostSetupConfig.init(); }, NULL, NULL, 21);

bool hs_wizard_due(void) { return hostSetupConfig.due(); }
bool hs_wizard_mark(void) { return hostSetupConfig.mark(); }

static ConfigItem *choice(const char *section, const char *item, ConfigStore **store)
{
    ConfigStore *s = ConfigManager :: getConfigManager()->find_store(section);
    ConfigItem *it = s ? s->find_item(item) : 0;
    if (!it || it->definition->type != CFG_TYPE_ENUM || !it->definition->items) {
        return 0;
    }
    *store = s;
    return it;
}

bool hs_item_get(const char *section, const char *item, char *out, int cap)
{
    ConfigStore *s;
    ConfigItem *it = choice(section, item, &s);
    if (!it) {
        return false;
    }
    int v = it->getValue();
    if (v < it->definition->min || v > it->definition->max) {
        return false;
    }
    snprintf(out, cap, "%s", it->definition->items[v]);
    return true;
}

bool hs_item_set(const char *section, const char *item, const char *label)
{
    ConfigStore *s;
    ConfigItem *it = choice(section, item, &s);
    for (int v = it ? it->definition->min : 0; it && v <= it->definition->max; v++) {
        if (!strcasecmp(it->definition->items[v], label)) {
            s->set_value(it->definition->id, v);
            s->write();
            return true;
        }
    }
    return false;
}
