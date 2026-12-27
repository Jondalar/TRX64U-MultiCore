#!/usr/bin/env bash
# T351 S11: play the first installer through by hand. Opens the emulator's window at the installer's first page, over Commodore's own firmware, with an SD card (4 GB) and a USB stick
# (8 GB, the update file and 22 made-up cores on it).
#
#   tests/updater/play_installer.sh                the .ue2, from Commodore 1.1.0
#   tests/updater/play_installer.sh cfw            the .cfw, from Commodore 1.2.1
#
# Keys: cursor keys and RETURN; ESC (RUN/STOP) or F12 (the menu button) cancels. The window needs about half a minute to get from power-on to the first page: the script walks through
# Commodore's file browser by itself, then the keyboard is yours. When the installer switches the machine off, the window closes and the installed host starts in a new one, with C= held at
# power-on, so its menu comes up. After Cancel the old firmware starts again. Every start of the script begins with a fresh flash, card and stick; nothing outside its work folder changes.
#
# What it needs lies in one folder, the kit: <checkout>/.ci/installer-play (the main checkout's, from every worktree), or INSTALLER_KIT. It is not in git (the vendor firmware is not ours);
# `tests/updater/play_installer.sh kit <dir of mk_t351_pkgs.sh> <CI package> <hostapp_emu.elf> <folder with c64u_v1.1.0.ue2 and c64u_v1.2.1.ue2>` makes it. macOS; ue2emu: UE2EMU_DIR.
exec python3 -I "$(cd "$(dirname "$0")" && pwd)/play_installer.py" "$@"
