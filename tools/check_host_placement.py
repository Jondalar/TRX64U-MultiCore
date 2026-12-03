#!/usr/bin/env python3
"""T239.6 S1: every file of the host app has a place. Walks host-app/software/hostapp and host/app/lib; each file is the [app] source, a source or header of exactly one library of
host/app/sdk.toml (the TOML B of the host core), or listed in its [placement] table: `base` (the SDK's base compiles it already, D3) or `retire` (the old build's alone, D8). A name
that no file has, a file in two places and an unplaced file are findings.

    tools/check_host_placement.py [ROOT]      exit 0, or 1 with one line per finding"""
import os
import subprocess
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import descrec  # noqa: E402
import libtab  # noqa: E402

DIRS = ("host-app/software/hostapp", "host/app/lib")
EXT = (".cc", ".c", ".h", ".inc")


def places(doc):
    """{file name: [place, ...]} of the TOML B."""
    out = {}
    for f in doc.get("app", {}).get("sources", []):
        out.setdefault(f, []).append("app")
    for lib in doc.get("library", []):
        for f in lib.get("sources", []) + lib.get("headers", []):
            out.setdefault(f, []).append("library " + lib["name"])
    for key in ("base", "retire"):
        for f in doc.get("placement", {}).get(key, []):
            out.setdefault(f, []).append("placement " + key)
    return out


def check(root):
    doc = descrec.toml_loads(open(os.path.join(root, "host/app/sdk.toml")).read())
    pl = places(doc)
    files = {}
    for d in DIRS:
        for f in subprocess.check_output(["git", "-C", root, "ls-files", d]).decode().split():
            if f.endswith(EXT):
                files.setdefault(os.path.basename(f), []).append(f)
    found = []
    for name, paths in sorted(files.items()):
        if len(paths) > 1:
            found.append("%s is in two places of the tree: %s" % (name, ", ".join(paths)))
        if name not in pl:
            found.append("%s is in no library of host/app/sdk.toml and not in [placement]" % paths[0])
    for name, where in sorted(pl.items()):
        if len(where) > 1:
            found.append("%s is placed %d times: %s" % (name, len(where), ", ".join(where)))
        if name not in files and not os.path.isfile(os.path.join(root, "host-app/software/hostapp", name)) and not libtab.find_file(root, name):      # a library of the base is named by its files in coreapp/src
            found.append("%s (%s) is no file of %s" % (name, where[0], " or ".join(DIRS)))
    return found


def main(argv):
    root = os.path.abspath(argv[0]) if argv else os.path.normpath(os.path.join(HERE, ".."))
    found = check(root)
    for f in found:
        print("check_host_placement: %s" % f)
    if not found:
        print("check_host_placement: every file of the host app has one place")
    return 1 if found else 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
