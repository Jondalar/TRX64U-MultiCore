#!/usr/bin/env bash
# Pack the MultiCore update file (.txu) of one CI run (T152 D3/D5; ci/package.sh calls it).
#
#   tools/pack_txu_mc.sh --host <c64_basic.bit> --app <hostapp.app> --branch <name> --sha <8 digit commit> --commit <15 digit commit> --out <dir> [--version <bundle version>]
#                        [--file-id <name part>] [--member <registry.u2a> [--member2 <netdrives.u2a>]]
#
# The host part is the bitstream the update stage writes into the flash (c64_basic.bit: the host's one full bitstream, T284), the app part is
# OUR host application (the .app of stage trxapps, record and data as the boot ROM reads them). tools/txu_pack.py checks both like the host does before its first
# erase (a .bit of the stated length, the XC7A50T, the host key stamp, an application record the boot ROM takes), writes <out>/trx64host_update_<file id>.txu
# (--file-id, default the --sha; ci/package.sh passes ci/lib.sh file_id: the version on a tag) and
# reads it back (`inspect`: header, CRC, every part against its SHA-256). The version field holds 23 characters: the bundle version (T221 D17, x.y.z or x.y.z-dev+<sha8>); without --version the branch cut to 14, a dash, the commit.
# --member (T239.4.2 D9): the registry app, carried between the header and the first part; the host writes it to /Flash/trx/registry.u2a (ci/package.sh passes it).
# --member2 (T352 D1): the library of the network drives, a second member behind the first; written to /Flash/trx/netdrives.u2a.
# Any failure: no file is left behind and the exit status is 1.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
HOST="" APP="" BRANCH="" SHA="" COMMIT="" OUT="" VER="" FID="" MEMBER="" MEMBER2=""
while [ $# -gt 0 ]; do
    case "$1" in
        --host) HOST="$2"; shift 2;;
        --app) APP="$2"; shift 2;;
        --branch) BRANCH="$2"; shift 2;;
        --sha) SHA="$2"; shift 2;;
        --commit) COMMIT="$2"; shift 2;;
        --out) OUT="$2"; shift 2;;
        --version) VER="$2"; shift 2;;
        --file-id) FID="$2"; shift 2;;
        --member) MEMBER="$2"; shift 2;;
        --member2) MEMBER2="$2"; shift 2;;
        *) echo "pack_txu_mc: unknown option $1" >&2; exit 2;;
    esac
done
[ -f "$HOST" ] && [ -f "$APP" ] && [ -n "$BRANCH" ] && [ -n "$SHA" ] && [ -n "$COMMIT" ] && [ -d "$OUT" ] || { sed -n '2,13p' "$0" >&2; exit 2; }
[ -z "$MEMBER2" ] || [ -n "$MEMBER" ] || { echo "pack_txu_mc: --member2 needs --member" >&2; exit 2; }
[ -z "$MEMBER2" ] || [ -s "$MEMBER2" ] || { echo "pack_txu_mc: --member2 $MEMBER2: missing or empty" >&2; exit 2; }
[ -z "$MEMBER" ] || [ -s "$MEMBER" ] || { echo "pack_txu_mc: --member $MEMBER: missing or empty" >&2; exit 2; }
f="$OUT/trx64host_update_${FID:-$SHA}.txu"
if python3 -I "$HERE/txu_pack.py" pack --host "$HOST" --app "$APP" ${MEMBER:+--member "$MEMBER"} ${MEMBER2:+--member2 "$MEMBER2"} --version "${VER:-${BRANCH:0:14}-$SHA}" --commit "$COMMIT" -o "$f" \
   && python3 -I "$HERE/txu_pack.py" inspect "$f"; then
    exit 0
fi
rm -f "$f"
exit 1
