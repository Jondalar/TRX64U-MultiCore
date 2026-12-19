#!/usr/bin/env bash
# T239.6 S6: the flash units test the host the SDK build links. The scenario (an update, a restore and the flash lock against the emulated flash and a corrupted image: the
# good one written and read back, the bad one refused with nothing written, each decision with a control) is run by the units of tests/hostapp (run_txu.sh, run_fwrestore.sh,
# run_flashlock.sh, run_guard.sh: run.sh calls each as a unit of its own). What this one proves is that they compile the sources of the host's flash library of host/app/sdk.toml (the
# TOML B the host lane links from) from host/app/lib - not a copy and not the old tree - and that each unit script names them. Its own control: the same check against a TOML B that
# leaves a source out of the library must find it.
#   tests/hostapp/run_s6.sh
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
python3 -I - "$ROOT" <<'PY'
import os, sys
root = sys.argv[1]
sys.path.insert(0, os.path.join(root, "tools"))
import descrec
UNITS = {"flashfw.cc": ("run_txu.sh", "run_fwrestore.sh"), "fwrestore.cc": ("run_fwrestore.sh",), "fwconfirm.cc": ("run_fwrestore.sh",), "fwknown.cc": ("run_fwrestore.sh",),
         "cfw.cc": ("run_fwrestore.sh",), "txu.cc": ("run_txu.sh",), "flashlock.cc": ("run_flashlock.sh",), "guard.cc": ("run_guard.sh",), "flashhealth.cc": ("run_flashhealth.sh",)}


def check(toml, root):
    flash = [l for l in descrec.toml_loads(toml).get("library", []) if l["name"] == "flash"]
    found = []
    if len(flash) != 1:
        return ["the TOML B has no library 'flash'"]
    for src, scripts in sorted(UNITS.items()):
        if src not in flash[0]["sources"]:
            found.append("%s is not a source of the library 'flash' of the host's TOML B" % src)
        if not os.path.isfile(os.path.join(root, "host/app/lib", src)):
            found.append("%s is not in host/app/lib" % src)
        for s in scripts:
            if src not in open(os.path.join(root, "tests/hostapp", s)).read():
                found.append("%s does not name %s" % (s, src))
    return found


toml = open(os.path.join(root, "host/app/sdk.toml")).read()
bad = check(toml, root)
for b in bad:
    print("FAIL: " + b)
if bad:
    sys.exit(1)
print("PASS: the flash units compile the %d sources of the host's flash library (host/app/sdk.toml) from host/app/lib" % len(UNITS))
# the control: a TOML B whose flash library lacks flashfw.cc, and one without the library, are found
if not check(toml.replace('"flashfw.cc", ', "", 1), root) or not check(toml.replace('name = "flash"', 'name = "flashed"', 1), root):
    print("FAIL: control: a TOML B without flashfw.cc in its flash library passed")
    sys.exit(1)
print("control: a TOML B that leaves flashfw.cc out of the flash library is found")
PY
