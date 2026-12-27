#!/usr/bin/env python3
"""T239.1 D11, D13, D19: the work order. The plan job asks which gateware entries this run needs and which of them the builds repository does not hold yet.

  ci/order.py
    env  PLAN_JSON_FILE   the run's plan.json (checked to be one)
         WORK_ORDER_OUT   where work-order.json goes
         GITHUB_OUTPUT    gets `missing=true|false`, host_missing=true|false (HOST_BITS=true and an entry of the target host is missing), bits_missing=[core ids whose entries
                     (CORES and BITS_T100, JSON lists) are not all published] (T239.5 D28: the jobs that wait at the environment bitstreams) (optional)
         CHILDREN         JSON list of the children the plan asked for (the step `children` output); COR_TARGETS the JSON list of the cor child's targets.
                          Without CHILDREN every entry is needed.
         GH_TOKEN         optional: only lifts the rate limit of the read (the builds repository is public)
         MC_BUILDS_REPO   default from ci/pkg.env; BUILDS_API default https://api.github.com
         ORDER_SHA        the commit of the run (default: HEAD of the checkout)
         PROMOTE          true: a run that takes a package over (T276): no key is computed, the work order and entry-names.txt are empty
         ENTRY_NAMES_OUT  T276 P2: where entry-names.txt goes: every entry name of this tree and the imports', one per line, the names ci/keys.sh and ci/imports.py print. The
                          dispatcher uploads it as the artifact entry-names; every later job reads it (FETCH_KEYS, CI_ENTRY_NAMES) and runs no ci/keys.sh of its own.
         VIVADO_HOST      T278 D12: where Vivado runs, the repository variable of that name: empty or hetzner = a rented Hetzner server builds what is missing (the
                          jobs hz_start, hz_vivado, hz_publish); builder = the builder does, as before. Any other value is an error.
         EVENT            github.event_name: a server serves only push and workflow_dispatch (T278 D5); a fork's pull request builds nothing with hetzner
         HETZNER_READY    the repository variable: `true` once the environment hetzner holds HCLOUD_TOKEN and EPH_APP_KEY (this job cannot see an environment's secrets)
         RUN_REF          github.ref: the environment takes only the refs of its deployment policy (HZ_REFS)
         KEYCODE_REF      the trusted ref of ci/trusted_keys.sh (Q9 b); ORDER_TRUSTED: a file with its names (tests)
         ORDER_PARITY     the parity file (default ci/ephemeral/parity.txt, on a branch hw/<name> only: T278 D7)

With hetzner the work order is empty, so the builder has nothing to do, and host_missing, bits_missing and collect_missing are false: no job waits at the environment
`bitstreams`. GITHUB_OUTPUT gets vivado_host (hetzner | builder | none), hz_lanes ({lane: [missing entries]}), hz_entries (the entries and imports hz_publish publishes, with the
imports in hz_imports), hz_publish and hz_server (true when there is something to publish / a server is needed). Something missing on a ref the environment
hetzner does not take, or before HETZNER_READY, or an entry the trusted key code names differently, ends the dispatcher red with what to do; nothing missing needs none of it.

The entries are the cache entry names ci/keys.sh prints (host-<H>, aux-<A>, mono-<id>-<K>); the release of an entry is `bit-<entry>` (D19). An entry is
missing when that release does not exist or is still a draft. work-order.json is `{"version": 1, "sha": ..., "lanes": [...], "entries": [...]}`; entries lists the missing
ones, in the order of keys.sh, and the builder reads nothing else of it (builder pull/order.py). An empty list means no gateware is built for this run.

What a run needs: a package (or update) child needs every entry, because the package carries every core; a feature branch's cor child needs the flat bitstream of
its large core; the targets large:host_100t and large:<id>_100t (T53 D6) the entries mono-host_100t-<H>, mono-<id>_100t-<K> of the XC7A100T; the target `host` the host and aux (T284: the host is one flat full build); a run with neither needs none.
"""
import json
import os
import re
import subprocess
import sys
import urllib.error
import urllib.parse
import urllib.request

HERE = os.path.dirname(os.path.abspath(__file__))
ROOT = os.path.dirname(HERE)
# the same shape the builder accepts (builder pull/order.py ENTRY)
ENTRY = re.compile(r"^(host|aux|mono-[A-Za-z0-9_]+(?:-[A-Za-z0-9_]+)*)-([0-9a-f]{16})$")


class OrderError(Exception):
    pass


def env_file(path):
    d = {}
    for line in open(path):
        m = re.match(r"^(\w+)=(\S+)", line)
        if m:
            d[m.group(1)] = m.group(2)
    return d


def entry_names():
    """The entry names of this tree, in the order of ci/keys.sh."""
    override = os.environ.get("ORDER_KEYS")
    if override:
        text = open(override).read()
    else:
        r = subprocess.run([os.path.join(HERE, "keys.sh")], capture_output=True, text=True)
        if r.returncode != 0:
            raise OrderError("ci/keys.sh failed: " + r.stderr.strip()[-300:])
        text = r.stdout
    names = [l.strip() for l in text.splitlines() if l.strip()]
    for n in names:
        if not ENTRY.match(n):
            raise OrderError("not an entry name: %r" % n[:60])
    if len(set(names)) != len(names):
        raise OrderError("ci/keys.sh printed an entry twice")
    return names


def group_of(entry):
    return ENTRY.match(entry).group(1)


def needed(names, children, cor_targets):
    """The entries this run needs (see the module text)."""
    if children is None or "package" in children or "update" in children:
        return list(names)
    want = set()
    for t in cor_targets:
        if t == "host":       # the host gateware and its aux designs
            want |= {"host", "aux"}
        elif t.startswith("large:"):
            want.add("mono-" + t[6:])
        else:
            raise OrderError("cor target %r" % t[:40])
    return [n for n in names if group_of(n) in want]


def import_names():
    """The imports the job collect fetches beside the entries (ci/fetch_bits.py entry_names takes the same list); ORDER_IMPORTS: a file with the names (tests)."""
    if os.environ.get("ORDER_IMPORTS") is not None:
        return [l.strip() for l in open(os.environ["ORDER_IMPORTS"]).read().splitlines() if l.strip()]
    r = subprocess.run([sys.executable, "-I", os.path.join(HERE, "imports.py"), "names"], capture_output=True, text=True)
    if r.returncode != 0:
        raise OrderError("ci/imports.py names failed: " + r.stderr.strip()[-300:])
    return [l.strip() for l in r.stdout.splitlines() if l.strip()]


def job_missing(names, gone, cores, host_job):
    """T239.5 D28: (host_missing, bits_missing). The job host-bits fetches the entries of the target host, the job bits of a core those of large:<id> (a core with
    no mono entry fetches none); a job waits at the environment bitstreams only when one of them is not published. The same rule as the work order: `gone` is its test."""
    host = host_job and any(gone(n) for n in needed(names, ["cor"], ["host"]))
    bits = []
    for c in cores:
        if any(group_of(n) == "mono-" + c for n in names) and any(gone(n) for n in needed(names, ["cor"], ["large:" + c])):
            bits.append(c)
    return host, bits


def lane_of(entry):
    g = group_of(entry)
    if g in ("host", "aux"):
        return "host"
    return "large:" + g[5:]


# T278 D14: the deployment policy of the environment hetzner (branches main, integration, release/*, hw/*, tags v*; `*` takes no slash). A job that names it on another ref fails.
HZ_REFS = re.compile(r"^refs/(heads/(main|integration|(release|hw)/[^/]+)|tags/v[^/]*)$")
READY_URL = "https://github.com/Jondalar/TRX64U-MultiCore/settings/environments"


def lanes_with(entries):
    out = {}
    for n in entries:
        out.setdefault(lane_of(n), []).append(n)
    return out


def trusted_names():
    if os.environ.get("ORDER_TRUSTED"):
        text = open(os.environ["ORDER_TRUSTED"]).read()
    else:
        r = subprocess.run([os.path.join(HERE, "trusted_keys.sh")], capture_output=True, text=True)
        if r.returncode != 0:
            raise OrderError("ci/trusted_keys.sh failed: " + r.stderr.strip()[-300:])
        text = r.stdout
    return set(text.split())


def hetzner(missing, imports, parity):
    """T278 D12: the Hetzner jobs' outputs, after the checks that would otherwise fail a rented server an hour later."""
    entries = missing + imports
    if entries or parity:
        what = "not published yet and to be built now: %s. " % (" ".join(entries) or "the parity build")
        ref = os.environ.get("RUN_REF", "")
        if not HZ_REFS.match(ref):
            name = re.sub(r"[^A-Za-z0-9._-]+", "-", re.sub(r"^refs/(heads|tags)/", "", ref)).strip("-.") or "<name>"
            raise OrderError(what + "Only main, integration, release/*, hw/* and v* tags may use the Hetzner server: push this as hw/%s (git push origin HEAD:refs/heads/hw/%s)" % (name, name))
        if os.environ.get("HETZNER_READY") != "true":
            raise OrderError(what + "Vivado runs on Hetzner, which is not set up: enter HCLOUD_TOKEN and EPH_APP_KEY in the environment hetzner (%s), then set the repository variable "
                             "HETZNER_READY=true and run this again; with the builder switched on, the repository variable VIVADO_HOST=builder is the other way" % READY_URL)
    if missing:
        ours = trusted_names()
        drift = [n for n in missing if n not in ours]
        if drift:
            raise OrderError("the key code of the branch %s does not give the name %s: this commit changes the key code. Merge the key code first, or set the repository variable "
                             "KEYCODE_REF to this branch" % (os.environ.get("KEYCODE_REF") or "integration", " ".join(drift)))
    return {"hz_lanes": lanes_with(missing), "hz_entries": entries, "hz_imports": imports, "hz_publish": bool(entries), "hz_server": bool(missing or parity)}


class Releases:
    def __init__(self, base, repo, token):
        self.base, self.repo, self.token = base.rstrip("/"), repo, token

    def published(self, tag):
        url = "%s/repos/%s/releases/tags/%s" % (self.base, self.repo, urllib.parse.quote(tag))
        hdr = {"Accept": "application/vnd.github+json", "User-Agent": "trx64-order"}
        if self.token:
            hdr["Authorization"] = "Bearer " + self.token
        last = None
        for attempt in range(3):
            try:
                with urllib.request.urlopen(urllib.request.Request(url, headers=hdr), timeout=30) as r:
                    return not json.load(r).get("draft", False)
            except urllib.error.HTTPError as e:
                if e.code == 404:
                    return False
                last = "HTTP %d" % e.code
                if e.code < 500 and e.code != 429:
                    break
            except (urllib.error.URLError, OSError) as e:
                last = str(e)
        raise OrderError("%s: cannot read the release %s (%s)" % (self.repo, tag, last))


def main():
    plan = os.environ.get("PLAN_JSON_FILE", "")
    out = os.environ.get("WORK_ORDER_OUT", "")
    if not plan or not out:
        raise OrderError("PLAN_JSON_FILE and WORK_ORDER_OUT are needed")
    try:
        if json.load(open(plan)).get("version") != 1:
            raise ValueError("version")
    except (OSError, ValueError, AttributeError):
        raise OrderError("%s is no plan.json" % plan)
    sha = os.environ.get("ORDER_SHA") or subprocess.run(["git", "-C", ROOT, "rev-parse", "HEAD"], capture_output=True, text=True, check=True).stdout.strip()
    pkg = env_file(os.path.join(HERE, "pkg.env"))
    repo = os.environ.get("MC_BUILDS_REPO") or pkg["MC_BUILDS_REPO"]
    children = os.environ.get("CHILDREN")
    children = json.loads(children) if children else None
    cors = json.loads(os.environ.get("COR_TARGETS") or "[]")
    if os.environ.get("PROMOTE") == "true":      # T276: a run that takes a package over builds nothing and needs no key (ci/dispatch.py --promote yes)
        every = []
    else:
        every = entry_names()
    if os.environ.get("ENTRY_NAMES_OUT"):       # T276 P2: the one place a run computes the names (about 3 min); the later jobs read this file
        with open(os.environ["ENTRY_NAMES_OUT"], "w") as f:
            f.write("".join(n + "\n" for n in (every + import_names() if every else [])))
    names = needed(every, children, cors)
    rel = Releases(os.environ.get("BUILDS_API", "https://api.github.com"), repo, os.environ.get("GH_TOKEN", ""))
    known = {}

    def gone(n):
        if n not in known:
            known[n] = not rel.published("bit-" + n)
        return known[n]

    missing = [n for n in names if gone(n)]
    host = os.environ.get("VIVADO_HOST") or "hetzner"
    if host not in ("hetzner", "builder"):
        raise OrderError("the repository variable VIVADO_HOST is %r: hetzner or builder" % host[:40])
    if host == "hetzner" and os.environ.get("EVENT") == "pull_request":
        host = "none"
    order = missing if host == "builder" else []       # T278 D12: without the builder its work order is empty
    with open(out, "w") as f:
        json.dump({"version": 1, "sha": sha, "lanes": list(lanes_with(order)), "entries": order}, f, indent=2)
    print("work order: %d of %d needed entries are missing: %s" % (len(missing), len(names), " ".join(missing) or "none"))
    imports = []
    if host != "builder" and every and (children is None or "package" in children or "update" in children):       # what the job collect fetches
        imports = [n for n in import_names() if gone(n)]
    absent = missing + imports
    say = {"hetzner": "Hetzner (a rented server)", "builder": "the builder", "none": "nowhere"}[host]
    print("Vivado: %s; missing: %s" % (say, " ".join(absent) or "nothing, no Vivado in this run"))
    if host == "none" and absent:
        print("A fork's pull request builds no bitstream: the jobs that fetch one are red until the maintainer has pushed this commit to a branch of the repository.")
    parity = host == "hetzner" and os.path.exists(os.environ.get("ORDER_PARITY") or os.path.join(HERE, "ephemeral", "parity.txt"))
    hz = {"hz_lanes": {}, "hz_entries": [], "hz_imports": [], "hz_publish": False, "hz_server": False}
    if host == "hetzner":
        hz = hetzner(missing, imports, parity)
    if os.environ.get("GITHUB_OUTPUT"):
        with open(os.environ["GITHUB_OUTPUT"], "a") as f:
            f.write("vivado_host=%s\n" % host)
            for k, v in hz.items():
                f.write("%s=%s\n" % (k, json.dumps(v, separators=(",", ":"))))
            if host != "builder":       # nobody waits for the builder; `missing` is what the job approve asks a click for
                f.write("missing=%s\n" % ("true" if hz["hz_publish"] or hz["hz_server"] else "false"))
                f.write("host_missing=false\nbits_missing=[]\ncollect_missing=false\n")
                return 0
            f.write("missing=%s\n" % ("true" if missing else "false"))
            # T239.5 D28: which bitstream jobs wait for the builder: the job's own entries (what it fetches) are not all published
            host_missing, bits_missing = job_missing(every, gone, json.loads(os.environ.get("CORES") or "[]") + json.loads(os.environ.get("BITS_T100") or "[]"), os.environ.get("HOST_BITS") == "true")
            f.write("host_missing=%s\n" % ("true" if host_missing else "false"))
            f.write("bits_missing=%s\n" % json.dumps(bits_missing, separators=(",", ":")))
            # the job collect also fetches the imports (trx64u.cor, trx64uk.cor: release/imports/*.pin, ci/imports.py), which the work order does not name;
            # it waits for the builder when one of its entries or one import is not published
            f.write("collect_missing=%s\n" % ("true" if missing or (every and any(gone(n) for n in import_names())) else "false"))
    return 0


if __name__ == "__main__":
    try:
        sys.exit(main())
    except OrderError as e:
        print("ci/order.py: %s" % e, file=sys.stderr)
        sys.exit(1)
