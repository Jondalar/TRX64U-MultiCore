#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# PROVENANCE: TRX64-Ultimate ci/ephemeral/vivado_build.sh (its spec U27; Alex Damhuis' code in both repositories), T278 D12. Changed: MultiCore's lanes, its lock and cache.
# T278 D12: the Vivado builds of job hz_vivado (.github/workflows/matrix.yml) on the repository's Hetzner server (ci/ephemeral/user-data-runner.sh), the same build the builder
# runs: `ci/child.sh vivado <lane>` in the image vivado-env:2024.1, with the build options of the tree's ci/vivado.env exported, into an empty bitstream cache, so the cache
# entry it leaves is the one the builder would publish.
#
#   ci/ephemeral/vivado_build.sh LANES OUT_DIR
#       LANES: the dispatcher's JSON {lane: [entries]} (ci/order.py hz_lanes). The lanes are built one after another; OUT_DIR/<entry>/ gets each entry that is asked for (the
#       host lane builds host and aux together; one that is published already is left out). A red lane does not stop the next one; the script is red at the end.
#   ci/ephemeral/vivado_build.sh --parity SHA ENTRY OUT_DIR
#       T278 D7: the tree of commit SHA (fetched by its hash into a repository of its own) is built the same way; ENTRY is an entry the builder has published for it. The release
#       is fetched and checked by ci/fetch_bits.py, ci/ephemeral/vivado_parity.py compares; its table goes to the summary, its verdict is the exit code. Nothing is published.
#
# The image is the one /etc/gh-ephemeral-image names (the snapshot's record, its ID checked). TRX_CACHE is the server's Vivado cache (EPH_VIVADO_CACHE, default
# /var/lib/gh-vivado/cache: the snapshot's IP and out-of-context entries, by content, and every one a build here added). TRX_VIVADO_THREADS is the builder's 8. The lock files
# of heavy_lock (ci/lib.sh) are on the server's disk: one runner, one job, one slot. ci/bitstream.sh and ci/bitstream_mono.sh fail on negative WNS, as on the builder.
# Vivado's progress lines go into the step log as Vivado writes them (ci/ephemeral/vivado_follow.py).
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(cd "$HERE/../.." && pwd)"
die() { echo "vivado_build.sh: $*" >&2; exit 1; }
SUMMARY="${GITHUB_STEP_SUMMARY:-/dev/stdout}"
usage="usage: vivado_build.sh LANES OUT_DIR | --parity SHA ENTRY OUT_DIR"

parity="" want="" lanes=""
if [ "${1:-}" = --parity ]; then
  [ $# -eq 4 ] || die "$usage"
  parity=$2 want=$3 out=$4
  [[ "$parity" =~ ^[0-9a-f]{40}$ ]] || die "--parity wants a full commit hash, not '$parity'"
  [[ "$want" =~ ^(host|aux|mono-[A-Za-z0-9_-]+)-[0-9a-f]{16}$ ]] || die "--parity wants an entry, not '$want'"
else
  [ $# -eq 2 ] || die "$usage"
  # one line per lane: the lane, then its entries
  lanes="$(python3 -I -c 'import json, sys
for lane, entries in json.loads(sys.argv[1]).items(): print(lane, *entries)' "$1")" || die "LANES is no JSON object"
  [ -n "$lanes" ] || die "LANES names no lane"
  out=$2
fi
mkdir -p "$out"

rec=/etc/gh-ephemeral-image
[ -r "$rec" ] || die "no $rec: this server was not made from the Vivado snapshot"
image=$(awk '$1 == "image_ref" { print $2 }' "$rec")
id_want=$(awk '$1 == "image_id" { print $2 }' "$rec")
id_got=$(docker image inspect --format '{{.Id}}' "$image")
[ "$id_got" = "$id_want" ] || die "image $image is $id_got, the snapshot's record says $id_want"
cache=${EPH_VIVADO_CACHE:-/var/lib/gh-vivado/cache}
[ -d "$cache" ] && [ -w "$cache" ] || die "no writable Vivado cache $cache"
box=trx64-hz-vivado
ch_dir=$(mktemp -d "${RUNNER_TEMP:-/tmp}/codehash.XXXXXX")
# a cancelled run ends the script, not the container: it goes with the script, and a leftover one before the first build
trap 'docker rm -f "$box" > /dev/null 2>&1 || true; rm -rf "$ch_dir"' EXIT
trap 'exit 130' INT
trap 'exit 143' TERM
docker rm -f "$box" > /dev/null 2>&1 || true
"$HERE/codehash.sh" "$ch_dir" "$image"
ch=(-v "$ch_dir:/opt/codehash" -e CODE_HASH_LIBS=/opt/codehash -e TREE_SITTER_LANGUAGE_PACK_CACHE_DIR=/opt/codehash/grammars)

lane_of() { case "$1" in host-*|aux-*) echo host ;; *) local g="${1#mono-}"; echo "large:${g%-*}" ;; esac; }

# logs_of TREE LANE: the vivado.log files the lane's builds write
logs_of() {
  case "$2" in
    host) echo "$1/host/build_host/vivado.log"; echo "$1/designs/ddr2_test/build/vivado.log"; echo "$1/designs/hdmi_test/build/vivado.log" ;;
    large:host_100t) echo "$1/host/build_host_100t/vivado.log" ;;
    large:*) echo "$1/host/build_mono_${2#large:}/vivado.log" ;;
  esac
}

# build TREE LANE DEST ENTRY...: the lane of TREE (a git checkout), its entries ENTRY into DEST/<entry>; false when Vivado or an entry failed
build() {
  local tree=$1 lane=$2 dest=$3 line n=0 opts=() logs=() w dpid fpid rc=0 t0 e threads=${EPH_VIVADO_THREADS:-8}
  shift 3
  # the build options of the tree's ci/vivado.env, taken as ci/keys.sh takes them (TRX_*, T79_*, T16_* with a plain value only)
  while IFS= read -r line || [ -n "$line" ]; do
    n=$((n + 1))
    [[ "$line" =~ ^[[:space:]]*(#.*)?$ ]] && continue
    [[ "$line" =~ ^((TRX|T79|T16)_[A-Z0-9_]+)=([A-Za-z0-9_.,:+-]*)$ ]] || die "ci/vivado.env line $n is not a build option"
    opts+=(-e "${BASH_REMATCH[1]}=${BASH_REMATCH[3]}")
  done < "$tree/ci/vivado.env"
  w=$(mktemp -d "${RUNNER_TEMP:-/tmp}/hz.XXXXXX")
  mkdir -p "$w/bit" "$w/handoff"
  while IFS= read -r line; do rm -f "$line"; logs+=("$line"); done < <(logs_of "$tree" "$lane")
  echo "=== $lane ($*): Vivado in $image, $threads threads on $(nproc) cores, TRX_CACHE $cache ($(find "$cache" -mindepth 1 -maxdepth 2 | wc -l) entries)"
  t0=$(date -u +%s)
  docker run --rm --name "$box" --user "$(id -u):$(id -g)" -v "$tree:/w" -v "$cache:/trx-cache" -v "$w:/hz" -w /w ${opts[@]+"${opts[@]}"} "${ch[@]}" \
    -e CI=true -e CI_HEAVY_LOCK=/hz/heavy.lock -e CI_HEAVY_SLOT_DIR=/hz -e CI_HEAVY_SLOTS=1 \
    -e TRX_VIVADO_THREADS="$threads" -e TRX_CACHE=/trx-cache -e CI_BIT_CACHE=/hz/bit -e CI_HANDOFF=/hz/handoff -e CI_RUN_ID=hz \
    "$image" ci/child.sh vivado "$lane" &
  dpid=$!
  python3 -I "$HERE/vivado_follow.py" --pid "$dpid" "${logs[@]}" &
  fpid=$!
  wait "$dpid" || rc=$?
  # the follower reads what is left and ends by itself: 15 s at most
  for _ in $(seq 30); do kill -0 "$fpid" 2> /dev/null || break; sleep 0.5; done
  kill "$fpid" 2> /dev/null || true
  wait "$fpid" 2> /dev/null || true
  SECONDS_OF=$(($(date -u +%s) - t0))
  echo "=== $lane: exit $rc after $((SECONDS_OF / 60)) min $((SECONDS_OF % 60)) s; TRX_CACHE $(find "$cache" -mindepth 1 -maxdepth 2 | wc -l) entries"
  for e in "$@"; do
    if [ ! -f "$w/bit/$e/DONE" ]; then
      echo "::error::$lane left no entry $e (exit $rc; the cache holds: $(ls "$w/bit" | tr '\n' ' '))"
      rc=1
      continue
    fi
    rm -rf "${dest:?}/$e"
    mkdir -p "$dest/$e"
    find "$w/bit/$e" -maxdepth 1 -type f -exec cp {} "$dest/$e/" \;      # files only, as the builder publishes
  done
  # the logs and reports of a failed lane, for the artifact hetzner-vivado-failed: there is no shell on the server
  if [ "$rc" != 0 ]; then
    for line in "${logs[@]}"; do
      [ ! -d "$(dirname "$line")" ] || { mkdir -p "$dest.failed/$(basename "$(dirname "$line")")"; find "$(dirname "$line")" -maxdepth 1 \( -name '*.log' -o -name '*.rpt' \) -exec cp {} "$dest.failed/$(basename "$(dirname "$line")")/" \; ; }
    done
  fi
  rm -rf "$w"
  [ "$rc" = 0 ]
}

wns_line() { if [ -f "$1/manifest.json" ]; then python3 -I -c 'import json, sys; print(json.load(open(sys.argv[1])).get("wns_ns"))' "$1/manifest.json"; else tr '\n' ' ' < "$1/wns.txt"; fi; }

if [ -z "$parity" ]; then
  red=""
  { echo "### Vivado on Hetzner"; echo; echo "| lane | entry | time | WNS (ns) |"; echo "|---|---|---|---|"; } >> "$SUMMARY"
  while read -r -u 3 lane entries; do
    # shellcheck disable=SC2086  # the entries of the lane, one word each
    if build "$ROOT" "$lane" "$out" $entries; then st=""; else st=" **red**"; red="$red $lane"; fi
    for e in $entries; do
      echo "| $lane$st | $e | $((SECONDS_OF / 60)):$(printf %02d $((SECONDS_OF % 60))) | $([ ! -d "$out/$e" ] && echo - || wns_line "$out/$e") |" >> "$SUMMARY"
    done
  done 3<<< "$lanes"
  [ -z "$red" ] || die "red:$red"
  exit 0
fi

# ---- --parity: the tree of SHA, built and compared with the published release
src=$(mktemp -d "${RUNNER_TEMP:-/tmp}/parity.XXXXXX")
# a repository of its own (the build asks git inside the container, which sees only the mounted tree: a worktree's .git points outside)
git init --quiet "$src/tree"
git -C "$src/tree" fetch --quiet --no-tags --depth 1 "$(git -C "$ROOT" remote get-url origin)" "$parity"
git -C "$src/tree" -c advice.detachedHead=false checkout --quiet --detach "$parity"
build "$src/tree" "$(lane_of "$want")" "$out" "$want" || die "parity: the build of $want from $parity failed"
echo "$want" > "$src/keys"
FETCH_KEYS="$src/keys" CI_BIT_CACHE="$src/bld" CI_HANDOFF="$src/handoff" python3 -I "$ROOT/ci/fetch_bits.py" || die "parity: the published $want could not be fetched"
rc=0
python3 -I "$HERE/vivado_parity.py" "$out/$want" "$src/bld/$want" > "$src/parity.md" || rc=$?
{
  echo "### Vivado on Hetzner: parity build of \`$parity\` ($want)"
  echo
  echo "Built in $((SECONDS_OF / 60)) min $((SECONDS_OF % 60)) s on $(nproc) cores, nothing published (the release exists)."
  echo
  cat "$src/parity.md"
} | tee -a "$SUMMARY"
rm -rf "$src"
exit "$rc"
