#!/usr/bin/env bash
# T239.1 D1, D42, D43, gap 25: the last job of a push to main, t239.1 or a v* tag. Its pre-release of the builds repository holds what a release holds (D42,
# as v0.2.0): the bundle of tools/make_release_mc.sh - every .cor of the package (trx64u.cor and trx64uk.cor as well when the package has them, D43, T285), the update
# files .cfw and .ue2 (artifact `update`), the package's .txu, the .u2a apps the updater copies into <cores>/apps, registry.u2a (it writes it to /Flash/trx), INSTALL.md, ROMS.txt and SHA256SUMS - and
# the zip of that bundle (plus SD.zip, the package's SD/ tree, T239.5 D21). No report, log, bitstream or ELF goes in: the bit-<entry> releases hold those. publish_files of ci/lib.sh publishes it
# (ci/publish_release.py: a draft release of the builds repository, env BUILDS_TOKEN, published when every digest matches).
#
#   ci/prerelease.sh        env: CI_PACKAGE_IN (the directory of the package artifact), CI_UPDATE_IN (the directory of the update artifact),
#                           CI_STAGE (default ./prerelease-stage), PRERELEASE_NO_PUBLISH=1 (tests: stage and check, publish nothing)
# The bundle's id is the version on a v* tag (manifest.json "version" x.y.z), else the pre-release tag <branch>-<8 hex of the commit>.
# Checks before anything is published; since T239.1 D47 they are the only ones, tools/release_mc.sh takes these files over as they are:
#   - tools/check_release_flash.py: the installer writes the flash of the package's two .txu (one per FPGA, T53 D6);
#   - tools/release_zips.py check: each of the two archives holds the files of its FPGA, all of them and no other;
#   - tools/check_public_tree.py --allow-trx --files on the bundle and the zip: no .cor may carry what the fourth exception allowed (T285: no file is tagged for one any more).
# The stage is the bundle and the zip; its SHA256SUMS is the bundle's with a line for the zip added (the one inside the zip cannot name the zip).
set -euo pipefail
HERE="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
source "$HERE/lib.sh"
: "${CI_PACKAGE_IN:?CI_PACKAGE_IN: the directory of the package artifact}"
: "${CI_UPDATE_IN:?CI_UPDATE_IN: the directory of the update artifact}"
P="$CI_PACKAGE_IN"
stage="${CI_STAGE:-$PWD/prerelease-stage}"
die() { echo "prerelease: $*" >&2; exit 1; }
[ -d "$P" ] && [ -n "$(ls -A "$P")" ] || die "$P is empty: the package job left nothing"
# one <glob> <what>: the one file the glob names, else stop
one() { local m; m=( $1 ); [ "${#m[@]}" = 1 ] && [ -s "${m[0]}" ] || die "not exactly one $2 ($1)"; printf '%s\n' "${m[0]}"; }
cfw="$(one "$CI_UPDATE_IN/trx64host_update_*.cfw" ".cfw in the update artifact")"
ue2="$(one "$CI_UPDATE_IN/trx64host_update_*.ue2" ".ue2 in the update artifact")"
txu="$(one "$P/trx64host_update_*_50T.txu" ".txu for the XC7A50T in the package")"
txu100="$(one "$P/trx64host_update_*_100T.txu" ".txu for the XC7A100T in the package")"
for f in c64_basic.bit c64_basic_100t.bit hostapp.app hostrecovery.bin manifest.json; do [ -s "$P/$f" ] || die "the package has no $f"; done
read -r bitc appc ver < <(python3 -I -c 'import json, sys
m = json.load(open(sys.argv[1]))
print(m["trx64_commit"][:8], (m.get("trxapps_commit") or m["trx64_commit"])[:8], m.get("version") or "-")' "$P/manifest.json")
if [[ "$ver" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]; then id="$ver"; else id="$(branch_slug)-$(git -C "$ROOT" rev-parse --short=8 HEAD)"; fi
cors=(); for c in "$P"/*.cor; do [ -e "$c" ] && cors+=(--cor "$c"); done
[ "${#cors[@]}" -gt 0 ] || die "the package holds no .cor"
# T239.4.2 D9: registry.u2a belongs on /Flash/trx, not in <root>/cores/apps, where the bundle's .u2a files go: --registry puts it beside the installer, which writes it
# to the flash drive (the package's .txu carries it as its member)
u2as=(); for u in "$P"/*.u2a; do [ -e "$u" ] && [ "${u##*/}" != registry.u2a ] && [ "${u##*/}" != netdrives.u2a ] && u2as+=(--u2a "$u"); done
[ -s "$P/registry.u2a" ] || die "the package holds no registry.u2a"
[ -s "$P/netdrives.u2a" ] || die "the package holds no netdrives.u2a"
W="$(mktemp -d)"; trap 'rm -rf "${W:?}"' EXIT
# T239.5 D21: the package's SD/ tree (SD/cores/diag/ ...) rides along as SD.zip; the bundle of a v* tag build (id x.y.z) is the one a release takes over (tools/release_mc.sh), so it is
# made --release: without the cores that are for the pre-release only ([app] release = false: diag) and without their SD folder. Every other pre-release carries them.
rel=(); [[ "$id" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] && rel=(--release)
sdarg=(); [ ! -d "$P/SD" ] || sdarg=(--sd "$P/SD")
noticearg=(); for n in "$P"/docs/NOTICE-*; do [ -f "$n" ] && noticearg+=(--notice "$n"); done
# --bit c64_basic.bit: the host key every .cor is checked against, and the bitstream INSTALL.md describes
bash "$CI_CODE/tools/make_release_mc.sh" --id "$id" --bit "$P/c64_basic.bit" --app "$P/hostapp.app" --bit-commit "$bitc" --app-commit "$appc" \
  --update "$cfw" --update-ue2 "$ue2" --txu "$txu" --txu100 "$txu100" --registry "$P/registry.u2a" --netdrives "$P/netdrives.u2a" ${u2as[@]+"${u2as[@]}"} ${rel[@]+"${rel[@]}"} ${sdarg[@]+"${sdarg[@]}"} ${noticearg[@]+"${noticearg[@]}"} "${cors[@]}" --out "$W" || die "tools/make_release_mc.sh made no bundle"
D="$W/trx64mc-$id"; ZIPS=("$W/trx64mc-$id-50T.zip" "$W/trx64mc-$id-100T.zip")     # T53 D6: one archive per FPGA
[ -d "$D" ] && [ -s "${ZIPS[0]}" ] && [ -s "${ZIPS[1]}" ] || die "no bundle $D or an archive is missing (${ZIPS[*]})"
python3 "$CI_CODE/tools/check_release_flash.py" --txu "$txu" --txu "$txu100" --recovery "$D/hostrecovery.bin" "$D"/trx64host_update_*.cfw "$D"/trx64host_update_*.ue2 \
  || die "the installer is not the flash of the package's .txu"
python3 "$CI_CODE/tools/release_zips.py" check "$D" "${ZIPS[@]}" || die "an archive does not hold the files of its FPGA"
python3 -I "$CI_CODE/tools/check_public_tree.py" --allow-trx --files "$D" "${ZIPS[@]}" || die "private content in the bundle"
rm -rf "$stage"; mkdir -p "$stage"
cp "$D"/* "${ZIPS[@]}" "$stage"/
extra=("${ZIPS[@]##*/}")
(cd "$stage" && sha256sum -- "${extra[@]}" >> SHA256SUMS && sha256sum -c --quiet SHA256SUMS) || die "SHA256SUMS does not match the staged files"
echo "prerelease: $(ls "$stage" | wc -l | tr -d ' ') files staged in $stage ($(ls "$stage" | grep -c '\.cor$') .cor and the archives trx64mc-$id-50T.zip and -100T.zip), every check passed"
[ -z "${PRERELEASE_NO_PUBLISH:-}" ] || { echo "prerelease: PRERELEASE_NO_PUBLISH set, nothing published"; exit 0; }
publish_files "$stage"
