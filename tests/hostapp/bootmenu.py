#!/usr/bin/env python3
"""The boot menu as an emulated flash image holds it (T347): boot.cfg, then /Flash/trx/menu.cfg, or menus made for a flow.

  bootmenu.py show FLASH [boot|list]   prints both files, or one
  bootmenu.py old N PATH > boot.cfg    a boot.cfg as host 0.3.6 wrote it, with N entries that all name PATH
  bootmenu.py list N PATH > menu.cfg   a whole menu.cfg with N entries"""
import os
import sys

sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), "..", "updater"))
from fatread import flash_volume  # noqa: E402


def lines(n, path):
    return "".join("core=%s|Entry %03d|%s|1|1|00000000\n" % (path, i + 1, "0" * 64) for i in range(n))


def main(a):
    if a[0] == "show":
        _, f = flash_volume(open(a[1], "rb").read())
        for key, name in (("boot", "boot.cfg"), ("list", "trx/menu.cfg")):
            if len(a) < 3 or a[2] == key:
                e = f.find(name)
                sys.stdout.write(f.read(e).decode() if e else "NO %s\n" % name.upper())
    elif a[0] == "old":
        sys.stdout.write("# TRX64 boot menu\ncountdown=0\ndirect=0\ndefault=0\nvideo=-1,-1\n" + lines(int(a[1]), a[2]))
    else:
        sys.stdout.write("# TRX64 boot menu list\ndefault=0\n" + lines(int(a[1]), a[2]) + "end=%s\n" % a[1])


main(sys.argv[1:])
