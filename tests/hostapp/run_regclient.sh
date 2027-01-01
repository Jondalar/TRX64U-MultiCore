#!/usr/bin/env bash
# T239.4.2: the registry client (apps/registry/src/regclient.cc, the app registry.u2a since D9) on a RAM disk with a fake https_get / https_gate (test_regclient.cc): the list and its filters,
# install, update, bind, remove, the sources, host updates, and the app's entry with its table (apps/registry/src/regapp.cc). The .cor fixtures are packed by tools/cor_pack.py; regindex-t50.json is the registry's own
# tools/indexgen.py output. Negative controls (T174 D5.4: persistence only): S17 the SHA-256 compare, S15 the core's own files in the remove, the .part kept when a restore fails (review A4), the SHA-256 of the kept index (D10), where a resumed answer begins (D13), T412: the repair after a cut, and the .part it asks for.
#   tests/hostapp/run_regclient.sh [scratch dir]          (run.sh calls it with its own)
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
source "$ROOT/tests/hostgen.sh"
H="$ROOT/host/app/lib"; HB="$ROOT/coreapp/src"; A="$ROOT/apps/registry/src"
T="${1:-}"
if [ -z "$T" ]; then T="$(mktemp -d)"; trap 'rm -rf "$T"' EXIT; fi
mkdir -p "$T"
ulimit -s 32768        # the test's main holds one client per scenario (T374: the 8 MB of the default are full)
python3 -I - "$T" "$ROOT" <<'PY'
import os, sys
t, root = sys.argv[1], sys.argv[2]
sys.path.insert(0, os.path.join(root, "tools"))
import cor_pack as C
import test_cor_pack as TC
app = bytes((i * 7 + 1) & 0xFF for i in range(9001))
icon = bytes((i * 3) & 0xFF for i in range(2048))
bit = TC.full_bit(frames=300)
def pk(version, **kw):
    return C.pack_large("regtest", "Registry test core", version, bit, app, icon=icon, **kw)
open(t + "/a1.cor", "wb").write(pk("0.1.0"))
open(t + "/a2.cor", "wb").write(pk("0.2.0", ))
open(t + "/a4.cor", "wb").write(pk("0.4.0"))
open(t + "/hooks.cor", "wb").write(pk("0.3.0", pre=b'[[step]]\nop = "mkdir"\npath = "data"\n', post=b'[[step]]\nop = "rm"\npath = "tmp"\n'))
open(t + "/big.cor", "wb").write(C.pack_large("regbig", "Registry big core", "0.1.0", bit, bytes((i * 5 + 3) & 0xFF for i in range(300001)), icon=icon))   # T347 D9: several slices of RC_LINK_SLICE
open(t + "/host.bin", "wb").write(bytes((i * 11) & 0xFF for i in range(7777)))
# T374: a maker's zip, made up: the file for this machine lies behind one for another
import random, zipfile
r = random.Random(374)
fw = bytes(r.randrange(40) for _ in range(150000)) + b"made up firmware " * 5000
open(t + "/fw.bin", "wb").write(fw)
with zipfile.ZipFile(t + "/fw.zip", "w", zipfile.ZIP_DEFLATED) as z:
    z.writestr("update.u64", bytes(r.randrange(256) for _ in range(30000)))
    z.writestr("update.cfw", fw)
    z.writestr("update.ue2", fw[36:])
    i = z.getinfo("update.cfw")
z = open(t + "/fw.zip", "rb").read()
open(t + "/fw.txt", "w").write("%d %d %d" % (i.header_offset + 30 + z[i.header_offset + 26] + z[i.header_offset + 28], i.compress_size, i.file_size))
PY
cp "$ROOT/tests/hostapp/regindex-t50.json" "$T/"
# regapp.cc (the app's entry and its table) is linked as it is; its libc (regapp_libc.cc, the board's) is the test's stub
SRCS=("$A/regclient.cc" "$H/corerepair.cc" "$A/regapp.cc" "$HB/fileops.cc" "$HB/bootcfg.cc" "$HB/cor.cc" "$H/coretable.cc")
MZ="$ROOT/apps/miniz/src"          # T374: the inflater of a maker's zip
build() {   # out, regclient.cc, corerepair.cc
    local list=("$2" "$3" "${SRCS[@]:2}")
    [ -f "$T/sha256.o" ] || cc -c -w -I"$H" -I"$HB" -o "$T/sha256.o" "$HB/sha256.c"
    [ -f "$T/tinfl.o" ] || cc -c -w -I"$MZ" -o "$T/tinfl.o" "$MZ/miniz_tinfl.c"
    c++ -std=gnu++11 -Wall -Wno-unused-function -I"$H" -I"$HB" -I"$MZ" -o "$1" "$ROOT/tests/hostapp/test_regclient.cc" "${list[@]}" "$T/sha256.o" "$T/tinfl.o" 2>&1 | head -40
}
build "$T/test_regclient" "$A/regclient.cc" "$H/corerepair.cc"
"$T/test_regclient" "$T" | tee "$T/regclient.log" | tail -20
grep -q ' 0 failed' "$T/regclient.log" || { echo "run_regclient: the test is red" >&2; exit 1; }

rc_mutant() {   # name, perl expression applied to regclient.cc (third argument corerepair: to corerepair.cc)
    local name="$1" d="$T/mut_$1" f="${3:-regclient}"
    mkdir -p "$d"
    cp "$A/regclient.cc" "$H/corerepair.cc" "$d/"
    local src="$A/regclient.cc"; [ "$f" = regclient ] || src="$H/$f.cc"
    perl -0pe "$2" "$src" > "$d/$f.cc"
    cmp -s "$d/$f.cc" "$src" && { echo "CONTROL $name: the edit changed nothing" >&2; exit 1; }
    build "$d/t" "$d/regclient.cc" "$d/corerepair.cc"
    if "$d/t" "$T" > "$d/log" 2>&1; then echo "CONTROL $name: the test PASSED against the mutant" >&2; exit 1; fi
    grep -q '^FAIL' "$d/log" || { echo "CONTROL $name: it failed without a red check" >&2; exit 1; }
    echo "control $name: fails as it must ($(grep -c '^FAIL' "$d/log") check(s) red)"
}
# S17: the download is named without comparing its SHA-256 -> the wrong bytes replace the old .cor
rc_mutant rc_hash_unchecked 's/if \(strcmp\(hex, e\.sha256\)\) \{/if (false) {/'
# S15: the remove deletes the core's own files (its .cfg, ROMs, saves and configs) with the .cor
rc_mutant rc_folder_deleted 's/(    if \(!fs\.remove\(cor\)\) \{)/    { const char *own[] = { "\/%s\/cores\/%s\/%s.cfg", "\/%s\/cores\/%s\/roms\/kick.rom", "\/%s\/cores\/%s\/saves\/slot1.sav", "\/%s\/cores\/%s\/configs\/fast.cfg" };\n      for (int q = 0; q < 4; q++) { char pp[FO_PATH_MAX]; snprintf(pp, sizeof(pp), own[q], r.medium, id, id); fs.remove(pp); } }\n$1/'
# review A4: a failed restore deletes the checked download as well
rc_mutant rc_part_dropped 's/(if \(had && !fs\.rename\(old, final_path\)\) \{)/$1 fs.remove(part_path);/'
# D10: the kept index is taken without its SHA-256 -> a file with one byte changed shows a version no registry gave
rc_mutant rc_keep_unchecked 's/if \(memcmp\(dig, b \+ n - 32, 32\) \|\| memcmp\(b, KEEP_MAGIC/if (memcmp(b, KEEP_MAGIC/'
# D13: a resumed answer is appended to the .part without checking where it begins (its Content-Range start, or a 200's whole file) -> bytes land at the wrong place
rc_mutant rc_range_unchecked 's/if \(s->start != \(int64_t\)s->got\) \{/if (false) {/'
# T379: a patch that does not fit replaces the installed one that does
rc_mutant rc_patch_unfit_taken 's/if \(\(r\.flags & RCF_HOLDS\) && r\.fit != RCP_FITS\) \{/if (false) {/'
# T412 S6: without the repair rule a cut in an update or a way back stops the direct start
rc_mutant rc_no_repair 's/(    memset\(out, 0, sizeof\(\*out\)\);)/$1 return;/' corerepair
# T412 S7: the repair does not ask for the .part -> a core deleted by hand comes back
rc_mutant rc_deleted_comes_back 's/core_cut\(fs, cor\) && fs/!out->cor \&\& out->old \&\& fs/' corerepair
echo "run_regclient: ok"
