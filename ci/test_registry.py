#!/usr/bin/env python3
"""T239.4.5 S1-S5, S7, S9: the registry entries of a release (ci/registry_entry.py) and the step that offers them (ci/registry_publish.py). Fixture bundles of synthetic .cor
and .txu files, a fake of the releases API, a throw-away SSH key made by ssh-keygen; no network."""
import base64
import copy
import hashlib
import json
import os
import shutil
import struct
import subprocess
import sys
import tempfile
import threading
import unittest
from http.server import BaseHTTPRequestHandler, HTTPServer

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(os.path.dirname(HERE), "tools"))
import cor_pack as C  # noqa: E402
import registry_entry as R  # noqa: E402
import registry_publish as P  # noqa: E402
import test_cor_pack as TC  # noqa: E402
import txu_pack as T  # noqa: E402
from fetch_bits import Api as RealApi, FetchError  # noqa: E402

HAVE_SSH = shutil.which("ssh-keygen") is not None
if not HAVE_SSH:
    print("SKIP S5: no ssh-keygen in this image (the signature tests and the dry run with a key are skipped)")
needs_ssh = unittest.skipUnless(HAVE_SSH, "SKIP S5: no ssh-keygen in this image")
TAG = "v0.3.3-1a2b3c4d"
IDC100 = 0x03631093


def sha(b):
    return hashlib.sha256(b).hexdigest()


def cor(cid, version, idcode=0x0362C093):
    saved = C.IDCODE_XC7A50T
    C.IDCODE_XC7A50T = idcode      # the SDK's packer knows the 50T only (T239.4.4 P4); the fixture of a 100T .cor needs its check moved
    try:
        return TC.make_large(cid=cid, name=cid.upper(), version=version, bit=TC.full_bit(idcode=idcode, frames=2000 + len(cid)))
    finally:
        C.IDCODE_XC7A50T = saved


def real_manifest(path):
    """What cor_pack.parse says; a 100T file is read with the 50T check moved, as the registry's vendored copy will once T239.4.4 P4 is in."""
    blob = open(path, "rb").read()
    for idc in (0x0362C093, IDC100):
        saved = C.IDCODE_XC7A50T
        C.IDCODE_XC7A50T = idc
        try:
            return C.parse(blob)[0]
        except C.CorError:
            pass
        finally:
            C.IDCODE_XC7A50T = saved
    raise SystemExit("fixture .cor not readable")


class FakeApi:
    def __init__(self):
        self.files, self.rels = {}, {}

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


class Base(unittest.TestCase):
    def setUp(self):
        self.tmp = tempfile.mkdtemp()
        self.addCleanup(shutil.rmtree, self.tmp, True)
        R.cor_manifest = real_manifest
        self.root = os.path.join(self.tmp, "root")           # a stand-in repository: cores/<id>/core.toml and the imports
        os.makedirs(os.path.join(self.root, "release", "imports"))
        open(os.path.join(self.root, "release", "imports", "imp.pin"), "w").write("ID=imp\nCOR_FILE=imp.cor\n")
        for cid, exp in (("alpha", "true"), ("beta", "false"), ("gamma", "true")):
            os.makedirs(os.path.join(self.root, "cores", cid, "mono"))
            open(os.path.join(self.root, "cores", cid, "mono", "core.toml"), "w").write('id = "%s"\nexperimental = %s\n' % (cid, exp))
        self.files = {"alpha.cor": cor("alpha", "0.1.0"), "beta.cor": cor("beta", "1.2.0"), "gamma.cor": cor("gamma", "0.0.1", IDC100),
                      "imp.cor": cor("imp", "0.4.0"),
                      "trx64host_update_0.3.3.txu": T.pack(TC.full_bit(frames=3000), None, "0.3.3", "1a2b3c4d5e6f708")}
        self.rel = os.path.join(self.tmp, "rel")
        os.makedirs(self.rel)
        for n, b in self.files.items():
            open(os.path.join(self.rel, n), "wb").write(b)
        open(os.path.join(self.rel, "INSTALL.md"), "w").write("not an entry\n")
        self.sums()
        self.entries = R.build(self.rel, TAG, "Jondalar/trx64mc-builds", "Jondalar", self.root, say=lambda *_: None, src="Jondalar/TRX64U-MultiCore")

    def sums(self):
        with open(os.path.join(self.rel, "SHA256SUMS"), "w") as f:
            for n in sorted(os.listdir(self.rel)):
                if n != "SHA256SUMS":
                    f.write("%s  %s\n" % (sha(open(os.path.join(self.rel, n), "rb").read()), n))

    def by_id(self, cid):
        return [e for e in self.entries if e["id"] == cid]

    def published(self, **kw):
        """The release as the pre-release made it: the bundle plus registry-entry.json (and its line in SHA256SUMS)."""
        json.dump({"format": 1, "entries": self.entries}, open(os.path.join(self.rel, "registry-entry.json"), "w"), indent=2, sort_keys=True)
        self.sums()
        api = FakeApi()
        api.add(TAG, {n: open(os.path.join(self.rel, n), "rb").read() for n in os.listdir(self.rel)}, **kw)
        return api


class FakeGh:
    def __init__(self, open_pr=False):
        self.calls, self.open_pr = [], open_pr

    def call(self, method, path, body=None):
        self.calls.append((method, path, body))
        if path == "user":
            return {"login": "me"}
        if path == "repos/reg/r":
            return {"default_branch": "main"}
        if path.startswith("repos/reg/r/git/ref/"):
            return {"object": {"sha": "abc"}}
        if method == "GET" and "/pulls?" in path:
            return [{"number": 7, "html_url": "https://pr/7"}] if self.open_pr else []
        if method == "POST" and path.endswith("/pulls"):
            return {"html_url": "https://pr/new"}
        if method == "GET":
            return None if ("contents" in path or "/git/ref/" in path) else {"x": 1}
        return {}


class Entries(Base):
    def test_s1_entry_from_the_release(self):
        e = self.by_id("alpha")[0]
        sums = R.sums_of(self.rel)
        self.assertEqual((e["size"], e["sha256"]), (len(self.files["alpha.cor"]), sums["alpha.cor"]))
        self.assertEqual(e["sha256"], sha(self.files["alpha.cor"]))
        self.assertEqual(e["url"], "https://github.com/Jondalar/trx64mc-builds/releases/download/%s/alpha.cor" % TAG)
        self.assertEqual((e["id"], e["name"], e["version"], e["kind"], e["maintainer"], e["repository"]),
                         ("alpha", "ALPHA", "0.1.0", "core", "Jondalar", "Jondalar/TRX64U-MultiCore"))
        self.assertEqual(self.by_id("alpha")[0]["state"], "experimental")
        self.assertEqual(self.by_id("beta")[0]["state"], "maintained")
        self.assertEqual(R.check(self.entries, self.rel, self.root, builds="Jondalar/trx64mc-builds"), [])
        t = R.toml(self.entries, "alpha")
        self.assertIn('url = "%s"' % e["url"], t)
        self.assertIn("size = %d" % e["size"], t)

    def test_s1_imported_cores_get_no_entry(self):
        self.assertEqual([e for e in self.entries if e["id"] == "imp"], [])
        self.assertEqual(sorted({e["id"] for e in self.entries}), ["alpha", "beta", "gamma", "host-multicore"])

    def test_d10_the_url_is_the_builds_release_and_repository_the_project(self):
        """T239.4.5 D10: url = an asset of the builds repository's release; repository = the project page; check() holds the url to the builds repository."""
        e = self.by_id("alpha")[0]
        self.assertTrue(e["url"].startswith("https://github.com/Jondalar/trx64mc-builds/releases/download/"))
        self.assertEqual(e["repository"], "Jondalar/TRX64U-MultiCore")
        bad = R.check(self.entries, self.rel, self.root, builds="someone/else")
        self.assertTrue(bad and all("is not the release asset" in b for b in bad), bad)

    def test_s2_a_file_that_is_not_the_one_sha256sums_names_gives_no_entry(self):
        with open(os.path.join(self.rel, "alpha.cor"), "ab") as f:
            f.write(b"x")
        with self.assertRaises(SystemExit) as c:
            R.build(self.rel, TAG, "Jondalar/trx64mc-builds", "Jondalar", self.root, say=lambda *_: None, src="Jondalar/TRX64U-MultiCore")
        self.assertIn("is not the file SHA256SUMS names", str(c.exception))

    def test_s3_the_idcode_sets_the_part(self):
        self.assertEqual(self.by_id("alpha")[0]["part"], "t50")
        g = self.by_id("gamma")[0]
        self.assertEqual((g["part"], g["idcode"]), ("t100", "03631093"))
        self.assertIn("[t100]", R.toml(self.entries, "gamma"))

    def test_s3_a_release_with_a_cor_per_part_gives_both_tables(self):
        both = [dict(self.by_id("alpha")[0]), dict(self.by_id("alpha")[0], part="t100", idcode="03631093", sha256="0" * 64, size=5, url="https://github.com/Jondalar/trx64mc-builds/releases/download/%s/alpha100.cor" % TAG)]
        t = R.toml(both, "alpha")
        self.assertLess(t.index("[t50]"), t.index("[t100]"))
        self.assertEqual(t.count("version ="), 2)

    def test_host_entry(self):
        h = self.by_id("host-multicore")[0]
        self.assertEqual((h["kind"], h["part"], h["version"], h["idcode"]), ("host", "t50", "0.3.3", "0362c093"))
        self.assertTrue(h["url"].endswith("/trx64host_update_0.3.3.txu"))

    def test_a_branch_version_of_the_host_gets_no_entry(self):
        os.remove(os.path.join(self.rel, "trx64host_update_0.3.3.txu"))
        open(os.path.join(self.rel, "trx64host_update_main-1a2b3c4d.txu"), "wb").write(T.pack(TC.full_bit(frames=3000), None, "main-1a2b3c4d", "1a2b3c4d5e6f708"))
        self.sums()
        said = []
        es = R.build(self.rel, TAG, "Jondalar/trx64mc-builds", "Jondalar", self.root, say=said.append, src="Jondalar/TRX64U-MultiCore")
        self.assertEqual([e for e in es if e["kind"] == "host"], [])
        self.assertTrue(any("not SemVer" in s for s in said))


class Publish(Base):
    def fetch(self, api):
        d = os.path.join(self.tmp, "dl")
        os.makedirs(d, exist_ok=True)
        return P.fetch(TAG, d, api), d

    def test_s1_fetch_and_verify_a_published_release(self):
        es, d = self.fetch(self.published())
        self.assertEqual(len(es), len(self.entries))
        self.assertEqual(len(P.verify(d)), len(self.entries))

    def test_s2_a_draft_gives_no_entry(self):
        with self.assertRaises(SystemExit) as c:
            self.fetch(self.published(draft=True))
        self.assertIn("draft", str(c.exception))

    def test_s2_an_asset_that_differs_from_sha256sums_gives_no_entry(self):
        api = self.published()
        url = "https://x/%s/alpha.cor" % TAG
        api.files[url] = api.files[url] + b"x"                     # the bytes change, GitHub's digest and SHA256SUMS stay
        with self.assertRaises(SystemExit) as c:
            self.fetch(api)
        self.assertIn("GitHub lists", str(c.exception))
        api = self.published()
        url = "https://x/%s/SHA256SUMS" % TAG
        api.files[url] = api.files[url].replace(sha(self.files["alpha.cor"]).encode(), b"0" * 64)      # SHA256SUMS names another file; its own digest stays right
        for a in api.rels[TAG]["assets"]:
            if a["name"] == "SHA256SUMS":
                a["digest"] = "sha256:" + sha(api.files[url])
        es, d = self.fetch(api)
        with self.assertRaises(SystemExit) as c:
            P.verify(d)
        self.assertIn("SHA256SUMS says", str(c.exception))

    def test_s4_the_step_adds_and_changes_no_asset(self):
        """fetch_bits.Api, the class the step uses, against a local server of the release: only GET requests, and the release is the same afterwards."""
        api = self.published()
        before = copy.deepcopy(api.rels)
        seen = []
        files = {u.split("/", 3)[3]: b for u, b in api.files.items()}      # "<tag>/<name>"

        class H(BaseHTTPRequestHandler):
            def log_message(self, *a):
                pass

            def do_GET(self):
                seen.append(("GET", self.path))
                if self.path.startswith("/repos/o/r/releases/tags/"):
                    rel = copy.deepcopy(api.rels[TAG])
                    for a in rel["assets"]:
                        a["browser_download_url"] = "http://127.0.0.1:%d/dl/%s/%s" % (self.server.server_port, TAG, a["name"])
                    body = json.dumps(rel).encode()
                elif self.path.startswith("/dl/"):
                    body = files[self.path[4:]]
                else:
                    self.send_error(404)
                    return
                self.send_response(200)
                self.end_headers()
                self.wfile.write(body)

            def do_POST(self):
                seen.append(("POST", self.path))
                self.send_error(405)

            do_PUT = do_PATCH = do_DELETE = do_POST

        srv = HTTPServer(("127.0.0.1", 0), H)
        threading.Thread(target=srv.serve_forever, daemon=True).start()
        self.addCleanup(srv.shutdown)
        d = os.path.join(self.tmp, "dl")
        os.makedirs(d)
        es = P.fetch(TAG, d, RealApi("http://127.0.0.1:%d" % srv.server_port, "o/r", ""))
        self.assertEqual(len(es), len(self.entries))
        self.assertEqual({m for m, _ in seen}, {"GET"})
        self.assertEqual(api.rels, before)
        self.assertEqual(len(P.verify(d)), len(self.entries))

    def key(self):
        k = os.path.join(self.tmp, "key")
        subprocess.run(["ssh-keygen", "-q", "-t", "ed25519", "-N", "", "-C", "test", "-f", k], check=True)
        return k

    @needs_ssh
    def test_s5_a_signed_entry_verifies_against_the_maintainers_key(self):
        k = self.key()
        entry = os.path.join(self.tmp, "alpha.toml")
        open(entry, "w").write(R.toml(self.entries, "alpha"))
        sig = P.sign(entry, open(k).read())
        self.assertEqual(sig, entry + ".sig")
        allowed = os.path.join(self.tmp, "allowed")
        open(allowed, "w").write("Jondalar %s\n" % open(k + ".pub").read())
        ok = subprocess.run(["ssh-keygen", "-Y", "verify", "-f", allowed, "-I", "Jondalar", "-n", P.NAMESPACE, "-s", sig], stdin=open(entry), capture_output=True, text=True)
        self.assertEqual(ok.returncode, 0, ok.stderr)
        self.assertEqual(P.NAMESPACE, "trx64u-mc-registry")
        other = subprocess.run(["ssh-keygen", "-Y", "verify", "-f", allowed, "-I", "Jondalar", "-n", "another", "-s", sig], stdin=open(entry), capture_output=True, text=True)
        self.assertNotEqual(other.returncode, 0)

    def test_s7_without_a_key_the_plan_is_an_unsigned_pull_request(self):
        for s in P.plan(self.entries, "token", ""):
            self.assertEqual((s["signed"], s["pull_request"]), (False, True), s["name"])

    def test_s7_without_a_token_no_pull_request(self):
        self.assertFalse(any(s["pull_request"] for s in P.plan(self.entries, "", "key")))

    def test_d6_cores_in_bundles_of_at_most_ten_and_the_host_alone(self):
        many = [dict(self.by_id("alpha")[0], id="c%02d" % i) for i in range(23)] + self.by_id("host-multicore")
        steps = P.plan(many, "t", "k")
        self.assertEqual([(s["name"], len(s["ids"]), s["kind"]) for s in steps], [("cores-1", 10, "core"), ("cores-2", 10, "core"), ("cores-3", 3, "core"), ("host-multicore", 1, "host")])
        self.assertEqual([s["ids"] for s in P.plan(self.entries, "t", "k")], [["alpha", "beta", "gamma"], ["host-multicore"]])

    def test_the_pull_request_of_an_unsigned_bundle_carries_the_entries_alone(self):
        api = FakeGh()
        entry = os.path.join(self.tmp, "alpha.toml")
        open(entry, "w").write(R.toml(self.entries, "alpha"))
        P.pull_request(api, "reg/r", "me", "entry-x-cores-1", "t", "b Unsigned.", [("cores/alpha.toml", entry)], pause=0)
        self.assertEqual([c[1].split("/contents/")[1] for c in api.calls if c[0] == "PUT"], ["cores/alpha.toml"])
        pr = [c for c in api.calls if c[0] == "POST" and c[1].endswith("/pulls")][0][2]
        self.assertTrue(pr["body"].endswith("Unsigned."))
        self.assertEqual(pr["head"], "me:entry-x-cores-1")

    def test_m2_a_rerun_reuses_the_open_pull_request(self):
        api = FakeGh(open_pr=True)
        entry = os.path.join(self.tmp, "alpha.toml")
        open(entry, "w").write("x")
        P.pull_request(api, "reg/r", "me", "entry-x", "t", "b", [("cores/alpha.toml", entry)], pause=0)
        self.assertFalse([c for c in api.calls if c[0] == "POST" and c[1].endswith("/pulls")])
        self.assertTrue([c for c in api.calls if c[0] == "PATCH" and c[1].endswith("/pulls/7")])

    def test_d11_the_app_pushes_its_branch_into_the_registry(self):
        """T239.4.5 D11: with the app the branch is in the registry itself: no fork, no merge-upstream; the pull request's head is the bare branch."""
        api = FakeGh()
        entry = os.path.join(self.tmp, "alpha.toml")
        open(entry, "w").write("x")
        P.pull_request(api, "reg/r", "trx64-mc-publisher[bot]", "entry-x-cores-1", "t", "b", [("cores/alpha.toml", entry)], pause=0, direct=True)
        paths = [c[1] for c in api.calls]
        self.assertFalse([p for p in paths if "/forks" in p or "merge-upstream" in p], paths)
        self.assertTrue([c for c in api.calls if c[0] in ("POST", "PATCH") and c[1].startswith("repos/reg/r/git/refs")], paths)   # the branch is set in the registry
        self.assertTrue([p for p in paths if p.startswith("repos/reg/r/contents/cores/alpha.toml")])
        self.assertIn("repos/reg/r/pulls?head=reg:entry-x-cores-1&state=open", paths)
        pr = [c for c in api.calls if c[0] == "POST" and c[1].endswith("/pulls")][0][2]
        self.assertEqual(pr["head"], "entry-x-cores-1")

    def test_d11_the_app_token_from_its_jwt(self):
        """The JWT is RS256 over header.payload with the app's key (openssl verifies it with the public key); the installation is the registry's; the token
        is asked for the registry alone; the actor is <slug>[bot]."""
        if not shutil.which("openssl"):
            self.skipTest("no openssl")
        pem, pub = os.path.join(self.tmp, "app.pem"), os.path.join(self.tmp, "app.pub")
        subprocess.run(["openssl", "genrsa", "-out", pem, "2048"], check=True, capture_output=True)
        subprocess.run(["openssl", "rsa", "-in", pem, "-pubout", "-out", pub], check=True, capture_output=True)
        calls = []

        class AppGh:
            def __init__(self, base, token):
                self.token = token

            def call(self, method, path, body=None):
                calls.append((method, path, body, self.token))
                if path == "repos/trx64-mc/registry/installation":
                    return {"id": 42, "app_slug": "trx64-mc-publisher"}
                if path == "app":
                    return {"slug": "trx64-mc-publisher"}
                if path == "app/installations/42/access_tokens":
                    return {"token": "ghs_test"}
                return None

        tok, actor = P.app_token("https://api", "trx64-mc/registry", "6219890", open(pem).read(), gh=AppGh)
        self.assertEqual((tok, actor), ("ghs_test", "trx64-mc-publisher[bot]"))
        post = [c for c in calls if c[0] == "POST"][0]
        self.assertEqual(post[2], {"repositories": ["registry"]})
        jwt = post[3]
        head, body, sig = jwt.split(".")
        pad = lambda x: base64.urlsafe_b64decode(x + "=" * (-len(x) % 4))
        self.assertEqual(json.loads(pad(head)), {"alg": "RS256", "typ": "JWT"})
        self.assertEqual(json.loads(pad(body))["iss"], "6219890")
        sigf = os.path.join(self.tmp, "jwt.sig")
        open(sigf, "wb").write(pad(sig))
        r = subprocess.run(["openssl", "dgst", "-sha256", "-verify", pub, "-signature", sigf], input=("%s.%s" % (head, body)).encode(), capture_output=True)
        self.assertEqual(r.returncode, 0, r.stdout + r.stderr)

    def test_a_rerun_after_the_merge_opens_nothing_and_stays_green(self):
        """The branch of a merged pull request is gone and the files are the registry's: GitHub answers 422 "No commits between"; the step says so and goes on."""
        class Merged(FakeGh):
            def call(self, method, path, body=None):
                if method == "POST" and path.endswith("/pulls"):
                    P.die("POST %s: HTTP 422 {\"message\":\"Validation Failed\",\"errors\":[{\"message\":\"No commits between main and entry-x\"}]}" % path)
                return FakeGh.call(self, method, path, body)
        entry = os.path.join(self.tmp, "alpha.toml")
        open(entry, "w").write("x")
        self.assertIsNone(P.pull_request(Merged(), "reg/r", "bot", "entry-x", "t", "b", [("cores/alpha.toml", entry)], pause=0, direct=True))

    def test_d11_an_app_not_on_the_registry_stops(self):
        class NoInst:
            def __init__(self, base, token):
                pass

            def call(self, method, path, body=None):
                return None
        if not shutil.which("openssl"):
            self.skipTest("no openssl")
        pem = os.path.join(self.tmp, "app2.pem")
        subprocess.run(["openssl", "genrsa", "-out", pem, "2048"], check=True, capture_output=True)
        with self.assertRaises(SystemExit) as c:
            P.app_token("https://api", "trx64-mc/registry", "1", open(pem).read(), gh=NoInst)
        self.assertIn("not installed on trx64-mc/registry", str(c.exception))

    def test_l5_the_token_must_be_the_maintainers(self):
        self.assertEqual(P.login(FakeGh(), "Me"), "me")
        with self.assertRaises(SystemExit) as c:
            P.login(FakeGh(), "someone-else")
        self.assertIn("belongs to me", str(c.exception))

    def test_h1_no_ssh_keygen_is_one_clear_line(self):
        old = os.environ.get("PATH")
        os.environ["PATH"] = self.tmp
        try:
            with self.assertRaises(SystemExit) as c:
                P.sign(os.path.join(self.tmp, "x"), "key")
        finally:
            os.environ["PATH"] = old
        self.assertIn("ssh-keygen is not installed", str(c.exception))

    def test_s9_the_host_entry_is_never_signed(self):
        for key in ("", "a key"):
            plan = {s["name"]: s for s in P.plan(self.entries, "t", key)}
            self.assertFalse(plan["host-multicore"]["signed"])
            self.assertEqual(plan["cores-1"]["signed"], bool(key))
        self.assertEqual(plan["host-multicore"]["kind"], "host")

    @needs_ssh
    def test_dry_run_writes_files_and_opens_nothing(self):
        k = self.key()
        out = os.path.join(self.tmp, "out")
        os.remove(os.path.join(self.rel, "gamma.cor"))        # the SDK's reader of this checkout is 50T only; the 100T file is in the in-process tests
        self.entries = [e for e in self.entries if e["id"] != "gamma"]
        env = dict(os.environ, REGISTRY_SSH_KEY=open(k).read(), REGISTRY_TOKEN="must-not-be-used")
        self.published()
        r = subprocess.run([sys.executable, "-I", os.path.join(HERE, "registry_publish.py"), TAG, "--local", self.rel, "--dry-run", out], env=env, capture_output=True, text=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        self.assertIn("none opened", r.stdout)
        self.assertTrue(os.path.exists(os.path.join(out, "cores", "alpha.toml.sig")))
        self.assertTrue(os.path.exists(os.path.join(out, "cores", "host-multicore.toml")))
        self.assertFalse(os.path.exists(os.path.join(out, "cores", "host-multicore.toml.sig")))


if __name__ == "__main__":
    unittest.main()
