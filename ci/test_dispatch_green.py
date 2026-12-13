#!/usr/bin/env python3
"""T300 S6 (D6): a tree tested green is not tested again - the dispatcher's decision against a fake of GitHub's artifacts API (no network). Happy path:
a push of this repository's pipeline.yml with the same tree left green-tree-<tree> (beside markers whose run has another tree, was a pull request, ran another
workflow or is this run, none of which is taken) = no lint leg, no key tests, no apptests, tested_by names the run and the summary links it; no such artifact,
or one left only by a fork's pull-request run = everything as before.
§5.7: the marker says what its run did. Integration (full scope, fundamental) takes a branch run's marker without benches: lint and the key tests do not run,
the apptests job does and fetches that run's cache first; a marker of a run that ran the benches: no apptests job.
D1 with D6: an integration run that took its tree's result from a branch run kept no apptests-cache; the fetch takes the branch run's (ci/apptests_cache.py).

  python3 -I ci/test_dispatch_green.py
"""
import contextlib
import datetime
import io
import json
import os
import sys
import tarfile
import tempfile
import unittest
import urllib.parse
import zipfile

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
    """the artifact green-tree-<tree> as GitHub serves it: a zip holding green-tree.txt (matrix.yml job green)"""
    z = io.BytesIO()
    with zipfile.ZipFile(z, "w") as zf:
        zf.writestr("green-tree.txt", "".join("%s %s\n" % kv for kv in fields.items()))
    return z.getvalue()


BRANCH_RUN = dict(fundamental="false", apptests="true", benches="false")     # a branch run: apptests job, no fundamental file, so no benches
FULL_RUN = dict(fundamental="true", apptests="true", benches="true")         # a run with the apptests job and the render and file benches
ME = 999                                                                     # GITHUB_RUN_ID of the run under test


def markers(**by_run):
    """dl(url) of the marker artifacts: run id -> the fields of its green-tree.txt"""
    zips = {"https://api.example/artifacts/%d/zip" % int(k[1:]): marker_zip(**v) for k, v in by_run.items()}
    return lambda url: zips[url]


def dispatch(get, dl=None, **plan_over):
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
        env = {k: os.environ.pop(k) for k in ("CI_BASE_COR", "CI_TESTS", "GITHUB_STEP_SUMMARY", "GITHUB_REPOSITORY", "GITHUB_RUN_ID") if k in os.environ}
        os.environ["GITHUB_STEP_SUMMARY"], os.environ["GITHUB_REPOSITORY"], os.environ["GITHUB_RUN_ID"] = sm, REPO, str(ME)
        out, err = io.StringIO(), io.StringIO()
        try:
            with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
                rc = D.main([p, "--tier", "0"], get=get, dl=dl)
        finally:
            del os.environ["GITHUB_STEP_SUMMARY"], os.environ["GITHUB_REPOSITORY"], os.environ["GITHUB_RUN_ID"]
            os.environ.update(env)
        kv = dict(l.split("=", 1) for l in out.getvalue().splitlines() if "=" in l)
        with open(sm) as fh:
            return rc, kv, fh.read(), err.getvalue()


class GreenTree(unittest.TestCase):
    def test_tree(self):
        self.assertRegex(TREE, "^[0-9a-f]{40}$")

    def test_found(self):
        # newer than 901, all of this tree, none taken: 905's run has another tree, 906 was a pull request, 907 ran another workflow, ME is this run
        fake = Fake([art(901, TREE, "2026-12-13T10:00:00Z"), art(905, TREE, "2026-12-13T11:00:00Z"), art(906, TREE, "2026-12-13T11:10:00Z"),
                     art(907, TREE, "2026-12-13T11:20:00Z"), art(ME, TREE, "2026-12-13T11:30:00Z")],
                    {901: TREE, 905: OTHER, 906: {"tree": TREE, "event": "pull_request"}, 907: {"tree": TREE, "path": ".github/workflows/nightly.yml@refs/heads/main"}})
        rc, kv, sm, err = dispatch(fake, markers(r901=BRANCH_RUN))
        self.assertEqual(rc, 0)
        self.assertEqual(kv["tested_by"], "901")
        self.assertNotIn("actions/runs/%d" % ME, fake.reads)      # this run's own marker is not even read ("Re-run all jobs" tests again)
        self.assertEqual(kv["tree"], TREE)
        self.assertEqual(json.loads(kv["lint_groups"]), [])
        self.assertEqual(kv["apptests"], "false")
        self.assertEqual(kv["run_tests"], "true")                 # the lanes' own test steps run as before
        self.assertIn("vc20", json.loads(kv["cores"]))            # the lanes are planned as before
        self.assertIn("tested green by run [901](https://github.com/o/r/actions/runs/901)", sm)
        self.assertIn("| tree checks, key tests | ⚪ | ⚪ |", sm)
        self.assertIn("was tested green by run 901", err)
        self.assertEqual(fake.reads[0], "actions/artifacts?name=%s%s&per_page=100" % (D.GREEN, TREE))
        print("PASS T300 S6 found: tested_by=901, lint_groups=[], apptests=false, summary links run 901 (newer markers of a pull request, another workflow,"
              " another tree and this run not taken)")

    def test_not_found(self):
        fake = Fake([art(902, OTHER, "2026-12-13T10:00:00Z")], {902: OTHER})
        rc, kv, sm, err = dispatch(fake)
        self.assertEqual(rc, 0)
        self.assertEqual(kv["tested_by"], "")
        self.assertEqual(json.loads(kv["lint_groups"])[:3], ["tree", "sdk", "host"])
        self.assertEqual(kv["apptests"], "true")
        self.assertNotIn("T300 D6", sm)
        self.assertIn("| tree checks, key tests | \U0001F7E2 | \U0001F7E2 |", sm)
        self.assertIn("lint, the key tests and the apptests run", err)
        print("PASS T300 S6 not found: lint legs, key tests and apptests as before")

    def test_fork(self):
        fake = Fake([art(903, TREE, "2026-12-13T12:00:00Z")], {903: (TREE, FORK, "integration")})
        rc, kv, sm, err = dispatch(fake)
        self.assertEqual(rc, 0)
        self.assertEqual(kv["tested_by"], "")                     # the fork's run had this tree, but it ran the fork's workflow files
        self.assertEqual(json.loads(kv["lint_groups"])[:3], ["tree", "sdk", "host"])
        self.assertEqual(kv["apptests"], "true")
        self.assertNotIn("T300 D6", sm)
        self.assertIn("no run of %s left %s" % (REPO, D.GREEN), err)
        self.assertIn("actions/runs/903", fake.reads)             # it was read and refused, not missed
        print("PASS T300 S6 fork: a marker of a fork's pull-request run is not taken, lint legs, key tests and apptests run")


class MarkerRecordsWhatItsRunDid(unittest.TestCase):
    """§5.7: integration is full scope (fundamental), so its apptests job runs the render and file benches; a branch run usually does not"""

    def integration(self, marker):
        fake = Fake([art(920, TREE, "2026-12-13T10:00:00Z")] + [art(920, TREE, "2026-12-13T10:00:00Z", name=AC.ART)], {920: TREE})
        rc, kv, sm, err = dispatch(fake, markers(r920=marker), branch="integration", scope="full", fundamental=True, apps={"host": False, "core": False, "ultimate": False})
        self.assertEqual(rc, 0)
        self.assertEqual(kv["tested_by"], "920")
        self.assertEqual(json.loads(kv["lint_groups"]), [])          # lint and the key tests are taken either way
        self.assertEqual(kv["fundamental"], "true")
        return fake, kv, sm, err

    def test_branch_marker_keeps_apptests(self):
        fake, kv, sm, err = self.integration(BRANCH_RUN)
        self.assertEqual(kv["apptests"], "true")
        self.assertIn("The apptests job runs (T300 §5.7): its run ran no render and file benches, and this run's plan is fundamental", sm)
        self.assertIn("lint and the key tests do not run, the apptests run", err)
        # the apptests job (.github/workflows/apptests.yml, input tested_by) fetches run 920's cache first
        zips = {"https://api.example/artifacts/920/zip": cache_zip({"apptests-ok/hostapp": b"suite of 920"})}
        with tempfile.TemporaryDirectory() as td:
            dst = os.path.join(td, "ci-cache")
            out = io.StringIO()
            with contextlib.redirect_stdout(out):
                rc = AC.fetch(dst, get=fake, dl=lambda url: zips[url], first=int(kv["tested_by"]))
            self.assertEqual(rc, 0)
            with open(os.path.join(dst, "apptests-ok", "hostapp"), "rb") as fh:
                self.assertEqual(fh.read(), b"suite of 920")
        line = out.getvalue().strip()
        self.assertEqual(line, "apptests cache: 1 files from run 920, which tested this tree green (T300 D6, §5.7), 0 already here")
        self.assertFalse(any(r.startswith("actions/workflows/") for r in fake.reads))     # no search of the integration runs
        print("PASS T300 §5.7 branch marker: integration keeps the apptests job (no benches on run 920), lint_groups=[], and fetches run 920's cache (%s)" % line)

    def test_full_marker_skips_apptests(self):
        fake, kv, sm, err = self.integration(FULL_RUN)
        self.assertEqual(kv["apptests"], "false")
        self.assertIn("lint, the key tests and the apptests do not run", sm)
        print("PASS T300 §5.7 full marker: integration runs no apptests job (run 920 ran them with the benches), lint_groups=[]")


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
