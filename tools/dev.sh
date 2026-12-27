#!/usr/bin/env bash
# T174 D1: ONE entry point of the dev loop, for people and agents. Run it on the Mac, in the checkout you work in; it executes on the builder
# (ssh builder), in the CI's build image, in a persistent build tree per branch, so `make` rebuilds only what changed and the test caches are CI's.
#
#   tools/dev.sh build     [--branch B] [--clean]   compile and link both applications (hostapp, coreapp), incremental; no images
#   tools/dev.sh test      [--branch B]             the host tests of the applications: `ci/apptests.sh --tier fast` (the unit tests of what changed); DEV_TIER=integration runs what the pipeline of a release branch runs, the controls too
#                                                   DEV_KEEP_GOING=1 runs every unit and names every red one, DEV_SUITES="hostapp hostapp_render" names the suites
#   tools/dev.sh riscv     [--branch B] [--clean]   the build stage of the pipeline (ci/trxapps.sh): the RISC-V images, size check, unzip;
#                                                   the images come back to .ci/dev/<branch>/
#   tools/dev.sh emu       [--branch B] [--clean]   the emulator scripts of the host app when this branch touches it (T174 D2.2/D2.8): the images are built on the
#                                                   builder first, then ue2emu runs ON THE MAC (ci/ue2emu.sh finds the local build) with the kit of the matrix's host-emu
#                                                   job (ci/emu_kit.sh: the pinned ROM folder, a flash image, the diag profile, and the diag.cor and diag.elf of the newest
#                                                   deliver-diag artifact of integration): tests/hostapp/emu_host.sh (host > diag.cor > core menu > back and the host
#                                                   menu's flows), then tests/hostapp/emu_t328.sh (F8 System's tabs, the Ethernet page, F5 Download with this build's
#                                                   registry.u2a, its heap lines and F5's self-repair from a .txu); PNGs, logs and summary.txt in .ci/dev/<branch>/emu/.
#                                                   The Mac's own tests/ui (the profile cores) runs for the core app when a local ue2emu exists (UE2EMU).
#   tools/dev.sh integrate [--branch B] [--clean]   everything before a merge, in the order of the principles (D2.2/D2.5): the native tests first (ci/render.sh -f
#                                                   with every negative control: CONTROLS_ALL=1, host tests, render benches, file benches), then the RISC-V
#                                                   images, then the emulator scripts on the Mac (as `emu`)
#
# The working tree is what counts, committed or not: tools/treesync.py copies the files whose content changed to ~/dev-trees/<branch> on the
# builder (build outputs there stay), --clean empties it first (ccache is kept). --branch B only names the tree (default: the current branch), so two
# checkouts or agents never share one. Every container run goes through ~/scratch/appslot.sh of the builder: three app runs at a time, never beside Vivado
# (it waits and says so); without that script the run goes on at once and says that too. CCACHE_DISABLE=1 tools/dev.sh ... measures without ccache.
# T300: the tests compile through ccache in /ccache (APPTESTS_CCACHE_DIR, ci/apptests.sh; CI gives every run a ccache of its own). DEV_APPTESTS_OK=/tmp/ok
# DEV_CCACHE_DIR=/tmp/cc tools/dev.sh test is a cold run (the test cache and the tests' ccache in the container's /tmp, empty each time).
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
mode="${1:-}"; [ $# -eq 0 ] || shift
branch="" clean=""
while [ $# -gt 0 ]; do
  case "$1" in
    --branch) branch="${2:?--branch needs a name}"; shift 2 ;;
    --clean) clean=1; shift ;;
    -*) echo "tools/dev.sh: unknown argument $1" >&2; exit 2 ;;
    *) echo "tools/dev.sh: unknown argument $1" >&2; exit 2 ;;
  esac
done
case "$mode" in build|test|riscv|emu|integrate) ;; *) sed -n 2,30p "$0" | sed 's/^# \{0,1\}//'; exit 2 ;; esac
[ -n "$branch" ] || branch="$(git rev-parse --abbrev-ref HEAD)"
slug="$(printf '%s' "$branch" | tr '/ ' '__')"
host="${DEV_HOST:-builder}"       # DEV_HOST=admin@192.0.2.2 DEV_CPUS=3 DEV_TREES=/srv/dev-trees: the NAS (at most 3 cores) while Vivado holds the builder (Alex, 2026-11-08)
tree="${DEV_TREES:-dev-trees}/$slug"   # relative to the builder's home; the NAS needs DEV_TREES on a data share (its home is a 400 MB RAM disk)
t0=$SECONDS
lap() { printf '=== dev.sh %s: %s took %ds\n' "$mode" "$1" $((SECONDS - t0)); t0=$SECONDS; }

python3 -I tools/treesync.py "$ROOT" "$tree" --host "$host" ${clean:+--clean}
lap "tree sync"
abs="$(ssh "$host" "cd $tree && pwd")"
# the files this branch changed against integration (merge-base, D48), plus untracked ones: the base of "changed" in the builder's tree (img_setup)
mbase0="$(git merge-base HEAD origin/integration 2>/dev/null || git merge-base HEAD integration 2>/dev/null || true)"
{ [ -z "$mbase0" ] || git diff --name-only "$mbase0"; git ls-files -o --exclude-standard; } | sort -u | ssh "$host" "cat > $tree/.dev-changed"

# what runs in the container (bash -c); the tree is /work, the CI cache is /cache, ccache is /ccache
img_setup='set -uo pipefail
trap "chown -R $HOST_UID:$HOST_GID /work" EXIT
git config --global --add safe.directory /work
[ -e .git ] || git init -q
git add -A >/dev/null 2>&1 || true   # ci/render.sh keys over git ls-files: the dev tree needs an index
# the tree has no commit (a commit would change the version stamp every run), so "changed" needs a base TREE: the index without the files this
# branch changed against integration (.dev-changed, written by dev.sh), so `git diff BASE` and the plan name exactly those files (ci/apptests.sh --base)
rm -f .dev-base
if [ -s .dev-changed ]; then
  tr "\\n" "\\0" < .dev-changed | xargs -0 git rm --cached -q --ignore-unmatch -- >/dev/null 2>&1 || true
  git write-tree > .dev-base; git add -A >/dev/null 2>&1 || true
fi
export CI_HANDOFF=/work/.dev-out TRX_BUILD_INPLACE=1 CI_BUILD_JOBS="${CI_BUILD_JOBS:-6}"
'
case "$mode" in
  build)  inner='ci/trxapps.sh --compile-only'"${clean:+ --clean}" ;;
  test)   inner='b=""; [ ! -s .dev-base ] || b="--base $(cat .dev-base)"; ci/apptests.sh --tier '"${DEV_TIER:-fast}${DEV_KEEP_GOING:+ --keep-going}"' $b'"${DEV_SUITES:+ $DEV_SUITES}" ;;
  riscv|emu) inner='ci/trxapps.sh' ;;
  integrate) inner='CONTROLS_ALL=1 CI_RENDER_OK=/work/.dev-out/render-ok ci/render.sh -f && ci/trxapps.sh' ;;
esac
# --clean of the tree was done by the sync; ci/trxapps.sh has nothing of its own to clean in place
run="$(cat <<EOF
#!/bin/bash
export PATH="\$PATH:/srv/.qpkg/container-station/bin"   # the NAS (DEV_HOST) has docker there
cd "$abs" || exit 1
docker run --rm --init --cpus=${DEV_CPUS:-6} ${CCACHE_DISABLE:+-e CCACHE_DISABLE=1} ${UPDATE_GOLDEN:+-e UPDATE_GOLDEN=1} ${CI_APPTESTS_FORCE:+-e CI_APPTESTS_FORCE=1} ${DEV_APPTESTS_OK:+-e CI_APPTESTS_OK=$DEV_APPTESTS_OK} -e APPTESTS_CCACHE_DIR=${DEV_CCACHE_DIR:-/ccache} -e SDK_COMMIT="$(git rev-parse --short=8 HEAD)" -e JOBS="${JOBS:-$(( ${DEV_CPUS:-6} - 1 ))}" -e CI_BUILD_JOBS="${DEV_CPUS:-6}" -e HOST_UID=\$(id -u) -e HOST_GID=\$(id -g) \\
  -v "$abs":/work -w /work -v /srv/trx64-build/cache:/cache -v /srv/containers/1541ultimate-ci/ccache:/ccache \\
  u64-build-env:ci bash -c '$img_setup
if [ -f /opt/esp/esp-idf/export.sh ]; then set +u; . /opt/esp/esp-idf/export.sh >/dev/null; set -u; fi
$inner'
EOF
)"
printf '%s\n' "$run" | ssh "$host" "cat > $tree/.dev-run.sh"
slot='~/scratch/appslot.sh'
if ssh "$host" "[ -x $slot ]"; then
  echo "=== dev.sh $mode: waiting for an app slot (3 at a time, never beside Vivado) ..."
  ssh "$host" "$slot bash $tree/.dev-run.sh" && rc=0 || rc=$?
else
  echo "=== dev.sh $mode: WARNING ~/scratch/appslot.sh is missing on $host: no slot limit, no Vivado check" >&2
  ssh "$host" "bash $tree/.dev-run.sh" && rc=0 || rc=$?
fi
lap "$mode on $host (rc=$rc)"
[ "$rc" -eq 0 ] || { echo "=== dev.sh $mode: FAILED (rc=$rc)" >&2; exit "$rc"; }

case "$mode" in riscv|emu|integrate)
  out=".ci/dev/$slug"; mkdir -p "$out"
  for f in hostapp.app hostapp.elf coreapp.app coreapp.bin coreapp.elf unzip.u2a registry.u2a netdrives.u2a; do
    scp -q "$host:$tree/.dev-out/trxapps/$f" "$out/" 2>/dev/null || echo "(no $f in the result)"
  done
  rm -rf "$out"/trx64-sdk-*   # the SDK package of the build (tools/sdk_pack.sh): the tarball, unpacked beside it
  if scp -q "$host:$tree/.dev-out/trxapps/trx64-sdk-*.tar.gz" "$out/" 2>/dev/null; then tar -xzf "$out"/trx64-sdk-*.tar.gz -C "$out" && chmod -R a+rX "$out"/trx64-sdk-*; else echo "(no SDK package in the result)"; fi
  ls -l "$out"; shasum -a 256 "$out"/hostapp.app "$out"/coreapp.bin 2>/dev/null || sha256sum "$out"/hostapp.app "$out"/coreapp.bin
  lap "images to $out" ;;
esac

if [ "$mode" = emu ] || [ "$mode" = integrate ]; then
  # which app(s) this branch touches: the diff against integration plus untracked files (the working tree is what counts)
  mbase="$(git merge-base HEAD origin/integration 2>/dev/null || git merge-base HEAD integration 2>/dev/null || true)"
  files="$( { [ -z "$mbase" ] || git diff --name-only "$mbase"; git ls-files -o --exclude-standard; } | sort -u)"
  core_touched="" host_touched=""
  # a here-string, not a pipe: `grep -q` leaves at the first hit, a long list then breaks the pipe and pipefail called a touched app untouched (T336 S9: "the host app is not touched" on a branch that changed host/app/lib)
  grep -qE '^(coreapp/|app/|apps/|vendor/gideon/(software|tools|target)/|tests/(ui|coreapp)/)' <<<"$files" && core_touched=1
  grep -qE '^(host-app/|host/app/|app/|coreapp/|vendor/gideon/(software|tools|target)/|tests/hostapp/)' <<<"$files" && host_touched=1
  [ -n "$mbase" ] || { echo "=== dev.sh $mode: no merge-base with integration found: both apps count as touched" >&2; core_touched=1 host_touched=1; }
  # the host's emulator scripts run on the Mac (ci/ue2emu.sh finds the local ue2emu build), with the kit the matrix's host-emu job makes (ci/emu_kit.sh): since T284 the
  # build stage links no core app of its own (tools/core_toml.py list-own-app is empty) and the builder has no ue2emu image of UE2EMU_TAG. The core of the round is the
  # newest diag lane's deliver pair of integration (diag.cor and diag.elf, one link: the round runs the .cor's app with the ELF's symbols), the host app this build's.
  if [ -z "$host_touched" ]; then
    echo "=== dev.sh $mode: the host app is not touched by this branch: no emulator script was run"
  else
    img="$out/emu-img" repo="$(gh repo view --json nameWithOwner -q .nameWithOwner)"
    kit="$(mktemp -d "${TMPDIR:-/tmp}/dev-emu-kit.XXXXXX")/kit"   # outside the checkout: ci/emu_kit.sh makes the ROM folder's tree id in a git repository of its own
    rm -rf "$img" "$out/emu"; mkdir -p "$img" "$out/emu"
    scp -q "$host:$tree/.dev-out/trxapps/hostapp_emu.elf" "$img/"
    scp -q "$host:$tree/.dev-out/trxapps/registry.u2a" "$img/" 2>/dev/null || true   # T239.4.2 D9: emu_t328.sh puts it into /Flash/trx
    aid="$(gh api "repos/$repo/actions/artifacts?name=deliver-diag&per_page=50" -q '[.artifacts[] | select(.workflow_run.head_branch == "integration" and (.expired | not))][0].id')"
    [ -n "$aid" ] && gh api "repos/$repo/actions/artifacts/$aid/zip" > "$img/deliver-diag.zip" && unzip -q -o "$img/deliver-diag.zip" diag.cor diag.elf -d "$img" && rm -f "$img/deliver-diag.zip" ||
      { echo "=== dev.sh $mode: no deliver-diag artifact of integration to be had (artifact '$aid')" >&2; exit 1; }
    nice -n 15 ci/emu_kit.sh "$kit" --firmware "$img/hostapp_emu.elf" --cor "$img/diag.cor" --core diag | tail -1 ||
      { echo "=== dev.sh $mode: ci/emu_kit.sh failed" >&2; exit 1; }
    erc=0
    EMU_OWN_APP=diag UE2EMU_KIT="$kit" nice -n 15 tests/hostapp/emu_host.sh "$PWD/$img" "$PWD/$out/emu/host" || { [ $? = 77 ] || erc=1; }
    EMU_OWN_APP=diag UE2EMU_KIT="$kit" nice -n 15 tests/hostapp/emu_t328.sh "$PWD/$img" "$PWD/$out/emu/t328" || { [ $? = 77 ] || erc=1; }
    EMU_OWN_APP=diag UE2EMU_KIT="$kit" nice -n 15 tests/hostapp/emu_t512.sh "$PWD/$img" "$PWD/$out/emu/t512" || { [ $? = 77 ] || erc=1; }   # T512 S9: F5 with a made-up registry: a bundle core, an earlier release, an unknown file
    UE2EMU_KIT="$kit" nice -n 15 tests/hostapp/emu_t367.sh "$PWD/$img" "$PWD/$out/emu/t367" || { [ $? = 77 ] || erc=1; }   # T367 S11: the FTP server resumes, curl and raw commands, the card read back
    for sdk_tgz in "$out"/trx64-sdk-*.tar.gz; do [ ! -f "$sdk_tgz" ] || UE2EMU_KIT="$kit" nice -n 15 tests/sdk_minimal/run.sh "$sdk_tgz" "$PWD/$out/emu/minimal" || { [ $? = 77 ] || erc=1; }; done   # T354 S9: the smallest application of the package riscv left
    rm -rf "${kit%/kit}"
    lap "emulator scripts on the Mac (rc=$erc, artifact $aid, pictures in $out/emu)"
    [ "$erc" -eq 0 ] || { echo "=== dev.sh $mode: emulator scripts FAILED (rc=$erc)" >&2; exit "$erc"; }
  fi
  emu="${UE2EMU:-$HOME/Development/u64-emulator/target/release/ue2emu}"
  if [ -n "$core_touched" ] && [ -x "$emu" ] && [ -f "$out/coreapp.app" ]; then
    echo "=== dev.sh $mode: tests/ui on the Mac (local ue2emu) with $out/coreapp.app"
    COREAPP="$ROOT/$out/coreapp.app" nice -n 15 tests/ui/run.sh
    lap "tests/ui"
  fi
fi
echo "=== dev.sh $mode: ok"
