#!/usr/bin/env bash
# T239.4.2 D9: the host's loader of registry.u2a (host/app/lib/regload.cc) over the loader of coreapp/src (test_regload.cc): the app missing, an app that does
# not match this host, no room, and the open, the calls and the close of one that matches. The fixtures are tests/loader's ELF packed by tools/u2a_pack.py with
# the needs of apps/registry/Makefile (and once with reghost 2.0). Also: the major of the export reghost is the same in regapp.h, the TOML B of the host and the
# app's needs, and the stamp REGAPP_ABI of host/app/lib/regabi.h is that of the headers both sides compile (tests/hostapp/regabi.py). No negative control:
# nothing here writes the flash.
#   tests/hostapp/run_regload.sh [scratch dir]          (run.sh calls it with its own)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
source "$ROOT/tests/hostgen.sh"
H="$ROOT/host/app/lib"; SRC="$ROOT/coreapp/src"
T="${1:-}"
if [ -z "$T" ]; then T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT; fi
mkdir -p "$T/fx"
python3 -I - "$ROOT" "$T/fx" <<'PY'
import os, re, subprocess, sys
root, out = sys.argv[1], sys.argv[2]
sys.path.insert(0, os.path.join(root, "tools"))
import descrec
hdr = open(os.path.join(root, "host/app/lib/regapp.h")).read()
major = int(re.search(r"#define REGHOST_MAJOR\s+(\d+)", hdr).group(1))
name = re.search(r'#define REGHOST_EXPORT\s+"(\w+)"', hdr).group(1)
mk = open(os.path.join(root, "apps/registry/Makefile")).read()
needs = re.search(r"^APP_NEEDS\s*=(.*)$", mk, re.M).group(1).split()
toml = descrec.toml_loads(open(os.path.join(root, "host/app/sdk.toml")).read())
exp = [(l["name"], e) for l in toml["library"] for e in l.get("exports", []) if e["name"] == name]
bad = []
if needs[0] != "base>=4.0" or len(needs) != 2 or needs[1] != "%s>=%d.0" % (name, major):
    bad.append("apps/registry/Makefile APP_NEEDS %s: the base, then %s>=%d.0 (REGHOST_NEED 1)" % (needs, name, major))
if len(exp) != 1 or exp[0][1]["major"] != major or exp[0][1].get("table") != "reghost_table":
    bad.append("host/app/sdk.toml exports %s: one, major %d, table reghost_table" % (exp, major))
if not re.search(r"#define REGHOST_NEED\s+1\b", hdr):
    bad.append("regapp.h REGHOST_NEED is not 1")
if bad:
    print("FAIL " + "; ".join(bad))
    sys.exit(1)
print("majors PASS: regapp.h, host/app/sdk.toml (library %s) and apps/registry/Makefile name %s major %d" % (exp[0][0], name, major))
elf = open(os.path.join(root, "tests/loader/fixtures/testlib.at0.elf"), "rb").read()
open(os.path.join(out, "fix.elf"), "wb").write(elf.replace(b"lib_register\0", b"app_main\0\0\0\0\0"))
for f, ns in (("registry.u2a", needs), ("reghost2.u2a", ["base>=4.0", "%s>=%d.0" % (name, major + 1)])):
    subprocess.check_call([sys.executable, os.path.join(root, "tools/u2a_pack.py"), os.path.join(out, "fix.elf"), "-o", os.path.join(out, f), "--kind", "app",
                           "--residence", "transient", "--name", "registry", "--version", "1.0"] + [a for n in ns for a in ("--needs", n)], stdout=subprocess.DEVNULL)
PY
python3 -I "$ROOT/tests/hostapp/regabi.py" --check   # review A2: REGAPP_ABI (regabi.h) is the stamp of the boundary headers as they are now
INC=(-I"$H" -I"$SRC" -I"$ROOT/app/video" -I"$ROOT/tests/coreapp" -I"$ROOT/app/sdk")
srcs=("$H/regload.cc" "$SRC/libload.cc" "$SRC/libscan.cc" "$SRC/libmenu.cc" "$SRC/descrec.cc" "$SRC/overlay.cc" "$SRC/screensvc.cc" "$SRC/ops.cc")
c++ -std=gnu++14 -Wall -Wno-unused-function -Wno-sign-compare -Wno-inconsistent-missing-override -fno-exceptions "${INC[@]}" -o "$T/test_regload" \
    "$ROOT/tests/hostapp/test_regload.cc" "${srcs[@]}" 2>&1
"$T/test_regload" "$T/fx" | tee "$T/regload.log" | grep -v '^  log:'
grep -q ' 0 failed' "$T/regload.log" || { echo "run_regload: the test is red" >&2; exit 1; }
echo "run_regload: ok"
