"""Move cores of MultiCore into a repository of their own: move.py <repo folder> <spec.toml>. The tree keeps MultiCore's shape, the core keeps its
own mono/build_mono.tcl; Vivado reads the same files. The lean pipeline comes from the Amiga repository."""
import hashlib, json, os, re, shutil, subprocess, sys, tomllib
S = os.path.dirname(os.path.abspath(__file__)); sys.path.insert(0, S)
from inputs import inputs
from trx64mc import kitindex, sources
MC, TPL = S + "/mc", os.path.expanduser("~/Development/trx64-mc-amiga")
out = os.path.abspath(sys.argv[1]); spec = tomllib.load(open(sys.argv[2], "rb")); repo = spec["repo"]; cores = spec["core"]; ids = [c["id"] for c in cores]
sha = lambda p: hashlib.sha256(open(p, "rb").read()).hexdigest()
ls = lambda d, *a: [f for f in subprocess.check_output(["git", "ls-files", "-z", *a], cwd=d).decode().split("\0") if f]
mccommit = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=MC, text=True).strip()
if os.path.exists(out): raise SystemExit(out + " exists")
os.makedirs(out)
def cp(src, rel):
    d = os.path.join(out, rel); os.makedirs(os.path.dirname(d), exist_ok=True); shutil.copy2(src, d)
SKIP = ("cores/", "host/", "vendor/", "trx64.sources.toml", "README.md", "BUILD.md", "CONTRIBUTING.md", "PROVENANCE.md", "LICENSING.md", "trx64.toml", "tools/vivado_lib.tcl", "tools/build_core.tcl")
for f in ls(TPL):
    if not f.startswith(SKIP): cp(TPL + "/" + f, f)
# --- the cores and what they read outside their folder
ext = {}
for c in cores:
    cid = c["id"]
    rel, miss, t = inputs(MC, cid, S + "/trace.tcl"); c["t"] = t
    drop = tuple("cores/%s/%s" % (cid, x) for x in ["mono/reports/", "mono/core.toml", "mono/build.sh"] + c.get("drop", []))
    for f in ls(MC, "cores/" + cid):
        if not f.startswith(drop): cp(MC + "/" + f, f)
    ext[cid] = [r for r in rel if not r.startswith("cores/%s/" % cid)]
    lost = [r for r in rel if r.startswith(drop)]
    if lost: raise SystemExit("dropped but read: %s" % lost)
    for r in ext[cid]: cp(MC + "/" + r, r)
    c["miss"] = miss
notices = [f for f in ls(MC, "vendor/gideon", "vendor/icepi", "cores/c64u", "cores/c1541", "cores/common", "cores/zx", "cores/amiga1200/sd", "cores/amiga1200/rtl")
           if re.search(r"(^|/)(LICEN[CS]E[^/]*|COPYING[^/]*|NOTICE[^/]*|VENDOR\.md|ORIGIN\.md|PROVENANCE\.md)$", f)]
have = {os.path.dirname(r) for v in ext.values() for r in v}
def covers(n):
    d = os.path.dirname(n)
    return any(h == d or h.startswith(d + "/") for h in have)
for n in notices:
    if covers(n): cp(MC + "/" + n, n)
for f in spec.get("tools", []): cp(MC + "/" + f, f)
for f, to in spec.get("copy", {}).items(): cp(MC + "/" + f, to)
# --- the shared tools: no tools/build_core.tcl, every core has its own build.tcl
def sub(p, prs):
    q = out + "/" + p; s = open(q).read()
    for x, y in prs:
        assert s.count(x) >= 1, (p, x[:70]); s = s.replace(x, y)
    open(q, "w").write(s)
sub("tools/stage_core.py", [('("build_core.sh", "build_core.tcl", "stage_core.py")', '("build_core.sh", "stage_core.py")')])
sub("ci/keys.py", [('["tools/build_core.sh", "tools/build_core.tcl", "tools/stage_core.py"]', '["tools/build_core.sh", "tools/stage_core.py"]'), ("tools/build_core.sh,\ntools/build_core.tcl and tools/stage_core.py", "tools/build_core.sh and\ntools/stage_core.py")])
q = out + "/tools/build_core.sh"; s = open(q).read()
s, n = re.subn(r'tcl="\.\./tools/build_core\.tcl"\n.*?\n\[ -f "\$st/tools/build_core\.tcl" \][^\n]*\n', '[ -f "$ROOT/cores/$id/build.tcl" ] || { echo "build_core: no cores/$id/build.tcl" >&2; exit 1; }\ntcl="../cores/$id/build.tcl"\n', s, flags=re.S); assert n == 1
s, n = re.subn(r"# Vivado runs in stage/host with cores/<id>/build\.tcl, else tools/build_core\.tcl\. (.*?)# core\.toml may also set.*?(# --stage-only builds)", lambda m: "# Vivado runs in stage/host with cores/<id>/build.tcl. " + m.group(1) + m.group(2), s, flags=re.S); assert n == 1
s, n = re.subn(r' TRX_RTL="\$\(cfg rtl\)".*?TRX_INCLUDE_DIRS="\$\(cfg include_dirs\)" \\\n  ', "", s, flags=re.S); assert n == 1
open(q, "w").write(s)
sub("ci/lint.sh", [("git ls-files '*FROM' | grep -E '(^|/)FROM$'", "git ls-files '*FROM' | grep -E '^[^c][^/]*/.*FROM$|^ci/FROM$'")])
sub("docs/upstream/pipeline.md", [("- `tools/build_core.sh`, `tools/build_core.tcl`, `tools/stage_core.py`;", "- `tools/build_core.sh`, `tools/stage_core.py`;")])
sub("tools/harness.py", [('if os.path.isfile(os.path.join(d, "core.toml")) and not os.path.exists(mono):\n            os.makedirs(mono)', 'if os.path.isfile(os.path.join(d, "core.toml")) and not os.path.exists(os.path.join(mono, "core.toml")):\n            os.makedirs(mono, exist_ok=True)'),
  (" The repository itself has no mono/ folder.", "")])
sub("ci/lint.sh", [("""        if python3 -I "$SDK_TOOLS/descrec.py" drivers "$A/gateware.toml" "$T/drv" "${maps[@]}" > /dev/null; then""",
"""        # the driver table app_build made above (it has the blocks of the base the TOML B names in base_blocks); without one, from the core's TOML A alone
        if { [ -f "$T/app/drv/drvtab.h" ] && cp "$T/app/drv/"* "$T/drv/"; } || python3 -I "$SDK_TOOLS/descrec.py" drivers "$A/gateware.toml" "$T/drv" "${maps[@]}" > /dev/null; then""")])
for f, prs in spec.get("edit", {}).items(): sub(f, prs)
# --- the build: MultiCore's own script behind tools/build_core.sh
for c in cores:
    cid, t, cd = c["id"], c["t"], "%s/cores/%s" % (out, c["id"])
    env = "".join('set ::env(%s) {%s}\n' % tuple(e.split("=", 1)) for e in t.get("mono_env", []))
    open(cd + "/build.tcl", "w").write('''# SPDX-License-Identifier: GPL-3.0-or-later
# The flat build of this core: mono/build_mono.tcl with the build variant below. tools/build_core.sh runs it in build/%s/stage/host, with TRX_BUILD
# (the output folder) and TRX_STOP set; every file it reads comes from the stage (stage.toml, this folder).
foreach v {TRX_FEATURES TRX_DEFS} { if {[info exists ::env($v)]} { unset ::env($v) } }
%ssource ../cores/%s/mono/build_mono.tcl
if {[file exists $::env(TRX_BUILD)/%s_mono.bit]} { file rename -force $::env(TRX_BUILD)/%s_mono.bit $::env(TRX_BUILD)/%s.bit }
''' % (cid, env, cid, cid, cid, cid))
    desc = open(cd + "/app/desc.toml").read()
    short = re.search(r'^short\s*=\s*"([^"]*)"', desc, re.M)
    name = re.search(r'^\[core\].*?^name\s*=\s*"([^"]*)"', desc, re.S | re.M)
    v = t["version"].split("."); ver = "%s.%d.0" % (v[0], int(v[1]) + 1)
    c["name"], c["version"] = (name.group(1) if name else t["name"]), ver
    with open(cd + "/core.toml", "w") as f:
        f.write("# The core's descriptor. Moved from TRX64U-MultiCore (PROVENANCE.md). The gateware's build variant is in build.tcl, not here.\n")
        f.write('id           = "%s"\nname         = "%s"\n' % (cid, c["name"]))
        if short or t.get("short"): f.write('short        = "%s"\n' % (t.get("short") or short.group(1)))
        f.write('version      = "%s"\nexperimental = %s\n' % (ver, "false" if spec["state"] == "maintained" else "true"))
        f.write('@EXTRA@icon         = "logo/icon.rgb565"\n')
    with open(cd + "/stage.toml", "w") as f:
        f.write("# The files this core's build reads outside its own folder: stage path = file of this repository (tools/stage_core.py).\nschema = 1\n\n[files]\n")
        for r in ext[cid]: f.write('"%s" = "%s"\n' % (r, r))
# --- the ports beside the contract
sys.path.insert(0, out + "/tools")
import importlib; lp = importlib.import_module("layer2_ports")
for c in cores:
    cd = "%s/cores/%s" % (out, c["id"])
    want = lp.contract(); got = lp.module_ports("%s/layer2_%s.v" % (cd, c["id"]), "layer2_" + c["id"])
    extra = [n for n in got if n not in want]; lack = [n for n in want if n not in got]; diff = [n for n in got if n in want and got[n] != want[n]]
    c["ports"] = (extra, lack, diff)
    s = open(cd + "/core.toml").read()
    open(cd + "/core.toml", "w").write(s.replace("@EXTRA@", "layer2_extra = [%s]\n" % ", ".join('"%s"' % n for n in extra) if extra else ""))
# --- source history: files that equal a file of the kit
kit = kitindex.from_dict(json.load(open(S + "/store/kit-0.1.0.kit-index.json")))
by = {}
for comp in kit.components:
    for f in comp.files: by.setdefault(f.sha256, []).append((comp, f))
def tail(a, b):
    a, b = a.split("/")[::-1], b.split("/")[::-1]; n = 0
    while n < min(len(a), len(b)) and a[n] == b[n]: n += 1
    return n
hist = {}
scoped = [(None, sorted({r for v in ext.values() for r in v}))] + [(c["id"], [os.path.relpath(os.path.join(d, x), out) for d, _, fs in os.walk("%s/cores/%s" % (out, c["id"])) for x in fs]) for c in cores]
for scope, files in scoped:
    comps = {}
    for r in sorted(files):
        if scope and r.startswith(("cores/%s/app/" % scope, "cores/%s/sim/" % scope, "cores/%s/logo/" % scope)): continue
        p = out + "/" + r
        if scope is None and any(r.startswith("cores/%s/" % i) for i in ids): continue
        if os.path.getsize(p) < 64: continue
        cand = by.get(sha(p))
        if not cand: continue
        comp, kf = max(cand, key=lambda x: (tail(x[1].path, r), not x[0].id.startswith("reference-machines/"), x[0].id))
        comps.setdefault(comp.id, []).append(sources.SourceFile(kf.path, r, kf.sha256, kf.mode))
    # one original at one place per component and scope: a second copy of the same original stays unrecorded
    srcs = []
    for cid, fl in sorted(comps.items()):
        seen, keep = set(), []
        for f in fl:
            if f.from_ not in seen: seen.add(f.from_); keep.append(f)
        srcs.append(sources.Source(cid, kit.release, kit.repository, kit.commit, kit.archive_sha256, keep))
    if srcs: sources.write(out + ("/cores/%s/" % scope if scope else "/") + sources.NAME, sources.Sources(srcs))
    hist[scope] = {s.id: len(s.files) for s in srcs}
sources.load_all(out)
# --- documents
L = lambda *a: "\n".join(a) + "\n"
title = spec["title"]; R = "trx64-mc/" + repo; plural = "s" if len(ids) > 1 else ""
nfiles = {i: len(ext[i]) for i in ids}
tpl_toml = open(TPL + "/trx64.toml").read()
tpl_toml = re.sub(r'name = "amiga"', 'name = "%s"' % repo, tpl_toml); tpl_toml = tpl_toml.replace('cores = ["amiga", "amiga1200"]', "cores = [%s]" % ", ".join('"%s"' % i for i in ids))
tpl_toml = re.sub(r"# the cores the pipeline builds[^\n]*", "# the cores the pipeline builds, each cores/<id>/core.toml", tpl_toml).replace('state = "maintained"', 'state = "%s"' % spec["state"])
open(out + "/trx64.toml", "w").write(tpl_toml)
table = L("| Core | Folder | Version |", "|---|---|---|", *["| %s | `cores/%s/` | %s |" % (c["name"], c["id"], c["version"]) for c in cores]).rstrip()
open(out + "/README.md", "w").write(L("# " + title, "", "%s for TRX64U MultiCore on the C64 Ultimate and the Ultimate 64 Elite II (XC7A50T)." % spec["what"], "", table, "",
  "Each core is a large core: its own bitstream, its own `.cor`, its own app. State in the registry: %s." % spec["state"], "", *spec["about"].strip().split("\n"), "",
  "## Get it", "", "Install from the host menu (F5 Download) once the core is in the [registry](https://github.com/trx64-mc/registry), or take the `.cor` of a",
  "[release](https://github.com/%s/releases) and copy it to `cores/` on the USB stick or the SD card. `manifest.json` and `SHA256SUMS` beside it give its SHA-256." % R, "",
  "## Build", "", "[BUILD.md](BUILD.md). Everything the bitstream%s built from is in this repository." % (" is" if len(ids) == 1 else "s are"), "",
  "## Issues and changes", "", "Report problems with %s in this repository's issues. [CONTRIBUTING.md](CONTRIBUTING.md)." % ("this core" if len(ids) == 1 else "these cores"), "",
  "## Licence", "", "GPL-3.0 ([LICENSE](LICENSE)). Files copied from elsewhere keep their own notices ([LICENSING.md](LICENSING.md), [PROVENANCE.md](PROVENANCE.md))."))
open(out + "/BUILD.md", "w").write(L("# Build " + title, "", "Linux on x86-64, docker, and your own `vivado-env:2024.1` image (Vivado 2024.1 is not redistributable:",
  "[docs/upstream/runner-local.md](docs/upstream/runner-local.md#the-vivado-env-image)).", "", "```", *["tools/build_local.sh " + i for i in ids], "```", "",
  "builds the bitstream, the app and `build/<id>/<id>.cor`, and prints WNS, the size and the SHA-256 of the `.cor`. Details:", "[docs/upstream/build-local.md](docs/upstream/build-local.md).", "",
  "- `tools/build_core.sh <id> --stage-only` writes the stage `build/<id>/stage`: the files of `cores/<id>/stage.toml` and the core's folder, in the tree", "  shape of TRX64U MultiCore. Nothing is fetched.",
  "- `cores/<id>/build.tcl` holds the build variant and runs `cores/<id>/mono/build_mono.tcl`, the script that reads the sources and routes the design.",
  "  A new source file is named there (or in the Tcl list it sources); a file outside the core's folder also gets a line in `stage.toml`.",
  "- `tools/pack_core.sh <id> --app-only` links the app without Vivado. `ci/lint.sh core:<id>` checks the ports, the stage and the app against the pinned", "  SDK and runs the app's tests.", "",
  "## In the pipeline", "", "Every push runs lint, the app, the `.cor` and the emulator round ([docs/upstream/pipeline.md](docs/upstream/pipeline.md)). Vivado runs on a rented",
  "server (`trx64.toml` `[vivado] host = \"ephemeral\"`), and only when no release holds the bitstream of the current sources."))
open(out + "/CONTRIBUTING.md", "w").write(L("# Contributing to " + title, "", "- Open an issue first for anything larger than a fix, then a pull request against `main`.",
  "- A pull request runs lint, the app, the `.cor` (with a bitstream this repository has published) and the emulator round on GitHub's runners. It never",
  "  reaches the Vivado machines; a change of the gateware gets its bitstream after the merge.",
  "- All files are this repository's own and may be changed here. A fix that helps every core is welcome in",
  "  [sdk-foundation](https://github.com/trx64-mc/sdk-foundation) (gateware blocks, SDK) or [core-example](https://github.com/trx64-mc/core-example) (pipeline) too.",
  "- Never commit a ROM, a disk or cartridge image, firmware or any file you may not distribute. A file from elsewhere keeps its notice and goes into",
  "  [PROVENANCE.md](PROVENANCE.md).", "- Commits in English, small, one change each.", "", "By sending a pull request you license your contribution under the GPL-3.0 ([LICENSING.md](LICENSING.md))."))
others = sorted({"/".join(r.split("/")[:2]) for v in ext.values() for r in v if not any(r.startswith("cores/%s/" % i) for i in ids)})
nt = [n for n in ls(out, "-o", "--exclude-standard") if 0] if os.path.isdir(out + "/.git") else []
allnot = sorted(os.path.relpath(os.path.join(d, x), out) for d, _, fs in os.walk(out) for x in fs if re.match(r"(LICEN[CS]E|COPYING|NOTICE|VENDOR\.md|ORIGIN\.md|PROVENANCE\.md)", x))
open(out + "/PROVENANCE.md", "w").write(L("# Provenance of " + title, "", "| Path | Source |", "|---|---|",
  *["| `cores/%s/` | [Jondalar/TRX64U-MultiCore](https://github.com/Jondalar/TRX64U-MultiCore) `cores/%s/` at commit `%s`: a plain copy, the history stays there. Written here: `core.toml`, `build.tcl`, `stage.toml`, `trx64.sources.toml`. Not taken: `mono/core.toml`, `mono/build.sh`, `mono/reports/`%s |" % (i, i, mccommit, "".join(", `%s`" % x for x in next(c for c in cores if c["id"] == i).get("drop", []))) for i in ids],
  "| %s | the files the cores' builds read there, same paths, same commit |" % ", ".join("`%s`" % o for o in others),
  *(["| %s | the core's generators and helpers, same paths, same commit |" % ", ".join("`%s`" % f for f in spec["tools"])] if spec.get("tools") else []),
  "| `ci/`, `.github/`, `tools/` (the rest), `tests/`, `runners/`, `vivado/`, `docs/upstream/` | [trx64-mc/core-example](https://github.com/trx64-mc/core-example) `ab7db40`, changed to build from this repository's own files; a folder with a `FROM` names its older source |",
  "| `contract/` | the port list of the host top from [trx64-mc/sdk-foundation](https://github.com/trx64-mc/sdk-foundation) |",
  "| the SDK, the build and emulator images | not in git: `sdk.pin` and `ci/images.env` name them by digest |", "",
  "Files that equal a file of the foundation's kit are listed in `trx64.sources.toml` and `cores/<id>/trx64.sources.toml` with the block, the original path",
  "and its SHA-256 (kit-0.1.0). `trx64mc-cli outdated` compares them with newer kits.", "", "## Notices of the third-party files", "", *["- [%s](%s)" % (n, n) for n in allnot if n not in ("PROVENANCE.md", "LICENSE")]))
open(out + "/LICENSING.md", "w").write(L("# Licensing", "", "This repository is GPL-3.0-or-later ([LICENSE](LICENSE)) as a whole. Files from elsewhere keep their own terms; the notices beside them say which:", "",
  *["- [%s](%s)" % (n, n) for n in allnot if n not in ("PROVENANCE.md", "LICENSE")], "", "No ROM, disk or cartridge image is in this repository, a release or a `.cor`."))
json.dump({c["id"]: {"ports": c["ports"], "outside": len(ext[c["id"]]), "missing": c["miss"], "version": c["version"], "name": c["name"]} for c in cores}, open(S + "/%s.json" % repo, "w"), indent=1)
for c in cores: print(c["id"], c["name"], c["version"], "outside", len(ext[c["id"]]), "ports extra/lack/diff", c["ports"], "history", sum(hist[c["id"]].values()))
print("shared history", sum(hist[None].values()), "of", len({r for v in ext.values() for r in v}))
