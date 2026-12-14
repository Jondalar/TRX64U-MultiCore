#!/usr/bin/env bash
# T239.1 D1, D42, D43, gap 25: the last job of a push to main, t239.1 or a v* tag. Its pre-release of the builds repository holds what a release holds (D42,
# as v0.2.0): the bundle of tools/make_release_mc.sh - every .cor of the package (trx64u.cor and trx64uk.cor as well when the package has them, D43, T285), the update
# files .cfw and .ue2 (artifact `update`), the package's .txu, the .u2a apps the updater copies into <cores>/apps, INSTALL.md, ROMS.txt and SHA256SUMS - and
# the zip of that bundle (plus SD.zip, the package's SD/ tree, T239.5 D21). No report, log, bitstream or ELF goes in: the bit-<entry> releases hold those. publish_files of ci/lib.sh publishes it
# (ci/publish_release.py: a draft release of the builds repository, env BUILDS_TOKEN, published when every digest matches).
#
#   ci/prerelease.sh        env: CI_PACKAGE_IN (the directory of the package artifact), CI_UPDATE_IN (the directory of the update artifact),
#                           CI_STAGE (default ./prerelease-stage), PRERELEASE_NO_PUBLISH=1 (tests: stage and check, publish nothing)
# The bundle's id is the version on a v* tag (manifest.json "version" x.y.z), else the pre-release tag <branch>-<8 hex of the commit>.
# Checks before anything is published; since T239.1 D47 they are the only ones, tools/release_mc.sh takes these files over as they are:
#   - tools/check_release_flash.py: the installer writes the flash of the package's .txu (the tested one), never c64_basic.bit;
#   - tools/release_check.py zip: the zip holds every file of the bundle;
#   - tools/check_public_tree.py --allow-trx --files on the bundle and the zip: no .cor may carry what the fourth exception allowed (T285: no file is tagged for one any more).
# The stage is the bundle and the zip; its SHA256SUMS is the bundle's with a line for the zip added (the one inside the zip cannot name the zip).
# T279 D6: the bundle of a v* tag (id x.y.z) also carries the routed host checkpoint, trx64host_<x.y.z>_static_routed.dcp (ci/host_dcp.py: the builder's
# dcp-host-<H> of the package's host, checked against the static_sha of bit-host-<H>), beside the zip and with its own line, not in the zip; without it the
# tag's pre-release stops (the release must carry it); registry-entry.json (T239.4.5 D1) rides along the same way. A DFX core built outside routes against it (docs/dev/core-guide.md, "Building a DFX core outside this repository").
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
txu="$(one "$P/trx64host_update_*.txu" ".txu in the package")"
for f in c64_basic.bit hostapp.app hostrecovery.bin manifest.json; do [ -s "$P/$f" ] || die "the package has no $f"; done
read -r bitc appc ver < <(python3 -I -c 'import json, sys
m = json.load(open(sys.argv[1]))
print(m["trx64_commit"][:8], (m.get("trxapps_commit") or m["trx64_commit"])[:8], m.get("version") or "-")' "$P/manifest.json")
if [[ "$ver" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]]; then id="$ver"; else id="$(branch_slug)-$(git -C "$ROOT" rev-parse --short=8 HEAD)"; fi
cors=(); for c in "$P"/*.cor; do [ -e "$c" ] && cors+=(--cor "$c"); done
[ "${#cors[@]}" -gt 0 ] || die "the package holds no .cor"
u2as=(); for u in "$P"/*.u2a; do [ -e "$u" ] && u2as+=(--u2a "$u"); done
W="$(mktemp -d)"; trap 'rm -rf "${W:?}"' EXIT
# T239.5 D21: the package's SD/ tree (SD/cores/diag/ ...) rides along as SD.zip; the bundle of a v* tag build (id x.y.z) is the one a release takes over (tools/release_mc.sh), so it is
# made --release: without the cores that are for the pre-release only ([app] release = false: diag) and without their SD folder. Every other pre-release carries them.
rel=(); [[ "$id" =~ ^[0-9]+\.[0-9]+\.[0-9]+$ ]] && rel=(--release)
sdarg=(); [ ! -d "$P/SD" ] || sdarg=(--sd "$P/SD")
noticearg=(); for n in "$P"/docs/NOTICE-*; do [ -f "$n" ] && noticearg+=(--notice "$n"); done
# --bit c64_basic.bit: the host key every .cor is checked against, and the bitstream INSTALL.md describes
bash "$CI_CODE/tools/make_release_mc.sh" --id "$id" --bit "$P/c64_basic.bit" --app "$P/hostapp.app" --bit-commit "$bitc" --app-commit "$appc" \
  --update "$cfw" --update-ue2 "$ue2" --txu "$txu" ${u2as[@]+"${u2as[@]}"} ${rel[@]+"${rel[@]}"} ${sdarg[@]+"${sdarg[@]}"} ${noticearg[@]+"${noticearg[@]}"} "${cors[@]}" --out "$W" || die "tools/make_release_mc.sh made no bundle"
D="$W/trx64mc-$id"; ZIP="$W/trx64mc-$id.zip"
[ -d "$D" ] && [ -s "$ZIP" ] || die "no bundle $D or no zip $ZIP"
python3 "$CI_CODE/tools/check_release_flash.py" --txu "$txu" --recovery "$D/hostrecovery.bin" --reject "$P/c64_basic.bit" "$D"/trx64host_update_*.cfw "$D"/trx64host_update_*.ue2 \
  || die "the installer is not the flash of the package's .txu"
python3 "$CI_CODE/tools/release_check.py" zip "$D" "$ZIP" || die "the zip does not hold every file of the bundle"
python3 -I "$CI_CODE/tools/check_public_tree.py" --allow-trx --files "$D" "$ZIP" || die "private content in the bundle"
rm -rf "$stage"; mkdir -p "$stage"
cp "$D"/* "$ZIP" "$stage"/
extra=("$(basename "$ZIP")")
if [ "${#rel[@]}" -gt 0 ]; then
  dcp="trx64host_${id}_static_routed.dcp"
  python3 -I "$CI_CODE/ci/host_dcp.py" "$P/manifest.json" "$stage/$dcp" || die "no routed host checkpoint for the release (T279 D6)"
  python3 -I "$CI_CODE/tools/check_public_tree.py" --allow-trx --files "$stage/$dcp" || die "private content in $dcp"
  extra+=("$dcp")
fi
# T239.4.5 D1: registry-entry.json, the registry entries of the bundle's .cor and .txu files (ci/registry_entry.py; the .cor of TRX64-Ultimate get none); it rides along beside the zip
# with a line of its own, not in the zip. The job registry of a v* tag opens the pull requests from it. On a v* tag a failure stops the pre-release; on any other ref the pre-release goes without the file.
rtag="$(branch_slug)-$(git -C "$ROOT" rev-parse --short=8 HEAD)"
if rlog="$(python3 -I "$CI_CODE/ci/registry_entry.py" write "$stage" --tag "$rtag" --out "$stage/registry-entry.json" 2>&1 \
   && python3 -I "$CI_CODE/ci/registry_entry.py" check "$stage/registry-entry.json" "$stage" 2>&1)"; then
  echo "$rlog"
  extra+=(registry-entry.json)
else
  rm -f "$stage/registry-entry.json"
  echo "$rlog"
  [ "${#rel[@]}" -eq 0 ] || die "no registry entries for the release (T239.4.5)"
  echo "::warning::prerelease: no registry-entry.json for $rtag, the pre-release goes without it: $(printf '%s' "$rlog" | tail -n 1)"
fi
[ -z "${GITHUB_OUTPUT:-}" ] || echo "tag=$rtag" >> "$GITHUB_OUTPUT"
(cd "$stage" && sha256sum -- "${extra[@]}" >> SHA256SUMS && sha256sum -c --quiet SHA256SUMS) || die "SHA256SUMS does not match the staged files"
echo "prerelease: $(ls "$stage" | wc -l | tr -d ' ') files staged in $stage ($(ls "$stage" | grep -c '\.cor$') .cor and trx64mc-$id.zip), every check passed"
[ -z "${PRERELEASE_NO_PUBLISH:-}" ] || { echo "prerelease: PRERELEASE_NO_PUBLISH set, nothing published"; exit 0; }
publish_files "$stage"
