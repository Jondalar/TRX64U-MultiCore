#!/usr/bin/env python3
"""T284 S6 (ADR-0065): the partition stays gone. Every core is a large core, the host is one flat build. This check fails while a tracked file of code names
one of the things that were the partition:

  pb_l2, core_decouple, HD.RECONFIGURABLE      the floorplan block, the decoupler signal, the partial-reconfiguration property
  core_swap, partial_load, icap_load           an ICAP partial load of a core (the IPROG start of a large core is no hit: it has none of these names)
  cor_pack.py pack <space>, --partial, --host-key   the DFX pack of tools/cor_pack.py (`pack-large` is no hit: the space after `pack` is part of the pattern)

Not looked at: docs/ (specs, ADRs and archived notes keep the history as it was written), *.md files, this file, and cores/ (T284 D7, Alex 2026-12-19: the large cores' own copies of the old host keep their decoupler signals, they are no partition; a change there would move a core's bitstream key). A hit that is allowed for a stated reason
has a line in tools/check_no_partition_ledger.txt (a path or a folder prefix, then `|` and the spec reference with the decision); the ledger is read as data and
a line that matches no hit is itself an error, so it cannot outlive what it excuses.

  tools/check_no_partition.py             check this tree (git ls-files)
  tools/check_no_partition.py --selftest  the checker against a scratch tree: a clean one passes; each pattern, in a script, a Tcl file, a Verilog file and a
                                          Python file, turns it red; a doc and a .md pass; a ledger line excuses its path and only that one, a stale line is red
"""
import os, re, subprocess, sys, tempfile

PATTERNS = (r"pb_l2", r"\bcore_decouple\b", r"HD\.RECONFIGURABLE", r"\bcore_swap\b", r"\bpartial_load\b", r"\bicap_load\b",
            r"cor_pack\.py\s+pack\s", r"--partial(?![-\w])", r"--host-key\b")
PAT = re.compile("|".join(PATTERNS))
EXEMPT_PREFIX = ("docs/", ".claude/", "cores/")
EXEMPT_FILES = ("tools/check_no_partition.py", "tools/check_no_partition_ledger.txt")
LEDGER = "tools/check_no_partition_ledger.txt"


def files(root):
    try:
        out = subprocess.run(["git", "-C", root, "ls-files", "-z"], capture_output=True, check=True).stdout
        return [p for p in out.decode().split("\0") if p]
    except (OSError, subprocess.CalledProcessError):
        return [os.path.relpath(os.path.join(d, f), root) for d, _, fs in os.walk(root) for f in fs if ".git" not in d.split(os.sep)]


def ledger(root):
    out = []
    p = os.path.join(root, LEDGER)
    if os.path.isfile(p):
        for line in open(p, encoding="utf-8").read().split("\n"):
            line = line.strip()
            if not line or line.startswith("#"):
                continue
            path, _, why = line.partition("|")
            if not why.strip():
                out.append((path.strip(), None))        # a line without its reason is an error of its own
            else:
                out.append((path.strip(), why.strip()))
    return out


def hits(root):
    found = []
    for rel in files(root):
        if rel.startswith(EXEMPT_PREFIX) or rel in EXEMPT_FILES or rel.endswith(".md") or not os.path.isfile(os.path.join(root, rel)):
            continue
        try:
            text = open(os.path.join(root, rel), encoding="utf-8").read()
        except (UnicodeDecodeError, OSError):
            continue
        for n, line in enumerate(text.split("\n"), 1):
            if PAT.search(line):
                found.append((rel, n, line.strip()[:100]))
    return found


def check(root):
    bad = []
    led = ledger(root)
    for path, why in led:
        if why is None:
            bad.append("%s: the line %r has no `| reason`" % (LEDGER, path))
    used = set()
    for rel, n, line in hits(root):
        for path, why in led:
            if why is not None and (rel == path or (path.endswith("/") and rel.startswith(path))):
                used.add(path)
                break
        else:
            bad.append("%s:%d: %s" % (rel, n, line))
    for path, why in led:
        if why is not None and path not in used:
            bad.append("%s: %r excuses no hit any more, remove the line" % (LEDGER, path))
    return bad


def selftest():
    with tempfile.TemporaryDirectory() as t:
        def put(rel, s):
            os.makedirs(os.path.dirname(os.path.join(t, rel)) or t, exist_ok=True)
            open(os.path.join(t, rel), "w").write(s)
        put("host/build.tcl", "set_property HD.TANDEM 0 [current_design]\nwrite_bitstream x.bit\n")
        put("tools/pack.sh", "python3 tools/cor_pack.py pack-large --id x\ntools/icap_run.sh\n")
        put("docs/specs/T79.md", "pb_l2 and core_decouple, HD.RECONFIGURABLE, icap_load.py, cor_pack.py pack --partial --host-key\n")
        put("README.md", "the decoupler core_decouple of 0.3.x\n")
        if check(t):
            return "a clean tree is red: %s" % check(t)
        for rel, text in (("host/top.v", "wire pb_l2_x; // pb_l2\n"), ("host/top.v", "assign y = core_decouple ? 1'b0 : l2_y;\n"),
                          ("host/build.tcl", "set_property HD.RECONFIGURABLE true [get_cells l2]\n"),
                          ("tools/load.py", "def core_swap(): pass\n"), ("tools/load.py", "import partial_load\n"), ("tools/load.py", "import icap_load\n"),
                          ("ci/pack.sh", "python3 tools/cor_pack.py pack --core x\n"), ("ci/pack.sh", "x --partial y\n"), ("ci/pack.sh", "x --host-key y\n")):
            put(rel, text)
            if not check(t):
                return "%r in %s and the check is green" % (text.strip(), rel)
            os.remove(os.path.join(t, rel))
        put("cores/a/mono/top.v", "wire core_decouple;\n")
        if check(t):
            return "a hit under cores/ is red"
        os.remove(os.path.join(t, "cores/a/mono/top.v"))
        put("tools/a/top.v", "wire core_decouple;\n")
        if not check(t):
            return "a hit with no ledger line is green"
        put(LEDGER, "tools/a/\n")
        if not check(t):
            return "a ledger line without a reason excused a hit"
        put(LEDGER, "tools/a/ | T284 D9 (Alex): the large cores' own copies\n")
        if check(t):
            return "a ledger line did not excuse its folder: %s" % check(t)
        put("tools/b/top.v", "wire core_decouple;\n")
        if not check(t):
            return "a ledger line for tools/a/ excused tools/b/"
        os.remove(os.path.join(t, "tools/b/top.v"))
        os.remove(os.path.join(t, "tools/a/top.v"))
        if not check(t):
            return "a ledger line that excuses nothing is green"
    return None


if __name__ == "__main__":
    if "--selftest" in sys.argv:
        err = selftest()
        print("check_no_partition selftest: " + (err and "FAIL " + err or "ok (clean tree green; nine patterns each red; docs, cores/ and .md exempt; the ledger excuses its own path only, a stale or reasonless line is red)"))
        sys.exit(1 if err else 0)
    root = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
    bad = check(root)
    for b in bad:
        print(b)
    print("check_no_partition: %s" % ("%d hit(s)" % len(bad) if bad else "ok"))
    sys.exit(1 if bad else 0)
