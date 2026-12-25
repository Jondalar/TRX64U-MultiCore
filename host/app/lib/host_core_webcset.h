// T360 E: the settings of a core as its own description record names them (record 6 of the .cor, read by the SDK's descrec_parse), against the text of a
// <name>.cfg or a config. Pure: no file, no board. Generic: nothing here names a core (T192 D24); the rows, the choices and the rules are the record's.
#ifndef HOST_HOSTCORE_WEBCSET_H
#define HOST_HOSTCORE_WEBCSET_H

#include "descrec.h"

// Why a setting cannot be edited on the page ("" when it can): a list that the running core fills (pick), a row the core shows only while its state says so (show_state),
// a value a running core may override (lock_state), a file or folder that is picked on the board, a secret.
const char *webcset_why_ro(const Setting &s);

// The JSON of the settings from index `from` on, as {"store":...,"total":n,"next":k,"settings":[...]}: `next` is 0 when the list ends, else the index to ask for next (the answer
// is cut at `cap`, which is not a failure). `text` is the file's text (may be null: nothing is saved yet, every row shows its default). `ro` (not null, not ""): the whole
// list is read only for that reason (a config of the old media kind). Returns the length, -1 when not even one row fits.
int webcset_json(const DescRecord &d, const char *text, int len, const char *ro, int from, char *out, int cap);

// Sets `key` to `value` in `text` (len bytes, room for max with its 0): the key has to be a setting of the record the page may edit, a choice's value one of its labels (written as the
// record spells it), a text at most the setting's length with no control character. Every other line of the file (mounts, unknown keys, hidden settings, comments) stays.
// 0 done; 400 a value the setting does not take; 403 a setting the page may not edit (why says why); 404 no such setting; 413 the file does not hold it.
int webcset_set(const DescRecord &d, char *text, int *len, int max, const char *key, const char *value, const char **why);

// The value saved for `key` in the store's section ("" when the file has none); true when it is there.
bool webcset_value(const DescRecord &d, const char *text, int len, const char *key, char *out, int cap);

#endif
