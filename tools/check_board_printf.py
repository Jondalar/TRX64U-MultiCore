#!/usr/bin/env python3
"""The board's printf (host-app/software/system/small_printf.cc) knows d u i f s c p x X b B, the flags 0 and -, a width and a plain ".digits"; it does not know
a precision or width taken from the arguments ("%.*s", "%*d": the length is read as the string's address and foreign memory is printed) and no length modifier
(l ll z j t h). The native printf accepts them all and hides it. This check reads the string literals of the code that runs on the board and is red for such a conversion.

    tools/check_board_printf.py             check the tree
    tools/check_board_printf.py --selftest  plant each fault in a scratch text: every one must be found
"""
import os
import re
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
DIRS = ["host/app", "host-app/software/io/sd_card", "coreapp", "apps"]
OWN = ("apps/terminal",)      # links its own vsnprintf (src/tlibc.c: "*" for width and precision, l), not the board's
EXT = (".cc", ".c", ".h")
LIT = re.compile(r'"((?:[^"\\\n]|\\.)*)"')
BAD = re.compile(r'%(?:[-+ #0]*)(?:[0-9]*|\*)(?:\.(?:[0-9]*|\*))?(?:\*|(?:hh|h|ll|l|z|j|t|L)[diuoxXfeEgGscp])')


def strip_comment(line):
    q = False
    i = 0
    while i < len(line):
        c = line[i]
        if q and c == "\\":
            i += 2
            continue
        if c == '"':
            q = not q
        elif not q and line.startswith("//", i):
            return line[:i]
        i += 1
    return line


def find(text):
    text = re.sub(r"/\*.*?\*/", lambda m: "\n" * m.group(0).count("\n"), text, flags=re.S)
    out = []
    for ln, line in enumerate(text.split("\n"), 1):
        code = strip_comment(line)
        if code.lstrip().startswith(("*", "/*")):
            continue
        if re.match(r"\s*static const Seg \w+\[\]", code):        # host_core.cc: the foot's words, "%" stands for a key's name there ("% test"), no printf reads them
            continue
        for m in LIT.finditer(code):
            for b in BAD.finditer(m.group(1).replace("%%", "")):
                out.append((ln, b.group(0)))
    return out


def tree():
    bad = []
    for d in DIRS:
        for dp, _, fs in os.walk(os.path.join(ROOT, d)):
            if os.path.relpath(dp, ROOT).startswith(OWN):
                continue
            for f in fs:
                if f.endswith(EXT):
                    p = os.path.join(dp, f)
                    for ln, c in find(open(p, errors="replace").read()):
                        bad.append("%s:%d: %s" % (os.path.relpath(p, ROOT), ln, c))
    return bad


def selftest():
    cases = ['printf("%.*s", n, s);', 'printf("%*d", w, v);', 'printf("%zu", n);', 'printf("%ld", n);', 'printf("%lld", n);', 'printf("%5.*s", n, s);', 'printf("%hhu", n);']
    ok = ['printf("%s %d %u %x %02x %-8s %5d %.3s %%", a);', '// printf("%.*s")']
    for c in cases:
        if not find(c):
            print("selftest: not found: " + c)
            return 1
    for c in ok:
        if find(c):
            print("selftest: false finding: " + c)
            return 1
    print("check_board_printf selftest: ok")
    return 0


if __name__ == "__main__":
    if "--selftest" in sys.argv:
        sys.exit(selftest())
    b = tree()
    for x in b:
        print(x)
    print("check_board_printf: %s" % ("%d findings" % len(b) if b else "ok"))
    sys.exit(1 if b else 0)
