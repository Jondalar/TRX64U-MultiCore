#!/usr/bin/env bash
# From 0.4.0 on this downloads and checks the tag's pre-release; tools/release_files.py makes the files of the release from it (the host and the diag core only,
# T53). --publish takes the pre-release as it is, every core included, so it is for a release candidate only.
#
# One multi-core release, taken over from a finished CI pre-release of the builds repository into a GitHub release of this repository (T94 P5; T239.1 S12, D47).
#
#   tools/release_mc.sh <pre-release tag> [options]
#       --publish                 also create the GitHub release (v<x.y.z>, or --tag; without it: download and check only)
#       --out <dir>               where the pre-release is downloaded to <dir>/pkg-<tag> [default: dist]
#       --tag <tag>               the tag the release is made for [default: v<x.y.z>]: v<x.y.z> or v<x.y.z>-rc<n> (a release candidate,
#                                 Alex 2026-11-30: "0.3.0-rc1, and then it just says 0.3.0" - the files and the board show x.y.z;
#                                 published as a GitHub pre-release, never "Latest": it lives a few days)
#       --title <text>            the release's title [default: TRX64 MultiCore <x.y.z>]
#       --notes <file>            the release notes [default: the pre-release's INSTALL.md]
#
# <pre-release tag> is the pre-release the pipeline published in the builds repository (MC_BUILDS_REPO of ci/pkg.env), <branch>-<8 hex of the commit>,
# e.g. main-51e89821, or v0.2.1-<sha8> for the build of the tag v0.2.1. `latest` takes the newest main-<sha8> one (tools/builds.sh latest). The download needs
# no token, but without one GitHub allows 60 API requests an hour (one per file); the tool hands the token of a gh login to it. The notes, bundle.toml
# and the tag are read with gh api, which needs that login.
# Since D42, D43 and D47 the pre-release is the tester bundle itself: every .cor (trx64u.cor and trx64uk.cor included), the update files, the .u2a apps,
# INSTALL.md, ROMS.txt, SHA256SUMS and the two archives, one per FPGA (T53 D6). Nothing is packed, rebuilt or rewritten here; the release holds the bytes of the pre-release.
#
# What it does, in this order:
#   1. downloads every asset of the pre-release, each file checked against the SHA-256 GitHub and SHA256SUMS list (tools/builds.sh), then all of them
#      against SHA256SUMS (the lines of the archives included);
#   2. tools/check_public_tree.py --allow-trx --files on every file: no ROM byte of the private list outside the two TRX64 .cor (the fourth exception);
#   3. reads the host key out of the .txu (tools/txu_pack.py inspect) and checks every .cor (tools/cor_pack.py check: a large core is a full bitstream and carries no host key);
#   4. the version x.y.z is the version of the .txu without its -dev+<sha8> (ci/version.sh: the build of a tag is x.y.z, any other build x.y.z-dev+<sha8>,
#      bundle.toml names x.y.z) and has to equal the bundle.toml of the commit. With --publish the .txu has to carry the plain x.y.z: a release is made from the
#      pre-release of its tag build (S12), a dev build is only checked. The commit is the one in the notes of the pre-release, which has to start with the
#      <sha8> of its tag and with the commit field of the .txu. The tag (v<x.y.z>, or --tag) is made by Alex alone (D28): the tool checks that it exists in $MC_SRC_REPO and names that commit, and
#      stops otherwise (this stop is also the end of a dry run before the tag exists);
#   5. without --publish: prints the files and what would be published; with --publish: gh release create <tag> (v<x.y.z>, or --tag) --verify-tag in
#      $MC_SRC_REPO, as a draft with every file of the pre-release and no other file of the download folder (the notes: --notes, else INSTALL.md),
#      then published once the draft holds them all.
set -euo pipefail
HERE="$(cd "$(dirname "$0")" && pwd)"
ROOT="$(cd "$HERE/.." && pwd)"
source "$ROOT/ci/pkg.env"
OUT="$ROOT/dist"
PUBLISH=0
TAG=""; TITLE=""; NOTES=""
VER="${1:-}"
[ -n "$VER" ] || { sed -n '2,10p' "$0"; exit 2; }
case "$VER" in -h|--help) sed -n '2,10p' "$0"; exit 0;; esac
shift
[ "$VER" != latest ] || VER="$("$HERE/builds.sh" latest)"
while [ $# -gt 0 ]; do
    case "$1" in
        --publish) PUBLISH=1; shift;;
        --out) OUT="$2"; shift 2;;
        --tag) TAG="$2"; shift 2;;
        --title) TITLE="$2"; shift 2;;
        --notes) NOTES="$2"; shift 2;;
        -h|--help) sed -n '2,10p' "$0"; exit 0;;
        *) echo "unknown option $1" >&2; exit 2;;
    esac
done
die() { echo "$*" >&2; exit 1; }
# tools/builds.py sends GH_TOKEN to the API only (the rate limit); the token of the gh login is not handed over when BUILDS_API names a test API
if [ -z "${GH_TOKEN:-}" ] && [ -z "${BUILDS_API:-}" ]; then t="$(gh auth token 2>/dev/null || true)"; [ -z "$t" ] || export GH_TOKEN="$t"; unset t; fi

PKG="$OUT/pkg-$VER"
mkdir -p "$PKG"

echo ">>> pre-release $VER"
files=$("$HERE/builds.sh" files "$VER") || die "pre-release $VER not found"
[ -n "$files" ] || die "pre-release $VER holds no file"
for f in $files; do
    printf '%s' "$f" | grep -Eq '^[A-Za-z0-9][A-Za-z0-9._+-]{0,99}$' || die "$f: GitHub would rename this asset: release stopped"
    [ -s "$PKG/$f" ] || "$HERE/builds.sh" fetch "$VER" "$f" "$PKG/$f" >/dev/null 2>&1 || die "cannot fetch $f"
done
[ -s "$PKG/SHA256SUMS" ] || die "pre-release $VER has no SHA256SUMS"
(cd "$PKG" && shasum -a 256 -c --quiet SHA256SUMS) || die "SHA256SUMS does not match the downloaded files: release stopped"
for f in $files; do
    [ "$f" = SHA256SUMS ] || grep -q "  $f\$" "$PKG/SHA256SUMS" || die "$f is not listed in SHA256SUMS: release stopped"
done
echo "    $(echo "$files" | wc -w | tr -d ' ') files downloaded, SHA256SUMS ok"
# only the files of the pre-release count: a file left in the download folder by an earlier run is neither checked nor published
assets=()
for f in $files; do assets+=("$PKG/$f"); done

python3 -I "$ROOT/tools/check_public_tree.py" --allow-trx --files "${assets[@]}" || die "pre-release $VER holds private content outside the TRX64 .cor: release stopped"

TXU="" TXU100=""
for a in "${assets[@]}"; do case "$(basename "$a")" in trx64host_update_*_50T.txu) TXU="$a";; trx64host_update_*_100T.txu) TXU100="$a";; esac; done
[ -n "$TXU" ] && [ -n "$TXU100" ] || die "pre-release $VER has no trx64host_update_*_50T.txu or no ..._100T.txu (T53 D6: one per FPGA)"
same() { python3 "$ROOT/tools/txu_pack.py" inspect "$1" | grep -oE 'version [^ ]+  commit [^ ]+'; }
[ "$(same "$TXU")" = "$(same "$TXU100")" ] || die "the two .txu are not of one version and commit"
INSPECT="$(python3 "$ROOT/tools/txu_pack.py" inspect "$TXU")"
HOST_KEY="$(printf '%s\n' "$INSPECT" | sed -n 's/^ *host key \([0-9a-f]*\).*/\1/p' | head -1)"
[ -n "$HOST_KEY" ] || die "the .txu names no host key"
TXU_VER="$(printf '%s\n' "$INSPECT" | sed -n '1s/.*  version \([^ ]*\)  commit .*/\1/p')"
TXU_COMMIT="$(printf '%s\n' "$INSPECT" | sed -n '1s/.*  commit \([0-9a-f]*\).*/\1/p')"
[ -n "$TXU_COMMIT" ] || die "the .txu names no commit"
n=0
for c in "${assets[@]}"; do
    case "$c" in *.cor) ;; *) continue;; esac
    python3 "$ROOT/tools/cor_pack.py" check "$c" > /dev/null || die "FAIL $(basename "$c") fails tools/cor_pack.py check"
    n=$((n + 1))
done
[ "$n" -gt 0 ] || die "pre-release $VER holds no .cor"
echo "    $n .cor checked (host of the .txu: $HOST_KEY)"

# version and commit: the .txu names x.y.z-dev+<sha8> (a build of main) or x.y.z (a build of a tag); the notes of the pre-release name the full commit
REL="${TXU_VER%%-dev+*}"
printf '%s' "$REL" | grep -Eq '^(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)\.(0|[1-9][0-9]*)$' || die "the .txu version '$TXU_VER' is no x.y.z[-dev+<sha8>]: nothing to release"
gh auth status >/dev/null 2>&1 || die "gh is not logged in (gh auth login): the notes, bundle.toml and the tag are read with gh api"
COMMIT="$(gh api "repos/$MC_BUILDS_REPO/releases/tags/$VER" --jq .body 2>/dev/null | sed -n 's/^Release bundle of commit `\([0-9a-f]\{40\}\)`.*/\1/p' | head -1 || true)"
[ -n "$COMMIT" ] || die "the notes of pre-release $VER name no commit"
case "$VER" in *-"${COMMIT:0:8}") ;; *) die "pre-release $VER is not named after commit ${COMMIT:0:8}: release stopped";; esac
case "$COMMIT" in "$TXU_COMMIT"*) ;; *) die "the .txu names commit $TXU_COMMIT, the pre-release $COMMIT: release stopped";; esac
BTOML="$(gh api -H 'Accept: application/vnd.github.raw' "repos/$MC_SRC_REPO/contents/bundle.toml?ref=$COMMIT" 2>/dev/null | sed -n 's/^[[:space:]]*version[[:space:]]*=[[:space:]]*"\([^"]*\)".*$/\1/p' | head -1 || true)"
[ "$BTOML" = "$REL" ] || die "the .txu names version $REL, bundle.toml of $COMMIT names '${BTOML:-nothing}': release stopped"
echo "    version $REL ($TXU_VER), commit $COMMIT, host key $HOST_KEY"
TAG="${TAG:-v$REL}"
case "$TAG" in "v$REL"|"v$REL"-rc[1-9]|"v$REL"-rc[1-9][0-9]) ;; *) die "tag $TAG is neither v$REL nor v$REL-rc<n> (the version the .txu names)";; esac
TITLE="${TITLE:-TRX64 MultiCore $REL}"
[ "$PUBLISH" != 1 ] || [ "$TXU_VER" = "$REL" ] || die "pre-release $VER is a dev build ($TXU_VER): a release is made from the pre-release of the tag build $TAG (S12): release stopped"

echo ">>> would publish $TAG in $MC_SRC_REPO from $PKG:"
printf '    %s\n' $files
if [ "$PUBLISH" != 1 ]; then
    case "$TAG" in
        *-rc*) echo "    publish it with: tools/release_mc.sh $VER --tag $TAG ${NOTES:+--notes $NOTES }--publish${TITLE:+ (and --title as given)}";;
        *) echo "    next: tools/release_files.py $PKG <out> --package <the pipeline's artifact package>, then gh release create with the files of <out>";;
    esac
fi
# D28: the release is made for a tag that only Alex creates; --verify-tag makes gh refuse to make one. The tag has to be the commit of the pre-release.
TAGSHA="$(gh api "repos/$MC_SRC_REPO/commits/$TAG" --jq .sha 2>/dev/null || true)"
[ -n "$TAGSHA" ] || die "no tag $TAG in $MC_SRC_REPO: Alex creates the tag (D28), then run this again"
[ "$TAGSHA" = "$COMMIT" ] || die "tag $TAG is $TAGSHA, the pre-release was built from $COMMIT: release stopped"
echo "    tag $TAG names $COMMIT"
[ "$PUBLISH" = 1 ] || exit 0
case "$TAG" in *-rc*) ;; *) die "--publish is for a release candidate: tools/release_files.py makes the files of a release (T53)";; esac

echo ">>> release $TAG in $MC_SRC_REPO"
NOTES="${NOTES:-$PKG/INSTALL.md}"
[ -s "$NOTES" ] || die "no release notes: $NOTES"
rc=(); case "$TAG" in *-rc*) rc=(--prerelease --latest=false);; esac    # Alex 2026-11-30: a release candidate lives a few days, a pre-release
gh release create "$TAG" --repo "$MC_SRC_REPO" --verify-tag --draft --title "$TITLE" --notes-file "$NOTES" ${rc[@]+"${rc[@]}"} "${assets[@]}"
want="${#assets[@]}"
have="$(gh release view "$TAG" --repo "$MC_SRC_REPO" --json assets --jq '.assets | length')"
[ "$have" = "$want" ] || die "the draft holds $have assets, $want were attached: left as a draft"
gh release edit "$TAG" --repo "$MC_SRC_REPO" --draft=false
gh release view "$TAG" --repo "$MC_SRC_REPO" --json url,isImmutable --jq '">>> \(.url)  immutable: \(.isImmutable)"'
