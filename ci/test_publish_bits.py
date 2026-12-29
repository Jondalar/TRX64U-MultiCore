#!/usr/bin/env python3
"""T278 D6, D12 (S10, S11): ci/publish_bits.py on a fake builds repository: a host, an aux, a large-core and an import entry become releases that ci/fetch_bits.py restores; a
published release is left as it is; an entry that was not built does not stop the others; files that are not the entry's are refused. Unit and happy path."""
import hashlib
import json
import os
import shutil
import subprocess
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import publish_bits as PB  # noqa: E402
import publish_release as pr  # noqa: E402

SHA = "ab" * 20
K = "0123456789abcdef"
HOST, AUX, MONO, IMP = "host-" + K, "aux-" + K, "mono-diag_100t-" + K, "imp-trx64u-" + K


class FakeApi:
    """The calls of publish(): releases by id, drafts, uploads with GitHub's digest."""
    base = "https://fake"

    def __init__(self):
        self.rels, self.n, self.fail = {}, 0, ""

    def call(self, method, path, body=None, data_path=None, tries=3):
        if self.fail and self.fail in path:
            raise pr.PublishError("%s: HTTP 502" % path)
        if method == "GET" and "/releases/tags/" in path:
            tag = path.rsplit("/", 1)[1]
            return next((r for r in self.rels.values() if r["tag_name"] == tag and not r["draft"]), None)
        if method == "GET" and "/releases?" in path:
            return list(self.rels.values())
        if method == "GET" and "/releases/" in path:
            return self.rels[int(path.rsplit("/", 1)[1])]
        if method == "GET":
            return {"default_branch": "main"}
        if method == "POST" and data_path is None:
            self.n += 1
            self.rels[self.n] = dict(body, id=self.n, assets=[], upload_url="https://fake/up/%d/assets{?name,label}" % self.n)
            return self.rels[self.n]
        if method == "POST":
            data = open(data_path, "rb").read()
            a = {"name": path.split("?name=")[1], "digest": "sha256:" + hashlib.sha256(data).hexdigest(), "data": data}
            self.rels[int(path.split("/")[4])]["assets"].append(a)
            return a
        r = int(path.rsplit("/", 1)[1])
        if method == "PATCH":
            self.rels[r].update(body)
            return self.rels[r]
        del self.rels[r]


class PublishBits(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp()
        self.api = FakeApi()
        pr.Api, self.real = (lambda *a: self.api), pr.Api
        self.addCleanup(lambda: setattr(pr, "Api", self.real))
        os.environ["BUILDS_TOKEN"] = "t"
        os.environ["BITS_KEYS"] = os.path.join(self.tmp, "names")
        open(os.environ["BITS_KEYS"], "w").write("\n".join([HOST, AUX, MONO, IMP]) + "\n")
        self.entry(HOST, {"c64_basic.bit": "H", "host.timing.rpt": "r", "host.vivado.log.gz": "z"}, key="host_key", bit="host_sha")
        self.entry(MONO, {"diag_mono_100t.bit": "D", "diag_mono_100t.steps.txt": "s"}, key="mono_key", bit="bit_sha256")
        self.entry(AUX, {"ddr2_test.bit": "a", "hdmi_test.bit": "b", "wns.txt": "ddr2_test 2.9\nhdmi_test none\n", "ddr2_test.timing.rpt": "r"})
        self.entry(IMP, {"trx64u.cor": "C", "trex_crt.u2a": "U"}, plain=True)

    def entry(self, name, files, key=None, bit=None, plain=False, wns="0.061"):
        d = os.path.join(self.tmp, "in", name)
        shutil.rmtree(d, ignore_errors=True)
        os.makedirs(d)
        if not plain:
            files = dict(files, **{"from": SHA[:8] + "\n"})
        for n, t in files.items():
            open(os.path.join(d, n), "w").write(t)
        if key:
            sums = {n: hashlib.sha256(t.encode()).hexdigest() for n, t in files.items()}
            json.dump({key: K, bit: next(sums[n] for n in sums if n.endswith(".bit")), "wns_ns": wns, "files": sums}, open(os.path.join(d, "manifest.json"), "w"))
        if not plain:
            open(os.path.join(d, "DONE"), "w").close()

    def run_it(self, *entries):
        return PB.main(["--dir", os.path.join(self.tmp, "in"), "--sha", SHA, "--entries", json.dumps(entries)])

    def names(self, entry):
        return sorted(a["name"] for r in self.api.rels.values() if r["tag_name"] == "bit-" + entry for a in r["assets"])

    def test_every_kind_in_the_builders_form(self):
        self.assertEqual(self.run_it(HOST, AUX, MONO, IMP), 0)
        self.assertEqual(self.names(HOST), ["SHA256SUMS", "c64_basic.bit", "from", "manifest.json", "reports.tar.gz"])
        self.assertEqual(self.names(MONO), ["SHA256SUMS", "diag_mono_100t.bit", "from", "manifest.json", "reports.tar.gz"])
        self.assertEqual(self.names(AUX), ["SHA256SUMS", "ddr2_test.bit", "from", "hdmi_test.bit", "reports.tar.gz", "wns.txt"])
        self.assertEqual(self.names(IMP), ["SHA256SUMS", "trex_crt.u2a", "trx64u.cor"])
        self.assertTrue(all(r["prerelease"] and not r["draft"] for r in self.api.rels.values()))

    def test_fetch_bits_restores_them(self):                                    # S10: the fetch side, unchanged
        from fakegh import FakeGH
        self.run_it(HOST, AUX, MONO, IMP)
        gh = FakeGH().start()
        self.addCleanup(gh.stop)
        for r in self.api.rels.values():
            gh.add_release(r["tag_name"], {a["name"]: a["data"] for a in r["assets"]})
        cache = os.path.join(self.tmp, "cache")
        r = subprocess.run([sys.executable, os.path.join(HERE, "fetch_bits.py")], capture_output=True, text=True, env={
            "PATH": os.environ["PATH"], "CI_BIT_CACHE": cache, "FETCH_KEYS": os.environ["BITS_KEYS"], "MC_BUILDS_REPO": gh.repo, "BUILDS_API": gh.base})
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)
        self.assertEqual(open(os.path.join(cache, HOST, "host.timing.rpt")).read(), "r")
        self.assertTrue(os.path.isfile(os.path.join(cache, IMP, "trex_crt.u2a")))

    def test_a_published_release_stays(self):                                   # S11
        self.run_it(HOST)
        before = json.dumps(list(self.api.rels), default=str)
        self.entry(HOST, {"c64_basic.bit": "other"}, key="host_key", bit="host_sha")
        self.assertEqual(self.run_it(HOST), 0)
        self.assertEqual(json.dumps(list(self.api.rels), default=str), before)

    def test_a_missing_entry_does_not_stop_the_others(self):
        other = "mono-second-" + K
        open(os.environ["BITS_KEYS"], "a").write(other + "\n")
        with self.assertRaisesRegex(PB.BitsError, "not published: " + other):
            self.run_it(other, HOST)
        self.assertTrue(self.names(HOST))

    def test_an_api_error_of_one_entry_does_not_stop_the_others(self):
        self.api.fail = "bit-" + HOST                                           # GitHub answers no question about this release
        with self.assertRaisesRegex(PB.BitsError, "not published: " + HOST + "$"):
            self.run_it(HOST, AUX, MONO)
        self.assertTrue(self.names(AUX) and self.names(MONO))
        self.assertFalse(self.names(HOST))

    def test_what_is_not_the_entry_is_refused(self):
        d = os.path.join(self.tmp, "in", HOST)
        with self.assertRaises(PB.BitsError):                                   # a name the dispatcher did not give
            self.run_it("host-" + "f" * 16)
        open(os.path.join(d, "c64_basic.bit"), "w").write("changed")
        self.assertRaises(PB.BitsError, self.run_it, HOST)
        self.entry(HOST, {"c64_basic.bit": "H"}, key="host_key", bit="host_sha", wns="-0.010")
        self.assertRaises(PB.BitsError, self.run_it, HOST)
        self.assertEqual(self.api.rels, {})


if __name__ == "__main__":
    unittest.main(verbosity=1)
