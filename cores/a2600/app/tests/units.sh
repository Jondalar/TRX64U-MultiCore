# shellcheck shell=bash
# The units of a2600. tests/coreapp/run.sh sources this file at its end, with every variable and
# function of the shared harness set; the test programs, sources and headers of this folder win
# over the shared ones for this app (CORE_TESTS, find_src, tpath).
TESTS_A2600="$ROOT/cores/a2600/app/tests"
source "$TESTS_A2600/a2600_drv.sh"
a2600_drv_dir "$T/a2600tab" || { echo "coreapp: the Atari 2600's driver table was not generated" >&2; exit 1; }
A2600LIB="$ROOT/cores/a2600/app/lib"
INC_A2600=(-DTEST_APP_A2600=1 -I"$TESTS_A2600" -DGOLDEN_DIR=\"$TESTS_A2600/golden\" -I"$A2600LIB" -I"$T/a2600tab/drv")
for i in "${INC[@]}"; do case "$i" in "-I$T/drv"|-DGOLDEN_DIR=*) ;; *) INC_A2600+=("$i") ;; esac; done
a2600app() { local INC=("${INC_A2600[@]}") CORE_TESTS="$TESTS_A2600" CA_APP=a2600 APPLIB="$A2600LIB"; "$@"; }
# The sources are the app's own: a2600.cc with zip/tinfl and the base's (no other core).
A2600="a2600.cc a2600_zip.cc a2600_tinfl.c $BASEL"
A2600D="desc_check.cc overlay.cc descrec.cc $A2600"
a2600app run a2600 test_a2600.cc desc_check.cc $A2600
a2600app run a2600_memops test_memops.cc $SVC $A2600D
RARGS="$T/bundles/desc_own.bin" a2600app run a2600_desc test_desc.cc menuctl.cc picklist.cc filemgr.cc menukeytab.cc menuflows.cc menuvlist.cc lineedit.cc menutree.cc $A2600D
RARGS="$BUN/app" a2600app run a2600_descgen test_descgen.cc compiled_table.cc libfiles.cc libmenu.cc bundle.cc mediumwait.cc libload.cc libscan.cc instfiles.cc instcore.cc start.cc handover.cc $A2600D
a2600app run a2600_hotkeys test_hotkeys.cc $A2600D
a2600app run a2600_joyswap test_joyswap.cc $A2600D
a2600app run a2600_keywalk test_keywalk.cc libfiles.cc instfiles.cc instcore.cc menuctl.cc picklist.cc filemgr.cc menukeytab.cc menuflows.cc menuvlist.cc lineedit.cc menutree.cc $A2600D
a2600app run a2600_uicover test_uicover.cc uiapp.cc libfiles.cc $SVC menuctl.cc picklist.cc filemgr.cc menukeytab.cc menuflows.cc menuvlist.cc lineedit.cc menutree.cc $A2600D
