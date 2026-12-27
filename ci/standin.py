#!/usr/bin/env python3
"""The stand-in core of the ci tests (T336 S9): since the thirteen cores left the tree, `diag` is the only core MultiCore builds, and a test that needs a second
core (a second lane, a core with another start kind, a core with ROMs) makes one from cores/diag in ITS OWN scratch tree. Nothing of it is ever in the repository.

  python3 -I ci/standin.py tree <dest>                        a scratch copy of this working tree (every file git lists, tracked or not, minus the ignored) with a git
                                                              repository of one commit in it, the plans and keys of the ci scripts read it
  python3 -I ci/standin.py core <tree> <id> [options]         cores/<id> in <tree> as a copy of cores/diag: mono/core.toml (the descriptor of a large core), app/sdk.toml
                                                              (the TOML B of an own app, `desc` set unless --plain), app/desc.toml and app/ue2emu.toml (the data description and the
                                                              emulator profile), every `diag` / `DIAG` / `Port Diagnostics` of them renamed
      --name NAME     the name of the core (default: "Stand-in <id>"); --ident WORD the four-character ID word of the profile (default: the id, upper case, cut or padded to 4)
      --order N       the build order (default 90 + the number of cores the tree has)
      --plain         a core with no app of its own: no app/ folder, no `desc` (the pipeline gives it a cor leg, no lane)
      --bench NAME    a bench of the core (repeatable): cores/<id>/sim/run_NAME.sh and the rows of `<id>_NAME` in ci/sims.txt, ci/sims.deps (cores/<id>) and ci/sims.lane (large:<id>)
      --source PATH   one more path in the core's `sources` (repeatable): the core's lane fires when it changes
      --commit        commit the core in <tree> (git add of cores/<id> and ci/sims.*, one commit)

The tests change what they need of the copy afterwards (a hotkey, a ROM row, `needs_program`, `[round]`); the helper is the one place that knows how a core of this
tree looks.
"""
import os
import re
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
GIT = ["git", "-c", "user.name=test", "-c", "user.email=test@example.invalid", "-c", "commit.gpgsign=false", "-c", "gc.auto=0", "-c", "maintenance.auto=false"]


def tree(dest):
    """A scratch copy of the working tree in `dest` with a git repository of one commit. Returns dest."""
    files = subprocess.run(["git", "ls-files", "-co", "--exclude-standard", "-z"], cwd=ROOT, capture_output=True, check=True).stdout.split(b"\0")
    for f in files:
        if not f:
            continue
        rel = f.decode()
        src = os.path.join(ROOT, rel)
        if not os.path.lexists(src):          # listed, removed in the working tree
            continue
        dst = os.path.join(dest, rel)
        os.makedirs(os.path.dirname(dst), exist_ok=True)
        if os.path.islink(src):
            os.symlink(os.readlink(src), dst)
        else:
            shutil.copy2(src, dst)
    subprocess.run(["git", "init", "-q", dest], check=True)
    subprocess.run(["git", "-C", dest, "add", "-A"], check=True)
    subprocess.run(GIT + ["-C", dest, "commit", "-q", "-m", "scratch copy of the tree"], check=True)
    return dest


def core(tr, cid, name=None, ident=None, order=None, plain=False, commit=False, benches=(), sources=()):
    """cores/<cid> in the tree `tr`, made from cores/diag of this tree. Returns the core's folder."""
    name = name or "Stand-in " + cid
    ident = (ident or cid.upper() + "____")[:4]
    if order is None:
        order = 90 + len([d for d in os.listdir(os.path.join(tr, "cores")) if os.path.isdir(os.path.join(tr, "cores", d))])
    out = os.path.join(tr, "cores", cid)
    if os.path.exists(out):
        raise SystemExit("standin: %s exists" % out)

    def read(rel):
        return open(os.path.join(ROOT, "cores", "diag", rel), encoding="utf-8").read()

    def put(rel, text):
        p = os.path.join(out, rel)
        os.makedirs(os.path.dirname(p), exist_ok=True)
        open(p, "w", encoding="utf-8").write(text)

    def rename(text):
        return text.replace("Port Diagnostics", name).replace("diag", cid).replace("DIAG", ident)

    mono = rename(read("mono/core.toml"))
    mono = re.sub(r"(?m)^parts\s*=.*\n", "", mono)                 # T53 D6: a stand-in is a core for the XC7A50T only, as every core without the line
    mono = re.sub(r"^order\s*=\s*\d+", "order        = %d" % order, mono, flags=re.M)
    mono = re.sub(r"^short\s*=\s*\"[^\"]*\"", 'short        = "%s"' % ident, mono, flags=re.M)
    if sources:
        mono = re.sub(r"^sources\s*=\s*\[", lambda m: m.group(0) + "".join('"%s", ' % x for x in sources), mono, flags=re.M)
    put("mono/core.toml", mono)
    for b in benches:
        put("sim/run_%s.sh" % b, "echo PASS %s_%s\n" % (cid, b))
        for f, row in (("sims.txt", "1|%s_%s|120|sh cores/%s/sim/run_%s.sh" % (cid, b, cid, b)), ("sims.deps", "%s_%s: cores/%s" % (cid, b, cid)),
                       ("sims.lane", "%s_%s: large:%s" % (cid, b, cid))):
            path = os.path.join(tr, "ci", f)
            lead = "" if open(path, encoding="utf-8").read().endswith("\n") else "\n"
            with open(path, "a", encoding="utf-8") as fh:
                fh.write(lead + row + "\n")
    if not plain:
        sdk = read("app/sdk.toml")
        app = sdk[:sdk.index("[[library]]")]                      # the [app] table alone: no library, no test list, the app of a stand-in is not built
        app = "\n".join(l for l in app.splitlines() if not l.startswith("#") and not re.match(r"^(sd|render|toml_a|base_toml_a|base_blocks)\s*=", l)) + "\n"
        put("app/sdk.toml", rename(app))
        put("app/desc.toml", rename(read("app/desc.toml")))
        put("app/ue2emu.toml", rename(read("app/ue2emu.toml")))
    if commit:
        subprocess.run(["git", "-C", tr, "add", os.path.join("cores", cid), "ci"], check=True)
        subprocess.run(GIT + ["-C", tr, "commit", "-q", "-m", "stand-in core " + cid], check=True)
    return out


def main(argv):
    if len(argv) == 2 and argv[0] == "tree":
        tree(argv[1])
        return 0
    if len(argv) >= 3 and argv[0] == "core":
        kw, i = {}, 3
        while i < len(argv):
            a = argv[i]
            if a == "--plain":
                kw["plain"] = True
            elif a == "--commit":
                kw["commit"] = True
            elif a in ("--bench", "--source") and i + 1 < len(argv):
                kw.setdefault("benches" if a == "--bench" else "sources", []).append(argv[i + 1])
                i += 1
            elif a in ("--name", "--ident", "--order") and i + 1 < len(argv):
                kw[a[2:]] = int(argv[i + 1]) if a == "--order" else argv[i + 1]
                i += 1
            else:
                print(__doc__, file=sys.stderr)
                return 2
            i += 1
        core(argv[1], argv[2], **kw)
        return 0
    print(__doc__, file=sys.stderr)
    return 2


if __name__ == "__main__":
    sys.exit(main(sys.argv[1:]))
