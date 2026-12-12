// T294 D6, D7: the host's setup state in host.cfg and the items the setup wizard reads and sets there. The board side is hostsetup_board.cc (a ConfigStore
// [Setup], as hostvideo_board.cc keeps [Video]); the render bench and the menu simulator bring their own (tests/hostapp/host_rig.h).
#ifndef HOST_HOSTSETUP_H
#define HOST_HOSTSETUP_H

// D6, D9: true only at the first start of a new installation: host.cfg did not exist when this boot read it (hostcfg_is_new) and holds no mark yet. An update
// of an installed host (its host.cfg is there, with or without [Setup]) is never due.
bool hs_wizard_due(void);
// Writes the mark ([Setup] Wizard = Shown): the wizard does not come by itself again. False when the write did not land (host.cfg full, or the write
// failed): the caller then takes no first start, else the wizard would replace the auto core at every power-on (review S1).
bool hs_wizard_mark(void);

// D7: the label of the item `item` of the host's store `section` (host.cfg [section]), as the file shows it; false when the host has no such choice item.
bool hs_item_get(const char *section, const char *item, char *out, int cap);
// Sets it to the value labelled `label` and writes host.cfg; false when the host has no such item or the item no such value.
bool hs_item_set(const char *section, const char *item, const char *label);

#endif
