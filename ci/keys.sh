#!/usr/bin/env bash
# The cache entry names of every gateware target of this tree, one per line, in a fixed order (D13, D19):
#   host-<H>   aux-<A>   mono-<id>-<K>   mono-host_100t-<H>   mono-<id>_100t-<K>   (every core is a large core since T284: no core-<id>-<C> entry, no reference core)
# The names are the directory names of /cache/multicore/bit and, with a "bit-" in front, the tags of the bitstream releases. Build options come
# from ci/vivado.env, the parts from the c64u and ue2 branches of ci/bitstream.sh: nothing is read from the caller's environment, so every caller gets the same names.
#   ci/keys.sh [--env FILE] [--data DIR]
#     --env FILE   replaces ci/vivado.env (tests)
#     --data DIR   the checkout whose files are hashed and read (default: the tree this script sits in). Every script and Python file still runs
#                  from this script's tree (ci/lib.sh: CI_CODE, ROOT; python3 -I), so DIR is only read and nothing is written into it. The builder
#                  copies the key code of its trusted ref into a folder of its own and runs it with --data <a checkout of the commit> (T239.1 D14).
set -euo pipefail
CODE="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
data="$CODE"; envfile=""
while [ $# -gt 0 ]; do
  case "$1" in
    --env) envfile="${2:?ci/keys.sh --env FILE}"; shift 2 ;;
    --data) data="${2:?ci/keys.sh --data DIR}"; shift 2 ;;
    *) echo "usage: ci/keys.sh [--env FILE] [--data DIR]" >&2; exit 2 ;;
  esac
done
CI_DATA_ROOT="$(cd "$data" && pwd)"
export CI_DATA_ROOT
source "$CODE/ci/lib.sh"      # CI_CODE = this tree, ROOT = the tree that is read
[ -n "$envfile" ] || envfile="$ROOT/ci/vivado.env"

# vivado_env_load <file>: export the KEY=VALUE lines, after dropping every option variable the caller had (a stray T79_ROUTE would move the keys).
# The file is the commit's own data and this code runs over it with the builder's rights, so a line is taken only when its name is one of the
# build options (TRX_*, T79_*, T16_*: never PATH, PYTHONPATH, CODE_HASH_LIBS, LD_PRELOAD) and its value has no character a shell or a path could use
# ([A-Za-z0-9_.,:+-] only). Comments and empty lines are skipped; anything else ends the run with exit 1 and the line number.
vivado_env_load() {
  local k v line n=0
  while IFS= read -r k; do case "$k" in TRX_*|T79_*|T16_*) unset "$k" ;; esac; done < <(compgen -e)
  while IFS= read -r line || [ -n "$line" ]; do
    n=$((n + 1))
    [[ "$line" =~ ^[[:space:]]*(#.*)?$ ]] && continue
    if [[ "$line" =~ ^((TRX|T79|T16)_[A-Z0-9_]+)=([A-Za-z0-9_.,:+-]*)$ ]]; then
      export "${BASH_REMATCH[1]}=${BASH_REMATCH[3]}"
    else
      echo "ci/keys.sh: $1 line $n is not a build option (NAME is TRX_*, T79_* or T16_*; value only A-Za-z0-9_.,:+-)" >&2
      exit 1
    fi
  done < "$1"
}
vivado_env_load "$envfile"

part="$(sed -n 's/^  c64u) part=\([^;]*\);.*/\1/p' "$ROOT/ci/bitstream.sh")"
[ -n "$part" ] || { echo "ci/keys.sh: no c64u part in ci/bitstream.sh" >&2; exit 1; }

# T53 D6: the XC7A100T's host is an entry of its own, mono-host_100t-<H>, and so is a core that names t100 in its descriptor (parts): mono-<id>_100t-<K>. The names have the
# shape of a large core's entry, so the builder builds each as a lane of its own (large:host_100t, large:<id>_100t: ci/child.sh vivado) and a red one names itself.
part100="$(sed -n 's/^  ue2) *part=\([^;]*\);.*/\1/p' "$ROOT/ci/bitstream.sh")"
[ -n "$part100" ] || { echo "ci/keys.sh: no ue2 part in ci/bitstream.sh" >&2; exit 1; }

H="$(host_key "$part")"; echo "host-$H"
H100="$(host_key "$part100")"      # with the build options, as the 50T host's
echo "aux-$(aux_key "$part")"
# a large core's key is made without build options; its flat build still reads TRX_FEATURES when the builder exports ci/vivado.env (12 build_mono.tcl,
# default {jtag} = vivado.env's value today). A change of TRX_FEATURES in vivado.env would not move these keys (T302 section 5).
for k in $(compgen -e); do case "$k" in TRX_*|T79_*|T16_*) unset "$k" ;; esac; done
while IFS= read -r core; do echo "mono-$core-$(mono_key "$part" "$core")"; done < <(CI_DATA_ROOT="$ROOT" python3 -I "$CI_CODE/ci/plan.py" lanes | sed -n 's/^large://p')
echo "mono-host_100t-$H100"
while IFS= read -r core; do [ -z "$core" ] || echo "mono-${core}_100t-$(mono_key "$part100" "$core")"; done < <(CI_DATA_ROOT="$ROOT" python3 -I "$CI_CODE/tools/core_toml.py" parts t100)
