#!/usr/bin/env python3
"""T279 D6: ci/host_dcp.py takes the package host's routed checkpoint only when it is the file the host entry names. A fake of the releases API, no network."""
import hashlib
import json
import os
import shutil
import sys
import tempfile
import unittest

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import host_dcp  # noqa: E402
from fetch_bits import FetchError  # noqa: E402

H = "ab" * 8
DCP = b"routed host" * 100


def sha(b):
    return hashlib.sha256(b).hexdigest()


class FakeApi:
    """release(tag) -> {draft, assets: [{name, digest, browser_download_url}]}; download(url, dest) writes the bytes and returns their SHA-256."""

    def __init__(self):
        self.files = {}
        self.rels = {}

    def add(self, tag, files, draft=False, digests=None):
        assets = []
        for n, b in files.items():
            url = "https://x/%s/%s" % (tag, n)
            self.files[url] = b
            assets.append({"name": n, "digest": "sha256:" + (digests or {}).get(n, sha(b)), "browser_download_url": url})
        self.rels[tag] = {"tag_name": tag, "draft": draft, "assets": assets}

    def release(self, tag):
        if tag not in self.rels:
            raise FetchError("no release %s" % tag)
        return self.rels[tag]

    def download(self, url, dest, limit=0):
        open(dest, "wb").write(self.files[url])
        return sha(self.files[url])


class HostDcp(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.tmp, True)
        self.out = os.path.join(self.tmp, "trx64host_0.3.0_static_routed.dcp")
        self.hman = json.dumps({"host_key": H, "static_sha": sha(DCP)}).encode()
        self.api = FakeApi()
        self.api.add("bit-host-" + H, {"manifest.json": self.hman, "host.bit": b"bit"})
        self.api.add("dcp-host-" + H, {"static_routed.dcp": DCP, "SHA256SUMS": ("%s  static_routed.dcp\n" % sha(DCP)).encode()})
        self.man = {"layers": {"host": {"host_key": H}},
                    "bitstreams": {"entries": {"host-" + H: {"tag": "bit-host-" + H, "assets": {"manifest.json": sha(self.hman)}}}}}

    def test_the_checkpoint_the_host_entry_names_is_written(self):
        self.assertEqual(host_dcp.fetch(self.man, self.out, self.api), (H, sha(DCP)))
        self.assertEqual(open(self.out, "rb").read(), DCP)

    def test_a_checkpoint_of_another_build_is_refused(self):
        other = b"another host" * 100
        self.api.add("dcp-host-" + H, {"static_routed.dcp": other, "SHA256SUMS": ("%s  static_routed.dcp\n" % sha(other)).encode()})
        with self.assertRaisesRegex(FetchError, "is not the checkpoint"):
            host_dcp.fetch(self.man, self.out, self.api)
        self.assertFalse(os.path.exists(self.out))

    def test_no_dcp_release_stops_with_the_reason(self):
        del self.api.rels["dcp-host-" + H]
        with self.assertRaisesRegex(FetchError, "no release dcp-host-"):
            host_dcp.fetch(self.man, self.out, self.api)

    def test_a_host_manifest_the_package_did_not_record_is_refused(self):
        self.man["bitstreams"]["entries"]["host-" + H]["assets"]["manifest.json"] = "0" * 64
        with self.assertRaisesRegex(FetchError, "not the one the package recorded"):
            host_dcp.fetch(self.man, self.out, self.api)

    def test_a_draft_or_an_extra_asset_is_refused(self):
        self.api.rels["dcp-host-" + H]["draft"] = True
        with self.assertRaisesRegex(FetchError, "draft"):
            host_dcp.fetch(self.man, self.out, self.api)
        self.api.add("dcp-host-" + H, {"static_routed.dcp": DCP, "SHA256SUMS": ("%s  static_routed.dcp\n" % sha(DCP)).encode(), "x.bin": b"x"})
        with self.assertRaisesRegex(FetchError, "holds"):
            host_dcp.fetch(self.man, self.out, self.api)

    def test_a_package_without_its_host_entry_is_refused(self):
        with self.assertRaisesRegex(FetchError, "no host key"):
            host_dcp.fetch({"layers": {}}, self.out, self.api)
        del self.man["bitstreams"]["entries"]["host-" + H]
        with self.assertRaisesRegex(FetchError, "no entry host-"):
            host_dcp.fetch(self.man, self.out, self.api)


if __name__ == "__main__":
    unittest.main()
