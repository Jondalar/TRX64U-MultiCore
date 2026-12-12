// T294 D6, D7: the host's setup state in host.cfg and the items the setup wizard reads and sets there. The board side is hostsetup_board.cc (a ConfigStore
// [Setup], as hostvideo_board.cc keeps [Video]); the render bench and the menu simulator bring their own (tests/hostapp/host_rig.h).
#ifndef HOST_HOSTSETUP_H
#define HOST_HOSTSETUP_H

// D6: true while host.cfg has no mark: a new file, or one of a host before 0.3.2 ([Setup] Wizard = Not shown).
bool hs_wizard_due(void);
// Writes the mark ([Setup] Wizard = Shown): the wizard does not come by itself again.
void hs_wizard_mark(void);

// D7: the label of the item `item` of the host's store `section` (host.cfg [section]), as the file shows it; false when the host has no such choice item.
bool hs_item_get(const char *section, const char *item, char *out, int cap);
// Sets it to the value labelled `label` and writes host.cfg; false when the host has no such item or the item no such value.
bool hs_item_set(const char *section, const char *item, const char *label);

#endif
