#!/usr/bin/env python3
"""T300 S6 (D6): a tree tested green is not tested again - the dispatcher's decision against a fake of GitHub's artifacts API (no network). Happy path:
a run of the same tree left green-tree-<tree> (beside a marker whose run has another tree, which is not taken) = no lint leg, no key tests, no apptests,
tested_by names the run and the summary links it; no such artifact = everything as before.

  python3 -I ci/test_dispatch_green.py
"""
import contextlib
import io
import json
import os
import sys
import tempfile
import unittest
import urllib.parse

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import dispatch as D  # noqa: E402

TREE = D.tree_of()
OTHER = "f" * 40


class Fake:
    """get(path) below /repos/<repo>/: actions/artifacts?name=... and actions/runs/<id>; runs: id -> tree"""

    def __init__(self, arts, runs):
        self.arts, self.runs, self.reads = arts, runs, []

    def __call__(self, path):
        self.reads.append(path)
        u = urllib.parse.urlparse(path)
        q = {k: v[0] for k, v in urllib.parse.parse_qs(u.query).items()}
        if u.path == "actions/artifacts":
            return {"artifacts": [a for a in self.arts if a["name"] == q.get("name")]}
        if u.path.startswith("actions/runs/"):
            i = int(u.path.split("/")[2])
            return {"id": i, "html_url": "https://github.com/o/r/actions/runs/%d" % i, "event": "push", "head_branch": "t300-fast-apptests",
                    "head_sha": "%040x" % i, "head_commit": {"tree_id": self.runs[i]}}
        raise AssertionError(path)


def art(run_id, tree, created, expired=False):
    return {"name": D.GREEN + tree, "expired": expired, "created_at": created, "workflow_run": {"id": run_id}}


def dispatch(get):
    """ci/dispatch.py main over a feature-branch plan that changes the host app: (outputs, summary)"""
    plan = {"version": 1, "branch": "t300-fast-apptests", "scope": "branch", "changed": 1, "docs_only": False, "host": False, "aux": False, "tests": False,
            "all": False, "dfx": [], "large": [], "sims": [], "apps": {"host": True, "core": False, "ultimate": False},
            "lanes": {"host": False, "dfx": [], "large": []}, "base": {"commit": "a" * 40, "source": "test"}}
    with tempfile.TemporaryDirectory() as td:
        p, sm = os.path.join(td, "plan.json"), os.path.join(td, "summary.md")
        with open(p, "w") as fh:
            json.dump(plan, fh)
        env = {k: os.environ.pop(k) for k in ("CI_BASE_COR", "CI_TESTS", "GITHUB_STEP_SUMMARY") if k in os.environ}
        os.environ["GITHUB_STEP_SUMMARY"] = sm
        out, err = io.StringIO(), io.StringIO()
        try:
            with contextlib.redirect_stdout(out), contextlib.redirect_stderr(err):
                rc = D.main([p, "--tier", "0"], get=get)
        finally:
            del os.environ["GITHUB_STEP_SUMMARY"]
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


if __name__ == "__main__":
    unittest.main(verbosity=2)
