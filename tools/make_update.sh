#!/bin/bash
# Build a TRX64 Ultimate tester update package (docs/specs/T49-update-packages.md).
#
#   tools/make_update.sh [options] <bitstream.bit> <ultimate.app>
#   --recovery <recovery_slot.app>: the recovery program's slot image (T265 D14); the installer writes it in front of the application slot and the guard's record behind it
#                                   (0x1E0000 and 0x21F000 on the XC7A50T, 0x380000 and 0x3BF000 on the XC7A100T) after the application.
#   --bitstream2 <file.bit>: a second bitstream, for the other part (T53 section 8, TRXPKG03): the package then holds one for the XC7A50T and one for the XC7A100T and the
#                            installer writes the one of the running FPGA. Which part a bitstream is for is read from its IDCODE; a 100T bitstream as the main one makes a package for the 100T only.
#                            This is the package of a release (T53 D6): one file for both boards.
#   --test-menu: only for a package to named testers: it opens with "Test install" (writes nothing, backs up the whole flash) and "Install" (locked until a Test install passed).
#
# The id, and the two commits it records, come from the CI package's manifest.json
# (--manifest-json) or from --id/--bit-commit/--app-commit. Output: <out>/trx64-<id>/
#   trx64_update_<commit>_<YYYYMMDD>.cfw/.ue2  SHA256SUMS
# <commit> = the first 8 characters of the TRX64 commit (the id's last part), <YYYYMMDD> = the build date.
# --emu-test builds an updater that also accepts ue2emu's S25FL128L flash, into
# <out>/trx64-<id>-EMUTEST/; such a package must never reach a real board.
#
# The updater is compiled in the build container (u64-build-env, RISC-V toolchain
# inside); nothing is installed on the host. Needs `container` (Apple Container CLI) and python3.
# --native: already inside that image (CI, ci/lib.sh build_update_host): run the same make in place, no `container`.
set -euo pipefail
EMUTEST=0

HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/.." && pwd)"
APP_REPO="$ROOT/vendor/gideon"
OUT="$ROOT/dist"
IMAGE="u64-build-env"
ID="" BITC="" APPC="" MJSON="" NATIVE=0 RECOVERY="" BIT2="" TESTMENU=0

usage() { sed -n '2,18p' "$0"; exit 2; }
while [ $# -gt 0 ]; do
    case "$1" in
        --manifest-json) MJSON="$2"; shift 2;;
        --id) ID="$2"; shift 2;;
        --bit-commit) BITC="$2"; shift 2;;
        --app-commit) APPC="$2"; shift 2;;
        --out) OUT="$2"; shift 2;;
        --app-repo) APP_REPO="$2"; shift 2;;
        --recovery) RECOVERY="$2"; shift 2;;
        --bitstream2) BIT2="$2"; shift 2;;
        --test-menu) TESTMENU=1; shift;;
        --emu-test) EMUTEST=1; shift;;
        --native) NATIVE=1; shift;;
        -h|--help) usage;;
        -*) echo "unknown option $1" >&2; usage;;
        *) break;;
    esac
done
[ $# -eq 2 ] || usage
BIT="$(cd "$(dirname "$1")" && pwd)/$(basename "$1")"
APP="$(cd "$(dirname "$2")" && pwd)/$(basename "$2")"
[ -f "$BIT" ] && [ -f "$APP" ] || { echo "input file missing" >&2; exit 1; }

if [ -n "$MJSON" ]; then
    eval "$(python3 - "$MJSON" <<'PY'
import json, sys
m = json.load(open(sys.argv[1]))
print("ID=%r BITC=%r APPC=%r" % ("%s-%s" % (m["branch"], m["trx64_commit"][:8]), m["trx64_commit"][:15], (m.get("app_commit") or m.get("trxapps_commit") or m["trx64_commit"])[:15]))
PY
)"
fi
[ -n "$ID" ] && [ -n "$BITC" ] && [ -n "$APPC" ] || { echo "id and both commits are required (--manifest-json, or --id --bit-commit --app-commit)" >&2; exit 1; }

WORK="$(mktemp -d "${TMPDIR:-/tmp}/trx-update.XXXXXX")"
trap 'rm -rf "$WORK"' EXIT
cp "$BIT" "$WORK/trx_50t.bit"       # the name is historic: the part is read from the bitstream's IDCODE
cp "$APP" "$WORK/ultimate.app"
XARG=()
if [ -n "$BIT2" ]; then
    [ -f "$BIT2" ] || { echo "--bitstream2 $BIT2: no such file" >&2; exit 1; }
    cp "$BIT2" "$WORK/trx_bit2.bit"; XARG+=(--bitstream2 "$WORK/trx_bit2.bit")
fi
[ "$TESTMENU" = 1 ] && XARG+=(--test-menu)

echo ">>> blobs ($ID)"
# 1. the inputs are checked here (each bitstream below the recovery program of its part and a .bit whose header length matches, AXSS found,
#    app record valid and within the smaller slot of the parts) and the blob region (manifest, bitstream, app, recovery, second bitstream) is written
RECARG=()
if [ -n "$RECOVERY" ]; then
    [ -f "$RECOVERY" ] || { echo "--recovery $RECOVERY: no such file" >&2; exit 1; }
    cp "$RECOVERY" "$WORK/recovery_slot.app"; RECARG=(--recovery "$WORK/recovery_slot.app")
fi
python3 "$HERE/trx_pkg.py" blobs "$WORK/trx_50t.bit" "$WORK/ultimate.app" -o "$WORK/trx_blobs.bin" \
    --id "$ID" --bit-commit "$BITC" --app-commit "$APPC" ${RECARG[@]+"${RECARG[@]}"} ${XARG[@]+"${XARG[@]}"}

# the C header in vendor/gideon must be the one trx_pkg.py writes
if ! python3 "$HERE/trx_pkg.py" header | cmp -s - "$APP_REPO/software/application/update_u2p/trx_manifest.h"; then
    echo "trx_manifest.h in vendor/gideon differs from tools/trx_pkg.py header; regenerate it" >&2
    exit 1
fi

if [ "$NATIVE" = 1 ]; then echo ">>> updater (in place)"; else echo ">>> updater (container $IMAGE)"; fi
# 2. the host tools (hex2bin, checksum) are built for the container once, in vendor/gideon/tools/. The updater also compiles three files of coreapp/src (T358: the settings
#    pointer's block, setloc.h with fm_setio.cc and mediasniff.cc), so that folder is given to make (COREAPP_SRC) and mounted read-only into the container.
TEST_OPTS=""
[ "$EMUTEST" = 1 ] && TEST_OPTS="-DTRX_EMU_TEST=1 ${TRX_GUARD_MUTANT:+-DTRX_GUARD_MUTANT=$TRX_GUARD_MUTANT} ${TRX_GUARD_CUT:+-DTRX_GUARD_CUT=$TRX_GUARD_CUT} ${TRX_RO_MUTANT:+-DTRX_RO_MUTANT=$TRX_RO_MUTANT} ${TRX_PROT_SEAM:+-DTRX_PROT_SEAM=$TRX_PROT_SEAM} ${TRX_FLASH_FAIL:+-DTRX_FLASH_FAIL=$TRX_FLASH_FAIL} ${TRX_RAM_MUTANT:+-DTRX_RAM_MUTANT=$TRX_RAM_MUTANT}"
UPD_SCRIPT='set -eo pipefail
        [ -x "$PROJ/tools/hex2bin" ] && [ -x "$PROJ/tools/checksum" ] && head -c4 "$PROJ/tools/hex2bin" | grep -q ELF || make -C "$PROJ/tools" hex2bin checksum swap >/dev/null
        cd "$PROJ/target/u64ii/riscv/update_trx"
        make clean >/dev/null 2>&1 || true
        make COREAPP_SRC="$COREAPP_SRC" TRX_TEST_OPTS="$TEST_OPTS" BLOBS_FILE="$IN/trx_blobs.bin" output result gitinfo result/update.cfw result/update.app result/update.elf 2>&1 | grep -vE "^(Assembling|Compiling|Converting|Creating|Extended address)" | tail -25
        test -s result/update.cfw && test -s result/update.app'
if [ "$NATIVE" = 1 ]; then
    PROJ="$APP_REPO" IN="$WORK" TEST_OPTS="$TEST_OPTS" COREAPP_SRC="$ROOT/coreapp/src" bash -c "$UPD_SCRIPT"
else
    nice -n 15 container run --rm --rosetta --arch amd64 --cpus 2 --memory 4g \
        -e TEST_OPTS="$TEST_OPTS" -e PROJ=/project -e IN=/in -e COREAPP_SRC=/coreapp-src \
        -v "$APP_REPO:/project" -v "$ROOT/coreapp/src:/coreapp-src:ro" -v "$WORK:/in:ro" "$IMAGE" \
        bash -c "$UPD_SCRIPT"
fi

RES="$APP_REPO/target/u64ii/riscv/update_trx/result"
DEST="$OUT/trx64-$ID"
[ "$EMUTEST" = 1 ] && DEST="$DEST-EMUTEST"
mkdir -p "$DEST"
# Names (Alex, 2026-10-10): commit and date in the file name. TRX_UPDATE_NAME replaces the whole
# base name: the hook for the release tag, which later takes the place of commit and date.
NAME="${TRX_UPDATE_NAME:-trx64_update_${ID##*-}_$(date +%Y%m%d)}"
cp "$RES/update.cfw" "$DEST/$NAME.cfw"
cp "$RES/update.app" "$DEST/$NAME.ue2"

echo ">>> checking the packages"
python3 "$HERE/trx_pkg_check.py" --bitstream "$WORK/trx_50t.bit" --app "$WORK/ultimate.app" ${RECARG[@]+"${RECARG[@]}"} ${BIT2:+--bitstream2 "$WORK/trx_bit2.bit"} "$DEST/$NAME.cfw" "$DEST/$NAME.ue2"

SHA="shasum -a 256"; command -v shasum >/dev/null || SHA=sha256sum
( cd "$DEST" && $SHA "$NAME.cfw" "$NAME.ue2" > SHA256SUMS )
echo ">>> $DEST"
ls -l "$DEST"
cat "$DEST/SHA256SUMS"
