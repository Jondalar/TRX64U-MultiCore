#!/usr/bin/env python3
"""T300 S6 (D6), T325: a tree tested green is not tested again - the dispatcher's decision against a fake of GitHub's artifacts API (no network), and the job
green's marker. Happy path:
S1 a push of this repository's pipeline.yml with the same tree left green-tree2-<tree> (beside markers whose run has another tree, was a pull request, ran another
workflow or is this run, none of which is taken) = run_tests false, no lint leg, no key tests, no apptests, tested_by names the run and the summary links it;
no such artifact, or one left only by a fork's pull-request run = everything as before.
S2 a merge commit whose two parents' trees each have a marker and whose tree is what `git merge` of the parents gives (a two-branch git fixture) = the same,
tested_by names both runs.
S3 the same merge with one parent untested, or hand-resolved (its tree differs from the merge result), tests as before. D6: a clean merge of two
tested trees whose merged TODO/children table fails tools/check_todo.py or ci/orchestrate.py check tests as before.
S4 the job green's marker (the script of matrix.yml, run here) of a run that took such a result names the runs in the line `inherited <ids>`; a run that tested
itself writes no such line; the job waits for the lanes and the package.
D1 with D6: an integration run that took its tree's result from a branch run kept no apptests-cache; the fetch takes the branch run's (ci/apptests_cache.py).

  python3 -I ci/test_dispatch_green.py
"""
import contextlib
import datetime
import io
import json
import os
import sys
import subprocess
import tarfile
import tempfile
import unittest
import urllib.parse
import zipfile
from unittest import mock

import yaml

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import apptests_cache as AC  # noqa: E402
import dispatch as D  # noqa: E402

TREE = D.tree_of()
OTHER = "f" * 40
REPO = "o/r"
FORK = "someone/r"


class Fake:
    """get(path) below /repos/<repo>/: actions/artifacts?name=..., actions/runs/<id>, actions/runs/<id>/artifacts?name=... and the integration runs of
    actions/workflows/pipeline.yml/runs; arts: artifacts (art()), runs: id -> tree, (tree, head repository, branch) or a dict of the run's fields to change
    (tree, event, path), integ: the integration runs"""

    def __init__(self, arts, runs, integ=()):
        self.arts, self.runs, self.integ, self.reads = arts, runs, list(integ), []

    def run(self, i):
        v = self.runs[i]
        over = v if isinstance(v, dict) else {}
        tree, repo, branch = v if isinstance(v, tuple) else (over.get("tree", v), REPO, "t300-fast-apptests")
        return {"id": i, "html_url": "https://github.com/o/r/actions/runs/%d" % i, "event": over.get("event", "push"), "head_branch": branch,
                "head_sha": "%040x" % i, "head_commit": {"tree_id": tree}, "head_repository": {"full_name": repo},
                "path": over.get("path", ".github/workflows/pipeline.yml")}

    def __call__(self, path):
        self.reads.append(path)
        u = urllib.parse.urlparse(path)
        q = {k: v[0] for k, v in urllib.parse.parse_qs(u.query).items()}
        p = u.path.split("/")
        if u.path == "actions/artifacts":
            return {"artifacts": [a for a in self.arts if a["name"] == q.get("name")]}
        if u.path == "actions/workflows/pipeline.yml/runs":
            assert (q.get("branch"), q.get("event"), q.get("status")) == ("integration", "push", "success"), path
            return {"workflow_runs": self.integ}
        if p[:2] == ["actions", "runs"] and len(p) == 4 and p[3] == "artifacts":
            return {"artifacts": [a for a in self.arts if a["name"] == q.get("name") and a["workflow_run"]["id"] == int(p[2])]}
        if p[:2] == ["actions", "runs"] and len(p) == 3:
            return self.run(int(p[2]))
        raise AssertionError(path)


def art(run_id, tree, created, expired=False, name=None):
    return {"name": name or D.GREEN + tree, "expired": expired, "created_at": created, "workflow_run": {"id": run_id},
            "archive_download_url": "https://api.example/artifacts/%d/zip" % run_id}


def marker_zip(**fields):
    """the artifact green-tree2-<tree> as GitHub serves it: a zip holding green-tree.txt (matrix.yml job green)"""
    z = io.BytesIO()
    with zipfile.ZipFile(z, "w") as zf:
        zf.writestr("green-tree.txt", "".join("%s %s\n" % kv for kv in fields.items()))
    return z.getvalue()


BRANCH_RUN = dict(fundamental="false", apptests="true", benches="false", tier="fast")   # the lines of a marker; nobody reads them since T325 D4
ME = 999                                                                     # GITHUB_RUN_ID of the run under test


def dispatch(get, **plan_over):
    """ci/dispatch.py main over a feature-branch plan that changes the host app (plan_over: fields to change), in repository REPO, as run ME:
    (rc, outputs, summary, stderr)"""
    plan = {"version": 1, "branch": "t300-fast-apptests", "scope": "branch", "fundamental": False, "changed": 1, "docs_only": False, "host": False, "aux": False,
            "tests": False, "all": False, "dfx": [], "large": [], "sims": [], "apps": {"host": True, "core": False, "ultimate": False},
            "lanes": {"host": False, "dfx": [], "large": []}, "base": {"commit": "a" * 40, "source": "test"}}
    plan.update(plan_over)
    with tempfile.TemporaryDirectory() as td:
        p, sm = os.path.join(td, "plan.json"), os.path.join(td, "summary.md")
        with open(p, "w") as fh:
            json.dump(plan, fh)
        env = {k: os.environ.pop(k) for k in ("CI_BASE_COR", "CI_TESTS", "CI_BRANCH", "GITHUB_STEP_SUMMARY", "GITHUB_REPOSITORY", "GITHUB_RUN_ID") if k in os.environ}
        os.environ["GITHUB_STEP_SUMMARY"], os.environ["GITHUB_REPOSITORY"], os.environ["GITHUB_RUN_ID"] = sm, REPO, str(ME)
        out, err = io.StringIO(), io.StringIO()
        try:
            with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
                rc = D.main([p, "--tier", "0"], get=get)
        finally:
            del os.environ["GITHUB_STEP_SUMMARY"], os.environ["GITHUB_REPOSITORY"], os.environ["GITHUB_RUN_ID"]
            os.environ.update(env)
        kv = dict(l.split("=", 1) for l in out.getvalue().splitlines() if "=" in l)
        with open(sm) as fh:
            return rc, kv, fh.read(), err.getvalue()


def asserts_nothing_tests(case, kv, sm=None):
    case.assertEqual(kv["run_tests"], "false")
    case.assertEqual(json.loads(kv["lint_groups"]), [])
    case.assertEqual(kv["apptests"], "false")
    case.assertEqual(json.loads(kv["sim_owners"]), [])


def asserts_tests_as_before(case, kv):
    case.assertEqual(kv["tested_by"], "")
    case.assertEqual(kv["run_tests"], "true")
    case.assertEqual(json.loads(kv["lint_groups"])[:3], ["tree", "sdk", "host"])
    case.assertEqual(kv["apptests"], "true")


class GreenTree(unittest.TestCase):
    def test_tree(self):
        self.assertRegex(TREE, "^[0-9a-f]{40}$")

    def test_found(self):
        # newer than 901, all of this tree, none taken: 905's run has another tree, 906 was a pull request, 907 ran another workflow, ME is this run
        fake = Fake([art(901, TREE, "2026-12-13T10:00:00Z"), art(905, TREE, "2026-12-13T11:00:00Z"), art(906, TREE, "2026-12-13T11:10:00Z"),
                     art(907, TREE, "2026-12-13T11:20:00Z"), art(ME, TREE, "2026-12-13T11:30:00Z")],
                    {901: TREE, 905: OTHER, 906: {"tree": TREE, "event": "pull_request"}, 907: {"tree": TREE, "path": ".github/workflows/nightly.yml@refs/heads/main"}})
        rc, kv, sm, err = dispatch(fake, **INTEGRATION_PLAN)
        self.assertEqual(rc, 0)
        self.assertEqual(kv["tested_by"], "901")
        self.assertNotIn("actions/runs/%d" % ME, fake.reads)      # this run's own marker is not even read ("Re-run all jobs" tests again)
        self.assertEqual(kv["tree"], TREE)
        asserts_nothing_tests(self, kv)
        self.assertIn("vc20", json.loads(kv["cores"]))            # the lanes are planned as before
        self.assertEqual(kv["package"], "true")                   # and the package is made
        self.assertIn("run [901](https://github.com/o/r/actions/runs/901)", sm)
        self.assertIn("| tree checks, key tests | ⚪ | ⚪ |", sm)
        self.assertNotIn("No tests on this run", sm)
        self.assertIn("takes the result of run(s) 901 (this tree)", err)
        self.assertEqual(fake.reads[0], "actions/artifacts?name=%s%s&per_page=100" % (D.GREEN, TREE))
        print("PASS T325 S1 found: tested_by=901, run_tests=false, lint_groups=[], apptests=false, sim_owners=[], package still made, summary links run 901"
              " (newer markers of a pull request, another workflow, another tree and this run not taken)")

    def test_found_on_a_branch_plan_too(self):
        # a marker of any tier / any marker text (even none readable) stands: S1 does not look inside it (T325 D4)
        fake = Fake([art(910, TREE, "2026-12-13T10:00:00Z")], {910: TREE})
        rc, kv, sm, err = dispatch(fake, apps={"host": True, "core": False, "ultimate": False}, fundamental=True)
        self.assertEqual((rc, kv["tested_by"]), (0, "910"))
        asserts_nothing_tests(self, kv)
        print("PASS T325 S1/D4 found, plan fundamental with the host app changed: still no apptests (keeps_apptests is gone)")

    def test_not_found(self):
        fake = Fake([art(902, OTHER, "2026-12-13T10:00:00Z")], {902: OTHER})
        rc, kv, sm, err = dispatch(fake)
        self.assertEqual(rc, 0)
        asserts_tests_as_before(self, kv)
        self.assertNotIn("T325", sm)
        self.assertIn("| tree checks, key tests | \U0001F7E2 | \U0001F7E2 |", sm)
        self.assertIn("lint, the tests and the apptests run", err)
        print("PASS T325 S1 not found: lint legs, key tests and apptests as before")

    def test_fork(self):
        fake = Fake([art(903, TREE, "2026-12-13T12:00:00Z")], {903: (TREE, FORK, "integration")})
        rc, kv, sm, err = dispatch(fake)
        self.assertEqual(rc, 0)
        asserts_tests_as_before(self, kv)                         # the fork's run had this tree, but it ran the fork's workflow files
        self.assertNotIn("T325", sm)
        self.assertIn("no run of %s left %s" % (REPO, D.GREEN), err)
        self.assertIn("actions/runs/903", fake.reads)             # it was read and refused, not missed
        print("PASS T325 S1 fork: a marker of a fork's pull-request run is not taken, lint legs, key tests and apptests run")

    def test_version_only_and_docs_keep_working(self):
        fake = Fake([], {})
        rc, kv, sm, err = dispatch(fake, version_only=True, apps={"host": False, "core": False, "ultimate": False})
        self.assertEqual((rc, kv["run_tests"], kv["tested_by"]), (0, "false", ""))
        self.assertEqual(fake.reads, [])                          # T293: no lookup, lint stays
        self.assertEqual(json.loads(kv["lint_groups"])[:3], ["tree", "sdk", "host"])
        rc, kv, sm, err = dispatch(fake, docs_only=True)
        self.assertEqual((rc, json.loads(kv["lint_groups"]), kv["tested_by"]), (0, [], ""))
        self.assertEqual(fake.reads, [])
        print("PASS T325 S1 version-only push (T293: run_tests=false, lint stays, no lookup) and documentation-only push (no lane, no lint) as before")


INTEGRATION_PLAN = dict(branch="integration", scope="full", fundamental=True, apps={"host": False, "core": False, "ultimate": False})


def git(cwd, *a):
    r = subprocess.run(["git", "-C", cwd] + list(a), capture_output=True, text=True, env=dict(
        os.environ, GIT_AUTHOR_NAME="t", GIT_AUTHOR_EMAIL="t@t", GIT_COMMITTER_NAME="t", GIT_COMMITTER_EMAIL="t@t", GIT_CONFIG_GLOBAL="/dev/null", GIT_CONFIG_SYSTEM="/dev/null"))
    assert r.returncode == 0, (a, r.stdout, r.stderr)
    return r.stdout.strip()


def write(cwd, name, text):
    with open(os.path.join(cwd, name), "w") as fh:
        fh.write(text)


class MergeOfTested(unittest.TestCase):
    """T325 D3: a two-branch git fixture; the dispatcher reads HEAD of the fixture (tree_of and merge_parents on it)"""

    @classmethod
    def setUpClass(cls):
        cls.td = tempfile.TemporaryDirectory()
        r = cls.r = cls.td.name
        git(r, "init", "-q", "-b", "main")
        write(r, "a.txt", "".join("line %d\n" % i for i in range(1, 21)))
        git(r, "add", "a.txt")
        git(r, "commit", "-q", "-m", "base")
        git(r, "checkout", "-q", "-b", "one")
        write(r, "a.txt", "".join("line %d\n" % i for i in range(1, 21)).replace("line 2\n", "one 2\n"))
        git(r, "commit", "-q", "-am", "one")
        git(r, "checkout", "-q", "main")
        git(r, "checkout", "-q", "-b", "two")
        write(r, "a.txt", "".join("line %d\n" % i for i in range(1, 21)).replace("line 19\n", "two 19\n"))
        git(r, "commit", "-q", "-am", "two")
        git(r, "branch", "clash", "two")
        git(r, "checkout", "-q", "-b", "merged", "one")            # a clean merge of one and two: different regions of the file
        git(r, "merge", "-q", "--no-ff", "-m", "clean", "two")
        cls.clean = git(r, "rev-parse", "HEAD")
        git(r, "checkout", "-q", "-b", "hand", "one")              # the same merge with one more line written by hand
        git(r, "merge", "-q", "--no-ff", "--no-commit", "two")
        with open(os.path.join(r, "a.txt")) as fh:
            write(r, "a.txt", fh.read() + "by hand\n")
        git(r, "commit", "-q", "-am", "hand")
        cls.hand = git(r, "rev-parse", "HEAD")
        git(r, "checkout", "-q", "-b", "conflict", "one")          # both change line 2: git cannot merge it, the committer resolves
        git(r, "checkout", "-q", "clash")
        write(r, "a.txt", "".join("line %d\n" % i for i in range(1, 21)).replace("line 2\n", "two 2\n"))
        git(r, "commit", "-q", "-am", "clash")
        git(r, "checkout", "-q", "conflict")
        subprocess.run(["git", "-C", r, "merge", "-q", "--no-ff", "clash"], capture_output=True, env=dict(os.environ, GIT_COMMITTER_NAME="t", GIT_COMMITTER_EMAIL="t@t"))
        write(r, "a.txt", "".join("line %d\n" % i for i in range(1, 21)).replace("line 2\n", "resolved 2\n"))
        git(r, "commit", "-q", "-am", "resolved")
        cls.conflict = git(r, "rev-parse", "HEAD")
        cls.tree = lambda c, rev: git(r, "rev-parse", rev + "^{tree}")

    @classmethod
    def tearDownClass(cls):
        cls.td.cleanup()

    def run_at(self, commit, get):
        git(self.r, "checkout", "-q", "--detach", commit)
        with mock.patch.object(D, "tree_of", lambda: git(self.r, "rev-parse", "HEAD^{tree}")), \
                mock.patch.object(D, "merge_parents", lambda root=None, f=D.merge_parents: f(self.r)):
            return dispatch(get, **INTEGRATION_PLAN)

    def parents(self, commit):
        return self.tree(commit + "^1"), self.tree(commit + "^2")

    def test_s2_clean_merge_of_two_tested_trees(self):
        t1, t2 = self.parents(self.clean)
        self.assertNotIn(self.tree(self.clean), (t1, t2))
        fake = Fake([art(11, t1, "2026-12-17T10:00:00Z"), art(12, t2, "2026-12-17T11:00:00Z")], {11: t1, 12: t2})
        rc, kv, sm, err = self.run_at(self.clean, fake)
        self.assertEqual((rc, kv["tested_by"]), (0, "11 12"))
        asserts_nothing_tests(self, kv)
        self.assertEqual(kv["package"], "true")
        self.assertIn("first parent (tree %s): run [11]" % t1[:12], sm)
        self.assertIn("second parent (tree %s): run [12]" % t2[:12], sm)
        self.assertIn("clean merge", sm)
        self.assertIn("takes the result of run(s) 11 12 (first parent, second parent)", err)
        print("PASS T325 S2 clean merge of two tested trees: tested_by=11 12, run_tests=false, lint_groups=[], apptests=false, the summary names runs 11 and 12")

    def test_s3_one_parent_untested(self):
        t1, t2 = self.parents(self.clean)
        fake = Fake([art(11, t1, "2026-12-17T10:00:00Z")], {11: t1})
        rc, kv, sm, err = self.run_at(self.clean, fake)
        self.assertEqual(rc, 0)
        asserts_tests_as_before(self, kv)
        self.assertNotIn("T325", sm)
        self.assertIn("the second parent tree: no run of %s left %s" % (REPO, D.GREEN), err)
        print("PASS T325 S3 clean merge, second parent without a marker: lint, key tests and apptests run as before")

    def test_s3_hand_resolved(self):
        for commit, what, said in ((self.hand, "an extra line by hand", "the merge differs from a clean merge of its parents (resolved by hand)"),
                                   (self.conflict, "a conflict resolved by hand", "merging the parents found conflicts")):
            t1, t2 = self.parents(commit)
            fake = Fake([art(21, t1, "2026-12-17T10:00:00Z"), art(22, t2, "2026-12-17T11:00:00Z")], {21: t1, 22: t2})
            rc, kv, sm, err = self.run_at(commit, fake)
            self.assertEqual(rc, 0, what)
            asserts_tests_as_before(self, kv)
            self.assertNotIn("actions/artifacts?name=%s%s&per_page=100" % (D.GREEN, t1), fake.reads)    # the parents' markers are not even asked for
            self.assertIn(said, err, what)
        print("PASS T325 S3 merge with a line added by hand and merge with a conflict resolved by hand: everything tests as before, no marker of a parent read")

    def test_d6_whole_tree_checks_refuse_the_merge(self):
        # D6: the merge is clean and both parents are tested, but the merged TODO breaks a rule across branches (check_todo) or the children table is off:
        # the result is not taken and the run tests everything, with the reason on stderr and in the summary
        t1, t2 = self.parents(self.clean)
        for bad in ("tools/check_todo.py failed on the merge: TODO.md: T400 twice", "ci/orchestrate.py check failed on the merge: ci/children.txt: child x twice"):
            fake = Fake([art(11, t1, "2026-12-17T10:00:00Z"), art(12, t2, "2026-12-17T11:00:00Z")], {11: t1, 12: t2})
            with mock.patch.object(D, "merge_checks", return_value=bad):
                rc, kv, sm, err = self.run_at(self.clean, fake)
            self.assertEqual(rc, 0)
            asserts_tests_as_before(self, kv)
            self.assertIn(bad, err)
            self.assertIn("T325 D6: this is a clean merge of two tested trees, but its result is not taken, everything is tested: " + bad, sm)
        print("PASS T325 D6 clean merge of two tested trees whose whole-tree check fails (check_todo, orchestrate check): the result is not taken, all tests run, reason on stderr and in the summary")

    def test_d6_merge_checks_run_the_two_checks(self):
        self.assertEqual(D.merge_checks(), "")         # this checkout passes both
        calls = []

        def fake_run(cmd, **kw):
            calls.append(cmd[-2:] if cmd[-1] == "check" else cmd[-1:])
            return subprocess.CompletedProcess(cmd, 1 if "check_todo.py" in cmd[-1] else 0, "", "TODO.md: T400 twice\n")
        with mock.patch.object(D.subprocess, "run", fake_run):
            self.assertEqual(D.merge_checks(), "tools/check_todo.py failed on the merge: TODO.md: T400 twice")
        self.assertEqual(calls, [["tools/check_todo.py"]])
        print("PASS T325 D6 merge_checks: passes on this checkout; a failing check_todo is named and stops before the second check")

    def test_not_a_merge(self):
        git(self.r, "checkout", "-q", "--detach", "one")
        self.assertEqual(D.merge_parents(self.r)[2], "HEAD is not a merge of two parents")
        print("PASS T325 S3 a commit that is no merge: merge_parents says so")


class MarkerOfTheGreenJob(unittest.TestCase):
    """S4: the script of the step `The marker` in matrix.yml, and the condition of the job green"""

    @classmethod
    def setUpClass(cls):
        with open(os.path.join(HERE, "..", ".github", "workflows", "matrix.yml")) as fh:
            cls.job = yaml.safe_load(fh)["jobs"]["green"]

    def marker(self, inherited):
        step = next(st for st in self.job["steps"] if st.get("name") == "The marker")
        with tempfile.TemporaryDirectory() as td:
            env = dict(os.environ, TREE=TREE, SHA="c" * 40, FUNDAMENTAL="true", APPTESTS="false", BENCHES="false", TIER="none", INHERITED=inherited,
                       RUNNER_TEMP=td, GITHUB_RUN_ID="77", GITHUB_REF_NAME="integration", GITHUB_EVENT_NAME="push")
            r = subprocess.run(["bash", "-e", "-c", step["run"]], env=env, capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stderr)
            with open(os.path.join(td, "green-tree.txt")) as fh:
                return fh.read()

    def test_inherited_line(self):
        text = self.marker("11 12")
        self.assertEqual(text.splitlines()[-1], "inherited 11 12")
        self.assertIn("tree %s\n" % TREE, text)
        self.assertEqual(text.splitlines()[0:3], ["tree " + TREE, "commit " + "c" * 40, "run 77"])
        self.assertNotIn("inherited", self.marker(""))
        # the readers of a marker (ci/base_cor.py green_runs, ci/apptests_cache.py) look at the artifact's name and its run only
        self.assertEqual(dict(l.split(" ", 1) for l in text.splitlines())["inherited"], "11 12")
        print("PASS T325 S4 marker text: a run that took the result of runs 11 and 12 writes the line `inherited 11 12`; a run that tested itself writes none")

    def test_job_waits_for_what_it_vouches_for(self):
        cond = self.job["if"]
        needs = set(self.job["needs"])
        self.assertLessEqual({"dispatch", "lint", "keys", "apptests", "sdk", "host", "core", "emu", "host-emu", "ovtest-emu", "collect", "package"}, needs)
        self.assertIn("!contains(needs.*.result, 'failure')", cond)
        self.assertIn("!contains(needs.*.result, 'cancelled')", cond)
        self.assertIn("needs.dispatch.outputs.package != 'true' || needs.package.result == 'success'", cond)
        self.assertIn("needs.dispatch.outputs.tested_by != '' && needs.lint.result == 'skipped' && needs.keys.result == 'skipped'", cond)
        print("PASS T325 S4 job green: waits for the lanes, emulator jobs, collect and package (no failure, no cancel, package green where made), and also runs on a run that took a result")

    def test_every_test_job_follows_run_tests(self):
        with open(os.path.join(HERE, "..", ".github", "workflows", "matrix.yml")) as fh:
            jobs = yaml.safe_load(fh)["jobs"]
        for name in ("apptests", "sims", "emu", "host-emu", "ovtest-emu"):
            self.assertIn("run_tests != 'false'", jobs[name]["if"], name)
        self.assertIn("tested_by == ''", jobs["keys"]["if"])
        self.assertIn("run_tests != 'false'", jobs["keys"]["if"])
        print("PASS T325 S1 matrix: apptests, sims, emu, host-emu, ovtest-emu and keys carry the run_tests condition the dispatcher turns off")


def cache_zip(files):
    """the artifact apptests-cache as GitHub serves it: a zip holding the .tgz of ci/apptests_cache.py pack"""
    tgz = io.BytesIO()
    with tarfile.open(fileobj=tgz, mode="w:gz") as tf:
        for name, data in files.items():
            ti = tarfile.TarInfo(name)
            ti.size = len(data)
            tf.addfile(ti, io.BytesIO(data))
    z = io.BytesIO()
    with zipfile.ZipFile(z, "w") as zf:
        zf.writestr("apptests-cache.tgz", tgz.getvalue())
    return z.getvalue()


class CacheThroughMarker(unittest.TestCase):
    def test_integration_run_skipped(self):
        now = datetime.datetime.now(datetime.timezone.utc)
        at = lambda h: (now - datetime.timedelta(hours=h)).strftime("%Y-%m-%dT%H:%M:%SZ")   # noqa: E731
        # integration run 500 (newest) took its tree's result from branch run 400 (D6): no apptests-cache of its own. The fork's run 410 left a newer marker of
        # the same tree and a cache: never taken. Integration run 300 (older) kept a cache of its own: not taken, 500's tree is newer.
        integ = [{"id": 300, "head_sha": "c" * 40, "created_at": at(30), "head_commit": {"tree_id": OTHER}},
                 {"id": 500, "head_sha": "b" * 40, "created_at": at(1), "head_commit": {"tree_id": TREE}}]
        arts = [art(400, TREE, at(3)), art(500, TREE, at(1)), art(410, TREE, at(2)),
                art(400, TREE, at(3), name=AC.ART), art(410, TREE, at(2), name=AC.ART), art(300, OTHER, at(30), name=AC.ART)]
        fake = Fake(arts, {400: TREE, 410: (TREE, FORK, "integration"), 500: (TREE, REPO, "integration")}, integ)
        zips = {"https://api.example/artifacts/400/zip": cache_zip({"apptests-ok/unit-a": b"from 400", "keytext/k1": b"key"})}
        got = []

        def dl(url):
            got.append(url)
            return zips[url]
        with tempfile.TemporaryDirectory() as td:
            dst = os.path.join(td, "ci-cache")
            os.makedirs(os.path.join(dst, "keytext"))
            with open(os.path.join(dst, "keytext", "k1"), "wb") as fh:
                fh.write(b"own")                                     # the run's own restore stays
            saved = os.environ.get("GITHUB_REPOSITORY")
            os.environ["GITHUB_REPOSITORY"] = REPO
            out = io.StringIO()
            try:
                with contextlib.redirect_stdout(out):
                    rc = AC.fetch(dst, get=fake, dl=dl)
            finally:
                if saved is None:
                    del os.environ["GITHUB_REPOSITORY"]
                else:
                    os.environ["GITHUB_REPOSITORY"] = saved
            self.assertEqual(rc, 0)
            self.assertEqual(got, ["https://api.example/artifacts/400/zip"])
            with open(os.path.join(dst, "apptests-ok", "unit-a"), "rb") as fh:
                self.assertEqual(fh.read(), b"from 400")
            with open(os.path.join(dst, "keytext", "k1"), "rb") as fh:
                self.assertEqual(fh.read(), b"own")
        line = out.getvalue().strip()
        self.assertIn("1 files from run 400 (push of t300-fast-apptests, %s), which tested the tree of integration run 500 (bbbbbbbb) green (T300 D6), 1 already here"
                      % ("%040x" % 400)[:8], line)
        self.assertNotIn("actions/runs/300/artifacts?name=%s&per_page=5" % AC.ART, fake.reads)
        self.assertNotIn("actions/runs/410/artifacts?name=%s&per_page=5" % AC.ART, fake.reads)
        print("PASS T300 D1+D6 cache: integration run 500 kept none (tested by run 400), the fetch took run 400's apptests-cache, not the fork's (%s)" % line)


if __name__ == "__main__":
    unittest.main(verbosity=2)
