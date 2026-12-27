#!/usr/bin/env python3
"""T239.1 D13, S15: ci/order.py on a fake builds repository (ci/fakegh.py): the work order names exactly the needed entries whose bit-<entry> release is missing or a draft,
an application-only run orders nothing, a feature branch's cor child orders only its own entries, and a bad plan or an unreadable release is an error. Unit and happy path."""
import json
import os
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from fakegh import FakeGH  # noqa: E402

K = lambda c: "%016x" % c
NAMES = ["host-" + K(1), "aux-" + K(2), "mono-diag-" + K(3), "mono-second-" + K(4), "mono-third-" + K(5)]


class OrderTest(unittest.TestCase):
    def setUp(self):
        self.gh = FakeGH().start()
        self.tmp = tempfile.mkdtemp()
        self.keys = os.path.join(self.tmp, "keys")
        open(self.keys, "w").write("\n".join(NAMES) + "\n")
        self.imports = os.path.join(self.tmp, "imports")
        open(self.imports, "w").close()
        self.plan = os.path.join(self.tmp, "plan.json")
        json.dump({"version": 1}, open(self.plan, "w"))

    def tearDown(self):
        self.gh.stop()

    def run_order(self, children=None, cors=None, plan=None, expect_rc=0, cores=None, host_bits=False, bits_t100=None, **extra):
        env = {"PATH": os.environ["PATH"], "PLAN_JSON_FILE": plan or self.plan, "WORK_ORDER_OUT": os.path.join(self.tmp, "wo.json"), "GITHUB_OUTPUT": os.path.join(self.tmp, "out"),
               "ORDER_KEYS": self.keys, "ORDER_IMPORTS": self.imports, "MC_BUILDS_REPO": self.gh.repo, "BUILDS_API": self.gh.base, "ORDER_SHA": "a" * 40, "GH_TOKEN": "tok",
               "VIVADO_HOST": "builder", "EVENT": "push", "ORDER_TRUSTED": self.keys, "ORDER_PARITY": os.path.join(self.tmp, "parity.txt"), "RUN_REF": "refs/heads/integration", **extra}
        if children is not None:
            env["CHILDREN"] = json.dumps(children)
        if cores is not None:
            env["CORES"] = json.dumps(cores)
        if bits_t100 is not None:
            env["BITS_T100"] = json.dumps(bits_t100)
        if host_bits:
            env["HOST_BITS"] = "true"
        if cors is not None:
            env["COR_TARGETS"] = json.dumps(cors)
        open(env["GITHUB_OUTPUT"], "w").close()
        r = subprocess.run([sys.executable, os.path.join(HERE, "order.py")], env=env, capture_output=True, text=True)
        self.assertEqual(r.returncode, expect_rc, r.stdout + r.stderr)
        if expect_rc:
            return r
        lines = open(env["GITHUB_OUTPUT"]).read().split()
        self.outputs = dict(l.split("=", 1) for l in lines)
        return json.load(open(env["WORK_ORDER_OUT"])), "missing=" + self.outputs["missing"]

    def test_all_missing_then_some_published(self):
        wo, out = self.run_order(children=["apptests", "package"])
        self.assertEqual(wo["entries"], NAMES)
        self.assertEqual(wo["sha"], "a" * 40)
        self.assertEqual(wo["lanes"], ["host", "large:diag", "large:second", "large:third"])
        self.assertEqual(out, "missing=true")
        for n in NAMES[:3]:
            self.gh.add_release("bit-" + n, {"SHA256SUMS": b"x"})
        self.gh.add_release("bit-" + NAMES[3], {"SHA256SUMS": b"x"}, draft=True)        # a draft is not published
        wo, out = self.run_order(children=["package"])
        self.assertEqual(wo["entries"], NAMES[3:])
        self.assertEqual(wo["lanes"], ["large:second", "large:third"])
        self.assertIn("Bearer tok", self.gh.auth)

    def test_nothing_missing_is_app_only(self):                                          # S15
        for n in NAMES:
            self.gh.add_release("bit-" + n, {"SHA256SUMS": b"x"})
        wo, out = self.run_order(children=["apptests", "images", "package", "update"])
        self.assertEqual((wo["entries"], wo["lanes"], out), ([], [], "missing=false"))
        self.assertEqual(json.load(open(os.path.join(self.tmp, "wo.json")))["version"], 1)

    def test_no_children_orders_nothing(self):
        wo, out = self.run_order(children=[])
        self.assertEqual((wo["entries"], out), ([], "missing=false"))
        self.assertEqual([m for m, p in self.gh.log], [])                                 # nothing was even asked

    def test_cor_branch(self):
        wo, _ = self.run_order(children=["apptests", "images", "cor"], cors=["large:diag", "large:third"])
        self.assertEqual(wo["entries"], [NAMES[2], NAMES[4]])
        self.assertEqual(wo["lanes"], ["large:diag", "large:third"])

    def test_host_target(self):                                                           # T265 P5: host and aux; no core rides with it (T284)
        wo, _ = self.run_order(children=["cor"], cors=["host"])
        self.assertEqual(wo["entries"], [NAMES[0], NAMES[1]])
        self.assertEqual(wo["lanes"], ["host"])
        wo, _ = self.run_order(children=["cor"], cors=["host", "large:diag"])
        self.assertEqual(wo["entries"], [NAMES[0], NAMES[1], NAMES[2]])

    def test_jobs_wait_only_for_missing(self):                                            # T239.5 D28
        kw = dict(children=["cor", "package"], cores=["second", "third"], host_bits=True)
        for n in NAMES:
            self.gh.add_release("bit-" + n, {"SHA256SUMS": b"x"})
        self.run_order(**kw)
        self.assertEqual((self.outputs["host_missing"], self.outputs["bits_missing"]), ("false", "[]"))
        self.gh.releases.pop("bit-" + NAMES[3])                                           # one core missing: only its job
        self.run_order(**kw)
        self.assertEqual((self.outputs["host_missing"], self.outputs["bits_missing"]), ("false", '["second"]'))
        self.gh.releases.pop("bit-" + NAMES[4])                                           # a second core
        self.run_order(**kw)
        self.assertEqual(self.outputs["bits_missing"], '["second","third"]')
        self.gh.releases.pop("bit-" + NAMES[1])                                           # aux missing: the host job waits, the cores' jobs do not fetch aux
        self.run_order(**kw)
        self.assertEqual((self.outputs["host_missing"], self.outputs["bits_missing"]), ("true", '["second","third"]'))
        self.gh.releases.pop("bit-" + NAMES[0])                                           # host entry: no core's job waits for it (T284)
        self.run_order(**kw)
        self.assertEqual(self.outputs["bits_missing"], '["second","third"]')

    def test_the_xc7a100t_is_a_target_of_its_own(self):                                  # T53 D6: entries of their own, a job of their own waits
        big = ["mono-host_100t-" + K(6), "mono-diag_100t-" + K(7)]
        with open(self.keys) as f:
            old = f.read()
        self.assertIn(NAMES[-1], old)
        with open(self.keys, "w") as f:
            f.write(old.replace(NAMES[-1], "%s\n%s\n%s" % (NAMES[-1], *big)))
        wo, _ = self.run_order(children=["cor"], cors=["host", "large:diag", "large:host_100t", "large:diag_100t"], cores=["diag"], host_bits=True, bits_t100=["host_100t", "diag_100t"])
        self.assertEqual(wo["entries"], NAMES[:3] + big)
        self.assertEqual(wo["lanes"], ["host", "large:diag", "large:host_100t", "large:diag_100t"])
        for n in NAMES + big[1:]:
            self.gh.add_release("bit-" + n, {"SHA256SUMS": b"x"})
        wo, _ = self.run_order(children=["cor", "package"], cores=["diag"], host_bits=True, bits_t100=["host_100t", "diag_100t"])
        self.assertEqual((wo["entries"], self.outputs["host_missing"], self.outputs["bits_missing"]), ([big[0]], "false", '["host_100t"]'))

    def test_collect_waits_for_a_missing_import(self):                                    # T239.5 D28: collect fetches the imports too
        kw = dict(children=["cor", "package"], cores=["third"], host_bits=True)
        for n in NAMES:
            self.gh.add_release("bit-" + n, {"SHA256SUMS": b"x"})
        self.run_order(**kw)
        self.assertEqual((self.outputs["missing"], self.outputs["collect_missing"]), ("false", "false"))
        open(self.imports, "w").write("imp-trx64u-0123456789abcdef\n")                 # an import not yet published: only collect waits
        self.run_order(**kw)
        self.assertEqual((self.outputs["missing"], self.outputs["collect_missing"], self.outputs["bits_missing"]), ("false", "true", "[]"))
        self.gh.add_release("bit-imp-trx64u-0123456789abcdef", {"SHA256SUMS": b"x"})
        self.run_order(**kw)
        self.assertEqual(self.outputs["collect_missing"], "false")

    # T278 D12: Vivado on Hetzner
    HZ = {"VIVADO_HOST": "", "HETZNER_READY": "true"}

    def publish(self, *names):
        for n in names:
            self.gh.add_release("bit-" + n, {"SHA256SUMS": b"x"})

    def test_hetzner_nothing_missing_needs_no_secret(self):                               # any branch, while the builder is off and nothing is set up
        self.publish(*NAMES)
        wo, _ = self.run_order(children=["package"], cores=["diag"], host_bits=True, VIVADO_HOST="", RUN_REF="refs/heads/some/topic")
        o = self.outputs
        self.assertEqual((wo["entries"], o["vivado_host"], o["missing"], o["hz_server"], o["hz_publish"], o["hz_lanes"]), ([], "hetzner", "false", "false", "false", "{}"))
        self.assertEqual((o["host_missing"], o["bits_missing"], o["collect_missing"]), ("false", "[]", "false"))

    def test_hetzner_builds_what_is_missing(self):                                        # S1, S9
        self.publish(NAMES[0], NAMES[3], NAMES[4])
        wo, _ = self.run_order(children=["package"], cores=["diag"], host_bits=True, **self.HZ)
        o = self.outputs
        self.assertEqual((wo["entries"], wo["lanes"], o["missing"], o["hz_server"], o["hz_publish"]), ([], [], "true", "true", "true"))
        self.assertEqual(json.loads(o["hz_lanes"]), {"host": [NAMES[1]], "large:diag": [NAMES[2]]})
        self.assertEqual((json.loads(o["hz_entries"]), o["hz_imports"]), ([NAMES[1], NAMES[2]], "[]"))
        self.assertEqual((o["host_missing"], o["bits_missing"], o["collect_missing"]), ("false", "[]", "false"))      # nobody waits for the builder

    def test_hetzner_imports_need_no_server(self):
        self.publish(*NAMES)
        imp = "imp-trx64u-0123456789abcdef"
        open(self.imports, "w").write(imp + "\n")
        self.run_order(children=["package"], VIVADO_HOST="hetzner", HETZNER_READY="true")
        o = self.outputs
        self.assertEqual((o["missing"], o["hz_server"], o["hz_publish"], o["hz_lanes"], json.loads(o["hz_imports"])), ("true", "false", "true", "{}", [imp]))
        self.run_order(children=["cor"], cors=["large:diag"], VIVADO_HOST="hetzner")      # a run that makes no package fetches no import
        self.assertEqual((self.outputs["hz_publish"], self.outputs["hz_imports"]), ("false", "[]"))

    def test_hetzner_not_set_up_is_red_with_what_to_do(self):                             # T278 D14
        for v in ("", "false"):
            r = self.run_order(children=["package"], expect_rc=1, VIVADO_HOST="", HETZNER_READY=v)
            for t in ("HETZNER_READY=true", "environment hetzner", "HCLOUD_TOKEN", "EPH_APP_KEY", NAMES[0]):
                self.assertIn(t, r.stderr)
            self.assertEqual(len(r.stderr.strip().splitlines()), 1)

    def test_hetzner_takes_only_the_refs_of_the_environment(self):                        # T278 D14
        for ref in ("heads/main", "heads/integration", "heads/release/0.4", "heads/hw/x", "tags/v0.4.0"):
            self.run_order(children=["package"], RUN_REF="refs/" + ref, **self.HZ)
            self.assertEqual(self.outputs["hz_server"], "true", ref)
        for ref, name in (("heads/t278-hetzner", "t278-hetzner"), ("heads/fix/a b", "fix-a-b"), ("heads/hw/a/b", "hw-a-b"), ("heads/mainline", "mainline"), ("heads/hw", "hw"), ("tags/x", "x")):
            r = self.run_order(children=["package"], expect_rc=1, RUN_REF="refs/" + ref, **self.HZ)
            self.assertIn("push this as hw/%s (" % name, r.stderr)
            self.assertEqual(len(r.stderr.strip().splitlines()), 1)
        self.publish(*NAMES)                                                              # the parity build and an import need the environment too
        open(os.path.join(self.tmp, "parity.txt"), "w").write("%s %s\n" % ("a" * 40, NAMES[0]))
        self.run_order(children=["package"], expect_rc=1, RUN_REF="refs/heads/topic", **self.HZ)

    def test_hetzner_key_drift(self):                                                     # Q9 b
        t = os.path.join(self.tmp, "trusted")
        open(t, "w").write("\n".join(NAMES[:4]) + "\n")
        r = self.run_order(children=["package"], expect_rc=1, ORDER_TRUSTED=t, KEYCODE_REF="main", **self.HZ)
        self.assertIn(NAMES[4], r.stderr)
        self.assertIn("the branch main", r.stderr)
        self.publish(NAMES[4])                                                            # only what would be built has to be named by the trusted key code
        self.run_order(children=["package"], ORDER_TRUSTED=t, **self.HZ)

    def test_a_forks_pull_request_builds_nothing(self):                                   # S12
        wo, _ = self.run_order(children=["package"], cores=["diag"], VIVADO_HOST="", EVENT="pull_request")
        o = self.outputs
        self.assertEqual((wo["entries"], o["vivado_host"], o["missing"], o["hz_server"], o["hz_publish"], o["bits_missing"]), ([], "none", "false", "false", "false", "[]"))

    def test_parity_takes_a_server_and_publishes_nothing(self):                           # S5
        self.publish(*NAMES)
        open(os.path.join(self.tmp, "parity.txt"), "w").write("%s %s\n" % ("a" * 40, NAMES[0]))
        self.run_order(children=["package"], **self.HZ)
        o = self.outputs
        self.assertEqual((o["missing"], o["hz_server"], o["hz_publish"], o["hz_lanes"]), ("true", "true", "false", "{}"))

    def test_unknown_host_is_an_error(self):
        self.run_order(children=["package"], expect_rc=1, VIVADO_HOST="hetzner2")

    def test_unknown_children_order_everything(self):
        wo, _ = self.run_order()
        self.assertEqual(wo["entries"], NAMES)

    def test_bad_plan_and_unreadable_release(self):
        bad = os.path.join(self.tmp, "bad.json")
        open(bad, "w").write("{}")
        self.run_order(children=["package"], plan=bad, expect_rc=1)
        self.gh.releases = None                                                          # the fake answers 500 for this
        self.run_order(children=["package"], expect_rc=1)


if __name__ == "__main__":
    unittest.main(verbosity=1)
