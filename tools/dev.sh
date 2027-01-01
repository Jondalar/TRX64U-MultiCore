#!/usr/bin/env bash
# T174 D1, T278 D13: ONE entry point of the dev loop, for people and agents. Run it on the Mac, in the checkout you work in. It builds and tests on GitHub's own runners, in the
# image and with the commands of the pipeline (.github/workflows/dev.yml, ci/dev_run.sh); nothing is built on the Mac and no machine of ours is needed.
#
#   tools/dev.sh build     [--branch B] [--clean]   compile and link both applications (hostapp, coreapp); no images
#   tools/dev.sh test      [--branch B]             the host tests of the applications: `ci/apptests.sh --tier fast` (the unit tests of what changed); DEV_TIER=integration runs what the pipeline of a release branch runs, the controls too
#                                                   DEV_KEEP_GOING=1 runs every unit and names every red one, DEV_SUITES="hostapp hostapp_render" names the suites
#   tools/dev.sh riscv     [--branch B] [--clean]   the build stage of the pipeline (ci/trxapps.sh): the RISC-V images, size check, unzip;
#                                                   the images come back to .ci/dev/<branch>/
#   tools/dev.sh update    [--branch B]             riscv, then the installer (.cfw, .ue2) and both .txu with the published bitstreams of this tree's keys -> .ci/dev/<branch>/update/, and the
#                                                   installer's builds for the emulator (both.cfw, 50t.cfw, the packages of tests/updater/mk_t53_pkgs.sh) -> .ci/dev/<branch>/emutest/. Only on GitHub.
#   tools/dev.sh emu       [--branch B] [--clean]   the emulator scripts of the host app when this branch touches it (T174 D2.2/D2.8): the images are built as `riscv` does,
#                                                   then ue2emu runs ON THE MAC (ci/ue2emu.sh finds the local build) with the kit of the matrix's host-emu
#                                                   job (ci/emu_kit.sh: the pinned ROM folder, a flash image, the diag profile, and the diag.cor and diag.elf of the newest
#                                                   deliver-diag artifact of integration): tests/hostapp/emu_host.sh (host > diag.cor > core menu > back and the host
#                                                   menu's flows), then tests/hostapp/emu_t328.sh (F8 System's tabs, the Ethernet page, F5 Download with this build's
#                                                   registry.u2a, its heap lines and F5's self-repair from a .txu); PNGs, logs and summary.txt in .ci/dev/<branch>/emu/.
#                                                   The Mac's own tests/ui (the profile cores) runs for the core app when a local ue2emu exists (UE2EMU).
#   tools/dev.sh integrate [--branch B] [--clean]   everything before a merge, in the order of the principles (D2.2/D2.5): the native tests first (ci/render.sh -f
#                                                   with every negative control: CONTROLS_ALL=1, host tests, render benches, file benches), then the RISC-V
#                                                   images, then the emulator scripts on the Mac (as `emu`)
#
# On GitHub: the working tree is what counts, committed or not, of the files git tracks (or has staged). An untracked file that no ignore rule names stops the run, because the
# repository is public: --add PATH (a file or folder, from the top of the checkout; may be repeated) takes that one, --untracked takes all of them; both list what goes. It becomes ONE commit on top of the merge base with integration (made beside your index and branch, which stay as they are),
# pushed to dev/<branch> of this public repository; tools/check_public_tree.py checks that commit first and the pre-push hook checks it as any push; without one of them nothing is pushed. The push starts the run, this script
# follows it, prints the red lines and the end of its log (whole: .ci/dev/<branch>/<mode>.log), takes the results home, deletes dev/<branch> again and exits with the run's result.
# One run per branch: a newer one cancels the older. --branch B only names the ref and the folder (default: the current branch), so two checkouts or agents never share one. Ctrl-C cancels
# the run. --clean builds without the image cache and ccache. CI_APPTESTS_FORCE=1, CCACHE_DISABLE=1 and UPDATE_GOLDEN=1 go with the run (golden files come back in .ci/dev/<branch>/golden/).
#
# DEV_HOST=<ssh host>: build on that machine instead (docker, the image u64-build-env:ci): tools/treesync.py copies the changed files to ~/dev-trees/<branch> there (build outputs stay, make
# rebuilds only what changed), DEV_TREES names another folder, DEV_CPUS the cores. Runs go through ~/scratch/appslot.sh of that host when it is there (three app runs at a time, never beside
# Vivado). DEV_APPTESTS_OK=/tmp/ok DEV_CCACHE_DIR=/tmp/cc is a cold test run there.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"
mode="${1:-}"; [ $# -eq 0 ] || shift
branch="" clean="" untracked="" adds=()
while [ $# -gt 0 ]; do
  case "$1" in
    --branch) branch="${2:?--branch needs a name}"; shift 2 ;;
    --clean) clean=1; shift ;;
    --untracked) untracked=1; shift ;;
    --add) adds+=("${2:?--add needs a path}"); shift 2 ;;
    -*) echo "tools/dev.sh: unknown argument $1" >&2; exit 2 ;;
    *) echo "tools/dev.sh: unknown argument $1" >&2; exit 2 ;;
  esac
done
case "$mode" in build|test|riscv|update|emu|integrate) ;; *) sed -n '2,/^set -euo/p' "$0" | sed '$d' | sed 's/^# \{0,1\}//'; exit 2 ;; esac
[ -n "$branch" ] || branch="$(git rev-parse --abbrev-ref HEAD)"
slug="$(printf '%s' "$branch" | tr '/ ' '__')"
out=".ci/dev/$slug"; mkdir -p "$out"
case "$mode" in riscv|emu|integrate|update) rm -rf "$out"/trx64-sdk-* ;; esac
t0=$SECONDS
lap() { printf '=== dev.sh %s: %s took %ds\n' "$mode" "$1" $((SECONDS - t0)); t0=$SECONDS; }

if [ -n "${DEV_HOST:-}" ]; then     # ---- a machine reached by ssh
host="$DEV_HOST"
[ "$mode" != update ] || { echo "tools/dev.sh: update runs on GitHub only (leave DEV_HOST out)" >&2; exit 2; }
tree="${DEV_TREES:-dev-trees}/$slug"   # relative to the host's home
python3 -I tools/treesync.py "$ROOT" "$tree" --host "$host" ${clean:+--clean}
lap "tree sync"
abs="$(ssh "$host" "cd $tree && pwd")"
# the files this branch changed against integration (merge-base, D48), plus untracked ones: the base of "changed" in the host's tree (img_setup)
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
  for f in hostapp.app hostapp.elf hostapp_emu.elf coreapp.app coreapp.bin coreapp.elf unzip.u2a terminal.u2a registry.u2a netdrives.u2a sample.u2a; do
    scp -q "$host:$tree/.dev-out/trxapps/$f" "$out/" 2>/dev/null || echo "(no $f in the result)"
  done
  scp -q "$host:$tree/.dev-out/trxapps/trx64-sdk-*.tar.gz" "$out/" 2>/dev/null || true ;;
esac
else     # ---- GitHub
repo="$(gh repo view --json nameWithOwner -q .nameWithOwner)"
ref="dev/$branch"
[ "$branch" != HEAD ] || { echo "tools/dev.sh: no branch is checked out: name one with --branch" >&2; exit 2; }
base="$(git merge-base HEAD origin/integration 2>/dev/null || true)"
[ -n "$base" ] || { echo "tools/dev.sh: no merge base with origin/integration (git fetch origin)" >&2; exit 1; }
# the push goes to a public repository: both checks have to be there before anything is made
hook="$(git rev-parse --git-path hooks)/pre-push"
[ -f tools/check_public_tree.py ] || { echo "tools/dev.sh: tools/check_public_tree.py is missing: nothing is pushed" >&2; exit 1; }
[ -x "$hook" ] && grep -q check_public_tree.py "$hook" || { echo "tools/dev.sh: the pre-push hook of this repository is not switched on (git config core.hooksPath .githooks): nothing is pushed" >&2; exit 1; }
# untracked files go only when they are named
take=() rest=()
while IFS= read -r -d '' f; do
  hit="$untracked"
  for a in ${adds[@]+"${adds[@]}"}; do a="${a#./}"; a="${a%/}"; case "$f" in "$a"|"$a"/*) hit=1 ;; esac; done
  if [ -n "$hit" ]; then take+=("$f"); else rest+=("$f"); fi
done < <(git ls-files -z -o --exclude-standard)
for a in ${adds[@]+"${adds[@]}"}; do
  a="${a#./}"; a="${a%/}"; hit=""
  for f in ${take[@]+"${take[@]}"}; do case "$f" in "$a"|"$a"/*) hit=1 ;; esac; done
  [ -n "$hit" ] || { echo "tools/dev.sh: --add $a: no untracked file of that name (a path from the top of the checkout; an ignored file does not go)" >&2; exit 2; }
done
if [ ${#rest[@]} -gt 0 ]; then
  { echo "tools/dev.sh: these files are not tracked by git, and the run is pushed to the public repository $repo:"; printf '  %s\n' "${rest[@]}"
    echo "Nothing was pushed. Take single ones along with --add PATH, all of them with --untracked, or remove or ignore them."; } >&2
  exit 1
fi
[ ${#take[@]} -eq 0 ] || { echo "=== dev.sh $mode: untracked files that go along to the public repository:"; printf '  %s\n' "${take[@]}"; }
# the working tree as one commit: a copy of the index takes every change of a tracked file and the named new ones, .dev-run says what to do
w="$(mktemp -d "${TMPDIR:-/tmp}/dev-sh.XXXXXX")"; run=""
trap 'rm -rf "$w"' EXIT
cp "$(git rev-parse --git-path index)" "$w/index"
GIT_INDEX_FILE="$w/index" git add -u
[ ${#take[@]} -eq 0 ] || GIT_INDEX_FILE="$w/index" git --literal-pathspecs add -- "${take[@]}"
gmode="$mode"; [ "$mode" != emu ] || gmode=riscv
opts() {
  printf '%s\n' "DEV_MODE=$gmode" "DEV_BRANCH=$branch" "DEV_HEAD=$(git rev-parse --short=8 HEAD)" "DEV_SUITES=${DEV_SUITES:-}" "DEV_TIER=${DEV_TIER:-}" "DEV_KEEP_GOING=${DEV_KEEP_GOING:+1}" \
    "DEV_CLEAN=$clean" "CI_APPTESTS_FORCE=${CI_APPTESTS_FORCE:+1}" "CCACHE_DISABLE=${CCACHE_DISABLE:+1}" "UPDATE_GOLDEN=${UPDATE_GOLDEN:+1}"
}
blob="$(opts | git hash-object -w --stdin)"
GIT_INDEX_FILE="$w/index" git update-index --add --cacheinfo "100644,$blob,.dev-run"
commit="$(GIT_INDEX_FILE="$w/index" git write-tree | xargs -I{} git commit-tree {} -p "$base" -m "dev run: $gmode of $branch (T278 D13, a scratch commit of tools/dev.sh)")"
python3 -I tools/check_public_tree.py --rev "$commit" > "$w/check" 2>&1 || { cat "$w/check" >&2; echo "=== dev.sh $mode: the public-tree check refused the commit: nothing was pushed" >&2; exit 1; }
git push -q --force origin "$commit:refs/heads/$ref" 2> "$w/push" || { cat "$w/push" >&2; exit 1; }
drop_ref() { git push -q --force-with-lease="refs/heads/$ref:$commit" origin ":refs/heads/$ref" 2>/dev/null || true; }     # not when a newer run has moved it
stop() { [ -z "$run" ] || gh api -X POST "repos/$repo/actions/runs/$run/cancel" >/dev/null 2>&1 || true; drop_ref; echo "=== dev.sh $mode: stopped, the run is cancelled" >&2; exit 130; }
trap stop INT TERM
for _ in $(seq 1 40); do
  run="$(gh api "repos/$repo/actions/runs?head_sha=$commit" -q '[.workflow_runs[] | select(.path | endswith("/dev.yml")) | .id][0] // empty' 2>/dev/null || true)"
  [ -z "$run" ] || break; sleep 3
done
[ -n "$run" ] || { echo "=== dev.sh $mode: GitHub started no run for $ref ($commit)" >&2; drop_ref; exit 1; }
echo "=== dev.sh $mode: https://github.com/$repo/actions/runs/$run (commit ${commit:0:8} on ${base:0:8})"
lap "push and start"
last="" status=""
while [ "$status" != completed ]; do
  sleep 8
  status="$(gh api "repos/$repo/actions/runs/$run" -q .status 2>/dev/null || true)"
  step="$(gh api "repos/$repo/actions/runs/$run/jobs" -q '[.jobs[0].steps[]? | select(.status == "in_progress") | .name][0] // empty' 2>/dev/null || true)"
  [ -z "$step" ] || [ "$step" = "$last" ] || { echo "    $((SECONDS - t0)) s: $step"; last="$step"; }
done
end=""; for _ in 1 2 3 4 5; do end="$(gh api "repos/$repo/actions/runs/$run" -q .conclusion 2>/dev/null)" && break; sleep 5; done
rc=0; [ "$end" = success ] || rc=1
mkdir -p "$out"; log="$out/$mode.log"
job="$(gh api "repos/$repo/actions/runs/$run/jobs" -q '.jobs[0].id // empty')"
lg() { gh api "$@" "repos/$repo/actions/jobs/$job/logs" 2>/dev/null; }     # a newer gh prints colours only when told so
[ -z "$job" ] || { lg --allow-escape-sequences || lg; } | python3 -I -c 'import re, sys
for l in sys.stdin.buffer:     # without the time stamps and colours of GitHub
    sys.stdout.buffer.write(re.sub(rb"\x1b\[[0-9;]*m", b"", re.sub(rb"^(\xef\xbb\xbf)?[0-9TZ:.-]{20,} ", b"", l)))' > "$log" || true
grep "^=== dev run $mode: ok" "$log" >/dev/null 2>&1 || rc=1     # the step may fail without making the run red (dev.yml: no failure mails); without this line it did not pass
[ -s "$log" ] || echo "=== dev.sh $mode: the log could not be read: gh run view $run --log" >&2
if [ "$rc" != 0 ]; then
  echo "=== dev.sh $mode: the run ended $end$([ "$end" != cancelled ] || echo " (a newer run of $ref cancels an older one)"); before its first error:" >&2
  awk '/^##\[error\]/ { for (i = n - 25; i < n; i++) if (i in l) print l[i]; exit } { l[n++] = $0 }' "$log" >&2 || true
  echo "--- every red line:" >&2
  grep -nE '^##\[error\]|(^|[^A-Za-z_-])(FAIL|FAILED|RED|CHILD RED|LANE RED)([^A-Za-z_]|$)|(error|Error|ERROR):|^make.*\*\*\*|undefined reference' "$log" 2>/dev/null | grep -vE ' 0 (FAIL|failed)|FAIL 0' | head -60 >&2 || true
fi
echo "--- the end of the run's log (whole: $log)"
awk '/^=== dev run|^=== apptests|units: ran|^=== child|^##\[error\]/' "$log" 2>/dev/null | tail -25 || true
if [ "$(gh api "repos/$repo/actions/runs/$run/artifacts?name=dev" -q .total_count 2>/dev/null || echo 0)" != 0 ]; then
  aid="$(gh api "repos/$repo/actions/runs/$run/artifacts?name=dev" -q '.artifacts[0].id')"
  gh api "repos/$repo/actions/artifacts/$aid/zip" > "$w/dev.zip" && mkdir "$w/res" && unzip -q "$w/dev.zip" -d "$w/res"
  [ ! -d "$w/res/images" ] || cp -R "$w/res/images/." "$out/"
  for d in update emutest golden; do [ ! -d "$w/res/$d" ] || { rm -rf "${out:?}/$d"; cp -R "$w/res/$d" "$out/$d"; ls -l "$out/$d"; }; done
fi
drop_ref
# GitHub keeps 10 GB of caches for the whole repository: only the newest one of this ref stays
gh api "repos/$repo/actions/caches?ref=refs/heads/$ref&key=dev-&sort=created_at&direction=desc&per_page=100" -q '.actions_caches[1:][].id' 2>/dev/null |
  while read -r c; do gh api -X DELETE "repos/$repo/actions/caches/$c" >/dev/null 2>&1 || true; done
trap - INT TERM
lap "$mode on GitHub (rc=$rc)"
fi
[ "$rc" -eq 0 ] || { echo "=== dev.sh $mode: FAILED (rc=$rc)" >&2; exit "$rc"; }

case "$mode" in riscv|emu|integrate|update)
  if sdk="$(ls "$out"/trx64-sdk-*.tar.gz 2>/dev/null)"; then tar -xzf "$sdk" -C "$out" && chmod -R a+rX "$out"/trx64-sdk-*; else echo "(no SDK package in the result)"; fi     # the SDK package of the build (tools/sdk_pack.sh): the tarball, unpacked beside it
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
  # build stage links no core app of its own (tools/core_toml.py list-own-app is empty). The core of the round is the
  # newest diag lane's deliver pair of integration (diag.cor and diag.elf, one link: the round runs the .cor's app with the ELF's symbols), the host app this build's.
  if [ -z "$host_touched" ]; then
    echo "=== dev.sh $mode: the host app is not touched by this branch: no emulator script was run"
  else
    img="$out/emu-img" repo="$(gh repo view --json nameWithOwner -q .nameWithOwner)"
    kit="$(mktemp -d "${TMPDIR:-/tmp}/dev-emu-kit.XXXXXX")/kit"   # outside the checkout: ci/emu_kit.sh makes the ROM folder's tree id in a git repository of its own
    rm -rf "$img" "$out/emu"; mkdir -p "$img" "$out/emu"
    cp "$out/hostapp_emu.elf" "$img/"
    cp "$out/registry.u2a" "$img/" 2>/dev/null || true   # T239.4.2 D9: emu_t328.sh puts it into /Flash/trx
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
