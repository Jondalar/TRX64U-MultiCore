#!/usr/bin/env python3
"""T303 D10: the commits that move the SDK pin after the run on main published a release (job sdk-pin-push of .github/workflows/matrix.yml).
No pull request and no merge step (Alex, 2026-12-16: "When we make an SDK release, it shall apply automatically at the next build.").

  ci/sdk_pin_push.py --release sdk-<version> --sha FULL-SHA [--checkout DIR] [--only self|example]
    self     one commit on integration of this repository whose only change is sdk.pin, written by tools/sdk_pin.py <release> ("sdk.pin: <release> (T303 D10)", author
             and committer github-actions[bot]); then the pipeline is started on integration (workflow_dispatch, no inputs: their defaults) - a push made with GITHUB_TOKEN
             starts no run - and that run builds our cores and the host app against the new pin
    example  one commit on main of trx64-mc/core-example: the sync from this commit (its tools/sync_from_multicore.py <sha> --multicore <checkout>; docs/upstream/upkeep.md
             there) and its own tools/sdk_pin.py <release>. A push made with an App token starts the example's workflows by itself.
    --checkout is this repository's checkout of the commit (default: the one this file sits in).

The pushes (the actor must bypass the branch ruleset, set on GitHub by the maintainer):
    self     the run's own GITHUB_TOKEN, i.e. the actor `github-actions[bot]`, to refs/heads/integration (the job has contents and actions write)
    example  an installation token of the organization's GitHub App trx64-mc-publisher (REGISTRY_APP_ID, REGISTRY_APP_KEY; T303 D9) for trx64-mc/core-example alone, contents
             write, minted as the registry's tools/publish_entry.py does (app_jwt, app_token); the actor is that App, to refs/heads/main
A push rejected as non-fast-forward (another commit landed meanwhile) is repeated on the new head: fetch, redo the change, push, at most 3 times.
A target without a credential is skipped with a warning (and a line in the run's summary); a failure is an error: the release is published either way and the pin is
moved by hand (tools/sdk_pin.py <release>). A pin that already names the release makes no commit. Exit 1 only when a target that had a credential failed.
"""
import argparse
import base64
import json
import os
import re
import subprocess
import sys
import tempfile
import time
import urllib.error
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
SELF = "Jondalar/TRX64U-MultiCore"
EXAMPLE = "trx64-mc/core-example"
RELEASE_OK = re.compile(r"^sdk-[0-9]+\.[0-9]+\.[0-9]+(-[0-9a-f]{8})?$")
API = "https://api.github.com"


class PrError(Exception):
    def __init__(self, msg, full=""):
        super().__init__(msg)
        self.full = full or msg


def b64u(b):
    return base64.urlsafe_b64encode(b).rstrip(b"=").decode()


def app_jwt(app_id, pem, now=None):
    """The App's JWT (RS256, 9 minutes) signed by openssl; the key goes through a 0600 file in a temporary directory, never argv (as the registry's tools/publish_entry.py)."""
    now = int(time.time() if now is None else now)
    head = b64u(json.dumps({"alg": "RS256", "typ": "JWT"}, separators=(",", ":")).encode())
    body = b64u(json.dumps({"iat": now - 60, "exp": now + 540, "iss": str(app_id)}, separators=(",", ":")).encode())
    with tempfile.TemporaryDirectory() as td:
        k = os.path.join(td, "key.pem")
        fd = os.open(k, os.O_WRONLY | os.O_CREAT | os.O_EXCL, 0o600)
        with os.fdopen(fd, "wb") as f:
            f.write(pem.encode() + (b"" if pem.endswith("\n") else b"\n"))
        try:
            r = subprocess.run(["openssl", "dgst", "-sha256", "-sign", k], input=(head + "." + body).encode(), capture_output=True)
        except FileNotFoundError:
            raise PrError("openssl is not installed in this environment: no App token")
    if r.returncode:
        raise PrError("openssl could not sign with the App's key: %s" % r.stderr.decode(errors="replace").strip()[:200])
    return head + "." + body + "." + b64u(r.stdout)


def call(method, url, token, body=None):
    hdr = {"Accept": "application/vnd.github+json", "Authorization": "Bearer " + token, "User-Agent": "trx64-sdk-pin-push"}
    data = json.dumps(body).encode() if body is not None else None
    if data is not None:
        hdr["Content-Type"] = "application/json"
    try:
        with urllib.request.urlopen(urllib.request.Request(url, data=data, headers=hdr, method=method), timeout=60) as r:
            raw = r.read()
            return json.loads(raw) if raw else {}
    except urllib.error.HTTPError as e:
        raise PrError("%s %s: HTTP %d %s" % (method, url, e.code, e.read()[:300].decode("utf-8", "replace")))
    except (urllib.error.URLError, OSError) as e:
        raise PrError("%s %s: %s" % (method, url, e))


def app_token(app_id, pem, repo, api=API):
    """An installation token of the App for repo alone (contents write); PrError when the App is not installed there."""
    jwt = app_jwt(app_id, pem)
    inst = call("GET", "%s/repos/%s/installation" % (api, repo), jwt)
    tok = call("POST", "%s/app/installations/%d/access_tokens" % (api, inst["id"]), jwt,
               {"repositories": [repo.split("/")[1]], "permissions": {"contents": "write"}})
    if not tok.get("token"):
        raise PrError("the App's installation %d gave no token for %s" % (inst["id"], repo))
    return tok["token"]


def credential(target, env, mint=app_token):
    """(token, where it came from) for the target, or (None, why not)"""
    if target == "self":
        t = env.get("GITHUB_TOKEN", "")
        return (t, "the run's GITHUB_TOKEN") if t else (None, "no run token")
    if env.get("REGISTRY_APP_ID") and env.get("REGISTRY_APP_KEY"):
        try:
            return mint(env["REGISTRY_APP_ID"], env["REGISTRY_APP_KEY"], EXAMPLE), "the App trx64-mc-publisher (REGISTRY_APP_ID, REGISTRY_APP_KEY)"
        except (PrError, KeyError, OSError) as e:
            return None, "the App has no installation token for %s: %s" % (EXAMPLE, e)
    return None, "no REGISTRY_APP_ID and REGISTRY_APP_KEY"


def git(*a, cwd, token=None):
    env = None
    if token:       # the header goes through git's environment config, not argv (argv is visible to every process on the runner)
        env = dict(os.environ, GIT_CONFIG_COUNT="1", GIT_CONFIG_KEY_0="http.https://github.com/.extraheader",
                   GIT_CONFIG_VALUE_0="AUTHORIZATION: basic " + base64.b64encode(("x-access-token:" + token).encode()).decode())
    r = subprocess.run(["git"] + list(a), cwd=cwd, capture_output=True, text=True, env=env)
    if r.returncode:
        raise PrError("git %s: %s" % (a[0], r.stderr.strip()[-300:]), r.stderr)
    return r.stdout


def run(*a, cwd):
    r = subprocess.run(list(a), cwd=cwd, capture_output=True, text=True)
    if r.returncode:
        raise PrError("%s: %s" % (" ".join(a), (r.stderr or r.stdout).strip()[-300:]))
    return r.stdout


def retry(fn, tries=4, wait=10):
    for i in range(tries):
        try:
            return fn()
        except PrError:
            if i == tries - 1:
                raise
            time.sleep(wait)


def dispatch_pipeline(repo, token, branch, api=API):
    """A push made with GITHUB_TOKEN starts no run; a workflow_dispatch made with it does. pipeline.yml's one input (extra) has a default: none are passed."""
    call("POST", "%s/repos/%s/actions/workflows/pipeline.yml/dispatches" % (api, repo), token, {"ref": branch})


BOT = ("github-actions[bot]", "41898282+github-actions[bot]@users.noreply.github.com")
PIPELINE = ("trx64-pipeline", "trx64-pipeline@users.noreply.github.com")
TRIES = 3


def commit_text(target, release, sha):
    if target == "self":
        return "sdk.pin: %s (T303 D10)" % release
    return ("Sync from TRX64U-MultiCore %s, sdk.pin %s\n\nThe run of the push to main of TRX64U-MultiCore (commit `%s`) published the SDK release `%s` (T303 D10). "
            "`tools/sync_from_multicore.py %s` and `tools/sdk_pin.py %s` in one commit (T279.1 D19)." % (sha[:8], release, sha, release, sha, release))


def make_commit(target, release, sha, checkout, work):
    """change the tree in work as the target needs; True when there is something to commit"""
    if target == "self":
        retry(lambda: run(sys.executable, "-I", "tools/sdk_pin.py", release, cwd=work))
        changed = [l[3:] for l in git("status", "--porcelain", cwd=work).splitlines()]
        if changed not in ([], ["sdk.pin"]):
            raise PrError("the pin moved more than sdk.pin: %s" % changed)
    else:
        run(sys.executable, "-I", "tools/sync_from_multicore.py", sha, "--multicore", checkout, cwd=work)
        retry(lambda: run(sys.executable, "-I", "tools/sdk_pin.py", release, cwd=work))
    return bool(git("status", "--porcelain", cwd=work).strip())


def push_commit(target, release, sha, token, checkout, url):
    """commit on the head of the base branch and push it; True when pushed, False when the pin was current already"""
    base = "integration" if target == "self" else "main"
    who = BOT if target == "self" else PIPELINE
    work = tempfile.mkdtemp(prefix="sdkpin-push-")
    git("clone", "--quiet", "--branch", base, "--depth", "50", url, work, cwd=tempfile.gettempdir(), token=token)
    for attempt in range(TRIES):
        if attempt:         # another commit landed on the branch: start again from its head
            git("fetch", "--quiet", "--depth", "50", "origin", base, cwd=work, token=token)
            git("reset", "--quiet", "--hard", "FETCH_HEAD", cwd=work)
        if not make_commit(target, release, sha, checkout, work):
            return False
        git("add", "sdk.pin" if target == "self" else "-A", cwd=work)
        git("-c", "user.name=" + who[0], "-c", "user.email=" + who[1], "commit", "-q", "-m", commit_text(target, release, sha), cwd=work)
        try:
            git("push", "-q", "origin", "HEAD:refs/heads/" + base, cwd=work, token=token)
            return True
        except PrError as e:
            if attempt == TRIES - 1 or not re.search(r"non-fast-forward|fetch first", e.full):
                raise
    return False


def main(argv=None, env=None, urls=None, mint=app_token, api=API):
    env = os.environ if env is None else env
    ap = argparse.ArgumentParser()
    ap.add_argument("--release", required=True)
    ap.add_argument("--sha", required=True)
    ap.add_argument("--checkout", default=ROOT)
    ap.add_argument("--only", choices=("self", "example"))
    args = ap.parse_args(argv)
    if not RELEASE_OK.match(args.release) or not re.match(r"^[0-9a-f]{40}$", args.sha):
        raise PrError("release or commit is malformed")
    red = False
    for target in ([args.only] if args.only else ["self", "example"]):
        repo = SELF if target == "self" else EXAMPLE
        token, why = credential(target, env, mint)
        if not token:
            print("::warning::sdk pin push to %s skipped: %s. The release %s is published; move the pin by hand (tools/sdk_pin.py %s)." % (
                repo, why, args.release, args.release))
            print("skipped %s: %s" % (target, why))
            continue
        url = (urls or {}).get(target) or "https://github.com/%s.git" % repo
        try:
            if not push_commit(target, args.release, args.sha, token, args.checkout, url):
                print("%s: nothing to commit, the pin is already %s" % (target, args.release))
                continue
            print("%s: the pin %s is committed to %s (credential: %s)" % (target, args.release, "integration" if target == "self" else "main", why))
            if target == "self":
                dispatch_pipeline(repo, token, "integration", api)
                print("self: the pipeline is started on integration (workflow_dispatch)")
        except PrError as e:
            print("::error::sdk pin push to %s failed: %s" % (repo, e))
            red = True
    return 1 if red else 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except PrError as e:
        print("ci/sdk_pin_push.py: %s" % e, file=sys.stderr)
        sys.exit(1)
