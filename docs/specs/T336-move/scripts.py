"""Turn a core-example repository whose cores were adopted (cores/<id>/stage.toml, sources in the tree) into one that builds from its own files."""
import re, sys
def sub(p, prs):
    s = open(p).read()
    for a, b in prs:
        assert s.count(a) == 1, (p, s.count(a), a[:70])
        s = s.replace(a, b)
    open(p, "w").write(s)
def cut(p, a, b, new):          # from the line holding a up to (not including) the line holding b
    s = open(p).read(); i = s.index(a); j = s.index(b, i)
    i = s.rfind("\n", 0, i) + 1; j = s.rfind("\n", 0, j) + 1
    open(p, "w").write(s[:i] + new + s[j:])
sub("tools/trx64cfg.py", [
  ('''        m = re.match(r"^([A-Za-z0-9_-]+)\\s*=\\s*(.+)$", line)''', '''        m = re.match(r'^([A-Za-z0-9_-]+|"[^"\\\\]*")\\s*=\\s*(.+)$', line)'''),
  ('''        cur[m.group(1)] = _value(m.group(2), where)''', '''        cur[m.group(1).strip('"')] = _value(m.group(2), where)'''),
])
sub("tools/stage_core.py", [
  ('"""Stage a local LargeCore. Run from the project root with Python 3.11+."""',
   '"""Stage a core for Vivado from the files of this repository: cores/<id>/stage.toml maps each stage path to its file, the core\'s own\nfiles and core.toml data_files beside them. Run from the repository root (tools/build_core.sh does).\n\nFrom trx64-mc/sdk-foundation platform/trx64mc/templates/tools/tools/stage_core.py (tools 0.1.0). Changed here: the TOML reader is\ntools/trx64cfg.py\'s (the CI image has Python 3.10), and it only stages; tools/build_core.sh runs Vivado."""'),
  ('''    import tomllib
    with local(path).open("rb") as f:
        return tomllib.load(f)
''', '''    sys.path.insert(0, str(Path(__file__).resolve().parent))
    import trx64cfg
    return trx64cfg.toml_load(str(local(path)))
'''),
  ('("build.sh", "build_local.sh", "stage_core.py", "large_core.tcl")', '("build_core.sh", "build_core.tcl", "stage_core.py")'),
])
s = open("tools/stage_core.py").read()
i, j = s.index("def main():"), s.index('if __name__ == "__main__":')
s = s[:i] + '''def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("id")
    parser.add_argument("--image", default="", help="recorded in build/<id>/inputs.json")
    args = parser.parse_args()
    if not re.fullmatch("[a-z][a-z0-9_]{1,23}", args.id):
        parser.error("invalid core ID")
    stage(args.id, args.image)
    return 0


''' + s[j:]
i, j = s.index("def tcl_list"), s.index("def inputs(")
s = s[:i] + s[j:]
s = s.replace("import subprocess\n", "").replace("(OSError, ValueError, subprocess.CalledProcessError)", "(OSError, ValueError)")
open("tools/stage_core.py", "w").write(s)
cut("tools/build_core.sh", "# The bitstream of one core", "# Vivado runs in stage/host", '''# The bitstream of one core: stage the files of this repository in the tree shape the build reads, then Vivado.
#
#   tools/build_core.sh <core id> [--stage-only] [--stop synth|place|route] [--out <dir>]
#
# Run it where `vivado` (2024.1) is on the PATH: inside your vivado-env image (tools/build_local.sh does that for you, as do the local and
# ephemeral runners). The stage is build/<id>/stage (tools/stage_core.py): each row of cores/<id>/stage.toml, the core's own files (without app/
# and sim/) and its data_files. Everything comes from this repository; nothing is fetched.
''')
cut("tools/build_core.sh", "pin() {", "[ -f \"$ROOT/cores/$id/core.toml\" ]", "")
cut("tools/build_core.sh", 'rm -rf "$st"; mkdir -p "$st"', '[ "$stage_only" = 0 ] || exit 0', '(cd "$ROOT" && python3 -I tools/stage_core.py "$id" --image "$(python3 -I tools/trx64cfg.py get vivado.image)") || exit 1\n')
sub("ci/keys.py", [
  ('BUILD_FILES = ["tools/build_core.sh", "tools/build_core.tcl", "tools/blocks_pin.py"]', 'BUILD_FILES = ["tools/build_core.sh", "tools/build_core.tcl", "tools/stage_core.py"]'),
  ('''def specs(cid, core):
    s = ["cores/%s" % cid] + BUILD_FILES
''', '''def staged(cid, commit=None):
    """The files of this repository cores/<id>/stage.toml names, outside the core's folder (stage.toml itself is in it)."""
    rel = "cores/%s/stage.toml" % cid
    text = run(["git", "show", "%s:%s" % (commit, rel)]).decode() if commit else open(os.path.join(DATA, rel), encoding="utf-8").read()
    files = trx64cfg.toml_loads(text, rel).get("files", {})
    return sorted(set(f for f in files.values() if not f.startswith("cores/%s/" % cid)))


def specs(cid, core, commit=None):
    s = ["cores/%s" % cid] + BUILD_FILES + [":(literal)" + f for f in staged(cid, commit)]
'''),
  ('"--"] + specs(cid, core), env=env)', '"--"] + specs(cid, core, commit), env=env)'),
  ('''    pin = run(["git", "show", "%s:blocks.pin" % commit]).decode() if commit else open(os.path.join(ROOT, "blocks.pin")).read()
    build["override_alias"] = trx64cfg.toml_loads(pin, "blocks.pin").get("override_alias", {})   # where an override is staged; not the commit (the lock is)
''', ''),
])
s = open("ci/keys.py").read()
i = s.index("packaging, not gateware;"); 
s, n = re.subn(r"tools/build_core\.tcl and tools/blocks_pin\.py\. The foundation's files enter.*?same\nbytes\. The text", "tools/build_core.tcl and tools/stage_core.py; and every file cores/<id>/stage.toml names outside the core's folder (the staged host, common and\nvendor files, all in this repository). The text", s, flags=re.S); assert n == 1
s = s.replace("overrides are in); the build scripts", "a core's own version of a host file is in); the build scripts")
open("ci/keys.py", "w").write(s)
sub("tools/layer2_ports.py", [("import blocks_pin  # noqa: E402\n\n\n", "\n")])
s = open("tools/layer2_ports.py").read()
i, j = s.index("def first_core():"), s.index("    res = {}\n    for line in")
s = s[:i] + '''def contract():
    """The port list of contract/layer2_ports.txt."""
''' + s[j:]
s, n = re.subn(r"for line in blocks_pin\.read_file\(.*?\)\.decode\(\)\.splitlines\(\):", 'for line in open(os.path.join(ROOT, "contract", "layer2_ports.txt")).read().splitlines():', s); assert n == 1
s = s.replace("want = contract(cid)", "want = contract()")
s, n = re.subn(r'blocks_pin\.read_file\(cid, "contract/VERSION"\)\.decode\(\)\.strip\(\)', 'open(os.path.join(ROOT, "contract", "VERSION")).read().strip()', s); assert n == 1
s = s.replace("(contract/layer2_ports.txt of the pinned foundation, read through the core's blocks.lock)", "(contract/layer2_ports.txt)").replace("; read from cores/example/blocks.lock", "").replace("a core's override of host/top.v", "a core's own version of host/top.v")
open("tools/layer2_ports.py", "w").write(s)
