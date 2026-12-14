#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""T239.4.5: the registry step of a v* tag. The entries of a published pre-release of the builds repository go to the registry by pull requests from the maintainer's own
account, signed when his key is set. Copied and adapted from the blueprint's tools/registry_publish.py (T279.1): same signature namespace, same pull request mechanics.

  ci/registry_publish.py <release tag> [--dry-run DIR] [--local DIR]
    <release tag>  the pre-release of $MC_BUILDS_REPO, e.g. v0.3.3-1a2b3c4d
    --dry-run DIR  write the registry files to DIR and send nothing
    --local DIR    the release's files are already in DIR (a read-only download; no API, no draft check): dry runs and tests
    env  GH_TOKEN         optional, reads of the releases API only (the assets are public)
         REGISTRY_TOKEN   a fine-grained token of the maintainer's account (contents and pull requests on his fork of the registry); without it nothing is sent
         REGISTRY_SSH_KEY a private SSH key (a secret); without it the pull requests are unsigned
         MC_BUILDS_REPO, MC_REGISTRY (defaults ci/pkg.env), BUILDS_API (tests)

1. The release must be published (not a draft) and hold registry-entry.json and SHA256SUMS; each file an entry names is downloaded and compared with GitHub's digest, SHA256SUMS
   and the entry (ci/registry_entry.py check). Nothing is added to the release or changed in it.
2. Per id one cores/<id>.toml (one table per part). A core's entry is signed when REGISTRY_SSH_KEY is set: `ssh-keygen -Y sign -n trx64u-mc-registry` writes cores/<id>.toml.sig.
   The host entry (kind host) is NEVER signed: the registry never merges it by itself (T239.4.5 S9), Alex does.
3. With REGISTRY_TOKEN: the maintainer's fork of the registry (made when missing, its default branch brought up to the registry's), a branch entry-<id>-<version>, the files,
   one pull request per id. Without REGISTRY_TOKEN the files are written (to ./registry-out, or DIR) and no pull request is opened; the step ends green.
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


def verify(d):
    entries = R.load(os.path.join(d, "registry-entry.json"))
    bad = R.check(entries, d)
    if bad:
        die("the entries are not the release's files:\n  " + "\n  ".join(bad))
    if os.path.basename(os.path.join(d, "registry-entry.json")) in R.sums_of(d) and R.sums_of(d)["registry-entry.json"] != R.sha256(os.path.join(d, "registry-entry.json")):
        die("registry-entry.json is not the file SHA256SUMS names")
    return entries


def plan(entries, token, key):
    """What the step does, per id: [{id, kind, version, signed, pull_request}]. Pure; the host entry is never signed (S9), no key = unsigned (S7), no token = no pull request."""
    out = []
    for cid in dict.fromkeys(e["id"] for e in entries):
        es = [e for e in entries if e["id"] == cid]
        kinds = {e["kind"] for e in es}
        if len(kinds) != 1:
            die("%s has entries of two kinds" % cid)
        kind = kinds.pop()
        out.append({"id": cid, "kind": kind, "version": es[0]["version"], "parts": sorted(e["part"] for e in es),
                    "signed": kind == "core" and bool(key), "pull_request": bool(token)})
    return out


def sign(path, key):
    with tempfile.TemporaryDirectory() as td:
        k = os.path.join(td, "key")
        fd = os.open(k, os.O_WRONLY | os.O_CREAT, 0o600)
        os.write(fd, key.encode() + (b"" if key.endswith("\n") else b"\n"))
        os.close(fd)
        r = subprocess.run(["ssh-keygen", "-Y", "sign", "-f", k, "-n", NAMESPACE, path], capture_output=True, text=True)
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


def pull_request(api, reg, cid, es, files):
    me = api.call("GET", "user")["login"]
    base = api.call("GET", "repos/%s" % reg)["default_branch"]
    fork = "%s/%s" % (me, reg.split("/")[1])
    if not api.call("GET", "repos/%s" % fork):
        api.call("POST", "repos/%s/forks" % reg, {"default_branch_only": True})
        for _ in range(30):
            if api.call("GET", "repos/%s/git/ref/heads/%s" % (fork, base)):
                break
            time.sleep(5)
    api.call("POST", "repos/%s/merge-upstream" % fork, {"branch": base})
    head = api.call("GET", "repos/%s/git/ref/heads/%s" % (reg, base))["object"]["sha"]
    ver = es[0]["version"]
    branch = re.sub(r"[^A-Za-z0-9._-]", "-", "entry-%s-%s" % (cid, ver))
    if api.call("GET", "repos/%s/git/ref/heads/%s" % (fork, branch)):
        api.call("PATCH", "repos/%s/git/refs/heads/%s" % (fork, branch), {"sha": head, "force": True})
    else:
        api.call("POST", "repos/%s/git/refs" % fork, {"ref": "refs/heads/" + branch, "sha": head})
    for dest, src in files:
        cur = api.call("GET", "repos/%s/contents/%s?ref=%s" % (fork, dest, branch))
        body = {"message": "%s %s: %s" % (cid, ver, dest), "branch": branch, "content": base64.b64encode(open(src, "rb").read()).decode()}
        if cur:
            body["sha"] = cur["sha"]
        api.call("PUT", "repos/%s/contents/%s" % (fork, dest), body)
    pr = api.call("POST", "repos/%s/pulls" % reg, {
        "title": "%s %s (%s)" % (cid, ver, ", ".join(sorted(e["part"] for e in es))), "head": "%s:%s" % (me, branch), "base": base,
        "body": "Entry of `%s` %s from %s, release `%s`: %s.%s" % (
            cid, ver, es[0]["repository"], es[0]["tag"], ", ".join("%s %d bytes sha256 `%s`" % (e["file"], e["size"], e["sha256"]) for e in es),
            " Signed (namespace %s)." % NAMESPACE if len(files) > 1 else " Unsigned.")})
    print("registry_publish: %s: %s" % (cid, pr.get("html_url")))


def opt(a, name):
    return a[a.index(name) + 1] if name in a and a.index(name) + 1 < len(a) else None


def main(a):
    if not a or a[0].startswith("-"):
        raise SystemExit(__doc__)
    tag, dry, local = a[0], opt(a, "--dry-run"), opt(a, "--local")
    token, key = os.environ.get("REGISTRY_TOKEN", ""), os.environ.get("REGISTRY_SSH_KEY", "")
    pk = env_file(os.path.join(HERE, "pkg.env"))
    reg = os.environ.get("MC_REGISTRY") or pk["MC_REGISTRY"]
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
        entries = verify(d)
        steps = plan(entries, "" if dry else token, key)
        out = dry or (os.path.join(os.getcwd(), "registry-out") if not token else os.path.join(td, "out"))
        os.makedirs(os.path.join(out, "cores"), exist_ok=True)
        if not key:
            print("registry_publish: no REGISTRY_SSH_KEY: the entries go unsigned (the registry leaves them for its owner)")
        api = Gh(os.environ.get("REGISTRY_API", "https://api.github.com"), token) if token and not dry else None
        for s in steps:
            es = [e for e in entries if e["id"] == s["id"]]
            entry = os.path.join(out, "cores", s["id"] + ".toml")
            with open(entry, "w") as f:
                f.write(R.toml(entries, s["id"]))
            files = [("cores/%s.toml" % s["id"], entry)]
            if s["signed"]:
                files.append(("cores/%s.toml.sig" % s["id"], sign(entry, key)))
            print("registry_publish: %s %s %s: %s, %s" % (s["id"], s["version"], "/".join(s["parts"]), "signed" if s["signed"] else "unsigned",
                                                          "pull request" if s["pull_request"] else "no pull request"))
            if api:
                pull_request(api, reg, s["id"], es, files)
        if not api:
            print("registry_publish: %d entries written to %s, no pull request opened%s" % (len(steps), out, "" if dry or token else " (no REGISTRY_TOKEN)"))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
