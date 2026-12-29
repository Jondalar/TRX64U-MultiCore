#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# PROVENANCE: TRX64-Ultimate ci/publish_bits.py (its spec U27; Alex Damhuis' code in both repositories), T278 D12. Changed: the entry kinds, their checks, the imports.
"""T278 D6, D12: the release of a bitstream entry built by Vivado on Hetzner, and of an import (ci/imports.py), in the form the builder publishes: tag and name
bit-<entry> in the builds repository, a pre-release (not a draft, not latest) on the repository's default branch, one asset per file of the entry, the reports (*.rpt, *.log,
*.log.gz, *.steps.txt) in one reports.tar.gz (plain members, mode 644, owner 0, time 0, in name order), and SHA256SUMS over every other asset in name order. ci/fetch_bits.py
takes such a release as it takes the builder's.

  ci/publish_bits.py --dir DIR --sha FULL-SHA --entries JSON
    DIR       DIR/<entry>/ per entry: the artifact of job hz_vivado (ci/ephemeral/vivado_build.sh), the imports of `ci/imports.py pack`
    --entries the dispatcher's list (ci/order.py hz_entries); every one must stand in the file BITS_KEYS
    env  BITS_KEYS      the dispatcher's entry-names.txt (the entry names of this tree and the imports')
         BUILDS_TOKEN   an installation token of the GitHub App with Contents: write on the builds repository
         MC_BUILDS_REPO default from ci/pkg.env; PUBLISH_API default https://api.github.com (tests)

The files of a gateware entry come from a machine that ran the commit's code, so nothing is taken before it passed: plain files with names GitHub keeps, no link, no directory;
`from` is this commit's abbreviated hash; the bitstreams are exactly the ones of the entry's kind (bits_of) and not empty; host and large cores: manifest.json names the entry's key,
the SHA-256 of the bitstream and of every file, and a WNS that is not below zero; aux: wns.txt, one line per design, none below zero. An import is <id>.cor and *.u2a files only.
The release is made as a draft, every upload's digest compared with the file, SHA256SUMS last, then published (a published release is immutable). A release that is published
already (the builder, or an earlier run) is left as it is; when publishing fails and the release is found published afterwards, that one stands. Any other failure deletes the
draft. An entry that was not built (a lane failed) or that GitHub's API refused does not stop the others: they are published, then the script ends red with the names that are missing.
"""
import argparse
import hashlib
import json
import os
import re
import stat
import subprocess
import sys
import tarfile
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
sys.path.insert(0, HERE)
import publish_release as pr  # noqa: E402  (the API client and the upload of the pre-release, one source)

ENTRY = re.compile(r"^(host|aux|mono-[A-Za-z0-9_]+(?:-[A-Za-z0-9_]+)*|imp-[A-Za-z0-9_]+)-([0-9a-f]{16})$")
AUX = ["ddr2_test", "hdmi_test"]
NAME_OK = re.compile(r"^[A-Za-z0-9][A-Za-z0-9._+-]{0,99}$")
REPORT_SUFFIXES = (".rpt", ".log", ".log.gz", ".steps.txt")
BODY = "Cache entry `%s`, built from `%s` of the source repository.\n\nSHA256SUMS lists every asset; GitHub shows the same digests."
NOT_PUBLISHED = ("DONE", "SHA256SUMS")      # an entry has them on the cache's disk; the release's own SHA256SUMS is made here


class BitsError(Exception):
    pass


def bits_of(kind):
    """The bitstream files an entry of this kind holds, neither more nor fewer (ci/bitstream.sh, ci/lib.sh build_host, ci/bitstream_mono.sh)."""
    if kind == "host":
        return ["c64_basic.bit"]
    if kind == "aux":
        return [n + ".bit" for n in AUX]
    if kind == "mono-host_100t":
        return ["c64_basic_100t.bit"]
    core, big = kind[5:], ""
    if core.endswith("_100t"):
        core, big = core[:-5], "_100t"
    return ["%s_mono%s.bit" % (core, big)]


def wns_ok(entry, what, v):
    if not re.match(r"^(none|-?[0-9]+(\.[0-9]+)?)$", v or ""):
        raise BitsError("%s: %s has the WNS %r" % (entry, what, str(v)[:20]))
    if v != "none" and float(v) < 0:
        raise BitsError("%s: %s failed timing (WNS %s ns)" % (entry, what, v))


def collect(entry, d, sha):
    """(assets [(name, path)], reports [path], note) of DIR/<entry>, after the checks of the header."""
    if os.path.islink(d) or not os.path.isdir(d):
        raise BitsError("%s: no directory %s" % (entry, d))
    assets, reports, files = [], [], {}
    for n in sorted(os.listdir(d)):
        p = os.path.join(d, n)
        st = os.lstat(p)
        if stat.S_ISLNK(st.st_mode) or not stat.S_ISREG(st.st_mode):
            raise BitsError("%s: %s is no plain file" % (entry, n))
        if not NAME_OK.match(n) or n == "reports.tar.gz":
            raise BitsError("%s: file name %r" % (entry, n[:60]))
        if st.st_size > pr.MAX_ASSET:
            raise BitsError("%s: %s is larger than %d MiB" % (entry, n, pr.MAX_ASSET >> 20))
        files[n] = p
    kind, key = ENTRY.match(entry).groups()
    if kind.startswith("imp-"):
        cor = kind[4:] + ".cor"
        odd = [n for n in files if n != cor and not n.endswith(".u2a")]
        if odd or cor not in files or not all(os.path.getsize(p) for p in files.values()):
            raise BitsError("%s: an import is %s and *.u2a files, not %s" % (entry, cor, " ".join(sorted(files)) or "nothing"))
        return sorted(files.items()), [], "ci/imports.py"
    fr = open(files.get("from", os.devnull)).read()
    if not (fr.endswith("\n") and re.match(r"^[0-9a-f]{8,40}$", fr.strip()) and sha.startswith(fr.strip())):
        raise BitsError("%s: its file from is not this commit (%s)" % (entry, sha[:8]))
    bits = sorted(n for n in files if n.endswith(".bit"))
    if bits != bits_of(kind):
        raise BitsError("%s: bitstreams %s, expected %s" % (entry, bits, bits_of(kind)))
    for n in bits:
        if os.path.getsize(files[n]) == 0:
            raise BitsError("%s: %s is empty" % (entry, n))
    if kind == "aux":
        wns = {}
        for line in open(files.get("wns.txt", os.devnull)):
            f = line.split()
            if len(f) != 2 or f[0] in wns:
                raise BitsError("%s: wns.txt line %r" % (entry, line[:60]))
            wns[f[0]] = f[1]
        if sorted(wns) != AUX:
            raise BitsError("%s: wns.txt names %s, the designs are %s" % (entry, sorted(wns), AUX))
        for n in AUX:
            wns_ok(entry, n, wns[n])
        note = "WNS " + ", ".join("%s %s" % (n, wns[n]) for n in AUX)
    else:
        try:
            m = json.load(open(files.get("manifest.json", os.devnull)))
            named, listed = (m.get("mono_key") if "mono_key" in m else m.get("host_key")), dict(m["files"])
            sums = {n: sha256(files[n]) for n in files if n not in NOT_PUBLISHED + ("manifest.json",)}
        except (ValueError, KeyError, TypeError, AttributeError):
            raise BitsError("%s: no manifest.json that names its files" % entry)
        if named != key:
            raise BitsError("%s: manifest.json is of the key %s" % (entry, named))
        if listed != sums:
            raise BitsError("%s: manifest.json's files are not the entry's (%s)" % (entry, " ".join(sorted(k for k in set(listed) | set(sums) if listed.get(k) != sums.get(k)))))
        if (m.get("host_sha") or m.get("bit_sha256")) != sums[bits[0]]:
            raise BitsError("%s: manifest.json names another bitstream than %s" % (entry, bits[0]))
        wns_ok(entry, bits[0], m.get("wns_ns"))
        note = "WNS " + m["wns_ns"]
    for n, p in files.items():
        if n in NOT_PUBLISHED:
            continue
        if n.endswith(REPORT_SUFFIXES):
            reports.append(p)
        else:
            assets.append((n, p))
    return assets, reports, note


def reports_tar(reports, dest):
    with tarfile.open(dest, "w:gz") as t:
        for p in reports:
            ti = tarfile.TarInfo(os.path.basename(p))
            ti.size = os.path.getsize(p)
            ti.mtime = 0
            ti.mode = 0o644
            with open(p, "rb") as f:
                t.addfile(ti, f)


def sha256(p):
    h = hashlib.sha256()
    with open(p, "rb") as f:
        for b in iter(lambda: f.read(1 << 20), b""):
            h.update(b)
    return h.hexdigest()


def released(api, repo, tag):
    r = api.call("GET", "repos/%s/releases/tags/%s" % (repo, tag))
    return r if r and not r.get("draft") else None


def publish(api, repo, tag, entry, sha, assets, reports, log=print):
    cur = released(api, repo, tag)
    if cur:
        log("publish_bits: %s is published already (%d assets): left as it is" % (tag, len(cur.get("assets", []))))
        return cur
    with tempfile.TemporaryDirectory() as tmp:
        assets = list(assets)
        if reports:
            rt = os.path.join(tmp, "reports.tar.gz")
            reports_tar(reports, rt)
            assets.append(("reports.tar.gz", rt))
        sums = {n: sha256(p) for n, p in assets}
        sp = os.path.join(tmp, "SHA256SUMS")
        with open(sp, "w") as f:
            for n in sorted(sums):
                f.write("%s  %s\n" % (sums[n], n))
        sums["SHA256SUMS"] = sha256(sp)
        for page in range(1, 6):
            items = api.call("GET", "repos/%s/releases?per_page=100&page=%d" % (repo, page)) or []
            for r in items:
                if r.get("draft") and r.get("tag_name") == tag:
                    api.call("DELETE", "repos/%s/releases/%d" % (repo, r["id"]))      # a half-made release of an earlier try
            if len(items) < 100:
                break
        branch = (api.call("GET", "repos/%s" % repo) or {}).get("default_branch", "main")
        rel = api.call("POST", "repos/%s/releases" % repo, {"tag_name": tag, "target_commitish": branch, "name": tag, "body": BODY % (entry, sha),
                                                             "draft": True, "prerelease": True, "make_latest": "false"})
        try:
            upload = re.sub(r"\{.*$", "", rel["upload_url"])
            if not (upload.startswith(pr.UPLOADS) or upload.startswith(api.base + "/")):
                raise BitsError("upload address %r is not GitHub's" % upload[:60])
            for n, p in sorted(assets) + [("SHA256SUMS", sp)]:                  # SHA256SUMS last
                a = api.call("POST", upload + "?name=" + n, data_path=p)
                if (a.get("digest") or "") not in ("", "sha256:" + sums[n]):
                    raise BitsError("%s: uploaded as %s, the file is %s" % (n, a["digest"][7:19], sums[n][:12]))
            back = api.call("GET", "repos/%s/releases/%d" % (repo, rel["id"]))
            have = {a["name"]: (a.get("digest") or "")[7:] for a in back.get("assets", [])}
            if have != sums:
                raise BitsError("the draft holds %s, expected %s" % (sorted(have), sorted(sums)))
            out = api.call("PATCH", "repos/%s/releases/%d" % (repo, rel["id"]), {"draft": False, "prerelease": True, "make_latest": "false"})
            if out.get("draft"):
                raise BitsError("%s is still a draft after publishing" % tag)
        except (pr.PublishError, BitsError) as e:
            try:
                api.call("DELETE", "repos/%s/releases/%d" % (repo, rel["id"]), tries=1)
            except pr.PublishError:
                pass
            cur = released(api, repo, tag)
            if cur:
                log("publish_bits: %s failed (%s), but %s is published meanwhile: that release stands" % (tag, e, tag))
                return cur
            raise
    log("publish_bits: published %s in %s (%d assets)" % (tag, repo, len(sums)))
    return out


def main(argv=None):
    pkg = pr.env_file(os.path.join(HERE, "pkg.env"))
    ap = argparse.ArgumentParser()
    ap.add_argument("--dir", required=True)
    ap.add_argument("--sha", required=True)
    ap.add_argument("--entries", required=True)
    a = ap.parse_args(argv)
    if not re.match(r"^[0-9a-f]{40}$", a.sha):
        raise BitsError("--sha wants the full commit")
    try:
        entries = json.loads(a.entries)
    except ValueError:
        raise BitsError("--entries is no JSON list")
    if not isinstance(entries, list) or not entries:
        raise BitsError("--entries names no entry")
    ours = open(os.environ["BITS_KEYS"]).read().split() if os.environ.get("BITS_KEYS") else []
    repo = os.environ.get("MC_BUILDS_REPO") or pkg["MC_BUILDS_REPO"]
    token = os.environ.get("BUILDS_TOKEN", "")
    if not token:
        raise BitsError("BUILDS_TOKEN is not set")
    api = pr.Api(os.environ.get("PUBLISH_API", "https://api.github.com"), token)
    for e in entries:
        if not isinstance(e, str) or not ENTRY.match(e) or e not in ours:
            raise BitsError("%r is not an entry of this tree (BITS_KEYS: %s)" % (str(e)[:60], " ".join(ours)))
    red = []
    for e in entries:
        d = os.path.join(a.dir, e)
        try:
            if not os.path.exists(d):
                raise BitsError("%s was not built" % e)
            assets, reports, note = collect(e, d, a.sha)
            print("publish_bits: %s from %s: %s; %s" % (e, a.sha[:8], ", ".join(n for n, _ in assets), note))
            publish(api, repo, "bit-" + e, e, a.sha, assets, reports)
        except (BitsError, pr.PublishError, OSError, ValueError, KeyError) as err:       # an answer without a field, or none, is this entry's red, not the next one's
            print("publish_bits: RED %s: %s" % (e, err or type(err).__name__), file=sys.stderr)
            red.append(e)
    if red:
        raise BitsError("not published: %s" % " ".join(red))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except (BitsError, pr.PublishError) as e:
        print("ci/publish_bits.py: %s" % e, file=sys.stderr)
        sys.exit(1)
