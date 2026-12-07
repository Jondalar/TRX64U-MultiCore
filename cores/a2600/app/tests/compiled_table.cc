// The application's real core table under another name, for tests that need the compiled-in descriptors next to a table of their own (test_descgen: the record's core is
// compared with the compiled-in descriptor of the same core, while the start must not find that one).
// Atari 2600's app is its own build (run.sh a2600app): its table is its core only
#include "cores.h"
extern const CoreDesc a2600_desc;   // cores.h lists the shared app's cores (cores/a2600/app/lib holds this one)
extern const CoreDesc *const compiled_in_table[];
const CoreDesc *const compiled_in_table[] = { &a2600_desc, 0 };
