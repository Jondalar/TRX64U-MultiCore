#!/usr/bin/env bash
# T360 C: pictures of the page by a headless browser in a throwaway container on the builder. The page's server (the mock, or ue2emu's network on this Mac) is
# reached through an ssh reverse tunnel; nothing is installed on the builder or here, the container is removed with --rm and the image with `docker rmi`.
#   tests/hostweb/shots.sh <port of the server on this Mac> <out dir>
set -euo pipefail
[ "${HOSTWEB_SSH:-}" = 1 ] || { echo "shots.sh: this browser runs on the builder and is reached over ssh, so it starts only when a person asks for it: HOSTWEB_SSH=1" >&2; exit 2; }
port="${1:?port of the server on this Mac}"; out="${2:?out dir}"
here="$(cd "$(dirname "$0")" && pwd)"
mkdir -p "$out"
rd="/tmp/hostweb-shots-$$"
ssh builder "mkdir -p $rd/out"
scp -q "$here/shots.js" "builder:$rd/shots.js"
ssh -R "127.0.0.1:$port:127.0.0.1:$port" builder "docker run --rm --network host -u \$(id -u):\$(id -g) -e HOME=/tmp -e SHOT_TOKEN=${SHOT_TOKEN:-trx_MadeUpKeyForTheTestsNotARealOne01234} -v $rd:/w mcr.microsoft.com/playwright:v1.49.1-noble bash -c 'cd /tmp && npm i playwright@1.49.1 >/dev/null 2>&1 && NODE_PATH=/tmp/node_modules SCREENS=${SCREENS:-} node /w/shots.js http://127.0.0.1:$port /w/out'"
scp -q "builder:$rd/out/*" "$out/"
ssh builder "rm -rf $rd"
