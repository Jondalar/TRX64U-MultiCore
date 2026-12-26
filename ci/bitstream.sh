#!/usr/bin/env bash
# Stages `bit-c64u` and `bit-ue2`: Vivado builds, in vivado-env:2024.1.
#
#   ci/bitstream.sh c64u               the host (host/build.tcl, one flat full build, T284) and the aux designs, XC7A50T (the C64 Ultimate); stage dir bit-c64u
#   ci/bitstream.sh ue2                host for the XC7A100T (Ultimate 64 Elite II)
#   ci/bitstream.sh c64u --lane host   the same in the lane's own stage dir, bit-host (T100 D10)
# A lane runs in its own job (matrix.yml). The plan says whether its triggers fired (ci/plan.py lanes_of); a lane that did not fire builds
# nothing it can take from the cache ("not in the plan: handing over from the cache") - the package is whole and needs its files -
# and a cache miss is built and marked, as for every unnamed target. A large core is built by ci/bitstream_mono.sh.
#
# A bitstream is built only when something that goes into it changed: the host's content key is host_key in lib.sh (host/layers.txt: the files of host: and
# shared:), the aux designs' aux_key. A push that only moves the app, the docs, the benches or the CI gets the entry of the last good build with the same key
# from /cache/bit/. A bitstream with failed timing is not a good build: WNS < 0 fails the stage and is not cached.
# The host entry host-<H> holds c64_basic.bit (the host's full bitstream: the flash image, the update files and the .txu carry it), its reports and manifest.json
# (ci/lib.sh build_host); ddr2_test and hdmi_test have a key of their own (aux-<key>).
#
# T100 D9: ci/plan.py names what this push changed; a target the plan does not name comes from the cache (a miss is built and
# marked), every Vivado run has the time limit of its kind, and a red target (host, aux design) does not stop the others.
# bit-ue2 runs only when asked for (ci/select.sh ue2: UE2_INPUT=true, the builder's target ue2, T239.1 D16), leaves its own files (_100t) in out-ue2/ and
# publishes nothing. It cleans up the run's hand-over directory.
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"

board="${1:?c64u or ue2}"
lane=""
if [ "${2:-}" = --lane ]; then lane="${3:?--lane host}"; fi
case "$lane" in ""|host) ;; *) echo "unknown lane $lane (only host: a large core is built by ci/bitstream_mono.sh)" >&2; exit 2 ;; esac
[ -z "$lane" ] || [ "$board" = c64u ] || { echo "--lane is for c64u" >&2; exit 2; }
case "$lane" in "") stage="bit-$board" ;; host) stage="bit-host" ;; esac
case "$board" in
  c64u) part=xc7a50tfgg484-1; suffix="" ;;
  ue2)  part=xc7a100tfgg484-1; suffix="_100t"
        export TRX_PART="$part" TRX_BUILD=build_100t ;;
  *) echo "unknown board $board" >&2; exit 2 ;;
esac
out="$(stage_dir "$stage")"

if [ "$board" = ue2 ] && [ "$("$ROOT/ci/select.sh" ue2)" != yes ]; then
  echo "bit-ue2 skipped: not asked for (only a dispatch with ue2 asks; ci/select.sh)"
  rm -rf "${HANDOFF:?}"
  exit 0
fi

if [ -n "$lane" ]; then
  if plan_has "lane:$lane"; then echo "=== lane $lane: in the plan"
  else echo "=== lane $lane: not in the plan (no trigger fired): nothing is built that the cache has; its files are handed over from the cache"; fi
fi

# build_design <name> <build.tcl> <bit file name> <out name>: one Vivado run of a design in the 100T or aux build, its reports into $out (the file names carry $suffix)
# Returns 1 and files the red target aux-<name> when it failed.
build_design() {
  local n="$1" tcl="$2" bitn="$3" outn="$4" d b wns
  d="$(dirname "$tcl")"
  b="$d/${TRX_BUILD:-build}"
  echo "=== $n ($board)"
  # Vivado opens its log before build.tcl runs: the directory has to exist
  # (without it: "CRITICAL WARNING [Common 17-183] Failed to open handle build/vivado.log")
  mkdir -p "$b"
  rm -f "$b/vivado.rc" "$b/$bitn.bit"
  (cd "$d" && vivado_limited aux "$b/vivado.rc" vivado -mode batch -nojournal -log "${TRX_BUILD:-build}/vivado.log" -source build.tcl) | vivado_filtered
  if [ "$(cat "$b/vivado.rc" 2>/dev/null)" = 124 ]; then
    echo "$n: stopped at the time limit"
    mark_red "$stage" "aux-$n" "timeout (stopped at the limit of an aux run)"; return 1
  fi
  if ! test -f "$b/$bitn.bit"; then
    echo "no bitstream for $n; post-synthesis utilization:"
    grep -E "^\| (Slice LUTs|LUT as Memory|Slice Registers|Block RAM Tile|DSPs|Bonded IOB) " "$b/utilization_synth.rpt" 2>/dev/null || true
    echo "post-synthesis utilization by module (first level below top):"
    grep -E "^\|   [^ ]|^\| top |Instance" "$b/utilization_hier_synth.rpt" 2>/dev/null || true
    tail -40 "$b/vivado.log" 2>/dev/null || true
    mark_red "$stage" "aux-$n" "no bitstream"; return 1
  fi
  grep -m1 -E "^Slack" "$b/timing.rpt" || true
  wns="$(wns_of "$b/timing.rpt")"
  echo "WNS $n$suffix: ${wns:-none} ns"
  grep -E "^=== (impl pass|kept:)" "$b/vivado.log" 2>/dev/null || true
  echo "$outn$suffix ${wns:-none}" >> "$out/wns.txt"
  # the reports go out whether timing passed or not
  cp "$b/timing.rpt" "$out/$outn$suffix.timing.rpt"
  cp "$b/utilization.rpt" "$out/$outn$suffix.utilization.rpt"
  for r in utilization_hier utilization_synth utilization_hier_synth design_analysis qor_suggestions cdc; do
    cp "$b/$r.rpt" "$out/$outn$suffix.$r.rpt" 2>/dev/null || true
  done
  gzip -c "$b/vivado.log" > "$out/$outn$suffix.vivado.log.gz" 2>/dev/null || true
  steps_of "$b/vivado.log" > "$out/$outn$suffix.steps.txt"
  echo "--- Vivado steps, $n$suffix (elapsed)"; cat "$out/$outn$suffix.steps.txt"
  if wns_fails "$wns"; then
    echo "utilization of the failed build (the package is not made):"
    grep -E "^\| (Slice LUTs|Slice Registers) " "$b/utilization.rpt" || true
    echo "timing failed for $n$suffix (WNS $wns ns); worst paths:"
    worst_paths "$b/timing.rpt"
    mark_red "$stage" "aux-$n" "timing failed (WNS $wns ns)"; return 1
  fi
  cp "$b/$bitn.bit" "$out/$outn$suffix.bit"
}

red_reset "$stage"
aux_failed=""

if [ "$board" = ue2 ]; then
  # the host for the XC7A100T, by hand (the builder's target ue2): its key is the host's, with the part in it
  key="$(host_key "$part")"
  cache="${CI_BIT_CACHE:-/cache/multicore/bit}/$board-$key"
  echo "host key $key ($part)"
  echo "$key" > "$out/key"
  if [ -f "$cache/DONE" ]; then
    echo "=== $board: nothing that goes into the bitstream changed since $(cat "$cache/from"); using $cache"
    find "$cache" -maxdepth 1 -type f -exec cp {} "$out/" \;   # (pins/ stays in the cache)
    echo "cache $(cat "$cache/from")" > "$out/from"
  else
    heavy_lock required
    export HOME=/tmp/vivado-home TRX_CACHE="${TRX_CACHE:-/cache/multicore}" TRX_HOST_KEY8="$(printf '%s' "$key" | cut -c1-8)"
    mkdir -p "$HOME"
    build_design host "$ROOT/host/build.tcl" c64_basic c64_basic || aux_failed=1
    # T53 8.4 P3: the host bitstream of the 100T has to end below the recovery program (0x380000, host/app/lib/flashregion.h bit_slot of the 100T); a larger one would be written
    # over the recovery program and the guard's record, so the run is red and nothing of it is cached
    if [ -z "$aux_failed" ] && [ -f "$out/c64_basic$suffix.bit" ]; then
      bsz="$(wc -c < "$out/c64_basic$suffix.bit" | tr -d ' ')"
      echo "host bitstream $bsz bytes, the 100T slot ends at $((0x380000)) ($((0x380000 - bsz)) bytes of the slot unused)"
      if [ "$bsz" -ge $((0x380000)) ]; then
        mark_red "$stage" host "the bitstream is $bsz bytes, the 100T slot below the recovery program ends at $((0x380000))"; aux_failed=1
      fi
    fi
    ls "$out"/*.bit >/dev/null 2>&1 && (cd "$out" && sha256sum ./*.bit | sed 's| \./| |' > SHA256SUMS)
    git -C "$ROOT" rev-parse --short=8 HEAD > "$out/from"
    if [ -z "$aux_failed" ]; then
      cache_put "$out" "$cache"
      : > "$cache/DONE"
    fi
    echo "built $(cat "$out/from")" > "$out/from"
  fi
  pin_entry "$cache"
  cache_gc_if_free
else
  # the aux designs (ddr2_test, hdmi_test): their own key, their own entry
  if named_keys_on && [ -n "${CI_COLLECT_ONLY:-}" ]; then key="$(named_key aux)"; else key="$(aux_key "$part")"; fi      # T276 P2: collect reads the names of the dispatcher
  cache="${CI_BIT_CACHE:-/cache/multicore/bit}/aux-$key"
  echo "aux key $key (ddr2_test, hdmi_test)"
  if [ -f "$cache/DONE" ]; then
    plan_note "$out" aux "cache hit$(plan_has aux || echo ' (not named by the plan)')"
    echo "=== $board: nothing that goes into the aux designs changed since $(cat "$cache/from"); using $cache"
    find "$cache" -maxdepth 1 -type f -exec cp {} "$out/" \;   # (pins/ stays in the cache)
    echo "cache $(cat "$cache/from")" > "$out/from"
  elif [ -n "${CI_COLLECT_ONLY:-}" ]; then
    # collect only reads the cache (Alex 2026-11-08): the aux designs are not built here
    echo "=== $board: the aux designs are not in the cache: NOT built (collect only reads)"
    aux_failed=1; mark_red "$stage" aux "not in the cache (collect builds nothing)"; plan_note "$out" aux "RED: not in the cache"
  else
    heavy_lock required
    export HOME=/tmp/vivado-home
    export TRX_CACHE="${TRX_CACHE:-/cache/multicore}"
    mkdir -p "$HOME"
    for n in ddr2_test hdmi_test; do
      build_design "$n" "$ROOT/designs/$n/build.tcl" "$n" "$n" || aux_failed=1
    done
    ls "$out"/*.bit >/dev/null 2>&1 && (cd "$out" && sha256sum ./*.bit | sed 's| \./| |' > SHA256SUMS)
    git -C "$ROOT" rev-parse --short=8 HEAD > "$out/from"
    if [ -z "$aux_failed" ]; then
      cache_put "$out" "$cache"
      : > "$cache/DONE"
    fi
    echo "built $(cat "$out/from")" > "$out/from"
    plan_note "$out" aux "built$(plan_has aux || echo ' (cache miss of an unnamed target)')"
  fi
  [ -n "$aux_failed" ] || pin_entry "$cache"

  # the host: one flat full build (host/build.tcl, T284)
  H=""; hostdir=""; host_ok=1
  if [ -n "${CI_COLLECT_ONLY:-}" ] && named_keys_on; then H="$(named_key host)"; else H="$(host_key "$part")"; fi      # T276 P2
  hostdir="${CI_BIT_CACHE:-/cache/multicore/bit}/host-$H"
  named=""; if plan_has host || plan_has lane:host; then named=1; fi
  HANDOFF_OUT="$out"
  echo "::group::host $H"
  if [ -f "$hostdir/DONE" ]; then
    echo "host cache hit $H (built from $(cat "$hostdir/from"), host_sha $(manifest_get "$hostdir/manifest.json" host_sha | cut -c1-16)); no host synthesis, placement or routing"
    plan_note "$out" host "cache hit$([ -n "$named" ] || echo ' (not named by the plan)')"
  elif [ -n "${CI_COLLECT_ONLY:-}" ]; then
    # collect only reads the cache (Alex 2026-11-08: packaging never starts Vivado): a missing entry is red, never built here
    echo "host $H is not in the cache: NOT built (collect only reads; the vivado child of the host builds it)"
    mark_red "$stage" host "not in the cache (collect builds nothing)"; plan_note "$out" host "RED: not in the cache"; host_ok=0
  else
    if [ -n "$named" ]; then echo "host cache miss $H: building (the plan names it)"; plan_note "$out" host "building (named)"
    else echo "host cache miss $H: the plan did NOT name the host; building it (cache miss, marked)"; plan_note "$out" host "cache miss of an unnamed target: building"; fi
    BUILD_WHY=""
    if ! build_host "$hostdir" "$H" "$part"; then
      why="${BUILD_WHY:-build failed (see the lines above)}"
      mark_red "$stage" host "$why"; plan_note "$out" host "RED: $why"; host_ok=0
    fi
  fi
  echo "::endgroup::"
  echo "$H" > "$out/key"
  if [ "$host_ok" = 1 ]; then
    pin_entry "$hostdir" host
    cp "$hostdir/host.steps.txt" "$hostdir/host.vivado.log.gz" "$hostdir/c64_basic.bit" "$out/"
    cp "$hostdir"/host.*.rpt "$out/"
    echo "host $(manifest_get "$hostdir/manifest.json" wns_ns)" >> "$out/wns.txt"
    echo "c64_basic $(manifest_get "$hostdir/manifest.json" wns_ns)" >> "$out/wns.txt"
    python3 - "$hostdir/manifest.json" "$out/layers.json" <<'PY'
import json, sys
h = json.load(open(sys.argv[1]))
json.dump({"host": {k: h[k] for k in ("host_key", "host_id", "host_sha", "from", "wns_ns")}}, open(sys.argv[2], "w"), indent=2)
PY
    ls "$out"/*.bit >/dev/null 2>&1 && (cd "$out" && sha256sum ./*.bit | sed 's| \./| |' > SHA256SUMS)
    echo "host from $(cat "$hostdir/from")" > "$out/from"
  else
    : >> "$out/wns.txt"
    echo "host RED, nothing built from it" > "$out/from"
  fi
  # the janitor: pins, history and size cap (T87 D14); the heavy lock keeps it from racing a build
  cache_gc_if_free
fi
ls -l "$out"
: > "$out/DONE"
# T100 D9.6 / T174 D4: the red targets of this stage. The files are handed over either way; the stage ends red itself.
stage_rc=0
stage_verdict "$stage" || stage_rc=1

if [ "$board" = ue2 ]; then
  pub="$ROOT/out-ue2"
  rm -rf "$pub"; mkdir -p "$pub"
  cp "$out"/*.bit "$out"/*.rpt "$out"/*.gz "$out"/*.steps.txt "$pub/" 2>/dev/null || true
  python3 - "$out" "$pub" "$key" <<'PY'
import hashlib, json, os, sys
src, pub, key = sys.argv[1:]
wns = dict(l.split() for l in open(os.path.join(src, "wns.txt"))) if os.path.exists(os.path.join(src, "wns.txt")) else {}
files = {f: hashlib.sha256(open(os.path.join(pub, f), "rb").read()).hexdigest() for f in sorted(os.listdir(pub))}
json.dump({"part": "xc7a100tfgg484-1", "host_key": key, "from": open(os.path.join(src, "from")).read().strip(),
           "wns_ns": wns, "files": files}, open(os.path.join(pub, "manifest_100t.json"), "w"), indent=2)
PY
  echo "bit-ue2: the 100T files are in $pub; the builder's target ue2 (T239.1 D16) keeps them, nothing is published from here"
  rm -rf "${HANDOFF:?}"
fi
echo "=== $stage done in $(lap)"
exit "$stage_rc"
