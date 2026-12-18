#!/usr/bin/env python3
"""T303 (S1-S5, the decisions that need no GitHub): unit and happy path, no network.
S1/S2 the publish decision (ci/sdk_release.py): a push to main whose SDK version has no release publishes, once; a release that is there, any other branch, a tag, a pull
      request publish nothing; a failed lookup on main publishes (the job asks again); the dispatcher starts the SDK lane for such a push whatever the plan says.
S2/S3 the lane rule (ci/dispatch.py): the SDK lane runs when the plan's apps.sdk is set (the SDK's inputs changed) or the host lane runs (T239.6 D20: the host app links
      this run's SDK package; its tests then only when its inputs changed: sdk_tests), not for a core-only change.
S3    tools/sdk_pin.py: the pin file, the fetch with its SHA-256 and VERSION checks, the staged archives list.
S5    ci/sdk_pin_push.py (D10): the App credential, no credential is skipped with a warning, and the commit it pushes to the example's main (the sync and the pin; retry when
      main moved; no commit when current) on local repositories.
S4    tools/sdk_pin.py --resolve/--use (D10): the build takes the newest published release when it is newer than sdk.pin, one release for the whole run, the plan reads a newer
      release as a changed sdk.pin; the committed pin is the floor and the offline answer.

  python3 -I ci/test_sdk_pipeline.py
"""
import contextlib
import hashlib
import io
import json
import os
import subprocess
import sys
import tarfile
import tempfile
import unittest
from unittest import mock

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(ROOT, "tools"))
import dispatch as D  # noqa: E402
import sdk_pin_push as PR  # noqa: E402
import sdk_release as SR  # noqa: E402
import sdk_pin as SP  # noqa: E402

MAIN = {"GITHUB_EVENT_NAME": "push", "GITHUB_REF": "refs/heads/main"}


class Publish(unittest.TestCase):
    def test_due(self):
        self.assertTrue(SR.due("push", "refs/heads/main", False))
        self.assertTrue(SR.due("push", "refs/heads/main", None))          # GitHub could not say: the job that publishes asks again
        self.assertFalse(SR.due("push", "refs/heads/main", True))         # the next push to main with the same version publishes nothing
        for event, ref in (("push", "refs/heads/integration"), ("push", "refs/heads/t303-sdk-pipeline"), ("push", "refs/tags/v0.3.3"),
                           ("pull_request", "refs/heads/main"), ("workflow_dispatch", "refs/heads/main")):
            self.assertFalse(SR.due(event, ref, False), (event, ref))
        print("PASS T303 S1, S2: main without a release publishes; a release there, integration, a feature branch, a tag, a pull request and a dispatch do not")

    def test_due_here(self):
        with tempfile.NamedTemporaryFile("w", suffix="SDK_VERSION") as vf:
            vf.write("0.6.4\n")
            vf.flush()
            seen = []
            look = lambda repo, v, token="": seen.append((repo, v)) or False   # noqa: E731
            self.assertTrue(SR.due_here(dict(MAIN, MC_BUILDS_REPO="o/b"), vf.name, look))
            self.assertEqual(seen, [("o/b", "0.6.4")])
            seen.clear()
            self.assertFalse(SR.due_here({"GITHUB_EVENT_NAME": "push", "GITHUB_REF": "refs/heads/integration"}, vf.name, look))
            self.assertEqual(seen, [], "another ref asks GitHub nothing")
            self.assertFalse(SR.due_here(dict(MAIN), vf.name, lambda *a, **k: True))
        self.assertEqual(SR.tag_of("0.6.4"), "sdk-0.6.4")
        self.assertRegex(SR.read_version(), r"^[0-9]+\.[0-9]+\.[0-9]+$")


def dispatch(apps, env=None, lookup=lambda *a, **k: True, **plan_over):
    """ci/dispatch.py main over a feature-branch plan with these apps, as a run of env: its key=value lines"""
    plan = {"version": 1, "branch": "t303", "scope": "branch", "fundamental": False, "changed": 1, "docs_only": False, "host": False, "aux": False,
            "tests": False, "all": False, "dfx": [], "large": [], "sims": [], "apps": apps, "lanes": {"host": False, "dfx": [], "large": []},
            "base": {"commit": "a" * 40, "source": "test"}}
    plan.update(plan_over)
    with tempfile.TemporaryDirectory() as td:
        p = os.path.join(td, "plan.json")
        json.dump(plan, open(p, "w"))
        keep = {k: os.environ.pop(k) for k in ("CI_BASE_COR", "CI_BRANCH", "GITHUB_STEP_SUMMARY", "GITHUB_REF", "GITHUB_EVENT_NAME") if k in os.environ}
        os.environ.update(dict(env or {}, CI_TESTS="false"))
        out = io.StringIO()
        try:
            with contextlib.redirect_stdout(out), contextlib.redirect_stderr(io.StringIO()):
                rc = D.main([p, "--tier", "0"], get=lambda p: None, sdk_lookup=lookup)
        finally:
            for k in list(env or {}) + ["CI_TESTS"]:
                os.environ.pop(k, None)
            os.environ.update(keep)
    assert rc == 0
    return dict(l.split("=", 1) for l in out.getvalue().splitlines() if "=" in l)


class Lanes(unittest.TestCase):
    def test_sdk_lane_by_inputs(self):
        kv = dispatch({"host": True, "core": False, "ultimate": False, "sdk": False})
        self.assertEqual((kv["sdk"], kv["sdk_tests"], kv["host"], kv["sdk_release"]), ("true", "false", "true", "false"))   # T239.6 D20: built for the host's link, not tested
        kv = dispatch({"host": False, "core": True, "ultimate": False, "sdk": False})
        self.assertEqual(kv["sdk"], "false")                                                         # the core app alone is not the SDK's input here
        kv = dispatch({"host": False, "core": True, "ultimate": False, "sdk": True})
        self.assertEqual((kv["sdk"], kv["sdk_tests"], kv["sdk_release"]), ("true", "true", "false"))   # the SDK changed: the lane runs and tests, unpublished
        kv = dispatch({"host": False, "core": True})                                                  # a plan from before the key: read as the core app's
        self.assertEqual(kv["sdk"], "true")
        print("PASS T303 S3: a core-only change runs no SDK lane; apps.sdk or the host lane (T239.6 D20) starts it, on a branch without a release")

    def test_main_publishes(self):
        kv = dispatch({"host": True, "core": False, "sdk": False}, MAIN, lookup=lambda *a, **k: False, docs_only=True)
        self.assertEqual((kv["sdk"], kv["sdk_release"]), ("true", "true"))                          # even a run that takes a package over builds the SDK it must publish
        kv = dispatch({"host": False, "core": True, "sdk": False}, MAIN, lookup=lambda *a, **k: True)
        self.assertEqual((kv["sdk"], kv["sdk_release"]), ("false", "false"))
        kv = dispatch({"host": True, "core": False, "sdk": False}, MAIN, lookup=lambda *a, **k: True)
        self.assertEqual((kv["sdk"], kv["sdk_release"]), ("true", "false"))                          # the host's link builds the SDK; a release that is there is not published
        kv = dispatch({"host": False, "core": False, "sdk": True}, {"GITHUB_EVENT_NAME": "push", "GITHUB_REF": "refs/heads/integration"}, lookup=lambda *a, **k: False)
        self.assertEqual((kv["sdk"], kv["sdk_release"]), ("true", "false"))                         # integration builds the SDK when it changed, publishes nothing
        print("PASS T303 S1, S2: the push to main without a release starts the SDK lane and names the release; integration builds and publishes nothing")

    def test_matrix_wiring(self):
        import yaml
        y = yaml.safe_load(open(os.path.join(ROOT, ".github", "workflows", "matrix.yml")))
        jobs = y["jobs"]
        for lane in ("host", "core"):
            need = jobs[lane]["needs"]
            self.assertIn("sdk-pin", need)
            self.assertIn("needs.sdk.result == 'skipped'", jobs[lane]["if"])
            steps = [s.get("with", {}).get("name") for s in jobs[lane]["steps"] if "download-artifact" in s.get("uses", "")]
            self.assertIn("sdk-pinned", steps)
        dl = [s for s in jobs["host"]["steps"] if "download-artifact" in s.get("uses", "") and s.get("with", {}).get("name") == "sdk"]   # T239.6 D20
        self.assertTrue(dl and dl[0]["with"]["path"].endswith("/handoff/sdk-run") and "needs.sdk.result == 'success'" in dl[0]["if"])
        self.assertIn("sdk_tests != 'false'", jobs["ovtest-emu"]["if"])
        self.assertNotIn("sdk-pinned", [s.get("with", {}).get("name") for s in jobs["package"]["steps"] if "download-artifact" in s.get("uses", "")])
        self.assertIn("refs/heads/main", jobs["sdk-release"]["if"])
        self.assertNotIn("refs/heads/integration", jobs["sdk-release"]["if"])
        self.assertEqual(jobs["sdk-pin-push"]["needs"], ["dispatch", "sdk-release"])


def make_sdk(version="0.6.4", archives=("libtrxbase.a", "liblvgl.a")):
    """a tarball as tools/sdk_pack.sh makes it (the part the pin tool reads): trx64-sdk-<v>/VERSION and lib/*.a; returns (path, its dir)"""
    d = tempfile.mkdtemp()
    top = os.path.join(d, "trx64-sdk-" + version)
    os.makedirs(os.path.join(top, "lib"))
    for n in archives:
        open(os.path.join(top, "lib", n), "wb").write(n.encode())
    open(os.path.join(top, "VERSION"), "w").write("sdk %s\nbase_api 4.1\nabi_major 4\napi_headers_sha256 %s\ncommit abcdef12\nbase_archive_sha256 %s\n" % (
        version, "1" * 64, hashlib.sha256(b"libtrxbase.a").hexdigest()))
    tgz = os.path.join(d, "trx64-sdk-%s.tar.gz" % version)
    with tarfile.open(tgz, "w:gz") as t:
        t.add(top, arcname="trx64-sdk-" + version)
    return tgz, d


class Pin(unittest.TestCase):
    def setUp(self):
        self.tgz, self.d = make_sdk()
        self.sha = SP.sha256(self.tgz)
        self.wd = tempfile.mkdtemp()
        self.pin = os.path.join(self.wd, "sdk.pin")

        def download(repo, release, name, dest):
            if name == "SHA256SUMS":
                open(dest, "w").write("%s  %s\n%s  unzip.u2a\n" % (self.sha, os.path.basename(self.tgz), "2" * 64))
            else:
                open(dest, "wb").write(open(self.tgz, "rb").read())
        self.patches = [mock.patch.object(SP, "download", download), mock.patch.object(SP, "PIN", self.pin), mock.patch.object(SP, "SDKDIR", os.path.join(self.wd, ".sdk")),
                        mock.patch.object(SP, "BUILT", os.path.join(self.wd, ".sdk", "BUILT.json")), mock.patch.object(SP, "CURRENT", os.path.join(self.wd, ".sdk", "CURRENT"))]
        for p in self.patches:
            p.start()

    def tearDown(self):
        for p in self.patches:
            p.stop()

    def test_write_fetch_stage(self):
        SP.pin_release("sdk-0.6.4", "o/b")
        pin = SP.read_pin()
        self.assertEqual((pin["sdk_version"], pin["sdk_release"], pin["sdk_repository"], pin["sdk_tarball_sha256"], pin["source_commit"]),
                         ("0.6.4", "sdk-0.6.4", "o/b", self.sha, "abcdef12"))
        self.assertTrue(open(self.pin).read().startswith("# The TRX64 SDK our core lanes"))
        self.assertEqual(SP.read_pin(), pin)
        out = os.path.join(self.wd, "handoff", "sdk")
        SP.stage(out)
        self.assertEqual(sorted(os.listdir(out)), ["archives.sha256", "trx64-sdk-0.6.4.tar.gz"])
        want = "".join("%s  ./%s\n" % (hashlib.sha256(n.encode()).hexdigest(), n) for n in ("liblvgl.a", "libtrxbase.a"))     # what `sha256sum ./*.a` prints in lib/
        self.assertEqual(open(os.path.join(out, "archives.sha256")).read(), want)
        self.assertEqual(json.load(open(SP.BUILT))["sdk_release"], "sdk-0.6.4")
        self.assertTrue(SP.main(["--path"]) == 0)
        print("PASS T303 S3: tools/sdk_pin.py writes the pin from a release, fetches it with its SHA-256 and VERSION checked and stages the tarball and archives.sha256")

    def test_refuses_a_changed_tarball(self):
        SP.pin_release("sdk-0.6.4", "o/b")
        text = open(self.pin).read().replace(self.sha, "0" * 64)
        open(self.pin, "w").write(text)
        with self.assertRaises(SystemExit) as e:
            SP.fetch()
        self.assertIn("sha256", str(e.exception))


def local_repo(files, branch):
    """a bare repository with one commit on branch holding files {path: text}; returns its path"""
    work, bare = tempfile.mkdtemp(), tempfile.mkdtemp()
    run = lambda *a, cwd=work: subprocess.run(list(a), cwd=cwd, check=True, capture_output=True)   # noqa: E731
    run("git", "init", "-q", "-b", branch)
    for p, t in files.items():
        os.makedirs(os.path.dirname(os.path.join(work, p)) or work, exist_ok=True)
        open(os.path.join(work, p), "w").write(t)
    run("git", "add", "-A")
    run("git", "-c", "user.name=t", "-c", "user.email=t@t", "commit", "-q", "-m", "base")
    run("git", "clone", "-q", "--bare", work, bare, cwd=tempfile.gettempdir())
    return bare


def rev_count(bare, branch):
    return int(subprocess.run(["git", "rev-list", "--count", branch], cwd=bare, capture_output=True, text=True, check=True).stdout)


STUB = 'import sys\nopen("sdk.pin", "w").write("pinned " + sys.argv[1] + "\\n")\n'
SHA = "c" * 40


class Prs(unittest.TestCase):
    def test_credentials(self):
        self.assertIsNone(PR.credential({"GITHUB_TOKEN": "g"})[0])          # the run's token is not the App's
        tok, why = PR.credential({"REGISTRY_APP_ID": "1", "REGISTRY_APP_KEY": "k", "GITHUB_TOKEN": "g"}, mint=lambda i, k, repo: "app-token-for-" + repo)
        self.assertEqual(tok, "app-token-for-trx64-mc/core-example")
        self.assertIn("trx64-mc-publisher", why)

        def refuse(*a):
            raise PR.PrError("Not Found")
        tok, why = PR.credential({"REGISTRY_APP_ID": "1", "REGISTRY_APP_KEY": "k"}, mint=refuse)
        self.assertIsNone(tok)
        self.assertIn("Not Found", why)

    def test_app_token_request(self):
        calls = []

        def fake(method, url, token, body=None):
            calls.append((method, url, body))
            return {"id": 9} if method == "GET" else {"token": "inst"}
        with mock.patch.object(PR, "call", fake), mock.patch.object(PR, "app_jwt", lambda i, k: "jwt"):
            self.assertEqual(PR.app_token("1", "pem", "trx64-mc/core-example", api="https://x"), "inst")
        self.assertEqual(calls[0][:2], ("GET", "https://x/repos/trx64-mc/core-example/installation"))
        self.assertEqual(calls[1], ("POST", "https://x/app/installations/9/access_tokens",
                                    {"repositories": ["core-example"], "permissions": {"contents": "write"}}))

    def test_jwt(self):
        key = tempfile.NamedTemporaryFile(suffix=".pem", delete=False)
        key.close()
        subprocess.run(["openssl", "genrsa", "-out", key.name, "2048"], check=True, capture_output=True)
        jwt = PR.app_jwt(7, open(key.name).read(), now=1000)
        h, b, s = jwt.split(".")
        pad = lambda x: x + "=" * (-len(x) % 4)   # noqa: E731
        import base64
        self.assertEqual(json.loads(base64.urlsafe_b64decode(pad(h))), {"alg": "RS256", "typ": "JWT"})
        self.assertEqual(json.loads(base64.urlsafe_b64decode(pad(b))), {"iat": 940, "exp": 1540, "iss": "7"})
        pub = subprocess.run(["openssl", "rsa", "-in", key.name, "-pubout"], check=True, capture_output=True).stdout
        pf = tempfile.NamedTemporaryFile(suffix=".pub", delete=False)
        pf.write(pub)
        pf.close()
        sf = tempfile.NamedTemporaryFile(suffix=".sig", delete=False)
        sf.write(base64.urlsafe_b64decode(pad(s)))
        sf.close()
        r = subprocess.run(["openssl", "dgst", "-sha256", "-verify", pf.name, "-signature", sf.name], input=(h + "." + b).encode(), capture_output=True)
        self.assertEqual(r.returncode, 0, r.stderr)
        for f in (key.name, pf.name, sf.name):
            os.unlink(f)

    def test_skip_without_credential(self):
        out = io.StringIO()
        with contextlib.redirect_stdout(out):
            rc = PR.main(["--release", "sdk-0.6.4", "--sha", SHA], env={})
        self.assertEqual(rc, 0)
        self.assertEqual(out.getvalue().count("::warning::"), 1)
        self.assertIn("The release sdk-0.6.4 is published", out.getvalue())

    def push(self, bare, env=None, wrap=None):
        env = {"REGISTRY_APP_ID": "1", "REGISTRY_APP_KEY": "k"} if env is None else env
        out = io.StringIO()
        with mock.patch.object(PR, "git", wrap or PR.git), contextlib.redirect_stdout(out):
            rc = PR.main(["--release", "sdk-0.6.4", "--sha", SHA, "--checkout", "/mc"], env=env, url=bare, mint=lambda i, k, r: "t")
        return rc, out.getvalue()

    def test_example_commit_syncs_and_pins(self):
        stub_sync = 'import sys\nopen("synced.txt", "w").write(" ".join(sys.argv[1:]))\n'
        bare = local_repo({"sdk.pin": "old\n", "tools/sdk_pin.py": STUB, "tools/sync_from_multicore.py": stub_sync}, "main")
        rc, _ = self.push(bare)
        self.assertEqual(rc, 0)
        files = sorted(subprocess.run(["git", "diff", "--name-only", "main~1", "main"], cwd=bare, capture_output=True, text=True, check=True).stdout.split())
        self.assertEqual(files, ["sdk.pin", "synced.txt"])         # the sync and the pin in one commit
        shown = subprocess.run(["git", "show", "main:synced.txt"], cwd=bare, capture_output=True, text=True, check=True).stdout
        self.assertEqual(shown, "%s --multicore /mc" % SHA)
        self.assertEqual(rev_count(bare, "main"), 2)
        print("PASS T303 S5: the example's main gets one commit: its sync from this commit and its sdk.pin, no pull request")

    def test_example_retries_when_main_moved(self):
        bare = local_repo({"sdk.pin": "old\n", "tools/sdk_pin.py": STUB, "tools/sync_from_multicore.py": 'open("synced.txt", "w").write("s")\n'}, "main")
        real, state = PR.git, {"n": 0}

        def racing(*a, cwd, token=None):
            if a[0] == "push" and state["n"] == 0:      # a commit lands on main between the clone and the push
                state["n"] = 1
                w = tempfile.mkdtemp()
                subprocess.run(["git", "clone", "-q", "--branch", "main", bare, w], check=True, capture_output=True)
                open(os.path.join(w, "other.txt"), "w").write("x\n")
                subprocess.run(["git", "add", "other.txt"], cwd=w, check=True)
                subprocess.run(["git", "-c", "user.name=t", "-c", "user.email=t@t", "commit", "-q", "-m", "concurrent"], cwd=w, check=True)
                subprocess.run(["git", "push", "-q", "origin", "main"], cwd=w, check=True, capture_output=True)
            return real(*a, cwd=cwd, token=token)
        rc, out = self.push(bare, wrap=racing)
        self.assertEqual(rc, 0, out)
        self.assertEqual(rev_count(bare, "main"), 3)       # base, the concurrent commit, the sync and pin on top of it
        shown = subprocess.run(["git", "show", "main:other.txt"], cwd=bare, capture_output=True, text=True, check=True).stdout
        self.assertEqual(shown, "x\n")
        print("PASS T303 S5: a commit that landed on main meanwhile is kept; the sync and the pin are redone on top of it and pushed")

    def test_current_pin_makes_no_commit(self):
        bare = local_repo({"sdk.pin": "pinned sdk-0.6.4\n", "tools/sdk_pin.py": STUB, "tools/sync_from_multicore.py": "pass\n"}, "main")
        rc, out = self.push(bare)
        self.assertEqual(rc, 0)
        self.assertEqual(rev_count(bare, "main"), 1)
        self.assertIn("nothing to commit, the pin is already sdk-0.6.4", out)
        print("PASS T303 S5: a pin that already names the release makes no commit")

    def test_rejected_push_that_is_not_a_race_is_red(self):
        bare = local_repo({"sdk.pin": "old\n", "tools/sdk_pin.py": STUB, "tools/sync_from_multicore.py": "pass\n"}, "main")
        real = PR.git

        def refused(*a, cwd, token=None):
            if a[0] == "push":
                raise PR.PrError("git push: ! [remote rejected] HEAD -> main (protected branch hook declined)", "remote rejected")
            return real(*a, cwd=cwd, token=token)
        rc, out = self.push(bare, wrap=refused)
        self.assertEqual(rc, 1)
        self.assertIn("::error::sdk pin push to %s failed" % PR.EXAMPLE, out)
        print("PASS T303 S5: a refused push is an error of the job (red), not a retry")


def release(tag, assets=("SHA256SUMS", "trx64-sdk-X.tar.gz"), draft=False, prerelease=False):
    return {"tag_name": tag, "draft": draft, "prerelease": prerelease, "assets": [{"name": a.replace("X", tag[4:])} for a in assets]}


PIN = {"sdk_repository": "o/b", "sdk_release": "sdk-0.6.4", "sdk_version": "0.6.4", "sdk_tarball_sha256": "a" * 64}


class Resolve(unittest.TestCase):
    """T303 D10: the release a run builds against"""
    def res(self, rels, sums=None, extra_tags=()):
        """resolve over the releases rels, found as find_newest finds them: every tag (rels' and extra_tags, which have no release), one release per tag"""
        def tags(repo, **k):
            if isinstance(rels, BaseException):
                raise rels
            return [r["tag_name"] for r in rels] + list(extra_tags)

        def rel_of(repo, tag, **k):
            return next((r for r in rels if r["tag_name"] == tag), None)
        return SP.resolve(PIN, finder=lambda repo, token="": SP.find_newest(repo, token, tags=tags, release=rel_of),
                          sums_of=sums or (lambda repo, tag: {"trx64-sdk-%s.tar.gz" % tag[4:]: "b" * 64}))

    def test_newest_by_version_wins_over_the_committed_pin(self):
        r = self.res([release("sdk-0.6.5"), release("sdk-0.6.4"), release("sdk-0.6.10"), release("sdk-0.6.9")])
        self.assertEqual((r["sdk_pin"], r["sdk_pin_sha256"], r["sdk_pin_source"], r["sdk_pin_moved"]), ("sdk-0.6.10", "b" * 64, "newer", "yes"))     # 0.6.10 > 0.6.9: not by name
        print("PASS T303 D10: the newest published release, by version, is the one the run builds against when it is newer than sdk.pin")

    def test_incomplete_draft_and_prerelease_tags_do_not_count(self):
        rels = [release("sdk-0.7.0", draft=True), release("sdk-0.6.11", prerelease=True), release("sdk-0.6.9", assets=("trx64-sdk-X.tar.gz",)),
                release("sdk-0.6.8", assets=("SHA256SUMS",)), release("sdk-0.6.7-e304aa5b"), release("sdk-0.06.10"), release("v0.3.3"), release("sdk-0.6.5")]
        self.assertEqual(self.res(rels, extra_tags=("sdk-1.0.0",))["sdk_pin"], "sdk-0.6.5")
        print("PASS T321 M2: the walk down the tags skips a tag without a release, a draft, a pre-release, an incomplete release, a suffixed tag and leading zeros")

    def test_tags_come_from_matching_refs_every_page(self):
        """T321 M2: the API side of find_newest: git matching-refs (all pages), then releases/tags/<tag> per tag, highest first; a refused token is dropped"""
        import urllib.error as UE
        refs = {1: ["sdk-0.6.3", "sdk-0.6.3-0609727b", "sdk-0.6.5", "sdk-00.7.0"], 2: ["sdk-0.6.10", "sdk-0.7.0"]}
        rels = {"sdk-0.7.0": release("sdk-0.7.0", prerelease=True), "sdk-0.6.10": release("sdk-0.6.10"), "sdk-0.6.5": release("sdk-0.6.5")}
        seen = []

        class R(io.BytesIO):
            def __init__(self, obj, link=""):
                super().__init__(json.dumps(obj).encode())
                self.headers = {"Link": link}

        def urlopen(req, timeout=0):
            url, auth = req.full_url, req.get_header("Authorization")
            seen.append((url, auth))
            if auth:
                raise UE.HTTPError(url, 401, "bad credentials", {}, None)
            if "/git/matching-refs/tags/sdk-" in url:
                page = 2 if url.endswith("?page=2") else 1
                return R([{"ref": "refs/tags/" + t} for t in refs[page]], '<%s?page=2>; rel="next"' % url if page == 1 else "")
            tag = url.rsplit("/", 1)[1]
            if tag not in rels:
                raise UE.HTTPError(url, 404, "not found", {}, None)
            return R(rels[tag])
        with mock.patch.object(SP.urllib.request, "urlopen", urlopen):
            self.assertEqual(SP.find_newest("o/b", token="t"), ("sdk-0.6.10", (0, 6, 10)))
        asked = [u.rsplit("/", 1)[1] for u, a in seen if "/releases/tags/" in u and not a]
        self.assertEqual(asked, ["sdk-0.7.0", "sdk-0.6.10"])
        self.assertFalse(any("00.7.0" in u or "0609727b" in u for u, _ in seen))
        print("PASS T321 M2: find_newest reads every sdk- tag from git matching-refs (all pages), asks releases/tags highest first and drops a refused token")

    def test_committed_pin_when_it_is_the_newest_or_unreadable(self):
        for rels in ([release("sdk-0.6.4"), release("sdk-0.6.3")], [release("sdk-0.6.3")], [], [release("sdk-0.6.9", draft=True)]):
            r = self.res(rels)
            self.assertEqual((r["sdk_pin"], r["sdk_pin_sha256"], r["sdk_pin_source"], r["sdk_pin_moved"]), ("sdk-0.6.4", "a" * 64, "committed", "no"))
        for err in (OSError("no network"), SystemExit("sdk_pin: cannot download"), ValueError("bad json")):
            r = self.res(err)
            self.assertEqual((r["sdk_pin"], r["sdk_pin_source"], r["sdk_pin_moved"]), ("sdk-0.6.4", "offline", "no"))
            self.assertIn("could not be read", r["sdk_pin_note"])
        r = self.res([release("sdk-0.6.5")], sums=lambda repo, tag: {})
        self.assertEqual((r["sdk_pin"], r["sdk_pin_source"]), ("sdk-0.6.4", "committed"))
        print("PASS T303 D10: the committed sdk.pin is used when it is the newest release, when the builds repository lists nothing newer, or when it cannot be read (no red)")

    def test_use_writes_one_release_for_the_whole_run(self):
        """every job takes the release the dispatcher resolved (name and SHA-256); a release that changed since is refused"""
        tgz, _ = make_sdk("0.6.5")
        sha = SP.sha256(tgz)
        pin = os.path.join(tempfile.mkdtemp(), "sdk.pin")

        def download(repo, rel, name, dest):
            if name == "SHA256SUMS":
                open(dest, "w").write("%s  %s\n" % (sha, os.path.basename(tgz)))
            else:
                open(dest, "wb").write(open(tgz, "rb").read())
        with mock.patch.object(SP, "download", download), contextlib.redirect_stdout(io.StringIO()):
            open(pin, "w").write(open(os.path.join(ROOT, "sdk.pin")).read())
            before = SP.read_pin(pin)["sdk_release"]
            SP.use("sdk-0.6.5", sha, pin_path=pin)
            got = SP.read_pin(pin)
            self.assertEqual((before, got["sdk_release"], got["sdk_tarball_sha256"]), ("sdk-0.6.4", "sdk-0.6.5", sha))
            SP.use("sdk-0.6.5", sha, pin_path=pin)                   # the pin names it already: no change
            open(pin, "w").write(open(os.path.join(ROOT, "sdk.pin")).read())
            with self.assertRaises(SystemExit):
                SP.use("sdk-0.6.5", "0" * 64, pin_path=pin)        # the release holds another tarball than the dispatcher resolved: the run stops
        print("PASS T303 D10: a job takes the release and tarball SHA-256 the dispatcher resolved into its sdk.pin, and refuses a release that changed meanwhile")

    def plan(self, resolved, record):
        """the plan of a push that changes nothing (base = head), the run resolved `resolved`, the base's package recorded `record` (None: no package found)"""
        import plan as PL
        env = {k: v for k, v in os.environ.items() if k != "SDK_PIN"}
        with mock.patch.dict(os.environ, dict(env, SDK_PIN=resolved), clear=True):
            return PL.make("HEAD", "HEAD", "", branch="integration", sdk_record=lambda commit: record)

    def test_moved_once_after_a_new_release_then_quiet(self):
        """moved = newer than what the base was built against, not newer than the committed file: the apps are built once, the package then carries the new record"""
        first = self.plan("sdk-0.6.5", "sdk-0.6.4")
        self.assertTrue(first["sdk"]["moved"] and first["apps"]["core"] and first["apps"]["host"])
        self.assertFalse(first["docs_only"])
        quiet = self.plan("sdk-0.6.5", "sdk-0.6.5")          # the next run: its base's package (built by the run above) carries sdk-0.6.5 while sdk.pin still says 0.6.4
        self.assertFalse(quiet["sdk"]["moved"] or quiet["apps"]["core"] or quiet["apps"]["host"])
        self.assertEqual(quiet["sdk"]["release"], "sdk-0.6.5")
        print("PASS T303 D10: a new release moves once (core and host apps built, as a changed sdk.pin), the next run whose base carries the record is quiet")

    def test_base_without_a_record_moves_once(self):
        p = self.plan("sdk-0.6.4", "")
        self.assertTrue(p["sdk"]["moved"] and p["apps"]["core"])
        self.assertIn("moved once", p["sdk"]["note"])
        print("PASS T303 D10: a base package without the SDK record moves once")

    def test_without_any_base_package_the_committed_pin_decides(self):
        committed = SP.read_pin()["sdk_release"]
        self.assertFalse(self.plan(committed, None)["sdk"]["moved"])
        self.assertTrue(self.plan(committed + "9", None)["sdk"]["moved"])
        import plan as PL
        env = {k: v for k, v in os.environ.items() if k != "SDK_PIN"}
        with mock.patch.dict(os.environ, env, clear=True):
            self.assertIsNone(PL.make("HEAD", "HEAD", "", branch="integration")["sdk"])         # a local plan resolves no release
        print("PASS T303 D10: no package of the base found: moved = differs from the committed sdk.pin")

    def test_sdk_record_of_a_base(self):
        import base_cor
        zips = {}

        def zipped(text):
            b = io.BytesIO()
            with __import__("zipfile").ZipFile(b, "w") as z:
                z.writestr("sdk_release", text)
            return b.getvalue()

        def getter(runs, arts):
            def get(path):
                if "/runs?" in path or path.startswith("actions/workflows"):
                    return {"workflow_runs": [{"id": i, "created_at": "2026-12-%02d" % i} for i in runs]}
                return {"artifacts": [dict(a, archive_download_url="u%s" % a["name"]) for a in arts[int(path.split("/")[2])]]}
            return get
        dl = lambda url: zipped("sdk-0.6.5\n")      # noqa: E731
        rec = {"name": "sdk-record"}
        self.assertEqual(base_cor.sdk_record("c" * 40, get=getter([1], {1: [{"name": "package"}, rec]}), dl=dl), "sdk-0.6.5")
        self.assertEqual(base_cor.sdk_record("c" * 40, get=getter([1], {1: [{"name": "package"}]}), dl=dl), "")          # a package from before the record
        self.assertIsNone(base_cor.sdk_record("c" * 40, get=getter([1], {1: []}), dl=dl))                                   # no package
        self.assertIsNone(base_cor.sdk_record("c" * 40, get=getter([1], {1: [dict(rec, expired=True)]}), dl=dl))
        self.assertIsNone(base_cor.sdk_record("none", get=getter([], {})))
        print("PASS T303 D10: the record of a base is read from the artifact sdk-record of its newest run; a package without it is \"\", no package is None")

    def test_dispatch_wiring(self):
        import yaml
        jobs = yaml.safe_load(open(os.path.join(ROOT, ".github", "workflows", "matrix.yml")))["jobs"]
        names = [s.get("name", "") for s in jobs["dispatch"]["steps"]]
        self.assertLess(names.index("SDK release of this run (T303 D10)"), names.index("3 What has changed (the plan)"))     # before the plan reads it
        self.assertIn("sdk_pin", jobs["dispatch"]["outputs"])
        use = [s for s in jobs["sdk-pin"]["steps"] if "--use" in s.get("run", "")]
        self.assertTrue(use and "needs.dispatch.outputs.sdk_pin" in use[0]["env"]["SDK_PIN"])
        self.assertNotIn("pull-requests", json.dumps(jobs["sdk-pin-push"]))
        self.assertIn("sdk_pin", jobs["package"]["env"]["SDK_PIN"])          # the package records the release its core apps were built against
        self.assertTrue([st for st in jobs["package"]["steps"] if "sdk-record" in json.dumps(st.get("with", {}))])
        self.assertIn('"sdk_release": os.environ.get("SDK_PIN"', open(os.path.join(ROOT, "ci", "package.sh")).read())


if __name__ == "__main__":
    unittest.main()
