#!/usr/bin/env bash
# Renders the boot menu screens to PNG with the real hostui.cc and LVGL, firmware stubbed (native, no board).
#   tests/hostapp/render/run.sh [outdir]
set -euo pipefail
R="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$R/../../.." && pwd)"
source "$ROOT/tests/hostgen.sh"   # T239.3 V-3b: CPATH holds hostio.h (IOBASE, U2P_IO_BASE) and basetab.h, generated from the TOML A of the host
H="$ROOT/host/app/lib"; HB="$ROOT/coreapp/src"
hp() { if [ -e "$H/$1" ]; then echo "$H/$1"; else echo "$HB/$1"; fi; }   # a source of the host libraries (host/app/lib) or of the SDK base (coreapp/src)
ULT="${ULTIMATE_SW:-$ROOT/vendor/gideon/software}"   # ULTIMATE_SW points at another copy
L="$ULT/lvgl"
OUT="${1:-/tmp/hostapp-render}"; mkdir -p "$OUT"
B="$(mktemp -d)"; T="$B"; CXX="${CXX:-c++}"
# T100 D14: the bench and each of its controls is a unit (tests/ctlcache.sh): the unit's reads - every source, header, the mutated copy, the
# fixtures, the goldens, what the compiler and the program open - are recorded when it passes, and a unit whose reads are unchanged is not built
# or run again. LVGL's objects are outside the tree: their key (the pinned commit and lv_conf.h) is part of every unit's key.
source "$ROOT/tests/ctlcache.sh"
source "$ROOT/tests/keepgoing.sh"; kg_wrap cc_block
CC_SUITE=hostapp_render
trap 'cc_summary; rm -rf "$B"' EXIT
LK="$("$ROOT/tests/lvgl_objs.sh" --key "$L" "$HB/lv_conf.h")"
cp "$HB/lv_conf.h" "$B/"   # what lvgl_objs.sh puts beside the objects, made at once so that every unit sees it whether or not an earlier one built
need_objs() { [ -n "${OBJS:-}" ] || OBJS="$("$ROOT/tests/lvgl_objs.sh" "$L" "$HB/lv_conf.h")"; }
CORE="$ULT"
source "$ROOT/tests/hostapp/srclist.sh"   # T236 D12: the sources, defines and include path, shared with tools/menusim
# build OUT HOSTUI DISCOVER CFW [CFWICON]: the bench around the given sources
build_now() {
  need_objs
  # XFLAGS: flags for the whole bench
  hostapp_srcs
  # shellcheck disable=SC2086
  c++ $HOST_DEFS -O1 -DHOSTAPP_FLASH_LOCK=${FLASH_LOCK:-1} ${XFLAGS:-} -I"${7:-$B}" -I"$R/stub" $HOST_INCS \
    -o "$1" "$R/render.cc" "$2" "$3" "$4" "${5:-$H/cfwicon.cc}" $HOST_SRCS "${6:-$OBJS}"/*.o -lz -lm
}
# T360 D13: the settings overlay is drawn from a real description record (the VIC-20's, as tests/hostapp/run.sh's test_webcset compiles it)
mkdir -p "$B/setov"
python3 -I "$ROOT/tools/descrec.py" drivers "$ROOT/coreapp/gateware/shared.toml" "$B/setov" --maps "$ROOT/app/sdkpkg/maps" > /dev/null
python3 -I "$ROOT/tools/descrec.py" basetab "$ROOT/coreapp/gateware/shared.toml" "$B/setov" > /dev/null
python3 -I "$ROOT/tools/descrec.py" compile "$ROOT/tests/coreapp/golden/vc20/desc.toml" "$B/setov/vc20.rec" > /dev/null
export SETOV_REC="$B/setov/vc20.rec"
python3 "$R/mktree.py" "$B/tree"
# the benches write into the tree (reports, converted files): every unit starts from the tree as mktree.py made it (cc_block runs CC_PRE first), so
# that what a unit finds there does not depend on which units before it were served from the cache
for d in "$B"/tree "$B"/tree_cv "$B"/tree_dl "$B"/tree_desc; do [ -d "$d" ] && cp -a "$d" "$d.pristine"; done
reset_trees() { for d in "$B"/tree "$B"/tree_cv "$B"/tree_dl "$B"/tree_desc; do if [ -d "$d.pristine" ]; then rm -rf "$d"; cp -a "$d.pristine" "$d"; fi; done; }
CC_PRE=reset_trees
# T137: the bench's vendor .ue2 is on the table of official firmware (a row only this build has, known_fw.h FW_TEST_SHA): the name comes from the table
FW_SHA="$(python3 -c 'import hashlib,sys; print(hashlib.sha256(open(sys.argv[1],"rb").read()).hexdigest())' "$B/tree_cv/Usb0/fw/vendor.ue2")"
XFLAGS="${XFLAGS:-} -DFW_TEST_SHA=$FW_SHA"
CC_KEYEXTRA="lvgl=$LK xflags=$XFLAGS"   # cc_block adds this to every unit key: LVGL's objects live outside the tree, the flags are values of this script
main_render() { [ -x "$B/render" ] || build_now "$B/render" "$H/hostui.cc" "$H/discover.cc" "$H/cfw.cc"; }
t_main() { main_render; ROWS_GOLDEN="$R/golden/hostrows.txt" LOGO_DIR="$ROOT/cores" "$B/render" "$OUT" "$B/tree"; }
cc_block render_main t_main main_render build_now need_objs

# T389 W1: the host's operations, lists and states over HTTP, on the same rig (tests/hostapp/test_hostops.cc)
t_hostops() {
  need_objs
  hostapp_srcs
  # shellcheck disable=SC2086
  c++ $HOST_DEFS -O1 -DHOSTAPP_FLASH_LOCK=1 $XFLAGS -I"$B" -I"$R/stub" $HOST_INCS -I"$ROOT/tests/hostapp" -o "$B/test_hostops" "$ROOT/tests/hostapp/test_hostops.cc" "$H/hostui.cc" "$H/discover.cc" "$H/cfw.cc" "$H/cfwicon.cc" $HOST_SRCS "$OBJS"/*.o -lz -lm
  mkdir -p "$B/hostops/apps"
  # T324: two applications, their image the loader's test library (only the entry points are used): tapp asks questions, scr has a screen with one row, app.close
  python3 - "$ROOT" "$B/hostops/apps" <<'PY'
import os, sys
root, out = sys.argv[1:]
sys.path.insert(0, os.path.join(root, "tools"))
import descrec, u2a_pack
elf = open(os.path.join(root, "tests/loader/fixtures/testlib.at0.elf"), "rb").read()
screen = '[[area]]\nkey = "APP"\n  [[area.tab]]\n  id = "t"\n  name = "Screen"\n  widget = "nodes"\n[[node]]\nanchor = "APP/t"\nkind = "op"\nlabel = "Close"\nop = "app.close"\n'
for name, menu in (("tapp", None), ("scr", screen)):
    blob = u2a_pack.pack(elf, "app", name, u2a_pack.parse_version("0.1"), needs=[u2a_pack.parse_need("base>=4.0")], menu=descrec.compile_desc(descrec.toml_loads(menu)) if menu else b"",
                         register_sym="lib_register", main_sym="lib_register")[0]
    open(os.path.join(out, name + ".u2a"), "wb").write(blob)
# T324 D16: the files app.add looks at
def lay(file, name=None, ver="0.1", kind="app", need="base>=4.0", ask=False):
    blob = u2a_pack.pack(elf, kind, name or file, u2a_pack.parse_version(ver), needs=[u2a_pack.parse_need(need)], menu=descrec.compile_desc(descrec.toml_loads(screen)) if kind == "app" else b"",
                         manifest=b'{"apps_page":true}\0' if ask else b"", register_sym="lib_register", main_sym="lib_register")[0]
    open(os.path.join(out, file + ".u2a"), "wb").write(blob)
lay("page", ask=True)
lay("page2", "page", "0.2", ask=True)
lay("plain")
lay("cores", need="nothere>=1.0", ask=True)
lay("libx", kind="lib")
lay("newb", need="base>=99.0", ask=True)
lay("reg", "registry")
lay("badname")
for i in list(range(5)) + [8]:
    lay("a%d" % i)
p = os.path.join(out, "badname.u2a")
b = open(p, "rb").read()
assert b.count(b"badname\0") == 1
open(p, "wb").write(b.replace(b"badname\0", b"Bad-nam\0"))
PY
  "$B/test_hostops" "$B/hostops" "$B/tree"
  python3 -I -c 'import json,sys; n=[json.loads(l) for l in open(sys.argv[1], encoding="utf-8")]; print("test_hostops: %d answers are JSON" % len(n))' "$B/hostops/bodies.txt"
}
cc_block test_hostops t_hostops build_now need_objs
# T389 S4, the controls: with the question taken out an operation runs at once; with the clock on the page after a write that failed the repair is gone. The test is red
t_hostops_ctl() {   # NAME PART SED
  local name="$1" part="$2" expr="$3"
  need_objs
  hostapp_srcs
  mkdir -p "$B/$name"
  sed "$expr" "$H/hostdomain.cc" > "$B/$name/hostdomain.cc"
  ! cmp -s "$H/hostdomain.cc" "$B/$name/hostdomain.cc" || { echo "CONTROL $name: nothing was taken out" >&2; exit 1; }
  local srcs=" $HOST_SRCS " from="$H/hostdomain.cc" to="$B/$name/hostdomain.cc"      # variables: a bash of macOS keeps quotes inside the pattern
  srcs="${srcs/ $from / $to }"
  # shellcheck disable=SC2086
  c++ $HOST_DEFS -O1 -DHOSTAPP_FLASH_LOCK=1 $XFLAGS -I"$B" -I"$R/stub" $HOST_INCS -I"$ROOT/tests/hostapp" -o "$B/$name/t" "$ROOT/tests/hostapp/test_hostops.cc" "$H/hostui.cc" "$H/discover.cc" "$H/cfw.cc" "$H/cfwicon.cc" $srcs "$OBJS"/*.o -lz -lm
  local rc=0
  "$B/$name/t" "$B/$name" "$B/tree" "$part" > "$B/$name/log" 2>&1 || rc=$?
  [ "$rc" = 1 ] && grep -q '^FAIL' "$B/$name/log" || { echo "CONTROL $name: rc $rc, it has to fail by a check" >&2; tail -5 "$B/$name/log" >&2; exit 1; }
  echo "control $name: fails as it must ($(grep -c '^FAIL' "$B/$name/log") check(s) red)"
}
cc_block hostops_noask t_hostops_ctl build_now need_objs -- noask asking 's/^    if (g_op_yes || g_op_call_yes) {  .*$/    if (true) {/'
cc_block hostops_clock t_hostops_ctl build_now need_objs -- clock repair 's/ \&\& !p\.late) {/) {/'

# T174 D5.4: the negative controls of this bench remain only for what writes the flash (the update at the UI), further below.
# build ARGS... only notes the build: it is made by the control that follows (a control that comes from the cache is not built at all)
PENDING=() PX=""
build() { PENDING=("$@"); PX="${XFLAGS:-}"; }
_control() {   # name, XFLAGS, a marker, then build's arguments: build the mutant and run it, it has to go red
  local name="$1" px="$2"; shift 3
  XFLAGS="$px" build_now "$@"
  local rc=0
  ROWS_GOLDEN="$R/golden/hostrows.txt" LOGO_DIR="$ROOT/cores" "$B/render_$name" "$B/out_$name" "$B/tree" > "$B/$name.log" 2>&1 || rc=$?
  [ "$rc" = 0 ] && { echo "CONTROL $name: the bench PASSED against the mutant" >&2; exit 1; }
  # a signal (rc >= 128) is a crash of the mutant, not a check that went red: a crash in a control can hide a real defect of the code under test
  [ "$rc" -ge 128 ] && { echo "CONTROL $name: the mutant CRASHED (signal $((rc - 128))), it has to fail by a check" >&2; tail -5 "$B/$name.log" >&2; exit 1; }
  grep -q '^FAIL' "$B/$name.log" || { echo "CONTROL $name: it failed without a red check" >&2; exit 1; }
  echo "control $name: fails as it must ($(grep -c '^FAIL' "$B/$name.log") check(s) red)"
}
control() { CC_KIND=control cc_block "$1" _control build_now need_objs -- "$1" "$PX" "lvgl=$LK" "${PENDING[@]}"; }
# T146: the saved menu picture. Process 1 starts the menu, lets it settle and saves the picture (S3); process 2 starts again with that
# boot.cfg and picture (S1, S4) or with another boot.cfg / mode / build (S2: refused). T146_RUN bin outdir expect [CFGADD]
t146_run() {
  local bin="$1" out="$2" expect="$3" cfgadd="${4:-}"
  T146_START=1 T146_EXPECT="$expect" T146_CFGADD="$cfgadd" LOGO_DIR="$ROOT/cores" "$bin" "$out" "$B/tree"
}
t146_save() {   # bin outdir
  mkdir -p "$2"
  T146_SAVE_ONLY=1 LOGO_DIR="$ROOT/cores" "$1" "$2" "$B/tree"
}
t_t146_base() {
  main_render
  t146_save "$B/render" "$B/t146"
  t146_run "$B/render" "$B/t146" shown
  t146_run "$B/render" "$B/t146" refused "core=/SD/other.cor|Other|"        # boot.cfg: an entry added
  t146_run "$B/render" "$B/t146" refused "video=1,1"                         # another picture mode
  mkdir -p "$B/t146_alt"
  XFLAGS="-DT146_ALT_GIT" build_now "$B/render_t146alt" "$H/hostui.cc" "$H/discover.cc" "$H/cfw.cc"
  t146_save "$B/render_t146alt" "$B/t146_alt"                                # a build with another git id saved this picture ...
  mkdir -p "$B/t146_other"
  cp "$B/t146/t146_boot.cfg" "$B/t146_other/"
  cp "$B/t146_alt/t146_menu.snap" "$B/t146_other/"
  t146_run "$B/render" "$B/t146_other" refused
}
cc_block t146_base t_t146_base main_render build_now need_objs t146_run t146_save

# T229: the row cache. Process 1 (the picture's save run) settles the menu and writes Flash:/menu.rows (S7, with the controls below); process 2 starts
# with that file: complete rows without opening a file (S2), the checks are one stat (S6), a replaced / removed file is found and only its row is read
# (S3, S4), a missing or broken file is today's path (S5), boot.cfg moved / removed / added / changed lines (S8), a config file added / removed after the cache was made (S10: cfgadd, cfgdel). T229_CASE names the case.
t229_run() { T229_START=1 T229_CASE="$2" LOGO_DIR="$ROOT/cores" "$1" "$B/t229" "$B/tree"; }
t_t229_base() {
  main_render
  t146_save "$B/render" "$B/t229"
  for c in cache touch missing none magic format key crc trunc swap remove add line cfgadd cfgdel; do
    echo "T229 case $c"
    t229_run "$B/render" "$c"
  done
  # control (persistence): a loader that ignores the format version and the CRCs takes the broken files; the bench has to go red on them
  XFLAGS="-DT229_MUT_LOADER" build_now "$B/render_t229ldr" "$H/hostui.cc" "$H/discover.cc" "$H/cfw.cc"
  for c in crc format; do
    if t229_run "$B/render_t229ldr" "$c" > "$B/t229ldr_$c.log" 2>&1; then echo "CONTROL t229 loader ($c): the bench PASSED against the mutant" >&2; exit 1; fi
    grep -q '^  *FAIL\|FAIL' "$B/t229ldr_$c.log" || { echo "CONTROL t229 loader ($c): it failed without a red check" >&2; exit 1; }
    echo "control t229 loader ($c): fails as it must"
  done
}
cc_block t229_base t_t229_base main_render build_now need_objs t146_save t229_run

# T229 build phase: the first frame builds the F1 parts only; every other area (browser, editor, network, settings, colours, rename, wifi, start panels) is built when
# it is first used, or in the main loop's slices; its frames at 480p / 720p / 1080p are the frames of the start that built everything first.
t_t229_lazy() {
  main_render
  t146_save "$B/render" "$B/t229"
  local var f b n=0
  for var in eager lazy slices; do
    T229_LAZY="$var" LOGO_DIR="$ROOT/cores" "$B/render" "$B/t229" "$B/tree" || return 1
  done
  for f in "$B"/t229/t229lazy_eager_*.raw; do
    b="${f##*/}"; b="${b#t229lazy_eager_}"
    for var in lazy slices; do
      cmp -s "$f" "$B/t229/t229lazy_${var}_$b" || { echo "T229 LAZY: $b differs between eager and $var" >&2; return 1; }
    done
    n=$((n + 1))
  done
  echo "T229 LAZY: $n frames, eager = lazy = slices (0 px differ)"
}
cc_block t229_lazy t_t229_lazy main_render build_now need_objs t146_save

# T137 P2/P3 and T152 (the update at the UI; the module's controls are in run_fwrestore.sh, run_txu.sh, run_flashlock.sh): one decision of hostui.cc taken out each.
t137_ctl() { cc_no_controls && return 0;   # name, sed expression on hostui.cc
  local name="$1" expr="$2"
  mkdir -p "$B/out_$name"
  sed -e "$expr" "$H/hostui.cc" > "$B/hostui_$name.cc"
  cmp -s "$B/hostui_$name.cc" "$H/hostui.cc" && { echo "CONTROL $name: the sed changed nothing" >&2; exit 1; }
  build "$B/render_$name" "$B/hostui_$name.cc" "$H/discover.cc" "$H/cfw.cc"
  control "$name"
}
# T192.2 P3, P2: the lock decision and the update live in the core now (host_core.cc: hc_start_sequence, hc_lock_flash; host_core_flow.cc: hc_update_run): the same decisions, taken out of
# those files. hc_ctl NAME SED FILE builds the bench around a mutated copy of FILE (host_core.cc or host_core_flow.cc).
hc_ctl() { cc_no_controls && return 0;
  local name="$1" expr="$2" file="${3:-host_core.cc}"
  mkdir -p "$B/out_$name"
  sed -e "$expr" "$(hp "$file")" > "$B/hc_${name}_$file"
  cmp -s "$B/hc_${name}_$file" "$(hp "$file")" && { echo "CONTROL $name: the sed changed nothing" >&2; exit 1; }
  case "$file" in host_core.cc) export HC_SRC="$B/hc_${name}_$file" ;; host_core_flow.cc) export HCF_SRC="$B/hc_${name}_$file" ;; host_core_flow_restore.cc) export HCR_SRC="$B/hc_${name}_$file" ;; host_core_ui.cc) export HCU_SRC="$B/hc_${name}_$file" ;; host_core_rows.cc) export HCW_SRC="$B/hc_${name}_$file" ;; host_core_model.cc) export HCM_SRC="$B/hc_${name}_$file" ;; *) echo "CONTROL $name: unknown file $file" >&2; exit 1 ;; esac
  build "$B/render_$name" "$H/hostui.cc" "$H/discover.cc" "$H/cfw.cc"
  control "$name"
  unset HC_SRC HCF_SRC HCR_SRC HCU_SRC HCW_SRC HCM_SRC
}
hc_ctl t137r_unknown_taken_official 's/        if (!known) {/        if (false) {/' host_core_flow_restore.cc
hc_ctl t137r_no_equal_check 's/if (fw_flash_equals(fl, img)) {/if (false) {/' host_core_flow_restore.cc
hc_ctl t152_no_lock 's/        if (!hc_lock_flash(\&why)) {/        if (false) {/'
hc_ctl t152_lock_failure_ignored 's/    if (flashprot_before_handover(\&m)) {/    if (flashprot_before_handover(\&m) || true) {/'
hc_ctl t152_all_parts_written 's/^    parts = 0;/    parts = FW_PART_BIT | FW_PART_APP;/' host_core_flow.cc
hc_ctl t152_equal_part_rewritten 's/    if (img.bit \&\& !fw_flash_equals_bit(fl, img)) {/    if (img.bit) {/' host_core_flow.cc
hc_ctl t152_protect_does_not_flip 's/                hc_protect_set(want);/                hc_protect_set(true);/' host_core_model.cc
# T229 controls (flash/persistence only, T174 D5.4): the writer rewrites an identical file / writes while a unit is pending
t137_ctl t229_rewrite_identical 's/if (rows_file_known \&\& rows_file_crc == crc) {/if (false) {/'
t137_ctl t229_write_while_pending 's/bool ok = hc_cfg_loaded() \&\& cfg.n > 0 \&\& !nkeys \&\& !lazy_busy();/bool ok = hc_cfg_loaded() \&\& cfg.n > 0 \&\& !nkeys;/'


# T152 D9: the board build (HOSTAPP_FLASH_LOCK=0): no "Protect Flash from updates" row on F8. The bench renders the board build and checks the row is absent.
FLASH_LOCK=0 build_now "$B/render_nolock" "$H/hostui.cc" "$H/discover.cc" "$H/cfw.cc"
mkdir -p "$B/out_nolock"
T152_NOLOCK=1 LOGO_DIR="$ROOT/cores" "$B/render_nolock" "$B/out_nolock" "$B/tree"
kg_end
