#!/usr/bin/env python3
"""T276 S2, S3: the choice of ci/promote.py - take the package over or build - against a fake of the runs API (no network, an injected clock).
main: the integration run of the same tree; none, a red one, one whose package expired = build with the reason. tag: the main run of the commit, waited for."""
import os
import sys
import unittest
import urllib.parse

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import promote as PR  # noqa: E402

T1, T2 = "t" * 40, "u" * 40


class Fake:
    """get(path): the pieces of GitHub's actions API the choice reads. runs: list of dicts (id, head_sha, head_branch, status, conclusion, created_at, tree, [arts])"""

    def __init__(self, runs):
        self.runs = runs
        self.reads = []

    def __call__(self, path):
        self.reads.append(path)
        u = urllib.parse.urlparse(path)
        q = {k: v[0] for k, v in urllib.parse.parse_qs(u.query).items()}
        if u.path == "actions/workflows/pipeline.yml/runs":
            out = [r for r in self.runs
                   if all(str(r.get({"branch": "head_branch"}.get(k, k), "")) == v for k, v in q.items() if k in ("branch", "head_sha", "event", "status"))]
            return {"workflow_runs": [{k: r[k] for k in ("id", "head_sha", "head_branch", "event", "status", "conclusion", "created_at")} | {"head_commit": {"tree_id": r["tree"]}} for r in out]}
        if u.path.startswith("actions/runs/") and u.path.endswith("/artifacts"):
            r = [r for r in self.runs if r["id"] == int(u.path.split("/")[2])][0]
            return {"artifacts": [{"name": n, "expired": e} for n, e in r.get("arts", {}).items()]}
        if u.path.startswith("actions/runs/") and u.path.endswith("/jobs"):
            r = [r for r in self.runs if r["id"] == int(u.path.split("/")[2])][0]
            return {"jobs": r.get("jobs", []) if q.get("page") == "1" else []}
        raise AssertionError(path)


def run(i, branch="integration", status="completed", conclusion="success", tree=T1, arts=None, sha=None, created=None):
    return {"id": i, "head_sha": sha or ("%040x" % i), "head_branch": branch, "event": "push", "status": status, "conclusion": conclusion, "tree": tree,
            "created_at": created or "2026-11-30T10:%02d:00Z" % (i % 60), "arts": {"package": False, "update": False} if arts is None else arts}


class Clock:
    def __init__(self, on_sleep=None):
        self.t, self.on_sleep, self.slept = 0, on_sleep, 0

    def now(self):
        return self.t

    def sleep(self, s):
        self.t += s
        self.slept += 1
        if self.on_sleep:
            self.on_sleep(self.slept)


class MainChoice(unittest.TestCase):
    def find(self, runs, tree=T1):
        return PR.find("main", PR.Gh(Fake(runs)), tree, "m" * 40)

    def test_an_integration_run_of_the_tree_still_going_is_waited_for(self):    # S2: main merged before integration finished
        runs = [run(5, status="in_progress", conclusion=None, arts={})]

        def finish(n):
            if n == 2:
                runs[0].update(status="completed", conclusion="success", arts={"package": False, "update": False})
        c = Clock(finish)
        d = PR.find("main", PR.Gh(Fake(runs)), T1, "m" * 40, c.sleep, c.now)
        self.assertEqual((d["promote"], d["from_run"], c.slept), (True, 5, 2))

    def test_a_run_only_its_keeper_holds_is_over(self):                         # T278 D3: the Hetzner keeper keeps the run going up to an hour
        for concl, want in (("success", True), ("failure", False)):
            r = run(5, status="in_progress", conclusion=None, arts={"package": False, "update": False})
            r["jobs"] = [{"name": PR.FINAL_JOB, "status": "completed", "conclusion": concl}, {"name": "Vivado server", "status": "in_progress"}]
            d = PR.find("main", PR.Gh(Fake([r])), T1, "m" * 40, lambda s: self.fail("waited"), lambda: 0.0)
            self.assertEqual(d["promote"], want)

    def test_a_short_api_outage_is_retried(self):
        fails = [2]

        def get(path):
            if fails[0]:
                fails[0] -= 1
                raise OSError("502")
            return Fake([run(5, arts={"package": False, "update": False})])(path)
        c = Clock()
        d = PR.find("main", PR.Gh(get), T1, "m" * 40, c.sleep, c.now)
        self.assertEqual((d["promote"], c.slept), (True, 2))

    def test_same_tree_green_with_artifacts_is_taken_newest_first(self):         # S2
        d = self.find([run(1), run(2), run(3, tree=T2)])
        self.assertEqual((d["promote"], d["from_run"]), (True, 2))
        self.assertIn("PROMOTE: main takes over the package of the integration run 2", d["line"])

    def test_no_run_of_the_tree_builds_with_the_reason(self):                    # S3
        d = self.find([run(1, tree=T2), run(2, branch="feature")])
        self.assertFalse(d["promote"])
        self.assertIn("no integration run of the tree", d["reason"])
        self.assertTrue(d["line"].startswith("BUILD: "))

    def test_red_run_and_expired_package_build_with_the_reason(self):            # S3
        d = self.find([run(1, conclusion="failure")])
        self.assertEqual((d["promote"], "was failure" in d["reason"]), (False, True))
        d = self.find([run(1, arts={"package": True, "update": False})])
        self.assertEqual((d["promote"], "expired or not made" in d["reason"]), (False, True))
        d = self.find([run(1, arts={"package": False})])                          # no update artifact either
        self.assertFalse(d["promote"])

    def test_an_older_green_run_of_the_tree_beats_a_newer_red_one(self):
        d = self.find([run(1), run(2, conclusion="failure")])
        self.assertEqual((d["promote"], d["from_run"]), (True, 1))


class TagChoice(unittest.TestCase):
    def find(self, runs, clock=None):
        clock = clock or Clock()
        return PR.find("tag", PR.Gh(Fake(runs)), T1, "m" * 40, clock.sleep, clock.now), clock

    def main_run(self, **kw):
        return run(7, branch="main", sha="m" * 40, **kw)

    def test_a_finished_green_main_run_is_taken(self):                           # S1
        d, c = self.find([self.main_run(), run(8, branch="v0.3.0", sha="m" * 40)])
        self.assertEqual((d["promote"], d["from_run"], c.slept), (True, 7, 0))
        self.assertIn("PROMOTE: the tag stamps the package of the main run 7", d["line"])

    def test_a_run_that_is_still_going_is_waited_for_until_its_artifacts_are_there(self):
        runs = [self.main_run(status="in_progress", conclusion=None, arts={})]

        def finish(n):
            if n == 3:
                runs[0].update(status="completed", conclusion="success", arts={"package": False, "update": False})
        d, c = self.find(runs, Clock(finish))
        self.assertEqual((d["promote"], c.slept), (True, 3))

    def test_the_wait_has_a_limit_and_then_builds(self):
        d, c = self.find([self.main_run(status="in_progress", conclusion=None, arts={})])
        self.assertFalse(d["promote"])
        self.assertIn("did not finish within 70 min", d["reason"])

    def test_no_main_run_within_three_minutes_builds(self):                      # S3
        d, c = self.find([run(8, branch="v0.3.0", sha="m" * 40)])
        self.assertFalse(d["promote"])
        self.assertIn("no run of the pipeline on main", d["reason"])
        self.assertEqual(c.t, PR.APPEAR_S)

    def test_a_red_main_run_stops_the_tag(self):
        with self.assertRaises(PR.Stop):
            self.find([self.main_run(conclusion="failure")])

    def test_a_green_main_run_without_artifacts_builds(self):
        d, c = self.find([self.main_run(arts={"package": True, "update": True})])
        self.assertFalse(d["promote"])
        self.assertIn("kept no package", d["reason"])


class Dispatch(unittest.TestCase):
    """--promote yes: no lane, no lint, no test, no bitstream, no package, no update (the job promote does the run's work); the work order is empty and needs no key"""

    def test_promote_run_starts_nothing(self):
        import json
        import subprocess
        import tempfile
        tmp = tempfile.mkdtemp()
        plan = os.path.join(tmp, "plan.json")
        json.dump({"version": 1, "scope": "full", "branch": "main", "changed": 5, "base": {"commit": "abc"}, "universe": {}}, open(plan, "w"))
        r = subprocess.run([sys.executable, os.path.join(HERE, "dispatch.py"), plan, "--tier", "0", "--update", "yes", "--promote", "yes"], capture_output=True, text=True,
                           env={"PATH": os.environ["PATH"]})
        self.assertEqual(r.returncode, 0, r.stderr)
        out = dict(l.split("=", 1) for l in r.stdout.splitlines())
        for k in ("cores", "lint_groups", "lane_targets", "cor_legs", "order_targets", "sim_owners", "from_base"):
            self.assertEqual(out[k], "[]", k)
        for k in ("sdk", "host", "package", "host_bits", "update", "apptests"):
            self.assertEqual(out[k], "false", k)
        self.assertEqual(out["promote"], "true")
        wo, names, gho = (os.path.join(tmp, n) for n in ("wo.json", "entry-names.txt", "out"))
        env = {"PATH": os.environ["PATH"], "PROMOTE": "true", "PLAN_JSON_FILE": plan, "WORK_ORDER_OUT": wo, "ENTRY_NAMES_OUT": names, "GITHUB_OUTPUT": gho,
               "ORDER_SHA": "a" * 40, "ORDER_KEYS": "/nonexistent", "ORDER_IMPORTS": "/nonexistent", "MC_BUILDS_REPO": "o/b", "BUILDS_API": "http://127.0.0.1:1"}
        r = subprocess.run([sys.executable, os.path.join(HERE, "order.py")], env=env, capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertEqual(json.load(open(wo)), {"version": 1, "sha": "a" * 40, "lanes": [], "entries": []})
        self.assertEqual(open(names).read(), "")
        self.assertIn("collect_missing=false", open(gho).read())


if __name__ == "__main__":
    unittest.main()
