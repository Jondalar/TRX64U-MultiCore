#!/usr/bin/env python3
"""Fill the columns 50T and 100T of the wiki's core list (Cores.md) from the registry: which core has a file for which FPGA.

    python3 tools/wiki_core_parts.py <wiki checkout> [--check] [--index <t50.json> <t100.json>]

A row belongs to the core whose `<id>.cor` it names, or whose repository it links when it names no file. A row the registry does not know keeps
its cells. --check writes nothing and exits 1 when the page would change. Run it after a core got its first file for a board."""
import json
import os
import re
import sys
import urllib.request

URL = "https://github.com/trx64-mc/registry/releases/download/index/index-%s.json"
YES, NO = "✓", "–"


def load(files):
    out = []
    for n, part in enumerate(("t50", "t100")):
        raw = open(files[n], "rb").read() if files else urllib.request.urlopen(URL % part, timeout=60).read()
        out.append({e["id"]: e["repository"] for e in json.loads(raw)["entries"] if e["kind"] == "core"})
    return out


def core_of(row, repos):
    m = re.search(r"[\[`]([a-z0-9_]+)\.core?[\]`]", row)
    if m:
        return m.group(1)
    # this repository is linked from rows of other cores too (issues, manual), so a link to it names no core
    return next((i for i, r in repos.items() if r != "Jondalar/TRX64U-MultiCore" and ("github.com/%s/" % r in row or "github.com/%s)" % r in row)), None)


def fill(text, t50, t100):
    repos, col, out = {**t100, **t50}, None, []
    for line in text.split("\n"):
        cells = line.split("|")
        if not line.startswith("|"):
            col = None
        elif "50T" in [c.strip() for c in cells]:
            col = [c.strip() for c in cells].index("50T")
        elif col and not line.startswith("|---"):
            cid = core_of(line, repos)
            if cid in repos:
                cells[col], cells[col + 1] = (" %s " % (YES if cid in t else NO) for t in (t50, t100))
                line = "|".join(cells)
        out.append(line)
    return "\n".join(out)


def main(argv):
    files = argv[argv.index("--index") + 1:][:2] if "--index" in argv else None
    page = os.path.join(argv[0], "Cores.md")
    old = open(page, encoding="utf-8").read()
    new = fill(old, *load(files))
    if "--check" in argv:
        return int(new != old)
    open(page, "w", encoding="utf-8").write(new)
    print("Cores.md: %s" % ("changed" if new != old else "up to date"))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
