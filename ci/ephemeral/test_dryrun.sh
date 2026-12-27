#!/usr/bin/env bash
# SPDX-License-Identifier: GPL-3.0-or-later
# PROVENANCE: TRX64-Ultimate ci/ephemeral/test_dryrun.sh (its spec U27; Alex Damhuis' code in both repositories), T278 D12. Changed: the path of the job hz_start, MultiCore's lanes
# and names; without the experiments' path and the negative controls (T174 D5.4: controls for flash and persistence only).
# T278 S2, S3, S11-S13 without a request that leaves the machine: the path of the job hz_start with --dry-run and fake tokens (the snapshot, the registration token, the user data,
# the server), and ci/ephemeral/vivado_server.py against its --fake world with a simulated Hetzner project, GitHub repository and clock: the minute-55 arithmetic, taking a server
# again, the keeper, the hand-over, the sweep; the label rule and the job-started hook; the live Vivado log; the parity verdict; no token in any log.
# The shell part needs jq, openssl and curl; where one is missing (the lint image) it is left out, and the script says so.
#   ci/ephemeral/test_dryrun.sh          exit 0 when every check passed
set -euo pipefail
E="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
WFD="$(cd "$E/../../.github/workflows" && pwd)"
W=$(mktemp -d "${TMPDIR:-/tmp}/eph-test.XXXXXX")
trap 'rm -rf "$W"' EXIT
export HCLOUD_TOKEN=fake-hcloud-token-0123456789 RUNNER_ADMIN_TOKEN=ghs_fake_app_installation_0123456789 GH_READ_TOKEN=ghs_fake_read_0123456789
unset GITHUB_ACTIONS GITHUB_OUTPUT GITHUB_STEP_SUMMARY EPH_APP_ID EPH_APP_KEY
APPID=$(sed -n 's/^EPH_APP_ID=//p' "$E/../pkg.env")
ROOTPW=FAKE-ROOT-PASSWORD-dry-run
LOG=$W/all.log
OUT=$W/outputs
: > "$OUT"   # a failed first step must not end the test: every check reports
: > "$LOG"
fails=0
SHELL_PART=1
for x in jq openssl curl; do command -v "$x" > /dev/null || { echo "skip the shell part: no $x here"; SHELL_PART=""; }; done

result() { if [ "$1" = 0 ]; then echo "ok   $2"; else echo "FAIL $2"; fails=$((fails + 1)); fi; }
check() { local name=$1 rc=0; shift; "$@" || rc=$?; result "$rc" "$name"; }
# a step of the path: its output into the log (and into its own file), its exit code a check
step() {
  local name=$1 rc=0; shift
  "$@" > "$W/step.log" 2>&1 || rc=$?
  cat "$W/step.log" >> "$LOG"
  result "$rc" "step: $name"
}
out_is() { [ "$(awk -F= -v k="$1" '$1 == k { v = substr($0, length(k) + 2) } END { print v }' "$OUT")" = "$2" ]; }
not_in() { ! grep -F -q -- "$1" "$2"; }
only_masked() { awk -v s="$1" 'index($0, s) && index($0, "::add-mask::") != 1 { bad = 1 } END { exit bad }' "$2"; }
has() { grep -F -q -- "$1" "$2"; }

# ---- the path of the job hz_start (a new server)
if [ -n "$SHELL_PART" ]; then
  step "image: the Vivado snapshot" "$E/hcloud.sh" --dry-run image --selector purpose=gh-ephemeral,role=vivado --outputs "$OUT"
  check "image: the newest one" bash -c "$(declare -f out_is); OUT='$OUT'; out_is image_id 300002"
  step "registration token" "$E/ghrunner.sh" --dry-run reg-token --repo Example/repo --out "$W/reg"
  step "user data" "$E/ghrunner.sh" runner-data --reg-file "$W/reg" --repo Example/repo --name gh-vr-1-1 --label viv-abc --cap-minutes 360 --out "$W/user-data"
  step "create" "$E/hcloud.sh" --dry-run create --name gh-vr-1-1 --label purpose=gh-ephemeral --label role=vivado-runner --label repo=Example.repo --label lease=1-1 \
    --label rname=gh-vr-1-1 --label rlabel=viv-abc --user-data "$W/user-data" --types "ccx33 cpx02" --locations "nbg1 fsn1" --image 300002 --outputs "$OUT"
  step "wait" "$E/hcloud.sh" --dry-run wait --id "$(awk -F= '$1 == "server_id" { print $2 }' "$OUT")"
  step "delete (the job failed)" "$E/hcloud.sh" --dry-run delete --id "$(awk -F= '$1 == "server_id" { print $2 }' "$OUT")"
  step "delete the registration" "$E/ghrunner.sh" --dry-run delete --repo Example/repo --name gh-vr-1-1
  check "create refuses a server without purpose=gh-ephemeral" bash -c "! '$E/hcloud.sh' --dry-run create --name a --label run=1 --user-data '$W/user-data' > '$W/r1' 2>&1"
fi

# ---- U27: the repository's Vivado server (vivado_server.py --fake: a simulated Hetzner project, GitHub repository and clock)
U=$W/u27
mkdir -p "$U"
# the worlds: one JSON file per scenario, the clock at NOW, server 11 made C seconds before (age 20 min unless the scenario says otherwise)
cat > "$U/mkworld.py" <<'PY'
import json, sys
NOW = 1800000000
REPO = "Example.repo"


def srv(sid=11, age=20, lease="200-1", leased_ago=None, state=None, status="running", rid=7, name="gh-vr-100-1", label="viv-aaa"):
    c = NOW - age * 60
    lab = {"purpose": "gh-ephemeral", "role": "vivado-runner", "repo": REPO, "lease": lease, "leased": str(c if leased_ago is None else NOW - leased_ago * 60),
           "rname": name, "rlabel": label, "rid": str(rid)}
    if state:
        lab["state"] = state
    return {"id": sid, "name": name, "status": status, "created": c, "labels": lab, "location": {"name": "nbg1"},
            "server_type": {"name": "ccx33", "prices": [{"location": "nbg1", "price_hourly": {"net": "0.2219"}}]},
            "public_net": {"ipv4": {"id": 900 + sid}, "ipv6": None}}


def runner(rid=7, name="gh-vr-100-1", status="online", busy=False, labels=("viv-aaa",)):
    return {"id": rid, "name": name, "status": status, "busy": busy, "labels": list(labels)}


def run(rid, status="in_progress", event="push", branch="x", jobs=()):
    return {"id": rid, "status": status, "event": event, "head_branch": branch, "head_repository": {"full_name": "Example/repo"}, "jobs": list(jobs)}


START = {"name": "matrix / Vivado on Hetzner: server (reuse or start)", "status": "completed", "conclusion": "success", "labels": ["ubuntu-latest"]}
RESULT_DONE = {"name": "matrix / Result (the matrix)", "status": "completed", "conclusion": "success", "labels": ["ubuntu-latest"]}
RESULT_LIVE = {"name": "matrix / Result (the matrix)", "status": "queued", "labels": ["ubuntu-latest"]}
C = NOW - 20 * 60


def KEEPER(left):
    return {"name": "matrix / Vivado server (Hetzner): kept to minute 55 of its paid hour, then deleted", "status": "completed", "conclusion": "success", "labels": ["ubuntu-latest"],
            "steps": [{"name": "Keep, then delete", "conclusion": "success"}, {"name": "A server is left", "conclusion": "success" if left else "skipped"}]}


own = run(200, jobs=[START, RESULT_DONE])
W = {
    "reuse": {"servers": [srv(lease="100-1")], "runners": [runner()], "runs": [run(100, "completed")]},
    "age53": {"servers": [srv(age=53, lease="100-1")], "runners": [runner()], "runs": [run(100, "completed")]},
    "age56": {"servers": [srv(age=56, lease="100-1")], "runners": [runner()], "runs": [run(100, "completed")]},
    "age58": {"servers": [srv(age=58, lease="100-1")], "runners": [runner()], "runs": [run(100, "completed")]},
    "closing": {"servers": [srv(lease="100-1", state="closing")], "runners": [runner()], "runs": [run(100, "completed")]},
    "offline": {"servers": [srv(lease="100-1")], "runners": [runner(status="offline")], "runs": [run(100, "completed")]},
    "keep55": {"servers": [srv()], "runners": [runner()], "runs": [own]},
    "keep115": {"servers": [srv()], "runners": [runner(busy=True)], "runs": [own], "events": [{"at": C + 70 * 60, "runner": {"id": 7, "busy": False}}]},
    "newerlease": {"servers": [srv()], "runners": [runner()],
                   "runs": [own, run(300, branch="y", jobs=[{"name": "matrix / Vivado on Hetzner: build (one lane after another)", "status": "queued", "labels": ["viv-aaa"]}])],
                   "events": [{"at": C + 30 * 60, "server_labels": {"id": 11, "set": {"lease": "300-1", "leased": str(C + 30 * 60)}}},
                              {"at": C + 50 * 60, "job": {"run": 300, "name": "matrix / Vivado on Hetzner: build (one lane after another)", "status": "completed"}}]},
    "handover": {"servers": [srv()], "runners": [runner()], "runs": [own, run(201, "pending")]},
    "nohandover": {"servers": [srv()], "runners": [runner()], "runs": [run(200, jobs=[START, RESULT_LIVE]), run(201, "pending")]},
    "adopt": {"servers": [srv(lease="100-1")], "runners": [runner()], "runs": [run(100, "completed"), own]},
    "race": {"servers": [srv()], "runners": [runner()], "runs": [own, run(300, branch="y")],
             "events": [{"at": C + 55 * 60 + 3, "server_labels": {"id": 11, "drop": ["state"], "set": {"lease": "300-1", "leased": str(C + 55 * 60 + 3)}}}]},
    "sweep": {"servers": [srv(lease="100-1"), srv(sid=12, lease="300-1", rid=8, name="gh-vr-300-1", label="viv-bbb")],
              "runners": [runner(), runner(8, "gh-vr-300-1", labels=("viv-bbb",)), runner(9, "gh-vr-old-1", status="offline", labels=("viv-ccc",))],
              "runs": [run(100, "completed"), run(300, branch="y")]},
    # the keeper's time is up before the mark: the idle one goes, the busy one stays
    "timeup": {"servers": [srv()], "runners": [runner()], "runs": [own]},
    "timeupbusy": {"servers": [srv()], "runners": [runner(busy=True)], "runs": [own]},
    "prwaits": {"servers": [srv()], "runners": [runner()], "runs": [own, run(201, "pending", event="pull_request")]},
    # the run before (100) left a server or not; 150 was cancelled in the queue
    "left": {"runs": [run(100, "completed", jobs=[KEEPER(True)]), run(150, "completed"), run(200)]},
    "leftnot": {"runs": [run(90, "completed", jobs=[KEEPER(True)]), run(100, "completed", jobs=[KEEPER(False)]), run(200)]},
    "leftdied": {"runs": [run(100, "completed", jobs=[dict(KEEPER(False), conclusion="cancelled")]), run(200)]},
    "leftnone": {"runs": [run(100, "completed", jobs=[dict(KEEPER(False), conclusion="skipped", steps=[])]), run(200)]},
    # a second attempt: its keeper runs, starts late, is the first attempt's, is not there
    "guardruns": {"runs": [run(200, jobs=[dict(KEEPER(False), status="in_progress", conclusion=None)])]},
    "guardlate": {"runs": [run(200, jobs=[dict(KEEPER(False), status="queued", conclusion=None)])], "events": [{"at": NOW + 60, "job": {"run": 200, "name": KEEPER(False)["name"], "status": "in_progress"}}]},
    "guardold": {"runs": [run(200, jobs=[KEEPER(False)])]},
    "guardnone": {"runs": [run(200, jobs=[START])]},
    "attachbad": {"servers": [srv()], "runners": [runner(labels=("viv-aaa", "self-hosted"))], "runs": [own]},
}
w = dict(W[sys.argv[1]])
w["now"] = NOW
json.dump(w, open(sys.argv[2], "w"), indent=1)
PY
# q WORLD EXPR: the Python expression over the world file (w; C = server 11's creation for the default age) is true
cat > "$U/q.py" <<'PY'
import json, sys
w = json.load(open(sys.argv[1]))
C = 1800000000 - 20 * 60
srv = {s["id"]: s for s in w["servers"]}
gone = {d["id"]: d for d in w.get("deleted", [])}
sys.exit(0 if eval(sys.argv[2]) else 1)
PY
q() { python3 -I "$U/q.py" "$@"; }
# vs D SCENARIO CMD...: run D/vivado_server.py on a fresh world of SCENARIO; the world stays in $U/SCENARIO.json, the output in $U/SCENARIO.log
vs() {
  local d=$1 sc=$2 rc=0
  shift 2
  python3 -I "$U/mkworld.py" "$sc" "$U/$sc.json"
  GITHUB_STEP_SUMMARY="$U/$sc.summary" python3 -I "$d/vivado_server.py" --fake "$U/$sc.json" "$@" > "$U/$sc.log" 2>&1 || rc=$?
  cat "$U/$sc.log" >> "$LOG"
  return "$rc"
}
KEEP=(keep --repo Example/repo --run 200 --attempt 1 --ref x --host hetzner --event push --max-minutes 200 --final-job "matrix / Result (the matrix)")
lease_out() { awk -F= -v k="$1" '$1 == k { print substr($0, length(k) + 2) }' "$U/$2.log"; }

t_deadline() {
  local age want got
  for age_want in 600:55 3300:55 3360:115 6840:115 6960:175 10800:235; do
    age=${age_want%%:*}; want=${age_want##*:}
    got=$(HCLOUD_TOKEN=x python3 -I "$1/vivado_server.py" deadline --created 0 --now "$age" | awk -F= '$1 == "next_mark_minute" { print $2 }')
    [ "$got" = "$want" ] || return 1
  done
}
t_reuse() { vs "$1" reuse lease --repo Example/repo --run 200-1 && [ "$(lease_out reused reuse)" = true ] && [ "$(lease_out server_id reuse)" = 11 ] &&
  q "$U/reuse.json" 'srv[11]["labels"]["lease"] == "200-1" and srv[11]["labels"]["leased"] == "1800000000"'; }
t_guard_before() { vs "$1" age53 lease --repo Example/repo --run 200-1 && [ "$(lease_out reused age53)" = false ] &&
  grep -F -q "before its minute 55" "$U/age53.log" && q "$U/age53.json" 'srv[11]["labels"]["lease"] == "100-1"'; }
t_guard_after() { vs "$1" age56 lease --repo Example/repo --run 200-1 && [ "$(lease_out reused age56)" = false ] &&
  grep -F -q "after its minute 55" "$U/age56.log" && vs "$1" age58 lease --repo Example/repo --run 200-1 && [ "$(lease_out reused age58)" = true ]; }
t_not_closing() { vs "$1" closing lease --repo Example/repo --run 200-1 && [ "$(lease_out reused closing)" = false ] &&
  vs "$1" offline lease --repo Example/repo --run 200-1 && [ "$(lease_out reused offline)" = false ] && grep -F -q "is offline" "$U/offline.log"; }
t_keep55() { vs "$1" keep55 "${KEEP[@]}" && q "$U/keep55.json" 'not w["servers"] and 3300 <= gone[11]["at"] - C < 3360 and not w["runners"]' &&
  grep -F -q "No server of Example/repo is left" "$U/keep55.summary" && grep -F -q "1 started hour(s) at EUR 0.2219" "$U/keep55.summary"; }
t_keep115() { vs "$1" keep115 "${KEEP[@]}" && q "$U/keep115.json" 'not w["servers"] and 6900 <= gone[11]["at"] - C < 6960' &&
  grep -F -q "busy at its minute 55" "$U/keep115.log"; }
t_newer_lease() { vs "$1" newerlease "${KEEP[@]}" && q "$U/newerlease.json" '11 in srv and srv[11]["labels"]["lease"] == "300-1"' &&
  grep -F -q "held by the live run 300-1" "$U/newerlease.log"; }
t_handover() { vs "$1" handover "${KEEP[@]}" && q "$U/handover.json" '11 in srv and w["now"] - 1800000000 < 60' && grep -F -q "handed over" "$U/handover.log" &&
  vs "$1" nohandover "${KEEP[@]}" && q "$U/nohandover.json" 'not w["servers"]'; }
t_adopt() { vs "$1" adopt keep --repo Example/repo --run 200 --attempt 1 --ref x --host builder --event push --max-minutes 200 &&
  grep -F -q "adopted server 11" "$U/adopt.log" && q "$U/adopt.json" 'not w["servers"] and 3300 <= gone[11]["at"] - C < 3360'; }
t_race() { vs "$1" race "${KEEP[@]}" && q "$U/race.json" '11 in srv and srv[11]["labels"]["lease"] == "300-1" and "state" not in srv[11]["labels"]' &&
  grep -F -q "taken meanwhile" "$U/race.log"; }
t_sweep() { vs "$1" sweep sweep --repo Example/repo && q "$U/sweep.json" 'list(srv) == [12] and 11 in gone and sorted(r["id"] for r in w["runners"]) == [8]'; }
t_timeup() { vs "$1" timeup "${KEEP[@]}" --max-minutes 10 && q "$U/timeup.json" 'not w["servers"] and gone[11]["at"] - 1800000000 < 700' && [ "$(lease_out left timeup)" = false ] &&
  vs "$1" timeupbusy "${KEEP[@]}" --max-minutes 10 && q "$U/timeupbusy.json" '11 in srv and "state" not in srv[11]["labels"]' && [ "$(lease_out left timeupbusy)" = true ]; }
t_heir() { vs "$1" handover "${KEEP[@]}" && [ "$(lease_out left handover)" = true ] && vs "$1" keep55 "${KEEP[@]}" && [ "$(lease_out left keep55)" = false ] &&
  vs "$1" prwaits "${KEEP[@]}" && q "$U/prwaits.json" 'not w["servers"]'; }
t_left() {
  local c
  for c in left:true leftnot:false leftdied:true leftnone:false; do
    vs "$1" "${c%%:*}" left --repo Example/repo --run 200 --ref x && [ "$(lease_out left "${c%%:*}")" = "${c##*:}" ] || return 1
  done
}
t_guard() {
  local c
  vs "$1" guardruns guard --repo Example/repo --run 200 --attempt 2 && vs "$1" guardlate guard --repo Example/repo --run 200 --attempt 2 &&
  vs "$1" guardnone guard --repo Example/repo --run 200 --attempt 1 || return 1
  for c in guardold guardnone; do
    ! vs "$1" "$c" guard --repo Example/repo --run 200 --attempt 2 && grep -F -q "use Re-run all jobs" "$U/$c.log" && grep -F -q "use Re-run all jobs" "$U/$c.summary" || return 1
  done
}
# D14, D15: the jobs as the workflow has them: who names the environment, the keeper beside hz_start and long enough for it, the label of this attempt only
t_jobs() { python3 - "$2" "$1" <<'PY'
import glob, sys, yaml
sys.path.insert(0, sys.argv[2])
import vivado_server as v
m = yaml.safe_load(open(sys.argv[1] + "/matrix.yml"))["jobs"]
k, s, b, p, x = (m[n] for n in ("vivado_server", "hz_start", "hz_vivado", "hz_publish", "stop-hz-vivado"))
have = {(f.rsplit("/", 1)[1], n) for f in glob.glob(sys.argv[1] + "/*.yml") for n, j in yaml.safe_load(open(f))["jobs"].items() if j.get("environment") == "hetzner"}
step = lambda j, name: [i for i, q in enumerate(j["steps"]) if q.get("name", "").startswith(name)]
ok = {
    "environment": have == {("matrix.yml", "hz_start"), ("matrix.yml", "hz_publish"), ("matrix.yml", "vivado_server"), ("vivado-sweep.yml", "sweep"), ("vivado-host.yml", "switch")},
    "keeper beside hz_start": k["needs"] == s["needs"] and "hz_server == 'true'" in k["if"] and "hz_left == 'true'" in k["if"],
    "keeper long enough": s["timeout-minutes"] + b["timeout-minutes"] + 60 <= 340 < k["timeout-minutes"],
    "keeper's names": k["name"] == v.KEEPER_JOB and step(k, v.LEFT_STEP) != [],
    "guard before the first secret": step(s, "This attempt has its keeper")[0] < step(s, "App token")[0],
    "label of this attempt": "needs.hz_start.outputs.attempt == github.run_attempt" in b["if"] and "attempt" in s["outputs"] and "needs.hz_start.outputs.attempt != github.run_attempt" in x["if"],
}
bad = [n for n, good in ok.items() if not good]
print("t_jobs:", bad or "ok")
sys.exit(1 if bad else 0)
PY
}
t_attach() { ! vs "$1" attachbad attach --repo Example/repo --server-id 11 && grep -F -q "not only its own one" "$U/attachbad.log" &&
  q "$U/attachbad.json" 'not w["runners"]'; }
# the label rule (D: the scripts, F: the workflows)
t_label_workflow() { python3 - "$2/matrix.yml" <<'PY'
import sys, yaml
j = yaml.safe_load(open(sys.argv[1]))["jobs"]
sys.exit(0 if j["hz_vivado"]["runs-on"] == ["${{ needs.hz_start.outputs.label }}"]
         and not any("self-hosted" in str(x.get("runs-on", "")) for x in j.values()) else 1)
PY
}
# shellcheck disable=SC2016  # the quoted $RUNNER_LABEL is text of the user data, not shell
t_label_userdata() {
  local l
  l=$(awk '/\.\/config\.sh/ { f = 1 } f { print } f && !/\\$/ { exit }' "$1/user-data-runner.sh" | tr -d '\\\n')
  [[ "$l" == *"--no-default-labels"* ]] && [ "$(grep -o -- '--labels' <<< "$l" | wc -l | tr -d ' ')" = 1 ] && [[ "$l" == *'--labels "$RUNNER_LABEL"'* ]]
}
t_label_refuse() {
  printf 'AFAKEREGTOKENDRYRUNONLY0123456' > "$U/reg"
  ! "$1/ghrunner.sh" runner-data --reg-file "$U/reg" --repo Example/repo --name n1 --label self-hosted --cap-minutes 360 --out "$U/ud1" > /dev/null 2>&1 &&
  ! "$1/ghrunner.sh" runner-data --reg-file "$U/reg" --repo Example/repo --name n1 --label X64 --cap-minutes 360 --out "$U/ud2" > /dev/null 2>&1 &&
  [ ! -e "$U/ud1" ] && [ ! -e "$U/ud2" ]
}
# the job-started hook, cut out of the user data and run with the variables a job gives it
t_hook() {
  local h=$U/hook.sh
  { echo 'want=Example/repo'; awk "/<<'HOOK'/ { f = 1; next } /^HOOK$/ { f = 0 } f" "$1/user-data-runner.sh"; } > "$h"
  hk() { env -i GITHUB_EVENT_NAME="$1" GITHUB_REPOSITORY="$2" GITHUB_WORKFLOW_REF="$3" bash -e "$h" > /dev/null 2>&1; }
  hk push Example/repo "Example/repo/.github/workflows/pipeline.yml@refs/heads/u27" &&
  hk workflow_dispatch Example/repo "Example/repo/.github/workflows/pipeline.yml@refs/heads/main" &&
  hk push Example/repo "Example/repo/.github/workflows/pipeline.yml@refs/tags/v1.0.0" &&
  ! hk pull_request Example/repo "Example/repo/.github/workflows/pipeline.yml@refs/pull/7/merge" &&
  ! hk pull_request_target Example/repo "Example/repo/.github/workflows/pipeline.yml@refs/heads/main" &&
  ! hk push Example/repo "Example/repo/.github/workflows/evil.yml@refs/heads/x" &&
  ! hk push Fork/repo "Fork/repo/.github/workflows/pipeline.yml@refs/heads/main"
}
# the registration token: in its file (mode 600) and, under Actions, in its ::add-mask:: line, nowhere else; the user data carries it
t_regtoken() {
  local reg=AFAKEREGTOKENDRYRUNONLY0123456 o=$U/regtok.log
  rm -f "$U/reg2" "$U/ud3"
  GITHUB_ACTIONS=true "$1/ghrunner.sh" --dry-run reg-token --repo Example/repo --out "$U/reg2" > "$o" 2>&1 &&
  "$1/ghrunner.sh" runner-data --reg-file "$U/reg2" --repo Example/repo --name gh-vr-1-1 --label viv-abc --cap-minutes 360 --out "$U/ud3" >> "$o" 2>&1 &&
  cat "$o" >> "$LOG" && grep -F -q "::add-mask::$reg" "$o" && only_masked "$reg" "$o" && [ "$(cat "$U/reg2")" = "$reg" ] &&
  [ "$(find "$U/reg2" -perm 600 | wc -l | tr -d ' ')" = 1 ] && grep -F -q "REG='$reg'" "$U/ud3" && bash -n "$U/ud3" &&
  awk '/@[A-Z_]+@/ { bad = 1 } END { exit bad }' "$U/ud3" && [ "$(wc -c < "$U/ud3" | tr -d ' ')" -le 32768 ] &&
  grep -F -q 'RUNNER_LABEL=viv-abc' "$U/ud3" && grep -F -q 'CAP_MINUTES=360' "$U/ud3"
}
t_u27_tokens() { ! grep -F -q -e "$HCLOUD_TOKEN" -e "$RUNNER_ADMIN_TOKEN" -e "$GH_READ_TOKEN" "$U"/*.log "$U"/*.summary 2> /dev/null; }

# U27 D7: the App's installation token (apptoken.sh --dry-run), the JWT signed with a key made here and checked against its public half
if [ -n "$SHELL_PART" ]; then
openssl genrsa -out "$U/app.pem" 2048 2> /dev/null
openssl rsa -in "$U/app.pem" -pubout -out "$U/app.pub" 2> /dev/null
fi
cat > "$U/jwt.py" <<'PY'
import base64, json, sys
jwt, sigfile = sys.argv[1], sys.argv[2]
def d(x):
    return base64.urlsafe_b64decode(x + "=" * (-len(x) % 4))
h, p, s = jwt.split(".")
h, p = json.loads(d(h)), json.loads(d(p))
open(sigfile, "wb").write(d(s))
sys.exit(0 if h == {"alg": "RS256", "typ": "JWT"} and p["iss"] == sys.argv[3] and p["exp"] - p["iat"] == 600 else 1)
PY
cat > "$U/mint.py" <<'PY'
import sys, time
sys.path.insert(0, sys.argv[1])
import vivado_server as v
r = v.Real("Example/repo")
a = r.token("RUNNER_ADMIN_TOKEN")
b = r.token("RUNNER_ADMIN_TOKEN")
r.minted["RUNNER_ADMIN_TOKEN"] = (a, time.time() - 46 * 60)
c = r.token("RUNNER_ADMIN_TOKEN")
sys.exit(0 if a == b == c == "ghs_FAKEINSTALLATIONTOKENdryrunonly0123" else 1)
PY
t_apptoken() {
  local o=$U/apptoken.log out=$U/apptoken.out jwt tok=ghs_FAKEINSTALLATIONTOKENdryrunonly0123
  rm -f "$out"
  GITHUB_ACTIONS=true EPH_APP_KEY="$(cat "$U/app.pem")" "$1/apptoken.sh" --dry-run --repo Example/repo \
    --permission administration=write --outputs "$out" > "$o" 2>&1 || return 1
  cat "$o" >> "$LOG"
  jwt=$(awk 'index($0, "::add-mask::") == 1 { print substr($0, 13); exit }' "$o")     # the first mask line: the JWT
  python3 -I "$U/jwt.py" "$jwt" "$U/jwt.sig" "$APPID" &&
  printf '%s' "${jwt%.*}" | openssl dgst -sha256 -verify "$U/app.pub" -signature "$U/jwt.sig" > /dev/null &&
  [ "$(cat "$out")" = "token=$tok" ] && grep -F -q "::add-mask::$tok" "$o" && only_masked "$tok" "$o" && only_masked "$jwt" "$o" &&
  ! grep -F -q "PRIVATE KEY" "$o" && grep -F -q '"administration": "write"' "$o" && grep -F -q '"repo"' "$o"
}
# the token's form: GitHub does not fix it; a longer one with dots and dashes passes, one with a quote, a backslash or a blank is refused
t_tokform() {
  local t ok=0
  for t in 'ghs_Ab0.cD-1eF_2.gH-3iJ_4.kL-5mN_6.oP-7qR_8.sT-9uV' 'ghs_Ab0cD1eF2gH3iJ4"kL5mN6oP7' 'ghs_Ab0cD1eF2gH3iJ4\kL5mN6oP7' 'ghs_Ab0cD1eF2 gH3iJ4kL5mN6oP7'; do
    if EPH_FAKE_APP_TOKEN=$t EPH_APP_KEY="$(cat "$U/app.pem")" "$1/apptoken.sh" --dry-run --repo Example/repo --print \
      > "$U/tokform.out" 2> "$U/tokform.log" && [ "$(cat "$U/tokform.out")" = "$t" ]; then ok=$((ok + 1)); fi
  done
  [ "$ok" = 1 ] && EPH_FAKE_APP_TOKEN='ghs_Ab0.cD-1eF_2.gH-3iJ_4.kL-5mN_6.oP-7qR_8.sT-9uV' EPH_APP_KEY="$(cat "$U/app.pem")" \
    "$1/apptoken.sh" --dry-run --repo Example/repo --print > /dev/null 2>&1
}
# the registration token's form: a longer one with dots and dashes goes into the user data; an apostrophe, a quote, a backslash or a blank is refused
t_regform() {
  local t ok=0 i=0
  for t in 'AB0.cD-1eF_2.gH-3iJ_4.kL-5mN_6.oP-7qR_8.sT-9uV' "AB0cD1eF2gH3iJ4'kL5mN6oP7" 'AB0cD1eF2gH3iJ4"kL5mN6oP7' 'AB0cD1eF2gH3iJ4\kL5mN6oP7' 'AB0cD1eF2 gH3iJ4kL5mN6oP7'; do
    i=$((i + 1)); printf '%s' "$t" > "$U/rf$i"
    if "$1/ghrunner.sh" runner-data --reg-file "$U/rf$i" --repo Example/repo --name gh-vr-1-1 --label viv-0123456789abcdef01234567 \
      --cap-minutes 360 --out "$U/rfud$i" > "$U/rf$i.log" 2>&1 && grep -F -q "REG='$t'" "$U/rfud$i" && bash -n "$U/rfud$i"; then ok=$((ok + 1)); fi
  done
  [ "$ok" = 1 ] && [ -s "$U/rfud1" ]
}
# vivado_server.py mints through apptoken.sh when EPH_APP_KEY is set, keeps the token, mints again when it is TOKEN_AGE_S old; the token only masked
t_mint() {
  local o=$U/mint.log
  GITHUB_ACTIONS=true EPH_DRY_RUN=1 EPH_APP_KEY="$(cat "$U/app.pem")" RUNNER_ADMIN_TOKEN='' \
    python3 -I "$U/mint.py" "$1" > "$o" 2>&1 || return 1
  cat "$o" >> "$LOG"
  [ "$(grep -c "a new installation token" "$o")" = 2 ] && only_masked ghs_FAKEINSTALLATIONTOKENdryrunonly0123 "$o" &&
  grep -F -q "::add-mask::ghs_FAKEINSTALLATIONTOKENdryrunonly0123" "$o"
}

t_noupgrade() { grep -F -q 'systemctl disable --now apt-daily.timer apt-daily-upgrade.timer' "$1/user-data-runner.sh" &&
  grep -F -q "nrconf{restart} = 'l';" "$1/user-data-runner.sh"; }
# the live Vivado log (vivado_follow.py): a writer plays a Vivado log into two designs' files, slowly; the follower prints the progress lines
# at once (the first is there while the writer still sleeps), leaves the rest out, prefixes the design, prints a last line without newline,
# and ends by itself when the writer is gone, also when it is killed
mkdir -p "$U/fw/designs/c64_basic/build" "$U/fw/designs/ddr2_test/build"
cat > "$U/fw/play.sh" <<'SH'
#!/bin/bash
# play.sh DIR: writes the logs as Vivado would, with pauses
a=$1/designs/c64_basic/build/vivado.log b=$1/designs/ddr2_test/build/vivado.log
printf '%s\n' '#-----------------------------------------------------------' 'Command: synth_design -top top -part xc7a50tfgg484-1' 'INFO: [Synth 8-7079] Multithreading enabled' >> "$a"
sleep 3
printf '%s\n' 'Start Handling Custom Attributes' 'WARNING: [Synth 8-7129] Port x in module y is either unconnected' 'Finished RTL Elaboration : Time (s): cpu = 00:00:10' \
  'synth_design completed successfully' 'synth_design: Time (s): cpu = 00:01:39 ; elapsed = 00:01:40' 'Phase 1 Placer Initialization' \
  'Phase 1 Placer Initialization | Checksum: 1a2b3c' 'INFO: [Place 30-746] Post Placement Timing Summary WNS=-0.358.' \
  'Starting Routing Task' ' Number of Nodes with overlaps = 1234' 'INFO: [Route 35-416] Intermediate Timing Summary | WNS=0.012 | TNS=0.000 |' \
  'CRITICAL WARNING: [Vivado 12-4739] create_clock:No valid object(s) found' 'Time (s): cpu = 00:00:01 ; elapsed = 00:00:01 . Memory (MB): peak = 1' >> "$a"
printf '%s\n' '=== ddr2_test (c64u)' 'Command: place_design -directive ExtraTimingOpt' >> "$b"
printf '%s' 'ERROR: [Place 30-99] Placer failed with error' >> "$b"
sleep "${2:-1}"
SH
chmod +x "$U/fw/play.sh"
follow_run() {   # follow_run E-DIR KILL: the writer, the follower beside it; KILL=1 kills the writer while it sleeps
  local d=$U/fw wp fp n=0
  rm -f "$d"/designs/*/build/vivado.log "$d/out" "$d/early"
  "$d/play.sh" "$d" 30 & wp=$!
  python3 -I "$1/vivado_follow.py" --pid "$wp" --interval 0.2 "$d/designs/c64_basic/build/vivado.log" "$d/designs/ddr2_test/build/vivado.log" > "$d/out" 2>&1 & fp=$!
  sleep 1.5
  cp "$d/out" "$d/early"
  if [ "$2" = 1 ]; then sleep 3; kill -9 "$wp"; else sleep 3; kill "$wp"; fi
  wait "$wp" 2> /dev/null || true
  while kill -0 "$fp" 2> /dev/null && [ "$n" -lt 20 ]; do sleep 0.25; n=$((n + 1)); done
  if kill -0 "$fp" 2> /dev/null; then kill "$fp"; wait "$fp" 2> /dev/null; return 1; fi   # it did not end by itself
  wait "$fp"
}
t_follow() {
  local d=$U/fw
  follow_run "$1" 0 || return 1
  cat "$d/out" >> "$LOG"
  grep -F -x -q 'c64_basic | Command: synth_design -top top -part xc7a50tfgg484-1' "$d/early" &&
  [ "$(cat "$d/out")" = "c64_basic | Command: synth_design -top top -part xc7a50tfgg484-1
c64_basic | Start Handling Custom Attributes
c64_basic | Finished RTL Elaboration : Time (s): cpu = 00:00:10
c64_basic | synth_design completed successfully
c64_basic | synth_design: Time (s): cpu = 00:01:39 ; elapsed = 00:01:40
c64_basic | Phase 1 Placer Initialization
c64_basic | INFO: [Place 30-746] Post Placement Timing Summary WNS=-0.358.
c64_basic | Starting Routing Task
c64_basic |  Number of Nodes with overlaps = 1234
c64_basic | INFO: [Route 35-416] Intermediate Timing Summary | WNS=0.012 | TNS=0.000 |
c64_basic | CRITICAL WARNING: [Vivado 12-4739] create_clock:No valid object(s) found
ddr2_test | === ddr2_test (c64u)
ddr2_test | Command: place_design -directive ExtraTimingOpt
ddr2_test | ERROR: [Place 30-99] Placer failed with error" ]
}
t_follow_killed() { follow_run "$1" 1 && grep -F -q 'ddr2_test | ERROR: [Place 30-99] Placer failed with error' "$U/fw/out"; }

# the parity verdict (vivado_parity.py): the same entry passes, 8 bytes may differ (USR_ACCESS TIMESTAMP and its CRC), 9 not; another WNS or LUT count fails
mkpar() {
  mkdir -p "$1"
  echo '{"wns_ns": "0.061"}' > "$1/manifest.json"
  { printf 'HEADER 12:00:00 '; printf '\xaa\x99\x55\x66'; head -c 4096 /dev/zero | tr '\0' 'Q'; } > "$1/c64_basic.bit"
  printf '| Slice LUTs                 | 28504 |\n| Slice Registers            | 31396 |\n| Block RAM Tile    |   64 |\n| DSPs           |   34 |\n' > "$1/host.utilization.rpt"
}
flip() { python3 -I -c 'import sys
p, off, n = sys.argv[1], int(sys.argv[2]), int(sys.argv[3])
b = bytearray(open(p, "rb").read()); b[off:off + n] = b"R" * n; open(p, "wb").write(bytes(b))' "$@"; }
t_parity() {
  local e=$1 P=$U/par c
  rm -rf "$P"; mkpar "$P/b"
  par() { rm -rf "$P/h"; cp -R "$P/b" "$P/h"; "$@"; python3 -I "$e/vivado_parity.py" "$P/h" "$P/b" > "$P/out.md"; }
  par true && grep -F -q "**Parity: yes.**" "$P/out.md" && par flip "$P/h/c64_basic.bit" 100 8 || return 1
  for c in "flip $P/h/c64_basic.bit 100 9" "sed -i.o s/0.061/0.010/ $P/h/manifest.json" "sed -i.o s/28504/28505/ $P/h/host.utilization.rpt" "rm $P/h/c64_basic.bit"; do
    # shellcheck disable=SC2086  # the command and its arguments
    if par $c; then return 1; fi
  done
}
t_design() { python3 -I -c 'import sys; sys.path.insert(0, sys.argv[1]); import vivado_follow as v
sys.exit([v.design_of(p) for p in ("/w/host/build_host/vivado.log", "/w/host/build_mono_diag_100t/vivado.log", "/w/designs/ddr2_test/build/vivado.log")] != ["host", "mono_diag_100t", "ddr2_test"])' "$1"; }

U27_CHECKS=(
  "deadline: minute 55, 115, 175, 235 of the paid hours|t_deadline"
  "lease: an idle server of a finished run is taken again (lease, leased written)|t_reuse"
  "lease: none within 3 minutes before its minute 55|t_guard_before"
  "lease: none while its keeper decides (minute 56), again after (minute 58)|t_guard_after"
  "lease: no closing server, no offline runner|t_not_closing"
  "keep: an idle server deleted at minute 55, its registration with it; the summary says none is left|t_keep55"
  "keep: a busy server kept at 55, deleted at 115|t_keep115"
  "keep: a server a newer run leased is left to that run|t_newer_lease"
  "keep: handed over to a newer waiting run of the ref once Result is done, not before|t_handover"
  "keep: a server whose holder is over is adopted and deleted at 55|t_adopt"
  "keep: a run that takes the server while it is being closed keeps it|t_race"
  "sweep: the idle orphan and a stray registration go, the held server stays|t_sweep"
  "keep: its time is up: an idle server goes at once, a busy one stays|t_timeup"
  "keep: says whether a server is left; a waiting pull request run is no heir|t_heir"
  "left: the newest earlier keeper left a server or died; a cancelled run is passed over|t_left"
  "guard: a second attempt without a keeper of its own is refused with what to do|t_guard"
  "jobs: the environment hetzner, the keeper beside hz_start, the label of this attempt only|t_jobs"
  "attach: a runner with a label more is refused and deregistered|t_attach"
  "label rule: hz_vivado runs on the run's label alone, no self-hosted anywhere|t_label_workflow"
  "label rule: the runner registers with its one label and --no-default-labels|t_label_userdata"
  "label rule: runner-data refuses self-hosted and X64|t_label_refuse"
  "job-started hook: push and dispatch runs of pipeline.yml only|t_hook"
  "registration token: its file and its mask line only, in the user data|t_regtoken"
  "App token: a JWT signed RS256 by the App's key (verified), the token in the outputs and masked, the key nowhere|t_apptoken"
  "App token in vivado_server.py: minted once, kept, minted again after 45 min, only masked|t_mint"
  "App token: a longer form with dots and dashes passes; a quote, a backslash or a blank is refused|t_tokform"
  "registration token: a longer form goes into the user data; an apostrophe, a quote, a backslash or a blank is refused|t_regform"
  "user data: no package upgrades, no service restarts while the server lives|t_noupgrade"
  "live Vivado log: the progress lines at once, the rest left out, the design in front, a last line without newline; ends with the writer|t_follow"
  "live Vivado log: ends by itself when the writer is killed|t_follow_killed"
  "live Vivado log: the names of our build directories|t_design"
  "parity: the same entry passes, 8 bytes may differ; 9 bytes, WNS, LUTs, a missing bitstream fail|t_parity"
)
# these run a shell script that needs jq or openssl
NEEDS_SHELL=" t_label_refuse t_regtoken t_apptoken t_mint t_tokform t_regform "
for c in "${U27_CHECKS[@]}"; do
  if [ -z "$SHELL_PART" ] && [[ "$NEEDS_SHELL" == *" ${c##*|} "* ]]; then echo "skip ${c%%|*}"; continue; fi
  check "${c%%|*}" "${c##*|}" "$E" "$WFD"
done

# ---- secrets
check "logs and summaries: no token" t_u27_tokens
check "log: no Hetzner token" not_in "$HCLOUD_TOKEN" "$LOG"
check "log: no GitHub token" not_in "$RUNNER_ADMIN_TOKEN" "$LOG"
check "log: no root password" not_in "$ROOTPW" "$LOG"

if [ "$fails" -gt 0 ]; then cat "$LOG"; echo "FAILED: $fails"; exit 1; fi
echo "all passed"
