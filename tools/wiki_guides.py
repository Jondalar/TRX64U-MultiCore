#!/usr/bin/env python3
"""Copy the three developer guides of docs/dev into a checkout of this repository's GitHub wiki.

    git clone https://github.com/Jondalar/TRX64U-MultiCore.wiki.git <wiki>
    python3 tools/wiki_guides.py <wiki> [--check]

Links between the guides become wiki links, every other relative link the file's address on `integration`; a line under the title names the
source. --check writes nothing and exits 1 when a page would change (the date of the copy does not count). Run it when a guide changes, then
commit and push the wiki."""
import datetime
import os
import posixpath
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
BLOB = "https://github.com/Jondalar/TRX64U-MultiCore/blob/integration/"
PAGES = {"sdk-guide.md": "Using-the-SDK", "core-app-guide.md": "Writing-a-core-application", "core-guide.md": "Building-your-own-core"}


def page(name):
    text = open(os.path.join(ROOT, "docs", "dev", name), encoding="utf-8").read()

    def link(m):
        path, _, anchor = m.group(1).partition("#")
        if "://" in path or not path or path.startswith("mailto:"):
            return m.group(0)
        to = PAGES.get(path) or BLOB + posixpath.normpath("docs/dev/" + path)
        return "](%s%s)" % (to, "#" + anchor if anchor else "")
    text = re.sub(r"\]\(([^)\s]+)\)", link, text)
    title, rest = text.split("\n", 1)
    note = "> This page is a copy of [`docs/dev/%s`](%sdocs/dev/%s) on `integration`, %s. The repository's file is the source." % (
        name, BLOB, name, datetime.date.today().isoformat())
    return title + "\n\n" + note + "\n" + rest


def main():
    args = [a for a in sys.argv[1:] if a != "--check"]
    if len(args) != 1 or not os.path.isdir(args[0]):
        sys.exit(__doc__)
    stale = 0
    for name, wiki in PAGES.items():
        path, new = os.path.join(args[0], wiki + ".md"), page(name)
        old = open(path, encoding="utf-8").read() if os.path.exists(path) else ""
        day = re.compile(r"(on `integration`, )\d{4}-\d\d-\d\d")
        same = day.sub(r"\1", old) == day.sub(r"\1", new)
        print("%-9s %s" % ("same" if same else "changed", wiki))
        if not same:
            stale += 1
            if "--check" not in sys.argv:
                open(path, "w", encoding="utf-8").write(new)
    if stale and "--check" in sys.argv:
        sys.exit(1)


if __name__ == "__main__":
    main()
