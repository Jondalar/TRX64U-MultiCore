#!/usr/bin/env bash
# T351: the pages of the first installer played through in ue2emu, one run per scenario of docs/specs/T351-installer-pages.md, from Commodore's own firmware 1.1.0 the way a person starts it.
# The flash and the media are read back (emu_check.py), every page is written as a picture. S8 is emu_t265_record.sh, the test package and the XC7A100T are emu_t53_100t.sh.
# Not part of CI: the emulator is macOS only (UE2EMU_DIR, default ../u64-emulator) and so is hdiutil.
#
#   tests/updater/emu_t351.sh --pkgs <dir of mk_t351_pkgs.sh> --pkg <the CI package they were made from, with hostapp_emu.elf beside it or --host-elf> --vendor110 <c64u_v1.1.0.ue2> --out <dir> [--only s1,s7] [--jobs 2]
exec python3 -I "$(cd "$(dirname "$0")" && pwd)/emu_t351.py" "$@"
