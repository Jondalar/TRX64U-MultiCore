#!/usr/bin/env bash
# Build the multi-core release bundle: one installable update (.cfw/.ue2) plus every core as a .cor,
# and one archive per FPGA (T94 P5, T53 D6).
#
#   tools/make_release_mc.sh --id <id> --bit <c64_basic.bit> --app <hostapp.app> \
#       --bit-commit <sha> --app-commit <sha> --cor <file> [--cor <file> ...] [--out <dir>] [--name <base>]
#       [--update <file.cfw> --update-ue2 <file.ue2>]   the update file the pipeline already built; without them it is built here
#       [--bit100 <c64_basic_100t.bit>]                 for that own build: the host for the XC7A100T, the installer's second bitstream (T53 D6)
#       [--u2a <file.u2a> ...]                          applications every core reads from /cores/apps/ (T180 D9: unzip.u2a; T386: terminal.u2a)
#       [--netdrives <netdrives.u2a>]                   the library of the network drives (T352 D1): beside registry.u2a, written by the installer to /Flash/trx
#       [--registry <registry.u2a>]                     the registry app (T239.4.2 D9): beside the installer, which writes it to /Flash/trx (never to /cores/apps)
#       [--notice <docs/NOTICE-<id>> ...]               the licence notice of a core, copied flat into the bundle as NOTICE-<id> (T282)
#       [--sd <dir>]                                    the package's SD/ tree (files the core lanes deliver for the card, SD/cores/<id>/...): packed as SD.zip (entries cores/<id>/..., without the SD/ level)
#       [--release]                                     the bundle of a release (T239.5 D21): every core whose TOML B says [app] release = false (tools/core_toml.py
#                                                       pre-release-only) is left out - its .cor and its SD/cores/<id>/ folder; without it they stay
#       [--txu <50T.txu> --txu100 <100T.txu>]           the host's own update (T152) for boards already on a MultiCore host
#                                                       (ci/package.sh makes one per FPGA)
#
# The update file carries two blobs, as every TRX64 update does (docs/specs/T49-update-packages.md):
#   * the full bitstream to flash 0x000000 - the host (c64_basic.bit, T284: one flat full build, no core in it), so no
#     machine is in the flash;
#   * the app to flash 0x220000 (0x3C0000 on the XC7A100T) - here the T84 host boot app, not the Ultimate app, so the machine
#     comes up in the boot menu and starts a core from a .cor.
# The other cores are not in the flash (Alex, 2026-10-03: no cores in flash); they ride along in the
# archives as .cor files for /USB1/cores.
#
# Output: <out>/trx64mc-<id>/{<name>.cfw,<name>.ue2,[<host>_50T.txu,<host>_100T.txu,]<core>.cor,<core>_100T.cor,INSTALL.md,SHA256SUMS} and the two archives a person downloads,
# <out>/trx64mc-<id>-50T.zip and -100T.zip (tools/release_zips.py: the files of one FPGA, every core as <core>.cor)
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/.." && pwd)"
OUT="$ROOT/dist"
TXU100="" BIT100="" SD="" RELEASE=0 NOTICES=()
ID="" BIT="" APP="" BITC="" APPC="" NAME="" UPD_CFW="" UPD_UE2="" TXU="" REG="" NDL=""
CORS=()
U2AS=()

usage() { sed -n '2,21p' "$0"; exit 2; }
while [ $# -gt 0 ]; do
    case "$1" in
        --id) ID="$2"; shift 2;;
        --bit) BIT="$2"; shift 2;;
        --bit100) BIT100="$2"; shift 2;;
        --app) APP="$2"; shift 2;;
        --bit-commit) BITC="$2"; shift 2;;
        --app-commit) APPC="$2"; shift 2;;
        --cor) CORS+=("$2"); shift 2;;
        --u2a) U2AS+=("$2"); shift 2;;
        --registry) REG="$2"; shift 2;;
        --netdrives) NDL="$2"; shift 2;;
        --out) OUT="$2"; shift 2;;
        --name) NAME="$2"; shift 2;;
        --update) UPD_CFW="$2"; shift 2;;
        --update-ue2) UPD_UE2="$2"; shift 2;;
        --txu) TXU="$2"; shift 2;;
        --txu100) TXU100="$2"; shift 2;;
        --sd) SD="$2"; shift 2;;
        --notice) NOTICES+=("$2"); shift 2;;
        --release) RELEASE=1; shift;;
        -h|--help) usage;;
        *) echo "unknown option $1" >&2; usage;;
    esac
done
[ -n "$ID" ] && [ -n "$BIT" ] && [ -n "$APP" ] && [ -n "$BITC" ] && [ -n "$APPC" ] || usage
# T239.5 D21: a release bundle is made without the cores that are for the pre-release only ([app] release = false in their TOML B)
NOREL=""
if [ "$RELEASE" = 1 ]; then
    NOREL="$(python3 -I "$HERE/core_toml.py" pre-release-only)"
    keep=()
    for c in ${CORS[@]+"${CORS[@]}"}; do
        if printf '%s\n' "$NOREL" | grep -qx "$(basename "${c%_100T.cor}" .cor)"; then echo "    release bundle: $(basename "$c") left out (release = false)"; else keep+=("$c"); fi
    done
    CORS=(${keep[@]+"${keep[@]}"})
fi
# since T239.4 D21 the package holds the cores of this repository alone, and they are all release = false: a release bundle may be without a core
[ "${#CORS[@]}" -gt 0 ] || [ "$RELEASE" = 1 ] || { echo "at least one --cor is required" >&2; exit 2; }
if [ -n "$UPD_CFW" ] || [ -n "$UPD_UE2" ]; then
    [ -s "$UPD_CFW" ] && [ -s "$UPD_UE2" ] || { echo "--update needs both the .cfw and the .ue2" >&2; exit 2; }
fi
for f in "$BIT" "$APP" ${CORS[@]+"${CORS[@]}"} ${U2AS[@]+"${U2AS[@]}"} ${REG:+"$REG"} ${NDL:+"$NDL"} ${BIT100:+"$BIT100"}; do [ -s "$f" ] || { echo "$f: missing or empty" >&2; exit 1; }; done
[ -z "$REG" ] || [ "$(basename "$REG")" = registry.u2a ] || { echo "--registry $REG: the installer takes it by the name registry.u2a" >&2; exit 2; }
[ -z "$NDL" ] || [ "$(basename "$NDL")" = netdrives.u2a ] || { echo "--netdrives $NDL: the installer takes it by the name netdrives.u2a" >&2; exit 2; }
for u in ${U2AS[@]+"${U2AS[@]}"}; do [ "$(basename "$u")" != registry.u2a ] && [ "$(basename "$u")" != netdrives.u2a ] || { echo "--u2a $u: registry.u2a and netdrives.u2a go with --registry and --netdrives (/Flash/trx, not /cores/apps)" >&2; exit 2; }; done

# a release id x.y.z names the update file alone, as ci/update.sh does on a tag (ci/lib.sh file_id); any other id its commit and the date
if [[ "$ID" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]; then NAME="${NAME:-trx64host_update_$ID}"; else NAME="${NAME:-trx64host_update_${ID##*-}_$(date +%Y%m%d)}"; fi
D="$OUT/trx64mc-$ID"
rm -rf "$D"; mkdir -p "$D"

echo ">>> every .cor checked (every core is a large core: a full bitstream)"
for c in ${CORS[@]+"${CORS[@]}"}; do
    python3 "$HERE/cor_pack.py" check "$c" > "$D/.$(basename "$c").json"
    cp "$c" "$D/$(basename "$c")"
done

# T282: the licence notice of a core (docs/NOTICE-<id> of the package, from its lane) beside its .cor, flat; none for a core left out of a release bundle
for n in ${NOTICES[@]+"${NOTICES[@]}"}; do
    nid="${n##*/NOTICE-}"
    if [ "$RELEASE" = 1 ] && printf '%s\n' "$NOREL" | grep -qx "$nid"; then continue; fi
    cp "$n" "$D/NOTICE-$nid"
done

# T239.5 D21: the SD/ tree of the package as one SD.zip (a pre-release holds flat files only; the entries are cores/<id>/..., unzipped at the root of the medium whose cores/ folder holds the .cor it puts cores/<id>/ beside it), without the folder of a core left out above
if [ -n "$SD" ] && [ -d "$SD" ]; then
    python3 - "$SD" "$D/SD.zip" "$NOREL" <<'PY'
import os, sys, zipfile
sd, out, norel = sys.argv[1], sys.argv[2], sys.argv[3].split()
files = []
for d, _, fs in os.walk(sd):
    for f in fs:
        rel = os.path.relpath(os.path.join(d, f), sd).replace(os.sep, "/")
        parts = rel.split("/")
        if parts[0].lower() == "cores" and len(parts) > 2 and parts[1] in norel:
            continue
        files.append(rel)
if files:
    with zipfile.ZipFile(out, "w", zipfile.ZIP_DEFLATED) as z:
        for rel in sorted(files):
            zi = zipfile.ZipInfo(rel, date_time=(2026, 1, 1, 0, 0, 0))
            zi.compress_type = zipfile.ZIP_DEFLATED
            zi.external_attr = 0o644 << 16
            z.writestr(zi, open(os.path.join(sd, rel), "rb").read())
PY
fi

for u in ${U2AS[@]+"${U2AS[@]}"}; do cp "$u" "$D/$(basename "$u")"; done
# T239.4.2 D9: the installer (update_trx.cc) writes registry.u2a to /Flash/trx; the .txu carries the same file as its member
[ -z "$REG" ] || cp "$REG" "$D/registry.u2a"
# T352 D1: the same for the library of the network drives
[ -z "$NDL" ] || cp "$NDL" "$D/netdrives.u2a"

# T265 P2 (S10): the recovery program starts this file from the root of a stick or the SD card when another firmware replaced the host application in the flash; it is the host app of the
# bundle byte for byte (ci/package.sh makes it from the stamped app, and --app is that file)
cp "$APP" "$D/hostrecovery.bin"

if [ -n "$UPD_CFW" ]; then
    # Built by the pipeline (ci/update.sh), which is where it belongs: no RISC-V toolchain needed here.
    echo ">>> updater: the one the pipeline built ($(basename "$UPD_CFW"))"
    cp "$UPD_CFW" "$UPD_UE2" "$D/"
    NAME="$(basename "$UPD_CFW" .cfw)"
else
    echo ">>> updater (.cfw/.ue2) from the bitstream and the host app"
    TRX_UPDATE_NAME="$NAME" "$HERE/make_update.sh" --id "$ID" --bit-commit "$BITC" --app-commit "$APPC" \
        ${BIT100:+--bitstream2 "$BIT100"} --out "$OUT/.upd" "$BIT" "$APP"
    UD="$OUT/.upd/trx64-$ID"
    cp "$UD/$NAME.cfw" "$UD/$NAME.ue2" "$D/"
fi

TXUARG=()
if [ -n "$TXU" ]; then
    [ -s "$TXU" ] || { echo "--txu $TXU: no such file" >&2; exit 2; }
    cp "$TXU" "$D/"
    TXUARG=(--txu "$(basename "$TXU")")
fi
if [ -n "$TXU100" ]; then
    [ -s "$TXU100" ] || { echo "--txu100 $TXU100: no such file" >&2; exit 2; }
    cp "$TXU100" "$D/"
    TXUARG+=(--txu100 "$(basename "$TXU100")")
fi

echo ">>> INSTALL.md"
python3 "$HERE/release_notes_mc.py" --id "$ID" --name "$NAME" --bit "$BIT" --app "$APP" \
    --bit-commit "$BITC" --app-commit "$APPC" --cor-dir "$D" -o "$D/INSTALL.md" ${TXUARG[@]+"${TXUARG[@]}"}

echo ">>> ROMS.txt"
python3 "$HERE/gen_roms_txt.py" -o "$D/ROMS.txt"

rm -f "$D"/.*.json
SHA="shasum -a 256"; command -v shasum >/dev/null || SHA=sha256sum
( cd "$D" && $SHA -- * > SHA256SUMS )

# T53 D6: two archives, one per FPGA: a person downloads one and copies its content
rm -f "$OUT/trx64mc-$ID-50T.zip" "$OUT/trx64mc-$ID-100T.zip"
python3 "$HERE/release_zips.py" make "$D" "$ID" "$OUT"
# T148 D8: a release holds .cor files, never a core folder
python3 "$HERE/check_package_layout.py" "$D" "$OUT/trx64mc-$ID-50T.zip" "$OUT/trx64mc-$ID-100T.zip"
ls -l "$D" "$OUT/trx64mc-$ID-50T.zip" "$OUT/trx64mc-$ID-100T.zip"
cat "$D/SHA256SUMS"
