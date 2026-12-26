#!/usr/bin/env python3
"""A host release carries the cores as the registry has them on its day (T336 S8). Made for release 0.3.7.

  tools/release_mc.sh <pre-release> --out <dir>                 downloads and checks the tag's pre-release (tools/release_mc.sh, without --publish)
  tools/release_add_cores.py <dir>/pkg-<pre-release> <out>      the same files with the cores in it: publish <out>

Takes the files of the pre-release, replaces or adds the .cor of every id with the file the catalog of trx64.org/mc names (checked against its SHA-256 and
size), adds NOTICE-<id> from the core's repository at the tag of its release and <id>.source, the record of where the core came from (T512: the registry; F5
of the host knows the core from it and offers its updates; the installer copies it to cores/<id>/<id>.source, tools/board_put.sh too), writes INSTALL.md for all of them (tools/release_notes_mc.py; --bit and --app are
c64_basic.bit and hostapp.app of the pipeline's artifact `package`) and makes the archives and SHA256SUMS anew. The ids: tools/core_toml.py's user cores, with
trx64u and trx64uk, or --ids.
T53 D6: the catalog lists the cores of each FPGA (boards.t50, boards.t100). The file for the XC7A50T is <id>.cor, the one for the XC7A100T <id>_100T.cor; a core
the catalog has for one FPGA only is said out loud and is in that FPGA's archive only. The archives trx64mc-<id>-50T.zip and -100T.zip are tools/release_zips.py's."""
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

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import core_toml  # noqa: E402
import release_zips as Z  # noqa: E402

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


def cores_of(boards, ids):
    """{file name: bytes} of the .cor, .source and NOTICE files. boards: {"t50": {id: entry}, "t100": {id: entry}} of the catalog."""
    missing = [i for i in ids if i not in boards["t50"] and i not in boards["t100"]]
    if missing:
        raise SystemExit("not in the catalog: " + " ".join(missing))
    new = {}
    for i in ids:
        for board, part, suffix in (("t50", "50T", ".cor"), ("t100", "100T", Z.SUFFIX)):
            e = boards[board].get(i)
            if e is None:
                print("%-10s no file for the XC7A%s: not in the archive for that FPGA" % (i, part))
                continue
            b = get(e["url"])
            if sha(b) != e["sha256"] or len(b) != e["size"]:
                raise SystemExit("%s (XC7A%s): the file is not the catalog's" % (i, part))
            new[i + suffix] = b
            new[i + ".source"] = source_record()      # only after the file is the catalog's size and SHA-256 (above): a record never stands for another file
            n = None if i in TRX64 or "NOTICE-" + i in new else notice_of(i, e)
            if n:
                new["NOTICE-" + i] = n
            print("%-10s XC7A%-4s %-7s %-12s %8d  %s" % (i, part, e["version"], e["state"], len(b), "NOTICE" if "NOTICE-" + i in new else "no NOTICE file"))
    check_records(new, boards)
    return new


def check_records(files, boards):
    """Every <id>.source of `files` has a .cor in them, and each .cor of that id is the catalog's file for its FPGA (size and SHA-256); a record without one, or beside another
    file, is an error."""
    for n in sorted(files):
        if not n.endswith(".source"):
            continue
        i = n[:-7]
        have = [(boards["t50"].get(i), files.get(i + ".cor")), (boards["t100"].get(i), files.get(i + Z.SUFFIX))]
        have = [(e, b) for e, b in have if b is not None]
        if not have or any(e is None or len(b) != e["size"] or sha(b) != e["sha256"] for e, b in have):
            raise SystemExit("%s: no record without the catalog's .cor of %s" % (n, i))


def install_md(files, version, a):
    """INSTALL.md for these files (tools/release_notes_mc.py reads a folder)."""
    cfw = [n for n in files if n.endswith(".cfw") and n.startswith("trx64host_update_")]
    if len(cfw) != 1:
        raise SystemExit("one trx64host_update_*.cfw expected: %s" % cfw)
    name = cfw[0][:-4]
    txu = {p: [n for n in files if n.startswith("trx64host_update_") and n.endswith("_%s.txu" % p)] for p in Z.PARTS}
    if any(len(v) != 1 for v in txu.values()):
        raise SystemExit("one trx64host_update_*_50T.txu and one ..._100T.txu expected: %s" % txu)
    with tempfile.TemporaryDirectory() as td:
        d = os.path.join(td, "d")
        os.mkdir(d)
        for n, b in files.items():
            if n not in ("INSTALL.md", "ROMS.txt", "SHA256SUMS") and not n.endswith(".zip"):
                with open(os.path.join(d, n), "wb") as f:
                    f.write(b)
        out = os.path.join(td, "INSTALL.md")
        subprocess.run([sys.executable, os.path.join(HERE, "release_notes_mc.py"), "--id", version, "--name", name, "--bit", a.bit, "--app", a.app, "--bit-commit", "-",
                        "--app-commit", "-", "--cor-dir", d, "--txu", txu["50T"][0], "--txu100", txu["100T"][0], "-o", out], check=True)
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
    zips = sorted(n for n in files if re.fullmatch(r"trx64mc-.+\.zip", n))
    rid = zips[0][len("trx64mc-"):-len("-100T.zip")] if zips else ""
    if zips != sorted(Z.zip_name(rid, p) for p in Z.PARTS):
        raise SystemExit("two archives expected, trx64mc-<id>-50T.zip and trx64mc-<id>-100T.zip: %s" % zips)
    flat = {n: b for n, b in files.items() if n not in zips and n != "SHA256SUMS"}
    boards = {k: {e["id"]: e for e in v} for k, v in json.loads(get(a.catalog))["boards"].items()}
    boards = {k: boards.get(k, {}) for k in ("t50", "t100")}
    for i in sorted(ids):      # a file of the pre-release for an FPGA the catalog has no file for would be a core of another version beside the registry's
        flat.pop(i + ".cor", None)
        flat.pop(i + Z.SUFFIX, None)
    flat.update(cores_of(boards, sorted(ids)))
    check_records(flat, boards)
    flat["INSTALL.md"] = install_md(flat, rid, a)
    os.makedirs(a.out)
    try:
        for p, n in Z.make(flat, rid, a.out):
            print("%s: %d files" % (os.path.basename(p), n))
        for n, b in flat.items():
            with open(os.path.join(a.out, n), "wb") as f:
                f.write(b)
        sums = []
        for n in sorted(os.listdir(a.out)):
            with open(os.path.join(a.out, n), "rb") as f:
                sums.append("%s  %s\n" % (sha(f.read()), n))
        with open(os.path.join(a.out, "SHA256SUMS"), "w") as f:
            f.write("".join(sums))
    except BaseException:
        shutil.rmtree(a.out)
        raise
    print("%d files" % (len(sums) + 1))


if __name__ == "__main__":
    main()
