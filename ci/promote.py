#!/usr/bin/env python3
"""T276 P1, P1a: does this run build the package, or take it over? The dispatcher asks (ci/promote.py find) before it plans anything.

  push to main     the package of the integration run of the SAME TREE (D2) is taken over as main-<sha8>: the run builds nothing (S2)
  push of a v* tag the package of the main run of the SAME COMMIT (D1) is stamped with the tag's version: the run builds nothing (S1)
  anything else    no question: the run is built as it always was

  ci/promote.py find --mode main|tag
      env  GH_TOKEN, GITHUB_REPOSITORY, GITHUB_SHA (the commit of the run), GITHUB_API_URL (default https://api.github.com), PROMOTE_TREE (default: git rev-parse HEAD^{tree}),
           GITHUB_OUTPUT (gets promote=true|false, from_run=<id>, from_sha=<commit>, reason=<text>), GITHUB_STEP_SUMMARY (gets one line)
      exit 0: promote=true (the run id is in from_run) or promote=false with the reason (D3: the run builds as today, and its report says why)
      exit 1: only a tag whose main run is red: nothing is released from a red main (the run stops red)

main: the runs of pipeline.yml on `integration`, a push, newest first; the first whose commit has the tree of this commit and which is green and still holds the artifacts
`package` and `update` (14 days) is taken. A tree no such run has (a commit made on main directly, a merge that is not the integration tree, expired artifacts, a red run) is D3.
tag: the run of pipeline.yml on branch main for the tag's commit; a run that has not finished is waited for (every 30 s, at most 70 min); none within 3 min is D3 (a tag
on a commit that is not main's head); a run that is not green stops this run; a green run without the two artifacts is D3.
"""
import json
import os
import subprocess
import sys
import time

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)

POLL_S = 30
APPEAR_S = 180            # a tag pushed at once after the merge: the main run may start a moment later
WAIT_S = 70 * 60
NEEDED = ("package", "update")
API_TRIES = 3             # reads of GitHub's API a poll apart before a wait gives up


class Stop(Exception):
    """the run stops red (a tag over a red main)"""


class Gh:
    """the reads of the choice; `get(path)` is the GitHub API (tests: a fake). path is below /repos/<repo>/"""

    def __init__(self, get):
        self.get = get

    def runs(self, **q):
        qs = "&".join("%s=%s" % kv for kv in q.items())
        out = self.get("actions/workflows/pipeline.yml/runs?%s&per_page=100" % qs).get("workflow_runs", [])
        return sorted(out, key=lambda r: r.get("created_at", ""), reverse=True)

    def have_artifacts(self, run_id):
        arts = self.get("actions/runs/%d/artifacts?per_page=100" % run_id).get("artifacts", [])
        live = {a["name"] for a in arts if not a.get("expired")}
        return all(n in live for n in NEEDED)

    def tree_of(self, run):
        t = (run.get("head_commit") or {}).get("tree_id")
        return t or self.get("git/commits/%s" % run["head_sha"])["tree"]["sha"]


def polled(read, sleep):
    """read() with up to API_TRIES tries a poll apart: a short outage of GitHub's API does not end a wait that has run for an hour"""
    for i in range(API_TRIES):
        try:
            return read()
        except (OSError, ValueError, KeyError):
            if i == API_TRIES - 1:
                raise
            sleep(POLL_S)


FINAL_JOB = "matrix / Result (the matrix)"


def settled(gh, run, sleep):
    """The run, as completed when its matrix is over and only the keeper of the Hetzner server (pipeline.yml vivado_server, up to an hour, T278 D3) keeps it going."""
    if run.get("status") != "in_progress":
        return run
    for page in (1, 2):
        for j in polled(lambda: gh.get("actions/runs/%d/jobs?per_page=100&page=%d" % (run["id"], page)), sleep).get("jobs", []):
            if j.get("name") == FINAL_JOB and j.get("status") == "completed":
                return dict(run, status="completed", conclusion=j.get("conclusion"))
    return run


def choose_main(gh, tree, sleep=time.sleep, clock=time.monotonic):
    """(run | None, reason): the integration run whose package main takes over. Main is often merged while the integration run of the
    same tree is still going (2026-11-30): the newest run of the tree that has not finished is waited for, up to WAIT_S."""
    t0 = clock()
    while True:
        same = [r for r in polled(lambda: gh.runs(branch="integration", event="push"), sleep) if gh.tree_of(r) == tree]
        same = [settled(gh, r, sleep) for r in same]
        if same and same[0].get("status") != "completed" and clock() - t0 < WAIT_S:
            sleep(POLL_S)
            continue
        why = ""
        for r in same:
            if r.get("status") != "completed":
                why = why or "the integration run %d of this tree did not finish within %d min" % (r["id"], WAIT_S // 60)
            elif r.get("conclusion") != "success":
                why = why or "the integration run %d of this tree was %s" % (r["id"], r.get("conclusion"))
            elif polled(lambda: gh.have_artifacts(r["id"]), sleep):
                return r, ""
            else:
                why = why or "the integration run %d kept no package and update files (expired or not made)" % r["id"]
        return None, why or "no integration run of the tree %s" % tree[:12]


def choose_tag(gh, sha, sleep=time.sleep, clock=time.monotonic):
    """(run | None, reason); raises Stop for a red main run"""
    t0 = clock()
    while True:
        runs = [r for r in polled(lambda: gh.runs(head_sha=sha, event="push"), sleep) if r.get("head_branch") == "main"]
        waited = clock() - t0
        if not runs:
            if waited >= APPEAR_S:
                return None, "no run of the pipeline on main for the commit %s" % sha[:8]
        else:
            r = settled(gh, runs[0], sleep)
            if r.get("status") == "completed":
                if r.get("conclusion") != "success":
                    raise Stop("the main run %d of the commit %s is %s: nothing is released from it" % (r["id"], sha[:8], r.get("conclusion")))
                if polled(lambda: gh.have_artifacts(r["id"]), sleep):
                    return r, ""
                return None, "the main run %d kept no package and update files (expired or not made)" % r["id"]
            if waited >= WAIT_S:
                return None, "the main run %d of the commit %s did not finish within %d min" % (r["id"], sha[:8], WAIT_S // 60)
        sleep(POLL_S)


def report(mode, run, reason, tree, sha):
    if run:
        if mode == "main":
            return "PROMOTE: main takes over the package of the integration run %d (commit %s, tree %s): nothing is built" % (run["id"], run["head_sha"][:8], tree[:12])
        return "PROMOTE: the tag stamps the package of the main run %d (commit %s): nothing is built or fetched" % (run["id"], sha[:8])
    return "BUILD: %s (T276 D3: this run builds as before)" % reason


def find(mode, gh, tree, sha, sleep=time.sleep, clock=time.monotonic):
    """-> {promote, from_run, from_sha, reason, line}; Stop for a tag over a red main"""
    if mode == "main":
        run, why = choose_main(gh, tree, sleep, clock)
    elif mode == "tag":
        run, why = choose_tag(gh, sha, sleep, clock)
    else:
        raise ValueError("mode is main or tag")
    return {"promote": run is not None, "from_run": run["id"] if run else 0, "from_sha": run["head_sha"] if run else "", "reason": why,
            "line": report(mode, run, why, tree, sha)}


def main(argv):
    if len(argv) != 3 or argv[0] != "find" or argv[1] != "--mode" or argv[2] not in ("main", "tag"):
        print(__doc__, file=sys.stderr)
        return 2
    mode = argv[2]
    sys.path.insert(0, HERE)
    import base_cor as BC
    token, repo, sha = os.environ["GH_TOKEN"], os.environ["GITHUB_REPOSITORY"], os.environ["GITHUB_SHA"]
    root = os.environ.get("GITHUB_API_URL", "https://api.github.com").rstrip("/")
    tree = os.environ.get("PROMOTE_TREE") or subprocess.run(["git", "-C", os.path.dirname(HERE), "rev-parse", "HEAD^{tree}"], capture_output=True, text=True, check=True).stdout.strip()
    gh = Gh(lambda path: BC.api("%s/repos/%s/%s" % (root, repo, path), token))
    summary, out = os.environ.get("GITHUB_STEP_SUMMARY"), os.environ.get("GITHUB_OUTPUT")
    try:
        d = find(mode, gh, tree, sha)
        rc = 0
    except Stop as e:
        d, rc = {"promote": False, "from_run": 0, "from_sha": "", "reason": str(e), "line": "STOP: %s" % e}, 1
    except (OSError, ValueError, KeyError) as e:       # GitHub does not answer: the run builds as before
        why = "the runs of GitHub could not be read (%s)" % e
        d, rc = {"promote": False, "from_run": 0, "from_sha": "", "reason": why, "line": report(mode, None, why, tree, sha)}, 0
    print("promote: " + d["line"])
    if summary:
        open(summary, "a").write("### Package: take over or build (T276)\n\n%s\n\n" % d["line"])
    if out:
        open(out, "a").write("promote=%s\nfrom_run=%d\nfrom_sha=%s\nreason=%s\n" % ("true" if d["promote"] else "false", d["from_run"], d["from_sha"], d["reason"].replace("\n", " ")))
    return rc


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
