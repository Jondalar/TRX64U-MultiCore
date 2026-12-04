#!/usr/bin/env python3
"""trx64g.cor is out of the package for good (Alex, 2026-12-04, T285 D1). This check keeps it out: it fails for a file release/imports/trx64g*, for a line of
release/imports/* (pins, release.txt) that names trx64g, and for a line of the import, collect, package, promote and fetch code that names it.

  tools/check_no_trx64g.py             check this tree
  tools/check_no_trx64g.py --selftest  the checker against a scratch tree: a clean one passes; a trx64g.pin, a release.txt line, a package.sh line each turn it red

Not checked: documentation and specs (history), tests' fixtures, the REST code of the core app (it names trx64g as the reference behaviour of Gideon's application)."""
import os, re, subprocess, sys, tempfile

PAT = re.compile(r"trx64g", re.I)
CODE = ("ci/imports.py", "ci/collect.sh", "ci/package.sh", "ci/prerelease.sh", "ci/lane.sh", "ci/order.py", "ci/fetch_bits.py", "ci/promote.py", "tools/promote_package.py",
        "tools/release_mc.sh", "tools/release_notes_mc.py")


def files(root):
    try:
        out = subprocess.run(["git", "-C", root, "ls-files", "-z"], capture_output=True, check=True).stdout
        return [p for p in out.decode().split("\0") if p]
    except (OSError, subprocess.CalledProcessError):
        return [os.path.relpath(os.path.join(d, f), root) for d, _, fs in os.walk(root) for f in fs]


def check(root):
    bad = []
    for rel in files(root):
        if not os.path.isfile(os.path.join(root, rel)):
            continue
        if rel.startswith("release/imports/") and PAT.search(os.path.basename(rel)):
            bad.append("%s: a file named for trx64g" % rel)
        if not (rel.startswith("release/imports/") or rel in CODE):
            continue
        try:
            text = open(os.path.join(root, rel), encoding="utf-8").read()
        except (UnicodeDecodeError, OSError):
            continue
        for n, line in enumerate(text.split("\n"), 1):
            if PAT.search(line):
                bad.append("%s:%d: %s" % (rel, n, line.strip()[:100]))
    return bad


def selftest():
    with tempfile.TemporaryDirectory() as t:
        def put(rel, s):
            os.makedirs(os.path.dirname(os.path.join(t, rel)), exist_ok=True)
            open(os.path.join(t, rel), "w").write(s)
        put("release/imports/trx64uk.pin", "ID=trx64uk\n")
        put("release/imports/release.txt", "trx64u keep\ntrx64uk keep\n")
        put("ci/package.sh", "echo trx64u.cor\n")
        put("docs/specs/T1.md", "trx64g was here\n")
        if check(t):
            return "a clean tree is red: %s" % check(t)
        put("release/imports/trx64g.pin", "ID=x\n")
        if not check(t):
            return "a trx64g.pin and the check is green"
        os.remove(os.path.join(t, "release/imports/trx64g.pin"))
        put("release/imports/release.txt", "trx64u keep\ntrx64g strip\n")
        if not check(t):
            return "a release.txt line and the check is green"
        put("release/imports/release.txt", "trx64u keep\n")
        put("ci/package.sh", "echo trx64u.cor trx64g.cor\n")
        if not check(t):
            return "a package.sh line and the check is green"
    return None


if __name__ == "__main__":
    if "--selftest" in sys.argv:
        err = selftest()
        print("check_no_trx64g selftest: " + (err and "FAIL " + err or "ok (clean tree green; pin, release.txt line, package.sh line each red)"))
        sys.exit(1 if err else 0)
    bad = check(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
    for b in bad:
        print(b)
    sys.exit(1 if bad else 0)
