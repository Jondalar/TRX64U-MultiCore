#!/usr/bin/env python3
"""T239.5 D9: the dispatcher of the matrix - what this push has to do. It runs after ci/plan.sh (plan.json: what the push changed) in the first job of
.github/workflows/matrix.yml and decides the lanes and their steps (D8): the core lanes are the cores that moved to the SDK (a TOML B of their own,
tools/core_toml.py lanes: a partial core, or a large core with its flat bitstream, T213.3 P5). A lane that runs and whose inputs did not change is served
from its content-keyed caches (the images stage key, the app test units, the bitstream releases); the sims run on demand only (ci/select.sh sims-tier > 0:
a release/* branch, "[sims]" or the dispatch input; not integration since T239.5 D30), one leg per bench owner the plan names (host, core:<id>, large:<id>).

T239.5 D22: this is the only pipeline. The matrix owns the work order and the vivado click (T265 P5); the host gateware is its own job (host-bits: key, fetch,
report) whenever the whole package is made or the plan changes host/ or the aux designs.

The whole package (D14) is made where the plan's scope is full (main, integration, integ-*, release/*, v* tags) or the update files are asked for (--update yes):
every lane runs. On any other branch only the lanes the push touched start (the D2 addendum: an app change drags no core in): the core lanes of ci/orchestrate.py
matrix_lanes (a core the plan names, its sources or its app; every core lane when the application tests changed or the plan has no base - the same rule names their
bitstreams in the work order), the SDK lane when the inputs of the SDK package changed (plan apps.sdk) or a .cor leg needs the shared image or the host lane runs (T303 D6: the core lanes build against
the pinned SDK release, sdk.pin; T239.6 D20: the host lane links this run's SDK package), the host menu lane when the host app changed or the lane of the core whose .cor it
runs (ci/orchestrate.py HOST_EMU_CORE) runs. The cores that have no lane of their own get their .cor from a cor leg on such a branch (cor_legs, ci/orchestrate.py order_cors).
Nothing touched: no lane, no matrix work. A documentation-only plan (D2.1): no lane, no lint leg, no package.

  ci/dispatch.py <plan.json> --tier N [--update yes|no] [--promote yes|no]
      --promote yes (T276 P1, P1a: ci/promote.py found a package to take over): the run builds nothing - no lane (the SDK lane of a push to main that must publish the SDK release
      excepted), no lint, no test, no bitstream, no package, no update;
      the job promote of the matrix stamps the package it takes over, and the pre-release job publishes it
      prints `key=value` lines for $GITHUB_OUTPUT: cores, lint_groups, lane_targets (host, core:<id> or large:<id>: the bitstream targets of this run's lanes), cor_legs (the
      targets of the cor jobs), order_targets (the work order's targets: ci/orchestrate.py order_cors), sim_owners (JSON lists), sims_tier, run_tests (false: T293, a push of version files only - no test job), host_emu_core (the core the host
      menu lane's emulator test runs), and sdk, sdk_release (T303 D2, D3: a push to main whose SDK version has no release yet: the SDK lane runs whatever the plan says, the job
      sdk-release publishes it; ci/sdk_release.py), host, package, host_bits, update, apptests (true or false; host_bits: the matrix job host-bits builds and keeps the host
      gateware, T265 P5; update: the update files are built; apptests: the job apptests runs); and appends tables 1 and 2 of the run's summary (T239.5 D23: what changed,
      where this run goes; env CI_TESTS false = a run without tests) to $GITHUB_STEP_SUMMARY when set
      T300 D6, T325: tree (git rev-parse HEAD^{tree}), tested_by (run ids, space separated, or empty) and fundamental (the plan's). A run that would test asks GitHub
      for the artifact green-tree2-<tree> (env GH_TOKEN, GITHUB_REPOSITORY, GITHUB_API_URL, GITHUB_RUN_ID; the matrix job green leaves it when the run's lint, key tests,
      apptests, lanes and emulator tests were green on that tree, or when it took such a result itself). Found on a push or a dispatch of this repository, or - T325 D3 -
      when HEAD is a merge of two parents whose trees each have one and merging the two parents in a temporary worktree gives HEAD's own tree (a clean merge, nothing
      resolved by hand): the run tests nothing - lint_groups [], run_tests false, apptests false, tested_by the run id(s), the summary names them. The lanes still build,
      the package is still made. Not found, left only by a fork's pull-request run or by this run, a merge that is not clean (or no token, an API error) = everything
      as before
"""
import json
import os
import shutil
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import base_cor as BC  # noqa: E402
import orchestrate as O  # noqa: E402
import sdk_release as SR  # noqa: E402
from plan import VERSION_FILES  # noqa: E402

def moved_cores():
    """(name, kind) of the cores that moved to the SDK: kind dfx (a partial on the host bitstream) or large (its own flat bitstream)."""
    out = subprocess.run([sys.executable, "-I", os.path.join(ROOT, "tools", "core_toml.py"), "lanes"], capture_output=True, text=True, check=True).stdout
    lanes = [tuple(row.split()) for row in out.splitlines() if row.strip()]
    bad = [e for e in lanes if len(e) != 2 or e[1] not in ("dfx", "large")]
    if bad:
        raise SystemExit("dispatch: tools/core_toml.py lanes printed %r" % (bad[:2],))
    return lanes


target = O.lane_target     # the bitstream target of a core lane: core:<id> or large:<id>


def sim_owners(plan, tier):
    """every bench owner the plan names a bench of in this tier (ci/orchestrate.py sim_benches); none without a tier"""
    return sorted(O.sim_benches(plan, tier)) if tier > 0 else []


GREEN = BC.GREEN          # T300 D6: the artifact of a run that tested its tree green (lint, key tests, apptests, lanes), by its tree (matrix.yml job green)


def tree_of():
    """the tree of the checked-out commit (the head of a pull request, else the pushed commit: the dispatch job's checkout); empty when git cannot say"""
    r = subprocess.run(["git", "-C", ROOT, "rev-parse", "HEAD^{tree}"], capture_output=True, text=True)
    return r.stdout.strip() if r.returncode == 0 else ""


def gh_get():
    """GitHub's API below /repos/<repo>/ (ci/base_cor.py api), or None without a token or a repository"""
    token, repo = os.environ.get("GH_TOKEN", ""), os.environ.get("GITHUB_REPOSITORY", "")
    if not token or not repo:
        return None
    root = os.environ.get("GITHUB_API_URL", "https://api.github.com").rstrip("/")
    return lambda path: BC.api("%s/repos/%s/%s" % (root, repo, path), token)


def green_run(get, tree, repo):
    """T300 D6: (run, "") - the newest run of <repo> (GITHUB_REPOSITORY) that left the artifact green-tree2-<tree> with this tree checked out (ci/base_cor.py
    green_runs: any branch; only a push or a dispatch of this repository's pipeline.yml counts: the markers of a fork's pull-request run are ignored) - or (None, why).
    Never raises: an API error or an answer of the wrong shape is (None, the error)."""
    if not tree:
        return None, "the tree of HEAD is unknown"
    if not repo:
        return None, "the repository is unknown"
    try:
        for run, _ in BC.green_runs(get, tree, repo):
            return run, ""
        return None, "no run of %s left %s%s" % (repo, GREEN, tree[:12])
    except Exception as e:      # whatever GitHub answers (an error, a body that is no dict): no green run, everything is tested
        return None, "the artifacts of GitHub could not be read (%s: %s)" % (type(e).__name__, e)


def merge_parents(root=None):
    """T325 D3: (tree of the first parent, tree of the second, "") when HEAD is a merge of exactly two parents and merging the second into the first (a temporary
    worktree, `git merge --no-commit --no-ff`: git 2.34 of the build image has no `merge-tree --write-tree`) gives HEAD's own tree - a clean merge: no conflict,
    nothing resolved or changed by hand; else (None, None, why). The checkout itself is not touched. Needs both parents and their history in this checkout
    (the dispatch job's fetch-depth 0)."""
    root = root or ROOT
    git = lambda *a, cwd=None: subprocess.run(["git", "-C", cwd or root] + list(a), capture_output=True, text=True)   # noqa: E731
    r = git("rev-list", "--parents", "-n", "1", "HEAD")
    ids = r.stdout.split()
    if r.returncode != 0 or not ids:
        return None, None, "git cannot read HEAD"
    if len(ids) != 3:
        return None, None, "HEAD is not a merge of two parents"
    p1, p2 = ids[1], ids[2]
    head = git("rev-parse", "HEAD^{tree}").stdout.strip()
    tmp = tempfile.mkdtemp(prefix="t325-merge-")
    wt = os.path.join(tmp, "wt")
    try:
        r = git("worktree", "add", "--detach", wt, p1)
        if r.returncode != 0:
            return None, None, "git worktree add failed: %s" % ((r.stderr or r.stdout).strip().splitlines() or ["rc %d" % r.returncode])[0]
        m = git("-c", "user.name=ci", "-c", "user.email=ci@invalid", "merge", "--no-commit", "--no-ff", p2, cwd=wt)
        if m.returncode != 0:
            return None, None, "merging the parents %s" % ("found conflicts" if "CONFLICT" in m.stdout else "failed")
        if git("write-tree", cwd=wt).stdout.strip() != head:
            return None, None, "the merge differs from a clean merge of its parents (resolved by hand)"
    finally:
        git("worktree", "remove", "--force", wt)
        git("worktree", "prune")
        shutil.rmtree(tmp, ignore_errors=True)
    t1, t2 = git("rev-parse", p1 + "^{tree}").stdout.strip(), git("rev-parse", p2 + "^{tree}").stdout.strip()
    if not t1 or not t2:
        return None, None, "the trees of the parents are unknown"
    return t1, t2, ""


def merge_checks(root=None):
    """T325 D6: "" when the two quick whole-tree checks that a clean merge of tested trees would skip with the lint pass on this checkout - tools/check_todo.py (TODO
    rows, spec numbers) and ci/orchestrate.py check (the children table against the workflows) - else what failed. A rule across branches (two branches that took the
    same T number, a children row twice) is broken by no single tree and only by their merge."""
    root = root or ROOT
    for argv in (["tools/check_todo.py"], ["ci/orchestrate.py", "check"]):
        cmd = [sys.executable] + (["-I"] if argv[0].startswith("tools/") else []) + argv
        r = subprocess.run(cmd, cwd=root, capture_output=True, text=True)
        if r.returncode != 0:
            said = (r.stdout + r.stderr).strip().splitlines()
            return "%s failed on the merge: %s" % (" ".join(argv), said[0] if said else "rc %d" % r.returncode)
    return ""


def tested_runs(get, tree, repo):
    """T325 D1: ([(what, run)], why, refused) - the runs whose result this tree takes: the run that tested the tree itself, else (a clean merge, merge_parents) the runs
    that tested both parents' trees, but only when merge_checks passes (D6; else refused is the reason and nothing is taken) - or ([], why, "")"""
    run, why = green_run(get, tree, repo)
    if run:
        return [("this tree", run)], "", ""
    t1, t2, mwhy = merge_parents()
    if t1 is None:
        return [], "%s; %s" % (why, mwhy), ""
    found = []
    for what, t in (("first parent", t1), ("second parent", t2)):
        r, w = green_run(get, t, repo)
        if not r:
            return [], "%s; a clean merge, but the %s tree: %s" % (why, what, w), ""
        found.append((what, r))
    bad = merge_checks()
    if bad:
        return [], "a clean merge of two tested trees, but %s" % bad, bad
    return found, "", ""


ON, OFF = "\U0001F7E2", "\u26AA"      # T239.5 D23: green = changed / runs, white = unchanged / not in this run


def overview(plan, lanes, run, owners, sdk, host, package, host_bits, cor_legs, docs, tests, promote=False, vonly=False, green=(), refused=""):
    """T239.5 D23: tables 1 (what changed) and 2 (where this run goes) of the run's summary; the summary job adds table 3 (the result).
    green (T300 D6, T325): [(what, run)] - the run(s) whose result this run takes (tested_runs): no lint, no test job of any kind, every test cell is white, a line names
    the run(s). refused (T325 D6): why a clean merge of two tested trees was not taken (merge_checks), or empty."""
    mark = lambda b: ON if b else OFF
    lint_on = tests and not green        # T293: lint stays on a version-only push; the tests do not. T300 D6: no lint on a tree tested green
    tests = tests and not vonly and not green
    apps = plan.get("apps") or {}
    named = set(plan.get("dfx", [])) | set(plan.get("large", []))
    started = {c for c, _ in run}
    out = ["## This run (T239.5 D23)", "",
           "Branch %s, base %s, %s changed code files%s." % (plan.get("branch"), ((plan.get("base") or {}).get("commit") or "none")[:8],
                                                            plan.get("changed"), ", documentation only" if plan.get("docs_only") else ""), "",
           "### 1 What changed", "", "| | part | |", "|---|---|---|",
           "| %s | host gateware | |" % mark(plan.get("host")),
           "| %s | aux designs (ddr2_test, hdmi_test) | |" % mark(plan.get("aux")),
           "| %s | host menu app | |" % mark(apps.get("host")),
           "| %s | core app (every core's .cor carries it) | |" % mark(apps.get("core")),
           ] + (["| %s | SDK release of this run: %s | %s |" % (mark(plan["sdk"]["moved"]), plan["sdk"]["release"], plan["sdk"]["note"])] if plan.get("sdk") else []) + [
           "| %s | application tests | every core lane runs when they change |" % mark(plan.get("tests"))]
    for c, k in lanes:
        why = "its own sources" if c in named else ""
        if not why and c in started:
            if plan.get("all"):
                why = "no base: everything"
            elif plan.get("tests"):
                why = "the application tests changed"
            elif apps.get("core"):
                why = "the core app changed"
            elif k == "dfx" and plan.get("host"):
                why = "the host changed (its partial is placed on it)"
            elif apps.get("host") and c == O.HOST_EMU_CORE:
                why = "the host menu's emulator test runs with its .cor"
            elif c not in named and not any(c in (plan.get("lanes") or {}).get(x, []) for x in ("dfx", "large")):
                why = "its .cor is not in the base's package (D24)"
        out.append("| %s | %s (%s) | %s |" % (mark(c in named or c in started), c, k, why))
    out += ["", "### 2 Where this run goes", "",
            "| lane | lint | tests | build | bitstream | emulator | package |", "|---|---|---|---|---|---|---|"]
    t = lambda b: mark(b and tests)
    lint = lambda b: mark(b and lint_on)     # T293: lint runs on a version-only push, the tests do not
    out.append("| tree checks, key tests | %s | %s | | | | |" % (lint(not docs), t(not docs)))
    out.append("| SDK | %s | %s | %s | | %s | %s |" % (lint(sdk), t(sdk), mark(sdk), t(sdk), mark(sdk)))
    out.append("| host menu | %s | %s | %s | | %s | %s |" % (lint(host), t(host), mark(host), t(host), mark(host)))
    out.append("| host gateware | | %s | | %s | | |" % (t(host_bits and "host" in owners), mark(host_bits)))
    for c, k in lanes:
        r = c in started
        note = "" if r else (" from the base's package (D24)" if package else "")
        out.append("| %s | %s | %s | %s | %s | %s | %s%s |" % (c, lint(r), t(r), mark(r), mark(r), t(r), mark(r), note))
    if cor_legs:
        out.append("| .cor without a lane: %s | | | %s | | | %s |" % (" ".join(cor_legs), ON, ON))
    out.append("| whole package | | | | | | %s |" % mark(package))
    sims = [o for o in owners if o != "host"]
    if sims:
        out.append("| benches of %s | | %s | | | | |" % (" ".join(sims), t(True)))
    if promote:
        out += ["", "Nothing is built on this run: the package of another run is taken over and stamped (T276, the job promote)."]
    if green:
        out += ["", "T325: no lint, key test, apptest, lane test step, emulator test or sim runs here; the lanes build and the package is made. The result of %s is taken:" % (
            "the runs that tested the two parents of this clean merge (merging them gives this tree)" if green[0][0] != "this tree" else "the run that tested this tree")]
        for what, g in green:
            out.append("- %s (tree %s): run [%d](%s) (%s of %s, commit %s)" % (
                what, (g.get("head_commit") or {}).get("tree_id", "")[:12], g["id"], g.get("html_url", ""), g.get("event", "?"), g.get("head_branch", "?"),
                (g.get("head_sha") or "")[:8]))
    if refused:
        out += ["", "T325 D6: this is a clean merge of two tested trees, but its result is not taken, everything is tested: %s." % refused]
    src = (plan.get("base") or {}).get("source") or ""
    if vonly and promote:
        pass
    elif vonly and not lint_on:
        out += ["", "T293: this push changes only version files; no test runs here anyway (a push to main or a v* tag, T239.1 D51)."]
    elif vonly:
        tested = src.startswith("last green run")
        out += ["", "No tests on this run (T293): this push changes only version files (%s; a core.toml only in its version line) and documentation. The version is "
                "compiled into the applications, so they are built and packed. Lint still runs. Base: %s%s" % (
                    ", ".join(VERSION_FILES), src or "none",
                    "; the code is the code that run tested." if tested else "; not a green run of this branch, so this code may not have been tested by this pipeline.")]
    elif not tests and not green:
        out += ["", "No tests on this run (a push to main or a v* tag, T239.1 D51)."]
    return "\n".join(out)


def touched(plan, lanes):
    """On a feature branch: the core lanes the push touched (ci/orchestrate.py matrix_lanes, the rule the work order uses too), and
    whether the SDK lane and the host menu lane run: the SDK lane when the inputs of the SDK package changed (the plan's apps.sdk, T303 D6; the core lanes
    build against the pinned release, sdk.pin; main() adds it for the host lane, T239.6 D20), the host lane when the host app changed or the lane of the core that lane runs with starts."""
    run = O.matrix_lanes(plan, lanes)
    apps = plan.get("apps") or {}
    host = bool(apps.get("host") or O.HOST_EMU_CORE in [c for c, _ in run])
    return run, sdk_inputs(plan), host


def sdk_inputs(plan):
    """T303 D6: the inputs of the SDK package changed (plan apps.sdk). A plan from before the key (no sdk in apps) is read as the core app's."""
    apps = plan.get("apps") or {}
    return bool(apps["sdk"] if "sdk" in apps else apps.get("core"))


def main(argv, get=None, sdk_lookup=SR.release_exists):
    """get: GitHub's API below /repos/<repo>/ (T300 D6; default gh_get(): GH_TOKEN, GITHUB_REPOSITORY)
    sdk_lookup: whether the builds repository has the release sdk-<version> (ci/sdk_release.py release_exists)"""
    o = {"--tier": None, "--update": "no", "--promote": "no"}
    rest = list(argv[1:])
    while rest:
        k = rest.pop(0)
        if k in o and rest:
            o[k] = rest.pop(0)
        else:
            o["--tier"] = None
            break
    if not argv or o["--tier"] is None or o["--update"] not in ("yes", "no") or o["--promote"] not in ("yes", "no"):
        print(__doc__, file=sys.stderr)
        return 2
    plan_path, tier, update = argv[0], int(o["--tier"]), o["--update"] == "yes"
    plan = json.load(open(plan_path))
    if plan.get("version") != 1:
        print("dispatch: %s is no plan.json of version 1" % plan_path, file=sys.stderr)
        return 1
    lanes = moved_cores()
    promote = o["--promote"] == "yes"
    vonly = bool(plan.get("version_only")) and not plan.get("docs_only")     # T293: version files only - the lanes build and pack, no test job runs
    docs = bool(plan.get("docs_only")) or promote          # T276: a run that takes a package over starts nothing, as a documentation-only one
    package = not docs and (plan.get("scope", "full") == "full" or update)
    # the cor jobs: the .cor of a core without a lane of its own, on a branch that makes no package (the package packs every core)
    cor_legs = [] if docs or package else O.order_cors(plan, matrix=False)
    if docs:
        run, sdk, host = [], False, False
    elif package:
        run, sdk, host = lanes, True, True
        # T239.5 D24: a lane the plan does not start runs only when the base's package has no .cor of it (ci/base_cor.py filled CI_BASE_COR)
        base = os.environ.get("CI_BASE_COR", "")
        if base and os.path.isdir(base):
            started = {c for c, _ in touched(plan, lanes)[0]}
            run = [(c, k) for c, k in lanes if c in started or not os.path.isfile(os.path.join(base, c + ".cor"))]
    else:
        run, sdk, host = touched(plan, lanes)
        sdk = sdk or bool(cor_legs)           # the cor jobs take the shared image of the SDK lane
    # T303 D2, D3: the push to main that has to publish sdk-<version> builds the package, whatever else it takes over (the promoted package of the same tree has none of the
    # SDK lane's files), and says so to the job sdk-release
    sdk_release = SR.due_here(lookup=sdk_lookup)
    sdk = sdk or sdk_release
    # T239.6 D20: the host lane links this run's SDK package, so the SDK lane builds it whenever the host lane runs; its tests (steps 2 and 7, the job ovtest-emu) run only
    # where the SDK lane would have run without the host (Alex: no more emulator, sims and benches than needed)
    sdk_tests = sdk
    sdk = sdk or host
    cores = [c for c, _ in run]
    targets = [target(c, k) for c, k in run]
    # T265 P5: the host gateware (job host-bits): whenever the whole package is made (it carries the host) or the plan changes the host or aux designs; the target
    # `host` names it in the work order (ci/order.py), and in the order of this run
    host_bits = not docs and (package or bool(plan.get("host") or plan.get("aux")))
    if host_bits:
        targets = ["host"] + targets
    owners = [] if docs or vonly else sim_owners(plan, tier)
    from_base = [c for c, _ in lanes if package and c not in cores]
    # T300 D6, T325: a test result belongs to the tree. A run that would lint and test asks for a green run of the same tree, or (a clean merge) of both parents' trees;
    # found, it runs nothing that tests (a push to main or a v* tag tests nothing anyway, T239.1 D51; a version-only push no test, T293)
    tests_on = os.environ.get("CI_TESTS", "true") != "false"
    tree, green, refused = tree_of(), [], ""
    if not docs and not vonly and tests_on:
        if get is None:
            get = gh_get()
        why = "no token or repository"
        if get:
            green, why, refused = tested_runs(get, tree, os.environ.get("GITHUB_REPOSITORY", ""))
        print("dispatch: T325: " + ("the tree %s takes the result of run(s) %s (%s): nothing that tests runs" % (
            tree[:12], " ".join(str(g["id"]) for _, g in green), ", ".join(w for w, _ in green)) if green else "%s: lint, the tests and the apptests run" % why), file=sys.stderr)
    tested = bool(green)
    out = {"from_base": from_base, "cores": cores,
           "lint_groups": [] if docs or tested else ["tree", "sdk", "host"] + ["core:" + c for c in cores] + (["rtlchk"] if plan.get("rtlchk") else []),
           "lane_targets": targets, "cor_legs": cor_legs, "order_targets": [] if docs else O.order_cors(plan, True), "sim_owners": owners}
    for k, v in out.items():
        print("%s=%s" % (k, json.dumps(v, separators=(",", ":"))))
    print("sims_tier=%d" % tier)
    print("host_emu_core=%s" % O.HOST_EMU_CORE)
    print("promote=%s" % ("true" if promote else "false"))
    print("run_tests=%s" % ("false" if vonly or tested else "true"))
    print("tree=%s" % tree)
    print("tested_by=%s" % " ".join(str(g["id"]) for _, g in green))
    for k, v in (("sdk", sdk), ("sdk_tests", sdk_tests), ("sdk_release", sdk_release), ("host", host), ("package", package), ("host_bits", host_bits), ("update", not docs and update),
                 ("apptests", not docs and not vonly and not tested and O.wants_apptests(plan)),
                 ("fundamental", plan.get("fundamental", True))):      # the marker of the job green records it as a line (ci/render.sh runs the benches on it)
        print("%s=%s" % (k, "true" if v else "false"))
    summary = os.environ.get("GITHUB_STEP_SUMMARY")
    if summary:
        with open(summary, "a") as fh:
            fh.write(overview(plan, lanes, run, owners, sdk, host, package, host_bits, cor_legs, docs, tests_on, promote, vonly, green, refused) + "\n")
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
