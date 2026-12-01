#!/usr/bin/env bash
# T276 P1, P1a: the job `promote` of the matrix. The package and the update files of the run ci/promote.py found (the artifacts `package` and `update`, downloaded into
# $CI_PROMOTE_IN/package and /update) are made the package and update files of THIS commit by stamping the version (tools/promote_package.py): a push to main takes over
# the integration package of the same tree (X.Y.Z-dev+<old sha8> -> X.Y.Z-dev+<sha8>), a v* tag the main package of the same commit (-> X.Y.Z). Left in $CI_WS/out (the artifact
# `package`) and $CI_WS/.update/out (the artifact `update`), where ci/package.sh and ci/update.sh leave theirs, so the job prerelease runs unchanged.
#   ci/promote.sh        env: CI_PROMOTE_IN (the directory with package/ and update/), CI_WS (the output; default: this checkout), GITHUB_SHA, GITHUB_REF_TYPE, GITHUB_REF_NAME
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
ROOT="$(dirname "$HERE")"
: "${CI_PROMOTE_IN:?CI_PROMOTE_IN: the directory with package/ and update/}"
ws="${CI_WS:-$ROOT}"
sha="${GITHUB_SHA:-$(git -C "$ROOT" rev-parse HEAD)}"
if [ "${GITHUB_REF_TYPE:-}" = tag ]; then mode=tag; branch="${GITHUB_REF_NAME:?GITHUB_REF_NAME}"; else mode=main; branch=main; fi
# the versions this tree says, in the form of a release: what the package must show once the -dev+<sha8> is taken off (a different tree = a package built from other versions)
v() { GITHUB_REF_TYPE=tag "$HERE/version.sh" "$1"; }
rm -rf "$ws/out" "$ws/.update/out"
mkdir -p "$ws/.update"
python3 -I "$ROOT/tools/promote_package.py" --mode "$mode" --sha "$sha" --branch "$branch" --root "$ROOT" \
  --package "$CI_PROMOTE_IN/package" --update "$CI_PROMOTE_IN/update" --out-package "$ws/out" --out-update "$ws/.update/out" \
  --expect "bundle=$(v bundle)" "host=$(v host)" "hostapp=$(v hostapp)" "coreapp=$(v coreapp)"
if [ "$mode" = tag ]; then
  [ "$(python3 -I -c 'import json, sys; print(json.load(open(sys.argv[1]))["version"])' "$ws/out/manifest.json")" = "$(v bundle)" ] || { echo "promote: the bundle version is not the one of ci/version.sh on a tag" >&2; exit 1; }
fi
ls -l "$ws/out" "$ws/.update/out"
