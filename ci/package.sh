#!/usr/bin/env bash
# Stage `package`: what the earlier stages made, in $ROOT/out (the workflow uploads it as the artifact `package`; ci/update.sh and ci/prerelease.sh read it from there,
# and only the job `prerelease` of a push to main, t239.1 or a v* tag publishes it, ci/publish_release.py). Nothing is published here. The files: <design>.bit,
# <design>.timing.rpt, <design>.utilization*.rpt (tools/load.sh reads <design>.bit), manifest.json and SHA256SUMS over all of it, and one <core>.cor per core that has an
# application - the file the board loads, ready to copy onto the stick. The manifest records, per bitstream entry, the release (tag, id, SHA-256 of its SHA256SUMS and of
# each asset) the entry was fetched from (ci/fetch_bits.sh, T239.1 D19).
#
# T100 D9: the package is whole, so it carries every core's .cor and every large core's large .cor whatever the plan named: a target the plan did not name came
# out of the entries ci/collect.sh restored. What the plan names only decides what was built fresh. A red target of an earlier stage (host, a core, a large core)
# leaves its file out; the others are packed (D9.6); the pipeline starts the package only when every job before it is green.
#
# trx64u.cor and trx64uk.cor (T239.1 D43, replacing D16): the builder packs them from release/imports/*.pin (ci/imports.py) and publishes them as entries
# imp-<id>-<key>; collect hands them over as bit-imports. trx64u.cor is TRX64-Ultimate's file (T239.3 D21, P1-8): the package takes it by the sha256 of its pin
# (release/imports/trx64u.pin) and changes no byte; trx64uk.cor too since T285 (release/imports/trx64uk.pin).
#
# T53 D6: the package is for both FPGAs. c64_basic.bit is the host for the XC7A50T, c64_basic_100t.bit the one for the XC7A100T; a .cor is for one part: <core>.cor (XC7A50T) and
# <core>_100T.cor; one .txu per part: trx64host_update_<file_id>_50T.txu and ..._100T.txu. The installer (stage update) carries both bitstreams.
#
# T239.5 D13, D14: the matrix's whole package (ci/lane.sh package package, .github/workflows/matrix.yml) runs this script with CI_LANE_COR set, the directory that
# holds each core lane's deliverable (deliver-<id>/<id>.cor, ci/lane.sh core:<id> deliver). Its trxapps hand-over is what the SDK lane and the host menu lane built.
# A core with an app of its own (tools/core_toml.py lanes) takes its .cor from its lane, unchanged and checked; every other large core is packed with the shared
# image (coreapp.bin). Without CI_LANE_COR (a run outside the matrix) a large core with an app of
# its own is left out, out loud.
#
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

out="$ROOT/out"
rm -rf "$out"; mkdir -p "$out"

red_reset package

# T174 D2 7/8 + D4: the complete release package (every .cor, the imports, the bundle). The parent starts this child on main, integ-*, release/*,
# tags (plan scope `full`) and when update files are asked for; a feature branch gets its touched .cor files from the child `cor` (ci/cor.sh).
# The bitstream lanes (T100 D10): stage bit-host (the host, one flat full build, and the aux designs), large-<core> per large
# core, each in its own hand-over directory - one writer per directory, so lanes in parallel never touch each other's files (a shared
# directory would be emptied by the stage_dir of whichever lane starts last). They are merged here into one directory with the layout
# the rest of this script reads (stage bit-c64u: the files of every lane, wns.txt / plan_result.txt joined, layers.json merged).
# A whole-stage run (release, a stage run alone) left bit-c64u / bit-mono instead and is used as it is.
merge_lanes() { # merge_lanes <out dir> <stage dir>...: the first is the base (key, from), the others add their files
  local dst="$1" d f; shift
  mkdir -p "$dst"
  for d in "$@"; do
    for f in "$d"/*; do
      case "${f##*/}" in
        wns.txt|plan_result.txt) cat "$f" >> "$dst/${f##*/}" ;;
        layers.json|DONE|SHA256SUMS) ;;
        key|from) [ -e "$dst/${f##*/}" ] || cp "$f" "$dst/" ;;
        *) [ -e "$f" ] && cp "$f" "$dst/" ;;
      esac
    done
  done
  python3 - "$dst/layers.json" "$@" <<'PY'
import json, os, sys
dst, dirs = sys.argv[1], sys.argv[2:]
out = {"cores": {}}
for d in dirs:
    p = os.path.join(d, "layers.json")
    if os.path.exists(p):
        j = json.load(open(p))
        if "host" in j:
            out = {"host": j["host"], **out}
        out["cores"].update(j.get("cores", {}))
if "host" in out:
    json.dump(out, open(dst, "w"), indent=2)
PY
  touch "$dst/wns.txt"
  : > "$dst/DONE"
}
if [ -f "$HANDOFF/bit-c64u/DONE" ]; then
  c64u="$HANDOFF/bit-c64u"
else
  c64u="$HANDOFF/bit-lanes"; rm -rf "$c64u"
  lanedirs=()
  for lane in $(python3 "$ROOT/ci/plan.py" lanes); do
    case "$lane" in
      host) st=bit-host ;;
      *) continue ;;
    esac
    if [ -f "$HANDOFF/$st/DONE" ]; then lanedirs+=("$HANDOFF/$st")
    else
      echo "lane $lane left nothing in $HANDOFF/$st" >&2
      mark_red package "lane-${lane//:/-}" "the lane job handed nothing over"
    fi
  done
  [ -f "$HANDOFF/bit-host/DONE" ] || { echo "the host lane left nothing: no package" >&2; exit 1; }
  merge_lanes "$c64u" "${lanedirs[@]}"      # (bit-host is the first: its key and from are the package's)
fi
for g in "$c64u"/*.bit "$c64u"/*.rpt "$c64u"/*.gz "$c64u"/*.steps.txt; do [ ! -e "$g" ] || cp "$g" "$out/"; done
# T53 D6: the host for the XC7A100T, a stage of its own
if [ -f "$HANDOFF/bit-host_100t/DONE" ] && [ -s "$HANDOFF/bit-host_100t/c64_basic_100t.bit" ]; then
  cp "$HANDOFF"/bit-host_100t/c64_basic_100t.bit "$HANDOFF"/bit-host_100t/host_100t.* "$out/"
  cat "$HANDOFF/bit-host_100t/wns.txt" >> "$c64u/wns.txt"
else
  mark_red package lane-host_100t "the lane of the XC7A100T's host handed no bitstream over"
fi
# the host's key, id and SHA-256 go into the manifest
[ ! -f "$c64u/layers.json" ] || cp "$c64u/layers.json" "$out/layers.json"
# the key of the XC7A100T host goes into the manifest beside the host's (layers.host100, compared by tools/check_bundle.py)
if [ -f "$HANDOFF/bit-host_100t/layers.json" ]; then
  python3 - "$out/layers.json" "$HANDOFF/bit-host_100t/layers.json" <<'PY'
import json, os, sys
dst, src = sys.argv[1:]
j = json.load(open(dst)) if os.path.exists(dst) else {}
j.update(json.load(open(src)))
json.dump(j, open(dst, "w"), indent=2)
PY
fi
cp "$c64u/wns.txt" "$out/wns.c64u.txt"
[ -f "$c64u/plan_result.txt" ] && cat "$c64u/plan_result.txt"

# Our own applications (T94 P6): the host boot app goes into the package so an update file can be made
# from exactly this run, and coreapp.bin is the image the large cores' .cor files are packed with (tools/pack_large_cor.sh --app-bin). Until
# this stage existed they came from the generic package trx64-coreapps, uploaded by hand from a Mac -
# which is how trx64mc-main-51e89821 ended up carrying an application nobody had built from its commit.
trxapps="$(need_stage trxapps)"
cp "$trxapps/hostapp.app" "$trxapps/hostapp.elf" "$trxapps/coreapp.bin" "$trxapps/coreapp.elf" "$out/"   # T221: the ELF is stamped beside the image (release_promote.py rewrites both)
# T265 D14: the recovery program's slot image, as the host app links it; ci/update.sh puts it into the installer (.cfw/.ue2), tools/check_bundle.py compares it with the copy inside hostapp.app
[ -s "$trxapps/recovery_slot.app" ] && cp "$trxapps/recovery_slot.app" "$out/" || mark_red package recovery "stage trxapps made no recovery_slot.app"
# T180 D9: Unzip, the one application every core reads from <root>/cores/apps/; the release bundle takes it from here (tools/release_mc.sh)
[ -s "$trxapps/unzip.u2a" ] && cp "$trxapps/unzip.u2a" "$out/" || mark_red package unzip "stage trxapps made no unzip.u2a"
# T239.4.2 D9: the registry app, which the host loads from /Flash/trx/registry.u2a: the .txu below carries it as its member, the bundle beside the installer
# (ci/prerelease.sh --registry), never among the apps of <root>/cores/apps
[ -s "$trxapps/registry.u2a" ] && cp "$trxapps/registry.u2a" "$out/" || mark_red package registry "stage trxapps made no registry.u2a"
# T352 D1: the library of the network drives (/Flash/trx/netdrives.u2a): the second member of the .txu, beside the installer in the bundle (ci/prerelease.sh --netdrives)
[ -s "$trxapps/netdrives.u2a" ] && cp "$trxapps/netdrives.u2a" "$out/" || mark_red package netdrives "stage trxapps made no netdrives.u2a"
# T261 D6/D7: trex_crt.u2a and online.u2a are TRX64-Ultimate's: they come with the bit-imports below (the pin's U2A field), not from this stage; softboot.u2a is not shipped.
# T239.3 D17, T239.5 D14: the SDK package of this run (built by the stage trxapps or by the matrix's SDK lane; the SDK release of T261 D4 publishes it), beside the apps
sdkpkg=("$trxapps"/trx64-sdk-*.tar.gz)
if [ "${#sdkpkg[@]}" -eq 1 ] && [ -s "${sdkpkg[0]}" ]; then cp "${sdkpkg[0]}" "$out/"
else mark_red package sdk "stage trxapps made no SDK package, or more than one (${sdkpkg[*]##*/})"; fi
cp "$trxapps/trxapps_commit" "$out/trxapps_commit"
# T172: the host app is cached by the content of its tree, so the version string it was built with is that of the run that filled the cache. The
# copy that ships is stamped with this run's version (the field TRXVSTAMP: in the image, host-app/target/common/rules.mk), before the .txu and the
# update files are made from it; the cache itself stays as it is. A long branch name is cut so the commit stays whole.
# T221: three fields, each from its own SemVer file: the host menu (TRXVSTAMP), the host gateware shown in the "host" chip (TRXHSTAMP) and the bundle (TRXBSTAMP).
# The core app carries its own version (TRXVSTAMP, coreapp/version.toml); it is stamped here, before a .cor is packed with it.
for fld in "TRXVSTAMP hostapp" "TRXHSTAMP host" "TRXBSTAMP bundle"; do
  python3 -I "$ROOT/tools/stamp_version.py" stamp "$out/hostapp.app" "$out/hostapp.elf" --marker "${fld% *}" --version "$("$ROOT/ci/version.sh" "${fld#* }")" \
    || mark_red package stamp "tools/stamp_version.py could not stamp ${fld% *} into the host app"
done
# T355: the stamps were byte patches of the packed image (the fields stay literal); it still unpacks to the whole application, and its check words hold
python3 -I "$ROOT/tools/hostpack.py" check "$out/hostapp.app" || mark_red package stamp "the packed host app is not whole after the stamp (tools/hostpack.py check)"
python3 -I "$ROOT/tools/stamp_version.py" stamp "$out/coreapp.bin" "$out/coreapp.elf" --version "$("$ROOT/ci/version.sh" coreapp)" \
  || mark_red package stamp "tools/stamp_version.py could not stamp the core app"

# T265 P2 (S10): hostrecovery.bin is the host app of this run, byte for byte (the stamped copy, so it equals the app part of the .txu and the application the installer writes): the recovery
# program starts it from the root of a stick or the SD card when another firmware's updater replaced the application in the flash. It must come after the stamp above.
cp "$out/hostapp.app" "$out/hostrecovery.bin"
cmp -s "$out/hostapp.app" "$out/hostrecovery.bin" || mark_red package recovery "hostrecovery.bin is not a copy of hostapp.app"

# The one application image every large core without an app of its own is packed with is coreapp.bin (stage trxapps); a core with an app of its own (cores/<id>/app/sdk.toml)
# is packed by its matrix lane. own_lanes lists those (tools/core_toml.py lanes).
lane_cor="${CI_LANE_COR:-}" own_lanes=""
[ -z "$lane_cor" ] || own_lanes="$(python3 -I "$ROOT/tools/core_toml.py" lanes)" || { echo "tools/core_toml.py lanes failed" >&2; exit 1; }

# The large .cor of every large core (T115 D9, Alex 2026-10-28: our cores always as .cor, with logo and metadata): the flat bitstream
# of stage bit-mono and the generic core application of stage trxapps, packed by tools/pack_large_cor.sh (python3 only); the name and
# version come from cores/<id>/mono/core.toml. (`delivery = "cfw"` there still means "a flat build"; no .cfw is shipped for it.)
mono=""
if [ -f "$HANDOFF/bit-mono/DONE" ]; then
  mono="$HANDOFF/bit-mono"
else
  monodirs=()
  for lane in $(python3 "$ROOT/ci/plan.py" lanes); do
    case "$lane" in large:*) ;; *) continue ;; esac
    if [ -f "$HANDOFF/large-${lane#large:}/DONE" ]; then monodirs+=("$HANDOFF/large-${lane#large:}")
    else echo "lane $lane left nothing" >&2; mark_red package "lane-${lane//:/-}" "the lane job handed nothing over"; fi
  done
  if [ "${#monodirs[@]}" -gt 0 ]; then mono="$HANDOFF/large-lanes"; rm -rf "$mono"; merge_lanes "$mono" "${monodirs[@]}"; fi
fi
if [ -n "$mono" ]; then
  for bit in "$mono"/*_mono.bit; do
    [ -e "$bit" ] || continue
    core="$(basename "$bit" _mono.bit)"
    echo "=== large .cor of $core"
    # T239.5 D13: a large core with an app of its own (its TOML B names its descriptor) is no longer in the shared image this stage packs with; its
    # matrix lane packs it with its own app (ci/lane.sh core:<id> package). The matrix's whole package takes that .cor below (D14); the old pipeline's
    # package has no lane to take it from and leaves it out, out loud.
    if [ -n "$(python3 -I "$ROOT/tools/core_toml.py" sdk "$core" desc 2>/dev/null)" ]; then
      if [ -n "$lane_cor" ]; then echo "$core has an app of its own (cores/$core/app/sdk.toml): its .cor comes from its matrix lane (below)"
      else echo "LEFT OUT out loud: $core has an app of its own (cores/$core/app/sdk.toml); its .cor comes from its matrix lane, not from the shared image"; fi
      continue
    fi
    desc="$ROOT/cores/$core/mono/core.toml"
    # T255 D6: app = "none" (the core's bitstream has no CPU): the application record is a 128 byte placeholder, not the generic core application
    appbin="$out/coreapp.bin"
    if [ "$(TRX_CORE_DESC="$desc" python3 "$ROOT/tools/core_toml.py" get "$core" app)" = none ]; then
      appbin="$out/.noapp_$core.bin"; head -c 128 /dev/zero > "$appbin"
    fi
    if ! "$ROOT/tools/pack_large_cor.sh" --id "$core" --name "$(TRX_CORE_DESC="$desc" python3 "$ROOT/tools/core_toml.py" get "$core" name)" \
        --version "$("$ROOT/ci/version.sh" with "$(TRX_CORE_DESC="$desc" python3 "$ROOT/tools/core_toml.py" get "$core" version)")" \
      --short "$(TRX_CORE_DESC="$desc" python3 "$ROOT/tools/core_toml.py" get "$core" short)" --bit "$bit" --app-bin "$appbin" \
        --bit-commit "$(git -C "$ROOT" rev-parse --short=8 HEAD)" --app-commit "$(cut -c1-8 "$trxapps/trxapps_commit")" --out "$out"; then
      echo "the large .cor of $core could not be packed" >&2
      rm -f "$out/$core.cor"
      mark_red package "cor-$core" "tools/pack_large_cor.sh failed"
    fi
    rm -f "$out/.noapp_$core.bin"
  done
  for bit in "$mono"/*_mono.bit; do [ -e "$bit" ] && cp "$bit" "$out/"; done
  for l in $(t100_lanes); do      # T53 D6
    [ "$l" != host_100t ] || continue
    [ -s "$HANDOFF/large-$l/${l%_100t}_mono_100t.bit" ] || { mark_red package "lane-$l" "the lane handed no bitstream over"; continue; }
    cp "$HANDOFF/large-$l/${l%_100t}"_mono_100t.* "$out/"
  done
  cp "$mono"/*_mono.timing.rpt "$mono"/*_mono.steps.txt "$mono"/*_mono.vivado.log.gz "$out/" 2>/dev/null || true
  cat "$mono/plan_result.txt" 2>/dev/null || true
else
  echo "no large-core lane handed anything over: no large core in this package"
fi

# T239.5 D13, D14: the .cor of every core lane (a core with an app of its own, tools/core_toml.py lanes) as its lane packed it (ci/lane.sh core:<id> package): its own
# app, no byte changed here.
if [ -n "$lane_cor" ]; then
  while read -r c kind; do
    [ -n "$c" ] || continue
    f="$lane_cor/deliver-$c/$c.cor" src="from its matrix lane"
    # T239.5 D24: a lane this run did not start (the plan does not touch it): its .cor of the base's package (ci/base_cor.py, the artifact base-cor), checked as a lane's
    if [ ! -s "$f" ] && [ -s "$HANDOFF/base-cor/$c.cor" ]; then f="$HANDOFF/base-cor/$c.cor" src="from the base's package ($(cut -c1-60 "$HANDOFF/base-cor/FROM" 2>/dev/null))"; fi
    if [ ! -s "$f" ]; then mark_red package "cor-$c" "the lane core:$c delivered no $c.cor ($f)"; continue; fi
    if python3 "$ROOT/tools/cor_pack.py" check "$f" > /dev/null; then
      cp "$f" "$out/$c.cor"
      echo "=== $c.cor ($kind): $src, $(wc -c < "$f") bytes, checked as a flat .cor"
      # D24: the SD files of a core taken from the base's package come from there too (a lane that ran delivers its own below)
      if [ "$f" = "$HANDOFF/base-cor/$c.cor" ] && [ -d "$HANDOFF/base-cor/SD/cores/$c" ]; then
        mkdir -p "$out/SD/cores"; cp -R "$HANDOFF/base-cor/SD/cores/$c" "$out/SD/cores/"
        echo "=== SD/cores/$c/ from the base's package: $(find "$HANDOFF/base-cor/SD/cores/$c" -type f | wc -l | tr -d ' ') files"
      fi
    else
      mark_red package "cor-$c" "$c.cor of the lane core:$c fails tools/cor_pack.py check"
    fi
    # T53 D6: the same core for the XC7A100T, from the same place as its .cor for the XC7A50T
    if t100_lanes | grep -qx "${c}_100t"; then
      g="${f%.cor}_100T.cor"
      if [ -s "$g" ] && python3 "$ROOT/tools/cor_pack.py" check "$g" > /dev/null; then cp "$g" "$out/${c}_100T.cor"; echo "=== ${c}_100T.cor: $src, $(wc -c < "$g") bytes"
      else mark_red package "cor-${c}_100T" "no good ${c}_100T.cor beside $f"; fi
    fi
  done <<< "$own_lanes"
  # T239.5 D21: the files a core lane delivers for the SD card (deliver-<id>/SD/..., T260 D6) go into this package's SD/ tree as they are, for every core that delivers one
  # (SD/cores/<id>/ is /SD/cores/<id>/ on the card); tools/make_release_mc.sh --release leaves out those of the cores with [app] release = false
  for d in "$lane_cor"/deliver-*/SD; do
    [ -d "$d" ] || continue
    mkdir -p "$out/SD"; cp -R "$d/." "$out/SD/"
    echo "=== SD/ of ${d%/SD}: $(find "$d" -type f | wc -l | tr -d ' ') files"
  done
  # T282: the licence notice of a core (cores/<id>/rtl/NOTICE, delivered by its lane as docs/NOTICE-<id>) travels with its .cor: docs/NOTICE-<id> in the package
  for n in "$lane_cor"/deliver-*/docs/NOTICE-*; do
    [ -f "$n" ] || continue
    mkdir -p "$out/docs"; cp "$n" "$out/docs/"
    echo "=== docs/$(basename "$n") from its matrix lane"
  done
fi

# T239.1 D43: trx64u.cor and trx64uk.cor from the builder's entries (collect: bit-imports). Both pins have COR_SHA256 (T239.3 D21, T285): each file is checked
# against its sha256 and taken unchanged (ci/imports.py finish).
if [ -f "$HANDOFF/bit-imports/DONE" ]; then
  for c in "$HANDOFF/bit-imports"/*.cor; do
    [ -e "$c" ] || continue
    id="$(basename "$c" .cor)"
    python3 -I "$ROOT/ci/imports.py" finish "$c" -o "$out/$id.cor" \
      && python3 "$ROOT/tools/cor_pack.py" check "$out/$id.cor" > /dev/null \
      || { rm -f "$out/$id.cor"; mark_red package "cor-$id" "ci/imports.py could not finish $id.cor"; }
  done
  # T261 D7: the .u2a files the pins list (U2A), unchanged from the release of their .cor; a pin without U2A lists none (the trx64u pin lists trex_crt.u2a (the trx64uk release carries the same bytes, so its pin lists none, T285 D2); online is a library of trx64u.cor since base 4.0, T239.3 D58)
  if u2a_names="$(python3 -I "$ROOT/ci/imports.py" u2a)"; then
    [ -n "$u2a_names" ] || echo "no pin lists a U2A file: the package carries no .u2a of theirs"
    for a in $u2a_names; do
      if [ -e "$out/$a" ]; then mark_red package "$a" "the package already holds $a: an imported .u2a does not replace it"
      elif [ -s "$HANDOFF/bit-imports/$a" ]; then cp "$HANDOFF/bit-imports/$a" "$out/"
      else mark_red package "$a" "bit-imports hold no $a that the pin lists"; fi
    done
  else
    mark_red package u2a "ci/imports.py u2a failed"
  fi
else
  echo "no bit-imports handed over: no trx64u.cor, no trx64uk.cor, no .u2a of their pins"
fi

# T148 D8: ROMS.txt (what each core needs in its own folder, the legal sources; made from the descriptors' ROM table and the manual) is part of the
# package, and the package holds .cor files only - never a core folder, which is the user's (tools/check_package_layout.py; its SD/ tree, T239.5 D21, is the lanes' delivered SD files, not a core folder).
python3 "$ROOT/tools/gen_roms_txt.py" -o "$out/ROMS.txt" || mark_red package roms-txt "tools/gen_roms_txt.py failed"
python3 "$ROOT/tools/check_package_layout.py" "$out" || mark_red package layout "the package holds a core folder"
python3 -I "$ROOT/tools/check_bundle.py" cors "$out" || mark_red package cor-part "a .cor is for another FPGA than its name says (tools/check_bundle.py cors)"

sha="$(git -C "$ROOT" rev-parse --short=8 HEAD)"

# T152 D3/D5: the MultiCore update file (.txu, trx64host_update_<file_id>.txu: the version on a tag, else the commit) of this run: the host bitstream the update stage writes into the flash (c64_basic.bit, the host's one full bitstream) and OUR host app, both from this run. The host part carries the host key (its AXSS stamp) and the host-app interface version it
# provides; the app part the interface it needs. tools/txu_pack.py checks both like the host does before the first erase. No c64_basic.bit (the host lane is
# red or left nothing): the file is not made and the red target says so - an app-only .txu is not made here on purpose, the update stage works from a whole run.
# T239.4.2 D9: the registry app rides in the .txu as its member; the host writes it to /Flash/trx/registry.u2a (no registry.u2a: pack_txu_mc.sh refuses, the target is red).
# T53 D6: one file per FPGA; the application address and the slots are the part's, which tools/txu_pack.py reads from the bitstream's IDCODE. A host refuses the other part's file.
if [ -f "$out/c64_basic.bit" ] && [ -f "$out/c64_basic_100t.bit" ] && [ -f "$out/hostapp.app" ]; then
 for p in 50T:c64_basic.bit 100T:c64_basic_100t.bit; do
  "$ROOT/tools/pack_txu_mc.sh" --host "$out/${p#*:}" --app "$out/hostapp.app" --branch "$(branch_slug)" --sha "$sha" --file-id "$(file_id)_${p%%:*}" --version "$("$ROOT/ci/version.sh" bundle)" \
    --commit "$(git -C "$ROOT" rev-parse --short=15 HEAD)" --out "$out" --member "$out/registry.u2a" --member2 "$out/netdrives.u2a" || mark_red package "txu-${p%%:*}" "tools/pack_txu_mc.sh could not pack the .txu"
 done
else
  echo "no c64_basic.bit, c64_basic_100t.bit or hostapp.app in this package: no .txu"
fi
BITDIR="$c64u" HANDOFF_DIR="$HANDOFF" SDK_PIN="${SDK_PIN:-}" python3 - "$out" "$sha" "$(git -C "$ROOT" rev-parse HEAD)" "$(branch_slug)" "$(cat "$trxapps/trxapps_commit")" "$("$ROOT/ci/version.sh" bundle)" \
  "$("$ROOT/ci/version.sh" host)" "$("$ROOT/ci/version.sh" hostapp)" "$("$ROOT/ci/version.sh" coreapp)" "$ROOT" <<'PY'
import hashlib, json, os, sys
out, short, full, branch, trxapps, version, v_host, v_menu, v_coreapp, root = sys.argv[1:]
sys.path.insert(0, os.path.join(root, "tools"))
import cor_pack
def cor_versions():          # T221 D6: the version of every core in the package, read from the .cor files themselves
    vs = {}
    for f in sorted(os.listdir(out)):
        if f.endswith(".cor"):
            m, _ = cor_pack.parse(open(os.path.join(out, f), "rb").read())
            if not f.endswith("_100T.cor"):      # the same core and version for the other FPGA
                vs[f[:-4]] = m["version"]
    return vs
def wns(name):
    p = os.path.join(out, name)
    return dict(l.split() for l in open(p)) if os.path.exists(p) else {}
# the releases the bitstream entries came from (ci/fetch_bits.py wrote bit-releases.json into the hand-over directory)
rp = os.path.join(os.environ["HANDOFF_DIR"], "bit-releases.json")
bitstreams = json.load(open(rp)) if os.path.exists(rp) else None
files = {}
names = sorted(os.listdir(out))
for f in list(names):
    if os.path.isdir(os.path.join(out, f)):       # T239.5 D21: SD/ (the lanes' SD files): every file of it by its path below the package
        names.remove(f)
        names += sorted(os.path.relpath(os.path.join(d, x), out) for d, _, xs in os.walk(os.path.join(out, f)) for x in xs)
for f in names:
    if (f.endswith(".txt") and f.startswith("wns.")) or f in ("layers.json", "trxapps_commit"):
        continue
    data = open(os.path.join(out, f), "rb").read()
    files[f] = {"sha256": hashlib.sha256(data).hexdigest(), "size": len(data)}
json.dump({"trx64_commit": full, "trxapps_commit": trxapps, "branch": branch, "version": version, "sdk_release": os.environ.get("SDK_PIN", ""),
           "parts": {"host_gateware": v_host, "host_menu": v_menu, "core_app": v_coreapp, "cores": cor_versions()},
           "gateware_key": open(os.path.join(os.environ["BITDIR"], "key")).read().strip(),
           "bitstream_from": open(os.path.join(os.environ["BITDIR"], "from")).read().strip(),
           "wns_ns": wns("wns.c64u.txt"),
           "layers": json.load(open(os.path.join(out, "layers.json"))) if os.path.exists(os.path.join(out, "layers.json")) else None,
           "bitstreams": bitstreams,
           "files": files}, open(os.path.join(out, "manifest.json"), "w"), indent=2)
PY
rm -f "$out"/wns.*.txt "$out/layers.json" "$out/trxapps_commit"
(cd "$out" && find . -type f ! -name SHA256SUMS ! -path './.*' | sed 's|^\./||' | sort | xargs sha256sum > SHA256SUMS)
ls -l "$out"
cat "$out/manifest.json"

stage_verdict package || exit 1

# the run's hand-over directory goes
rm -rf "${HANDOFF:?}"
echo "=== package done in $(lap)"
