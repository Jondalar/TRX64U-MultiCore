#!/usr/bin/env python3
"""T394 D5: the generated tables of the wiki's Cores.md, from a checkout of the registry (trx64-mc/registry) read as data.

    python3 -I tools/wiki_cores.py <registry checkout> <wiki checkout>

Reads cores/*.toml and notes/*.toml and replaces what stands between the five pairs of markers in Cores.md: one table per group (D8) and the
table of what works. Every other byte of the page stays. A missing marker is an error and changes nothing. The registry's content is written by
outsiders: it is escaped into the cells, never run."""
import os
import sys
import tomllib
from urllib.parse import quote

OURS = "Jondalar"                                  # D8: the maintainer of the groups of this project and the owner of TRX64's repositories
GROUPS = ("trx64", "project", "community", "unmanaged")
BLOCKS = GROUPS + ("works",)
BEGIN = "<!-- cores:%s:begin (made by tools/wiki_cores.py from the registry; do not edit) -->"
END = "<!-- cores:%s:end -->"
NONE = "–"


def text(s):
    """A note's text as one cell: Markdown (links) stays, what ends a cell, a row or a marker does not."""
    s = "".join(c if c.isprintable() else " " for c in str(s))
    return s.replace("|", "&#124;").replace("<", "&lt;").replace(">", "&gt;")


def name(s):
    """A name as one cell: no Markdown link either."""
    return text(s).replace("[", "\\[").replace("]", "\\]")


def link(label, url):
    return "[%s](%s)" % (label, quote(str(url), safe=":/?=&#%+~@,;.-_"))


def toml(path):
    with open(path, "rb") as f:
        return tomllib.load(f)


def load(registry):
    """[(entry, notes)] of the entries the page lists (D8: no patch, nothing hidden), by name."""
    cores, out = os.path.join(registry, "cores"), []
    for f in sorted(os.listdir(cores)):
        if not f.endswith(".toml"):
            continue
        e = toml(os.path.join(cores, f))
        if e["kind"] == "patch" or e.get("listed") == "hidden":
            continue
        n = os.path.join(registry, "notes", f)
        out.append((e, toml(n) if os.path.exists(n) else {}))
    if not out:
        raise SystemExit("wiki_cores: no entry in %s" % cores)
    return sorted(out, key=lambda x: (x[0]["name"].casefold(), x[0]["id"]))


def group(e):
    """D8: the first rule that matches."""
    if e["maintainer"] != OURS:
        return "community"
    if e["state"] != "maintained":
        return "unmanaged"
    return "trx64" if e["repository"].split("/")[0] == OURS else "project"


def core_name(e):
    return name(e["name"]) + (" (test entry)" if e.get("listed") == "test" else "")


def row(e, notes):
    repo = "https://github.com/" + e["repository"]
    versions = [link(name(e[p]["version"]), e[p]["url"]) if p in e else NONE for p in ("t50", "t100")]
    docs = link("docs", notes["docs"]) if "docs" in notes else link("README", repo + "#readme")
    cells = [core_name(e), "`%s`" % name(e["id"]), link(name(e["maintainer"]), "https://github.com/" + e["maintainer"])] + versions
    return "| %s |" % " | ".join(cells + [name(e["state"]), docs, link(name(e["repository"]), repo)])


def blocks(entries):
    """{block: its table}."""
    out = {}
    for g in GROUPS:
        out[g] = ["| Core | Id | Maintainer | 50T | 100T | State | Docs | Source |", "|---|---|---|:---:|:---:|---|---|---|"]
        out[g] += [row(e, n) for e, n in entries if group(e) == g]
    out["works"] = ["| Core | Works | Does not work |", "|---|---|---|"]
    out["works"] += ["| %s | %s | %s |" % (core_name(e), text(n.get("works", NONE)), text(n.get("missing", NONE)))
                     for e, n in entries if e["kind"] == "core" and ("works" in n or "missing" in n)]
    return {k: "\n".join(v) for k, v in out.items()}


def fill(page, tables):
    """The page with every block replaced."""
    for k in BLOCKS:
        begin, end = BEGIN % k, END % k
        a, b = page.find(begin), page.find(end)
        if a < 0 or b < a or page.count(begin) != 1 or page.count(end) != 1:
            raise SystemExit("wiki_cores: Cores.md needs the markers %r ... %r, once each; nothing changed" % (begin, end))
        page = page[:a + len(begin)] + "\n" + tables[k] + "\n" + page[b:]
    return page


def main(argv):
    if len(argv) != 2:
        raise SystemExit(__doc__)
    path = os.path.join(argv[1], "Cores.md")
    with open(path, "rb") as f:
        old = f.read().decode("utf-8")
    new = fill(old, blocks(load(argv[0])))
    if new != old:
        with open(path, "wb") as f:
            f.write(new.encode("utf-8"))
    print("Cores.md: %s" % ("changed" if new != old else "up to date"))
    return 0


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
