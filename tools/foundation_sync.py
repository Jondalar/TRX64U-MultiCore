#!/usr/bin/env python3
"""Take the SDK sources from trx64-mc/sdk-foundation at one commit into this repository (T334 D2, D3: the foundation is the master of the SDK and
of the gateware blocks; this repository takes its copy from there).

    python3 tools/foundation_sync.py <commit> --foundation <checkout> [--check]

DIRS are copied whole: a file the foundation holds is written, a file of such a directory the foundation does not hold is deleted. FILES are
single files. OWN are folders inside DIRS that are this repository's own (T397: the first installer): neither taken from the foundation nor deleted
here. The emulator suite (tests/ui) stays this repository's own. Both keep their paths: the foundation kept this repository's relative paths. The files are read with `git show <commit>:<path>`
from the checkout (any branch; the commit must be in it). FOUNDATION (at the root) records the commit. Prints one line per file: new, changed,
deleted; then the count of the files that stayed the same.
--check writes nothing and exits 1 when any file would change.

A fix of these files goes to the foundation first, then comes here with this sync.

Run it at each SDK release of the foundation, with the release's commit (its sdk.pin source_commit), and move sdk.pin to that release in the
same change (tools/sdk_pin.py <release> --repository trx64-mc/sdk-foundation). The core lanes take a newer foundation release by themselves
(T303 D10, the dispatcher's tools/sdk_pin.py --resolve); the host app and the generic core app are built from these sources, so without the
sync they stay on the older SDK until it runs.
"""
import argparse
import os
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
REPO = "trx64-mc/sdk-foundation"
DIRS = [
    "coreapp", "uicore", "app", "apps/unzip", "apps/miniz", "apps/terminal", "host-app", "host/app/lib", "vendor/gideon/software",
    "tests/coreapp", "tests/loader", "tests/netshare", "vendor/libsmb2",
]
FILES = ["host/hdmi_modes.vh"]
OWN = ["vendor/gideon/software/application/update_u2p/"]
RECORD = "FOUNDATION"


def git(checkout, *a, text=True):
    r = subprocess.run(["git", "-C", checkout] + list(a), capture_output=True, text=text)
    if r.returncode:
        err = r.stderr if text else r.stderr.decode(errors="replace")
        sys.exit("git %s: %s" % (" ".join(a[:2]), err.strip()[:300]))
    return r.stdout


def foundation_files(checkout, commit):
    """{path: mode} of DIRS and FILES at commit, OWN aside"""
    out = git(checkout, "ls-tree", "-r", "--full-tree", commit, "--", *(DIRS + FILES))
    files = {}
    for line in out.splitlines():
        meta, path = line.split("\t", 1)
        mode, kind, _ = meta.split()
        if kind == "blob" and not path.startswith(tuple(OWN)):
            files[path] = mode
    return files


def local_files():
    """the files of DIRS and FILES that git tracks here, OWN aside"""
    out = subprocess.run(["git", "-C", ROOT, "ls-files", "--", *(DIRS + FILES)], capture_output=True, text=True, check=True).stdout
    return {p for p in out.split() if not p.startswith(tuple(OWN))}


def main(argv=None):
    ap = argparse.ArgumentParser()
    ap.add_argument("commit")
    ap.add_argument("--foundation", required=True)
    ap.add_argument("--check", action="store_true")
    a = ap.parse_args(argv)
    full = git(a.foundation, "rev-parse", "--verify", a.commit + "^{commit}").strip()
    theirs = foundation_files(a.foundation, full)
    for f in FILES:
        if f not in theirs:
            sys.exit("%s is not in %s at %s" % (f, REPO, full[:8]))
    changed, same = [], 0
    for path, mode in sorted(theirs.items()):
        data = git(a.foundation, "show", "%s:%s" % (full, path), text=False)
        dest = os.path.join(ROOT, path)
        if mode == "120000":                   # a symlink: the blob is its target
            target = data.decode()
            if os.path.islink(dest) and os.readlink(dest) == target:
                same += 1
                continue
            changed.append(("new" if not os.path.lexists(dest) else "changed", path))
            if not a.check:
                os.makedirs(os.path.dirname(dest), exist_ok=True)
                if os.path.lexists(dest):
                    os.unlink(dest)
                os.symlink(target, dest)
            continue
        old = open(dest, "rb").read() if os.path.isfile(dest) and not os.path.islink(dest) else None
        want_x = mode == "100755"
        if old == data and (old is None or bool(os.stat(dest).st_mode & 0o100) == want_x):
            same += 1
            continue
        changed.append(("new" if old is None else "changed", path))
        if not a.check:
            os.makedirs(os.path.dirname(dest), exist_ok=True)
            open(dest, "wb").write(data)
            os.chmod(dest, 0o755 if want_x else 0o644)
    for path in sorted(local_files() - set(theirs)):
        changed.append(("deleted", path))
        if not a.check:
            os.unlink(os.path.join(ROOT, path))
    record = "%s %s\n" % (REPO, full)
    rec_path = os.path.join(ROOT, RECORD)
    if (open(rec_path).read() if os.path.isfile(rec_path) else "") != record:
        changed.append(("changed", RECORD))
        if not a.check:
            open(rec_path, "w").write(record)
    for what, path in changed:
        print("%-8s %s" % (what, path))
    print("%d files the same, %d to change (%s %s)" % (same, len(changed), REPO, full[:8]))
    return 1 if (a.check and changed) else 0


if __name__ == "__main__":
    sys.exit(main())
