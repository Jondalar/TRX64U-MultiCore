#!/usr/bin/env bash
# T265 P5, T320: the boot ROM packages are made by hand (tools/build_bootrom.sh): host/bootrom_pkg.vhd (a key input of the host), host/bootrom_core_pkg.vhd
# (the ROM a large core carries; core-example's sync copies it) and the bench's host/sim/flash_boot/bootrom_noguard_pkg.vhd. Every make writes
# host/bootrom/packages.sha256: the sha256 of each input (Makefile, crt0.S, bootrom.c, linker.ld, mkpkg.py, host/app/lib/faststart_rec.h) and of each package.
# Red when a file differs from it: a source changed and the packages were not rebuilt, or a package was edited or not committed. A source change that
# leaves a package's bytes as they were (T320's switch left the host's ROM byte-identical) is fresh once the stamp is rebuilt.
set -euo pipefail
cd "$(dirname "$0")/../host/bootrom"
[ -f packages.sha256 ] || { echo "check_bootrom_fresh: host/bootrom/packages.sha256 is missing: run tools/build_bootrom.sh and commit it" >&2; exit 1; }
if command -v sha256sum >/dev/null 2>&1; then sum=(sha256sum); else sum=(shasum -a 256); fi
if ! out="$("${sum[@]}" -c packages.sha256 2>&1)"; then
  printf '%s\n' "$out" | grep -v ': OK$' >&2
  echo "check_bootrom_fresh: the boot ROM packages are not built from the committed sources (host/bootrom/packages.sha256): rebuild with tools/build_bootrom.sh and commit" >&2
  exit 1
fi
