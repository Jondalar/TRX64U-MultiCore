#!/usr/bin/env python3
"""T300 D1: the unit cache of the application tests travels from integration to the branches as an artifact. GitHub restores a cache only from the
run's own branch or from main, and main runs no tests (T239.1 D51): without this a branch never finds a test cache.

  ci/apptests_cache.py pack <ci-cache dir> <out.tgz>
      Packs the folders of the test cache that exist in <ci-cache dir> (DIRS: the suite markers, the unit entries, the key texts) into <out.tgz>,
      with their times (tests/ctlcache.sh drops entries by age). The apptests job of a green integration push uploads it as the artifact `apptests-cache`.
  ci/apptests_cache.py fetch <ci-cache dir>
      Takes that artifact from the newest green push run of the pipeline on integration and unpacks it into <ci-cache dir>; a file that is already
      there stays (the run's own cache restore is the newer one for its branch). One line says what it took, or why the run is cold. Never fails:
      no token, no run, no artifact, no right to read it, an API error = rc 0 and that line.
  env (fetch): GH_TOKEN, GITHUB_REPOSITORY, GITHUB_API_URL (default https://api.github.com)
"""
import io
import os
import sys
import tarfile
import urllib.error
import zipfile

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
from base_cor import api, download  # noqa: E402  (the same API calls as T239.5 D24's base package)

ART = "apptests-cache"
DIRS = ("apptests-ok", "controls-ok", "keytext")   # CI_APPTESTS_OK, CONTROLS_CACHE and its key texts, as .github/workflows/apptests.yml places them


def pack(src, out):
    have = [d for d in DIRS if os.path.isdir(os.path.join(src, d))]
    if not have:
        print("apptests cache: nothing to pack in %s" % src)
        return 1
    with tarfile.open(out, "w:gz") as tf:
        for d in have:
            tf.add(os.path.join(src, d), arcname=d)
    print("apptests cache: packed %s (%d KiB)" % (", ".join(have), os.path.getsize(out) // 1024))
    return 0


def safe(m):
    parts = m.name.split("/")
    return (m.isfile() or m.isdir()) and not m.name.startswith("/") and ".." not in parts and parts[0] in DIRS


def fetch(dst):
    token, repo = os.environ.get("GH_TOKEN", ""), os.environ.get("GITHUB_REPOSITORY", "")
    root = os.environ.get("GITHUB_API_URL", "https://api.github.com").rstrip("/")
    if not token or not repo:
        print("apptests cache: no token or repository: the run is cold")
        return 0
    try:
        # event=push: a fork's pull request can name its branch integration too, its runs are never taken
        runs = api("%s/repos/%s/actions/workflows/pipeline.yml/runs?branch=integration&event=push&status=success&per_page=30" % (root, repo),
                   token).get("workflow_runs", [])
        runs.sort(key=lambda r: r.get("created_at", ""), reverse=True)
        art = run = None
        for r in runs:
            arts = [a for a in api("%s/repos/%s/actions/runs/%d/artifacts?name=%s&per_page=5" % (root, repo, r["id"], ART), token).get("artifacts", [])
                    if not a.get("expired")]
            if arts:
                art, run = arts[0], r
                break
        if not art:
            print("apptests cache: none of the last %d green integration runs kept %s: the run is cold" % (len(runs), ART))
            return 0
        z = zipfile.ZipFile(io.BytesIO(download(art["archive_download_url"], token)))
        tf = tarfile.open(fileobj=io.BytesIO(z.read(z.namelist()[0])), mode="r:gz")
        took = kept = 0
        for m in tf.getmembers():
            if not safe(m):
                continue
            if m.isdir():
                os.makedirs(os.path.join(dst, m.name), exist_ok=True)
                continue
            if os.path.exists(os.path.join(dst, m.name)):
                kept += 1
                continue
            tf.extract(m, dst, **({"filter": "data"} if hasattr(tarfile, "data_filter") else {}))
            took += 1
    except (urllib.error.URLError, OSError, ValueError, KeyError, IndexError, zipfile.BadZipFile, tarfile.TarError) as e:
        print("apptests cache: the artifact of integration could not be read (%s): the run is cold" % e)
        return 0
    print("apptests cache: %d files from integration run %d (%s, %s), %d already here" % (took, run["id"], run.get("head_sha", "")[:8], run.get("created_at", ""), kept))
    return 0


def main(argv):
    if len(argv) == 3 and argv[0] == "pack":
        return pack(argv[1], argv[2])
    if len(argv) == 2 and argv[0] == "fetch":
        return fetch(argv[1])
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
