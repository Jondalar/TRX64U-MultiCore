#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""T239.4.5: the registry step of a v* tag. The entries of a published pre-release of the builds repository go to the registry by pull requests, signed when the key is set.
Copied and adapted from the blueprint's tools/registry_publish.py (T279.1): same signature namespace, same pull request mechanics.

  ci/registry_publish.py <release tag> [--dry-run DIR] [--local DIR]
    <release tag>  the pre-release of $MC_BUILDS_REPO, e.g. v0.3.3-1a2b3c4d
    --dry-run DIR  write the registry files to DIR and send nothing
    --local DIR    the release's files are already in DIR (a read-only download; no API, no draft check): dry runs and tests
    env  GH_TOKEN         optional, reads of the releases API only (the assets are public)
         REGISTRY_APP_ID, REGISTRY_APP_KEY  the organization's GitHub App (T239.4 D20, T239.4.5 D11; Alex's repositories): a short-lived installation token; the
                          branch goes into the registry itself and the app is the pull request's author. Wins over REGISTRY_TOKEN.
         REGISTRY_TOKEN   any other maintainer: a classic token of his account with the scope public_repo (a fine-grained token cannot open a pull request in a
                          repository of an owner the user is not a member of); the branch goes into his fork. Without either nothing is sent
         REGISTRY_SSH_KEY a private SSH key (a secret); without it the pull requests are unsigned
         MC_BUILDS_REPO, MC_REGISTRY (defaults ci/pkg.env), BUILDS_API (tests)

1. The release must be published (not a draft) and hold registry-entry.json and SHA256SUMS; each file an entry names is downloaded and compared with GitHub's digest, SHA256SUMS
   and the entry (ci/registry_entry.py check). Nothing is added to the release or changed in it.
2. Per id one cores/<id>.toml (one table per part). A core's entry is signed when REGISTRY_SSH_KEY is set: `ssh-keygen -Y sign -n trx64u-mc-registry` writes cores/<id>.toml.sig.
   The host entry (kind host) is NEVER signed: the registry never merges it by itself (T239.4.5 S9), Alex does.
3. With the app: a branch entry-<tag>-<bundle> in the registry, the files, a pull request (an open one of the same head is reused). With REGISTRY_TOKEN instead (the account must be
   MC_REGISTRY_MAINTAINER): the same from the maintainer's fork of the registry (made when missing, its default branch brought up to the registry's). D6: the core entries go in pull
   requests of at most 10 entries, the host entry in one of its own. A failed bundle does not stop the others; the step ends red with the list. With neither the files are written (to
   ./registry-out, or DIR) and no pull request is opened; the step ends green (a ::warning:: inside GitHub Actions).
"""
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
sys.path.insert(0, HERE)
import registry_entry as R  # noqa: E402
from fetch_bits import Api as ReleaseApi, FetchError, env_file  # noqa: E402

NAMESPACE = "trx64u-mc-registry"


def die(msg):
    raise SystemExit("registry_publish: " + msg)


def fetch(tag, d, api):
    """The release's registry-entry.json, SHA256SUMS and the files the entries name, into d; returns the entries. Draft, a missing file or a mismatch: stop."""
    rel = api.release(tag)
    if rel.get("draft"):
        die("%s is a draft, not a published release" % tag)
    assets = {a["name"]: a for a in rel.get("assets", [])}
    for n in ("registry-entry.json", "SHA256SUMS"):
        if n not in assets:
            die("%s has no %s" % (tag, n))

    def get(n):
        got = api.download(assets[n]["browser_download_url"], os.path.join(d, n))
        listed = (assets[n].get("digest") or "")[7:]
        if listed and listed != got:
            die("%s: the download has SHA-256 %s, GitHub lists %s" % (n, got, listed))

    get("SHA256SUMS")
    get("registry-entry.json")
    entries = R.load(os.path.join(d, "registry-entry.json"))
    for e in entries:
        if e["file"] not in assets:
            die("%s has no asset %s that an entry names" % (tag, e["file"]))
        get(e["file"])
    return entries


def verify(d, builds=None):
    entries = R.load(os.path.join(d, "registry-entry.json"))
    bad = R.check(entries, d, builds=builds)
    if bad:
        die("the entries are not the release's files:\n  " + "\n  ".join(bad))
    if os.path.basename(os.path.join(d, "registry-entry.json")) in R.sums_of(d) and R.sums_of(d)["registry-entry.json"] != R.sha256(os.path.join(d, "registry-entry.json")):
        die("registry-entry.json is not the file SHA256SUMS names")
    return entries


MAX_PER_PR = 10          # T239.4.5 D6: the registry merges a signed pull request of at most 10 entries by itself (T239.4.1)
PAUSE = 1.0              # seconds between write calls (GitHub's secondary rate limit)


def plan(entries, token, key):
    """What the step does (T239.4.5 D6): [{name, kind, ids, signed, pull_request}]. The core ids, in order, go in pull requests of at most 10; the host entry is one pull request of its own.
    Pure; the host entry is never signed (S9), no key = unsigned (S7), no token = no pull request."""
    kinds = {}
    for e in entries:
        kinds.setdefault(e["id"], set()).add(e["kind"])
    for cid, k in kinds.items():
        if len(k) != 1:
            die("%s has entries of two kinds" % cid)
    cores = [c for c, k in kinds.items() if k == {"core"}]
    hosts = [c for c, k in kinds.items() if k == {"host"}]
    out = []
    for i in range(0, len(cores), MAX_PER_PR):
        out.append({"name": "cores-%d" % (i // MAX_PER_PR + 1), "kind": "core", "ids": cores[i:i + MAX_PER_PR], "signed": bool(key), "pull_request": bool(token)})
    for h in hosts:
        out.append({"name": h, "kind": "host", "ids": [h], "signed": False, "pull_request": bool(token)})
    return out


def sign(path, key):
    if os.path.exists(path + ".sig"):
        os.remove(path + ".sig")        # ssh-keygen -Y sign will not overwrite (a second dry run into the same DIR)
    with tempfile.TemporaryDirectory() as td:
        k = os.path.join(td, "key")
        fd = os.open(k, os.O_WRONLY | os.O_CREAT, 0o600)
        os.write(fd, key.encode() + (b"" if key.endswith("\n") else b"\n"))
        os.close(fd)
        try:
            r = subprocess.run(["ssh-keygen", "-Y", "sign", "-f", k, "-n", NAMESPACE, path], capture_output=True, text=True)
        except FileNotFoundError:
            die("ssh-keygen is not installed in this environment: the entries cannot be signed")
        if r.returncode != 0:
            die("ssh-keygen -Y sign: %s" % r.stderr.strip())
    return path + ".sig"


class Gh:
    """The registry's API with the maintainer's token; call() gives the JSON, None for a 404."""

    def __init__(self, base, token):
        self.base, self.token = base.rstrip("/"), token

    def call(self, method, path, body=None):
        req = urllib.request.Request("%s/%s" % (self.base, path), method=method, data=None if body is None else json.dumps(body).encode(),
                                     headers={"Authorization": "Bearer " + self.token, "Accept": "application/vnd.github+json", "User-Agent": "trx64-registry"})
        try:
            with urllib.request.urlopen(req, timeout=60) as r:
                raw = r.read()
                return json.loads(raw) if raw else {}
        except urllib.error.HTTPError as e:
            if e.code == 404:
                return None
            die("%s %s: HTTP %d %s" % (method, path, e.code, e.read()[:200].decode("utf-8", "replace")))


def b64url(raw):
    return base64.urlsafe_b64encode(raw).rstrip(b"=").decode()


def app_jwt(app_id, pem, now=None):
    """The app's JWT (RS256, 9 minutes), signed by openssl with the private key; the key goes through a 0600 file in a temporary directory, never argv."""
    now = int(time.time()) if now is None else now
    head = b64url(json.dumps({"alg": "RS256", "typ": "JWT"}, separators=(",", ":")).encode())
    body = b64url(json.dumps({"iat": now - 60, "exp": now + 540, "iss": str(app_id)}, separators=(",", ":")).encode())
    with tempfile.TemporaryDirectory() as td:
        k = os.path.join(td, "key.pem")
        fd = os.open(k, os.O_WRONLY | os.O_CREAT, 0o600)
        os.write(fd, pem.encode() + (b"" if pem.endswith("\n") else b"\n"))
        os.close(fd)
        try:
            r = subprocess.run(["openssl", "dgst", "-sha256", "-sign", k], input=("%s.%s" % (head, body)).encode(), capture_output=True)
        except FileNotFoundError:
            die("openssl is not installed in this environment: no app token")
        if r.returncode != 0:
            die("openssl could not sign with REGISTRY_APP_KEY: %s" % r.stderr.decode("utf-8", "replace").strip()[:200])
    return "%s.%s.%s" % (head, body, b64url(r.stdout))


def app_token(base, reg, app_id, pem, gh=None):
    """(installation token for the registry alone, the app's bot login). The installation is the one on the registry (GET repos/<reg>/installation)."""
    gh = gh or Gh
    jwt = gh(base, app_jwt(app_id, pem))
    inst = jwt.call("GET", "repos/%s/installation" % reg)
    if not inst:
        die("the app %s is not installed on %s" % (app_id, reg))
    slug = (jwt.call("GET", "app") or {}).get("slug") or inst.get("app_slug")
    tok = jwt.call("POST", "app/installations/%d/access_tokens" % inst["id"], {"repositories": [reg.split("/")[1]]})
    if not tok or not tok.get("token"):
        die("the app's installation %d gave no token for %s" % (inst["id"], reg))
    return tok["token"], "%s[bot]" % slug


def login(api, maintainer):
    """The token's account; it must be the maintainer the entries name (and maintainers.toml of the registry lists), else nothing is sent."""
    me = api.call("GET", "user")["login"]
    if me.lower() != maintainer.lower():
        die("the token belongs to %s, the entries name %s as maintainer (MC_REGISTRY_MAINTAINER): no pull request is opened" % (me, maintainer))
    return me


def pull_request(api, reg, me, branch, title, body, files, pause=None, direct=False):
    """One pull request: a branch from the registry's head, the files, the pull request (an open one for the same head is reused: a re-run updates the branch).
    direct (the app, T239.4.5 D11): the branch is in the registry itself; else in the fork of `me`."""
    pause = PAUSE if pause is None else pause
    base = api.call("GET", "repos/%s" % reg)["default_branch"]
    if direct:
        fork, owner = reg, reg.split("/")[0]
    else:
        fork, owner = "%s/%s" % (me, reg.split("/")[1]), me
        if not api.call("GET", "repos/%s" % fork):
            api.call("POST", "repos/%s/forks" % reg, {"default_branch_only": True})
            for _ in range(30):
                if api.call("GET", "repos/%s/git/ref/heads/%s" % (fork, base)):
                    break
                time.sleep(5)
        api.call("POST", "repos/%s/merge-upstream" % fork, {"branch": base})
    head = api.call("GET", "repos/%s/git/ref/heads/%s" % (reg, base))["object"]["sha"]
    branch = re.sub(r"[^A-Za-z0-9._-]", "-", branch)
    if api.call("GET", "repos/%s/git/ref/heads/%s" % (fork, branch)):
        api.call("PATCH", "repos/%s/git/refs/heads/%s" % (fork, branch), {"sha": head, "force": True})
    else:
        api.call("POST", "repos/%s/git/refs" % fork, {"ref": "refs/heads/" + branch, "sha": head})
    for dest, src in files:
        cur = api.call("GET", "repos/%s/contents/%s?ref=%s" % (fork, dest, branch))
        put = {"message": "%s: %s" % (title, dest), "branch": branch, "content": base64.b64encode(open(src, "rb").read()).decode()}
        if cur:
            put["sha"] = cur["sha"]
        api.call("PUT", "repos/%s/contents/%s" % (fork, dest), put)
        time.sleep(pause)
    open_prs = api.call("GET", "repos/%s/pulls?head=%s:%s&state=open" % (reg, owner, branch)) or []
    if open_prs:
        pr = open_prs[0]
        api.call("PATCH", "repos/%s/pulls/%d" % (reg, pr["number"]), {"title": title, "body": body})
        print("registry_publish: %s: pull request %s updated" % (branch, pr.get("html_url")))
        return pr.get("html_url")
    try:
        pr = api.call("POST", "repos/%s/pulls" % reg, {"title": title, "head": branch if direct else "%s:%s" % (me, branch), "base": base, "body": body})
    except SystemExit as e:
        if "No commits between" not in str(e):
            raise
        print("registry_publish: %s: the registry already holds these files (a re-run after the merge), no pull request" % branch)
        return None
    print("registry_publish: %s: %s" % (branch, pr.get("html_url")))
    return pr.get("html_url")


def main(a):
    if not a or a[0].startswith("-"):
        raise SystemExit(__doc__)
    tag, dry, local = a[0], opt(a, "--dry-run"), opt(a, "--local")
    token, key = os.environ.get("REGISTRY_TOKEN", ""), os.environ.get("REGISTRY_SSH_KEY", "")
    app_id, app_key = os.environ.get("REGISTRY_APP_ID", ""), os.environ.get("REGISTRY_APP_KEY", "")
    app = bool(app_id and app_key)
    pk = env_file(os.path.join(HERE, "pkg.env"))
    reg = os.environ.get("MC_REGISTRY") or pk["MC_REGISTRY"]
    maint = os.environ.get("MC_REGISTRY_MAINTAINER") or pk["MC_REGISTRY_MAINTAINER"]
    gha = bool(os.environ.get("GITHUB_ACTIONS"))
    with tempfile.TemporaryDirectory() as td:
        if local:
            d = local
        else:
            d = os.path.join(td, "release")
            os.makedirs(d)
            try:
                fetch(tag, d, ReleaseApi(os.environ.get("BUILDS_API", "https://api.github.com"), os.environ.get("MC_BUILDS_REPO") or pk["MC_BUILDS_REPO"],
                                         os.environ.get("GH_TOKEN", "")))
            except FetchError as e:
                die(str(e))
        entries = verify(d, os.environ.get("MC_BUILDS_REPO") or pk["MC_BUILDS_REPO"])
        sender = "" if dry else ("app" if app else token)
        steps = plan(entries, sender, key)
        rapi = os.environ.get("REGISTRY_API", "https://api.github.com")
        api, me = None, None
        if sender == "app":
            tok, me = app_token(rapi, reg, app_id, app_key)
            api = Gh(rapi, tok)
        elif sender:
            api = Gh(rapi, token)
            me = login(api, maint)
        out = dry or (os.path.join(td, "out") if api else os.path.join(os.getcwd(), "registry-out"))
        os.makedirs(os.path.join(out, "cores"), exist_ok=True)
        if not key:
            print("registry_publish: no REGISTRY_SSH_KEY: the entries go unsigned (the registry leaves them for its owner)")
        if api:
            print("registry_publish: pull requests to %s as %s (%s)" % (reg, me, "the app, a branch in the registry" if app else "a branch in the fork"))
        failed = []
        for s in steps:
            files = []
            for cid in s["ids"]:
                entry = os.path.join(out, "cores", cid + ".toml")
                with open(entry, "w") as f:
                    f.write(R.toml(entries, cid))
                files.append(("cores/%s.toml" % cid, entry))
                if s["signed"]:
                    files.append(("cores/%s.toml.sig" % cid, sign(entry, key)))
            print("registry_publish: %s (%s): %s, %s" % (s["name"], " ".join(s["ids"]), "signed" if s["signed"] else "unsigned", "pull request" if s["pull_request"] else "no pull request"))
            if api:
                es = [e for e in entries if e["id"] in s["ids"]]
                title = "%s (%s)" % (", ".join("%s %s" % (i, [e["version"] for e in es if e["id"] == i][0]) for i in s["ids"][:3]) + (" ..." if len(s["ids"]) > 3 else ""), tag)
                body = "Entries of %s from release `%s` of %s: %s.%s" % (", ".join("`%s`" % i for i in s["ids"]), tag, es[0]["repository"],
                                                                         ", ".join("%s %d bytes sha256 `%s`" % (e["file"], e["size"], e["sha256"]) for e in es),
                                                                         " Signed (namespace %s)." % NAMESPACE if s["signed"] else " Unsigned.")
                try:
                    pull_request(api, reg, me, "entry-%s-%s" % (tag, s["name"]), title, body, files, direct=app)
                except SystemExit as e:
                    failed.append("%s: %s" % (s["name"], e))
                    print("registry_publish: %s failed, going on: %s" % (s["name"], e))
        if failed:
            die("%d of %d pull requests failed:\n  %s" % (len(failed), len(steps), "\n  ".join(failed)))
        if not api:
            print("registry_publish: %d pull requests' files written to %s, none opened%s" % (len(steps), out, "" if dry or sender else " (no REGISTRY_APP_KEY or REGISTRY_TOKEN)"))
            if gha and not dry and not sender:
                print("::warning::registry: no REGISTRY_APP_KEY or REGISTRY_TOKEN, no pull request opened for %s; the files are in the artifact registry-out" % tag)
    return 0


def opt(a, name):
    return a[a.index(name) + 1] if name in a and a.index(name) + 1 < len(a) else None


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
