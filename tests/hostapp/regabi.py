#!/usr/bin/env python3
"""T239.4.2 D9: the stamp of the boundary between the host application and registry.u2a (REGAPP_ABI of host/app/lib/regabi.h).

Both sides compile host/app/lib/regapp.h and every header it includes from this tree (regclient.h, https.h, https_port.h, fileops.h, bootcfg.h, configlist.h,
found by following `#include "..."` through host/app/lib and coreapp/src, regabi.h itself left out). The stamp is the first 32 bits of the SHA-256 over those
headers in the order of their paths, each as its path and its code with the comments and the white space left out: a change of a comment does not move it,
any change of the code does. The host refuses an app of another stamp (regload.cc) and the app a host of another (regapp.cc); both end in F5's self-repair.

  python3 -I tests/hostapp/regabi.py           the stamp and the headers it covers
  python3 -I tests/hostapp/regabi.py --check   exit 1 when regabi.h holds another value (run_regload.sh)
"""
import hashlib
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
DIRS = ("host/app/lib", "coreapp/src")
TOP = "host/app/lib/regapp.h"
STAMP = "host/app/lib/regabi.h"


def code_of(text):
    """The text without comments, string and character literals kept, white space runs as one space."""
    out, i, n = [], 0, len(text)
    while i < n:
        c = text[i]
        if c in "\"'":
            j = i + 1
            while j < n and text[j] != c:
                j += 2 if text[j] == "\\" else 1
            out.append(text[i:j + 1])
            i = j + 1
        elif text.startswith("//", i):
            j = text.find("\n", i)
            i = n if j < 0 else j
        elif text.startswith("/*", i):
            j = text.find("*/", i + 2)
            out.append(" ")
            i = n if j < 0 else j + 2
        else:
            out.append(c)
            i += 1
    return " ".join("".join(out).split())


def resolve(name, here):
    for d in (os.path.dirname(here),) + DIRS:
        p = os.path.normpath(os.path.join(d, name))
        if os.path.isfile(os.path.join(ROOT, p)):
            return p
    return None


def headers():
    seen, todo = [], [TOP]
    while todo:
        p = todo.pop()
        if p in seen or p == STAMP:
            continue
        seen.append(p)
        for name in re.findall(r'^\s*#\s*include\s+"([^"]+)"', open(os.path.join(ROOT, p)).read(), re.M):
            q = resolve(name, p)
            if q is None:
                raise SystemExit("regabi: %s includes %s, which is in none of %s" % (p, name, ", ".join(DIRS)))
            todo.append(q)
    return sorted(seen)


def stamp(hs):
    h = hashlib.sha256()
    for p in hs:
        h.update(("%s\n%s\n" % (p, code_of(open(os.path.join(ROOT, p)).read()))).encode())
    return int(h.hexdigest()[:8], 16)


def main():
    hs = headers()
    s = stamp(hs)
    m = re.search(r"#define\s+REGAPP_ABI\s+0x([0-9a-fA-F]{8})u", open(os.path.join(ROOT, STAMP)).read())
    have = int(m.group(1), 16) if m else None
    if "--check" not in sys.argv:
        print("0x%08x %s" % (s, " ".join(hs)))
        return 0
    if have != s:
        print("FAIL abi: %s holds %s, the headers give 0x%08x (%s): put 0x%08xu into REGAPP_ABI" %
              (STAMP, "no REGAPP_ABI" if have is None else "0x%08x" % have, s, ", ".join(os.path.basename(p) for p in hs), s))
        return 1
    print("abi PASS: REGAPP_ABI 0x%08x is the stamp of %d headers (%s)" % (s, len(hs), ", ".join(os.path.basename(p) for p in hs)))
    return 0


if __name__ == "__main__":
    sys.exit(main())
