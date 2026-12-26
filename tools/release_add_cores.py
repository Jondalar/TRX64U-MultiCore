#!/usr/bin/env python3
"""A host release carries the cores as the registry has them on its day (T336 S8). Made for release 0.3.7.

  tools/release_mc.sh <pre-release> --out <dir>                 downloads and checks the tag's pre-release (tools/release_mc.sh, without --publish)
  tools/release_add_cores.py <dir>/pkg-<pre-release> <out>      the same files with the cores in it: publish <out>

Takes the files of the pre-release, replaces or adds the .cor of every id with the file the catalog of trx64.org/mc names (checked against its SHA-256 and
size), adds NOTICE-<id> from the core's repository at the tag of its release and <id>.source, the record of where the core came from (T512: the registry; F5
of the host knows the core from it and offers its updates; the installer copies it to cores/<id>/<id>.source, tools/board_put.sh too), writes INSTALL.md for all of them (tools/release_notes_mc.py; --bit and --app are
c64_basic.bit and hostapp.app of the pipeline's artifact `package`) and makes the zip and SHA256SUMS anew. The ids: tools/core_toml.py's user cores, with
trx64u and trx64uk, or --ids."""
import argparse
import hashlib
import json
import os
import re
import shutil
import subprocess
import sys
import tempfile
import urllib.request
import zipfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import core_toml  # noqa: E402

TRX64 = ("trx64u", "trx64uk")         # their notices are in their own repositories' releases
REGISTRY_URL = "https://github.com/trx64-mc/registry"      # host/app/lib/regclient.h RC_OFFICIAL_URL: the source the host ships and the catalog is made from
REGISTRY_NAME = "trx64-mc/registry"                        # its name as F5 writes it (rc_source_url: owner/repository)


def source_record(url=REGISTRY_URL, name=REGISTRY_NAME):
    """The text of <id>.source exactly as F5 writes it after an install (apps/registry/src/regclient.cc act(): "url=%s\\nname=%s\\n")."""
    return ("url=%s\nname=%s\n" % (url, name)).encode()


def get(url):
    with urllib.request.urlopen(urllib.request.Request(url, headers={"User-Agent": "trx64mc-release"}), timeout=120) as r:
        return r.read()


def sha(b):
    return hashlib.sha256(b).hexdigest()


def notice_of(cid, entry):
    """The core's NOTICE at the tag its release was made from, or None. A pipeline release is tagged <id>-v<x.y.z>, its source v<x.y.z>."""
    ref = re.sub(r"^%s-(v\d)" % re.escape(cid), r"\1", re.search(r"/releases/download/([^/]+)/", entry["url"]).group(1))
    for path in ("cores/%s/NOTICE" % cid, "cores/%s/rtl/NOTICE" % cid):
        r = subprocess.run(["gh", "api", "-H", "Accept: application/vnd.github.raw", "repos/%s/contents/%s?ref=%s" % (entry["repository"], path, ref)],
                           capture_output=True)
        if r.returncode == 0:
            return r.stdout
    return None


def cores_of(catalog, ids):
    """{file name: bytes} of the .cor and NOTICE files."""
    missing = [i for i in ids if i not in catalog]
    if missing:
        raise SystemExit("not in the catalog: " + " ".join(missing))
    new = {}
    for i in ids:
        e = catalog[i]
        b = get(e["url"])
        if sha(b) != e["sha256"] or len(b) != e["size"]:
            raise SystemExit("%s: the file is not the catalog's" % i)
        new[i + ".cor"] = b
        new[i + ".source"] = source_record()      # only after the file is the catalog's size and SHA-256 (above): a record never stands for another file
        n = None if i in TRX64 else notice_of(i, e)
        if n:
            new["NOTICE-" + i] = n
        print("%-10s %-7s %-12s %8d  %s" % (i, e["version"], e["state"], len(b), "NOTICE" if n else "no NOTICE file"))
    check_records(new, catalog)
    return new


def check_records(files, catalog):
    """Every <id>.source of `files` has its .cor in them, and that .cor is the catalog's file (size and SHA-256); a record without one, or beside another file, is an error."""
    for n in sorted(files):
        if not n.endswith(".source"):
            continue
        i = n[:-7]
        e = catalog.get(i)
        b = files.get(i + ".cor")
        if e is None or b is None or len(b) != e["size"] or sha(b) != e["sha256"]:
            raise SystemExit("%s: no record without the catalog's %s.cor" % (n, i))


def install_md(files, version, a):
    """INSTALL.md for these files (tools/release_notes_mc.py reads a folder)."""
    cfw = [n for n in files if n.endswith(".cfw") and n.startswith("trx64host_update_")]
    if len(cfw) != 1:
        raise SystemExit("one trx64host_update_*.cfw expected: %s" % cfw)
    name = cfw[0][:-4]
    with tempfile.TemporaryDirectory() as td:
        d = os.path.join(td, "d")
        os.mkdir(d)
        for n, b in files.items():
            if n not in ("INSTALL.md", "ROMS.txt", "SHA256SUMS") and not n.endswith(".zip"):
                with open(os.path.join(d, n), "wb") as f:
                    f.write(b)
        out = os.path.join(td, "INSTALL.md")
        subprocess.run([sys.executable, os.path.join(HERE, "release_notes_mc.py"), "--id", version, "--name", name, "--bit", a.bit, "--app", a.app, "--bit-commit", "-",
                        "--app-commit", "-", "--cor-dir", d, "--txu", name + ".txu", "-o", out], check=True)
        with open(out, "rb") as f:
            return f.read()


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("src")
    ap.add_argument("out")
    ap.add_argument("--bit", required=True)
    ap.add_argument("--app", required=True)
    ap.add_argument("--ids", default="")
    ap.add_argument("--catalog", default="https://trx64.org/mc/data/catalog.json")
    a = ap.parse_args()
    if os.path.exists(a.out):
        raise SystemExit(a.out + " exists")
    ids = a.ids.split() or [i for i, _ in core_toml.user_cores() if i != "diag"] + list(TRX64)       # diag: pre-releases only
    files = {}
    for n in sorted(os.listdir(a.src)):
        with open(os.path.join(a.src, n), "rb") as f:
            files[n] = f.read()
    zips = [n for n in files if re.fullmatch(r"trx64mc-.+\.zip", n)]
    if len(zips) != 1:
        raise SystemExit("one trx64mc-*.zip expected: %s" % zips)
    with zipfile.ZipFile(os.path.join(a.src, zips[0])) as z:
        inside = {n: z.read(n) for n in z.namelist() if not n.endswith("/")}
    top = zips[0][:-4] + "/"
    if any(not n.startswith(top) for n in inside):
        raise SystemExit("%s: a file outside %s" % (zips[0], top))
    catalog = {e["id"]: e for e in json.loads(get(a.catalog))["boards"]["t50"]}
    new = cores_of(catalog, sorted(ids))
    files.update(new)
    check_records(files, catalog)
    new["INSTALL.md"] = files["INSTALL.md"] = install_md(files, zips[0][len("trx64mc-"):-4], a)
    for n, b in new.items():
        inside[top + n] = b
    inside[top + "SHA256SUMS"] = "".join("%s  %s\n" % (sha(b), n[len(top):]) for n, b in sorted(inside.items()) if n != top + "SHA256SUMS").encode()
    os.makedirs(a.out)
    try:
        with zipfile.ZipFile(os.path.join(a.out, zips[0]), "w", zipfile.ZIP_DEFLATED) as z:
            for n, b in sorted(inside.items()):
                z.writestr(n, b)
        with open(os.path.join(a.out, zips[0]), "rb") as f:
            files[zips[0]] = f.read()
        files["SHA256SUMS"] = "".join("%s  %s\n" % (sha(b), n) for n, b in sorted(files.items()) if n != "SHA256SUMS").encode()
        for n, b in files.items():
            with open(os.path.join(a.out, n), "wb") as f:
                f.write(b)
    except BaseException:
        shutil.rmtree(a.out)
        raise
    print("%d files, %s with %d" % (len(files), zips[0], len(inside)))


if __name__ == "__main__":
    main()
