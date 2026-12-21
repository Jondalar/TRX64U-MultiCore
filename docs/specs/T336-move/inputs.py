"""The files a MultiCore core's flat build reads, relative to the tree: trace.tcl's record plus includes, $readmem and textio files."""
import os, re, subprocess, sys, tomllib, tempfile, shutil, glob
def inputs(mc, cid, trace):
    mc = os.path.realpath(mc)
    t = tomllib.load(open(f"{mc}/cores/{cid}/mono/core.toml", "rb"))
    env = dict(os.environ, TRX_STOP="synth", TRX_BUILD="build_trace_" + cid)
    for e in t.get("mono_env", []):
        k, v = e.split("=", 1); env[k] = v
    host = mc + "/host"; rec = tempfile.mktemp()
    r = subprocess.run(["tclsh", trace, f"../cores/{cid}/mono/build_mono.tcl", rec], cwd=host, env=env, capture_output=True, text=True)
    if not os.path.exists(rec): raise SystemExit("trace failed for %s:\n%s\n%s" % (cid, r.stdout[-1500:], r.stderr[-1500:]))
    files, incs = set(), []
    for l in open(rec).read().splitlines():
        if l[:2] == "F ": files.add(l[2:])
        elif l[:2] == "I ": incs.append(l[2:])
    bdir = host + "/build_trace_" + cid
    missing, todo, seen = set(), list(files), set()
    while todo:
        f = todo.pop()
        if f in seen or not re.search(r"\.(v|sv|vh|svh|vhd|vhdl|tcl)$", f): continue
        seen.add(f); s = open(f, errors="replace").read()
        s = re.sub(r"//[^\n]*", "", s) if not f.endswith((".vhd", ".vhdl")) else re.sub(r"--[^\n]*", "", s)
        for n in re.findall(r'`include\s+"([^"]+)"', s):
            for d in [os.path.dirname(f)] + incs:
                p = os.path.normpath(os.path.join(d, n))
                if os.path.isfile(p):
                    if p not in files: files.add(p); todo.append(p)
                    break
            else: missing.add((os.path.relpath(f, mc), n))
        for n in re.findall(r'"([\w./-]+\.(?:mem|hex|mif|rom|bin|dat|txt|vh|coe|mem\w*))"', s):
            for d in [os.path.dirname(f), host] + incs:
                p = os.path.normpath(os.path.join(d, n))
                if os.path.isfile(p): files.add(p); break
            else: missing.add((os.path.relpath(f, mc), n))
    # files the script copied into host/ (tables read by their bare name): the tracked file of the same name and bytes is the input
    un = subprocess.check_output(["git", "ls-files", "-o", "--", "host"], cwd=mc, text=True).split("\n")
    allf = subprocess.check_output(["git", "ls-files"], cwd=mc, text=True).split("\n")
    for u in filter(None, un):
        if u.startswith("host/build_trace"): continue
        data = open(mc + "/" + u, "rb").read()
        src = [t for t in allf if os.path.basename(t) == os.path.basename(u) and os.path.isfile(mc + "/" + t) and open(mc + "/" + t, "rb").read() == data and "/sim/" not in t]
        # the script's own order: the shared source trees before the core's copies
        src.sort(key=lambda t: (not t.startswith(("cores/c64u/trx_sid/mem", "cores/%s/" % cid)), not t.startswith("vendor/icepi"), t))
        if not src: raise SystemExit("no source for the copied " + u)
        files.add(mc + "/" + src[0])
    subprocess.check_call(["git", "clean", "-fdqx", "host"], cwd=mc)
    files = {f for f in files if os.path.exists(f) or f.startswith(bdir)}
    shutil.rmtree(bdir, ignore_errors=True)
    rel = sorted(os.path.relpath(f, mc) for f in files if not f.startswith(bdir))
    return rel, sorted(missing), t
if __name__ == "__main__":
    mc, tr = sys.argv[1:3]
    for cid in sys.argv[3:]:
        rel, miss, t = inputs(mc, cid, tr)
        out = [r for r in rel if not r.startswith("cores/%s/" % cid)]
        top = {}
        for r in out: k = "/".join(r.split("/")[:2]); top[k] = top.get(k, 0) + 1
        print(cid, len(rel), "outside:", top); [print("   missing", m) for m in miss]
        print("   host/:", [r for r in out if r.startswith("host/")])
