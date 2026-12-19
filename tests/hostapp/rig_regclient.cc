// The registry app of the native host builds (render bench, menusim; tests/hostapp/srclist.sh): apps/registry/src/regclient.cc as it is, its three free
// functions under the app's own names. host_rig.h puts the board's thunks of host/app/lib/regload.cc in front of them, so after reg_close() they have no app to
// call and answer as the board does ("the registry app is not loaded"; T239.4.2 D9, review A1).
#define rc_result_str rc_result_str_app
#define rc_home_medium rc_home_medium_app
#define rc_source_url rc_source_url_app
#include "../../apps/registry/src/regclient.cc"
