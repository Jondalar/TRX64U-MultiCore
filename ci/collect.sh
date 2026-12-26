#!/usr/bin/env bash
# T174 D4: the first job of the child `package`. The package carries every core, so the bitstream stages this parent did not start (their gateware
# did not change) are handed over from the cache here, one lane after the other, by the same scripts the child `vivado` runs (with CI_COLLECT_ONLY
# set: collect only reads, a cache miss is red and nothing is built - Alex 2026-11-08). A lane a child of this parent already handed over is left alone.
set -euo pipefail
source "$(dirname "${BASH_SOURCE[0]}")/lib.sh"
export CI_COLLECT_ONLY=1   # Alex 2026-11-08: collecting never builds; a lane the cache lacks is red here (its vivado child builds it)
# the build options of the lanes (ci/vivado.env, the one place that has them) are part of the host keys: without them collect
# looks for other entries than ci/keys.sh named (run 44737131946: host-8ac9fb31... instead of host-cd508203...).
while IFS='=' read -r k v; do case "$k" in ''|'#'*) continue ;; esac; export "$k=$v"; done < "$ROOT/ci/vivado.env"
n=0
for lane in $(python3 "$ROOT/ci/plan.py" lanes); do
  case "$lane" in host) st=bit-host ;; large:*) st="large-${lane#large:}" ;; *) continue ;; esac
  if [ -f "$HANDOFF/$st/DONE" ]; then echo "=== collect $lane: handed over by this parent's child"; continue; fi
  echo "=== collect $lane: from the cache"
  case "$lane" in large:*) "$ROOT/ci/bitstream_mono.sh" --lane "${lane#large:}" ;; *) "$ROOT/ci/bitstream.sh" c64u --lane "$lane" ;; esac
  n=$((n + 1))
done
# T53 D6: the bitstreams for the XC7A100T: the host's and those of the cores that name t100
for l in $(t100_lanes); do
  case "$l" in host_100t) st=bit-host_100t; cmd=("$ROOT/ci/bitstream.sh" ue2) ;; *) st="large-$l"; cmd=("$ROOT/ci/bitstream_mono.sh" --lane "$l") ;; esac
  if [ -f "$HANDOFF/$st/DONE" ]; then echo "=== collect $l: handed over by this parent's child"; continue; fi
  echo "=== collect $l: from the cache"
  "${cmd[@]}"
  n=$((n + 1))
done
echo "=== collect: $n lane(s) from the cache in $(lap)"
# T239.1 D43: trx64u.cor and trx64uk.cor, packed and published by the builder (ci/imports.py) and restored by ci/fetch_bits.sh with the bitstreams, go to
# the package as bit-imports. A cache that was not restored from the builds repository (the Gitea builder's own) holds none: no TRX64 .cor then, as before.
imp="$HANDOFF/bit-imports"; rm -rf "$imp"
cache="${CI_BIT_CACHE:-/cache/multicore/bit}"
if [ -e "$cache/.fetched" ]; then
  mkdir -p "$imp"
  names="$(python3 -I "$ROOT/ci/imports.py" names)"
  for e in $names; do
    id="${e#imp-}"; id="${id%-*}"
    [ -f "$cache/$e/DONE" ] && [ -s "$cache/$e/$id.cor" ] || { echo "collect: $e is not in $cache (ci/fetch_bits.sh restores it)" >&2; exit 1; }
    cp "$cache/$e/$id.cor" "$imp/"
    for u in "$cache/$e"/*.u2a; do [ -e "$u" ] && cp "$u" "$imp/" && echo "=== collect $(basename "$u"): from $e"; done   # T261 D7: the applications of the pin's release, beside the .cor
    echo "=== collect $id.cor: from $e"
  done
  touch "$imp/DONE"
fi
