#!/usr/bin/env python3
"""T300 S6 (D6): a tree tested green is not tested again - the dispatcher's decision against a fake of GitHub's artifacts API (no network). Happy path:
a run of this repository and of the same tree left green-tree-<tree> (beside a marker whose run has another tree, which is not taken) = no lint leg, no key
tests, no apptests, tested_by names the run and the summary links it; no such artifact, or one left only by a fork's pull-request run = everything as before.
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
    actions/workflows/pipeline.yml/runs; arts: artifacts (art()), runs: id -> tree or (tree, head repository, branch), integ: the integration runs"""

    def __init__(self, arts, runs, integ=()):
        self.arts, self.runs, self.integ, self.reads = arts, runs, list(integ), []

    def run(self, i):
        v = self.runs[i]
        tree, repo, branch = v if isinstance(v, tuple) else (v, REPO, "t300-fast-apptests")
        return {"id": i, "html_url": "https://github.com/o/r/actions/runs/%d" % i, "event": "push", "head_branch": branch, "head_sha": "%040x" % i,
                "head_commit": {"tree_id": tree}, "head_repository": {"full_name": repo}}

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


def dispatch(get):
    """ci/dispatch.py main over a feature-branch plan that changes the host app, in repository REPO: (outputs, summary)"""
    plan = {"version": 1, "branch": "t300-fast-apptests", "scope": "branch", "changed": 1, "docs_only": False, "host": False, "aux": False, "tests": False,
            "all": False, "dfx": [], "large": [], "sims": [], "apps": {"host": True, "core": False, "ultimate": False},
            "lanes": {"host": False, "dfx": [], "large": []}, "base": {"commit": "a" * 40, "source": "test"}}
    with tempfile.TemporaryDirectory() as td:
        p, sm = os.path.join(td, "plan.json"), os.path.join(td, "summary.md")
        with open(p, "w") as fh:
            json.dump(plan, fh)
        env = {k: os.environ.pop(k) for k in ("CI_BASE_COR", "CI_TESTS", "GITHUB_STEP_SUMMARY", "GITHUB_REPOSITORY") if k in os.environ}
        os.environ["GITHUB_STEP_SUMMARY"], os.environ["GITHUB_REPOSITORY"] = sm, REPO
        out, err = io.StringIO(), io.StringIO()
        try:
            with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
                rc = D.main([p, "--tier", "0"], get=get)
        finally:
            del os.environ["GITHUB_STEP_SUMMARY"], os.environ["GITHUB_REPOSITORY"]
            os.environ.update(env)
        kv = dict(l.split("=", 1) for l in out.getvalue().splitlines() if "=" in l)
        with open(sm) as fh:
            return rc, kv, fh.read(), err.getvalue()


class GreenTree(unittest.TestCase):
    def test_tree(self):
        self.assertRegex(TREE, "^[0-9a-f]{40}$")

    def test_found(self):
        fake = Fake([art(901, TREE, "2026-12-13T10:00:00Z"), art(905, TREE, "2026-12-13T11:00:00Z")], {901: TREE, 905: OTHER})
        rc, kv, sm, err = dispatch(fake)
        self.assertEqual(rc, 0)
        self.assertEqual(kv["tested_by"], "901")                 # 905 is newer, but its run has another tree
        self.assertEqual(kv["tree"], TREE)
        self.assertEqual(json.loads(kv["lint_groups"]), [])
        self.assertEqual(kv["apptests"], "false")
        self.assertEqual(kv["run_tests"], "true")                 # the lanes' own test steps run as before
        self.assertIn("vc20", json.loads(kv["cores"]))            # the lanes are planned as before
        self.assertIn("tested green by run [901](https://github.com/o/r/actions/runs/901)", sm)
        self.assertIn("| tree checks, key tests | ⚪ | ⚪ |", sm)
        self.assertIn("was tested green by run 901", err)
        self.assertEqual(fake.reads[0], "actions/artifacts?name=%s%s&per_page=20" % (D.GREEN, TREE))
        print("PASS T300 S6 found: tested_by=901, lint_groups=[], apptests=false, summary links run 901")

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
