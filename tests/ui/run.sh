#!/bin/bash
# The UI suite: Gherkin features against the cores' menus in ue2emu (docs/specs/T153-ui-sdk-and-tests.md D5/D6).
#   tests/ui/run.sh               every feature (features_cores/: first line `# core: <name>`, default diag; T336 S9: the features of the moved cores are in their repositories)
#   A core with an app of its own (diag: T239.5 D13) runs on its image, COREAPP_<core>; COREAPP is the shared image of the others.
#   tests/ui/run.sh features_cores/overlay_diag.feature [--only "part of a scenario name"] [--keep-going]
set -euo pipefail
cd "$(dirname "$0")"
files=()
while [ $# -gt 0 ] && [[ "$1" != --* ]]; do files+=("$1"); shift; done
[ ${#files[@]} -gt 0 ] || files=(features_cores/*.feature)
nice -n 15 python3 runner.py "$@" "${files[@]}"
