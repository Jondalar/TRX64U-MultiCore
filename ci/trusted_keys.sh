#!/usr/bin/env bash
# T278 D12, Q9 b: the entry names of this checkout, computed with the key code of the trusted ref (KEYCODE_REF, default integration) as the builder does (T239.1 D14): a commit
# that changes the key code cannot publish an entry under a name the trusted code does not give it. ci/order.py runs it before a Hetzner build and is red when a missing entry is
# not among the names. The trusted ref's tree is unpacked beside the checkout and runs its ci/keys.sh --data <this checkout>; the checkout is only read.
#   ci/trusted_keys.sh       env KEYCODE_REF  a branch of origin; needs the code-hash libraries (the build image)
set -euo pipefail
ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
ref="${KEYCODE_REF:-integration}"
[[ "$ref" =~ ^[A-Za-z0-9][A-Za-z0-9._/-]*$ ]] || { echo "ci/trusted_keys.sh: KEYCODE_REF '$ref' is no branch name" >&2; exit 2; }
git -C "$ROOT" fetch --quiet --no-tags --depth 1 origin "refs/heads/$ref" || { echo "ci/trusted_keys.sh: cannot fetch the branch $ref (KEYCODE_REF)" >&2; exit 1; }
d="$(mktemp -d)"
trap 'rm -rf "$d"' EXIT
git -C "$ROOT" archive FETCH_HEAD | tar -x -C "$d"
"$d/ci/keys.sh" --data "$ROOT"
