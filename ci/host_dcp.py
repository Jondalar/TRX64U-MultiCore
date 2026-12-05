#!/usr/bin/env python3
"""T279 D6 (Alex, 2026-12-02: "we put the .dcp into the release"): the routed host checkpoint of a package, for the release bundle of a v* tag.

A DFX core built outside this repository routes against the host's static_routed.dcp (host/core.tcl, TRX_HOST_DCP) and fits only that host. The builder
publishes the file as the release dcp-host-<H> of the builds repository (trx64mc-builder pull/publish.py publish_dcp); the bit-host-<H> release leaves it out.
This fetches the one of the package's host and checks it is the file the core stages routed against:

  1. H = the package manifest's layers.host.host_key; the package's bitstreams record names the entry host-<H>, its release bit-host-<H> and the SHA-256 of
     that release's manifest.json;
  2. bit-host-<H>/manifest.json is downloaded, its SHA-256 must be the recorded one (and the one GitHub lists); its static_sha is the checkpoint's SHA-256;
  3. dcp-host-<H> is a published release holding exactly static_routed.dcp and SHA256SUMS; SHA256SUMS (as GitHub lists it) names static_routed.dcp with
     static_sha, and the downloaded file has that SHA-256 (and the one GitHub lists).

  ci/host_dcp.py <package manifest.json> <out file>     env: MC_BUILDS_REPO (default: ci/pkg.env), BUILDS_API, GH_TOKEN (optional)
Exit 0 with the file written, else a message and exit 1 (ci/prerelease.sh stops the tag's pre-release: the release must carry it).
"""
import json
import os
import re
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from fetch_bits import Api, FetchError, env_file, parse_sums  # noqa: E402

KEY = re.compile(r"^[0-9a-f]{16}$")
DCP = "static_routed.dcp"


def digest(asset):
    d = asset.get("digest") or ""
    if not d.startswith("sha256:"):
        raise FetchError("GitHub lists no SHA-256 for %s" % asset.get("name"))
    return d[7:]


def fetch(manifest, out, api):
    """The checkpoint of the package whose manifest is given, into out; returns (H, its SHA-256)."""
    host = ((manifest.get("layers") or {}).get("host") or {})
    h = host.get("host_key") or ""
    if not KEY.match(h):
        raise FetchError("the package manifest names no host key (layers.host.host_key %r)" % h)
    rec = ((manifest.get("bitstreams") or {}).get("entries") or {}).get("host-" + h)
    if not rec or rec.get("tag") != "bit-host-" + h:
        raise FetchError("the package's bitstreams record has no entry host-%s" % h)
    msha = (rec.get("assets") or {}).get("manifest.json")
    if not msha:
        raise FetchError("bit-host-%s: the record lists no manifest.json" % h)
    with tempfile.TemporaryDirectory() as tmp:
        bit = api.release("bit-host-" + h)
        a = {x["name"]: x for x in bit.get("assets", [])}
        if "manifest.json" not in a or digest(a["manifest.json"]) != msha:
            raise FetchError("bit-host-%s: manifest.json is not the one the package recorded" % h)
        mp = os.path.join(tmp, "manifest.json")
        if api.download(a["manifest.json"]["browser_download_url"], mp, limit=1 << 20) != msha:
            raise FetchError("bit-host-%s: manifest.json has another SHA-256 than recorded" % h)
        want = json.load(open(mp)).get("static_sha") or ""
        if not re.match(r"^[0-9a-f]{64}$", want):
            raise FetchError("bit-host-%s: its manifest names no static_sha" % h)
        rel = api.release("dcp-host-" + h)
        if rel.get("draft"):
            raise FetchError("dcp-host-%s is a draft" % h)
        a = {x["name"]: x for x in rel.get("assets", [])}
        if sorted(a) != ["SHA256SUMS", DCP]:
            raise FetchError("dcp-host-%s holds %s, not %s and SHA256SUMS" % (h, sorted(a), DCP))
        sp = os.path.join(tmp, "SHA256SUMS")
        if api.download(a["SHA256SUMS"]["browser_download_url"], sp, limit=1 << 20) != digest(a["SHA256SUMS"]):
            raise FetchError("dcp-host-%s: SHA256SUMS differs from the SHA-256 GitHub lists for it" % h)
        if parse_sums(sp) != {DCP: want} or digest(a[DCP]) != want:
            raise FetchError("dcp-host-%s: %s is not the checkpoint bit-host-%s names (static_sha %s)" % (h, DCP, h, want[:12]))
        part = out + ".part"
        try:
            got = api.download(a[DCP]["browser_download_url"], part)
            if got != want:
                raise FetchError("dcp-host-%s: the download has SHA-256 %s, expected %s" % (h, got[:12], want[:12]))
            os.replace(part, out)
        finally:
            if os.path.exists(part):
                os.unlink(part)
    return h, want


def main():
    if len(sys.argv) != 3:
        print("usage: ci/host_dcp.py <package manifest.json> <out file>", file=sys.stderr)
        return 2
    repo = os.environ.get("MC_BUILDS_REPO") or env_file(os.path.join(HERE, "pkg.env"))["MC_BUILDS_REPO"]
    api = Api(os.environ.get("BUILDS_API", "https://api.github.com"), repo, os.environ.get("GH_TOKEN", ""))
    try:
        h, sha = fetch(json.load(open(sys.argv[1])), sys.argv[2], api)
    except (FetchError, OSError, ValueError) as e:
        print("host_dcp: %s" % e, file=sys.stderr)
        return 1
    print("host_dcp: %s from dcp-host-%s (%s), the checkpoint bit-host-%s names" % (os.path.basename(sys.argv[2]), h, sha[:16], h))
    return 0


if __name__ == "__main__":
    sys.exit(main())
