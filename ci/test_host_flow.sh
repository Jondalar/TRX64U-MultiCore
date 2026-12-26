#!/usr/bin/env bash
# T87 S3/S4/S10, T100 D9/D10, T284 on the flow of ci/bitstream.sh c64u (the host as ONE flat full build, plus the aux designs) with a FAKE vivado (no Vivado):
# which entries are built and which are hits, in a scratch clone with a scratch cache. The fake writes the files the real scripts write and a timing report with a
# settable slack; it is not a model of Vivado, it only lets the shell side (keys, cache layout, host_sha, pins, failure handling, lanes) be run.
set -euo pipefail
unset GITHUB_REF_TYPE GITHUB_REF_NAME GITHUB_EVENT_NAME   # a tag run's environment must not reach the scenarios this test builds itself (run 2449)
unset CI_BRANCH CI_REF_TYPE   # nor the job's: ci_branch (ci/lib.sh) reads CI_BRANCH before GITHUB_REF_NAME, and the lint job sets it (run 44733578835)
# T215: this test moves keys by appending a comment line to a source; it tests the plumbing, not the normaliser, so keys are the raw content hash here
# (the normaliser has its own test: ci/test_code_hash.py).
export CODE_HASH=raw
cd "$(dirname "${BASH_SOURCE[0]}")/.."
SRC="$PWD"
W="$(mktemp -d)"; trap 'rm -rf "${W:?}"' EXIT
git clone -q "$SRC" "$W/repo" 2>/dev/null
git -C "$SRC" ls-files -z -m -o --exclude-standard -- ci host cores vendor tools designs | while IFS= read -r -d '' f; do
  [ -f "$f" ] && { mkdir -p "$W/repo/$(dirname "$f")"; cp "$f" "$W/repo/$f"; }
done
git -C "$SRC" ls-files -z -d -- ci host cores vendor tools designs | while IFS= read -r -d '' f; do rm -f "$W/repo/$f"; done
R="$W/repo"
git -C "$R" add -A; git -C "$R" -c user.name=t -c user.email=t@t commit -q --allow-empty -m scratch
git -C "$R" checkout -q -b scratch1

mkdir -p "$W/bin"
cat > "$W/bin/vivado" <<'EOF'
#!/usr/bin/env bash
# fake: vivado -mode batch -nojournal -log <log> -source <tcl>; the run is told apart by the directory it runs in
[ "${1:-}" = -version ] && { echo "vivado v2024.1 (fake)"; exit 0; }
while [ $# -gt 0 ]; do case "$1" in -log) log="$2"; shift ;; -source) tcl="$2"; shift ;; esac; shift; done
n="$(basename "$PWD")"
echo "$n/$tcl key8=${TRX_HOST_KEY8:-}${TRX_PART:+ part=$TRX_PART build=${TRX_BUILD:-}}" >> "$FAKE_LOG"
bdir="${TRX_BUILD:-build}"; mkdir -p "$bdir"
[ "${FAKE_SLEEP:-}" != "$n" ] || exec sleep 120    # a run that does not finish
wns="${FAKE_WNS:-0.5}"
rpt() { printf 'WNS(ns)  TNS(ns)\n-------  -------\n  %s   0.000\n' "$1" > "$bdir/timing.rpt"; echo "| Slice LUTs | 1 |" > "$bdir/utilization.rpt"; }
case "$n" in
  host)
    rpt "$wns"
    # the host's full bitstream carries the key the run was given (the AXSS word, tools/vivado_lib.tcl trx_axss), and nothing of a partition
    [ -n "${FAKE_NO_BIT:-}" ] || { printf 'bit key %s\n' "${TRX_HOST_KEY8:-none}" > "$bdir/c64_basic.bit"; head -c "${FAKE_BIT_BYTES:-64}" /dev/urandom >> "$bdir/c64_basic.bit"; }
    echo "=== done" > "$log" ;;
  *)  # ddr2_test / hdmi_test
    head -c 16 /dev/urandom > "$bdir/$n.bit"; rpt 0.4; echo done > "$log" ;;
esac
EOF
chmod +x "$W/bin/vivado"
export PATH="$W/bin:$PATH" FAKE_LOG="$W/vivado.calls" CI_BIT_CACHE="$W/cache/bit" TRX_CACHE="$W/cache" CI_HANDOFF="$W/handoff"
# the heavy lock of this test is its own: the shared /cache/heavy.lock exists only on the builder, and a test must not take a real Vivado slot
export CI_HEAVY_LOCK="$W/heavy.lock" CI_HEAVY_SLOT_DIR="$W/slots"
export GITHUB_REF_NAME=scratch1 GITHUB_RUN_ID=1 CI_GC_BRANCHES="$W/branches"
printf 'main\nscratch1\nscratch2\n' > "$W/branches"
: > "$FAKE_LOG"

stage() { # stage <branch> [lane args...]: run the stage in the scratch clone, return its exit code; calls go to $FAKE_LOG
  local b="$1"; shift; : > "$FAKE_LOG"
  GITHUB_REF_NAME="$b" "$R/ci/bitstream.sh" c64u "$@" > "$W/out.$b.txt" 2>&1
}
calls() { grep -c "$1" "$FAKE_LOG" || true; }
fail() { echo "FAIL: $*"; tail -30 "$W/out.${CUR:-scratch1}.txt" 2>/dev/null; exit 1; }
commit() { git -C "$R" -c user.name=t -c user.email=t@t commit -qam "$1"; }
hostbuilds() { calls '^host/build.tcl'; }
OUT="$W/handoff/bit-c64u"

# 1. cold cache: the host (one run, no other target) + ddr2_test + hdmi_test
CUR=scratch1; stage scratch1 || fail "cold run"
[ "$(hostbuilds)" = 1 ] || fail "cold run: the host was not built once"
[ "$(calls 'ddr2_test/')" = 1 ] && [ "$(calls 'hdmi_test/')" = 1 ] || fail "cold run: the aux designs were not built once each"
[ "$(ls "$CI_BIT_CACHE" | grep -c .)" = 2 ] && [ "$(ls -d "$CI_BIT_CACHE"/host-* | wc -l | tr -d ' ')" = 1 ] && [ "$(ls -d "$CI_BIT_CACHE"/aux-* | wc -l | tr -d ' ')" = 1 ] || fail "cold run: the cache holds host-<H> and aux-<A> and nothing else: $(ls "$CI_BIT_CACHE")"
grep -q "host cache miss" "$W/out.scratch1.txt" || fail "no 'host cache miss' line"
H1="$(ls -d "$CI_BIT_CACHE"/host-*)"
for f in c64_basic.bit host.timing.rpt host.utilization.rpt host.steps.txt manifest.json DONE; do [ -e "$H1/$f" ] || fail "host entry lacks $f"; done
[ ! -e "$H1/static_routed.dcp" ] && [ ! -e "$H1/host.bit" ] || fail "the host entry holds a layer file (static_routed.dcp / host.bit)"
[ -f "$H1/pins/branch.scratch1" ] || fail "pins missing"
for f in c64_basic.bit ddr2_test.bit hdmi_test.bit layers.json key SHA256SUMS; do [ -s "$OUT/$f" ] || fail "stage directory lacks $f"; done
[ -e "$OUT/DONE" ] || fail "stage directory lacks DONE"
HK="$(cat "$OUT/key")"
[ "${H1##*/host-}" = "$HK" ] || fail "the stage key is not the host entry's key"
[ "$(head -1 "$OUT/c64_basic.bit")" = "bit key $(printf '%s' "$HK" | cut -c1-8)" ] || fail "the host build was not given the first 8 hex of the host key (TRX_HOST_KEY8): $(head -1 "$OUT/c64_basic.bit")"
python3 -c 'import json,sys,hashlib; d=json.load(open(sys.argv[1])); m=json.load(open(sys.argv[2])); assert d["host"]["host_id"] == sys.argv[3] and "cores" not in d, d; assert m["host_sha"] == hashlib.sha256(open(sys.argv[4],"rb").read()).hexdigest()' \
  "$OUT/layers.json" "$H1/manifest.json" "$HK" "$H1/c64_basic.bit" || fail "layers.json / host_sha"
grep -q '^host ' "$OUT/wns.txt" && grep -q '^c64_basic ' "$OUT/wns.txt" && grep -q '^ddr2_test ' "$OUT/wns.txt" || fail "wns.txt lacks a line: $(cat "$OUT/wns.txt")"

# 2. nothing changed: all hits, nothing built (S4 in its simplest form)
stage scratch1 || fail "warm run"
[ -z "$(cat "$FAKE_LOG")" ] || fail "warm run built something: $(cat "$FAKE_LOG")"
grep -q "host cache hit" "$W/out.scratch1.txt" || fail "warm run: no hit line"
[ -s "$OUT/c64_basic.bit" ] || fail "warm run: the host image was not handed over"

# 3. S4: another branch, same sources: the same host entry, no build
git -C "$R" checkout -q -b scratch2
CUR=scratch2; stage scratch2 || fail "second branch"
[ -z "$(cat "$FAKE_LOG")" ] || fail "second branch rebuilt something"
[ "$(ls -d "$CI_BIT_CACHE"/host-* | wc -l | tr -d ' ')" = 1 ] || fail "S4: the cache holds more than one host entry"
[ -f "$H1/pins/branch.scratch2" ] || fail "S4: the second branch did not pin the shared host"

# 4. a host change: a new host entry, aux stays a hit
echo "// host change" >> "$R/host/overlay.v"; commit "host change"
stage scratch2 || fail "host change"
[ "$(hostbuilds)" = 1 ] || fail "a host change must build the host: $(cat "$FAKE_LOG")"
[ "$(calls 'ddr2_test/')" = 0 ] || fail "a host change (overlay.v is no aux input) built the aux designs: $(cat "$FAKE_LOG")"
[ "$(ls -d "$CI_BIT_CACHE"/host-* | wc -l | tr -d ' ')" = 2 ] || fail "a host change: two host entries expected"

# 4b. the VERSION of the host gateware is no input: a bump moves no key, nothing is built
echo "# bump" >> "$R/host/version.toml"; commit "version"
stage scratch2 || fail "version bump"
[ -z "$(cat "$FAKE_LOG")" ] || fail "a version bump built something: $(cat "$FAKE_LOG")"

# 4c. a large core's file moves no host key: nothing is built
echo "// core" >> "$R/cores/diag/mono/layer2_diag.v"; commit "diag change"
stage scratch2 || fail "a large core's change"
[ -z "$(cat "$FAKE_LOG")" ] || fail "a large core's change built the host: $(cat "$FAKE_LOG")"

# 5. S10: timing missed: the stage fails, caches nothing, still hands over the aux files
echo "// host change 2" >> "$R/host/overlay.v"; commit "host change 2"
n_host="$(ls -d "$CI_BIT_CACHE"/host-* | wc -l | tr -d ' ')"
rm -rf "$W/handoff.red"
if FAKE_WNS=-0.2 stage scratch2; then fail "S10: the stage passed with the host at WNS -0.2"; fi
[ "$(ls -d "$CI_BIT_CACHE"/host-* | wc -l | tr -d ' ')" = "$n_host" ] || fail "S10: the failed host changed the cache"
grep -q "timing failed for the host" "$W/out.scratch2.txt" || fail "S10: no timing failure line"
grep -q "RED target host" "$W/out.scratch2.txt" || fail "S10: the red host is not named"
[ -f "$W/handoff.red/bit-c64u.host" ] || fail "D9.6: no red marker for the host"
[ -s "$OUT/ddr2_test.bit" ] && [ -f "$OUT/DONE" ] || fail "D9.6: the red host stopped the hand-over of the aux designs"
[ ! -e "$OUT/c64_basic.bit" ] || fail "S10: a failed host left an image"
rm -rf "$W/handoff.red"
# 5b. no bitstream written at all: red as well
if FAKE_NO_BIT=1 stage scratch2; then fail "the stage passed with a host that wrote no bitstream"; fi
grep -q "RED target host" "$W/out.scratch2.txt" && [ -f "$W/handoff.red/bit-c64u.host" ] || fail "no bitstream: the host is not red"
rm -rf "$W/handoff.red"
# 5c. D9-8: a host run that does not finish is stopped at the limit and red as a timeout
t0=$SECONDS
if CI_LIMIT_SECONDS=3 FAKE_SLEEP=host stage scratch2; then fail "D9-8: the stage passed with a stopped host"; fi
[ $((SECONDS - t0)) -lt 60 ] || fail "D9-8: the hanging host was not stopped at the limit ($((SECONDS - t0)) s)"
grep -q "TIMEOUT: the host run was stopped" "$W/out.scratch2.txt" || fail "D9-8: no TIMEOUT line"
[ -f "$W/handoff.red/bit-c64u.host" ] && grep -q timeout "$W/handoff.red/bit-c64u.host" || fail "D9-8: the stopped host is not red as a timeout"
rm -rf "$W/handoff.red"
# the same limit on a host that finishes is no timeout and no red target
CI_LIMIT_SECONDS=3 stage scratch2 || fail "D9-8 control: a fast host under the limit failed"
if grep -q "TIMEOUT" "$W/out.scratch2.txt" || [ -e "$W/handoff.red/bit-c64u.host" ]; then fail "D9-8 control: a host that finishes was reported as timeout"; fi
[ -s "$OUT/c64_basic.bit" ] || fail "D9-8 control: no image"

# 6. T100 D9: the plan. The plan names nothing: a hit is marked, a cache miss is built and marked, and a named miss carries no 'unnamed' mark
planfile() { # planfile <host yes|no>: $HANDOFF/plan.json naming the host or nothing
  python3 - "$W/handoff/plan.json" "$1" <<'PYP'
import json, sys
dst, h = sys.argv[1:]
json.dump({"version": 1, "host": h == "yes", "aux": False, "dfx": [], "large": [], "apps": {}, "limits": {"host": 150, "aux": 45, "large": 120},
           "lanes": {"host": h == "yes", "dfx": [], "large": []}}, open(dst, "w"))
PYP
}
git -C "$R" ls-files -z -- 'host/build_*' | xargs -0 git -C "$R" rm -q --cached -- 2>/dev/null || true
printf 'host/build_*\ndesigns/*/build\n' >> "$R/.git/info/exclude"
commit "no build output in the tree" || true
planfile no; stage scratch2 || fail "D9-7: plan naming nothing, warm cache"
[ -z "$(cat "$FAKE_LOG")" ] || fail "D9-7: an unnamed target with a cache hit was built"
grep -q "plan: host - cache hit (not named by the plan)" "$W/out.scratch2.txt" || fail "D9-7: the hit of an unnamed host is not marked"
echo "// d9-7 host change" >> "$R/host/overlay.v"; commit "d9-7 host change"
planfile no; stage scratch2 || fail "D9-7: plan naming nothing, cache miss"
[ "$(hostbuilds)" = 1 ] || fail "D9-7: the unnamed host with a cache miss was not built"
grep -q "plan: host - cache miss of an unnamed target: building" "$W/out.scratch2.txt" || fail "D9-7: the cache miss is not marked"
echo "// d9-7 host change 2" >> "$R/host/overlay.v"; commit "d9-7 host change 2"
planfile yes; stage scratch2 || fail "D9-7 control: named miss"
grep -q "plan: host - building (named)" "$W/out.scratch2.txt" || fail "D9-7 control: the named build is not marked"
if grep -q "unnamed target" "$W/out.scratch2.txt"; then fail "D9-7 control: a named target was marked as unnamed"; fi

# 7. collect reads only: a host that is not in the cache is red and nothing is built
echo "// collect change" >> "$R/host/overlay.v"; commit "collect change"
rm -rf "$W/handoff.red"
if CI_COLLECT_ONLY=1 stage scratch2; then fail "collect: a missing host entry passed"; fi
[ -z "$(cat "$FAKE_LOG")" ] || fail "collect built something: $(cat "$FAKE_LOG")"
grep -q "NOT built (collect only reads" "$W/out.scratch2.txt" && [ -f "$W/handoff.red/bit-c64u.host" ] || fail "collect: the missing host entry is not red"
rm -rf "$W/handoff.red"

# 8. T100 D10: the host lane (ci/bitstream.sh c64u --lane host): its own stage dir, the host and the aux designs; an idle lane hands over from the cache
lane() { stage scratch2 --lane "$@"; }
rm -f "$W/handoff/plan.json"
lane host || fail "D10: host lane"
HL="$W/handoff/bit-host"
[ -f "$HL/DONE" ] && [ -s "$HL/c64_basic.bit" ] && [ -s "$HL/ddr2_test.bit" ] && [ -s "$HL/layers.json" ] || fail "D10: the host lane's stage dir lacks the host / aux files"
[ "$(hostbuilds)" = 1 ] || fail "D10: the host lane must build the host: $(cat "$FAKE_LOG")"
planfile no; lane host || fail "D10: idle host lane"
[ -z "$(cat "$FAKE_LOG")" ] && grep -q "lane host: not in the plan" "$W/out.scratch2.txt" && [ -s "$HL/c64_basic.bit" ] || fail "D10: an idle host lane built something or did not hand over"
planfile yes; lane host || fail "D10 control"
grep -q "lane host: in the plan" "$W/out.scratch2.txt" && ! grep -q "not in the plan" "$W/out.scratch2.txt" || fail "D10 control: a triggered lane is reported idle"
# the package merges the lane directories (ci/package.sh merge_lanes)
eval "$(sed -n '/^merge_lanes() {/,/^}/p' "$R/ci/package.sh")"; source "$R/ci/lib.sh"
M="$W/merged"; rm -rf "$M"; merge_lanes "$M" "$HL"
[ -f "$M/DONE" ] && [ -s "$M/c64_basic.bit" ] && [ "$(cat "$M/key")" = "$(cat "$HL/key")" ] || fail "D10 merge: files or key"
python3 -c 'import json; d=json.load(open("'"$M"'/layers.json")); assert d["host"]["host_id"], d' || fail "D10 merge: layers.json"
# 9. T53 D6: the host for the XC7A100T (ci/bitstream.sh ue2, the lane host_100t): its own part, build directory, stage and entry; the 50T entry stays; one that does not end below the
# recovery program (0x380000) is red and cached nowhere
big() { : > "$FAKE_LOG"; GITHUB_REF_NAME=scratch2 "$R/ci/bitstream.sh" ue2 > "$W/out.scratch2.txt" 2>&1; }
rm -f "$W/handoff/plan.json"; h50="$(ls -d "$CI_BIT_CACHE"/host-* | sort)"
big || fail "100T: the host build"
B1="$W/handoff/bit-host_100t"; E1="$(ls -d "$CI_BIT_CACHE"/mono-host_100t-*)"
[ "$(hostbuilds)" = 1 ] && grep -q "build_host_100t" "$FAKE_LOG" && grep -q "xc7a100tfgg484-1" "$FAKE_LOG" || fail "100T: not one host run for that part in its own directory: $(cat "$FAKE_LOG")"
[ -s "$B1/c64_basic_100t.bit" ] && [ -s "$B1/host_100t.timing.rpt" ] && [ -f "$B1/DONE" ] && [ ! -e "$B1/c64_basic.bit" ] && [ ! -e "$B1/ddr2_test.bit" ] || fail "100T: the stage's files"
grep -q "^c64_basic_100t " "$B1/wns.txt" && grep -q '"part": "xc7a100tfgg484-1"' "$E1/manifest.json" || fail "100T: wns.txt or the manifest's part"
[ "$h50" = "$(ls -d "$CI_BIT_CACHE"/host-* | sort)" ] || fail "100T: a 50T entry changed"
python3 -c 'import json,sys; d=json.load(open(sys.argv[1])); m=json.load(open(sys.argv[2])); h=d["host100"]; assert h["host_key"]==m["host_key"] and h["host_sha"]==m["host_sha"] and "host" not in d, d' "$B1/layers.json" "$E1/manifest.json" || fail "100T: layers.json does not carry the host key of the XC7A100T"
big || fail "100T: warm"; [ -z "$(cat "$FAKE_LOG")" ] && grep -q "host_100t cache hit" "$W/out.scratch2.txt" || fail "100T: a second run built again"
rm -rf "$E1"
if FAKE_BIT_BYTES=3670016 big; then fail "100T: a bitstream that reaches the recovery program passed"; fi
grep -q "the 100T slot below the recovery program ends at 3670016" "$W/out.scratch2.txt" && ! ls -d "$CI_BIT_CACHE"/mono-host_100t-* >/dev/null 2>&1 || fail "100T: the size check"
rm -rf "$W/handoff.red"
if CI_COLLECT_ONLY=1 big; then fail "100T collect: a missing entry passed"; fi
[ -z "$(cat "$FAKE_LOG")" ] && [ -f "$W/handoff.red/bit-host_100t.host_100t" ] || fail "100T collect: built, or no red target"
rm -rf "$W/handoff.red"
# lanes that no longer exist are refused
for l in core:x bogus; do if lane "$l"; then fail "D10: the lane $l was accepted"; fi; done
echo "host flow ok (cold / warm / branch / host change / version / large core / timing / no bitstream / timeout / plan marks / collect / lanes / XC7A100T)"
bash "$SRC/ci/test_heavy_slots.sh"
echo "host flow test ok"
