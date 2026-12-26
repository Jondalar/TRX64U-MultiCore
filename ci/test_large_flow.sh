#!/usr/bin/env bash
# T100 D9 on ci/bitstream_mono.sh (stage large) with a FAKE vivado, in a scratch clone with a scratch cache: a named large core is built,
# an unnamed one comes from the cache (the older entry when the core's own sources moved the key; a host change moves no large key, T164 3a Q1), an unnamed
# one without any entry is built and marked, a flat build that does not finish is red and the stage goes on (D9-8, D9.6).
set -euo pipefail
# T215: this test moves keys by appending a comment line to a source; it tests the plumbing (stage flow, plan, layer keys), not the normaliser, so keys are
# the raw content hash here (the normaliser has its own test: ci/test_code_hash.py).
export CODE_HASH=raw
cd "$(dirname "${BASH_SOURCE[0]}")/.."
SRC="$PWD"
W="$(mktemp -d)"; trap 'rm -rf "${W:?}"' EXIT
git clone -q "$SRC" "$W/repo" 2>/dev/null
git -C "$SRC" ls-files -z -m -o --exclude-standard -- ci host cores vendor tools | while IFS= read -r -d '' f; do
  [ -f "$f" ] && { mkdir -p "$W/repo/$(dirname "$f")"; cp "$f" "$W/repo/$f"; }
done
R="$W/repo"
G() { git -C "$R" -c user.name=t -c user.email=t@t "$@"; }
G add -A; G commit -q --allow-empty -m scratch; G checkout -q -b scratch1
mkdir -p "$W/bin"
cat > "$W/bin/vivado" <<'EOF2'
#!/usr/bin/env bash
[ "${1:-}" = -version ] && { echo "vivado v2024.1 (fake)"; exit 0; }
while [ $# -gt 0 ]; do case "$1" in -log) log="$2"; shift ;; -source) tcl="$2"; shift ;; esac; shift; done
echo "$tcl build=${TRX_BUILD:-}" >> "$FAKE_LOG"
[ -z "${FAKE_HANG:-}" ] || exec sleep 120
b="${TRX_BUILD:?}"; mkdir -p "$b"
# a build script for the 100T (ci/bitstream_mono.sh --lane <id>_100t: tools/mono_part.py's copy) writes the bitstream under the 100T name
if grep -q '^set part xc7a100tfgg484-1$' "$tcl" && grep -q '^set fpga_type 3$' "$tcl"; then head -c 64 /dev/urandom > "$b/diag_mono_100t.bit"; else head -c 64 /dev/urandom > "$b/diag_mono.bit"; fi
printf 'WNS(ns)  TNS(ns)\n-------  -------\n  %s   0.000\n' "${FAKE_WNS:-0.5}" > "$b/timing.rpt"
echo "| Slice LUTs | 1 |" > "$b/utilization.rpt"; echo done > "$log"
EOF2
chmod +x "$W/bin/vivado"
export PATH="$W/bin:$PATH" FAKE_LOG="$W/vivado.calls" CI_BIT_CACHE="$W/cache/bit" TRX_CACHE="$W/cache" CI_HANDOFF="$W/handoff"
# the heavy lock of this test is its own: the shared /cache/heavy.lock exists only on the builder, and a test must not take a real Vivado slot
export CI_HEAVY_LOCK="$W/heavy.lock" CI_HEAVY_SLOT_DIR="$W/slots"
export GITHUB_REF_NAME=scratch1 GITHUB_RUN_ID=1 CI_GC_BRANCHES="$W/branches"
printf 'main\nscratch1\n' > "$W/branches"
stage() { : > "$FAKE_LOG"; "$R/ci/bitstream_mono.sh" diag > "$W/out.txt" 2>&1; }
calls() { grep -c "build_mono" "$FAKE_LOG" || true; }
fail() { echo "FAIL: $*"; tail -25 "$W/out.txt" 2>/dev/null; exit 1; }
planfile() { # planfile <named large cores>
  python3 - "$W/handoff/plan.json" "$1" <<'PYP'
import json, sys
json.dump({"version": 1, "host": False, "aux": False, "large": sys.argv[2].split(), "apps": {}, "limits": {"host": 150, "large": 120}}, open(sys.argv[1], "w"))
PYP
}
mkdir -p "$W/handoff"

# cold cache, unnamed: no entry at all -> built and marked
planfile ""
stage || fail "cold, unnamed"
[ "$(calls)" = 1 ] && grep -q "cache miss of an unnamed target: building" "$W/out.txt" || fail "an unnamed core without any entry was not built and marked"
[ -s "$W/handoff/bit-mono/diag_mono.bit" ] || fail "no bitstream handed over"
# warm: a hit, nothing built
stage || fail "warm"
[ "$(calls)" = 0 ] && grep -q "plan: large:diag - cache hit (not named by the plan)" "$W/out.txt" || fail "warm unnamed run built or did not say hit"
# T164 3a Q1 ("Copies instead."): a HOST file is no input of a large core any more - its key stays, the entry of that key is a hit, nothing is built
echo "// host change" >> "$R/host/ddr2_lean.v"; G commit -q -am "host change"
stage || fail "host change, unnamed"
[ "$(calls)" = 0 ] || fail "D9-1: a host change built a large core"
grep -q "plan: large:diag - cache hit (not named by the plan)" "$W/out.txt" && ! grep -q "older key" "$W/out.txt" || fail "D9-1: a host change moved a large core's key (the older entry was used instead of the entry of the key)"
# control for that check: the same file in the core's OWN COPY moves the key; the plan does not name the core -> the older entry is used, nothing is built
echo "// change in the core's copy" >> "$R/cores/diag/mono/host/ddr2_lean.v"; G commit -q -am "copy change"
stage || fail "copy change, unnamed"
[ "$(calls)" = 0 ] || fail "D9-1: a change in the core's copy built an unnamed large core"
grep -q "using the newest one" "$W/out.txt" && grep -q "older key" "$W/out.txt" || fail "D9-1: the change in the core's copy did not move its key (the older entry is not announced)"
[ -s "$W/handoff/bit-mono/diag_mono.bit" ] || fail "D9-1: the large core's bitstream is missing from the hand-over"
# control: the same change with the core NAMED builds it (a stage that never builds would pass the check above)
planfile "diag"
stage || fail "named"
[ "$(calls)" = 1 ] && grep -q "plan: large:diag - building (named)" "$W/out.txt" || fail "control: a named core with a key miss was not built"
# D9-8: a flat build that does not finish is stopped and red; the stage is red at once (T174 D4)
echo "// core change" >> "$R/cores/diag/rtl/diag_regs.v"; G commit -q -am "core change"
rm -rf "$W/handoff.red"
t0=$SECONDS
if CI_LIMIT_SECONDS=3 FAKE_HANG=1 stage; then fail "D9-8: the stage passed with a stopped flat build"; fi
[ $((SECONDS - t0)) -lt 60 ] || fail "D9-8: the hanging flat build was not stopped"
[ -f "$W/handoff.red/bit-mono.diag" ] && grep -q timeout "$W/handoff.red/bit-mono.diag" || fail "D9-8: no red marker for the timeout"
# D9.6: timing failure is red, experimental or not (diag is experimental = true), and fails the stage when run alone
rm -rf "$W/handoff.red"
if FAKE_WNS=-0.3 stage; then fail "D9.6: an experimental large core at WNS -0.3 did not fail the stage"; fi
grep -q "RED target diag" "$W/out.txt" || fail "D9.6: not reported red"
# ---- T100 D10: the large lane (ci/bitstream_mono.sh --lane <core>): its own stage dir large-<core>, reds filed under it ----------------
rm -rf "$W/handoff.red" "$W/handoff/bit-mono"
lanerun() { : > "$FAKE_LOG"; "$R/ci/bitstream_mono.sh" --lane diag > "$W/out.txt" 2>&1; }
lplan() { # lplan <triggered large lanes>: plan.json with only those lanes fired (nothing named as a target)
  python3 - "$W/handoff/plan.json" "$1" <<'PYP'
import json, sys
json.dump({"version": 1, "host": False, "aux": False, "large": [], "apps": {}, "limits": {"host": 150, "large": 120},
           "lanes": {"host": False, "large": sys.argv[2].split()}}, open(sys.argv[1], "w"))
PYP
}
echo "// lane core change" >> "$R/cores/diag/rtl/diag_regs.v"; G commit -q -am "lane core change"
lplan "diag"
lanerun || fail "D10: large lane, fired"
[ "$(calls)" = 1 ] && grep -q "lane diag: in the plan" "$W/out.txt" && [ -s "$W/handoff/large-diag/diag_mono.bit" ] && [ -f "$W/handoff/large-diag/DONE" ] || fail "D10: a fired large lane did not build into large-diag"
[ ! -e "$W/handoff/bit-mono" ] || fail "D10: the lane wrote the whole-stage directory"
# idle lane (nothing fired): hands over from the cache, builds nothing
echo "// host change for the idle lane" >> "$R/host/ddr2_lean.v"; G commit -q -am "host change 2"
lplan ""
lanerun || fail "D10: large lane, idle"
[ "$(calls)" = 0 ] && grep -q "not in the plan" "$W/out.txt" && [ -s "$W/handoff/large-diag/diag_mono.bit" ] || fail "D10: an idle large lane built or handed nothing over"
# a red flat build is filed under the lane's stage name, and the lane is red
echo "// lane core change 2" >> "$R/cores/diag/rtl/diag_regs.v"; G commit -q -am "lane core change 2"
lplan "diag"
if FAKE_WNS=-0.3 lanerun; then fail "D10: a red large lane passed"; fi
[ -f "$W/handoff.red/large-diag.diag" ] || fail "D10: the red large core is not filed under large-diag: $(ls "$W/handoff.red")"
# ---- T53 D6: --lane <core>_100t: the XC7A100T build of one core, its own stage dir, entry and file names; the 50T entries and files are untouched ----------------
t100run() { : > "$FAKE_LOG"; "$R/ci/bitstream_mono.sh" --lane diag_100t > "$W/out.txt" 2>&1; }
k50="$(ls -d "$W"/cache/bit/mono-diag-* | wc -l | tr -d ' ')"
if "$R/ci/bitstream_mono.sh" --lane ddt_mandel_100t > "$W/out.txt" 2>&1; then fail "100t: a core whose descriptor does not name t100 was built"; fi
grep -q "ddt_mandel: its descriptor does not name t100" "$W/out.txt" || fail "100t: no refusal of a core without t100"
t100run || fail "100t: the 100T build"
[ "$(calls)" = 1 ] && grep -q "build_mono_diag_100t/build_mono_100t.tcl build=build_mono_diag_100t" "$FAKE_LOG" || fail "100t: not built from the 100T copy in its own directory: $(cat "$FAKE_LOG")"
[ -s "$W/handoff/large-diag_100t/diag_mono_100t.bit" ] && [ ! -e "$W/handoff/large-diag_100t/diag_mono.bit" ] && [ -f "$W/handoff/large-diag_100t/DONE" ] || fail "100t: files of the 100T stage"
grep -q "^diag_mono_100t " "$W/handoff/large-diag_100t/wns.txt" || fail "100t: wns.txt"
ls -d "$W"/cache/bit/mono-diag_100t-* >/dev/null 2>&1 && [ "$(ls -d "$W"/cache/bit/mono-diag-* | wc -l | tr -d ' ')" = "$k50" ] || fail "100t: cache entry (own, the 50T ones as before)"
grep -q '"part": "xc7a100tfgg484-1"' "$W"/cache/bit/mono-diag_100t-*/manifest.json || fail "100t: manifest part"
t100run || fail "100t: warm"
[ "$(calls)" = 0 ] && grep -q "mono cache hit diag" "$W/out.txt" || fail "100t: a second run built again"
# a change of the core moves the 100T key; the 50T entry of an older key is never taken in its place
echo "// 100t core change" >> "$R/cores/diag/rtl/diag_regs.v"; G commit -q -am "100t core change"
t100run || fail "100t: after a core change"
[ "$(calls)" = 1 ] || fail "100t: a moved key did not build"
# a script that cannot be made for the 100T (no `set fpga_type 2` line) stops the run before Vivado
sed -i.bak '/^set fpga_type 2$/d' "$R/cores/diag/mono/build_mono.tcl"; G commit -q -am "no type line"
if t100run; then fail "100t: a script without the type line was built"; fi
[ "$(calls)" = 0 ] && grep -q "set fpga_type 2" "$W/out.txt" || fail "100t: no refusal naming the missing line"
echo "large lane test ok (fired lane builds into large-<core>, idle lane hands over from the cache, red filed under the lane)"
echo "large flow test ok (named build, unnamed miss built+marked, warm hit, host change keeps the key, copy change moves it, timeout red, timing red)"
