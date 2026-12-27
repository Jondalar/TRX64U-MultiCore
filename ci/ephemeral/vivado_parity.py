#!/usr/bin/env python3
# SPDX-License-Identifier: GPL-3.0-or-later
# PROVENANCE: TRX64-Ultimate ci/ephemeral/vivado_parity.py and vivado_report.py (its spec U27; Alex Damhuis' code in both repositories), T278 D7. Changed: MultiCore's entries.
"""T278 D7: is the Hetzner server's Vivado the builder's? One entry built on the server against the published release of the same name.

    ci/ephemeral/vivado_parity.py HZ_DIR RELEASE_DIR      the two entries: bitstreams, reports, manifest.json or wns.txt (ci/fetch_bits.py restores the second)

Parity, exit 0: per bitstream the same WNS, the same utilization (Slice LUTs, Slice Registers, Block RAM Tile, DSPs) and the same configuration data after the sync word but for
at most 8 bytes: a design whose constraints ask for the USR_ACCESS TIMESTAMP differs in that word and in the CRC after it at every build. Every differing byte is named. Else
exit 1. Markdown on stdout.
"""
import json
import os
import re
import sys

UTIL = ("Slice LUTs", "Slice Registers", "Block RAM Tile", "DSPs")
TIMESTAMP_BYTES = 8


def read(path):
    try:
        with open(path) as f:
            return f.read()
    except OSError:
        return None


def wns(d, stem):
    m = read(os.path.join(d, "manifest.json"))
    if m:
        return json.loads(m).get("wns_ns", "-")
    return dict(ln.split()[:2] for ln in (read(os.path.join(d, "wns.txt")) or "").splitlines() if len(ln.split()) >= 2).get(stem, "-")


def util(d, stem):
    """The utilization report beside the bitstream: <stem>.utilization.rpt; the host's bitstream c64_basic[_100t] has host[_100t].utilization.rpt."""
    t = read(os.path.join(d, stem + ".utilization.rpt")) or read(os.path.join(d, stem.replace("c64_basic", "host") + ".utilization.rpt")) or ""
    out = []
    for name in UTIL:
        m = re.search(r"^\| " + re.escape(name) + r"\s*\|\s*([0-9.]+)", t, re.M)
        out.append(m.group(1) if m else "-")
    return out


def body(path):
    """The .bit file from its sync word on: the header before it carries the build's date and time."""
    with open(path, "rb") as f:
        b = f.read()
    i = b.find(bytes.fromhex("aa995566"))
    return b[i:] if i >= 0 else b


def main():
    if len(sys.argv) != 3 or not all(os.path.isdir(d) for d in sys.argv[1:]):
        sys.exit("usage: vivado_parity.py HZ_DIR RELEASE_DIR (both directories)")
    hz, rel = sys.argv[1:]
    bits = [sorted(n for n in os.listdir(d) if n.endswith(".bit")) for d in (hz, rel)]
    ok = bool(bits[0]) and bits[0] == bits[1]
    print("| bitstream | WNS Hetzner | WNS release | LUT / FF / BRAM / DSP Hetzner | release | configuration data after the sync word | same |")
    print("|---|---|---|---|---|---|---|")
    for n in sorted(set(bits[0]) | set(bits[1])):
        if n not in bits[0] or n not in bits[1]:
            print("| %s | | | | | missing on one side | **no** |" % n)
            continue
        wh, wr, uh, ur = wns(hz, n[:-4]), wns(rel, n[:-4]), util(hz, n[:-4]), util(rel, n[:-4])
        a, b = body(os.path.join(hz, n)), body(os.path.join(rel, n))
        if len(a) != len(b):
            data, same = "length %d against %d" % (len(a), len(b)), False
        else:
            diff = [i for i in range(len(a)) if a[i] != b[i]] if a != b else []
            data = "equal" if not diff else "%d bytes differ (offsets %s%s)" % (len(diff), ", ".join(map(str, diff[:8])), ", ..." if len(diff) > 8 else "")
            same = len(diff) <= TIMESTAMP_BYTES
        same = same and wh == wr != "-" and uh == ur and "-" not in uh
        ok = ok and same
        print("| %s | %s | %s | %s | %s | %s | %s |" % (n, wh, wr, " / ".join(uh), " / ".join(ur), data, "yes" if same else "**no**"))
    print("\n**Parity: %s.**" % ("yes" if ok else "NO"))
    return 0 if ok else 1


if __name__ == "__main__":
    sys.exit(main())
