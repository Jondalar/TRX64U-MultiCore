#!/usr/bin/env python3
"""T358 D4: no code names a path below the host's folder in the flash. Where the settings files lie is the settings block's (coreapp/src/setloc.h): every other C/C++ file
asks it. Red for a string literal (comments are cut) that holds /Flash/trx, Flash:/trx or starts a path with "/trx, in any file below coreapp, host, host-app, apps, uicore, app,
cores and common (vendor, tests and docs are not scanned) that is not the block and not on tools/settings_paths_allow.txt (`<path> <reason>`, one line a file; a line for a file that no
longer breaks the rule is red too, so the list only shrinks).
T358 D12, D14: the same for the cores folder: a literal with "/cores" followed by "/" or the end ("/SD/cores/x", "%s/cores") names a layout (the root's or /MultiCore's) and is the block's to
decide (setloc_cores_dirs, setloc_cores_prefix; the host's cm_cores_dirs and cm_cores_path are the join). Files under a `tests` folder and the page id "settings/cores" are not looked at. A file that
still holds one has a line `cores:<path> <reason>` on the same list, with its reason; the lines only shrink (a line for a file that no longer has one is red).

  tools/check_settings_paths.py [--root DIR]     exit 1 and a line per breach
  tools/check_settings_paths.py --selftest       plants a breach in a copy; it must be reported, the real tree must be green"""
import os
import re
import shutil
import sys
import tempfile

ROOTS = ("coreapp", "host", "host-app", "apps", "uicore", "app", "cores", "common")
EXT = (".c", ".cc", ".cpp", ".h", ".inc")
BLOCK = ("coreapp/src/setloc.h", "coreapp/src/setloc_paths.h")
BAD = re.compile(r'/Flash/trx|Flash:/trx|"/trx')
BAD_CORES = re.compile(r'(?<!settings)/cores(?=[/"])')


def code_strings(text):
    """The string literals of a C/C++ text, comments cut (a small lexer: // and /* */, string and char literals)."""
    out, i, n = [], 0, len(text)
    while i < n:
        c = text[i]
        if text.startswith("//", i):
            j = text.find("\n", i)
            i = n if j < 0 else j
        elif text.startswith("/*", i):
            j = text.find("*/", i + 2)
            i = n if j < 0 else j + 2
        elif c == '"':
            j = i + 1
            while j < n and text[j] != '"' and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            out.append(text[i:j + 1])
            i = j + 1
        elif c == "'":
            j = i + 1
            while j < n and text[j] != "'" and text[j] != "\n":
                j += 2 if text[j] == "\\" else 1
            i = j + 1
        else:
            i += 1
    return out


def breaches(root, cores=False):
    found = []
    for r in ROOTS:
        for d, _, files in os.walk(os.path.join(root, r)):
            for f in files:
                if not f.endswith(EXT):
                    continue
                p = os.path.join(d, f)
                rel = os.path.relpath(p, root)
                if rel in BLOCK:
                    continue
                try:
                    t = open(p, encoding="utf-8", errors="replace").read()
                except OSError:
                    continue
                if cores:
                    if "tests" not in rel.split(os.sep) and "cores" in t and any(BAD_CORES.search(s) for s in code_strings(t)):
                        found.append(rel)
                elif "trx" in t and any(BAD.search(s) for s in code_strings(t)):
                    found.append(rel)
    return sorted(found)


def allowed(root):
    a = {}
    p = os.path.join(root, "tools", "settings_paths_allow.txt")
    if os.path.exists(p):
        for ln in open(p):
            ln = ln.strip()
            if ln and not ln.startswith("#"):
                parts = ln.split(None, 1)
                a[parts[0]] = parts[1] if len(parts) > 1 else ""
    return a


def check(root):
    bad, al = breaches(root), allowed(root)
    errs = ["%s: names a path below /Flash/trx (setloc.h owns it: SetPath, setloc_cpath, setloc_load, setloc_save)" % b for b in bad if b not in al]
    errs += ["tools/settings_paths_allow.txt: %s has no reason" % k for k, v in al.items() if not v]
    errs += ["tools/settings_paths_allow.txt: %s no longer breaks the rule (remove the line)" % k for k in al if k not in bad and not k.startswith("cores:")]
    cbad = breaches(root, True)
    errs += ["%s: names the cores folder (setloc.h owns the layout: setloc_cores_dirs; host: cm_cores_dirs, cm_cores_path)" % b for b in cbad if "cores:" + b not in al]
    errs += ["tools/settings_paths_allow.txt: %s no longer names the cores folder (remove the line)" % k for k in al if k.startswith("cores:") and k[6:] not in cbad]
    return errs


def selftest():
    here = os.path.dirname(os.path.abspath(__file__))
    real = os.path.join(here, "..")
    errs = check(real)
    if errs:
        print("selftest: the real tree is not green:\n" + "\n".join(errs))
        return 1
    with tempfile.TemporaryDirectory() as t:
        os.makedirs(os.path.join(t, "coreapp", "src"))
        os.makedirs(os.path.join(t, "tools"))
        open(os.path.join(t, "coreapp", "src", "x.cc"), "w").write('// "/Flash/trx/host.cfg" in a comment is fine\nconst char *p = "/Flash/" "trx";\nconst char *q = "/Flash/trx/host.cfg";\n')
        got = check(t)
        if len(got) != 1 or "x.cc" not in got[0]:
            print("selftest: a planted breach was not reported exactly once: %r" % got)
            return 1
        open(os.path.join(t, "tools", "settings_paths_allow.txt"), "w").write("coreapp/src/x.cc a reason\ncoreapp/src/y.cc stale\n")
        got = check(t)
        if len(got) != 1 or "y.cc" not in got[0]:
            print("selftest: the allow list was not read: %r" % got)
            return 1
    with tempfile.TemporaryDirectory() as t:
        os.makedirs(os.path.join(t, "host", "app", "lib"))
        os.makedirs(os.path.join(t, "host", "app", "tests"))
        os.makedirs(os.path.join(t, "tools"))
        open(os.path.join(t, "host", "app", "lib", "z.cc"), "w").write('// "/SD/cores/x" in a comment is fine\nconst char *a = "settings/cores";\nconst char *b = "/%s/cores/%s.cor";\n')
        open(os.path.join(t, "host", "app", "tests", "t.cc"), "w").write('const char *b = "/SD/cores/x.cor";\n')
        got = check(t)
        if len(got) != 1 or "z.cc" not in got[0] or "cores folder" not in got[0]:
            print("selftest: a planted cores folder was not reported exactly once: %r" % got)
            return 1
        open(os.path.join(t, "tools", "settings_paths_allow.txt"), "w").write("cores:host/app/lib/z.cc a reason\ncores:host/app/lib/old.cc stale\n")
        got = check(t)
        if len(got) != 1 or "old.cc" not in got[0]:
            print("selftest: the cores allow list was not read: %r" % got)
            return 1
    print("check_settings_paths selftest: ok")
    return 0


if __name__ == "__main__":
    if "--selftest" in sys.argv:
        sys.exit(selftest())
    root = sys.argv[sys.argv.index("--root") + 1] if "--root" in sys.argv else os.path.join(os.path.dirname(os.path.abspath(__file__)), "..")
    errs = check(root)
    for e in errs:
        print(e)
    sys.exit(1 if errs else 0)
