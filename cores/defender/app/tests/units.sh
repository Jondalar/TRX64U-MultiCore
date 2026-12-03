# shellcheck shell=bash
# The units of defender (T282). tests/coreapp/run.sh sources this file at its end, with every variable and function of the shared harness set; the test programs, sources and headers of
# this folder win over the shared ones for this app (CORE_TESTS, find_src, tpath).
TESTS_DEF="$ROOT/cores/defender/app/tests"
source "$TESTS_DEF/defender_drv.sh"
def_drv_dir "$T/deftab" || { echo "coreapp: Defender's driver table was not generated" >&2; exit 1; }   # defender_regs.h names the registers through it
DEFLIB="$ROOT/cores/defender/app/lib"   # the library lives in its own repository part (cores/defender/app/lib), not in coreapp/cores
# Defender is its own app (cores/defender/app): defapp CMD... builds like nesapp, with its library, its table and TEST_APP_DEFENDER.
INC_DEF=(-DTEST_APP_DEFENDER=1 -I"$TESTS_DEF" -DGOLDEN_DIR=\"$TESTS_DEF/golden\" -I"$DEFLIB" -I"$T/deftab/drv")
for i in "${INC[@]}"; do case "$i" in "-I$T/drv"|-DGOLDEN_DIR=*) ;; *) INC_DEF+=("$i") ;; esac; done
defapp() { local INC=("${INC_DEF[@]}") CORE_TESTS="$TESTS_DEF" CA_APP=defender APPLIB="$DEFLIB"; "$@"; }
# Defender's units, built as its app (defapp: its library cores/defender/app/lib and its own table, the group defender) - the units its TOML B (cores/defender/app/sdk.toml) names for the
# steps 2 and 8 to 10 of its lane. The sources are the app's own: defender.cc and the base's (no other core).
DEF="defender.cc menuctl.cc picklist.cc filemgr.cc menukeytab.cc menuflows.cc menuvlist.cc lineedit.cc menutree.cc $BASEL"
DEFD="desc_check.cc overlay.cc descrec.cc $DEF"
defapp run defender test_defender.cc $DEF
defapp run defender_memops test_memops.cc $SVC $DEFD
RARGS="$T/bundles/desc_own.bin" defapp run defender_desc test_desc.cc $DEFD
RARGS="$BUN/app" defapp run defender_descgen test_descgen.cc compiled_table.cc libfiles.cc libmenu.cc bundle.cc mediumwait.cc libload.cc libscan.cc instfiles.cc instcore.cc start.cc handover.cc $DEFD
defapp run defender_hotkeys test_hotkeys.cc $DEFD
# every key of its menu against its golden (defender_keywalk: golden/keywalk_defender.txt, ids_defender.txt) and its declaration over the API (defender_uicover), TEST_APP_DEFENDER
defapp run defender_keywalk test_keywalk.cc libfiles.cc instfiles.cc instcore.cc $DEFD
defapp run defender_uicover test_uicover.cc uiapp.cc libfiles.cc $SVC $DEFD
# Defender's row of the host's ROM table: gen_romreq built as Defender's app, its rows in the host's table
t_romreq_defender() {
  local INC=("${INC_DEF[@]}") CORE_TESTS="$TESTS_DEF" APPLIB="$DEFLIB"
  build "$T/gen_romreq_def" "$TESTS_DEF/gen_romreq.cc" $DEFD
  "$T/gen_romreq_def" > "$T/romreq_def.inc"
  python3 -I - "$T/romreq_def.inc" "$HA/romreq_table.inc" <<'PY' || { echo "romreq_table.inc is stale: gen_romreq's rows of Defender's app are not (in this order) in host-app/software/hostapp/romreq_table.inc" >&2; exit 1; }
import sys
own = [l for l in open(sys.argv[1]) if not l.startswith("//")]
host = iter(l for l in open(sys.argv[2]) if not l.startswith("//"))
sys.exit(0 if all(any(h == r for h in host) for r in own) and own else 1)
PY
  echo "test defender_romreq: PASS"
  return 0
}
if ca_in defender && ca_unit defender_romreq; then t_romreq_defender; PASS=$((PASS + 1)); fi
