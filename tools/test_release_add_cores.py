#!/usr/bin/env python3
"""T512 S5: tools/release_add_cores.py writes <id>.source beside every registry core, in the form F5 writes itself, and never beside a file that is not the catalog's.
Made-up catalog and files; no network (get and notice_of are replaced).   python3 -I tools/test_release_add_cores.py"""
import hashlib
import os
import re
import sys
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import release_add_cores as R  # noqa: E402


def entry(cid, body, version="1.0.0"):
    return {"id": cid, "version": version, "state": "experimental", "size": len(body), "sha256": hashlib.sha256(body).hexdigest(),
            "url": "https://github.com/o/r/releases/download/%s-v%s/%s.cor" % (cid, version, cid), "repository": "o/r"}


class RecordTest(unittest.TestCase):
    def setUp(self):
        self.files = {"a": b"core a bytes", "b": b"core b bytes"}
        self.cat = {"t50": {k: entry(k, v) for k, v in self.files.items()}, "t100": {}}
        self.old = (R.get, R.notice_of)
        R.get = lambda url: next(v for k, v in self.files.items() if "/%s-v" % k in url and url.endswith("/%s.cor" % k))
        R.notice_of = lambda cid, e: None

    def tearDown(self):
        R.get, R.notice_of = self.old

    def test_a_record_beside_every_core_in_the_form_f5_writes(self):
        new = R.cores_of(self.cat, ["a", "b"])
        self.assertEqual(sorted(new), ["a.cor", "a.source", "b.cor", "b.source"])
        self.assertEqual(new["a.source"], b"url=https://github.com/trx64-mc/registry\nname=trx64-mc/registry\n")

    def test_a_core_of_both_fpgas_has_two_files_and_one_record(self):
        # T53 D6: boards.t50 gives <id>.cor, boards.t100 <id>_100T.cor; a core one board has no file for is said
        import contextlib
        import io
        self.files["a_t100"] = b"core a for the big one"
        self.cat["t100"]["a"] = dict(entry("a_t100", self.files["a_t100"]), id="a")
        o = io.StringIO()
        with contextlib.redirect_stdout(o):
            new = R.cores_of(self.cat, ["a", "b"])
        self.assertEqual(sorted(new), ["a.cor", "a.source", "a_100T.cor", "b.cor", "b.source"])
        self.assertEqual(new["a_100T.cor"], self.files["a_t100"])
        self.assertIn("b          no file for the XC7A100T", o.getvalue())
        with self.assertRaises(SystemExit):
            R.check_records(dict(new, **{"a_100T.cor": b"another file"}), self.cat)
        with self.assertRaises(SystemExit):
            R.cores_of(self.cat, ["c"])                                # in no board

    def test_the_form_is_the_one_of_the_host(self):
        with open(os.path.join(ROOT, "host/app/lib/regclient.h"), encoding="utf-8") as f:
            h = f.read()
        with open(os.path.join(ROOT, "apps/registry/src/regclient.cc"), encoding="utf-8") as f:
            c = f.read()
        self.assertEqual(re.search(r'#define RC_OFFICIAL_URL "([^"]+)"', h).group(1), R.REGISTRY_URL)
        self.assertIn('"url=%s\\nname=%s\\n"', c)                      # what act() and link_step() write
        self.assertEqual(R.REGISTRY_NAME, R.REGISTRY_URL.split("github.com/")[1])        # rc_source_url: owner/repository

    def test_no_record_for_a_file_that_is_not_the_catalogs(self):
        good = self.files["a"]
        self.files["a"] = b"another file"
        with self.assertRaises(SystemExit):
            R.cores_of(self.cat, ["a"])
        files = {"a.cor": b"another file", "a.source": R.source_record()}
        with self.assertRaises(SystemExit):
            R.check_records(files, self.cat)                          # the record beside a file of the wrong bytes
        with self.assertRaises(SystemExit):
            R.check_records({"a.source": R.source_record()}, self.cat)    # the record without its core
        R.check_records({"a.cor": good, "a.source": R.source_record()}, self.cat)


if __name__ == "__main__":
    unittest.main()
