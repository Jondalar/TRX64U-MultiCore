#!/usr/bin/env python3
"""T276 P2, S4: a run computes the entry names once. ci/order.py (the dispatcher) writes entry-names.txt = the names ci/keys.sh prints plus the imports'; ci/fetch_bits.py
takes its subsets from that file (FETCH_KEYS); ci/lib.sh named_key reads a key from it (CI_ENTRY_NAMES) and is red for an entry the file lacks. Unit and happy path;
ci/test_keys.sh holds the comparison with the real ci/keys.sh output."""
import os
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
from fakegh import FakeGH  # noqa: E402

K = lambda c: "%016x" % c
NAMES = ["host-" + K(1), "aux-" + K(2), "mono-third-" + K(3), "mono-diag-" + K(4),
         "mono-host_100t-" + K(5), "mono-diag_100t-" + K(6)]          # T53 D6: the XC7A100T's, names of their own
IMPORTS = ["imp-trx64u-" + K(7), "imp-trx64uk-" + K(8)]


class EntryNamesTest(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp()
        self.keys = os.path.join(self.tmp, "keys")
        open(self.keys, "w").write("\n".join(NAMES) + "\n")
        self.imports = os.path.join(self.tmp, "imports")
        open(self.imports, "w").write("\n".join(IMPORTS) + "\n")
        self.out = os.path.join(self.tmp, "entry-names.txt")

    def test_order_writes_the_names_once(self):
        gh = FakeGH().start()
        try:
            plan = os.path.join(self.tmp, "plan.json")
            open(plan, "w").write('{"version": 1}')
            env = {"PATH": os.environ["PATH"], "PLAN_JSON_FILE": plan, "VIVADO_HOST": "builder", "WORK_ORDER_OUT": os.path.join(self.tmp, "wo.json"), "ORDER_KEYS": self.keys, "ORDER_IMPORTS": self.imports,
                   "MC_BUILDS_REPO": gh.repo, "BUILDS_API": gh.base, "ORDER_SHA": "a" * 40, "ENTRY_NAMES_OUT": self.out}
            r = subprocess.run([sys.executable, os.path.join(HERE, "order.py")], env=env, capture_output=True, text=True)
            self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        finally:
            gh.stop()
        self.assertEqual(open(self.out).read().split(), NAMES + IMPORTS)

    def fetch_names(self, target=None):
        env = {"PATH": os.environ["PATH"], "FETCH_KEYS": self.out, "CI_BIT_CACHE": os.path.join(self.tmp, "bit"), "CI_HANDOFF": self.tmp}
        r = subprocess.run([os.path.join(HERE, "fetch_bits.sh"), "--names"] + ([target] if target else []), env=env, capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        return r.stdout.split()

    def test_fetch_takes_its_subsets_from_the_file(self):
        open(self.out, "w").write("\n".join(NAMES + IMPORTS) + "\n")
        self.assertEqual(self.fetch_names(), NAMES + IMPORTS)
        self.assertEqual(self.fetch_names("large:diag"), [NAMES[3]])
        self.assertEqual(self.fetch_names("large:third"), [NAMES[2]])
        self.assertEqual(self.fetch_names("host"), [NAMES[0], NAMES[1]])
        self.assertEqual(self.fetch_names("large:host_100t"), [NAMES[4]])
        self.assertEqual(self.fetch_names("large:diag_100t"), [NAMES[5]])

    def named(self, *args, names=True):
        env = {"PATH": os.environ["PATH"], "HOME": os.environ.get("HOME", "/")}
        if names:
            env["CI_ENTRY_NAMES"] = self.out
        return subprocess.run(["bash", "-c", 'source "$1/ci/lib.sh"; shift; named_key "$@"', "x", ROOT] + list(args), env=env, capture_output=True, text=True)

    def test_named_key(self):
        open(self.out, "w").write("\n".join(NAMES + IMPORTS) + "\n")
        for args, want in (("host", K(1)), ("aux", K(2)), ("mono diag", K(4)), ("mono third", K(3)), ("mono host_100t", K(5)), ("mono diag_100t", K(6))):
            r = self.named(*args.split())
            self.assertEqual((r.returncode, r.stdout.strip()), (0, want), r.stderr)
        for args in (("mono", "nope"), ("core", "diag"), ("bogus",)):          # set but not in the file: red, never a silent compute
            self.assertNotEqual(self.named(*args).returncode, 0)
        self.assertNotEqual(self.named("host", names=False).returncode, 0)     # CI_ENTRY_NAMES unset: the callers compute (named_keys_on is false)


if __name__ == "__main__":
    unittest.main()
