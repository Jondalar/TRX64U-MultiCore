#!/usr/bin/env python3
"""T293 S1: ci/plan.py is_version_only over a throw-away git repository: a push whose changed files are all version files (the four files, a core.toml only in
its version line, documentation beside them) is version-only; one more changed line of any other file, a changed core.toml line, a new core or no change is not.
Unit and happy path.

  python3 -I ci/test_plan_version.py
"""
import os, subprocess, sys, tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
fails = []


def want(name, ok):
    print(("ok   " if ok else "FAIL ") + name)
    if not ok:
        fails.append(name)


with tempfile.TemporaryDirectory() as td:
    os.environ["CI_DATA_ROOT"] = td
    import plan as P

    def g(*a):
        return subprocess.run(["git", "-C", td, "-c", "user.name=t", "-c", "user.email=t@t", *a], capture_output=True, text=True, check=True).stdout.strip()

    def put(path, text):
        full = os.path.join(td, path)
        os.makedirs(os.path.dirname(full) or td, exist_ok=True)
        open(full, "w").write(text)

    g("init", "-q")
    for f in P.VERSION_FILES:
        put(f, 'version = "0.3.0"\n')
    put("cores/x/core.toml", 'id = "x"\nversion      = "0.1.0"   # note\n[sources]\nversion = "keep"\nfiles = ["a.v"]\n')
    put("host-app/app.cc", "int a;\n")
    put("TODO.md", "x\n")
    g("add", "."); g("commit", "-q", "-m", "base")
    base = g("rev-parse", "HEAD")

    def after(edit):
        g("reset", "-q", "--hard", base)
        edit()
        g("add", "-A"); g("commit", "-q", "--allow-empty", "-m", "c")
        head = g("rev-parse", "HEAD")
        names = set(p for p in g("diff", "--name-only", "-z", base, head).split("\0") if p)
        return P.is_version_only(base, head, names)

    def bump():
        for f in P.VERSION_FILES:
            put(f, 'version = "0.3.1"\n')

    want("the four version files only", after(bump))
    want("one of them", after(lambda: put("bundle.toml", 'version = "0.3.1"\n')))
    want("core.toml, version line only", after(lambda: put("cores/x/core.toml", 'id = "x"\nversion      = "0.1.1"   # new\n[sources]\nversion = "keep"\nfiles = ["a.v"]\n')))
    want("version files with documentation beside them", after(lambda: (bump(), put("TODO.md", "y\n"), put("docs/specs/a.md", "z\n"))))
    want("documentation only is not version-only", not after(lambda: put("TODO.md", "y\n")))
    want("version files plus one source line", not after(lambda: (bump(), put("host-app/app.cc", "int b;\n"))))
    want("core.toml with a changed sources line", not after(lambda: put("cores/x/core.toml", 'id = "x"\nversion      = "0.1.0"\n[sources]\nversion = "keep"\nfiles = ["b.v"]\n')))
    want("core.toml with a changed version key inside a table", not after(lambda: put("cores/x/core.toml", 'id = "x"\nversion      = "0.1.0"   # note\n[sources]\nversion = "other"\nfiles = ["a.v"]\n')))
    want("a new core.toml", not after(lambda: put("cores/y/core.toml", 'version = "0.1.0"\n')))
    want("no change", not after(lambda: None))

print("test_plan_version: %s" % ("FAILED: " + ", ".join(fails) if fails else "ok"))
sys.exit(1 if fails else 0)
