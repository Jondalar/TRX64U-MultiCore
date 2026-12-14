#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
"""T239.4.5 D1: the registry entries of one release bundle (the entry form of T239.4.1), written beside the pre-release as registry-entry.json and turned into the registry's
cores/<id>.toml by ci/registry_publish.py. Copied and adapted from the blueprint's tools/registry_entry.py (T279.1 P-7): same entry fields and same TOML.

  ci/registry_entry.py write DIR --tag TAG [--out FILE]    DIR holds the bundle (every .cor, the .txu, SHA256SUMS); FILE default DIR/registry-entry.json
  ci/registry_entry.py check FILE DIR                      exit 1 unless every entry is the file in DIR: size, SHA-256 (also the line of SHA256SUMS), id, version, IDCODE, part, URL
  ci/registry_entry.py toml FILE ID                        print the registry's cores/<id>.toml of that id (one table per part)
  ci/registry_entry.py ids FILE                            the ids, one per line
    env  MC_BUILDS_REPO the repository that holds the release assets (default ci/pkg.env): every entry's url is an asset of its release
         MC_SRC_REPO    the `repository` of every entry, the project page the registry links (default ci/pkg.env; T239.4.5 D10: the file may lie in any GitHub
                        release, T239.4.1 D5)
         MC_REGISTRY_MAINTAINER (default ci/pkg.env) the maintainer field

One entry per .cor and part (the part from the manifest's idcode, 0362c093 = XC7A50T = t50, 03631093 = XC7A100T = t100, the 4 version bits do not count), plus one of the kind
`host` for the .txu (id host-multicore, part from the IDCODE of its host bitstream). No entry for a core whose id is imported (release/imports/*.pin: trx64u, trx64uk belong to
TRX64-Ultimate, T239.4.5 D4), and none for a .cor whose manifest has no id or idcode (the DFX partial format: it has no part). A host version that is not SemVer (a pre-release of a branch) gets no entry; the line says so.
The file this writes is what the pre-release carries (ci/prerelease.sh adds it to the stage); the later step (ci/registry_publish.py) reads it and adds nothing to the release and changes none of it.
"""
import glob
import hashlib
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, os.path.join(ROOT, "tools"))
import cor_pack as C  # noqa: E402
import descrec  # noqa: E402     # toml_loads: tomllib where there is one (3.11), else its subset reader; the CI container has Python 3.10
import txu_pack as T  # noqa: E402

PARTS = {0x0362C093: "t50", 0x03631093: "t100"}
HOST_ID, HOST_NAME = "host-multicore", "TRX64U MultiCore host"
SEMVER = re.compile(r"(0|[1-9]\d*)\.(0|[1-9]\d*)\.(0|[1-9]\d*)(-[0-9A-Za-z.-]+)?(\+[0-9A-Za-z.-]+)?")


def die(msg):
    raise SystemExit("registry_entry: " + msg)


def env_file(path):
    d = {}
    for line in open(path):
        m = re.match(r"^(\w+)=(\S+)", line)
        if m:
            d[m.group(1)] = m.group(2)
    return d


def settings():
    """(builds repository: where the assets are, source repository: the entries' `repository`, maintainer)."""
    pk = env_file(os.path.join(HERE, "pkg.env"))
    return (os.environ.get("MC_BUILDS_REPO") or pk["MC_BUILDS_REPO"], os.environ.get("MC_SRC_REPO") or pk["MC_SRC_REPO"],
            os.environ.get("MC_REGISTRY_MAINTAINER") or pk["MC_REGISTRY_MAINTAINER"])


def part_of(idcode):
    v = idcode if isinstance(idcode, int) else int(idcode, 16)
    p = PARTS.get(v & 0x0FFFFFFF)
    if not p:
        die("IDCODE %08x is neither the XC7A50T nor the XC7A100T" % v)
    return p


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()


def sums_of(d):
    p = os.path.join(d, "SHA256SUMS")
    if not os.path.isfile(p):
        die("%s has no SHA256SUMS" % d)
    out = {}
    for line in open(p):
        m = re.match(r"^([0-9a-f]{64})  (\S+)$", line.rstrip("\n"))
        if not m or m.group(2) in out:
            die("SHA256SUMS is malformed: %r" % line[:80])
        out[m.group(2)] = m.group(1)
    return out


def imported_ids(root=ROOT):
    ids = set()
    for p in glob.glob(os.path.join(root, "release", "imports", "*.pin")):
        for line in open(p):
            m = re.match(r"^ID=(\S+)", line)
            if m:
                ids.add(m.group(1))
    return ids


def core_state(cid, root=ROOT):
    """experimental unless the core's core.toml says experimental = false; a core without a descriptor is experimental."""
    for p in (os.path.join(root, "cores", cid, "mono", "core.toml"), os.path.join(root, "cores", cid, "core.toml")):
        if os.path.isfile(p):
            try:
                doc = descrec.toml_loads(open(p, encoding="utf-8").read())
            except descrec.DescError as e:
                die("%s: %s" % (p, e))
            return "experimental" if doc.get("experimental", True) else "maintained"
    return "experimental"


def cor_manifest(path):
    try:
        m, _ = C.parse(open(path, "rb").read())
    except C.CorError as e:
        die("%s: %s" % (path, e))
    return m


def txu_info(path):
    blob = open(path, "rb").read()
    try:
        m = T.parse(blob)
        T.verify(blob, m)
        hp = [q for q in m["parts"] if q["kind"] == T.KIND_HOST]
        if not hp:
            die("%s has no host part" % path)
        idcode, _ = C.scan_config(blob[hp[0]["off"]:hp[0]["off"] + hp[0]["size"]])
    except (T.TxuError, C.CorError) as e:
        die("%s: %s" % (path, e))
    if idcode is None:
        die("%s: no IDCODE in the host bitstream" % path)
    return m["version"], idcode


def build(d, tag, builds, maintainer, root=ROOT, say=print, src=None):
    """The entries of the bundle in directory d, every file checked against its line of SHA256SUMS. url: an asset of the release `tag` of `builds`;
    repository: `src`, the project page (T239.4.5 D10)."""
    sums, skip, out = sums_of(d), imported_ids(root), []

    def listed(path):
        if sums.get(os.path.basename(path)) != sha256(path):
            die("%s is not the file SHA256SUMS names (%s)" % (os.path.basename(path), sums.get(os.path.basename(path))))

    def common(path, kind, cid, name, state, version, idcode):
        n = os.path.basename(path)
        return {"id": cid, "name": name, "kind": kind, "state": state, "maintainer": maintainer, "repository": src or builds, "part": part_of(idcode),
                "version": version, "tag": tag, "file": n, "url": "https://github.com/%s/releases/download/%s/%s" % (builds, tag, n),
                "size": os.path.getsize(path), "sha256": sums[n], "idcode": ("%08x" % idcode) if isinstance(idcode, int) else idcode.lower()}

    for p in sorted(glob.glob(os.path.join(d, "*.cor"))):
        listed(p)
        m = cor_manifest(p)
        if not m.get("id") or not m.get("idcode"):
            say("registry_entry: %s: no id or idcode in its manifest (a DFX partial .cor, not a large core), no entry" % os.path.basename(p))
            continue
        if m["id"] in skip:
            say("registry_entry: %s: id %s is imported (TRX64-Ultimate's file), no entry" % (os.path.basename(p), m["id"]))
            continue
        out.append(common(p, "core", m["id"], m["name"], core_state(m["id"], root), m["version"], m["idcode"]))
    for p in sorted(glob.glob(os.path.join(d, "*.txu"))):
        listed(p)
        version, idcode = txu_info(p)
        if not SEMVER.fullmatch(version):
            say("registry_entry: %s: version %r is not SemVer, no host entry" % (os.path.basename(p), version))
            continue
        out.append(common(p, "host", HOST_ID, HOST_NAME, "maintained", version, idcode))
    if not out:
        die("%s holds no .cor or .txu to make an entry of" % d)
    return out


def write(d, tag, out):
    builds, src, maint = settings()
    entries = build(d, tag, builds, maint, src=src)
    with open(out, "w") as f:
        json.dump({"format": 1, "entries": entries}, f, indent=2, sort_keys=True)
        f.write("\n")
    print("registry_entry: %d entries for %s in %s (%s)" % (len(entries), tag, out, " ".join("%s:%s" % (e["id"], e["part"]) for e in entries)))
    return 0


def load(path):
    e = json.load(open(path))
    if e.get("format") != 1 or not isinstance(e.get("entries"), list) or not e["entries"]:
        die("%s: not a format 1 entry file" % path)
    return e["entries"]


def check(entries, d, root=ROOT, builds=None):
    """Error lines: every entry against the file in d, SHA256SUMS and the file's own manifest; the url is the asset of the entry's tag in the release of
    `builds` (settings() when None)."""
    builds = builds or settings()[0]
    sums, bad = sums_of(d), []
    for e in entries:
        n, p = e.get("file", "?"), os.path.join(d, str(e.get("file")))
        if not os.path.isfile(p):
            bad.append("%s: not in %s" % (n, d))
            continue
        want = {"sha256": sha256(p), "size": os.path.getsize(p)}
        if sums.get(n) != want["sha256"]:
            bad.append("%s: SHA256SUMS says %s, the file has %s" % (n, sums.get(n), want["sha256"]))
        if e["kind"] == "core":
            m = cor_manifest(p)
            want.update({"id": m["id"], "version": m["version"], "idcode": m["idcode"].lower(), "part": part_of(m["idcode"])})
        else:
            v, idc = txu_info(p)
            want.update({"version": v, "idcode": "%08x" % idc, "part": part_of(idc)})
        for k, w in want.items():
            if e.get(k) != w:
                bad.append("%s: %s is %r, the file's is %r" % (n, k, e.get(k), w))
        if e.get("url") != "https://github.com/%s/releases/download/%s/%s" % (builds, e.get("tag"), n):
            bad.append("%s: url %r is not the release asset of tag %s" % (n, e.get("url"), e.get("tag")))
        if (e["kind"] == "host") != str(e.get("id")).startswith("host-"):
            bad.append("%s: id %r does not fit kind %s" % (n, e.get("id"), e["kind"]))
    return bad


def q(s):
    return json.dumps(s)


def toml(entries, cid):
    es = [e for e in entries if e["id"] == cid]
    if not es:
        die("no entry of id %s" % cid)
    top = ("name", "kind", "state", "maintainer", "repository")
    for e in es[1:]:
        if any(e[k] != es[0][k] for k in top):
            die("the entries of %s differ in %s" % (cid, "/".join(k for k in top if e[k] != es[0][k])))
    if len({e["part"] for e in es}) != len(es):
        die("%s has two entries of one part" % cid)
    lines = ["id = %s" % q(cid)] + ["%s = %s" % (k, q(es[0][k])) for k in top]
    for e in sorted(es, key=lambda e: list(PARTS.values()).index(e["part"])):
        lines += ["", "[%s]" % e["part"], "version = %s" % q(e["version"]), "url = %s" % q(e["url"]), "size = %d" % e["size"],
                  "sha256 = %s" % q(e["sha256"]), "idcode = %s" % q(e["idcode"])]
    return "\n".join(lines) + "\n"


def opt(a, name):
    return a[a.index(name) + 1] if name in a and a.index(name) + 1 < len(a) else None


def main(a):
    if len(a) >= 2 and a[0] == "write" and opt(a, "--tag"):
        return write(a[1], opt(a, "--tag"), opt(a, "--out") or os.path.join(a[1], "registry-entry.json"))
    if len(a) == 3 and a[0] == "check":
        bad = check(load(a[1]), a[2])
        for b in bad:
            print("registry_entry: %s" % b)
        if not bad:
            print("registry_entry: %s matches %s (%d entries)" % (a[1], a[2], len(load(a[1]))))
        return 1 if bad else 0
    if len(a) == 3 and a[0] == "toml":
        sys.stdout.write(toml(load(a[1]), a[2]))
        return 0
    if len(a) == 2 and a[0] == "ids":
        print("\n".join(dict.fromkeys(e["id"] for e in load(a[1]))))
        return 0
    raise SystemExit(__doc__)


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
