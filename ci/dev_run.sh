#!/usr/bin/env bash
# T278 D13: one run of the dev loop on a GitHub runner, started by the push of tools/dev.sh to dev/<branch> (.github/workflows/dev.yml). The pushed commit holds the
# working tree of the caller and the file .dev-run, one KEY=VALUE per line, which says what to do; its parent is the merge base with integration (the base of
# "changed"). The commands are the matrix's: ci/trxapps.sh, ci/apptests.sh, ci/render.sh, ci/fetch_bits.sh, ci/child.sh collect | package | update.
#
#   ci/dev_run.sh env     check .dev-run and print its lines (the workflow puts them into $GITHUB_ENV)
#   ci/dev_run.sh         run the mode; what the caller gets back is left in $DEV_OUT (images/, update/, emutest/, golden/)
#   ci/dev_run.sh prune   drop from the caches what the next run does not need (before they are saved)
#
# DEV_MODE: build | riscv | test | integrate | update
#   update = the RISC-V images, then the files of a package that belong to the host: the .cfw and .ue2 of the installer and both .txu, made as the pipeline makes them
#            (stages collect, package, update) with the published bitstreams of this tree's keys (a key nobody published is red: ci/fetch_bits.sh names it); then the
#            builds of the installer for the emulator: emutest/both.cfw and emutest/50t.cfw from the same parts, and tests/updater/mk_t53_pkgs.sh with its fixture
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

if [ "${1:-}" = env ]; then
  [ -f .dev-run ] || { echo "ci/dev_run.sh: no .dev-run in this commit: dev/* branches are pushed by tools/dev.sh" >&2; exit 1; }
  while IFS= read -r l; do
    [[ "$l" =~ ^(DEV_MODE|DEV_SUITES|DEV_TIER|DEV_KEEP_GOING|DEV_CLEAN|DEV_BRANCH|DEV_HEAD|CI_APPTESTS_FORCE|CCACHE_DISABLE|UPDATE_GOLDEN)=[A-Za-z0-9_.,:/\ +-]*$ ]] ||
      { echo "ci/dev_run.sh: .dev-run holds a line that is no option of tools/dev.sh" >&2; exit 1; }
    [ -z "${l#*=}" ] || printf '%s\n' "$l"
  done < .dev-run
  exit 0
fi

if [ "${1:-}" = prune ]; then
  c="${CI_TRXAPPS_CACHE:?}"; k="$(cat "${CI_HANDOFF:?}.key" 2>/dev/null || true)"
  for d in "$c"/*/; do
    n="$(basename "$d")"
    case "$n" in lib-apps|'*'|"${k:-none}") ;; *) rm -rf "$d" ;; esac
  done
  du -sh "$c" "${CCACHE_DIR:?}" "${CI_APPTESTS_OK:?}" 2>/dev/null || true
  exit 0
fi

mode="${DEV_MODE:?}" out="${DEV_OUT:?}"
export CI_BRANCH="${DEV_BRANCH:-dev}" CI_BUILD_JOBS="${CI_BUILD_JOBS:-$(nproc)}"
[ -z "${DEV_CLEAN:-}" ] || rm -rf "${CI_TRXAPPS_CACHE:?}" "${CCACHE_DIR:?}"
mkdir -p "$out" "$CI_HANDOFF"
if [ -f /opt/esp/esp-idf/export.sh ]; then set +u; . /opt/esp/esp-idf/export.sh > /dev/null; set -u; fi
t0=$SECONDS
lap() { printf '=== dev run %s: %s took %ds\n' "$mode" "$1" $((SECONDS - t0)); t0=$SECONDS; }

images() {
  ci/trxapps.sh ${DEV_CLEAN:+--clean}
  cp "$CI_HANDOFF/trxapps/trxapps_key" "$CI_HANDOFF.key"
  mkdir -p "$out/images"
  local f; for f in "$CI_HANDOFF"/trxapps/*; do case "$f" in */DONE|*/trxapps_*) ;; *) cp -r "$f" "$out/images/" ;; esac; done
  lap "the RISC-V images"
}

case "$mode" in
  build) ci/trxapps.sh --compile-only ${DEV_CLEAN:+--clean}; lap "compile and link" ;;
  riscv) images ;;
  test)
    # shellcheck disable=SC2086
    JOBS="${JOBS:-$(nproc)}" ci/apptests.sh --tier "${DEV_TIER:-fast}" ${DEV_KEEP_GOING:+--keep-going} --base "$(git rev-parse HEAD~1)" ${DEV_SUITES:-}
    lap tests ;;
  integrate) JOBS="${JOBS:-$(nproc)}" CONTROLS_ALL=1 ci/render.sh -f; lap "the native tests"; images ;;
  update)
    images
    ci/keys.sh > "$CI_HANDOFF.names"; python3 -I ci/imports.py names >> "$CI_HANDOFF.names"
    export FETCH_KEYS="$CI_HANDOFF.names" CI_ENTRY_NAMES="$CI_HANDOFF.names"
    lap "the keys"
    ci/fetch_bits.sh; ci/child.sh collect; lap "the published bitstreams"
    ci/child.sh package; lap package                     # without core lanes: no diag.cor, said out loud; it removes the hand-over
    CI_PACKAGE_IN="$ROOT/out" ci/child.sh update; lap "the installer"
    mkdir -p "$out/update" "$out/emutest/fix" "$out/emutest/t53"
    cp .update/out/* out/*.txu out/hostapp.app out/recovery_slot.app out/registry.u2a out/netdrives.u2a "$out/update/"
    emu() {   # emu <name> <bitstream> [make_update.sh argument...]
      local n="$1" bit="$2"; shift 2
      tools/make_update.sh --native --emu-test --id dev-emutest --bit-commit "$(git rev-parse --short=8 HEAD)" --app-commit "$(git rev-parse --short=8 HEAD)" \
        --recovery out/recovery_slot.app --out "$CI_HANDOFF.emu/$n" "$@" "$bit" out/hostapp.app
      cp "$CI_HANDOFF.emu/$n"/*/*.cfw "$out/emutest/$n.cfw"
    }
    emu both out/c64_basic.bit --bitstream2 out/c64_basic_100t.bit
    emu 50t out/c64_basic.bit
    python3 tests/updater/mk_t53_fixture.py "$out/emutest/fix"
    tests/updater/mk_t53_pkgs.sh "$out/emutest/fix" "$out/emutest/t53"
    python3 tests/updater/mk_t265_fixture.py "$out/emutest/fix265"
    tests/updater/mk_t351_pkgs.sh "$ROOT/out" "$out/emutest/fix265" "$out/emutest/t351"       # T351: emu_t351.sh, emu_t265_record.sh, emu_t135.sh, play_installer.sh
    lap "the installer for the emulator" ;;
  *) echo "ci/dev_run.sh: unknown mode $mode" >&2; exit 2 ;;
esac

if [ -n "${UPDATE_GOLDEN:-}" ]; then     # the golden files the tests wrote: back to the caller, who looks at them and copies them into the tree
  git diff --name-only -z | while IFS= read -r -d '' f; do [ ! -f "$f" ] || { mkdir -p "$out/golden/$(dirname "$f")"; cp "$f" "$out/golden/$f"; }; done
fi
echo "=== dev run $mode: ok"
